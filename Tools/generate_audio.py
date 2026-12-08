"""Synthesises every sound in the game into RawAssets/Audio. Standard library only.

The output is original work, released with the project under CC0 (see docs/ASSETS.md).
Run: python Tools/generate_audio.py
"""
import math
import random
import struct
import wave
from pathlib import Path

RATE = 44100
OUT = Path(__file__).resolve().parent.parent / "RawAssets" / "Audio"
TAU = 2 * math.pi


def seconds(duration):
    return [i / RATE for i in range(int(duration * RATE))]


def tone(freq, duration, volume=0.5, decay=4.0):
    return [volume * math.sin(TAU * freq * t) * math.exp(-decay * t) * min(1.0, t * 200) for t in seconds(duration)]


def sweep(f0, f1, duration, volume=0.5, decay=2.0):
    out, phase = [], 0.0
    for t in seconds(duration):
        phase += TAU * (f0 + (f1 - f0) * t / duration) / RATE
        out.append(volume * math.sin(phase) * math.exp(-decay * t) * min(1.0, t * 100))
    return out


def noise(duration, smoothing, volume, seed=1):
    """Low-passed white noise; smoothing nearer 1 gives a darker sound."""
    rng, value, out = random.Random(seed), 0.0, []
    for _ in seconds(duration):
        value = value * smoothing + rng.uniform(-1, 1) * (1 - smoothing)
        out.append(value * volume)
    return out


def mix(*tracks):
    out = [0.0] * max(len(t) for t in tracks)
    for track in tracks:
        for i, sample in enumerate(track):
            out[i] += sample
    return out


def at(offset, track):
    return [0.0] * int(offset * RATE) + track


def loopable(track, fade=0.5):
    """Cross-fades the tail into the head so the loop has no click."""
    n = int(fade * RATE)
    body = track[:-n]
    for i in range(n):
        a = i / n
        body[i] = body[i] * a + track[len(body) + i] * (1 - a)
    return body


def engine():
    # Whole numbers of cycles over 2 s keep the harmonics seamless.
    hum = [0.22 * math.sin(TAU * 86 * t) + 0.12 * math.sin(TAU * 172 * t) + 0.07 * math.sin(TAU * 259 * t)
           for t in seconds(2.5)]
    flutter = [h * (1 + 0.25 * math.sin(TAU * 12 * t)) for h, t in zip(hum, seconds(2.5))]
    return loopable(mix(flutter, noise(2.5, 0.85, 0.12, 3)))


def wind():
    base = noise(9.0, 0.985, 1.6, 7)
    return loopable([s * (0.55 + 0.45 * math.sin(TAU * t / 8.5)) for s, t in zip(base, seconds(9.0))])


def radio():
    bed = noise(14.0, 0.2, 0.012, 11)
    chatter = []
    for start, pitch in ((2.0, 1150), (2.18, 880), (7.4, 1320), (11.0, 700), (11.12, 700)):
        chatter.append(at(start, tone(pitch, 0.1, 0.07, 6)))
    squelch = at(7.55, noise(0.5, 0.5, 0.09, 13))
    return loopable(mix(bed, squelch, *chatter))


SOUNDS = {
    "Engine": engine,
    "Wind": wind,
    "Radio": radio,
    "Click": lambda: tone(1800, 0.05, 0.25, 60),
    "Waypoint": lambda: mix(tone(760, 0.12, 0.35, 18), at(0.09, tone(1140, 0.18, 0.35, 14))),
    "Launch": lambda: mix(sweep(110, 420, 1.4, 0.35, 1.2), noise(1.4, 0.93, 0.5, 5)),
    "Ping": lambda: mix(tone(1480, 0.9, 0.4, 5), at(0.18, tone(1480, 0.7, 0.15, 7))),
    "Identify": lambda: mix(tone(988, 0.12, 0.3, 12), at(0.1, tone(1319, 0.14, 0.3, 12)), at(0.2, tone(1976, 0.3, 0.3, 9))),
    "Alert": lambda: mix(*[at(i * 0.22, tone(932 if i % 2 else 698, 0.2, 0.45, 5)) for i in range(4)]),
    "Denied": lambda: mix(tone(180, 0.25, 0.5, 8), tone(191, 0.25, 0.4, 8)),
    "Neutralized": lambda: mix(sweep(700, 120, 0.6, 0.4, 3), at(0.45, tone(1568, 0.35, 0.3, 8))),
    "Success": lambda: mix(*[at(i * 0.14, tone(f, 0.9, 0.28, 4)) for i, f in enumerate((523, 659, 784, 1047))]),
    "Failure": lambda: mix(*[at(i * 0.22, tone(f, 0.9, 0.35, 4)) for i, f in enumerate((392, 311, 233))]),
    "Explosion": lambda: mix(noise(2.2, 0.96, 4.0, 21), [s * math.exp(-3 * t) for s, t in zip(noise(2.2, 0.55, 0.9, 23), seconds(2.2))],
                             tone(44, 2.0, 0.7, 2.2), sweep(180, 30, 0.7, 0.6, 3)),
    "Dive": lambda: mix(sweep(240, 980, 2.0, 0.28, 0.3), sweep(244, 996, 2.0, 0.2, 0.3), noise(2.0, 0.9, 0.35, 25)),
    "Radio_Open": lambda: mix(noise(0.35, 0.4, 0.2, 17), at(0.05, tone(1000, 0.12, 0.3, 10))),
}


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for name, build in SOUNDS.items():
        samples = build()
        assert samples and max(map(abs, samples)) > 0.01, f"{name} is silent"
        with wave.open(str(OUT / f"S_{name}.wav"), "wb") as f:
            f.setnchannels(1)
            f.setsampwidth(2)
            f.setframerate(RATE)
            f.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, s)) * 32767)) for s in samples))
        print(f"S_{name}.wav  {len(samples) / RATE:.2f}s")


if __name__ == "__main__":
    main()
