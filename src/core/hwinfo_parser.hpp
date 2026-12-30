#pragma once

#include "types.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace piko {

// HWiNFO Shared Memory v2 binary ABI ("Global\\HWiNFO_SENS_SM2")
#pragma pack(push, 1)
struct HwinfoSharedMemHeader {
    uint32_t signature;               // 'HWiS' (0x53695748 on little-endian)
    uint32_t version;
    uint32_t revision;
    int64_t poll_time;
    uint32_t offset_sensor_section;
    uint32_t size_sensor_element;
    uint32_t num_sensor_elements;
    uint32_t offset_reading_section;
    uint32_t size_reading_element;
    uint32_t num_reading_elements;
};

struct HwinfoSensorElementBase {
    uint32_t sensor_id;
    uint32_t sensor_inst;
    char name_orig[128];
    char name_user[128];
};

struct HwinfoReadingElementBase {
    uint32_t reading_type; // 1=TEMP, 2=VOLT, 3=FAN, 4=CURRENT, 5=POWER, 6=CLOCK, 7=USAGE, 8=OTHER
    uint32_t sensor_index;
    uint32_t reading_id;
    char label_orig[128];
    char label_user[128];
    char unit[16];
    double value;
    double value_min;
    double value_max;
    double value_avg;
};
#pragma pack(pop)

inline constexpr uint32_t kHwinfoMagic = 0x53695748u; // "HWiS" little-endian
inline constexpr uint32_t kHwinfoTypeTemp = 1u;
inline constexpr uint32_t kHwinfoTypeUsage = 7u;

namespace hwinfo_detail {

inline std::string fixed_cstr(const char* buf, size_t max_len) {
    size_t n = 0;
    while (n < max_len && buf[n] != '\0') ++n;
    return std::string(buf, n);
}

inline std::string to_lower_ascii(std::string s) {
    for (char& ch : s) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return s;
}

inline bool contains(const std::string& hay, const char* needle) {
    return hay.find(needle) != std::string::npos;
}

inline bool is_cpu_sensor(const std::string& low_sensor) {
    if (contains(low_sensor, "gpu") || contains(low_sensor, "nvidia") ||
        contains(low_sensor, "geforce") || contains(low_sensor, "radeon rx") ||
        contains(low_sensor, "drive") || contains(low_sensor, "nvme") ||
        contains(low_sensor, "ssd") || contains(low_sensor, "network") ||
        contains(low_sensor, "battery")) {
        return false;
    }
    return contains(low_sensor, "cpu") || contains(low_sensor, "ryzen") ||
           contains(low_sensor, "intel core") || contains(low_sensor, "xeon") ||
           contains(low_sensor, "threadripper") || contains(low_sensor, "athlon") ||
           contains(low_sensor, "dts") || contains(low_sensor, "enhanced");
}

inline bool is_gpu_sensor(const std::string& low_sensor) {
    return contains(low_sensor, "gpu") || contains(low_sensor, "nvidia") ||
           contains(low_sensor, "geforce") || contains(low_sensor, "rtx") ||
           contains(low_sensor, "gtx") || contains(low_sensor, "radeon") ||
           contains(low_sensor, "intel arc") || contains(low_sensor, "arc ") ||
           contains(low_sensor, "quadro") || contains(low_sensor, "graphics");
}

inline bool is_discrete_gpu_sensor(const std::string& low_sensor) {
    if (contains(low_sensor, "uhd graphics") || contains(low_sensor, "hd graphics") ||
        contains(low_sensor, "iris") || contains(low_sensor, "radeon(tm) graphics") ||
        contains(low_sensor, "apu") || contains(low_sensor, "igpu")) {
        return false;
    }
    return contains(low_sensor, "nvidia") || contains(low_sensor, "geforce") ||
           contains(low_sensor, "rtx") || contains(low_sensor, "gtx") ||
           contains(low_sensor, "rx ") || contains(low_sensor, "radeon rx") ||
           contains(low_sensor, "quadro") || contains(low_sensor, "intel arc");
}

} // namespace hwinfo_detail

inline bool parse_hwinfo_shared_mem(const uint8_t* data, size_t len, HardwareStats& out) {
    out = HardwareStats{};
    if (!data || len < sizeof(HwinfoSharedMemHeader)) return false;

    HwinfoSharedMemHeader hdr {};
    std::memcpy(&hdr, data, sizeof(hdr));
    if (hdr.signature != kHwinfoMagic && std::memcmp(data, "HWiS", 4) != 0) {
        return false;
    }
    if (hdr.size_sensor_element < sizeof(HwinfoSensorElementBase) ||
        hdr.size_reading_element < sizeof(HwinfoReadingElementBase)) {
        return false;
    }
    if (hdr.num_sensor_elements > 4096 || hdr.num_reading_elements > 32768) {
        return false;
    }

    std::vector<std::string> sensor_names;
    std::vector<std::string> sensor_low;
    sensor_names.reserve(hdr.num_sensor_elements);
    sensor_low.reserve(hdr.num_sensor_elements);

    for (uint32_t i = 0; i < hdr.num_sensor_elements; ++i) {
        uint64_t off = static_cast<uint64_t>(hdr.offset_sensor_section) +
                       static_cast<uint64_t>(i) * static_cast<uint64_t>(hdr.size_sensor_element);
        if (off + sizeof(HwinfoSensorElementBase) > len) break;
        HwinfoSensorElementBase se {};
        std::memcpy(&se, data + off, sizeof(se));
        std::string orig = hwinfo_detail::fixed_cstr(se.name_orig, sizeof(se.name_orig));
        std::string user = hwinfo_detail::fixed_cstr(se.name_user, sizeof(se.name_user));
        std::string display = user.empty() ? orig : user;
        sensor_names.push_back(display);
        sensor_low.push_back(hwinfo_detail::to_lower_ascii(orig + " " + user));
    }

    int best_cpu_usage_score = 0;
    int best_cpu_temp_score = 0;
    int best_gpu_usage_score = 0;
    int best_gpu_temp_score = 0;
    double best_cpu_usage = 0.0;
    double best_cpu_temp = 0.0;
    double best_gpu_usage = 0.0;
    double best_gpu_temp = 0.0;
    std::string cpu_sname;
    std::string gpu_sname;

    for (uint32_t i = 0; i < hdr.num_reading_elements; ++i) {
        uint64_t off = static_cast<uint64_t>(hdr.offset_reading_section) +
                       static_cast<uint64_t>(i) * static_cast<uint64_t>(hdr.size_reading_element);
        if (off + sizeof(HwinfoReadingElementBase) > len) break;

        HwinfoReadingElementBase re {};
        std::memcpy(&re, data + off, sizeof(re));
        if (!std::isfinite(re.value)) continue;
        if (re.reading_type != kHwinfoTypeTemp && re.reading_type != kHwinfoTypeUsage) continue;

        const std::string& slow = (re.sensor_index < sensor_low.size()) ? sensor_low[re.sensor_index] : std::string();
        const std::string& sdisp = (re.sensor_index < sensor_names.size()) ? sensor_names[re.sensor_index] : std::string();

        std::string l_orig = hwinfo_detail::to_lower_ascii(hwinfo_detail::fixed_cstr(re.label_orig, sizeof(re.label_orig)));
        std::string l_user = hwinfo_detail::to_lower_ascii(hwinfo_detail::fixed_cstr(re.label_user, sizeof(re.label_user)));
        std::string lbl = l_orig.empty() ? l_user : l_orig;
        if (lbl.empty()) continue;

        bool cpu_s = hwinfo_detail::is_cpu_sensor(slow);
        bool gpu_s = hwinfo_detail::is_gpu_sensor(slow);
        bool dgpu_s = gpu_s && hwinfo_detail::is_discrete_gpu_sensor(slow);

        if (re.reading_type == kHwinfoTypeUsage) {
            if (re.value < 0.0 || re.value > 100.5) continue;

            // CPU Usage
            if (!gpu_s && (cpu_s || hwinfo_detail::contains(lbl, "cpu"))) {
                int sc = 0;
                if (lbl == "total cpu usage") sc = 100;
                else if (hwinfo_detail::contains(lbl, "total cpu usage") || lbl == "cpu usage" || lbl == "cpu total") sc = 92;
                else if (hwinfo_detail::contains(lbl, "cpu usage") || hwinfo_detail::contains(lbl, "cpu utilization")) sc = 80;
                else if (hwinfo_detail::contains(lbl, "max cpu/thread usage") || hwinfo_detail::contains(lbl, "cpu utility")) sc = 55;
                if (sc > best_cpu_usage_score) {
                    best_cpu_usage_score = sc;
                    best_cpu_usage = re.value;
                    if (cpu_sname.empty()) cpu_sname = sdisp;
                }
            }

            // GPU Usage
            if (gpu_s || hwinfo_detail::contains(lbl, "gpu")) {
                int sc = 0;
                if (lbl == "gpu core load") sc = 100;
                else if (lbl == "gpu utilization" || lbl == "gpu d3d usage") sc = 94;
                else if (hwinfo_detail::contains(lbl, "gpu core load") || hwinfo_detail::contains(lbl, "gpu usage")) sc = 88;
                else if (hwinfo_detail::contains(lbl, "d3d 3d") || hwinfo_detail::contains(lbl, "gpu compute")) sc = 65;
                if (sc > 0 && dgpu_s) sc += 25;
                if (sc > best_gpu_usage_score) {
                    best_gpu_usage_score = sc;
                    best_gpu_usage = re.value;
                    gpu_sname = sdisp;
                }
            }
        } else if (re.reading_type == kHwinfoTypeTemp) {
            if (re.value <= 0.0 || re.value > 140.0) continue;

            // CPU Temp
            if (!gpu_s && (cpu_s || hwinfo_detail::contains(lbl, "cpu"))) {
                bool bad = hwinfo_detail::contains(lbl, "distance to tjmax") ||
                           hwinfo_detail::contains(lbl, "limit") ||
                           hwinfo_detail::contains(lbl, "vrm") ||
                           hwinfo_detail::contains(lbl, "mos") ||
                           hwinfo_detail::contains(lbl, "pch") ||
                           hwinfo_detail::contains(lbl, "motherboard");
                if (!bad) {
                    int sc = 0;
                    if (hwinfo_detail::contains(lbl, "tctl/tdie") || lbl == "cpu package") sc = 100;
                    else if (hwinfo_detail::contains(lbl, "cpu package") || hwinfo_detail::contains(lbl, "cpu (tdie)") || lbl == "cpu die (average)") sc = 94;
                    else if (hwinfo_detail::contains(lbl, "core max") || hwinfo_detail::contains(lbl, "core temperatures") || hwinfo_detail::contains(lbl, "tctl")) sc = 86;
                    else if (lbl == "cpu" || hwinfo_detail::contains(lbl, "cpu temperature") || hwinfo_detail::contains(lbl, "cpu temp")) sc = 78;
                    else if (hwinfo_detail::contains(lbl, "core 0") || hwinfo_detail::contains(lbl, "ccd1")) sc = 60;
                    if (sc > best_cpu_temp_score) {
                        best_cpu_temp_score = sc;
                        best_cpu_temp = re.value;
                        cpu_sname = sdisp;
                    }
                }
            }

            // GPU Temp
            if (gpu_s || hwinfo_detail::contains(lbl, "gpu")) {
                bool is_secondary = hwinfo_detail::contains(lbl, "hot spot") ||
                                    hwinfo_detail::contains(lbl, "hotspot") ||
                                    hwinfo_detail::contains(lbl, "memory") ||
                                    hwinfo_detail::contains(lbl, "junction") ||
                                    hwinfo_detail::contains(lbl, "vrm") ||
                                    hwinfo_detail::contains(lbl, "limit") ||
                                    hwinfo_detail::contains(lbl, "throttle");
                int sc = 0;
                if (lbl == "gpu temperature" || lbl == "gpu core temperature") sc = 100;
                else if (hwinfo_detail::contains(lbl, "gpu temperature") && !is_secondary) sc = 94;
                else if ((hwinfo_detail::contains(lbl, "gpu thermal diode") || hwinfo_detail::contains(lbl, "gpu core")) && !is_secondary) sc = 84;
                else if (gpu_s && hwinfo_detail::contains(lbl, "temp") && !is_secondary) sc = 72;
                else if (hwinfo_detail::contains(lbl, "gpu hot spot") || hwinfo_detail::contains(lbl, "gpu hotspot")) sc = 45;
                if (sc > 0 && dgpu_s) sc += 25;
                if (sc > best_gpu_temp_score) {
                    best_gpu_temp_score = sc;
                    best_gpu_temp = re.value;
                    gpu_sname = sdisp;
                }
            }
        }
    }

    out.hwinfo_connected = true;
    if (best_cpu_usage_score > 0) {
        out.has_cpu_usage = true;
        out.cpu_usage_pct = std::max(0, std::min(100, static_cast<int>(std::lround(best_cpu_usage))));
    }
    if (best_cpu_temp_score > 0) {
        out.has_cpu_temp = true;
        out.cpu_temp_c = std::max(0, std::min(140, static_cast<int>(std::lround(best_cpu_temp))));
    }
    if (best_gpu_usage_score > 0) {
        out.has_gpu_usage = true;
        out.gpu_usage_pct = std::max(0, std::min(100, static_cast<int>(std::lround(best_gpu_usage))));
    }
    if (best_gpu_temp_score > 0) {
        out.has_gpu_temp = true;
        out.gpu_temp_c = std::max(0, std::min(140, static_cast<int>(std::lround(best_gpu_temp))));
    }
    out.cpu_sensor_name = std::move(cpu_sname);
    out.gpu_sensor_name = std::move(gpu_sname);
    return true;
}

} // namespace piko
