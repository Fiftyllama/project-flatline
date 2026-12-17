# Project Flatline — Build Roadmap (PoC phases)
> Engine: Godot 4.8 (ADR-003). Architecture: engine-agnostic core + thin adapter (ADR-002).
> Philosophy: build it, let players experiment. FPS floor first, then live in the medical system.

## FPS direction
RO2/RS2 first: grounded, responsive movement and compact infantry spaces. Squad is a secondary reference for teamwork. Map dimensions and player count are playtest variables. Vehicles remain deferred. All visuals are placeholders; production style is open.

## Phases (each has a done-condition and a kill-check)
### Phase 1 — FPS floor (days, not months)
Hitscan weapon, mannequins with 7 body-region hitboxes, acceptable movement/aim, hit feedback.
One gun. No recoil rabbit holes.
- DONE: shooting a mannequin's leg registers as a leg hit; doesn't feel embarrassing.

### Phase 2 — Wounds go live
Hits create per-region wound state from the content tables; bleeding drains blood volume;
downed state; bleed-out death. No UI crutch — the state should be visible.
- DONE: a mannequin visibly travels hit → bleeding → down → dead.

### FPS foundation — proposed next playtest
- Block out a short route with a doorway, low cover and a casualty. Use neutral shapes at player scale.
- Test sprint → stop → crouch → approach casualty → reset. Add prone and lean after the basics feel right.
- DONE: a tester can repeat the route without restarting or opening the debug HUD, and report where controls feel sluggish or the camera clips. Check mouse/keyboard and Deck separately.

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