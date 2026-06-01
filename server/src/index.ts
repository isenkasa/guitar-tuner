import { createServer } from "node:http";
import { createReadStream } from "node:fs";
import { stat } from "node:fs/promises";
import { dirname, extname, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { spawn, type ChildProcessByStdio } from "node:child_process";
import { createInterface } from "node:readline";
import type { Readable } from "node:stream";

type TuningStatus = "flat" | "sharp" | "in_tune" | "unknown";

type TunerReading = {
  frequency: number | null;
  note: string | null;
  cents: number | null;
  status: TuningStatus;
  rms: number;
  peak: number;
  clipping: boolean;
};

const __dirname = dirname(fileURLToPath(import.meta.url));
const port = Number(process.env.PORT ?? 3000);
const publicDir = resolve(__dirname, "../public");
const agentPath = resolve(__dirname, "../../agent/tuner-agent");

let latestReading: TunerReading = {
  frequency: null,
  note: null,
  cents: null,
  status: "unknown",
  rms: 0,
  peak: 0,
  clipping: false
};

function isTunerReading(value: unknown): value is TunerReading {
  if (typeof value !== "object" || value === null) {
    return false;
  }

  const reading = value as Partial<TunerReading>;
  const validStatus = ["flat", "sharp", "in_tune", "unknown"].includes(reading.status ?? "");

  return (
    (typeof reading.frequency === "number" || reading.frequency === null) &&
    (typeof reading.note === "string" || reading.note === null) &&
    (typeof reading.cents === "number" || reading.cents === null) &&
    validStatus &&
    typeof reading.rms === "number" &&
    typeof reading.peak === "number" &&
    typeof reading.clipping === "boolean"
  );
}

function startAgent(): ChildProcessByStdio<null, Readable, Readable> {
  const agent = spawn(agentPath, [], {
    cwd: resolve(__dirname, "../.."),
    stdio: ["ignore", "pipe", "pipe"]
  });

  const lines = createInterface({ input: agent.stdout });

  lines.on("line", (line) => {
    try {
      const parsed = JSON.parse(line);
      if (isTunerReading(parsed)) {
        latestReading = parsed;
      } else {
        console.warn("Ignoring unexpected agent JSON:", line);
      }
    } catch {
      console.warn("Ignoring invalid agent output:", line);
    }
  });

  agent.stderr.on("data", (chunk: Buffer) => {
    console.error(`agent stderr: ${chunk.toString().trim()}`);
  });

  agent.on("error", (error) => {
    console.error(`failed to start agent at ${agentPath}:`, error);
  });

  agent.on("exit", (code, signal) => {
    console.error(`agent exited with code=${code} signal=${signal}`);
  });

  return agent;
}

function contentTypeFor(filePath: string): string {
  switch (extname(filePath)) {
    case ".html":
      return "text/html; charset=utf-8";
    case ".css":
      return "text/css; charset=utf-8";
    case ".js":
      return "text/javascript; charset=utf-8";
    default:
      return "application/octet-stream";
  }
}

const agent = startAgent();

const server = createServer(async (request, response) => {
  const url = new URL(request.url ?? "/", `http://${request.headers.host ?? "localhost"}`);

  if (url.pathname === "/api/current") {
    response.writeHead(200, { "content-type": "application/json; charset=utf-8" });
    response.end(JSON.stringify(latestReading));
    return;
  }

  const requestedPath = url.pathname === "/" ? "/index.html" : url.pathname;
  const filePath = resolve(publicDir, `.${requestedPath}`);

  if (!filePath.startsWith(publicDir)) {
    response.writeHead(403);
    response.end("Forbidden");
    return;
  }

  try {
    const fileStat = await stat(filePath);
    if (!fileStat.isFile()) {
      throw new Error("Not a file");
    }

    response.writeHead(200, { "content-type": contentTypeFor(filePath) });
    createReadStream(filePath).pipe(response);
  } catch {
    response.writeHead(404);
    response.end("Not found");
  }
});

server.listen(port, () => {
  console.log(`myGTuner server listening at http://localhost:${port}`);
});

function shutdown() {
  agent.kill("SIGTERM");
  server.close(() => {
    process.exit(0);
  });
}

process.on("SIGINT", shutdown);
process.on("SIGTERM", shutdown);
