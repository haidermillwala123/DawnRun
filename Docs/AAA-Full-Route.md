# Full-route environment finish

The admissions shot established the standard: a legible focal point, plausible fixtures and materials, and selective damage. This pass carries that approach across the existing hospital map rather than rebuilding its footprint.

| Area | Read from player height |
| --- | --- |
| Crash yard and intake | Sparse amber lane markings across charcoal tarmac, practical work pylons, and a dressed emergency facade. The crash and its collision proxies stay in place. |
| Corridor and inpatient wards | Consistent handrails, ceiling channels, muted medical green, and small headwall details. The wards read as patient spaces instead of interchangeable utility rooms. |
| Security, records, and pharmacy | Blue steel and a glazed records recess on the north side; warmer lighting and a separate dispensary on the south. Keycard locations are unchanged. |
| Lab B3 | Misted glass, restrained mint lighting, specimen and analysis bays, and a quiet marked containment zone in both lab variants. The cooler and seal workflow stay unchanged. |
| Facilities, stairs, and lift | Amber and graphite utility trim, route labels, overhead conduit, stair side rails, and a framed lift bridge on the original egress options. |
| Roof and extraction | Cool deck treatment, vent grilles, low edge lights, and a marked landing pad with approach paint. Existing extraction and boss markers stay unchanged. |

Open `L_Greybox` in Unreal. The added pieces are grouped under **Art → AAA Full Route**. Reapply using `Tools/apply_full_route_art.py` after the admissions base and hero scripts. This pass is reversible using the saved pre-pass map; it only rebuilds its own tagged scenery when reapplied. All added scenery stays out of collision and navigation. The previous published Mac prerelease is unchanged.
