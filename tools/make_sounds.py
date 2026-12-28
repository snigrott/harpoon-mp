#!/usr/bin/env python3
"""Writes the battle sounds in assets/sounds. They are synthesized here, so nobody else owns them."""
import math
import pathlib
import random
import struct
import wave

RATE = 22050


def noise(seconds, cutoff, decay, rng, attack=0.003):
    """Filtered noise that dies away."""
    a = 1.0 - math.exp(-2.0 * math.pi * cutoff / RATE)
    low = lower = 0.0
    out = []
    for i in range(int(seconds * RATE)):
        t = i / RATE
        low += a * (rng.uniform(-1, 1) - low)
        lower += a * (low - lower)
        out.append(lower * min(1.0, t / attack) * math.exp(-t / decay))
    return out


def thump(seconds, start_hz, end_hz, decay):
    """A low tone that drops in pitch."""
    phase = 0.0
    out = []
    for i in range(int(seconds * RATE)):
        t = i / RATE
        phase += 2.0 * math.pi * (end_hz + (start_hz - end_hz) * math.exp(-t / 0.08)) / RATE
        out.append(math.sin(phase) * math.exp(-t / decay))
    return out


def mix(*parts):
    """Each part is (samples, level, delay in seconds)."""
    out = [0.0] * max(int(d * RATE) + len(s) for s, _, d in parts)
    for samples, level, delay in parts:
        peak = max(abs(x) for x in samples) or 1.0
        for i, x in enumerate(samples, int(delay * RATE)):
            out[i] += level * x / peak
    return out


def save(path, samples, peak_level):
    peak = max(abs(x) for x in samples)
    fade = int(0.02 * RATE)
    with wave.open(str(path), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes(b"".join(struct.pack(
            "<h", int(32767 * peak_level * x / peak * min(1.0, (len(samples) - i) / fade)))
            for i, x in enumerate(samples)))


def main():
    r = random.Random(74)
    sounds = {
        "gun_light": (mix((noise(0.35, 3000, 0.05, r), 1.0, 0), (thump(0.3, 220, 90, 0.06), 0.5, 0)), 0.6),
        "gun_medium": (mix((noise(0.8, 1800, 0.12, r), 1.0, 0), (thump(0.8, 150, 55, 0.2), 0.8, 0)), 0.75),
        "gun_heavy": (mix((noise(1.8, 900, 0.35, r), 1.0, 0), (thump(1.6, 100, 32, 0.45), 1.0, 0),
                          (noise(1.2, 300, 0.5, r), 0.5, 0.25)), 0.9),
        "shell_splash": (mix((noise(1.1, 4500, 0.28, r, attack=0.08), 1.0, 0), (noise(0.5, 500, 0.1, r), 0.6, 0)), 0.45),
        "shell_hit": (mix((noise(0.7, 2500, 0.1, r), 1.0, 0), (thump(0.6, 180, 45, 0.15), 0.9, 0),
                          (noise(0.3, 6000, 0.04, r), 0.5, 0.09)), 0.8),
        "explosion": (mix((noise(2.2, 1200, 0.45, r), 1.0, 0), (thump(2.0, 90, 28, 0.6), 1.0, 0),
                          (noise(1.5, 2500, 0.2, r), 0.6, 0.3), (noise(1.4, 600, 0.4, r), 0.6, 0.65)), 0.95),
        "sinking": (mix((noise(3.5, 500, 1.1, r), 1.0, 0), (thump(3.0, 70, 22, 1.2), 0.9, 0),
                        (noise(2.0, 3000, 0.8, r, attack=0.6), 0.3, 1.0)), 0.9),
    }
    folder = pathlib.Path(__file__).resolve().parent.parent / "assets" / "sounds"
    folder.mkdir(parents=True, exist_ok=True)
    for name, (samples, level) in sounds.items():
        save(folder / f"{name}.wav", samples, level)


if __name__ == "__main__":
    main()
