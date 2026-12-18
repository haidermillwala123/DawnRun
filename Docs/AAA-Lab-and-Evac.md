# Dawn Run visual implementation: Lab B3 and rescue aircraft

The earlier visual pass adds the warm crash, cool hospital, and violet rooftop look,
including navigational fixtures and doorway signs. This pass turns selected frames
from the numbered reference pack into original game meshes and gameplay-driven art.
The rendered reference images are targets, not in-game screenshots.

| References | In the game |
| -- | -- |
| 01: Crash courtyard | The existing wreck art actors use the Blender airframe and a separate detached rotor. The original invisible cover proxies and relative encounter layout stay put. |
| 17–20: Lab B3 and the cure | Both lab variants have a rear-wall seal console. Only the active lab shows the staged cooler. The console reads standby, restore power, or the replicated seal percentage. |
| 18–19: Cure cooler | A rounded ivory case, amber handle, impact guards, metal latches and cyan indicator replace the glowing cube for a dropped cooler. Teammates see the same model on its carrier; the first-person view stays clear. |
| 29–32: Rooftop extraction | The existing scripted extraction actor uses the modeled airframe and an independently animated rotor, with the same landing and win logic. |

The new assets are under `/Game/Meshes/AAA`. The four editable Blender models and
their FBX exports are in `ArtSource/Generated/AAA` on the development Mac.
`Tools/build_aaa_lab_blender.py`, `Tools/build_aaa_evac_blender.py`, and
`Tools/import_aaa_lab_assets.py` can regenerate them.
The wreck-only editor patch is in `Tools/apply_aaa_crash_wreck.py`.

## Playtest checklist

- Inspect the crash site from the spawn routes; walk around the wreck without snagging.
- Enter Lab B3 on both variants. On the power variant, check that the console says
  RESTORE POWER, then switches to SEALING as the hold progresses.
- After the seal completes, confirm the allocated player sees the same gameplay HUD.
  A teammate should see the cooler on the carrier. Down the carrier and pick it up.
- Observe the rooftop aircraft on approach and on the helipad, with the rotor turning.
- Confirm the companion lights remain legible on the Mac settings without changing brightness.

New playable wings, revised hero and enemy models, real rain VFX, full cinematics,
and the alternative HUD designs remain visual targets, not part of this pass.
