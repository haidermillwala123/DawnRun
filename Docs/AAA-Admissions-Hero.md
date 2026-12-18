# Admissions: eye-level hero shot

Reference 05 sets the reception desk and warm focal pool against a cooler circulation route. The current hospital corridor cannot reproduce its two-story atrium without a layout redesign. This pass concentrates on materials, silhouette, and depth rather than widening the level.

- Original 4.10 m Blender reception desk: bevelled enamel shell, metal trim, panel gaps, toe kick, and continuous solid-surface top.
- Three genuinely translucent safety-glass panes reveal a shallow, illuminated check-in booth with terminals and intercom. The prior patterned fake window is hidden.
- Desaturated mineral flooring down the main corridor, timber barricade finishes, cleaner wall and canopy finishes, dimmed fixtures, and a warm spot at the counter. Existing floor-wear decals and the distressed door preserve selected marks of damage.
- No gameplay or C++ changes. New visual meshes use NoCollision and do not affect navigation. The center 3.36 m lane stays structurally clear. The published Mac prerelease is unchanged.

Rebuild the source mesh with `Tools/build_admissions_desk_blender.py` and `DAWNRUN_HERO_SOURCE` pointing to `ArtSource/Generated/Admissions`. Use `Tools/apply_admissions_hero.py` after the base admissions pass. It replaces actors tagged `DawnRun_IntakeHero_01` on reruns. In Unreal, open `L_Greybox` and approach admissions from the west.
