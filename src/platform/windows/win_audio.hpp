#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <objbase.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace piko {
namespace win_audio {

namespace detail {

inline constexpr GUID kClsidMMDeviceEnumerator = {
    0xBCDE0395u, 0xE52Fu, 0x467Cu, {0x8Eu, 0x3Du, 0xC4u, 0x57u, 0x92u, 0x91u, 0x69u, 0x2Eu}
};

inline constexpr GUID kIidIMMDeviceEnumerator = {
    0xA95664D2u, 0x9614u, 0x4F35u, {0xA7u, 0x46u, 0xDEu, 0x8Du, 0xB6u, 0x36u, 0x17u, 0xE6u}
};

inline constexpr GUID kIidIAudioEndpointVolume = {
    0x5CDF2C82u, 0x841Eu, 0x4546u, {0x97u, 0x22u, 0x0Cu, 0xF7u, 0x40u, 0x78u, 0x22u, 0x9Au}
};

} // namespace detail

class WinAudioVolume {
public:
    WinAudioVolume() = default;
    ~WinAudioVolume() { shutdown(); }

    void shutdown() {
        release_endpoint();
        if (enumerator_) {
            enumerator_->Release();
            enumerator_ = nullptr;
        }
        if (com_inited_) {
            CoUninitialize();
            com_inited_ = false;
        }
    }

    bool get_volume(float& out_level, bool& out_muted) {
        if (!ensure_endpoint(true)) return false;
        float scalar = 0.0f;
        BOOL muted = FALSE;
        HRESULT hr1 = endpoint_vol_->GetMasterVolumeLevelScalar(&scalar);
        HRESULT hr2 = endpoint_vol_->GetMute(&muted);
        if (FAILED(hr1) || FAILED(hr2)) {
            release_endpoint();
            if (!ensure_endpoint(true)) return false;
            hr1 = endpoint_vol_->GetMasterVolumeLevelScalar(&scalar);
            hr2 = endpoint_vol_->GetMute(&muted);
            if (FAILED(hr1) || FAILED(hr2)) return false;
        }
        out_level = std::isfinite(scalar) ? std::max(0.0f, std::min(1.0f, scalar)) : 0.0f;
        out_muted = (muted != FALSE);
        return true;
    }

    void set_volume(float level) {
        float clamped = std::isfinite(level) ? std::max(0.0f, std::min(1.0f, level)) : 0.0f;
        if (!ensure_endpoint(false)) return;
        HRESULT hr = endpoint_vol_->SetMasterVolumeLevelScalar(clamped, nullptr);
        if (FAILED(hr)) {
            release_endpoint();
            if (!ensure_endpoint(true)) return;
            hr = endpoint_vol_->SetMasterVolumeLevelScalar(clamped, nullptr);
            if (FAILED(hr)) return;
        }
        if (clamped > 0.005f) {
            BOOL muted = FALSE;
            if (SUCCEEDED(endpoint_vol_->GetMute(&muted)) && muted) {
                endpoint_vol_->SetMute(FALSE, nullptr);
            }
        }
    }

    void set_mute(bool muted) {
        if (!ensure_endpoint(false)) return;
        HRESULT hr = endpoint_vol_->SetMute(muted ? TRUE : FALSE, nullptr);
        if (FAILED(hr)) {
            release_endpoint();
            if (!ensure_endpoint(true)) return;
            endpoint_vol_->SetMute(muted ? TRUE : FALSE, nullptr);
        }
    }

private:
    void release_endpoint() {
        if (endpoint_vol_) {
            endpoint_vol_->Release();
            endpoint_vol_ = nullptr;
        }
        endpoint_id_.clear();
    }

    bool ensure_enumerator() {
        if (enumerator_) return true;
        HRESULT hr = CoCreateInstance(
            detail::kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
            detail::kIidIMMDeviceEnumerator, reinterpret_cast<void**>(&enumerator_));
        if (hr == CO_E_NOTINITIALIZED) {
            HRESULT ci = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            if (SUCCEEDED(ci)) com_inited_ = true;
            hr = CoCreateInstance(
                detail::kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                detail::kIidIMMDeviceEnumerator, reinterpret_cast<void**>(&enumerator_));
        }
        return SUCCEEDED(hr) && enumerator_ != nullptr;
    }

    bool ensure_endpoint(bool verify_default) {
        if (!verify_default && endpoint_vol_) return true;
        if (!ensure_enumerator()) return false;

        IMMDevice* dev = nullptr;
        HRESULT hr = enumerator_->GetDefaultAudioEndpoint(eRender, eConsole, &dev);
        if (FAILED(hr) || !dev) {
            release_endpoint();
            return false;
        }

        std::wstring dev_id;
        LPWSTR raw_id = nullptr;
        if (SUCCEEDED(dev->GetId(&raw_id)) && raw_id) {
            dev_id.assign(raw_id);
            CoTaskMemFree(raw_id);
        }

        if (endpoint_vol_ && !dev_id.empty() && dev_id == endpoint_id_) {
            dev->Release();
            return true;
        }

        release_endpoint();
        IAudioEndpointVolume* vol = nullptr;
        hr = dev->Activate(detail::kIidIAudioEndpointVolume, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&vol));
        dev->Release();
        if (FAILED(hr) || !vol) {
            return false;
        }
        endpoint_vol_ = vol;
        endpoint_id_ = std::move(dev_id);
        return true;
    }

    bool com_inited_ = false;
    IMMDeviceEnumerator* enumerator_ = nullptr;
    IAudioEndpointVolume* endpoint_vol_ = nullptr;
    std::wstring endpoint_id_;
};

} // namespace win_audio
} // namespace piko
