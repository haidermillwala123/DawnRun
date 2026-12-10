"""Cuts the CC0 source packs in ArtSource/Audio/x into game-ready 48 kHz WAVs in ArtSource/Audio/Final.

Sources (all CC0, from OpenGameArt; downloaded to ArtSource/Audio/_dl and extracted to ArtSource/Audio/x):
  The Free Firearm Sound Library (Prepared SFX Library.7z)   opengameart.org/content/the-free-firearm-sound-library
  Zombies Sound Pack (zombies.zip)                            opengameart.org/content/zombies-sound-pack
  16 Monster Growls (monster_-_starninjas.zip)                opengameart.org/content/16-monster-growls
  Ambient horror (ambient_horror.wav)                         opengameart.org/content/ambient-horror
  25 CC0 bang / firework SFX (25-CC0-bang-sfx.zip)            opengameart.org/content/25-cc0-bang-firework-sfx
  Shotgun Reload Sound effects (shotgunsounds.zip)            opengameart.org/content/shotgun-reload-sound-effects
  Gun reload sounds (gunreload1.wav, assaultriflereload1.wav) opengameart.org/content/gun-reload-sounds
UI ticks, radio crackle, ping and shove whoosh are generated here with ffmpeg.

Run: python3 Tools/prepare_audio.py   (needs ffmpeg on PATH)
"""
import os
import subprocess

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ArtSource", "Audio"))
X = os.path.join(ROOT, "x")
DL = os.path.join(ROOT, "_dl")
OUT = os.path.join(ROOT, "Final")
GUNS = os.path.join(X, "firearms", "Prepared SFX Library")
os.makedirs(OUT, exist_ok=True)

FORMAT = "aformat=sample_rates=48000:sample_fmts=s16"
NORM = "loudnorm=I=-16:TP=-1.5:LRA=11"


def ff(args, name):
    out = os.path.join(OUT, name + ".wav")
    subprocess.run(["ffmpeg", "-y", "-v", "error"] + args + [out], check=True)
    print("ok", name)


def shot(src, name, length, fade):
    # First shot only: drop leading silence, keep `length` s, fade the tail, mono for 3D placement.
    af = f"silenceremove=start_periods=1:start_threshold=-35dB,atrim=0:{length},afade=t=out:st={length - fade}:d={fade},{NORM},{FORMAT}"
    ff(["-i", src, "-af", af, "-ac", "1"], name)


def clip(src, name, mono=True, extra=""):
    af = ",".join(f for f in [extra, NORM, FORMAT] if f)
    ff(["-i", src, "-af", af] + (["-ac", "1"] if mono else []), name)


# Guns: one per hero weapon.
shot(os.path.join(GUNS, "AR-15", "D_32P.wav"), "S_Fire_Rifle", 0.9, 0.5)
shot(os.path.join(GUNS, "PPSh", "P_16P.wav"), "S_Fire_SMG", 0.28, 0.16)
shot(os.path.join(GUNS, "Mossberg", "N_30P.wav"), "S_Fire_Shotgun", 1.3, 0.7)
shot(os.path.join(GUNS, "Mosin Nagant", "M_21P.wav"), "S_Fire_Marksman", 1.5, 0.8)

# Reloads.
clip(os.path.join(DL, "assaultriflereload1_0.wav"), "S_Reload_Rifle")
clip(os.path.join(DL, "gunreload1.wav"), "S_Reload_Marksman")
clip(os.path.join(X, "shotgun", "ShotgunSounds", "Rack.mp3"), "S_Reload_Shotgun")

# Zombies: longer clips are moans, short ones attacks, the rest deaths.
Z = os.path.join(X, "zombies", "zombies")
for i, n in enumerate([16, 17, 18, 21, 20, 19], 1):
    clip(os.path.join(Z, f"zombie-{n}.wav"), f"S_Zombie_Moan_{i:02d}")
for i, n in enumerate([11, 13, 5, 24], 1):
    clip(os.path.join(Z, f"zombie-{n}.wav"), f"S_Zombie_Attack_{i:02d}")
for i, n in enumerate([1, 8, 9, 15], 1):
    clip(os.path.join(Z, f"zombie-{n}.wav"), f"S_Zombie_Death_{i:02d}")

# Big growls: Brute, boss, Screamer and Grabber (pitched in code where needed).
M = os.path.join(X, "monster")
clip(os.path.join(M, "monster.11.ogg"), "S_Brute_Roar")
clip(os.path.join(M, "monster.6.ogg"), "S_Brute_Attack")
clip(os.path.join(M, "monster.7.ogg"), "S_Scream")
clip(os.path.join(M, "monster.13.ogg"), "S_Grabber_Pin")

# Explosions (sticky bomb, airstrike).
clip(os.path.join(X, "bangs", "cannon_02.ogg"), "S_Explosion_01")
clip(os.path.join(X, "bangs", "cannon_01.ogg"), "S_Explosion_02")

# Ambience bed: stereo, quiet, looped in game.
ff(["-i", os.path.join(DL, "ambient_horror.wav"), "-af", f"loudnorm=I=-26:TP=-6,{FORMAT}"], "S_Amb_Night")

# Generated UI and feel sounds.
def gen(src, af, name, dur):
    ff(["-f", "lavfi", "-i", src, "-t", str(dur), "-af", f"{af},{FORMAT}", "-ac", "1"], name)

gen("sine=f=1900:d=0.05", "afade=t=out:st=0.01:d=0.04,volume=0.5", "S_UI_Hit", 0.05)
gen("sine=f=3000:d=0.07", "afade=t=out:st=0.02:d=0.05,volume=0.55", "S_UI_HitHead", 0.07)
gen("sine=f=320:d=0.16", "afade=t=out:st=0.03:d=0.13,volume=0.8", "S_UI_Kill", 0.16)
gen("anoisesrc=c=white:a=0.4:d=0.35", "bandpass=f=1800:w=1200,tremolo=f=28:d=0.8,afade=t=in:d=0.03,afade=t=out:st=0.2:d=0.15", "S_Radio", 0.35)
gen("sine=f=880:d=0.22", "volume=0.35,afade=t=out:st=0.12:d=0.1,aecho=0.6:0.5:90:0.4", "S_Ping", 0.3)
gen("anoisesrc=c=pink:a=0.6:d=0.3", "highpass=f=400,lowpass=f=3000,afade=t=in:d=0.12,afade=t=out:st=0.12:d=0.18", "S_Shove", 0.3)
gen("sine=f=220:d=1.0", "vibrato=f=6:d=0.4,afade=t=in:d=0.1,afade=t=out:st=0.5:d=0.5,volume=0.5", "S_Ult", 1.0)

print("DAWNRUN_AUDIO_PREPARED", len(os.listdir(OUT)))
