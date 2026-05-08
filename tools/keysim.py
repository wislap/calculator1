#!/usr/bin/env python3
"""Interactive BLE key matrix simulator for the calculator firmware."""

from __future__ import annotations

import argparse
import asyncio
import json
import re
import subprocess
import sys
import threading
import webbrowser
from dataclasses import dataclass
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from typing import Awaitable


DEVICE_NAME = "Calculator Keys"
SERVICE_UUID = "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
EVENT_UUID = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"

KEYMAP: list[list[str]] = [
    ["SHIFT", "UP", "MODE", "PGUP", "7", "8", "9", "/", "sin", "cos", "tan", "DRG"],
    ["LEFT", "OK", "RIGHT", "VAR", "4", "5", "6", "*", "log", "ln", "sqrt", "^"],
    ["EXACT", "DOWN", "SET", "KEYMAP", "1", "2", "3", "-", "x2", "inv", "n!", "EXP"],
    ["CTRL", "BACK", "ANS", "PGDN", "0", ".", "=", "+", "(", ")", "pi", "e"],
]

SHORTCUTS: dict[str, tuple[int, int]] = {
    "0": (4, 5), "1": (3, 5), "2": (3, 6), "3": (3, 7),
    "4": (2, 5), "5": (2, 6), "6": (2, 7),
    "7": (1, 5), "8": (1, 6), "9": (1, 7),
    ".": (4, 6), "=": (4, 7), "+": (4, 8), "-": (3, 8),
    "*": (2, 8), "/": (1, 8), "(": (4, 9), ")": (4, 10), "^": (2, 12),
}

EVENT_CODES = {"D": 1, "U": 2, "K": 3}
PROTOCOL_MAGIC = 0xCA
PROTOCOL_VERSION = 0x01


def validate_position(row: int, col: int) -> None:
    if not (1 <= row <= 4 and 1 <= col <= 12):
        raise ValueError("row must be 1..4 and col must be 1..12")


def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for value in data:
        crc ^= value << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def packet(event: str, row: int, col: int, seq: int) -> bytes:
    validate_position(row, col)
    if event not in EVENT_CODES:
        raise ValueError(f"unknown event type: {event}")

    header = bytes((PROTOCOL_MAGIC, PROTOCOL_VERSION, seq & 0xFF, EVENT_CODES[event], row, col))
    checksum = crc16_ccitt(header)
    return header + checksum.to_bytes(2, "little")


def find_cached_bluez_address(name: str) -> str | None:
    try:
        result = subprocess.run(
            ["bluetoothctl", "devices"],
            check=False,
            capture_output=True,
            text=True,
            timeout=3,
        )
    except (OSError, subprocess.SubprocessError):
        return None

    if result.returncode != 0:
        return None

    pattern = re.compile(r"^Device\s+([0-9A-Fa-f:]{17})\s+(.+)$")
    for line in result.stdout.splitlines():
        match = pattern.match(line.strip())
        if match and match.group(2) == name:
            return match.group(1)
    return None


def bluez_device_connected(address: str) -> bool:
    try:
        result = subprocess.run(
            ["bluetoothctl", "info", address],
            check=False,
            capture_output=True,
            text=True,
            timeout=3,
        )
    except (OSError, subprocess.SubprocessError):
        return False

    return result.returncode == 0 and "\n\tConnected: yes\n" in result.stdout


def disconnect_bluez_device(address: str) -> None:
    subprocess.run(
        ["bluetoothctl", "disconnect", address],
        check=False,
        capture_output=True,
        text=True,
        timeout=5,
    )


@dataclass
class KeyWriter:
    dry_run: bool
    address: str | None = None
    name: str = DEVICE_NAME
    timeout: float = 10.0

    client: object | None = None
    loop: asyncio.AbstractEventLoop | None = None
    thread: threading.Thread | None = None
    write_lock: threading.Lock | None = None
    seq: int = 0

    @classmethod
    def open(cls, address: str | None, name: str, timeout: float, dry_run: bool) -> "KeyWriter":
        writer = cls(dry_run=dry_run, address=address, name=name, timeout=timeout)
        writer.write_lock = threading.Lock()
        if not dry_run:
            writer._start_loop()
            writer._run(writer._connect())
        return writer

    def _start_loop(self) -> None:
        self.loop = asyncio.new_event_loop()
        self.thread = threading.Thread(target=self.loop.run_forever, daemon=True)
        self.thread.start()

    def _run(self, coro: Awaitable[object]) -> object:
        assert self.loop is not None
        return asyncio.run_coroutine_threadsafe(coro, self.loop).result()

    async def _connect(self) -> None:
        try:
            from bleak import BleakClient, BleakScanner
        except ImportError as exc:
            raise SystemExit("error: install bleak first: python3 -m pip install bleak") from exc

        target = self.address
        device = None
        if target is None:
            cached = find_cached_bluez_address(self.name)
            if cached is not None:
                print(f"Using cached BLE device {self.name!r} at {cached}", file=sys.stderr)
                target = cached
        if target is not None and bluez_device_connected(target):
            print(f"Disconnecting stale BlueZ connection to {target}...", file=sys.stderr)
            disconnect_bluez_device(target)
            await asyncio.sleep(1.0)

        print(f"Scanning for BLE device {target or self.name!r}...", file=sys.stderr)
        device = await BleakScanner.find_device_by_filter(
            lambda dev, adv: (
                (target is not None and dev.address.upper() == target.upper())
                or dev.name == self.name
                or adv.local_name == self.name
                or SERVICE_UUID.lower() in [uuid.lower() for uuid in adv.service_uuids]
            ),
            timeout=self.timeout,
        )
        if device is None:
            hint = f" Try: bluetoothctl disconnect {target}" if target is not None else ""
            raise SystemExit(f"error: BLE device {target or self.name!r} not found after scanning.{hint}")
        target = device.address

        print(f"Connecting to BLE device {target}...", file=sys.stderr)
        client = BleakClient(device, timeout=self.timeout)
        await client.connect()
        if not client.is_connected:
            raise SystemExit("error: BLE connection failed")
        self.client = client

    async def _disconnect_client(self) -> None:
        if self.client is not None:
            await self.client.disconnect()
            self.client = None

    def make_packet(self, event: str, row: int, col: int) -> bytes:
        payload = packet(event, row, col, self.seq)
        self.seq = (self.seq + 1) & 0xFF
        return payload

    async def _write_packet(self, payload: bytes) -> None:
        assert self.client is not None
        await self.client.write_gatt_char(EVENT_UUID, payload, response=True)

    async def _reconnect(self) -> None:
        await self._disconnect_client()
        await asyncio.sleep(0.5)
        await self._connect()

    def send_event(self, event: str, row: int, col: int) -> str:
        assert self.write_lock is not None
        with self.write_lock:
            payload = self.make_packet(event, row, col)
            label = KEYMAP[row - 1][col - 1]
            if self.dry_run:
                return f"dry-run: {payload.hex(' ')} seq={payload[2]} {event} {row} {col} -> {label}"

            try:
                self._run(self._write_packet(payload))
            except Exception:
                self._run(self._reconnect())
                self._run(self._write_packet(payload))
            return f"sent: {event} {row} {col} -> {label}"

    def close(self) -> None:
        if self.client is not None:
            self._run(self._disconnect_client())
            self.client = None
        if self.loop is not None:
            self.loop.call_soon_threadsafe(self.loop.stop)
            self.loop = None
        if self.thread is not None:
            self.thread.join(timeout=2)
            self.thread = None


WEB_PAGE = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Calculator BLE Key Simulator</title>
<style>
:root {
  color-scheme: light dark;
  --bg: #f7f7f3;
  --ink: #1d2329;
  --muted: #64707d;
  --line: #c9cfd4;
  --key: #ffffff;
  --key-pressed: #9fd0ff;
  --group: #eef2f5;
  --screen: #101418;
  --screen-ink: #d9f6e8;
  --screen-muted: #77a895;
  --accent: #2f7dd1;
}
@media (prefers-color-scheme: dark) {
  :root {
    --bg: #181b1f;
    --ink: #eef1f4;
    --muted: #a5adb6;
    --line: #3f4750;
    --key: #242a30;
    --key-pressed: #2369a1;
    --group: #20262c;
    --screen: #080b0d;
    --screen-ink: #d7ffec;
    --screen-muted: #77a895;
    --accent: #75b7ff;
  }
}
* { box-sizing: border-box; }
body {
  margin: 0;
  min-height: 100vh;
  background: var(--bg);
  color: var(--ink);
  font: 14px/1.4 system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif;
}
main {
  width: min(1240px, calc(100vw - 24px));
  margin: 0 auto;
  padding: 16px 0 20px;
}
header {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  gap: 16px;
  padding: 4px 0 14px;
}
.workbench {
  display: grid;
  grid-template-columns: minmax(680px, 1.45fr) minmax(420px, 0.9fr);
  gap: 22px;
  align-items: start;
}
.display-rig {
  display: grid;
  grid-template-columns: minmax(132px, 0.8fr) minmax(300px, 1.55fr) minmax(132px, 0.8fr);
  gap: 12px;
  align-items: center;
}
.screen-wrap {
  min-width: 0;
}
.screen-label {
  color: var(--muted);
  font-size: 12px;
  font-weight: 650;
  margin-bottom: 6px;
  text-align: center;
}
.screen {
  border: 1px solid #0b0e11;
  background: var(--screen);
  color: var(--screen-ink);
  box-shadow: inset 0 0 0 2px rgba(255,255,255,0.04);
  overflow: hidden;
}
.mini-screen {
  aspect-ratio: 2.35 / 1;
  padding: 10px;
  font: 13px/1.25 ui-monospace, "SFMono-Regular", Menlo, Consolas, monospace;
  display: grid;
  grid-template-rows: repeat(4, 1fr);
  align-items: center;
}
.tft-screen {
  aspect-ratio: 5 / 4;
  padding: 12px;
  font: 13px/1.3 ui-monospace, "SFMono-Regular", Menlo, Consolas, monospace;
  display: grid;
  grid-template-rows: 18px minmax(96px, auto) 1fr 34px;
  gap: 8px;
}
.screen-main,
.mini-line {
  font-size: 13px;
  font-weight: 700;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.mini-line.muted {
  color: var(--screen-muted);
}
.tft-top {
  display: flex;
  justify-content: space-between;
  gap: 8px;
  color: var(--screen-muted);
  font-size: 12px;
}
.math-area {
  min-height: 0;
  display: flex;
  align-items: flex-start;
  justify-content: flex-start;
  overflow: auto;
  font-family: "STIX Two Math", "Cambria Math", "Times New Roman", serif;
  font-size: 26px;
  line-height: 1.12;
  color: var(--screen-ink);
  padding-top: 2px;
}
.math-row {
  display: flex;
  align-items: flex-start;
  gap: 5px;
  flex-wrap: wrap;
}
.tft-body {
  min-height: 0;
}
.frac {
  display: inline-grid;
  grid-template-rows: auto 1px auto;
  align-items: center;
  justify-items: center;
  min-width: 24px;
  margin: 0 2px;
  vertical-align: middle;
}
.frac-line {
  width: 100%;
  border-top: 2px solid currentColor;
}
.frac-num,
.frac-den {
  padding: 0 4px;
  font-size: 0.78em;
}
.cursor {
  display: inline-block;
  width: 2px;
  height: 1.15em;
  background: var(--screen-ink);
  transform: translateY(0.12em);
}
.tft-bottom {
  display: flex;
  justify-content: flex-end;
  align-items: end;
  gap: 8px;
  min-width: 0;
}
.answer {
  max-width: 100%;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
  font-family: "STIX Two Math", "Cambria Math", "Times New Roman", serif;
  font-size: 20px;
  font-weight: 700;
}
h1 {
  margin: 0;
  font-size: 20px;
  font-weight: 650;
  letter-spacing: 0;
}
#status {
  min-width: 220px;
  text-align: right;
  color: var(--muted);
  white-space: nowrap;
}
.pads {
  display: grid;
  grid-template-columns: repeat(3, minmax(220px, 1fr));
  gap: 18px;
  align-items: start;
}
.pad {
  min-width: 0;
}
.group {
  padding: 6px 8px;
  border: 1px solid var(--line);
  background: var(--group);
  color: var(--muted);
  font-size: 12px;
  font-weight: 650;
  text-align: center;
  margin-bottom: 6px;
}
.keys {
  display: grid;
  grid-template-columns: repeat(4, minmax(52px, 1fr));
  gap: 6px;
}
.key {
  height: 58px;
  border: 1px solid var(--line);
  border-radius: 6px;
  background: var(--key);
  color: var(--ink);
  font: inherit;
  font-weight: 650;
  cursor: pointer;
  user-select: none;
  touch-action: none;
}
.key:active,
.key.pressed {
  background: var(--key-pressed);
  transform: translateY(1px);
}
@media (max-width: 760px) {
  main { width: calc(100vw - 12px); padding-top: 8px; }
  header { display: block; }
  #status { min-width: 0; text-align: left; margin-top: 4px; }
  .workbench { grid-template-columns: 1fr; gap: 14px; }
  .display-rig { grid-template-columns: 1fr 1.4fr 1fr; gap: 6px; }
  .mini-screen { padding: 6px; font-size: 9px; }
  .tft-screen { padding: 8px; }
  .math-area { font-size: 18px; }
  .answer { font-size: 14px; }
  .mini-line { font-size: 9px; }
  .pads { gap: 14px; grid-template-columns: 1fr; }
  .keys { gap: 4px; grid-template-columns: repeat(4, minmax(42px, 1fr)); }
  .key { height: 44px; padding: 0; font-size: 11px; }
  .group { font-size: 10px; padding: 4px 2px; }
}
</style>
</head>
<body>
<main>
  <header>
    <h1>Calculator BLE Key Simulator</h1>
    <div id="status">ready</div>
  </header>
  <section class="workbench">
    <section class="pads" id="board"></section>
    <section class="display-rig" aria-label="virtual displays">
      <div class="screen-wrap">
        <div class="screen-label">OLED A</div>
        <div class="screen mini-screen" id="oled-status">
          <div class="mini-line" data-field="left1">CALC EX</div>
          <div class="mini-line" data-field="left2">RAD</div>
          <div class="mini-line muted" data-field="left3">SHIFT off</div>
          <div class="mini-line muted" data-field="left4">BLE ready</div>
        </div>
      </div>
      <div class="screen-wrap">
        <div class="screen-label">1.8 TFT</div>
        <div class="screen tft-screen" id="tft-main">
          <div class="tft-top">
            <span data-field="tftMode">EX</span>
            <span data-field="tftAngle">RAD</span>
          </div>
          <div class="math-area" data-field="expr"></div>
          <div class="tft-body"></div>
          <div class="tft-bottom">
            <div class="answer" data-field="answer">0</div>
          </div>
        </div>
      </div>
      <div class="screen-wrap">
        <div class="screen-label">OLED B</div>
        <div class="screen mini-screen" id="oled-context">
          <div class="mini-line" data-field="right1">ANS --</div>
          <div class="mini-line" data-field="right2">Key --</div>
          <div class="mini-line muted" data-field="right3">x --</div>
          <div class="mini-line muted" data-field="right4">f(x) --</div>
        </div>
      </div>
    </section>
  </section>
</main>
<script>
const keymap = __KEYMAP__;
const shortcuts = __SHORTCUTS__;
const board = document.getElementById("board");
const statusEl = document.getElementById("status");
const held = new Set();
const buttons = new Map();
const screenFields = Object.fromEntries(
  [...document.querySelectorAll("[data-field]")].map(node => [node.dataset.field, node])
);
const appModel = {
  mode: "CALC",
  exact: true,
  angle: "RAD",
  tokens: [],
  ans: "--",
  lastKey: "--",
  shift: false,
  editingDenominator: false,
};
let sendQueue = Promise.resolve();

function setStatus(text) {
  statusEl.textContent = text;
}

function setField(name, text) {
  const node = screenFields[name];
  if (node) node.textContent = text;
}

function fractionNode(numerator, denominator) {
  const frac = document.createElement("span");
  frac.className = "frac";
  const num = document.createElement("span");
  num.className = "frac-num";
  num.textContent = numerator || " ";
  const line = document.createElement("span");
  line.className = "frac-line";
  const den = document.createElement("span");
  den.className = "frac-den";
  den.textContent = denominator || " ";
  frac.append(num, line, den);
  return frac;
}

function expressionText() {
  return appModel.tokens.map(token => token.type === "frac" ? `${token.num}/${token.den}` : token.text).join("");
}

function appendMathText(text) {
  const last = appModel.tokens[appModel.tokens.length - 1];
  if (appModel.editingDenominator && last?.type === "frac") {
    last.den = last.den.trim() ? `${last.den}${text}` : text;
    return;
  }
  appModel.tokens.push({type: "text", text});
}

function renderExpression() {
  const area = screenFields.expr;
  if (!area) return;
  area.replaceChildren();
  const row = document.createElement("div");
  row.className = "math-row";
  if (appModel.tokens.length === 0) {
    const zero = document.createElement("span");
    zero.textContent = "0";
    row.appendChild(zero);
  } else {
    for (const token of appModel.tokens) {
      if (token.type === "frac") {
        row.appendChild(fractionNode(token.num, token.den));
      } else {
        const span = document.createElement("span");
        span.textContent = token.text;
        row.appendChild(span);
      }
    }
  }
  const cursor = document.createElement("span");
  cursor.className = "cursor";
  row.appendChild(cursor);
  area.appendChild(row);
}

function renderVirtualDisplays() {
  setField("left1", `${appModel.mode} ${appModel.exact ? "EX" : "AP"}`);
  setField("left2", appModel.angle);
  setField("left3", `SHIFT ${appModel.shift ? "on" : "off"}`);
  setField("left4", held.size ? `${held.size} held` : "BLE");
  setField("tftMode", appModel.exact ? "EXACT" : "APPROX");
  setField("tftAngle", appModel.angle);
  setField("answer", appModel.ans === "--" ? "0" : appModel.ans);
  setField("right1", `ANS ${appModel.ans}`);
  setField("right2", `KEY ${appModel.lastKey}`);
  setField("right3", appModel.mode === "SETTINGS" ? "SETTINGS" : "x --");
  setField("right4", appModel.mode === "KEYMAP" ? "KEYMAP" : "f(x) --");
  renderExpression();
}

function applyVirtualKey(label, pressed) {
  appModel.lastKey = pressed ? label : `${label} up`;
  if (!pressed) {
    renderVirtualDisplays();
    return;
  }
  if (/^[0-9.]$/.test(label)) {
    appendMathText(label);
  } else if (["+", "-", "*", "^", "(", ")"].includes(label)) {
    appModel.editingDenominator = false;
    appendMathText(label);
  } else if (label === "/") {
    const numerator = expressionText() || " ";
    appModel.tokens = [{type: "frac", num: numerator, den: " "}];
    appModel.editingDenominator = true;
  } else if (["sin", "cos", "tan", "log", "ln", "sqrt"].includes(label)) {
    appendMathText(`${label}(`);
  } else if (label === "pi" || label === "e") {
    appendMathText(label);
  } else if (label === "BACK") {
    const last = appModel.tokens[appModel.tokens.length - 1];
    if (appModel.editingDenominator && last?.type === "frac" && last.den.trim()) {
      last.den = last.den.slice(0, -1) || " ";
    } else {
      appModel.tokens.pop();
      appModel.editingDenominator = false;
    }
  } else if (label === "=") {
    appModel.ans = expressionText() || "0";
    appModel.editingDenominator = false;
  } else if (label === "EXACT") {
    appModel.exact = !appModel.exact;
  } else if (label === "SHIFT") {
    appModel.shift = !appModel.shift;
  } else if (label === "MODE") {
    appModel.mode = appModel.mode === "CALC" ? "SETTINGS" : "CALC";
  } else if (label === "KEYMAP") {
    appModel.mode = appModel.mode === "KEYMAP" ? "CALC" : "KEYMAP";
  } else if (label === "ANS") {
    appendMathText("ANS");
  }
  renderVirtualDisplays();
}

async function sendNow(eventType, row, col) {
  const response = await fetch("/event", {
    method: "POST",
    headers: {"content-type": "application/json"},
    body: JSON.stringify({event: eventType, row, col}),
  });
  const data = await response.json();
  setStatus(data.status || data.error || "sent");
}

function send(eventType, row, col) {
  sendQueue = sendQueue
    .then(() => sendNow(eventType, row, col))
    .catch(error => setStatus(String(error)));
  return sendQueue;
}

function keyId(row, col) {
  return `${row}:${col}`;
}

function press(row, col) {
  const id = keyId(row, col);
  if (held.has(id)) return;
  held.add(id);
  buttons.get(id)?.classList.add("pressed");
  applyVirtualKey(keymap[row - 1][col - 1], true);
  send("D", row, col);
}

function release(row, col) {
  const id = keyId(row, col);
  if (!held.has(id)) return;
  held.delete(id);
  buttons.get(id)?.classList.remove("pressed");
  applyVirtualKey(keymap[row - 1][col - 1], false);
  send("U", row, col);
}

function makeButton(row, col, label) {
    const button = document.createElement("button");
    button.className = "key";
    button.textContent = label;
    button.addEventListener("pointerdown", event => {
      event.preventDefault();
      button.setPointerCapture(event.pointerId);
      press(row, col);
    });
    button.addEventListener("pointerup", event => {
      event.preventDefault();
      release(row, col);
    });
    button.addEventListener("pointercancel", () => release(row, col));
    button.addEventListener("lostpointercapture", () => release(row, col));
    buttons.set(keyId(row, col), button);
    return button;
}

function addPad(name, startCol) {
  const pad = document.createElement("section");
  pad.className = "pad";

  const title = document.createElement("div");
  title.className = "group";
  title.textContent = name;
  pad.appendChild(title);

  const keys = document.createElement("div");
  keys.className = "keys";
  for (let r = 0; r < keymap.length; r++) {
    for (let c = startCol; c < startCol + 4; c++) {
      keys.appendChild(makeButton(r + 1, c + 1, keymap[r][c]));
    }
  }
  pad.appendChild(keys);
  board.appendChild(pad);
}

addPad("Control / Navigation", 0);
addPad("Main Input", 4);
addPad("Science / Functions", 8);
renderVirtualDisplays();

window.addEventListener("keydown", event => {
  if (event.repeat) return;
  const pos = shortcuts[event.key];
  if (!pos) return;
  event.preventDefault();
  press(pos[0], pos[1]);
});

window.addEventListener("keyup", event => {
  const pos = shortcuts[event.key];
  if (!pos) return;
  event.preventDefault();
  release(pos[0], pos[1]);
});

window.addEventListener("beforeunload", () => {
  navigator.sendBeacon("/release-all");
});
</script>
</body>
</html>
"""


def make_web_handler(writer: KeyWriter) -> type[BaseHTTPRequestHandler]:
    keymap_json = json.dumps(KEYMAP)
    shortcuts_json = json.dumps(SHORTCUTS)
    page = WEB_PAGE.replace("__KEYMAP__", keymap_json).replace("__SHORTCUTS__", shortcuts_json)

    class KeysimWebHandler(BaseHTTPRequestHandler):
        def log_message(self, format: str, *args: object) -> None:
            return

        def send_json(self, status: int, payload: dict[str, str]) -> None:
            body = json.dumps(payload).encode()
            self.send_response(status)
            self.send_header("content-type", "application/json")
            self.send_header("content-length", str(len(body)))
            self.send_header("connection", "close")
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self) -> None:
            if self.path != "/":
                self.send_error(404)
                return
            body = page.encode()
            self.send_response(200)
            self.send_header("content-type", "text/html; charset=utf-8")
            self.send_header("content-length", str(len(body)))
            self.send_header("connection", "close")
            self.end_headers()
            self.wfile.write(body)

        def do_POST(self) -> None:
            if self.path == "/release-all":
                try:
                    with self.server.event_lock:
                        for row, col in list(self.server.held_keys):
                            writer.send_event("U", row, col)
                        self.server.held_keys.clear()
                    self.send_json(200, {"status": "released"})
                except Exception as exc:
                    self.send_json(400, {"error": str(exc)})
                return

            if self.path != "/event":
                self.send_error(404)
                return

            try:
                length = int(self.headers.get("content-length", "0"))
                data = json.loads(self.rfile.read(length).decode())
                event = data["event"]
                row = int(data["row"])
                col = int(data["col"])
                with self.server.event_lock:
                    status = writer.send_event(event, row, col)
                    if event == "D":
                        self.server.held_keys.add((row, col))
                    elif event in {"U", "K"}:
                        self.server.held_keys.discard((row, col))
                self.send_json(200, {"status": status})
            except Exception as exc:
                self.send_json(400, {"error": str(exc)})

    return KeysimWebHandler


def run_web(writer: KeyWriter, host: str, port: int) -> None:
    server = ThreadingHTTPServer((host, port), make_web_handler(writer))
    server.held_keys = set()
    server.event_lock = threading.Lock()
    url = f"http://{host}:{server.server_port}/"
    print(f"Web GUI: {url}")
    threading.Thread(target=webbrowser.open, args=(url,), daemon=True).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print()
    finally:
        with server.event_lock:
            for row, col in list(server.held_keys):
                writer.send_event("U", row, col)
            server.held_keys.clear()
        server.server_close()


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Send simulated calculator keys over BLE.")
    parser.add_argument("--address", help="BLE device address; skips name scan")
    parser.add_argument("--name", default=DEVICE_NAME, help=f"BLE device name, default: {DEVICE_NAME!r}")
    parser.add_argument("--timeout", type=float, default=10.0)
    parser.add_argument("--dry-run", action="store_true", help="do not use BLE, only show packets")
    parser.add_argument("--host", default="127.0.0.1", help="web server host")
    parser.add_argument("--port", type=int, default=8765, help="web server port")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    writer = KeyWriter.open(args.address, args.name, args.timeout, args.dry_run)
    try:
        run_web(writer, args.host, args.port)
        return 0
    finally:
        writer.close()


if __name__ == "__main__":
    raise SystemExit(main())
