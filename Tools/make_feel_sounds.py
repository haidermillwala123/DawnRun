"""Makes the game-feel sounds procedurally (no source packs, so no licensing): footsteps on concrete, tile and
metal, Brute/boss stomps and a looping wind bed. Writes 48 kHz 16-bit WAVs to ArtSource/Audio/Final, next to the
output of prepare_audio.py; then import them with build_audio.py like every other sound:

  python3 Tools/make_feel_sounds.py
  UnrealEditor DawnRun.uproject -run=pythonscript -script=Tools/build_audio.py

Plain Python (no numpy, no ffmpeg). The game runs without these files (missing sounds are skipped), but footsteps
and wind are silent until they are imported. Names the code plays:
  S_Step_Concrete_01..06, S_Step_Tile_01..06, S_Step_Metal_01..06, S_Stomp_01..03, S_Amb_Wind (looped by
  build_audio.py because of its S_Amb_ prefix).
Swap in recorded Foley later under the same names for a big step up.
"""
import math
import os
import random
import struct
import wave

RATE = 48000
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "ArtSource", "Audio", "Final"))


def write(name, left, right=None):
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, name + ".wav")
    peak = max(1e-9, max(abs(x) for x in left), max((abs(x) for x in right), default=0.0) if right else 0.0)
    gain = 0.89 / peak  # normalise to about -1 dBFS; loudness is set in game
    with wave.open(path, "wb") as w:
        w.setnchannels(2 if right else 1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        frames = bytearray()
        for i, l in enumerate(left):
            frames += struct.pack("<h", int(max(-1.0, min(1.0, l * gain)) * 32767))
            if right:
                frames += struct.pack("<h", int(max(-1.0, min(1.0, right[i] * gain)) * 32767))
        w.writeframes(bytes(frames))
    print("wrote", path)


def lowpass(xs, cutoff):
    a = 1.0 - math.exp(-2.0 * math.pi * cutoff / RATE)
    y, out = 0.0, []
    for x in xs:
        y += a * (x - y)
        out.append(y)
    return out


def highpass(xs, cutoff):
    lp = lowpass(xs, cutoff)
    return [x - l for x, l in zip(xs, lp)]


def env(n, attack, decay):
    """Fast attack, exponential decay (seconds)."""
    a = max(1, int(attack * RATE))
    return [(i / a) if i < a else math.exp(-(i - a) / (decay * RATE)) for i in range(n)]


def noise(n, rng):
    return [rng.uniform(-1.0, 1.0) for _ in range(n)]


def step(kind, rng):
    n = int(0.32 * RATE)
    # Heel then toe: two hits 40-70 ms apart, the second softer.
    gap = int(rng.uniform(0.04, 0.07) * RATE)
    out = [0.0] * n
    for hit, level in ((0, 1.0), (gap, rng.uniform(0.45, 0.65))):
        m = n - hit
        e = env(m, 0.002, {"concrete": 0.035, "tile": 0.025, "metal": 0.05}[kind] * rng.uniform(0.85, 1.2))
        nz = noise(m, rng)
        if kind == "concrete":
            body = lowpass(nz, rng.uniform(900, 1600))
            grit = highpass(lowpass(noise(m, rng), 6000), 2500)  # grit under the shoe
            thump_f = rng.uniform(70, 110)
            sig = [body[i] * 1.6 + grit[i] * 0.35 + 0.8 * math.sin(2 * math.pi * thump_f * i / RATE) * math.exp(-i / (0.03 * RATE)) for i in range(m)]
        elif kind == "tile":
            body = lowpass(nz, rng.uniform(2500, 4000))
            click_f = rng.uniform(1800, 2600)
            sig = [body[i] * 1.2 + 0.5 * math.sin(2 * math.pi * click_f * i / RATE) * math.exp(-i / (0.008 * RATE)) for i in range(m)]
        else:  # metal: a clank with inharmonic ringing partials
            body = lowpass(nz, 3000)
            base = rng.uniform(180, 320)
            partials = [(base, 1.0), (base * 2.76, 0.6), (base * 5.40, 0.35), (base * 8.93, 0.2)]
            sig = []
            for i in range(m):
                t = i / RATE
                ring = sum(a * math.sin(2 * math.pi * f * t) for f, a in partials) * math.exp(-t / 0.18)
                sig.append(body[i] * 0.9 + ring * 0.45)
        for i in range(m):
            out[hit + i] += sig[i] * e[i] * level if kind != "metal" else sig[i] * (e[i] * 0.7 + 0.3 * math.exp(-i / (0.15 * RATE))) * level
    return out


def stomp(rng):
    n = int(0.9 * RATE)
    out = []
    f0 = rng.uniform(55, 70)
    rumble = lowpass(noise(n, rng), 180)
    debris = highpass(lowpass(noise(n, rng), 3500), 600)
    phase = 0.0
    for i in range(n):
        t = i / RATE
        f = f0 * (1.0 - 0.45 * min(1.0, t / 0.25))  # pitch drops: a heavy body settling
        phase += 2 * math.pi * f / RATE
        boom = math.sin(phase) * math.exp(-t / 0.22)
        crack = debris[i] * math.exp(-t / 0.05) * 0.5
        out.append(boom * 1.2 + rumble[i] * 3.0 * math.exp(-t / 0.3) + crack)
    return out


def wind(seconds, rng):
    n = int(seconds * RATE)
    fade = int(1.5 * RATE)
    total = n + fade
    chans = []
    for _ in range(2):  # decorrelated left and right for width
        nz = noise(total, rng)
        # Brown-ish bed plus a band that sweeps with slow gusts (two sine LFOs that loop exactly).
        bed = lowpass(nz, 250)
        band_src = highpass(nz, 300)
        out = []
        y = 0.0
        p1, p2 = rng.uniform(0, 6.28), rng.uniform(0, 6.28)
        for i in range(total):
            t = (i % n) / RATE
            g = 0.55 + 0.3 * math.sin(2 * math.pi * t * 2 / seconds + p1) + 0.15 * math.sin(2 * math.pi * t * 5 / seconds + p2)
            cutoff = 350 + 900 * g
            a = 1.0 - math.exp(-2.0 * math.pi * cutoff / RATE)
            y += a * (band_src[i] - y)
            out.append(bed[i] * 2.2 + y * 0.9 * g)
        # Seamless loop: crossfade the tail over the head.
        for i in range(fade):
            k = i / fade
            out[i] = out[i] * k + out[n + i] * (1.0 - k)
        chans.append(out[:n])
    return chans


def main():
    rng = random.Random(1337)  # fixed seed: the same files every run
    for kind, label in (("concrete", "Concrete"), ("tile", "Tile"), ("metal", "Metal")):
        for v in range(1, 7):
            write(f"S_Step_{label}_{v:02d}", step(kind, rng))
    for v in range(1, 4):
        write(f"S_Stomp_{v:02d}", stomp(rng))
    left, right = wind(16.0, rng)
    write("S_Amb_Wind", left, right)
    print("DAWNRUN_FEEL_SOUNDS_OK")


if __name__ == "__main__":
    main()
