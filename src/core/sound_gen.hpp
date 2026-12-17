#pragma once

#include "types.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

namespace piko {

namespace detail {

inline void push_u16(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

inline void push_u32(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
}

struct ToneNote {
    float start_sec;
    float dur_sec;
    float freq_hz;
    float amp;
};

inline std::vector<uint8_t> synth_wav(const std::vector<ToneNote>& notes, float total_sec) {
    constexpr uint32_t kRate = 22050;
    constexpr double kTwoPi = 6.28318530717958647692;
    uint32_t num_samples = static_cast<uint32_t>(total_sec * static_cast<float>(kRate));
    if (num_samples < 64) num_samples = 64;

    std::vector<float> mix(num_samples, 0.0f);
    for (const auto& n : notes) {
        uint32_t s0 = static_cast<uint32_t>(n.start_sec * static_cast<float>(kRate));
        uint32_t len = static_cast<uint32_t>(n.dur_sec * static_cast<float>(kRate));
        for (uint32_t i = 0; i < len && (s0 + i) < num_samples; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(kRate);
            float u = static_cast<float>(i) / static_cast<float>(len > 1 ? len : 1);
            float env = (u < 0.08f ? (u / 0.08f) : 1.0f) * std::exp(-4.2f * u);
            float s = static_cast<float>(std::sin(kTwoPi * n.freq_hz * t));
            float overtone = 0.2f * static_cast<float>(std::sin(kTwoPi * (n.freq_hz * 2.0f) * t));
            mix[s0 + i] += n.amp * env * (s + overtone);
        }
    }

    uint32_t data_bytes = num_samples * 2;
    std::vector<uint8_t> wav;
    wav.reserve(44 + data_bytes);
    wav.push_back('R'); wav.push_back('I'); wav.push_back('F'); wav.push_back('F');
    push_u32(wav, 36 + data_bytes);
    wav.push_back('W'); wav.push_back('A'); wav.push_back('V'); wav.push_back('E');
    wav.push_back('f'); wav.push_back('m'); wav.push_back('t'); wav.push_back(' ');
    push_u32(wav, 16);
    push_u16(wav, 1);       // PCM
    push_u16(wav, 1);       // Mono
    push_u32(wav, kRate);   // Sample rate
    push_u32(wav, kRate * 2);
    push_u16(wav, 2);       // Block align
    push_u16(wav, 16);      // Bits per sample
    wav.push_back('d'); wav.push_back('a'); wav.push_back('t'); wav.push_back('a');
    push_u32(wav, data_bytes);

    for (uint32_t i = 0; i < num_samples; ++i) {
        float v = mix[i];
        if (v > 0.95f) v = 0.95f;
        if (v < -0.95f) v = -0.95f;
        int16_t pcm = static_cast<int16_t>(v * 32767.0f);
        push_u16(wav, static_cast<uint16_t>(pcm));
    }
    return wav;
}

} // namespace detail

inline std::vector<uint8_t> generate_sound_wav(SoundKind kind) {
    switch (kind) {
        case SoundKind::Done:
            return detail::synth_wav({
                {0.00f, 0.16f, 587.33f, 0.28f}, // D5
                {0.09f, 0.22f, 880.00f, 0.30f}, // A5
            }, 0.34f);
        case SoundKind::Permission:
            return detail::synth_wav({
                {0.00f, 0.12f, 523.25f, 0.26f}, // C5
                {0.08f, 0.14f, 659.25f, 0.26f}, // E5
            }, 0.24f);
        case SoundKind::TimerDone:
            return detail::synth_wav({
                {0.00f, 0.14f, 659.25f, 0.28f}, // E5
                {0.11f, 0.14f, 783.99f, 0.28f}, // G5
                {0.22f, 0.24f, 1046.50f, 0.32f} // C6
            }, 0.48f);
        case SoundKind::Click:
            return detail::synth_wav({
                {0.00f, 0.045f, 740.0f, 0.14f}
            }, 0.05f);
        case SoundKind::Dizzy:
            return detail::synth_wav({
                {0.00f, 0.09f, 440.0f, 0.20f},
                {0.07f, 0.09f, 392.0f, 0.20f},
                {0.14f, 0.12f, 349.23f, 0.18f}
            }, 0.28f);
    }
    return {};
}

} // namespace piko
