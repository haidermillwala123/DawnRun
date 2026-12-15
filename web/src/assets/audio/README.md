# Game sounds

Drop the Unreal project's sound files here as `.wav` (or `.mp3` / `.ogg`), named exactly like the
Unreal assets: `S_Fire_Rifle.wav`, `S_Zombie_Moan_01.wav`, `S_UI_Kill.wav` and so on.
Any sound with a file here replaces the built-in synthesised one; the rest stay synthesised.

The `.uasset` files in `Content/Audio` keep their audio Oodle-compressed, which a browser can't read.
To get plain WAVs, either:

- copy them from `ArtSource/Audio/Final/` on the Mac that ran `Tools/prepare_audio.py`, or
- in the Unreal editor, select the sounds in the Content Browser, right-click, Asset Actions > Export.
