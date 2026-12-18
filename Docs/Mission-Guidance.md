# Mission guidance

Press **M** in the run to open or close the map. It shows your position and facing, the live objective and its elevation, and the open rooftop approach once Vale reveals it. The map is live: it does not pause co-op or solo play. When carrying the cooler upstairs, the regular HUD points to the usable lift or ramp before pointing at the rooftop ring.

Brief in-engine camera scenes open the crash, keycard search, Lab B3, ascent, rooftop encounter, and extraction beats. They explain why the squad is there and keep the next action visible. The dawn countdown and mission progress pause during the scenes. **Enter** skips for the squad. Returning players do not silently skip the new briefings for teammates. If a player is pinned or downed or the cure is on the floor, the run keeps moving so the squad can recover.

This change adds guidance to the existing level and story, not new maps, recordings, or cutscene video files. The active mission, countdown, and objective locations come from the server.

Development verification: use `dawnrun.DevAutoRun 1,dawnrun.DevHoldBriefings 1` together with either `-DawnRunVersions=10110` or `01001` to exercise both sets of mission variants without skipping the pauses.
