# BLE Key Simulator

The Linux host now sends simulated key positions over Bluetooth Low Energy.
The ESP32-S3 advertises as:

```text
Calculator Keys
```

## BLE GATT

Service UUID:

```text
6e400001-b5a3-f393-e0a9-e50e24dcca9e
```

Event characteristic UUID:

```text
6e400002-b5a3-f393-e0a9-e50e24dcca9e
```

The host writes a 4-byte packet to the event characteristic:

```text
byte 0: 'C'
byte 1: event type, 1 = down, 2 = up, 3 = click
byte 2: row, 1..4
byte 3: column, 1..12
```

Examples:

```text
43 01 01 01   # SHIFT down
43 02 01 01   # SHIFT up
43 03 01 05   # click 7
```

## Firmware

Build:

```bash
.venv-pio/bin/pio run
```

Upload:

```bash
.venv-pio/bin/pio run -t upload
```

The firmware initializes the OLED, starts NimBLE, and advertises the custom key
service. Received BLE packets are converted into the shared key event layer.

## Linux Host

Install the BLE client dependency:

```bash
python3 -m pip install bleak
```

Run the graphical UI:

```bash
python3 tools/keysim.py
```

Run without hardware first:

```bash
python3 tools/keysim.py --dry-run
```

Send one key:

```bash
python3 tools/keysim.py --send 1 5
```

Use the fallback line UI:

```bash
python3 tools/keysim.py --plain
```

Use the terminal grid UI:

```bash
python3 tools/keysim.py --curses
```

If device discovery is slow or ambiguous, pass the BLE address directly:

```bash
python3 tools/keysim.py --address AA:BB:CC:DD:EE:FF
```

## Notes

Only BLE is used for simulated key input. The USB console can still be used for
firmware logs and flashing.
