#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include <cstdio>
#include <csignal>
#include <cmath>

namespace {
volatile std::sig_atomic_t shouldRun = 1;
constexpr ma_uint32 kSampleRate = 48000;
constexpr ma_uint32 kOutputIntervalFrames = kSampleRate / 10;
constexpr ma_uint32 kPitchWindowFrames = 4096;
constexpr float kMinimumPitchRms = 0.003f;

struct NoteInfo {
    const char* name;
    int octave;
    float cents;
    const char* status;
};

void handleSignal(int) {
    shouldRun = 0;
}

NoteInfo mapFrequencyToNote(float frequency) {
    static constexpr const char* kNoteNames[] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };

    // A4 is the tuning reference: 440 Hz is MIDI note 69.
    constexpr float kReferenceFrequency = 440.0f;
    constexpr int kReferenceMidiNote = 69;

    // Convert frequency to the nearest chromatic MIDI note number.
    const int midiNote = static_cast<int>(
        std::round(kReferenceMidiNote + 12.0f * std::log2(frequency / kReferenceFrequency))
    );

    int noteIndex = midiNote % 12;
    if (noteIndex < 0) {
        noteIndex += 12;
    }

    // MIDI octave numbering starts at C-1, so middle C is C4 at MIDI 60.
    const int octave = midiNote / 12 - 1;

    // Convert the nearest MIDI note back to frequency so we can measure tuning error.
    const float nearestFrequency = kReferenceFrequency *
        std::pow(2.0f, static_cast<float>(midiNote - kReferenceMidiNote) / 12.0f);
    const float cents = 1200.0f * std::log2(frequency / nearestFrequency);

    const char* status = "in_tune";
    if (cents < -5.0f) {
        status = "flat";
    } else if (cents > 5.0f) {
        status = "sharp";
    }

    return {kNoteNames[noteIndex], octave, cents, status};
}

float estimatePitch(const float* samples, ma_uint32 sampleCount, ma_uint32 sampleRate) {
    if (samples == nullptr || sampleRate == 0 || sampleCount < 1024) {
        return 0.0f;
    }

    // Focus on standard open-string guitar tuning first: E2 to E4, with a little margin.
    constexpr float kMinFrequency = 70.0f;
    constexpr float kMaxFrequency = 400.0f;

    // Frequency and lag move in opposite directions: higher notes have shorter lags.
    ma_uint32 minLag = static_cast<ma_uint32>(sampleRate / kMaxFrequency);
    ma_uint32 maxLag = static_cast<ma_uint32>(sampleRate / kMinFrequency);

    if (minLag < 1) {
        minLag = 1;
    }
    if (maxLag >= sampleCount) {
        maxLag = sampleCount - 1;
    }
    if (minLag > maxLag) {
        return 0.0f;
    }

    float bestScore = 0.0f;
    ma_uint32 bestLag = 0;

    for (ma_uint32 lag = minLag; lag <= maxLag; lag++) {
        float correlation = 0.0f;
        float currentEnergy = 0.0f;
        float delayedEnergy = 0.0f;

        // Compare the waveform with a delayed copy of itself at this lag.
        for (ma_uint32 i = 0; i + lag < sampleCount; i++) {
            const float current = samples[i];
            const float delayed = samples[i + lag];

            correlation += current * delayed;
            currentEnergy += current * current;
            delayedEnergy += delayed * delayed;
        }

        if (correlation <= 0.0f || currentEnergy <= 0.0f || delayedEnergy <= 0.0f) {
            continue;
        }

        // Normalize the score so volume changes do not dominate pitch detection.
        const float score = correlation / std::sqrt(currentEnergy * delayedEnergy);
        if (score > bestScore) {
            bestScore = score;
            bestLag = lag;
        }
    }

    // Weak matches are usually silence, noise, or non-pitched input.
    constexpr float kMinimumConfidence = 0.55f;
    if (bestLag == 0 || bestScore < kMinimumConfidence) {
        return 0.0f;
    }

    return static_cast<float>(sampleRate) / static_cast<float>(bestLag);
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
        float frequency = 0.0f;

        // Skip pitch detection for very quiet input; otherwise ambient noise can look like a note.
        if (rms >= kMinimumPitchRms && pitchBufferCount == kPitchWindowFrames) {
            static float pitchWindow[kPitchWindowFrames] = {};

            // The pitch buffer is circular, so copy it into oldest-to-newest order.
            for (ma_uint32 i = 0; i < kPitchWindowFrames; i++) {
                const ma_uint32 sourceIndex = (pitchBufferIndex + i) % kPitchWindowFrames;
                pitchWindow[i] = pitchBuffer[sourceIndex];
            }

            frequency = estimatePitch(pitchWindow, kPitchWindowFrames, kSampleRate);
        }

        if (frequency > 0.0f) {
            const NoteInfo note = mapFrequencyToNote(frequency);

            std::printf(
                "{\"frequency\":%.2f,\"note\":\"%s%d\",\"cents\":%.2f,\"status\":\"%s\",\"rms\":%.6f,\"peak\":%.6f,\"clipping\":%s}\n",
                frequency,
                note.name,
                note.octave,
                note.cents,
                note.status,
                rms,
                peak,
                clipping ? "true" : "false"
            );
        } else {
            std::printf(
                "{\"frequency\":null,\"note\":null,\"cents\":null,\"status\":\"unknown\",\"rms\":%.6f,\"peak\":%.6f,\"clipping\":%s}\n",
                rms,
                peak,
                clipping ? "true" : "false"
            );
        }

        sumSquares = 0.0f;
        peak = 0.0f;
        framesCollected = 0;
    }
}

}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);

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
