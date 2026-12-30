#pragma once

#include "../../core/types.hpp"

#include <windows.h>
#include <objbase.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace piko {
namespace win_smtc {

using PikoHString = void*;

struct WinRtComBase {
    using FnRoInitialize = HRESULT(WINAPI*)(int init_type);
    using FnRoUninitialize = void(WINAPI*)();
    using FnRoGetActivationFactory = HRESULT(WINAPI*)(PikoHString activatable_class_id, REFIID iid, void** factory);
    using FnWindowsCreateString = HRESULT(WINAPI*)(LPCWSTR source, UINT32 length, PikoHString* string);
    using FnWindowsDeleteString = HRESULT(WINAPI*)(PikoHString string);
    using FnWindowsGetStringRawBuffer = PCWSTR(WINAPI*)(PikoHString string, UINT32* length);

    HMODULE mod = nullptr;
    FnRoInitialize ro_init = nullptr;
    FnRoUninitialize ro_uninit = nullptr;
    FnRoGetActivationFactory ro_get_factory = nullptr;
    FnWindowsCreateString create_str = nullptr;
    FnWindowsDeleteString delete_str = nullptr;
    FnWindowsGetStringRawBuffer get_raw = nullptr;
    bool ok = false;

    WinRtComBase() {
        mod = LoadLibraryW(L"combase.dll");
        if (!mod) return;
        ro_init = reinterpret_cast<FnRoInitialize>(reinterpret_cast<void*>(GetProcAddress(mod, "RoInitialize")));
        ro_uninit = reinterpret_cast<FnRoUninitialize>(reinterpret_cast<void*>(GetProcAddress(mod, "RoUninitialize")));
        ro_get_factory = reinterpret_cast<FnRoGetActivationFactory>(reinterpret_cast<void*>(GetProcAddress(mod, "RoGetActivationFactory")));
        create_str = reinterpret_cast<FnWindowsCreateString>(reinterpret_cast<void*>(GetProcAddress(mod, "WindowsCreateString")));
        delete_str = reinterpret_cast<FnWindowsDeleteString>(reinterpret_cast<void*>(GetProcAddress(mod, "WindowsDeleteString")));
        get_raw = reinterpret_cast<FnWindowsGetStringRawBuffer>(reinterpret_cast<void*>(GetProcAddress(mod, "WindowsGetStringRawBuffer")));
        ok = (ro_init && ro_get_factory && create_str && delete_str && get_raw);
    }
};

inline const WinRtComBase& rt_api() {
    static WinRtComBase api;
    return api;
}

struct ScopedRoInit {
    bool should_uninit = false;
    ScopedRoInit() {
        const auto& api = rt_api();
        if (!api.ro_init) return;
        HRESULT hr = api.ro_init(1 /* RO_INIT_MULTITHREADED */);
        should_uninit = (hr == S_OK || hr == S_FALSE);
    }
    ~ScopedRoInit() {
        if (should_uninit && rt_api().ro_uninit) {
            rt_api().ro_uninit();
        }
    }
};

struct ScopedHString {
    PikoHString h = nullptr;
    ScopedHString() = default;
    explicit ScopedHString(const wchar_t* s) {
        if (s && rt_api().create_str) {
            rt_api().create_str(s, static_cast<UINT32>(wcslen(s)), &h);
        }
    }
    ~ScopedHString() { reset(); }
    void reset() {
        if (h && rt_api().delete_str) {
            rt_api().delete_str(h);
        }
        h = nullptr;
    }
    std::string to_utf8() const {
        if (!h || !rt_api().get_raw) return "";
        UINT32 len = 0;
        PCWSTR raw = rt_api().get_raw(h, &len);
        if (!raw || len == 0) return "";
        int n = WideCharToMultiByte(CP_UTF8, 0, raw, static_cast<int>(len), nullptr, 0, nullptr, nullptr);
        if (n <= 0) return "";
        std::string out(static_cast<size_t>(n), '\0');
        WideCharToMultiByte(CP_UTF8, 0, raw, static_cast<int>(len), &out[0], n, nullptr, nullptr);
        return out;
    }
};

template <typename T>
struct ComPtr {
    T* p = nullptr;
    ComPtr() = default;
    ~ComPtr() { reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    void reset(T* np = nullptr) {
        if (p) p->Release();
        p = np;
    }
    T** put() {
        reset();
        return &p;
    }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

// Verified WinRT IIDs
inline constexpr GUID kIidIAsyncInfo =
    {0x00000036, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
inline constexpr GUID kIidIGSMTCSessionManagerStatics =
    {0x2050C4EE, 0x11A0, 0x57DE, {0xAE, 0xD7, 0xC9, 0x7C, 0x70, 0x33, 0x82, 0x45}};
inline constexpr GUID kIidIGSMTCSessionManager =
    {0xCACE8EAC, 0xE86E, 0x504A, {0xAB, 0x31, 0x5F, 0xF8, 0xFF, 0x1B, 0xCE, 0x49}};
inline constexpr GUID kIidIGSMTCSession =
    {0x7148C835, 0x9B14, 0x5AE2, {0xAB, 0x85, 0xDC, 0x9B, 0xC1, 0x4E, 0x1A, 0x8A}};
inline constexpr GUID kIidIGSMTCMediaProperties =
    {0x68856CF6, 0xADB4, 0x54B2, {0xAC, 0x16, 0x05, 0x83, 0x79, 0x07, 0xAC, 0xB6}};
inline constexpr GUID kIidIGSMTCPlaybackInfo =
    {0x94B4B6CF, 0xE8BA, 0x51AD, {0x87, 0xA7, 0xC1, 0x0A, 0xDE, 0x10, 0x61, 0x27}};
inline constexpr GUID kIidIGSMTCTimelineProperties =
    {0xEDE34136, 0x6F25, 0x588D, {0x8E, 0xCF, 0xEA, 0x5B, 0x67, 0x35, 0xAA, 0xA5}};
inline constexpr GUID kIidIRandomAccessStreamReference =
    {0x33EE3134, 0x1DD6, 0x4E3A, {0x80, 0x67, 0xD1, 0xC1, 0x62, 0xE8, 0x64, 0x2B}};
inline constexpr GUID kIidIRandomAccessStream =
    {0x905A0FE1, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};
inline constexpr GUID kIidIInputStream =
    {0x905A0FE2, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};
inline constexpr GUID kIidIBufferFactory =
    {0x71AF914D, 0xC10F, 0x484B, {0xBC, 0x50, 0x14, 0xBC, 0x62, 0x3B, 0x3A, 0x27}};
inline constexpr GUID kIidIBuffer =
    {0x905A0FE0, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};
inline constexpr GUID kIidIBufferByteAccess =
    {0x905A0FEF, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};

struct IInspectableAbi : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetIids(ULONG* iid_count, GUID** iids) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRuntimeClassName(PikoHString* class_name) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTrustLevel(int* trust_level) = 0;
};

struct IAsyncInfoAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_Id(UINT32* id) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Status(int32_t* status) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ErrorCode(HRESULT* error_code) = 0;
    virtual HRESULT STDMETHODCALLTYPE Cancel() = 0;
    virtual HRESULT STDMETHODCALLTYPE Close() = 0;
};

template <typename T>
struct IAsyncOperationAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE put_Completed(void* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(void** handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(T* results) = 0;
};

template <typename T>
struct IAsyncOperationWithProgressAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE put_Progress(void* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Progress(void** handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Completed(void* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(void** handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(T* results) = 0;
};

template <typename T>
struct IVectorViewAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE GetAt(UINT32 index, T* item) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(UINT32* size) = 0;
};

struct IBufferAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_Capacity(UINT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Length(UINT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Length(UINT32 value) = 0;
};

struct IBufferFactoryAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE Create(UINT32 capacity, IBufferAbi** value) = 0;
};

struct IBufferByteAccessAbi : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Buffer(uint8_t** value) = 0;
};

struct IInputStreamAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE ReadAsync(
        IBufferAbi* buffer,
        UINT32 count,
        UINT32 options,
        IAsyncOperationWithProgressAbi<IBufferAbi*>** operation) = 0;
};

struct IRandomAccessStreamAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_Size(UINT64* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Size(UINT64 value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetInputStreamAt(UINT64 position, IInputStreamAbi** stream) = 0;
};

struct IRandomAccessStreamReferenceAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE OpenReadAsync(IAsyncOperationAbi<IRandomAccessStreamAbi*>** operation) = 0;
};

struct IGSMTCTimelinePropertiesAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_StartTime(INT64* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_EndTime(INT64* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MinSeekTime(INT64* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MaxSeekTime(INT64* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Position(INT64* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_LastUpdatedTime(INT64* value) = 0;
};

struct IGSMTCPlaybackInfoAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_Controls(IInspectableAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_PlaybackStatus(INT32* value) = 0;
};

struct IGSMTCMediaPropertiesAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_Title(PikoHString* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Subtitle(PikoHString* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AlbumArtist(PikoHString* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Artist(PikoHString* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AlbumTitle(PikoHString* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_TrackNumber(INT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Genres(IInspectableAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AlbumTrackCount(INT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_PlaybackType(IInspectableAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Thumbnail(IRandomAccessStreamReferenceAbi** value) = 0;
};

struct IGSMTCSessionAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE get_SourceAppUserModelId(PikoHString* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetMediaPropertiesAsync(IAsyncOperationAbi<IGSMTCMediaPropertiesAbi*>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTimelineProperties(IGSMTCTimelinePropertiesAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPlaybackInfo(IGSMTCPlaybackInfoAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryPlayAsync(IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryPauseAsync(IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryStopAsync(IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryRecordAsync(IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryFastForwardAsync(IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryRewindAsync(IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TrySkipNextAsync(IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TrySkipPreviousAsync(IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryChangeChannelUpAsync(IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryChangeChannelDownAsync(IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryTogglePlayPauseAsync(IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryChangeAutoRepeatModeAsync(INT32 mode, IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryChangePlaybackRateAsync(double rate, IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryChangeShuffleActiveAsync(uint8_t shuffle, IAsyncOperationAbi<uint8_t>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryChangePlaybackPositionAsync(INT64 position_ticks, IAsyncOperationAbi<uint8_t>** op) = 0;
};

struct IGSMTCSessionManagerAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE GetCurrentSession(IGSMTCSessionAbi** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSessions(IVectorViewAbi<IGSMTCSessionAbi*>** value) = 0;
};

struct IGSMTCSessionManagerStaticsAbi : public IInspectableAbi {
    virtual HRESULT STDMETHODCALLTYPE RequestAsync(IAsyncOperationAbi<IGSMTCSessionManagerAbi*>** op) = 0;
};

inline bool wait_async_info(IInspectableAbi* op_insp, int timeout_ms = 2500) {
    if (!op_insp) return false;
    ComPtr<IAsyncInfoAbi> info;
    if (FAILED(op_insp->QueryInterface(kIidIAsyncInfo, reinterpret_cast<void**>(info.put()))) || !info) {
        return false;
    }
    int waited = 0;
    int32_t st = 0;
    while (waited < timeout_ms) {
        if (FAILED(info->get_Status(&st))) return false;
        if (st == 1) return true; // Completed
        if (st != 0) return false; // Canceled or Error
        Sleep(2);
        waited += 2;
    }
    return false;
}

template <typename T>
bool await_op(IAsyncOperationAbi<T>* op, T& out_res, int timeout_ms = 2500) {
    if (!op) return false;
    if (!wait_async_info(op, timeout_ms)) return false;
    return SUCCEEDED(op->GetResults(&out_res));
}

template <typename T>
bool await_op_progress(IAsyncOperationWithProgressAbi<T>* op, T& out_res, int timeout_ms = 2500) {
    if (!op) return false;
    if (!wait_async_info(op, timeout_ms)) return false;
    return SUCCEEDED(op->GetResults(&out_res));
}

inline bool acquire_manager(ComPtr<IGSMTCSessionManagerAbi>& out_mgr) {
    const auto& api = rt_api();
    if (!api.ok) return false;
    ScopedHString cls(L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager");
    if (!cls.h) return false;
    ComPtr<IGSMTCSessionManagerStaticsAbi> statics;
    if (FAILED(api.ro_get_factory(cls.h, kIidIGSMTCSessionManagerStatics, reinterpret_cast<void**>(statics.put()))) || !statics) {
        return false;
    }
    ComPtr<IAsyncOperationAbi<IGSMTCSessionManagerAbi*>> op;
    if (FAILED(statics->RequestAsync(op.put())) || !op) return false;
    IGSMTCSessionManagerAbi* raw = nullptr;
    if (!await_op(op.p, raw, 2500) || !raw) return false;
    out_mgr.reset(raw);
    return true;
}

inline std::string friendly_player_name(const std::string& app_id) {
    std::string s = app_id;
    size_t bang = s.find('!');
    if (bang != std::string::npos) s.resize(bang);
    size_t dot = s.rfind('.');
    if (dot != std::string::npos && s.substr(dot) == ".exe") s.resize(dot);

    std::string low = s;
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    if (low.find("spotify") != std::string::npos) return "Spotify";
    if (low.find("applemusic") != std::string::npos) return "Apple Music";
    if (low.find("chrome") != std::string::npos) return "Chrome";
    if (low.find("msedge") != std::string::npos || low == "edge") return "Edge";
    if (low.find("brave") != std::string::npos) return "Brave";
    if (low.find("firefox") != std::string::npos) return "Firefox";
    if (low.find("opera") != std::string::npos) return "Opera";
    if (low.find("vlc") != std::string::npos) return "VLC";
    if (low.find("tidal") != std::string::npos) return "TIDAL";
    if (low.find("zune") != std::string::npos) return "Media Player";
    return s.empty() ? "Media" : s;
}

inline bool pick_best_session(IGSMTCSessionManagerAbi* mgr, ComPtr<IGSMTCSessionAbi>& out_sess, INT32& out_status) {
    if (!mgr) return false;
    out_status = 0;

    ComPtr<IVectorViewAbi<IGSMTCSessionAbi*>> list;
    if (SUCCEEDED(mgr->GetSessions(list.put())) && list) {
        UINT32 count = 0;
        if (SUCCEEDED(list->get_Size(&count)) && count > 0) {
            ComPtr<IGSMTCSessionAbi> first_sess;
            INT32 first_status = 0;
            for (UINT32 i = 0; i < count; ++i) {
                ComPtr<IGSMTCSessionAbi> cand;
                if (FAILED(list->GetAt(i, cand.put())) || !cand) continue;
                INT32 st = 0;
                ComPtr<IGSMTCPlaybackInfoAbi> pinfo;
                if (SUCCEEDED(cand->GetPlaybackInfo(pinfo.put())) && pinfo) {
                    pinfo->get_PlaybackStatus(&st);
                }
                if (st == 4) { // Playing
                    out_sess.reset(cand.p);
                    cand.p = nullptr;
                    out_status = st;
                    return true;
                }
                if (!first_sess) {
                    first_sess.reset(cand.p);
                    cand.p = nullptr;
                    first_status = st;
                }
            }
            if (first_sess) {
                out_sess.reset(first_sess.p);
                first_sess.p = nullptr;
                out_status = first_status;
                return true;
            }
        }
    }

    ComPtr<IGSMTCSessionAbi> cur;
    if (SUCCEEDED(mgr->GetCurrentSession(cur.put())) && cur) {
        INT32 st = 0;
        ComPtr<IGSMTCPlaybackInfoAbi> pinfo;
        if (SUCCEEDED(cur->GetPlaybackInfo(pinfo.put())) && pinfo) {
            pinfo->get_PlaybackStatus(&st);
        }
        out_sess.reset(cur.p);
        cur.p = nullptr;
        out_status = st;
        return true;
    }
    return false;
}

inline void read_thumbnail_bytes(IRandomAccessStreamReferenceAbi* thumb_ref, std::vector<uint8_t>& out_bytes) {
    out_bytes.clear();
    if (!thumb_ref || !rt_api().ok) return;

    ComPtr<IAsyncOperationAbi<IRandomAccessStreamAbi*>> open_op;
    if (FAILED(thumb_ref->OpenReadAsync(open_op.put())) || !open_op) return;
    IRandomAccessStreamAbi* raw_stream = nullptr;
    if (!await_op(open_op.p, raw_stream, 1500) || !raw_stream) return;

    ComPtr<IRandomAccessStreamAbi> stream_with_ct;
    stream_with_ct.reset(raw_stream);

    ComPtr<IRandomAccessStreamAbi> ras;
    if (FAILED(stream_with_ct->QueryInterface(kIidIRandomAccessStream, reinterpret_cast<void**>(ras.put()))) || !ras) {
        return;
    }
    UINT64 sz = 0;
    if (FAILED(ras->get_Size(&sz)) || sz == 0 || sz > 2 * 1024 * 1024) return;

    ComPtr<IInputStreamAbi> inp;
    if (FAILED(ras->GetInputStreamAt(0, inp.put())) || !inp) {
        stream_with_ct->QueryInterface(kIidIInputStream, reinterpret_cast<void**>(inp.put()));
    }
    if (!inp) return;

    ScopedHString buf_cls(L"Windows.Storage.Streams.Buffer");
    ComPtr<IBufferFactoryAbi> bfac;
    if (FAILED(rt_api().ro_get_factory(buf_cls.h, kIidIBufferFactory, reinterpret_cast<void**>(bfac.put()))) || !bfac) {
        return;
    }
    ComPtr<IBufferAbi> buf;
    UINT32 want = static_cast<UINT32>(sz);
    if (FAILED(bfac->Create(want, buf.put())) || !buf) return;

    ComPtr<IAsyncOperationWithProgressAbi<IBufferAbi*>> read_op;
    if (FAILED(inp->ReadAsync(buf.p, want, 0 /* InputStreamOptions::None */, read_op.put())) || !read_op) return;
    IBufferAbi* res_buf_raw = nullptr;
    if (!await_op_progress(read_op.p, res_buf_raw, 1500) || !res_buf_raw) return;
    ComPtr<IBufferAbi> res_buf;
    res_buf.reset(res_buf_raw);

    UINT32 got_len = 0;
    if (FAILED(res_buf->get_Length(&got_len)) || got_len == 0) return;

    ComPtr<IBufferByteAccessAbi> byte_acc;
    if (FAILED(res_buf->QueryInterface(kIidIBufferByteAccess, reinterpret_cast<void**>(byte_acc.put()))) || !byte_acc) {
        return;
    }
    uint8_t* ptr = nullptr;
    if (SUCCEEDED(byte_acc->Buffer(&ptr)) && ptr) {
        out_bytes.assign(ptr, ptr + got_len);
    }
}

inline bool query_media(MediaInfo& out) {
    ScopedRoInit ro;
    ComPtr<IGSMTCSessionManagerAbi> mgr;
    if (!acquire_manager(mgr)) return false;

    ComPtr<IGSMTCSessionAbi> sess;
    INT32 status = 0;
    if (!pick_best_session(mgr.p, sess, status) || !sess) return false;

    ComPtr<IAsyncOperationAbi<IGSMTCMediaPropertiesAbi*>> mp_op;
    if (FAILED(sess->TryGetMediaPropertiesAsync(mp_op.put())) || !mp_op) return false;
    IGSMTCMediaPropertiesAbi* mp_raw = nullptr;
    if (!await_op(mp_op.p, mp_raw, 2000) || !mp_raw) return false;
    ComPtr<IGSMTCMediaPropertiesAbi> mp;
    mp.reset(mp_raw);

    ScopedHString hs_title;
    mp->get_Title(&hs_title.h);
    std::string title = hs_title.to_utf8();
    if (title.empty()) return false;

    ScopedHString hs_artist;
    mp->get_Artist(&hs_artist.h);
    std::string artist = hs_artist.to_utf8();
    if (artist.empty()) {
        ScopedHString hs_aa;
        mp->get_AlbumArtist(&hs_aa.h);
        artist = hs_aa.to_utf8();
    }

    ScopedHString hs_app;
    sess->get_SourceAppUserModelId(&hs_app.h);
    std::string app_id = hs_app.to_utf8();

    double elapsed = 0.0;
    double duration = 0.0;
    ComPtr<IGSMTCTimelinePropertiesAbi> tl;
    if (SUCCEEDED(sess->GetTimelineProperties(tl.put())) && tl) {
        INT64 pos_ticks = 0, end_ticks = 0, last_upd_ticks = 0;
        tl->get_Position(&pos_ticks);
        tl->get_EndTime(&end_ticks);
        tl->get_LastUpdatedTime(&last_upd_ticks);
        if (pos_ticks > 0) elapsed = static_cast<double>(pos_ticks) / 10000000.0;
        if (end_ticks > 0) duration = static_cast<double>(end_ticks) / 10000000.0;
        // SMTC only updates Position on discrete player events; extrapolate live elapsed time using LastUpdatedTime
        if (status == 4 && last_upd_ticks > 0) {
            FILETIME ft {};
            GetSystemTimeAsFileTime(&ft);
            ULARGE_INTEGER uli {};
            uli.LowPart = ft.dwLowDateTime;
            uli.HighPart = ft.dwHighDateTime;
            INT64 now_ticks = static_cast<INT64>(uli.QuadPart);
            if (now_ticks > last_upd_ticks) {
                double dt_sec = static_cast<double>(now_ticks - last_upd_ticks) / 10000000.0;
                if (dt_sec > 0.0 && dt_sec < 21600.0) {
                    elapsed += dt_sec;
                    if (duration > 0.0 && elapsed > duration) elapsed = duration;
                }
            }
        }
    }

    out.active = true;
    out.playing = (status == 4);
    out.player = friendly_player_name(app_id);
    out.title = std::move(title);
    out.artist = std::move(artist);
    out.elapsed_sec = std::max(0.0, elapsed);
    out.duration_sec = std::max(0.0, duration);

    std::string low_app = app_id;
    for (char& c : low_app) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    out.is_browser = (low_app.find("chrome") != std::string::npos ||
                      low_app.find("edge") != std::string::npos ||
                      low_app.find("brave") != std::string::npos ||
                      low_app.find("firefox") != std::string::npos ||
                      low_app.find("opera") != std::string::npos);

    ComPtr<IRandomAccessStreamReferenceAbi> thumb_ref;
    if (SUCCEEDED(mp->get_Thumbnail(thumb_ref.put())) && thumb_ref) {
        std::vector<uint8_t> img;
        read_thumbnail_bytes(thumb_ref.p, img);
        if (!img.empty()) {
            out.artwork_bytes = std::make_shared<const std::vector<uint8_t>>(std::move(img));
        }
    }
    return true;
}

inline bool send_command(const std::string& cmd) {
    ScopedRoInit ro;
    ComPtr<IGSMTCSessionManagerAbi> mgr;
    if (!acquire_manager(mgr)) return false;

    ComPtr<IGSMTCSessionAbi> sess;
    INT32 status = 0;
    if (!pick_best_session(mgr.p, sess, status) || !sess) return false;

    ComPtr<IAsyncOperationAbi<uint8_t>> op;
    HRESULT hr = E_FAIL;
    if (cmd == "prev") hr = sess->TrySkipPreviousAsync(op.put());
    else if (cmd == "next") hr = sess->TrySkipNextAsync(op.put());
    else hr = sess->TryTogglePlayPauseAsync(op.put());

    if (FAILED(hr) || !op) return false;
    uint8_t ok = 0;
    return await_op(op.p, ok, 2000) && ok != 0;
}

inline bool seek_absolute(double position_sec) {
    ScopedRoInit ro;
    ComPtr<IGSMTCSessionManagerAbi> mgr;
    if (!acquire_manager(mgr)) return false;

    ComPtr<IGSMTCSessionAbi> sess;
    INT32 status = 0;
    if (!pick_best_session(mgr.p, sess, status) || !sess) return false;

    INT64 ticks = static_cast<INT64>(std::max(0.0, position_sec) * 10000000.0);
    ComPtr<IAsyncOperationAbi<uint8_t>> op;
    if (FAILED(sess->TryChangePlaybackPositionAsync(ticks, op.put())) || !op) return false;
    uint8_t ok = 0;
    return await_op(op.p, ok, 2000) && ok != 0;
}

inline bool seek_delta(double delta_sec) {
    ScopedRoInit ro;
    ComPtr<IGSMTCSessionManagerAbi> mgr;
    if (!acquire_manager(mgr)) return false;

    ComPtr<IGSMTCSessionAbi> sess;
    INT32 status = 0;
    if (!pick_best_session(mgr.p, sess, status) || !sess) return false;

    double cur = 0.0;
    double end = 0.0;
    ComPtr<IGSMTCTimelinePropertiesAbi> tl;
    if (SUCCEEDED(sess->GetTimelineProperties(tl.put())) && tl) {
        INT64 pos_ticks = 0, end_ticks = 0, last_upd_ticks = 0;
        tl->get_Position(&pos_ticks);
        tl->get_EndTime(&end_ticks);
        tl->get_LastUpdatedTime(&last_upd_ticks);
        if (pos_ticks > 0) cur = static_cast<double>(pos_ticks) / 10000000.0;
        if (end_ticks > 0) end = static_cast<double>(end_ticks) / 10000000.0;
        if (status == 4 && last_upd_ticks > 0) {
            FILETIME ft {};
            GetSystemTimeAsFileTime(&ft);
            ULARGE_INTEGER uli {};
            uli.LowPart = ft.dwLowDateTime;
            uli.HighPart = ft.dwHighDateTime;
            INT64 now_ticks = static_cast<INT64>(uli.QuadPart);
            if (now_ticks > last_upd_ticks) {
                double dt_sec = static_cast<double>(now_ticks - last_upd_ticks) / 10000000.0;
                if (dt_sec > 0.0 && dt_sec < 21600.0) {
                    cur += dt_sec;
                    if (end > 0.0 && cur > end) cur = end;
                }
            }
        }
    }

    double nxt = std::max(0.0, cur + delta_sec);
    if (end > 0.0 && nxt > end) nxt = end;

    INT64 ticks = static_cast<INT64>(nxt * 10000000.0);
    ComPtr<IAsyncOperationAbi<uint8_t>> op;
    if (FAILED(sess->TryChangePlaybackPositionAsync(ticks, op.put())) || !op) return false;
    uint8_t ok = 0;
    return await_op(op.p, ok, 2000) && ok != 0;
}

} // namespace win_smtc
} // namespace piko
