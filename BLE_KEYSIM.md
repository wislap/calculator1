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

The host writes an 8-byte protocol-v1 packet to the event characteristic:

```text
byte 0: magic, 0xCA
byte 1: protocol version, 0x01
byte 2: sequence number, 0..255
byte 3: event type, 1 = down, 2 = up, 3 = click
byte 4: row, 1..4
byte 5: column, 1..12
byte 6: CRC16-CCITT low byte
byte 7: CRC16-CCITT high byte
```

The CRC is calculated over bytes 0..5 with initial value `0xffff` and
polynomial `0x1021`. The firmware rejects packets with a bad length, magic,
version, CRC, event type, row, or column. A repeated sequence number is accepted
but ignored so a retried BLE write does not trigger the same key twice.

Examples:

```text
ca 01 00 01 01 01 53 88   # SHIFT down, seq 0
ca 01 01 02 01 01 b7 a7   # SHIFT up, seq 1
ca 01 02 03 01 05 df 4b   # click 7, seq 2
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
If BLE disconnects while keys are held, the firmware releases all held keys.

## Linux Host

Install the BLE client dependency:

```bash
python3 -m pip install bleak
```

Run the web GUI:

```bash
python3 tools/keysim.py
```

It opens a local browser UI at:

```text
http://127.0.0.1:8765/
```

The browser queues key events and the local Python server processes them
serially, so a quick press/release cannot overtake itself before reaching BLE.

Run the same UI without hardware first:

```bash
python3 tools/keysim.py --dry-run
```

If the default port is occupied:

```bash
python3 tools/keysim.py --port 8876
```

If device discovery is slow or ambiguous, pass the BLE address directly:

```bash
python3 tools/keysim.py --address AA:BB:CC:DD:EE:FF
```

## Notes

Only BLE is used for simulated key input. The USB console can still be used for
firmware logs and flashing.
