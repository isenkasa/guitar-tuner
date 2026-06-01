# myGTuner Project Plan

## Goal

Build a small real-time guitar tuner and signal monitor called myGTuner.

The project will use a C++ audio agent to capture live microphone input, estimate guitar pitch, map the detected frequency to the nearest musical note, detect input level/clipping, and output JSON metrics to stdout.

A Node.js/TypeScript server will spawn the C++ process, read the JSON output, store the latest reading in memory, and expose it to a simple browser UI.

The purpose is to build something real, music-related, and useful while demonstrating C++, real-time audio processing, TypeScript middleware, and device-style monitoring/control architecture.

## MVP Scope

Build only the following:

1. C++ captures audio from the default microphone.
2. C++ estimates pitch from the audio signal.
3. C++ maps the frequency to the nearest musical note.
4. C++ calculates whether the note is sharp, flat, or in tune.
5. C++ computes input level using RMS and peak.
6. C++ detects clipping.
7. C++ outputs JSON lines to stdout every 100-250ms.
8. TypeScript server spawns the C++ process.
9. TypeScript server reads and parses JSON lines from stdout.
10. TypeScript server exposes the latest reading at GET /api/current.
11. Browser page displays:

    * current note
    * sharp/flat/in tune status
    * cents offset
    * detected frequency
    * input level
    * clipping warning

## Project Name

myGTuner

## Folder Structure

myGTuner/
agent/
main.cpp
miniaudio.h
CMakeLists.txt

server/
package.json
tsconfig.json
src/
index.ts
public/
index.html

README.md

## Architecture

Guitar / microphone / audio interface
↓
C++ audio agent
↓
Pitch, note, cents offset, RMS, peak, clipping
↓
JSON lines over stdout
↓
Node.js / TypeScript server
↓
GET /api/current
↓
Simple browser UI

## C++ Audio Agent Responsibilities

The C++ agent should:

* Use miniaudio to capture audio from the default microphone.
* Collect audio samples into a buffer.
* Compute RMS level.
* Compute peak level.
* Detect clipping when peak is near 1.0.
* Estimate pitch using a simple autocorrelation algorithm.
* Convert detected frequency to the nearest musical note.
* Calculate cents offset from the nearest note.
* Determine tuning status:

  * "flat"
  * "sharp"
  * "in_tune"
  * "unknown"
* Print one JSON object per line to stdout.

## C++ JSON Output Shape

Example output:

{
"frequency": 110.2,
"note": "A2",
"cents": 3.1,
"status": "in_tune",
"rms": 0.08,
"peak": 0.41,
"clipping": false
}

If no pitch is detected:

{
"frequency": null,
"note": null,
"cents": null,
"status": "unknown",
"rms": 0.01,
"peak": 0.04,
"clipping": false
}

## Pitch Detection Approach

Use autocorrelation for the MVP.

Basic idea:

1. Capture a short window of audio samples.
2. Search for repeating patterns in the waveform.
3. Estimate the period of the waveform.
4. Convert period to frequency.

Formula:

frequency = sampleRate / bestLag

This is good enough for a simple guitar tuner MVP.

## Note Mapping

Use A4 = 440 Hz as the reference.

Convert frequency to nearest MIDI note:

midiNote = round(69 + 12 * log2(frequency / 440))

Convert MIDI note back to frequency:

nearestFrequency = 440 * pow(2, (midiNote - 69) / 12)

Calculate cents offset:

cents = 1200 * log2(frequency / nearestFrequency)

Determine status:

* cents < -5 = flat
* cents > 5 = sharp
* otherwise = in_tune

## Standard Guitar Tuning Reference Notes

E2 = 82.41 Hz
A2 = 110.00 Hz
D3 = 146.83 Hz
G3 = 196.00 Hz
B3 = 246.94 Hz
E4 = 329.63 Hz

The app can detect all notes chromatically, but the UI should make it especially clear when the detected note matches one of the standard guitar strings.

## TypeScript Server Responsibilities

The TypeScript server should:

* Use child_process.spawn to start the compiled C++ binary.
* Read stdout line by line.
* Parse each line as JSON.
* Store the latest valid tuner reading in memory.
* Log invalid JSON or C++ errors.
* Expose GET /api/current.
* Serve the static browser UI from /public.

## TypeScript Reading Shape

Use this type:

type TunerReading = {
frequency: number | null
note: string | null
cents: number | null
status: 'flat' | 'sharp' | 'in_tune' | 'unknown'
rms: number
peak: number
clipping: boolean
}

## API Endpoint

GET /api/current

Response example:

{
"frequency": 110.2,
"note": "A2",
"cents": 3.1,
"status": "in_tune",
"rms": 0.08,
"peak": 0.41,
"clipping": false
}

## Browser UI

Create a simple HTML page that polls /api/current every 100ms.

Display:

Current Note: A2
Status: In Tune
Cents: +3.1
Frequency: 110.2 Hz
Input Level: 8%
Peak: 41%
Clipping: No

When clipping is true, show a clear warning:

"Input is clipping. Lower your gain."

When status is flat:

"Flat - tune up"

When status is sharp:

"Sharp - tune down"

When status is in_tune:

"In tune"

When status is unknown:

"Play a single clear note"

## Build Order

Step 1: Set up repo structure.

Step 2: Add miniaudio.h to the agent folder.

Step 3: Build a minimal C++ program that captures microphone input.

Step 4: Compute RMS and peak from the audio buffer.

Step 5: Print fake JSON metrics first to validate stdout integration.

Step 6: Build the TypeScript server and make sure it can spawn the C++ process.

Step 7: Read C++ stdout line by line in TypeScript.

Step 8: Expose GET /api/current.

Step 9: Build the simple browser UI and poll /api/current.

Step 10: Implement real pitch detection in C++ using autocorrelation.

Step 11: Add frequency-to-note mapping.

Step 12: Add cents offset and sharp/flat/in_tune status.

Step 13: Add clipping warning.

Step 14: Clean up README.

## Definition of Done

The project is complete when:

* Running the TypeScript server starts the C++ audio agent.
* Playing a guitar note near the microphone updates the browser UI.
* The UI shows the detected note.
* The UI shows whether the note is sharp, flat, or in tune.
* The UI shows input level.
* The UI warns when the input is clipping.
* The README explains the architecture and why the project exists.

## README Pitch

myGTuner is a small real-time guitar tuner and signal monitor.

The project uses a C++ audio agent to capture live microphone input, estimate pitch, detect clipping, and emit live JSON metrics. A Node.js/TypeScript middleware server spawns the C++ process, reads its output, and exposes the current audio state to a browser UI.

The goal is to model a simplified audio device communication stack: a lower-level audio process produces real-time device/audio state, while a TypeScript layer exposes clean monitoring APIs for consuming applications.

## Interview Explanation

I wanted to build something more real than a CRUD API, so I built myGTuner, a small C++ guitar tuner engine that captures live audio, estimates pitch, detects clipping, and streams metrics to a TypeScript middleware server. The TypeScript layer exposes the audio state through an API and a browser UI.

It gave me a practical way to work with audio concepts, real-time signal metrics, and the boundary between lower-level device code and application-facing APIs.

This connects well to device communication middleware because the lower-level C++ agent acts like a device/audio process, while the TypeScript server acts as the middleware that standardizes and exposes device state to a consuming application.

## Stretch Goals

Only do these after the MVP works:

1. Add WebSocket updates instead of polling.
2. Add a tuning history graph.
3. Add support for alternate tunings.
4. Add a bend trainer.
5. Add note stability score.
6. Add noise floor detection.
7. Add input device selection.
8. Add GraphQL API.
9. Add a React frontend.
10. Add Docker support for the TypeScript server.
