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


def drive(samples, amount):
    """Soft clipping: a louder body, and overtones that small speakers can play."""
    peak = max(abs(x) for x in samples)
    return [math.tanh(amount * x / peak) for x in samples]


def gatling(seconds, rounds_per_sec, rng):
    """So many shots a second that they run together into a buzz."""
    shot = drive(mix((noise(0.012, 3500, 0.004, rng, attack=0.0002), 1.0, 0), (thump(0.012, 420, 200, 0.004), 0.8, 0)), 2.0)
    return mix(*[(shot, 0.8 + 0.2 * rng.random(), i / rounds_per_sec) for i in range(int(seconds * rounds_per_sec))])


def save(path, samples, peak_level, fade_in=0.0, fade_out=0.02):
    peak = max(abs(x) for x in samples)
    rise, fade = int(fade_in * RATE), int(fade_out * RATE)
    with wave.open(str(path), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes(b"".join(struct.pack(
            "<h", int(32767 * peak_level * x / peak * min(1.0, i / rise if rise else 1.0, (len(samples) - i) / fade)))
            for i, x in enumerate(samples)))


def main():
    r = random.Random(74)
    sounds = {
        "gun_light": (mix((noise(0.35, 3000, 0.05, r), 1.0, 0), (thump(0.3, 220, 90, 0.06), 0.5, 0)), 0.6),
        # Big guns: most of the sound is low, but not so low that small speakers lose it.
        "gun_medium": (drive(mix((noise(0.12, 2500, 0.02, r), 0.35, 0), (thump(1.1, 190, 65, 0.25), 1.0, 0),
                                 (noise(1.1, 500, 0.2, r), 0.9, 0), (noise(1.1, 250, 0.35, r), 0.5, 0.08)), 2.0), 0.8),
        "gun_heavy": (drive(mix((noise(0.18, 1500, 0.035, r), 0.4, 0), (thump(2.4, 140, 48, 0.6), 1.0, 0),
                                (thump(2.0, 230, 90, 0.2), 0.45, 0), (noise(2.4, 260, 0.55, r), 1.0, 0.01),
                                (noise(2.6, 160, 0.9, r, attack=0.2), 0.7, 0.3)), 2.6), 0.95),
        "shell_splash": (mix((noise(1.1, 4500, 0.28, r, attack=0.08), 1.0, 0), (noise(0.5, 500, 0.1, r), 0.6, 0)), 0.45),
        "shell_hit": (mix((noise(0.7, 2500, 0.1, r), 1.0, 0), (thump(0.6, 180, 45, 0.15), 0.9, 0),
                          (noise(0.3, 6000, 0.04, r), 0.5, 0.09)), 0.8),
        "explosion": (mix((noise(2.2, 1200, 0.45, r), 1.0, 0), (thump(2.0, 90, 28, 0.6), 1.0, 0),
                          (noise(1.5, 2500, 0.2, r), 0.6, 0.3), (noise(1.4, 600, 0.4, r), 0.6, 0.65)), 0.95),
        "sinking": (mix((noise(3.5, 500, 1.1, r), 1.0, 0), (thump(3.0, 70, 22, 1.2), 0.9, 0),
                        (noise(2.0, 3000, 0.8, r, attack=0.6), 0.3, 1.0)), 0.9),
        # The booster lights, then the roar fades as the missile leaves.
        "missile_launch": (mix((noise(0.3, 5000, 0.08, r), 0.8, 0), (thump(0.5, 130, 50, 0.12), 0.7, 0),
                               (noise(2.4, 2200, 0.8, r, attack=0.25), 1.0, 0.05),
                               (noise(2.0, 500, 0.9, r, attack=0.4), 0.7, 0.15)), 0.8),
        # Phalanx: 75 rounds a second, then the echo.
        "ciws": (drive(mix((gatling(1.2, 75, r), 1.0, 0), (noise(1.5, 900, 0.6, r, attack=0.05), 0.2, 0.1)), 1.8), 0.8),
        # Standard: a deep whump as the motor lights in its cell, then a rushing roar.
        "launch_standard": (drive(mix((thump(0.7, 120, 42, 0.18), 1.0, 0), (noise(0.35, 900, 0.1, r), 0.8, 0),
                                      (noise(1.9, 2400, 0.6, r, attack=0.12), 0.9, 0.06),
                                      (noise(1.9, 450, 0.7, r, attack=0.15), 0.8, 0.06)), 1.6), 0.85),
        # Harpoon: the booster thumps, then a heavy roar that hangs on.
        "launch_harpoon": (drive(mix((thump(0.8, 110, 45, 0.2), 0.8, 0), (noise(0.25, 4000, 0.06, r), 0.6, 0),
                                     (noise(3.0, 1400, 1.0, r, attack=0.15), 1.0, 0.05),
                                     (noise(3.0, 300, 1.3, r, attack=0.3), 0.8, 0.1)), 1.6), 0.85),
        # Tomahawk from a vertical cell: a deep cough, then a long climbing rumble.
        "launch_tomahawk": (drive(mix((thump(1.2, 80, 35, 0.35), 0.9, 0), (noise(0.5, 1200, 0.15, r), 0.7, 0),
                                      (noise(3.8, 800, 1.5, r, attack=0.6), 1.0, 0.25),
                                      (noise(3.6, 200, 1.8, r, attack=0.8), 0.8, 0.35)), 1.5), 0.85),
    }
    folder = pathlib.Path(__file__).resolve().parent.parent / "assets" / "sounds"
    folder.mkdir(parents=True, exist_ok=True)
    for name, (samples, level) in sounds.items():
        # Weapons that rush away come and go smoothly; guns and hits keep their bang.
        smooth = name == "ciws" or "launch" in name
        rise = 0.05 if name == "launch_standard" else 0.25  # Its ignition has to be felt.
        save(folder / f"{name}.wav", samples, level, *((rise, 0.75) if smooth else ()))


if __name__ == "__main__":
    main()
