# Project Flatline

Multiplayer FPS with a full-depth medical system (CM/SS13-inspired): one life per round,
1–3 hour rounds, two fictional factions on a large map with a dynamically moving force picture.
Low-poly art, no real-world conflicts.

## Status
PLANNING → entering development. Engine decision pending (ADR-001).

## Repo layout
```
/docs
  /design    PLANNING_FRAMEWORK.md (the master doc), CM13_MEDICAL_RESEARCH.md
  /art       art bible, palettes, moodboards (pending)
  /tech      ENGINE_DECISION.md, netcode notes (pending)
  /project   roadmap, ADR decision log, risk register
/game        engine project (created after ADR-001)
/tools       dev tooling
```

## First reading order
1. `docs/design/PLANNING_FRAMEWORK.md` — pillars, round model, medical system design
2. `docs/design/CM13_MEDICAL_RESEARCH.md` — reference material for the medical system
3. `docs/tech/ENGINE_DECISION.md` — the gating decision (ADR-001)

## Rules of the project
- Pillar 0 (extensibility) governs every technical decision: data-driven content, uniform condition interfaces, pipeline cascade.
- All irreversible decisions get an ADR in `docs/project/adr/`.
- Anti-scope list entries are deferred, never deleted.
