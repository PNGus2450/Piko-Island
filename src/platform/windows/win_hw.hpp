#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

#include "../../core/types.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace piko {
namespace win_hw {

namespace detail {

inline uint64_t filetime_u64(const FILETIME& ft) {
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | static_cast<uint64_t>(ft.dwLowDateTime);
}

inline std::wstring extract_gpu_engine_key(const wchar_t* instance_name) {
    if (!instance_name || !*instance_name) return L"";
    std::wstring s(instance_name);
    size_t pos = s.find(L"luid_");
    if (pos == std::wstring::npos) return s;
    return s.substr(pos); // luid_0x0_0x..._phys_0_eng_0_engtype_3D
}

// --- NVIDIA NVML dynamic ABI (ships natively in System32\nvml.dll with NVIDIA drivers) ---
struct NvmlUtilization {
    unsigned int gpu;
    unsigned int memory;
};

using NvmlInitV2Fn = int (*)(void);
using NvmlShutdownFn = int (*)(void);
using NvmlDeviceGetCountV2Fn = int (*)(unsigned int*);
using NvmlDeviceGetHandleByIndexV2Fn = int (*)(unsigned int, void**);
using NvmlDeviceGetUtilizationRatesFn = int (*)(void*, NvmlUtilization*);
using NvmlDeviceGetTemperatureFn = int (*)(void*, unsigned int, unsigned int*);
using NvmlDeviceGetNameFn = int (*)(void*, char*, unsigned int);

// --- AMD ADL2 dynamic ABI (ships natively in System32\atiadlxx.dll with AMD Adrenalin drivers) ---
using AdlMainMallocCallback = void* (__stdcall*)(int);

struct AdlAdapterInfo {
    int size;
    int adapter_index;
    char udid[256];
    int bus_number;
    int device_number;
    int function_number;
    int vendor_id;
    char adapter_name[256];
    char display_name[256];
    int present;
    int exist;
    char driver_path[256];
    char driver_path_ext[256];
    char pnp_string[256];
    int os_display_index;
};

struct AdlTemperature {
    int size;
    int temperature; // millidegrees Celsius
};

struct AdlPmActivity {
    int size;
    int engine_clock;
    int memory_clock;
    int vddc;
    int activity_percent;
    int current_performance_level;
    int current_bus_speed;
    int current_bus_lanes;
    int maximum_bus_lanes;
    int reserved;
};

struct AdlOdNPerformanceStatus {
    int core_clock;
    int memory_clock;
    int dcef_clock;
    int gfx_clock;
    int uvd_clock;
    int vce_clock;
    int gpu_activity_percent;
    int current_core_perf_level;
    int current_memory_perf_level;
    int current_dcef_perf_level;
    int current_gfx_perf_level;
    int uvd_perf_level;
    int vce_perf_level;
    int current_bus_speed;
    int current_bus_lanes;
    int maximum_bus_lanes;
    int vddc;
    int vddci;
};

using Adl2MainControlCreateFn = int (*)(AdlMainMallocCallback, int, void**);
using Adl2MainControlDestroyFn = int (*)(void*);
using Adl2AdapterNumberOfAdaptersGetFn = int (*)(void*, int*);
using Adl2AdapterAdapterInfoGetFn = int (*)(void*, AdlAdapterInfo*, int);
using Adl2OverdriveNTempGetFn = int (*)(void*, int, int, int*);
using Adl2OverdriveNPerfStatusGetFn = int (*)(void*, int, AdlOdNPerformanceStatus*);
using Adl2Overdrive5TempGetFn = int (*)(void*, int, int, AdlTemperature*);
using Adl2Overdrive5ActivityGetFn = int (*)(void*, int, AdlPmActivity*);

inline void* __stdcall adl_malloc(int sz) {
    return std::malloc(static_cast<size_t>(std::max(1, sz)));
}

// --- Windows PDH dynamic ABI (ships with every Windows installation in pdh.dll) ---
using PdhHQuery = void*;
using PdhHCounter = void*;
struct PdhFmtCounterValue {
    DWORD status;
    union {
        LONG long_val;
        double double_val;
        LONGLONG large_val;
        LPCSTR ansi_str;
        LPCWSTR wide_str;
    };
};
struct PdhFmtCounterValueItemW {
    LPWSTR szName;
    PdhFmtCounterValue FmtValue;
};

constexpr DWORD kPdhFmtDouble = 0x00000200u;
constexpr DWORD kPdhMoreData = 0x800007D2u;
constexpr DWORD kPdhCstatusValid = 0x00000000u;
constexpr DWORD kPdhCstatusNewData = 0x00000001u;

using PdhOpenQueryWFn = LONG (WINAPI*)(LPCWSTR, DWORD_PTR, PdhHQuery*);
using PdhCloseQueryFn = LONG (WINAPI*)(PdhHQuery);
using PdhAddEnglishCounterWFn = LONG (WINAPI*)(PdhHQuery, LPCWSTR, DWORD_PTR, PdhHCounter*);
using PdhCollectQueryDataFn = LONG (WINAPI*)(PdhHQuery);
using PdhGetFormattedCounterValueFn = LONG (WINAPI*)(PdhHCounter, DWORD, LPDWORD, PdhFmtCounterValue*);
using PdhGetFormattedCounterArrayWFn = LONG (WINAPI*)(PdhHCounter, DWORD, LPDWORD, LPDWORD, PdhFmtCounterValueItemW*);

} // namespace detail

class WinNativeHwMonitor {
public:
    WinNativeHwMonitor() {
        prime_cpu_baseline();
        // Prime PDH immediately at startup so the very first poll matches Task Manager 1:1
        ensure_initialized();
    }

    ~WinNativeHwMonitor() {
        shutdown();
    }

    void shutdown() {
        if (nvml_ready_ && nvml_shutdown_) {
            nvml_shutdown_();
        }
        nvml_ready_ = false;
        nvml_dev_ = nullptr;
        if (nvml_mod_) {
            FreeLibrary(nvml_mod_);
            nvml_mod_ = nullptr;
        }
        if (adl_ctx_ && adl_destroy_) {
            adl_destroy_(adl_ctx_);
            adl_ctx_ = nullptr;
        }
        adl_ready_ = false;
        if (adl_mod_) {
            FreeLibrary(adl_mod_);
            adl_mod_ = nullptr;
        }
        if (pdh_query_ && pdh_close_) {
            pdh_close_(pdh_query_);
            pdh_query_ = nullptr;
        }
        pdh_cpu_counter_ = nullptr;
        pdh_gpu_counter_ = nullptr;
        pdh_ready_ = false;
        if (pdh_mod_) {
            FreeLibrary(pdh_mod_);
            pdh_mod_ = nullptr;
        }
    }

    bool poll(HardwareStats& out) {
        out = HardwareStats{};
        ensure_initialized();

        // 1. Collect native Windows PDH counters (exact Task Manager CPU % & GPU %)
        bool pdh_collected = (pdh_ready_ && pdh_query_ && pdh_collect_ && pdh_collect_(pdh_query_) == 0);

        // 1a. CPU Usage (%): PDH "\Processor Information(_Total)\% Processor Utility"
        if (pdh_collected && pdh_cpu_counter_ && pdh_get_val_) {
            detail::PdhFmtCounterValue cv {};
            if (pdh_get_val_(pdh_cpu_counter_, detail::kPdhFmtDouble, nullptr, &cv) == 0 &&
                (cv.status == detail::kPdhCstatusValid || cv.status == detail::kPdhCstatusNewData) &&
                std::isfinite(cv.double_val)) {
                last_cpu_pct_ = std::max(0, std::min(100, static_cast<int>(std::lround(cv.double_val))));
                out.has_cpu_usage = true;
                out.cpu_usage_pct = last_cpu_pct_;
                out.native_active = true;
            }
        }
        if (!out.has_cpu_usage) {
            int cpu_pct = 0;
            if (sample_cpu_usage(cpu_pct)) {
                out.has_cpu_usage = true;
                out.cpu_usage_pct = cpu_pct;
                out.native_active = true;
            }
        }

        // 1b. GPU Usage (%): PDH "\GPU Engine(*)\Utilization Percentage" max across physical engines
        if (pdh_collected && pdh_gpu_counter_ && pdh_get_array_) {
            double max_eng = 0.0;
            if (read_pdh_gpu_task_manager_usage(pdh_gpu_counter_, max_eng)) {
                last_gpu_pct_ = std::max(0, std::min(100, static_cast<int>(std::lround(max_eng))));
                has_last_gpu_pct_ = true;
                out.has_gpu_usage = true;
                out.gpu_usage_pct = last_gpu_pct_;
                out.native_active = true;
            } else if (has_last_gpu_pct_) {
                out.has_gpu_usage = true;
                out.gpu_usage_pct = last_gpu_pct_;
                out.native_active = true;
            }
        }

        // 2. Native GPU Temperature (°C) (+ fallback GPU Usage if PDH GPU Engine unavailable)
        if (nvml_ready_ && nvml_dev_) {
            if (nvml_get_temp_) {
                unsigned int temp = 0;
                if (nvml_get_temp_(nvml_dev_, 0u /* NVML_TEMPERATURE_GPU */, &temp) == 0 && temp > 0 && temp < 150) {
                    out.has_gpu_temp = true;
                    out.gpu_temp_c = static_cast<int>(temp);
                    out.native_active = true;
                }
            }
            if (!out.has_gpu_usage && nvml_get_util_) {
                detail::NvmlUtilization util {};
                if (nvml_get_util_(nvml_dev_, &util) == 0) {
                    out.has_gpu_usage = true;
                    out.gpu_usage_pct = std::max(0, std::min(100, static_cast<int>(util.gpu)));
                    out.native_active = true;
                }
            }
            if (!gpu_name_.empty()) out.gpu_name = gpu_name_;
        } else if (adl_ready_ && adl_ctx_ && adl_adapter_idx_ >= 0) {
            bool got_t = false;
            if (adl_odn_temp_) {
                int milli_c = 0;
                if (adl_odn_temp_(adl_ctx_, adl_adapter_idx_, 1 /* EDGE */, &milli_c) == 0 && milli_c > 0) {
                    int c = static_cast<int>(std::lround(static_cast<double>(milli_c) / 1000.0));
                    if (c >= 10 && c <= 130) {
                        out.has_gpu_temp = true;
                        out.gpu_temp_c = c;
                        got_t = true;
                        out.native_active = true;
                    }
                }
            }
            if (!got_t && adl_od5_temp_) {
                detail::AdlTemperature t {};
                t.size = sizeof(t);
                if (adl_od5_temp_(adl_ctx_, adl_adapter_idx_, 0, &t) == 0 && t.temperature > 0) {
                    int c = static_cast<int>(std::lround(static_cast<double>(t.temperature) / 1000.0));
                    if (c >= 10 && c <= 130) {
                        out.has_gpu_temp = true;
                        out.gpu_temp_c = c;
                        out.native_active = true;
                    }
                }
            }
            if (!out.has_gpu_usage) {
                bool got_u = false;
                if (adl_odn_perf_) {
                    detail::AdlOdNPerformanceStatus ps {};
                    if (adl_odn_perf_(adl_ctx_, adl_adapter_idx_, &ps) == 0) {
                        out.has_gpu_usage = true;
                        out.gpu_usage_pct = std::max(0, std::min(100, ps.gpu_activity_percent));
                        got_u = true;
                        out.native_active = true;
                    }
                }
                if (!got_u && adl_od5_act_) {
                    detail::AdlPmActivity act {};
                    act.size = sizeof(act);
                    if (adl_od5_act_(adl_ctx_, adl_adapter_idx_, &act) == 0) {
                        out.has_gpu_usage = true;
                        out.gpu_usage_pct = std::max(0, std::min(100, act.activity_percent));
                        out.native_active = true;
                    }
                }
            }
            if (!gpu_name_.empty()) out.gpu_name = gpu_name_;
        }

        out.hwinfo_connected = out.native_active;
        return out.hwinfo_connected;
    }

private:
    void prime_cpu_baseline() {
        FILETIME idle {}, kern {}, user {};
        if (GetSystemTimes(&idle, &kern, &user)) {
            prev_idle_ = detail::filetime_u64(idle);
            prev_kern_ = detail::filetime_u64(kern);
            prev_user_ = detail::filetime_u64(user);
            cpu_primed_ = true;
        }
    }

    bool sample_cpu_usage(int& out_pct) {
        FILETIME idle {}, kern {}, user {};
        if (!GetSystemTimes(&idle, &kern, &user)) return false;
        uint64_t ci = detail::filetime_u64(idle);
        uint64_t ck = detail::filetime_u64(kern);
        uint64_t cu = detail::filetime_u64(user);
        if (!cpu_primed_) {
            prev_idle_ = ci;
            prev_kern_ = ck;
            prev_user_ = cu;
            cpu_primed_ = true;
            out_pct = last_cpu_pct_;
            return true;
        }
        uint64_t di = (ci >= prev_idle_) ? (ci - prev_idle_) : 0;
        uint64_t dk = (ck >= prev_kern_) ? (ck - prev_kern_) : 0;
        uint64_t du = (cu >= prev_user_) ? (cu - prev_user_) : 0;
        uint64_t total = dk + du;
        if (total >= 100000ULL) {
            prev_idle_ = ci;
            prev_kern_ = ck;
            prev_user_ = cu;
            double busy = (total > di) ? static_cast<double>(total - di) : 0.0;
            last_cpu_pct_ = std::max(0, std::min(100, static_cast<int>(std::lround((busy * 100.0) / static_cast<double>(total)))));
        }
        out_pct = last_cpu_pct_;
        return true;
    }

    void ensure_initialized() {
        if (init_tried_) return;
        init_tried_ = true;
        init_nvml();
        if (!nvml_ready_) {
            init_adl();
        }
        init_pdh();
    }

    void init_nvml() {
        nvml_mod_ = LoadLibraryW(L"nvml.dll");
        if (!nvml_mod_) {
            wchar_t path[MAX_PATH] {};
            if (GetEnvironmentVariableW(L"ProgramFiles", path, MAX_PATH) > 0) {
                std::wstring p = std::wstring(path) + L"\\NVIDIA Corporation\\NVSMI\\nvml.dll";
                nvml_mod_ = LoadLibraryW(p.c_str());
            }
        }
        if (!nvml_mod_) return;

        auto init_fn = reinterpret_cast<detail::NvmlInitV2Fn>(reinterpret_cast<void*>(GetProcAddress(nvml_mod_, "nvmlInit_v2")));
        nvml_shutdown_ = reinterpret_cast<detail::NvmlShutdownFn>(reinterpret_cast<void*>(GetProcAddress(nvml_mod_, "nvmlShutdown")));
        auto count_fn = reinterpret_cast<detail::NvmlDeviceGetCountV2Fn>(reinterpret_cast<void*>(GetProcAddress(nvml_mod_, "nvmlDeviceGetCount_v2")));
        auto handle_fn = reinterpret_cast<detail::NvmlDeviceGetHandleByIndexV2Fn>(reinterpret_cast<void*>(GetProcAddress(nvml_mod_, "nvmlDeviceGetHandleByIndex_v2")));
        nvml_get_util_ = reinterpret_cast<detail::NvmlDeviceGetUtilizationRatesFn>(reinterpret_cast<void*>(GetProcAddress(nvml_mod_, "nvmlDeviceGetUtilizationRates")));
        nvml_get_temp_ = reinterpret_cast<detail::NvmlDeviceGetTemperatureFn>(reinterpret_cast<void*>(GetProcAddress(nvml_mod_, "nvmlDeviceGetTemperature")));
        auto name_fn = reinterpret_cast<detail::NvmlDeviceGetNameFn>(reinterpret_cast<void*>(GetProcAddress(nvml_mod_, "nvmlDeviceGetName")));

        if (!init_fn || !count_fn || !handle_fn || init_fn() != 0) {
            FreeLibrary(nvml_mod_);
            nvml_mod_ = nullptr;
            return;
        }
        unsigned int count = 0;
        if (count_fn(&count) == 0 && count > 0) {
            void* dev = nullptr;
            if (handle_fn(0, &dev) == 0 && dev) {
                nvml_dev_ = dev;
                nvml_ready_ = true;
                if (name_fn) {
                    char nbuf[96] {};
                    if (name_fn(dev, nbuf, sizeof(nbuf)) == 0 && nbuf[0] != '\0') {
                        gpu_name_ = shorten_gpu_name(nbuf);
                    }
                }
                return;
            }
        }
        if (nvml_shutdown_) nvml_shutdown_();
        FreeLibrary(nvml_mod_);
        nvml_mod_ = nullptr;
    }

    void init_adl() {
        adl_mod_ = LoadLibraryW(L"atiadlxx.dll");
        if (!adl_mod_) adl_mod_ = LoadLibraryW(L"atiadlxy.dll");
        if (!adl_mod_) return;

        auto create_fn = reinterpret_cast<detail::Adl2MainControlCreateFn>(reinterpret_cast<void*>(GetProcAddress(adl_mod_, "ADL2_Main_Control_Create")));
        adl_destroy_ = reinterpret_cast<detail::Adl2MainControlDestroyFn>(reinterpret_cast<void*>(GetProcAddress(adl_mod_, "ADL2_Main_Control_Destroy")));
        auto num_fn = reinterpret_cast<detail::Adl2AdapterNumberOfAdaptersGetFn>(reinterpret_cast<void*>(GetProcAddress(adl_mod_, "ADL2_Adapter_NumberOfAdapters_Get")));
        auto info_fn = reinterpret_cast<detail::Adl2AdapterAdapterInfoGetFn>(reinterpret_cast<void*>(GetProcAddress(adl_mod_, "ADL2_Adapter_AdapterInfo_Get")));
        adl_odn_temp_ = reinterpret_cast<detail::Adl2OverdriveNTempGetFn>(reinterpret_cast<void*>(GetProcAddress(adl_mod_, "ADL2_OverdriveN_Temperature_Get")));
        adl_odn_perf_ = reinterpret_cast<detail::Adl2OverdriveNPerfStatusGetFn>(reinterpret_cast<void*>(GetProcAddress(adl_mod_, "ADL2_OverdriveN_PerformanceStatus_Get")));
        adl_od5_temp_ = reinterpret_cast<detail::Adl2Overdrive5TempGetFn>(reinterpret_cast<void*>(GetProcAddress(adl_mod_, "ADL2_Overdrive5_Temperature_Get")));
        adl_od5_act_ = reinterpret_cast<detail::Adl2Overdrive5ActivityGetFn>(reinterpret_cast<void*>(GetProcAddress(adl_mod_, "ADL2_Overdrive5_CurrentActivity_Get")));

        if (!create_fn || !adl_destroy_ || !num_fn || !info_fn || create_fn(&detail::adl_malloc, 1, &adl_ctx_) != 0 || !adl_ctx_) {
            FreeLibrary(adl_mod_);
            adl_mod_ = nullptr;
            return;
        }
        int num = 0;
        if (num_fn(adl_ctx_, &num) == 0 && num > 0 && num < 64) {
            std::vector<detail::AdlAdapterInfo> infos(static_cast<size_t>(num));
            if (info_fn(adl_ctx_, infos.data(), static_cast<int>(infos.size() * sizeof(detail::AdlAdapterInfo))) == 0) {
                for (const auto& ai : infos) {
                    if (ai.present && ai.vendor_id == 1002) {
                        adl_adapter_idx_ = ai.adapter_index;
                        gpu_name_ = shorten_gpu_name(ai.adapter_name);
                        adl_ready_ = true;
                        return;
                    }
                }
            }
        }
        adl_destroy_(adl_ctx_);
        adl_ctx_ = nullptr;
        FreeLibrary(adl_mod_);
        adl_mod_ = nullptr;
    }

    void init_pdh() {
        pdh_mod_ = LoadLibraryW(L"pdh.dll");
        if (!pdh_mod_) return;
        auto open_fn = reinterpret_cast<detail::PdhOpenQueryWFn>(reinterpret_cast<void*>(GetProcAddress(pdh_mod_, "PdhOpenQueryW")));
        pdh_close_ = reinterpret_cast<detail::PdhCloseQueryFn>(reinterpret_cast<void*>(GetProcAddress(pdh_mod_, "PdhCloseQuery")));
        auto add_fn = reinterpret_cast<detail::PdhAddEnglishCounterWFn>(reinterpret_cast<void*>(GetProcAddress(pdh_mod_, "PdhAddEnglishCounterW")));
        pdh_collect_ = reinterpret_cast<detail::PdhCollectQueryDataFn>(reinterpret_cast<void*>(GetProcAddress(pdh_mod_, "PdhCollectQueryData")));
        pdh_get_val_ = reinterpret_cast<detail::PdhGetFormattedCounterValueFn>(reinterpret_cast<void*>(GetProcAddress(pdh_mod_, "PdhGetFormattedCounterValue")));
        pdh_get_array_ = reinterpret_cast<detail::PdhGetFormattedCounterArrayWFn>(reinterpret_cast<void*>(GetProcAddress(pdh_mod_, "PdhGetFormattedCounterArrayW")));

        if (!open_fn || !pdh_close_ || !add_fn || !pdh_collect_ || !pdh_get_val_ || !pdh_get_array_) {
            FreeLibrary(pdh_mod_);
            pdh_mod_ = nullptr;
            return;
        }
        if (open_fn(nullptr, 0, &pdh_query_) != 0 || !pdh_query_) {
            FreeLibrary(pdh_mod_);
            pdh_mod_ = nullptr;
            return;
        }
        bool any = false;
        if (add_fn(pdh_query_, L"\\Processor Information(_Total)\\% Processor Utility", 0, &pdh_cpu_counter_) == 0) {
            any = true;
        }
        if (add_fn(pdh_query_, L"\\GPU Engine(*)\\Utilization Percentage", 0, &pdh_gpu_counter_) == 0) {
            any = true;
        }
        if (any) {
            pdh_collect_(pdh_query_);
            pdh_ready_ = true;
        } else {
            pdh_close_(pdh_query_);
            pdh_query_ = nullptr;
            FreeLibrary(pdh_mod_);
            pdh_mod_ = nullptr;
        }
    }

    bool read_pdh_gpu_task_manager_usage(detail::PdhHCounter counter, double& out_max_pct) {
        if (!counter || !pdh_get_array_) return false;
        DWORD buf_sz = 0;
        DWORD count = 0;
        LONG st = pdh_get_array_(counter, detail::kPdhFmtDouble, &buf_sz, &count, nullptr);
        if (static_cast<DWORD>(st) != detail::kPdhMoreData || buf_sz == 0) return false;
        std::vector<uint8_t> mem(buf_sz);
        auto* items = reinterpret_cast<detail::PdhFmtCounterValueItemW*>(mem.data());
        st = pdh_get_array_(counter, detail::kPdhFmtDouble, &buf_sz, &count, items);
        if (st != 0 || count == 0) return false;

        std::map<std::wstring, double> engine_sums;
        bool saw_valid = false;
        for (DWORD i = 0; i < count; ++i) {
            DWORD cs = items[i].FmtValue.status;
            if (cs != detail::kPdhCstatusValid && cs != detail::kPdhCstatusNewData) continue;
            double v = items[i].FmtValue.double_val;
            if (!std::isfinite(v)) continue;
            saw_valid = true;
            if (v > 0.0) {
                engine_sums[detail::extract_gpu_engine_key(items[i].szName)] += v;
            }
        }
        if (!saw_valid) return false;
        double max_eng = 0.0;
        for (const auto& kv : engine_sums) {
            if (kv.second > max_eng) max_eng = kv.second;
        }
        out_max_pct = std::max(0.0, std::min(100.0, max_eng));
        return true;
    }

    static std::string shorten_gpu_name(const char* raw) {
        if (!raw || !*raw) return "";
        std::string s(raw);
        for (const char* prefix : {"NVIDIA GeForce ", "AMD Radeon(TM) ", "AMD Radeon ", "Intel(R) "}) {
            size_t len = std::strlen(prefix);
            if (s.rfind(prefix, 0) == 0 && s.size() > len) {
                s.erase(0, len);
                break;
            }
        }
        if (s.size() > 24) s.resize(24);
        return s;
    }

    bool init_tried_ = false;
    bool cpu_primed_ = false;
    uint64_t prev_idle_ = 0;
    uint64_t prev_kern_ = 0;
    uint64_t prev_user_ = 0;
    int last_cpu_pct_ = 0;
    int last_gpu_pct_ = 0;
    bool has_last_gpu_pct_ = false;

    HMODULE nvml_mod_ = nullptr;
    void* nvml_dev_ = nullptr;
    bool nvml_ready_ = false;
    detail::NvmlShutdownFn nvml_shutdown_ = nullptr;
    detail::NvmlDeviceGetUtilizationRatesFn nvml_get_util_ = nullptr;
    detail::NvmlDeviceGetTemperatureFn nvml_get_temp_ = nullptr;

    HMODULE adl_mod_ = nullptr;
    void* adl_ctx_ = nullptr;
    int adl_adapter_idx_ = -1;
    bool adl_ready_ = false;
    detail::Adl2MainControlDestroyFn adl_destroy_ = nullptr;
    detail::Adl2OverdriveNTempGetFn adl_odn_temp_ = nullptr;
    detail::Adl2OverdriveNPerfStatusGetFn adl_odn_perf_ = nullptr;
    detail::Adl2Overdrive5TempGetFn adl_od5_temp_ = nullptr;
    detail::Adl2Overdrive5ActivityGetFn adl_od5_act_ = nullptr;

    HMODULE pdh_mod_ = nullptr;
    detail::PdhHQuery pdh_query_ = nullptr;
    detail::PdhHCounter pdh_cpu_counter_ = nullptr;
    detail::PdhHCounter pdh_gpu_counter_ = nullptr;
    bool pdh_ready_ = false;
    detail::PdhCloseQueryFn pdh_close_ = nullptr;
    detail::PdhCollectQueryDataFn pdh_collect_ = nullptr;
    detail::PdhGetFormattedCounterValueFn pdh_get_val_ = nullptr;
    detail::PdhGetFormattedCounterArrayWFn pdh_get_array_ = nullptr;

    std::string gpu_name_;
};

} // namespace win_hw
} // namespace piko
