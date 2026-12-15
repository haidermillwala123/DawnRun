# Models

`models.bin` and `models.json` are built from the project's own Blender meshes in
`Tools/Meshes/*.fbx` on the `aaa-pass` branch (guns, magazines, zombie body parts and
hospital props). Rebuild with:

    node scripts/fbx2bin.mjs <path to Tools/Meshes> src/assets/models

The Fab marketplace packs (animated zombies, textured guns, arms, Horror Hospital props)
are not in git, so they are not used here. Export them from the Unreal editor to FBX or
glTF to bring them in.
