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
