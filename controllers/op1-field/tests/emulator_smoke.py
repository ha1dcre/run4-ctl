#!/usr/bin/env python3
"""Exercise the built pack on an emulated OP-1 Field through its USB MIDI socket."""
import argparse
from pathlib import Path
import shutil
import signal
import socket
import subprocess
import tempfile
import time

HEADER = bytes((0xF0, 0x7D, 0x52, 0x34))
# WandaTheme.Color.track1 / track2, Standard Dark, via RUN4CTLValue.wireColor.
TAPE_COLOR = (117, 28, 20)
POLY_COLOR = (20, 83, 121)


def frame(cmd, payload=b""):
    return HEADER + bytes((cmd,)) + payload + b"\xf7"


def number(value):
    return bytes((value >> 7, value & 127))


def string(value):
    data = value.encode("ascii")
    return bytes((len(data),)) + data


def page(poly=False):
    if poly:
        title, track, path, color = "ROLL", "POLY 2", "POLY > SEQ > ROLL", POLY_COLOR
        params = [("STEP", "8/16"), ("NOTE", "G4"), ("LENGTH", "2 ST"), ("VELO", "100")]
    else:
        title, track, path, color = "WEAR", "TAPE 1", "TAPE > WEAR", TAPE_COLOR
        params = [("AGE", "37%"), ("FAILURE", "25%"), ("FLUTTER", "0.55"), ("HISS", "0.0 dB")]
    slots = b"".join(string(label) + b"\x01" + number(8192) + string(value) for label, value in params)
    return frame(0x42, string(title) + string(track) + bytes((*color, 0, 3, 0, 1))
                 + slots + b"\x00" + number(0) + number(4) + string(path))


def wave():
    peaks = bytes(12 + ((index * 47) % 114) for index in range(90))
    return frame(0x4E, b"\x00" + string("TAPE 1") + bytes((len(peaks),)) + peaks)


def roll():
    notes = bytes((0, 2, 0, 100, 0, 4, 3, 4, 110, 0, 8, 2, 7, 95, 0, 12, 4, 11, 120, 0))
    return frame(0x5E, bytes((0, 60, 12, 16)) + number(0) + number(16)
                 + bytes((8, 7, 6, 4)) + string("POLY 2") + b"\x04" + notes)


def choices():
    return frame(0x47, string("WORKSPACES") + bytes((*POLY_COLOR, 4, 0, 0, 4))
                 + b"".join(string(x) for x in ("TAPE", "POLY", "DISC", "PERFORM")))


INPUT = """\
7000 down 38
7200 press 11
7450 up 38
9000 shot field-tape
11000 turn 0 3
11400 shot field-value
11800 press 7
12200 shot field-roll
12500 down 39
12900 up 39
13100 press 34
13500 press 35
13900 press 33
14600 press 6
14800 press 6
15300 turn 0 2
15800 shot field-list
16300 press 54
17000 down 39
17200 press 0
17400 up 39
17600 shot field-help-start
17800 press 7
18000 shot field-help-pages
18100 turn 0 1
18300 shot field-help-play
18400 press 33
18500 down 39
18600 up 39
18800 press 9
19100 shot field-help-browse
19600 press 0
19900 shot field-help-closed
20600 down 38
20800 press 11
21000 up 38
22000 press 6
22500 shot stock-return
"""


class MIDI:
    """Parse full SysEx and the explicit USB channel messages used by the pack."""
    def __init__(self):
        self.sysex = bytearray()
        self.channel = bytearray()
        self.length = 0

    def feed(self, chunk):
        for byte in chunk:
            if byte >= 0xF8:
                continue
            if byte == 0xF0:
                self.sysex = bytearray([byte])
                self.channel.clear()
            elif self.sysex:
                self.sysex.append(byte)
                if byte == 0xF7:
                    yield bytes(self.sysex)
                    self.sysex.clear()
            elif 0x80 <= byte <= 0xEF:
                self.channel = bytearray([byte])
                self.length = 2 if byte & 0xE0 == 0xC0 else 3
            elif byte & 0x80:
                self.channel.clear()
            elif self.channel:
                self.channel.append(byte)
                if len(self.channel) == self.length:
                    yield bytes(self.channel)
                    self.channel.clear()


def exercise(peer, process):
    checks = []
    home_presses = 0
    buttons = []
    exactly = []
    playing = False
    installer_ack = False
    midi = MIDI()
    deadline = time.monotonic() + 100
    while time.monotonic() < deadline:
        try:
            chunk = peer.recv(8192)
        except TimeoutError:
            if process.poll() is not None:
                break
            continue
        if not chunk:
            break
        for message in midi.feed(chunk):
            if message[:1] == b"\x90" and message[1] == 53:
                exactly.append("note-on")
            elif message[:2] in (b"\x805", b"\x905") and message[2] == 0:
                exactly.append("note-off")
            if message.startswith(bytes.fromhex("F0 7D 4F 46 60 01 00")):
                installer_ack = True
            if not message.startswith(HEADER):
                continue
            command, data = message[4], message[5:-1]
            print(f"Field → host {command:02x} {data.hex()}", flush=True)
            if command == 2:
                buttons.append(data.hex())
            if command == 3:
                assert data == b"\x03\x43", f"Unexpected encoder message: {data.hex()}"
            if command == 1:
                if data[-2] == 0:
                    assert data[-1] == 7, data
                    checks.append("controller hello")
                else:
                    assert data[-1] == 2, data
                    checks.append("local return")
                peer.sendall(frame(0x41, b"\x01\x08"))
            elif command == 5:
                checks.append("sync")
                peer.sendall(page() + wave()
                             + frame(0x4F, number(4800) + number(2400) + number(13500) + b"\x01")
                             + frame(0x50, bytes((90, 77, 64, 80, 108, 0)))
                             + frame(0x45, number(1240) + number(7) + b"\x02\x00")
                             + bytes.fromhex("F0 7D 4F 46 20 01 00 04 F7"))
            elif command == 3 and data == b"\x03\x43":
                checks.append("encoder")
                peer.sendall(frame(0x43, b"\x00" + number(10990) + string("52%") + b"\x01"))
            elif command == 2 and data == b"\x02\x01":
                checks.append("roll page button")
                peer.sendall(page(poly=True) + frame(0x4E, b"\x00\x00\x00") + roll())
            elif command == 2 and data == b"\x06\x01":
                home_presses += 1
                if home_presses == 2:
                    peer.sendall(choices())
            elif command == 2 and data == b"\x0a\x01":
                playing = not playing
                checks.append("play" if playing else "stop")
                peer.sendall(frame(0x45, number(1240) + number(7) + bytes((2, int(playing)))))
            elif command == 2 and data == b"\x0b\x01":
                checks.append("record")
            elif command == 6 and data == b"\x02\x00":
                checks.append("list pick")
                peer.sendall(frame(0x47, b"\x00" * 8))
    assert checks == [
        "controller hello", "sync", "encoder", "roll page button",
        "play", "stop", "record", "list pick", "local return"
    ], checks
    assert exactly == ["note-on", "note-off"] * 2, exactly
    assert buttons == [
        "0201", "0200", "0a01", "0a00", "0a01", "0a00", "0b01", "0b00",
        "0601", "0600", "0601", "0600", "0101", "0100"
    ], buttons
    assert home_presses == 2, home_presses
    assert installer_ack, "Open Field installer HELLO did not reach its stock path"


def rgb565(red, green, blue):
    return ((red & 0xF8) << 8) | ((green & 0xFC) << 3) | (blue >> 3)


def check_screens(shots):
    def pixel(screen, x, y):
        data = (shots / f"{screen}.raw").read_bytes()
        offset = 2 * (y + ((479 - x) << 8))
        return int.from_bytes(data[offset:offset + 2], "little")

    tape = rgb565(*(2 * component for component in TAPE_COLOR))
    poly = rgb565(*(2 * component for component in POLY_COLOR))
    header = rgb565(17, 17, 17)
    white = rgb565(255, 255, 255)
    assert pixel("field-tape", 2, 10) == header, "Tape header should use the neutral RUN4 surface"
    assert pixel("field-tape", 348, 10) == tape, "Tape track chip should use RUN4's track 1 red"
    assert pixel("field-tape", 128, 54) == white, "Tape playhead is missing"
    assert pixel("field-tape", 136, 177) == rgb565(140, 140, 140), "The idle encoder bar should be neutral"
    assert pixel("field-value", 140, 42) == tape, "Large value feedback is missing"
    assert pixel("field-roll", 348, 10) == poly, "Poly track chip should use RUN4's track 2 blue"
    assert pixel("field-roll", 195, 70) == white, "Piano-roll playhead is missing"
    assert pixel("field-list", 13, 98) == poly, "The selected workspace is not shown"
    for selected, label in enumerate(("start", "pages", "play", "browse")):
        screen = f"field-help-{label}"
        for index in range(4):
            expected = poly if index == selected else header
            assert pixel(screen, 15 + index * 115, 49) == expected, f"Unexpected tab selection on {label}"
    assert pixel("field-help-closed", 348, 10) == poly, "Help did not return to the controller"
    assert pixel("stock-return", 348, 10) != poly, "The pack is still visible after exit"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--emulator", type=Path, required=True)
    parser.add_argument("--ldr", type=Path, required=True)
    parser.add_argument("--disk", type=Path, required=True)
    parser.add_argument("--base", type=Path, required=True)
    parser.add_argument("--pack", type=Path, required=True)
    parser.add_argument("--work", type=Path, help="empty temporary directory outside repositories")
    args = parser.parse_args()
    temporary = tempfile.TemporaryDirectory(prefix="run4-field-smoke-", dir="/tmp") if args.work is None else None
    work = Path(temporary.name) if temporary else args.work.resolve()
    work.mkdir(parents=True, exist_ok=True)
    disk = work / "disk"
    shutil.copytree(args.disk, disk, ignore=shutil.ignore_patterns(".emmc.img", "*.pack", "*.log"))
    packs = disk / "user/pk"
    packs.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(args.base, packs / "base.pack")
    shutil.copyfile(args.pack, packs / "RUN4 FIELD.pack")
    event_path = work / "input.txt"
    event_path.write_text(INPUT, encoding="ascii")
    sock = work / "midi"
    output = work / "emulator"
    with (work / "emulator.log").open("wb") as log:
        process = subprocess.Popen(
            [str(args.emulator.resolve()), "--disk", str(disk), "--out", str(output),
             "--input", str(event_path), "--usb-midi-socket", str(sock), "--kb-handler",
             "--seconds", "24", str(args.ldr.resolve())], stdout=log, stderr=log,
        )
        try:
            with socket.socket(socket.AF_UNIX) as peer:
                deadline = time.monotonic() + 20
                while not sock.exists() and process.poll() is None and time.monotonic() < deadline:
                    time.sleep(0.05)
                peer.connect(str(sock))
                peer.settimeout(0.5)
                exercise(peer, process)
            assert process.wait(timeout=10) == 0
            check_screens(output / "shots")
            print(f"USB MIDI and display checks passed. Screenshots: {output / 'shots'}")
        finally:
            if process.poll() is None:
                process.send_signal(signal.SIGINT)
                process.wait(timeout=10)


if __name__ == "__main__":
    main()
