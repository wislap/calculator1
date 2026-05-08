#!/usr/bin/env python3
"""Interactive BLE key matrix simulator for the calculator firmware."""

from __future__ import annotations

import argparse
import asyncio
import curses
import sys
import threading
import tkinter as tk
from dataclasses import dataclass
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


def validate_position(row: int, col: int) -> None:
    if not (1 <= row <= 4 and 1 <= col <= 12):
        raise ValueError("row must be 1..4 and col must be 1..12")


def packet(event: str, row: int, col: int) -> bytes:
    validate_position(row, col)
    return bytes((ord("C"), EVENT_CODES[event], row, col))


@dataclass
class KeyWriter:
    dry_run: bool
    address: str | None = None
    name: str = DEVICE_NAME
    timeout: float = 10.0

    client: object | None = None
    loop: asyncio.AbstractEventLoop | None = None
    thread: threading.Thread | None = None

    @classmethod
    def open(cls, address: str | None, name: str, timeout: float, dry_run: bool) -> "KeyWriter":
        writer = cls(dry_run=dry_run, address=address, name=name, timeout=timeout)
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
        if target is None:
            print(f"Scanning for BLE device named {self.name!r}...", file=sys.stderr)
            device = await BleakScanner.find_device_by_filter(
                lambda dev, adv: dev.name == self.name or adv.local_name == self.name,
                timeout=self.timeout,
            )
            if device is None:
                raise SystemExit(f"error: BLE device {self.name!r} not found")
            target = device.address

        client = BleakClient(target, timeout=self.timeout)
        await client.connect()
        if not client.is_connected:
            raise SystemExit("error: BLE connection failed")
        self.client = client

    async def _send(self, event: str, row: int, col: int) -> None:
        assert self.client is not None
        await self.client.write_gatt_char(EVENT_UUID, packet(event, row, col), response=True)

    def send_event(self, event: str, row: int, col: int) -> str:
        payload = packet(event, row, col)
        label = KEYMAP[row - 1][col - 1]
        if self.dry_run:
            return f"dry-run: {payload.hex(' ')} {event} {row} {col} -> {label}"
        self._run(self._send(event, row, col))
        return f"sent: {event} {row} {col} -> {label}"

    def send_key(self, row: int, col: int) -> str:
        return self.send_event("K", row, col)

    def close(self) -> None:
        if self.client is not None:
            self._run(self.client.disconnect())
            self.client = None
        if self.loop is not None:
            self.loop.call_soon_threadsafe(self.loop.stop)
            self.loop = None
        if self.thread is not None:
            self.thread.join(timeout=2)
            self.thread = None


def draw(stdscr: curses.window, selected_row: int, selected_col: int, status: str) -> None:
    stdscr.erase()
    stdscr.addstr(0, 0, "4x12 calculator BLE key simulator")
    stdscr.addstr(1, 0, "Arrows move, Enter/Space sends, direct keys send numbers/operators, q exits.")
    stdscr.addstr(3, 0, "        Keypad 1             ||      Keypad 2       ||      Keypad 3")

    cell_w = 8
    start_y = 5
    for r, row in enumerate(KEYMAP):
        x = 0
        for c, label in enumerate(row):
            if c in (4, 8):
                stdscr.addstr(start_y + r, x, "|| ")
                x += 3
            attr = curses.A_REVERSE if (r == selected_row and c == selected_col) else curses.A_NORMAL
            stdscr.addstr(start_y + r, x, f"{label:^{cell_w - 1}}", attr)
            x += cell_w

    stdscr.addstr(start_y + 6, 0, status[: curses.COLS - 1])
    stdscr.refresh()


def run_curses(stdscr: curses.window, writer: KeyWriter) -> None:
    curses.curs_set(0)
    stdscr.keypad(True)
    row = 0
    col = 0
    status = "ready"

    while True:
        draw(stdscr, row, col, status)
        key = stdscr.get_wch()

        if key in ("q", "Q"):
            return
        if key == curses.KEY_UP:
            row = max(0, row - 1)
        elif key == curses.KEY_DOWN:
            row = min(3, row + 1)
        elif key == curses.KEY_LEFT:
            col = max(0, col - 1)
        elif key == curses.KEY_RIGHT:
            col = min(11, col + 1)
        elif key in ("\n", "\r", " "):
            status = writer.send_key(row + 1, col + 1)
        elif isinstance(key, str) and key in SHORTCUTS:
            send_row, send_col = SHORTCUTS[key]
            row = send_row - 1
            col = send_col - 1
            status = writer.send_key(send_row, send_col)
        else:
            status = f"ignored: {key!r}"


def run_plain(writer: KeyWriter) -> None:
    print("4x12 calculator BLE key simulator")
    print("Input: '<row> <col>', 'd <row> <col>', 'u <row> <col>', direct key, or 'q'.")

    while True:
        try:
            text = input("> ").strip()
        except EOFError:
            print()
            return

        if not text:
            continue
        if text.lower() in {"q", "quit", "exit"}:
            return

        try:
            if text in SHORTCUTS:
                row, col = SHORTCUTS[text]
                print(writer.send_key(row, col))
                continue

            parts = text.replace(",", " ").split()
            if len(parts) == 3 and parts[0].lower() in {"d", "down", "u", "up"}:
                event = "D" if parts[0].lower() in {"d", "down"} else "U"
                print(writer.send_event(event, int(parts[1]), int(parts[2])))
                continue

            if len(parts) == 2:
                print(writer.send_key(int(parts[0]), int(parts[1])))
                continue
        except ValueError as exc:
            print(f"error: {exc}")
            continue

        print("error: unknown input")


class KeysimWindow:
    def __init__(self, writer: KeyWriter) -> None:
        self.writer = writer
        self.root = tk.Tk()
        self.root.title("Calculator BLE Key Simulator")
        self.status = tk.StringVar(value="ready")
        self.held: set[tuple[int, int]] = set()
        self.buttons: dict[tuple[int, int], tk.Button] = {}

        self.root.bind("<KeyPress>", self.on_key_press)
        self.root.bind("<KeyRelease>", self.on_key_release)
        self.root.protocol("WM_DELETE_WINDOW", self.close)
        self.build_grid()

    def build_grid(self) -> None:
        tk.Label(self.root, text="4x12 Calculator BLE Key Simulator", font=("sans", 14, "bold"),
                 padx=12, pady=8).grid(row=0, column=0, columnspan=14, sticky="we")

        for index, name in enumerate(("Control / Navigation", "Main Input", "Science / Functions")):
            tk.Label(self.root, text=name, font=("sans", 10, "bold")).grid(
                row=1, column=index * 5, columnspan=4, sticky="we", padx=4,
            )

        for r, row_values in enumerate(KEYMAP, start=1):
            grid_col = 0
            for c, label in enumerate(row_values, start=1):
                if c in (5, 9):
                    tk.Frame(self.root, width=2, bg="#777").grid(row=r + 1, column=grid_col, sticky="ns", padx=5)
                    grid_col += 1

                button = tk.Button(self.root, text=label, width=8, height=2, relief=tk.RAISED,
                                   bg="#f0f0f0", activebackground="#d8e8ff")
                button.grid(row=r + 1, column=grid_col, padx=2, pady=2, sticky="nsew")
                button.bind("<ButtonPress-1>", lambda _event, rr=r, cc=c: self.press(rr, cc))
                button.bind("<ButtonRelease-1>", lambda _event, rr=r, cc=c: self.release(rr, cc))
                button.bind("<Leave>", lambda _event, rr=r, cc=c: self.release(rr, cc))
                self.buttons[(r, c)] = button
                grid_col += 1

        tk.Label(self.root, textvariable=self.status, anchor="w", padx=8, pady=6).grid(
            row=7, column=0, columnspan=14, sticky="we",
        )
        tk.Label(self.root, text="Mouse press sends BLE down, release sends BLE up.",
                 anchor="w", padx=8, fg="#444").grid(row=8, column=0, columnspan=14, sticky="we")

        for col in range(14):
            self.root.columnconfigure(col, weight=1)

    def set_button_state(self, row: int, col: int, pressed: bool) -> None:
        button = self.buttons.get((row, col))
        if button is not None:
            button.configure(relief=tk.SUNKEN if pressed else tk.RAISED, bg="#9fd0ff" if pressed else "#f0f0f0")

    def press(self, row: int, col: int) -> None:
        key = (row, col)
        if key in self.held:
            return
        self.held.add(key)
        self.set_button_state(row, col, True)
        self.status.set(self.writer.send_event("D", row, col))

    def release(self, row: int, col: int) -> None:
        key = (row, col)
        if key not in self.held:
            return
        self.held.remove(key)
        self.set_button_state(row, col, False)
        self.status.set(self.writer.send_event("U", row, col))

    def on_key_press(self, event: tk.Event) -> None:
        if event.char in SHORTCUTS:
            self.press(*SHORTCUTS[event.char])

    def on_key_release(self, event: tk.Event) -> None:
        if event.char in SHORTCUTS:
            self.release(*SHORTCUTS[event.char])

    def close(self) -> None:
        for row, col in list(self.held):
            self.writer.send_event("U", row, col)
        self.root.destroy()

    def run(self) -> None:
        self.root.mainloop()


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Send simulated calculator keys over BLE.")
    parser.add_argument("--address", help="BLE device address; skips name scan")
    parser.add_argument("--name", default=DEVICE_NAME, help=f"BLE device name, default: {DEVICE_NAME!r}")
    parser.add_argument("--timeout", type=float, default=10.0)
    parser.add_argument("--dry-run", action="store_true", help="do not use BLE, only show packets")
    parser.add_argument("--send", nargs=2, metavar=("ROW", "COL"), type=int, help="send one click and exit")
    parser.add_argument("--plain", action="store_true", help="use a simple line-based UI")
    parser.add_argument("--curses", action="store_true", help="use terminal grid UI")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    writer = KeyWriter.open(args.address, args.name, args.timeout, args.dry_run)
    try:
        if args.send:
            print(writer.send_key(args.send[0], args.send[1]))
        elif args.plain:
            run_plain(writer)
        elif args.curses:
            curses.wrapper(run_curses, writer)
        else:
            try:
                KeysimWindow(writer).run()
            except tk.TclError as exc:
                print(f"tk unavailable ({exc}); falling back to plain mode.", file=sys.stderr)
                run_plain(writer)
        return 0
    finally:
        writer.close()


if __name__ == "__main__":
    raise SystemExit(main())
