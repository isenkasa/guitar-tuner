#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include <cstdio>
#include <csignal>
#include <cmath>

namespace {
volatile std::sig_atomic_t shouldRun = 1;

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

    float sumSquares = 0.0f;
    float peak = 0.0f;

    for (ma_uint32 i = 0; i < frameCount; i++) {
        const float sample = samples[i];
        const float absSample = std::fabs(sample);

        sumSquares += sample * sample;
        peak = absSample > peak ? absSample : peak;
    }

    const float rms = std::sqrt(sumSquares / static_cast<float>(frameCount));
    std::printf("{\"rms\":%.6f,\"peak\":%.6f}\n", rms, peak);

    static int callbackCount = 0;
    callbackCount++;

    if (callbackCount % 100 == 0) {
        std::printf("{\"status\":\"callback\",\"frames\":%u}\n", frameCount);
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
    config.sampleRate = 48000;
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
