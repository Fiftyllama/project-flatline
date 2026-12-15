# Project Flatline — Build Roadmap (PoC phases)
> Engine: Godot 4.8 (ADR-003). Architecture: engine-agnostic core + thin adapter (ADR-002).
> Philosophy: build it, let players experiment. FPS floor first, then live in the medical system.

## Map scale ruling (2026-14-12)
Production maps target **RO2/RS2 scale** (~600m–1km across, infantry-only, ≤64 players),
NOT Squad-scale 4km. Rationale:
- Terrain streaming / World Partition-class machinery becomes unnecessary (simple interest management suffices).
- No vehicle netcode at production (vehicles remain deferred per Pillar 0).
- The medical loop *benefits*: a medevac run is a meaningful journey, not a commute.
- Removes the biggest Godot-production concern from ADR-003's revisit triggers.

## Phases (each has a done-condition and a kill-check)
### Phase 1 — FPS floor (days, not months)
Hitscan weapon, mannequins with 7 body-region hitboxes, acceptable movement/aim, hit feedback.
One gun. No recoil rabbit holes.
- DONE: shooting a mannequin's leg registers as a leg hit; doesn't feel embarrassing.

### Phase 2 — Wounds go live
Hits create per-region wound state from the content tables; bleeding drains blood volume;
downed state; bleed-out death. No UI crutch — the state should be visible.
- DONE: a mannequin visibly travels hit → bleeding → down → dead.

### Phase 3 — The medic loop
Bandage, drag, CPR, defib; revival window ticking on the casualty; revival checklist
(treat down → shock → stabilize).
- DONE: you save a mannequin and it stands back up, and it feels like something.

### Phase 4 — The verdict test
Two humans, listen server: one shoots, one doctors. The PoC exit.
- WIN: shooter fears for the doctor's safety; doctor feels triumph.
- KILL CRITERIA (agreed in advance, not in month six): if doctoring isn't fun with
  a friend, we don't polish — we reconsider medical depth or framing.

## After the verdict (only if passed)
PoC map grows to a two-room greybox arena (fight space + cover space).
C++ core port (ADR-002) begins in parallel with Phase 4 polish.
Big-map/terrain questions deferred to production planning — now RO2-scale, not Squad-scale.
