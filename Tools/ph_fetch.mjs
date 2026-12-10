// Downloads Poly Haven (CC0) PBR maps: node ph_fetch.mjs <outDir> <res> id1 id2 ...
// The hospital set used by Tools/build_materials.py:
//   node Tools/ph_fetch.mjs ArtSource/PolyHaven 2k old_linoleum_flooring_01 peeling_painted_wall dirty_concrete \
//     worn_asphalt concrete_floor_worn_001 rusty_metal_02 rusty_corrugated_iron
import { writeFile, mkdir } from 'node:fs/promises';
const [outDir, res, ...ids] = process.argv.slice(2);
await mkdir(outDir, { recursive: true });
const maps = { Diffuse: 'D', nor_gl: 'N', Rough: 'R' };
for (const id of ids) {
  const files = await (await fetch(`https://api.polyhaven.com/files/${id}`)).json();
  for (const [key, suffix] of Object.entries(maps)) {
    const url = files[key]?.[res]?.jpg?.url;
    if (!url) { console.log(`missing ${id} ${key}`); continue; }
    const buf = Buffer.from(await (await fetch(url)).arrayBuffer());
    await writeFile(`${outDir}/T_${id}_${suffix}.jpg`, buf);
    console.log(`ok ${id}_${suffix} ${(buf.length / 1e6).toFixed(1)}MB`);
  }
}
