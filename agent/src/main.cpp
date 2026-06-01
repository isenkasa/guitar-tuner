#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include <cstdio>
#include <csignal>
#include <cmath>

namespace {
volatile std::sig_atomic_t shouldRun = 1;
constexpr ma_uint32 kSampleRate = 48000;
constexpr ma_uint32 kOutputIntervalFrames = kSampleRate / 5;
constexpr ma_uint32 kPitchWindowFrames = 4096;

void handleSignal(int) {
    shouldRun = 0;
}

void audioCallback(ma_device* device, void* output, const void* input, ma_uint32 frameCount) {
    (void)device;
    (void)output;

    if (input == nullptr) {
        return;
    }

    const float* samples = static_cast<const float*>(input);
    static float pitchBuffer[kPitchWindowFrames] = {};
    static ma_uint32 pitchBufferIndex = 0;
    static ma_uint32 pitchBufferCount = 0;

    float localSumSquares = 0.0f;
    float localPeak = 0.0f;

    for (ma_uint32 i = 0; i < frameCount; i++) {
        const float sample = samples[i];
        const float absSample = std::fabs(sample);

        localSumSquares += sample * sample;
        localPeak = absSample > localPeak ? absSample : localPeak;

        pitchBuffer[pitchBufferIndex] = sample;
        pitchBufferIndex = (pitchBufferIndex + 1) % kPitchWindowFrames;
        if (pitchBufferCount < kPitchWindowFrames) {
            pitchBufferCount++;
        }
    }

    static float sumSquares = 0.0f;
    static float peak = 0.0f;
    static ma_uint32 framesCollected = 0;

    sumSquares += localSumSquares;
    peak = localPeak > peak ? localPeak : peak;
    framesCollected += frameCount;

    if (framesCollected >= kOutputIntervalFrames) {
        const float rms = std::sqrt(sumSquares / static_cast<float>(framesCollected));
        const bool clipping = peak >= 0.98f;

        std::printf(
            "{\"rms\":%.6f,\"peak\":%.6f,\"clipping\":%s}\n",
            rms,
            peak,
            clipping ? "true" : "false"
        );

        sumSquares = 0.0f;
        peak = 0.0f;
        framesCollected = 0;
    }
}

}

int main() {
    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    std::puts("{\"status\":\"agent_skeleton\",\"capture\":\"not_started\"}");

    ma_device_config config = ma_device_config_init(ma_device_type_capture);

    config.capture.format = ma_format_f32;
    config.capture.channels = 1;
    config.sampleRate = kSampleRate;
    config.dataCallback = audioCallback;

    ma_device device;

    if (ma_device_init(nullptr, &config, &device) != MA_SUCCESS) {
        std::puts("{\"error\":\"failed_to_initialize_capture_device\"}");
        return 1;
    }

    if (ma_device_start(&device) != MA_SUCCESS) {
        std::puts("{\"error\":\"failed_to_start_capture_device\"}");
        ma_device_uninit(&device);
        return 1;
    }

    while (shouldRun) {
        ma_sleep(100);
    }

    ma_device_uninit(&device);

    return 0;
}
