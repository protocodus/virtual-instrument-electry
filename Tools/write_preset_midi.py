#!/usr/bin/env python3
"""Write the committed Stratocaster & Telecaster demo phrases in Docs/audio/midi/."""
import argparse
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = ROOT / "Docs/audio/midi"
PPQ = 480

# StratPerformer MIDI map (concert pitch, 6 strings E2..E4 = 40, 45, 50, 55, 59, 64).
SOLO_0, SOLO_1, SOLO_2, SOLO_3, SOLO_4, SOLO_5 = range(12, 18)
SUSTAIN, MUTE, LEGATO, SLIDE, HARMONIC, PINCH, BEND = range(24, 31)
DOWN, UP, ALTERNATE = 31, 32, 33
DAMP, FINGERS = 34, 35
SLIDE_IN, VIBRATO, HALF_BEND = 36, 37, 38
LOWEST, HIGHEST = 40, 85
OPEN = [40, 45, 50, 55, 59, 64]
PALM_MUTE = 1


class Phrase:
    """One demo's events in chronological tick order."""

    def __init__(self, press_ticks=24):
        self.press_ticks = press_ticks
        self.events = []

    def note(self, at, until, keys, velocity):
        for key in keys if isinstance(keys, list) else [keys]:
            if not (SOLO_0 <= key <= SOLO_5 or SUSTAIN <= key <= HALF_BEND or LOWEST <= key <= HIGHEST):
                raise ValueError(f"key {key} is outside StratPerformer MIDI map")
            self.events += [(at, bytes([0x90, key, velocity])), (until, bytes([0x80, key, 0]))]

    def press(self, at, *keys):
        self.note(at - 10, at - 10 + self.press_ticks, list(keys), 100)

    def cc(self, at, controller, value):
        self.events.append((at, bytes([0xB0, controller, value])))

    def pressure(self, at, value):
        self.events.append((at, bytes([0xD0, value])))

    def cc_ramp(self, at, step, controller, start, end, steps):
        for i in range(steps + 1):
            self.cc(at + step * i, controller, round(start + (end - start) * i / steps))

    def bend(self, at, semitones):
        value = 8192 + round(semitones / 2 * (8191 if semitones > 0 else 8192))
        self.events.append((at, bytes([0xE0, value & 127, value >> 7])))

    def bend_ramp(self, at, step, start, end, steps):
        for i in range(steps + 1):
            self.bend(at + step * i, start + (end - start) * i / steps)

    def rest(self):
        self.bend(0, 0)
        self.cc(0, PALM_MUTE, 0)
        self.pressure(0, 0)


def init_strat_neck(p):
    p.rest()
    p.press(48, ALTERNATE, SUSTAIN)
    for i, key in enumerate([40, 47, 52, 56, 59, 64]):
        p.note(240 + 180 * i, 2100, key, 76 + 3 * i)
    p.press(2160, HARMONIC)
    for i, key in enumerate([52, 57, 62, 67]):
        p.note(2160 + 240 * i, 3360, key, 90)
    p.press(3360, SUSTAIN)
    p.note(3360, 3840, 64, 88)
    p.press(3840, SLIDE)
    p.note(3840, 4320, 68, 84)
    p.press(4320, SUSTAIN)
    p.note(4320, 4800, 64, 82)
    p.note(4800, 6480, [45, 52, 57, 61, 64], 88)


def bridge_twang(p):
    p.rest()
    p.press(48, ALTERNATE, SUSTAIN)
    riff = [(40, 96), (43, 86), (47, 92), (52, 96), (55, 88), (52, 84), (47, 88), (43, 84)]
    for bar in range(2):
        base = 240 + bar * 1920
        for i, (note, vel) in enumerate(riff):
            p.note(base + i * 240, base + i * 240 + 200, note, vel)
    p.press(4080, MUTE)
    for i in range(4):
        p.note(4080 + i * 240, 4240 + i * 240, [40, 47, 52], 96)
    p.press(5040, SUSTAIN)
    p.note(5040, 6600, [40, 47, 52, 56, 59, 64], 102)


def in_between(p):
    p.rest()
    p.press(48, FINGERS, SUSTAIN)
    chords = [
        (240, 1440, [45, 52, 57, 60, 64]),
        (1680, 2880, [43, 47, 50, 55, 59, 67]),
        (3120, 4320, [48, 52, 55, 60, 64]),
        (4560, 6240, [45, 52, 57, 60, 64]),
    ]
    for on, off, chord in chords:
        p.note(on, off, chord, 84)
    p.press(6240, DOWN, SUSTAIN)


def neck_blues(p):
    p.rest()
    p.press(48, ALTERNATE, SUSTAIN)
    p.note(240, 720, 57, 94)
    p.note(720, 1200, 60, 96)
    p.press(1200, BEND)
    p.note(1200, 2160, 64, 108)
    p.pressure(1500, 84)
    p.pressure(2100, 0)
    p.press(2160, SUSTAIN)
    p.note(2160, 2520, 62, 92)
    p.press(2520, LEGATO)
    p.note(2520, 2880, 60, 82)
    p.note(2880, 3360, 57, 86)
    p.press(3360, VIBRATO)
    p.note(3360, 5520, 55, 96)


def tele_twang(p):
    p.rest()
    p.press(48, ALTERNATE, SUSTAIN)
    double_stops = [([57, 61], 240), ([59, 62], 720), ([61, 64], 1200), ([59, 62], 1680), ([57, 61], 2160)]
    for notes, t in double_stops:
        p.note(t, t + 420, notes, 98)
    p.press(2640, SLIDE_IN)
    p.note(2640, 3360, 66, 104)
    p.press(3360, SUSTAIN)
    p.note(3360, 4080, [52, 56, 59, 64], 106)
    p.note(4320, 6480, [40, 47, 52, 56, 59, 64], 102)


def clean_combo(p):
    p.rest()
    p.press(48, DOWN, SUSTAIN)
    p.note(240, 1800, [48, 52, 55, 60, 64], 88)
    p.press(1920, ALTERNATE)
    for i, note in enumerate([52, 55, 60, 64, 67, 64, 60, 55]):
        p.note(1920 + i * 240, 2120 + i * 240, note, 84)
    p.press(3840, UP)
    p.note(3840, 5760, [43, 47, 50, 55, 59, 67], 90)


def crunch_room(p):
    p.rest()
    p.press(48, ALTERNATE, MUTE)
    for i in range(6):
        p.note(240 + i * 180, 380 + i * 180, 40, 108 if i % 2 == 0 else 92)
    p.press(1320, SUSTAIN)
    p.note(1320, 2160, [40, 47, 52], 116)
    p.press(2400, MUTE)
    for i in range(4):
        p.note(2400 + i * 180, 2540 + i * 180, 45, 104)
    p.press(3120, SUSTAIN)
    p.note(3120, 4080, [45, 52, 57], 114)
    p.note(4320, 6480, [40, 47, 52, 56, 59, 64], 116)


def lead_stack(p):
    p.rest()
    p.press(48, ALTERNATE, SUSTAIN)
    p.note(240, 600, 64, 102)
    p.note(600, 1800, 67, 112)
    p.bend_ramp(720, 24, 0, 2, 10)
    p.pressure(1050, 95)
    p.pressure(1720, 0)
    p.bend(1840, 0)
    p.press(1920, LEGATO)
    p.note(1920, 2160, 64, 92)
    p.note(2160, 2400, 62, 92)
    p.press(2400, PINCH)
    p.note(2400, 3360, 59, 118)
    p.press(3360, VIBRATO)
    p.note(3360, 5400, 64, 110)


def full_range(p):
    p.rest()
    p.press(48, DOWN, SUSTAIN)
    for i, key in enumerate(OPEN):
        p.note(240 + 480 * i, 3360, key, 86 + 3 * i)
    for i, key in enumerate([67, 71, 74, 76, 79, 81, 83, 85]):
        p.note(3360 + 240 * i, 3600 + 240 * i, key, 90)
    p.press(5520, VIBRATO)
    p.note(5520, 7200, 85, 102)
    p.press(7200, SUSTAIN)
    p.note(7200, 8400, [40, 47, 52, 56, 59, 64], 102)


def strat_pickups(p):
    p.rest()
    p.press(48, ALTERNATE, SUSTAIN)
    p.note(240, 1920, [45, 52, 57, 61, 64], 88)
    for i, solo in enumerate([SOLO_0, SOLO_1, SOLO_2, SOLO_3]):
        p.note(2160 + 480 * i, 2520 + 480 * i, solo, 100)
        p.note(2180 + 480 * i, 2500 + 480 * i, OPEN[i] + 5, 92)
    p.note(4320, 6480, [40, 47, 52, 56, 59, 64], 94)


def telecaster_twang_more(p):
    p.rest()
    p.press(48, ALTERNATE, SUSTAIN)
    for i, note in enumerate([40, 43, 45, 47, 50, 52, 55, 57]):
        p.note(240 + 240 * i, 440 + 240 * i, note, 96)
    p.cc_ramp(2400, 120, PALM_MUTE, 0, 100, 10)
    for i in range(8):
        p.note(2400 + 180 * i, 2540 + 180 * i, 45, 98)
    p.cc(4080, PALM_MUTE, 0)
    p.press(4320, HALF_BEND)
    p.note(4320, 5760, 64, 104)
    p.press(5760, SUSTAIN)
    p.note(5760, 7200, [40, 47, 52, 56, 59, 64], 102)


def lead_stack_more(p):
    p.rest()
    p.press(48, DOWN, SUSTAIN)
    p.note(240, 1920, [40, 47, 52], 116)
    p.bend_ramp(480, 60, 0, -2, 12)
    p.bend_ramp(1440, 60, -2, 0, 8)
    p.note(2160, 6480, 76, 114)
    p.pressure(2640, 100)
    p.bend_ramp(4080, 60, 0, 1.5, 10)
    p.bend_ramp(5520, 60, 1.5, 0, 8)
    p.pressure(6240, 0)


# Curated 8 factory presets (0-based program indices into Source/PluginProcessor.cpp)
RIG_DEMOS = [
    (0, init_strat_neck, 92),
    (1, clean_combo, 92),
    (3, in_between, 90),
    (5, bridge_twang, 104),
    (7, neck_blues, 84),
    (10, tele_twang, 96),
    (13, crunch_room, 112),
    (17, lead_stack, 84),
]

MORE = [
    (full_range, 120),
    (strat_pickups, 108),
    (telecaster_twang_more, 116),
    (lead_stack_more, 112),
]


def slug(name):
    return re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")


def vlq(value):
    data = [value & 127]
    while value > 127:
        value >>= 7
        data.insert(0, 128 | (value & 127))
    return bytes(data)


def smf(name, bpm, phrase):
    def meta(kind, data):
        return b"\0\xff" + bytes([kind]) + vlq(len(data)) + data

    tempo = round(60_000_000 / bpm)
    track = (meta(0x03, f"Electry - {name}".encode()) + meta(0x51, tempo.to_bytes(3, "big"))
             + meta(0x58, bytes([4, 2, 24, 8])))
    last = 0
    for tick, message in sorted(phrase.events, key=lambda event: event[0]):
        track += vlq(tick - last) + message
        last = tick
    seconds = last / PPQ * 60 / bpm
    if not 5.5 <= seconds <= 9.5:
        raise ValueError(f"{name}: its last event at {seconds:.2f} s is outside 5.5-9.5 s")
    track += b"\0\xff\x2f\0"
    return b"MThd" + (6).to_bytes(4, "big") + bytes([0, 0, 0, 1]) + PPQ.to_bytes(2, "big") \
        + b"MTrk" + len(track).to_bytes(4, "big") + track


def files():
    processor = (ROOT / "Source/PluginProcessor.cpp").read_text()
    rigs = re.findall(r'"([^"]+)"', re.search(r"factoryProgramNames \{([^}]*)\}", processor).group(1))
    showcases = re.findall(r'\{ "([^"]+)", \d+ \}', (ROOT / "Tools/RenderPresetDemos.cpp").read_text())
    result = {}
    for index, write, bpm in RIG_DEMOS:
        if index >= len(rigs):
            raise ValueError(f"preset index {index} out of range ({len(rigs)})")
        phrase = Phrase(24)
        write(phrase)
        result[f"{index + 1:02d}-{slug(rigs[index])}.mid"] = smf(rigs[index], bpm, phrase)
    if len(showcases) != len(MORE):
        raise ValueError(f"{len(showcases)} showcases for {len(MORE)} more phrases")
    for number, (name, (write, bpm)) in enumerate(zip(showcases, MORE), start=1):
        phrase = Phrase(14)
        write(phrase)
        result[f"more/{number:02d}-{slug(name)}.mid"] = smf(name, bpm, phrase)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="fail unless the committed files match")
    args = parser.parse_args()
    expected = files()
    found = {path.relative_to(OUT).as_posix(): path.read_bytes()
             for path in [*OUT.glob("*.mid"), *OUT.glob("more/*.mid")]}
    if args.check:
        stale = sorted(set(found) ^ set(expected) | {name for name in expected if found.get(name) != expected[name]})
        if stale:
            sys.exit(f"error: Docs/audio/midi differs from {pathlib.Path(__file__).name} in: {', '.join(stale)}")
        print(f"{len(expected)} demo phrases match {pathlib.Path(__file__).name}")
        return
    (OUT / "more").mkdir(parents=True, exist_ok=True)
    for name in set(found) - set(expected):
        (OUT / name).unlink()
    for name, data in expected.items():
        (OUT / name).write_bytes(data)
    print(f"wrote {len(expected)} demo phrases to {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
