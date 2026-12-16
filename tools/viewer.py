# Shows the koi pond from the board, scaled up, in your web browser,
# and records smooth GIFs of it.
#
#   1. Upload the firmware as usual.
#   2. Close the PlatformIO serial monitor (only one program can use COM3 at a time).
#   3. Run (Command Prompt):  %USERPROFILE%\.platformio\penv\Scripts\python.exe tools\viewer.py
#      (or pass a port:       ... tools\viewer.py COM5)
#   4. Open   http://localhost:8765   in your browser.
#
#   S        save a PNG screenshot
#   R        start / stop recording; stopping saves a GIF
#
# Stop this script (Ctrl+C) before uploading new firmware: it holds COM3 too.
#
# How it works: this script asks the board for frames ('F') and serves the
# latest one to the browser. Live view is capped at LIVE_FPS so the board
# stays smooth. While recording, the board switches to a fake clock (every
# frame exactly 1/25 s of pond time apart) and waits for each frame to be
# taken, so the GIF plays back smoothly even though capture is slow.

import json
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import serial  # pyserial, comes with PlatformIO

PORT_NAME = sys.argv[1] if len(sys.argv) > 1 else "COM3"
HTTP_PORT = 8765
MAGIC = b"KOIF"
LIVE_FPS = 6                 # live view rate; higher = choppier board
MAX_RECORD_FRAMES = 25 * 60  # one minute at 25 fps, so memory can't run away

state_lock = threading.Lock()
latest_frame = None          # bytes: width (2) + height (2) + pixels
recording = False
recorded_frames = []
pending_commands = []        # bytes to send to the board before the next request


# =============================================================================
# Serial: ask the board for frames
# =============================================================================

def read_exact(ser, count):
    data = bytearray()
    while len(data) < count:
        chunk = ser.read(count - len(data))
        if not chunk:
            raise TimeoutError("board stopped sending mid-frame")
        data += chunk
    return bytes(data)


def read_frame(ser, text_buffer):
    # Everything before "KOIF" is ordinary text (Serial.printf), so print it.
    window = bytearray()
    while True:
        byte = ser.read(1)
        if not byte:
            raise TimeoutError("no frame (is the new firmware uploaded?)")
        window += byte
        if window.endswith(MAGIC):
            text_buffer += window[:-len(MAGIC)]
            break
        if len(window) > 4096:                        # lots of text, flush some
            text_buffer += window[:-len(MAGIC)]
            del window[:-len(MAGIC)]
        flush_text(text_buffer)

    flush_text(text_buffer)
    size = read_exact(ser, 4)
    width = int.from_bytes(size[0:2], "little")
    height = int.from_bytes(size[2:4], "little")
    pixels = read_exact(ser, width * height * 2)
    return size + pixels


def flush_text(text_buffer):
    while b"\n" in text_buffer:
        line, _, rest = bytes(text_buffer).partition(b"\n")
        print("board:", line.decode("utf-8", "replace").rstrip())
        text_buffer[:] = rest


def serial_loop():
    global latest_frame
    while True:
        ser = None
        try:
            ser = serial.Serial()
            ser.port = PORT_NAME
            ser.timeout = 1.0
            ser.dtr = False   # don't poke the reset lines when opening
            ser.rts = False
            ser.open()
            print("connected to", PORT_NAME)
            ser.write(b"N")   # make sure the board isn't stuck in recording mode
            text_buffer = bytearray()
            frames = 0
            last_report = time.time()
            while True:
                request_start = time.time()
                with state_lock:
                    commands = b"".join(pending_commands)
                    pending_commands.clear()
                    is_recording = recording
                ser.write(commands + b"F")

                frame = read_frame(ser, text_buffer)
                with state_lock:
                    latest_frame = frame
                    if recording and len(recorded_frames) < MAX_RECORD_FRAMES:
                        recorded_frames.append(frame)

                frames += 1
                if time.time() - last_report >= 5:
                    print("viewer: %.1f frames/s" % (frames / (time.time() - last_report)))
                    frames, last_report = 0, time.time()

                if not is_recording:  # live view: don't hog the board
                    spare = 1.0 / LIVE_FPS - (time.time() - request_start)
                    if spare > 0:
                        time.sleep(spare)
        except (serial.SerialException, TimeoutError, OSError) as error:
            print("serial:", error, "- retrying in 1s")
            if ser is not None:
                try:
                    ser.close()
                except Exception:
                    pass
            time.sleep(1)


def start_recording():
    global recording
    with state_lock:
        recorded_frames.clear()
        recording = True
        pending_commands.append(b"R")
    print("recording...")


def stop_recording():
    global recording
    with state_lock:
        recording = False
        pending_commands.append(b"N")
        count = len(recorded_frames)
    print("recorded %d frames (%.1f s)" % (count, count / 25.0))


# =============================================================================
# Browser: serve the page, frames and recordings
# =============================================================================

PAGE = r"""<!doctype html>
<html><head><meta charset="utf-8"><title>Koi pond viewer</title>
<style>
  html, body { margin: 0; height: 100%; background: #111; color: #aaa; font: 13px sans-serif; }
  body { display: flex; flex-direction: column; align-items: center; justify-content: center; }
  canvas { image-rendering: pixelated; image-rendering: crisp-edges; }
  #bar { padding: 8px; display: flex; gap: 8px; align-items: center; }
  button, select { font: inherit; }
  #rec.on { background: #c33; color: white; }
</style></head>
<body>
  <canvas id="view"></canvas>
  <div id="bar">
    <button id="shot">Save PNG (S)</button>
    <button id="rec">Record GIF (R)</button>
    <label>GIF scale <select id="scale">
      <option>1</option><option>2</option><option selected>3</option><option>4</option>
    </select></label>
    <span id="info">waiting for frames...</span>
  </div>
<script>
const view = document.getElementById("view");
const info = document.getElementById("info");
const recButton = document.getElementById("rec");
const small = document.createElement("canvas");   // the frame at its real size
const smallCtx = small.getContext("2d");
let image = null;
let recording = false;
let busy = false;   // encoding a GIF

// ---------------------------------------------------------------- live view

function rgb565(v) {
  return [((v >> 11) & 31) * 255 / 31 | 0, ((v >> 5) & 63) * 255 / 63 | 0, (v & 31) * 255 / 31 | 0];
}

function fitToWindow() {
  if (!small.width) return;
  const scale = Math.max(1, Math.floor(Math.min(
      (innerWidth - 20) / small.width, (innerHeight - 60) / small.height)));
  view.width = small.width * scale;      // whole-number zoom keeps every pixel square
  view.height = small.height * scale;
  const ctx = view.getContext("2d");
  ctx.imageSmoothingEnabled = false;
  ctx.drawImage(small, 0, 0, view.width, view.height);
  if (!recording && !busy) info.textContent = small.width + " x " + small.height + " at " + scale + "x";
}

function showFrame(bytes) {
  const width = bytes[0] | (bytes[1] << 8);
  const height = bytes[2] | (bytes[3] << 8);
  if (small.width !== width || small.height !== height) {
    small.width = width; small.height = height;
    image = smallCtx.createImageData(width, height);
  }
  const out = image.data;
  for (let i = 0, p = 4; i < width * height; i++, p += 2) {
    const c = rgb565((bytes[p] << 8) | bytes[p + 1]);   // sprite stores high byte first
    out[i * 4] = c[0]; out[i * 4 + 1] = c[1]; out[i * 4 + 2] = c[2]; out[i * 4 + 3] = 255;
  }
  smallCtx.putImageData(image, 0, 0);
  fitToWindow();
}

async function poll() {
  try {
    const response = await fetch("/frame", { cache: "no-store" });
    if (response.status === 200) showFrame(new Uint8Array(await response.arrayBuffer()));
    if (recording) {
      const status = await (await fetch("/record/status", { cache: "no-store" })).json();
      info.textContent = "recording: " + status.frames + " frames (" + (status.frames / 25).toFixed(1) + " s)";
    }
  } catch (e) { info.textContent = "viewer.py not running?"; }
  setTimeout(poll, 100);
}

function download(blob, extension) {
  const link = document.createElement("a");
  link.download = "koi-" + new Date().toISOString().replace(/[:.]/g, "-") + "." + extension;
  link.href = URL.createObjectURL(blob);
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 10000);
}

function screenshot() {
  view.toBlob(blob => download(blob, "png"), "image/png");
}

// ---------------------------------------------------------------- recording

async function toggleRecording() {
  if (busy) return;
  if (!recording) {
    await fetch("/record/start", { method: "POST" });
    recording = true;
    recButton.classList.add("on");
    recButton.textContent = "Stop and save GIF (R)";
    return;
  }
  await fetch("/record/stop", { method: "POST" });
  recording = false;
  recButton.classList.remove("on");
  recButton.textContent = "Record GIF (R)";

  busy = true;
  info.textContent = "encoding GIF...";
  await new Promise(r => setTimeout(r, 30));   // let the text show before the heavy work
  try {
    const data = new Uint8Array(await (await fetch("/recording", { cache: "no-store" })).arrayBuffer());
    const scale = parseInt(document.getElementById("scale").value);
    const gif = encodeGif(splitFrames(data), scale, 4);   // 4/100 s per frame = 25 fps
    if (gif) {
      download(new Blob([gif], { type: "image/gif" }), "gif");
      info.textContent = "saved GIF (" + (gif.length / 1e6).toFixed(1) + " MB)";
    } else {
      info.textContent = "nothing recorded";
    }
  } catch (e) {
    info.textContent = "GIF failed: " + e;
  }
  busy = false;
}

// /recording is every frame back to back: width (2) height (2) pixels (w*h*2)
function splitFrames(data) {
  const frames = [];
  let p = 0;
  while (p + 4 <= data.length) {
    const width = data[p] | (data[p + 1] << 8);
    const height = data[p + 2] | (data[p + 3] << 8);
    const pixels = new Uint16Array(width * height);
    for (let i = 0, q = p + 4; i < pixels.length; i++, q += 2) pixels[i] = (data[q] << 8) | data[q + 1];
    frames.push({ width, height, pixels });
    p += 4 + width * height * 2;
  }
  return frames;
}

// ---------------------------------------------------------------- GIF encoder

function buildPalette(frames) {
  // Count every RGB565 colour used. Usually well under 256, so it's exact.
  const counts = new Map();
  for (const f of frames) for (const v of f.pixels) counts.set(v, (counts.get(v) || 0) + 1);
  const colours = [...counts.keys()].sort((a, b) => counts.get(b) - counts.get(a)).slice(0, 256);
  const rgb = colours.map(rgb565);
  const lookup = new Map();
  colours.forEach((v, i) => lookup.set(v, i));
  // Any colours past 256 (lots of blended lighting) map to their nearest neighbour.
  function indexOf(v) {
    let i = lookup.get(v);
    if (i !== undefined) return i;
    const c = rgb565(v);
    let best = 0, bestDist = Infinity;
    for (let j = 0; j < rgb.length; j++) {
      const dr = c[0] - rgb[j][0], dg = c[1] - rgb[j][1], db = c[2] - rgb[j][2];
      const d = dr * dr + dg * dg + db * db;
      if (d < bestDist) { bestDist = d; best = j; }
    }
    lookup.set(v, best);
    return best;
  }
  while (rgb.length < 256) rgb.push([0, 0, 0]);   // GIF wants a power-of-two table
  return { rgb, indexOf };
}

function encodeGif(frames, scale, delay) {
  if (frames.length === 0) return null;
  const width = frames[0].width * scale, height = frames[0].height * scale;
  const palette = buildPalette(frames);
  const out = [];
  const byte = b => out.push(b & 255);
  const word = w => { byte(w); byte(w >> 8); };
  const text = s => { for (const ch of s) byte(ch.charCodeAt(0)); };

  text("GIF89a");
  word(width); word(height);
  byte(0xF7); byte(0); byte(0);              // global colour table, 256 entries
  for (const c of palette.rgb) { byte(c[0]); byte(c[1]); byte(c[2]); }
  byte(0x21); byte(0xFF); byte(11); text("NETSCAPE2.0");
  byte(3); byte(1); word(0); byte(0);        // loop forever

  const indices = new Uint8Array(width * height);
  for (const f of frames) {
    // scale up by repeating pixels (crisp, no smoothing)
    for (let y = 0; y < height; y++) {
      const row = ((y / scale) | 0) * f.width;
      for (let x = 0; x < width; x++) indices[y * width + x] = palette.indexOf(f.pixels[row + ((x / scale) | 0)]);
    }
    byte(0x21); byte(0xF9); byte(4); byte(0); word(delay); byte(0); byte(0);   // frame delay
    byte(0x2C); word(0); word(0); word(width); word(height); byte(0);        // image descriptor
    byte(8);                                                                  // LZW minimum code size
    const compressed = lzw(indices, 8);
    for (let i = 0; i < compressed.length; i += 255) {                       // 255-byte sub-blocks
      const n = Math.min(255, compressed.length - i);
      byte(n);
      for (let j = 0; j < n; j++) out.push(compressed[i + j]);
    }
    byte(0);
  }
  byte(0x3B);
  return new Uint8Array(out);
}

function lzw(indices, minCodeSize) {
  const clearCode = 1 << minCodeSize, endCode = clearCode + 1;
  let codeSize = minCodeSize + 1, nextCode = endCode + 1;
  let table = new Map();
  const bytes = [];
  let buffer = 0, bits = 0;
  const emit = code => {
    buffer |= code << bits;
    bits += codeSize;
    while (bits >= 8) { bytes.push(buffer & 255); buffer >>>= 8; bits -= 8; }
  };

  emit(clearCode);
  let prefix = indices[0];
  for (let i = 1; i < indices.length; i++) {
    const k = indices[i];
    const key = (prefix << 8) | k;
    const found = table.get(key);
    if (found !== undefined) { prefix = found; continue; }
    emit(prefix);
    if (nextCode === 4096) {                 // table full: start over
      emit(clearCode);
      table = new Map();
      codeSize = minCodeSize + 1;
      nextCode = endCode + 1;
    } else {
      if (nextCode >= (1 << codeSize)) codeSize++;
      table.set(key, nextCode++);
    }
    prefix = k;
  }
  emit(prefix);
  emit(endCode);
  if (bits > 0) bytes.push(buffer & 255);
  return bytes;
}

// ---------------------------------------------------------------- controls

document.getElementById("shot").onclick = screenshot;
recButton.onclick = toggleRecording;
addEventListener("keydown", e => {
  if (e.key === "s" || e.key === "S") screenshot();
  if (e.key === "r" || e.key === "R") toggleRecording();
});
addEventListener("resize", fitToWindow);
poll();
</script></body></html>
""".encode("utf-8")


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/":
            self.reply(200, "text/html", PAGE)
        elif self.path == "/frame":
            with state_lock:
                frame = latest_frame
            if frame is None:
                self.reply(204, "text/plain", b"")
            else:
                self.reply(200, "application/octet-stream", frame)
        elif self.path == "/record/status":
            with state_lock:
                body = json.dumps({"recording": recording, "frames": len(recorded_frames)})
            self.reply(200, "application/json", body.encode())
        elif self.path == "/recording":
            with state_lock:
                body = b"".join(recorded_frames)
            self.reply(200, "application/octet-stream", body)
        else:
            self.reply(404, "text/plain", b"not found")

    def do_POST(self):
        if self.path == "/record/start":
            start_recording()
            self.reply(200, "text/plain", b"ok")
        elif self.path == "/record/stop":
            stop_recording()
            self.reply(200, "text/plain", b"ok")
        else:
            self.reply(404, "text/plain", b"not found")

    def reply(self, status, content_type, body):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):   # keep the console for board output
        pass


if __name__ == "__main__":
    threading.Thread(target=serial_loop, daemon=True).start()
    server = ThreadingHTTPServer(("127.0.0.1", HTTP_PORT), Handler)
    print("open http://localhost:%d in your browser (Ctrl+C to stop)" % HTTP_PORT)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
