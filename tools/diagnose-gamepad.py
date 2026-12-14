#!/usr/bin/env python3
"""Record raw Linux joystick codes for labeled physical gamepad controls."""
import argparse
import json
import os
import select
import struct
import time
from pathlib import Path

EVENT = struct.Struct("<IhBB")
CONTROLS = [
    "D-pad Up", "D-pad Down", "D-pad Left", "D-pad Right",
    "Left stick Up", "Left stick Down", "Left stick Left", "Left stick Right",
    "A", "B", "X", "Y", "Left shoulder", "Right shoulder", "Start", "Back",
]


def find_device(requested):
    if requested:
        return Path(requested)
    for entry in sorted(Path("/sys/class/input").glob("js*")):
        name_file = entry / "device/name"
        if name_file.exists() and "8BitDo Pro 2" in name_file.read_text():
            return Path("/dev/input") / entry.name
    raise SystemExit("8BitDo Pro 2 joystick not found; pass --device /dev/input/jsN")


def drain(fd):
    while select.select([fd], [], [], 0)[0]:
        try:
            os.read(fd, 4096)
        except BlockingIOError:
            break


def capture(fd, seconds):
    found = []
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if not select.select([fd], [], [], min(0.1, end - time.monotonic()))[0]:
            continue
        try:
            raw = os.read(fd, EVENT.size * 32)
        except BlockingIOError:
            continue
        for offset in range(0, len(raw) - EVENT.size + 1, EVENT.size):
            _, value, kind, number = EVENT.unpack_from(raw, offset)
            if kind & 0x80:
                continue
            kind &= 0x7f
            if kind == 1 and value == 1:
                found.append({"type": "button", "number": number, "value": value})
            elif kind == 2 and abs(value) >= 16000:
                found.append({"type": "axis", "number": number, "value": value})
    unique = []
    for event in found:
        if event not in unique:
            unique.append(event)
    return unique


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--device", help="Linux joystick path, auto-detected by default")
    parser.add_argument("--seconds", type=float, default=2.5)
    parser.add_argument("--output", type=Path, default=Path("gamepad-mapping.json"))
    args = parser.parse_args()
    device = find_device(args.device)
    print(f"Reading {device}. The game can stay open; this script does not control it.")
    fd = os.open(device, os.O_RDONLY | os.O_NONBLOCK)
    report = {"device": str(device), "controls": {}}
    try:
        for label in CONTROLS:
            input(f"Release controls, then press Enter. Next: {label} ")
            drain(fd)
            print(f"Press and hold {label} for {args.seconds:g} seconds...", flush=True)
            events = capture(fd, args.seconds)
            report["controls"][label] = events
            print(f"  {events or 'No raw event detected'}")
            args.output.parent.mkdir(parents=True, exist_ok=True)
            args.output.write_text(json.dumps(report, indent=2) + "\n")
    finally:
        os.close(fd)
    print(f"Saved {args.output}")


if __name__ == "__main__":
    main()
