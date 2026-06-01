# myGTuner

Small real-time guitar tuner with a C++ audio agent and a TypeScript server.

## Run

```bash
cd server
npm install
npm run build
npm start
```

Open:

```text
http://localhost:3000
```

The server starts `../agent/tuner-agent`, reads JSON tuner readings from stdout, exposes `GET /api/current`, and serves the UI from `server/public`.

Stop with `Ctrl+C`.

## Requirements

- macOS
- Node.js
- Command Line Tools with `clang++`
- Microphone permission for the terminal running the app

## Detailed

myGTuner follows the original project plan as a small end-to-end tuner:

1. A C++ agent captures microphone audio with `miniaudio`.
2. The agent calculates input level with RMS and peak.
3. It detects clipping when peak gets close to full scale.
4. It keeps a rolling sample buffer for pitch detection.
5. It estimates pitch with a simple autocorrelation algorithm.
6. It maps the detected frequency to the nearest musical note.
7. It calculates cents offset and reports `flat`, `sharp`, `in_tune`, or `unknown`.
8. It prints one JSON object to stdout about every 100ms.
9. A TypeScript server starts the C++ agent as a child process.
10. The server reads JSON lines from stdout and stores the latest valid reading.
11. The browser UI polls `GET /api/current` every 100ms and displays the tuner state.

The app intentionally uses one server folder instead of a separate web app. The TypeScript server serves `server/public/index.html` directly, which is enough for the MVP and avoids a second frontend build system.

### Architecture

```text
guitar / microphone
  -> C++ audio callback
  -> RMS, peak, clipping, pitch, note, cents
  -> JSON lines on stdout
  -> TypeScript server
  -> GET /api/current
  -> browser UI
```

The C++ agent lives in `agent/src/main.cpp`. The server lives in `server/src/index.ts`. The static UI lives in `server/public/index.html`.

### Audio Capture

The agent uses `miniaudio` in capture mode:

```cpp
config.capture.format = ma_format_f32;
config.capture.channels = 1;
config.sampleRate = 48000;
```

That means the callback receives mono `float` samples at 48 kHz. The app uses the system default microphone because no explicit capture device ID is set.

### Level And Clipping

For each callback, the agent loops over incoming samples and calculates two values.

RMS measures average signal energy:

```text
rms = sqrt(sum(sample * sample) / sampleCount)
```

Peak measures the loudest absolute sample:

```text
peak = max(abs(sample))
```

Clipping is reported when:

```text
peak >= 0.98
```

Since floating-point audio usually ranges from `-1.0` to `1.0`, values near `1.0` mean the input is probably too hot.

### Reporting Rate

The agent accumulates audio stats and prints JSON every 100ms:

```cpp
constexpr ma_uint32 kOutputIntervalFrames = kSampleRate / 10;
```

At 48 kHz, `48000 / 10 = 4800` frames, which is about 100ms.

The agent also disables stdout buffering:

```cpp
std::setvbuf(stdout, nullptr, _IONBF, 0);
```

This matters because the TypeScript server reads the agent through a pipe. Without disabling buffering, `printf` output can sit inside the C runtime before Node sees it, making the UI feel delayed.

### Rolling Pitch Buffer

Pitch detection needs more than one tiny callback of audio, so the agent keeps a rolling buffer:

```cpp
constexpr ma_uint32 kPitchWindowFrames = 4096;
```

At 48 kHz, 4096 samples is about 85ms of audio:

```text
4096 / 48000 = 0.085 seconds
```

Incoming samples overwrite the oldest samples in a circular buffer. Before pitch detection runs, that circular buffer is copied into oldest-to-newest order so the pitch estimator receives a normal contiguous window.

### Pitch Detection

The pitch estimator uses autocorrelation. The idea is to compare the waveform with delayed copies of itself. If the waveform repeats strongly after a certain delay, that delay is the period of the note.

The relationship between frequency and lag is:

```text
frequency = sampleRate / lag
```

So:

```text
lag = sampleRate / frequency
```

The current detector focuses on standard open-string guitar tuning with a little margin:

```text
70 Hz to 400 Hz
```

Standard open strings are:

```text
E2 = 82.41 Hz
A2 = 110.00 Hz
D3 = 146.83 Hz
G3 = 196.00 Hz
B3 = 246.94 Hz
E4 = 329.63 Hz
```

At 48 kHz, that search range becomes roughly:

```text
minLag = 48000 / 400 = 120
maxLag = 48000 / 70  = 685
```

For each lag in that range, the agent computes a normalized correlation score:

```text
score = correlation / sqrt(currentEnergy * delayedEnergy)
```

Normalization keeps volume from dominating the result. A loud noisy signal should not automatically beat a quieter clean signal just because it is louder.

The agent rejects weak pitch matches:

```text
minimum confidence = 0.55
```

It also skips pitch detection when RMS is too low:

```text
minimum pitch RMS = 0.003
```

That prevents quiet room noise from turning into random notes.

### Note Mapping

The app does not store a giant frequency table. It uses the standard MIDI note formula with `A4 = 440 Hz`.

Convert detected frequency to nearest MIDI note:

```text
midiNote = round(69 + 12 * log2(frequency / 440))
```

Then convert MIDI note to note name:

```text
noteName = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"][midiNote % 12]
octave = midiNote / 12 - 1
```

Example:

```text
110 Hz -> MIDI 45 -> A2
```

To know whether the note is sharp or flat, the app converts the nearest MIDI note back to its ideal frequency:

```text
nearestFrequency = 440 * 2^((midiNote - 69) / 12)
```

Then it calculates cents:

```text
cents = 1200 * log2(frequency / nearestFrequency)
```

Status is chosen from cents:

```text
cents < -5 -> flat
cents > 5  -> sharp
otherwise  -> in_tune
```

### JSON Shape

When pitch is detected:

```json
{
  "frequency": 110.2,
  "note": "A2",
  "cents": 3.1,
  "status": "in_tune",
  "rms": 0.08,
  "peak": 0.41,
  "clipping": false
}
```

When no pitch is detected:

```json
{
  "frequency": null,
  "note": null,
  "cents": null,
  "status": "unknown",
  "rms": 0.01,
  "peak": 0.04,
  "clipping": false
}
```

### TypeScript Server

The server uses Node's built-in modules instead of Express. That keeps the MVP dependency-light.

It does three jobs:

1. Starts `../agent/tuner-agent` with `child_process.spawn`.
2. Reads stdout line by line and parses valid tuner JSON.
3. Serves `GET /api/current` and the static UI.

The latest reading is stored in memory. There is no database because the app only needs the current tuner state.

### Browser UI

The UI is a static HTML page. It polls:

```text
GET /api/current
```

every 100ms and renders:

- current note
- tuning status
- cents offset
- frequency
- input RMS level
- peak level
- clipping warning
- standard guitar string highlighting

The six standard strings are shown so open-string tuning is easy to read.

### Build Decisions

`npm run build` builds both parts:

```text
server package script
  -> build C++ agent with clang++
  -> compile TypeScript with tsc
```

This keeps launch instructions simple:

```bash
cd server
npm run build
npm start
```

There is a CMake file in `agent/`, but the current README uses direct `clang++` through `package.json` because it is the shortest working path on macOS.

### Git Hygiene

Generated outputs are ignored:

```text
agent/build/
agent/tuner-agent
server/dist/
server/node_modules/
```

`server/package-lock.json` is kept so installs are reproducible.
