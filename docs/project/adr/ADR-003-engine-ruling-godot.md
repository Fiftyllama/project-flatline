# ADR-003: Engine ruling — Godot 4 for PoC and development
- **Status:** superseded by ADR-004 (2026-12-24)
- **Date:** 2026-12-14
- **Deciders:** Aves Maximus (solo developer) + Hermes (engineering)
- **Supersedes:** ADR-001 (UE5) — superseded on reconsideration; ADR-002 (engine-agnostic core) unchanged and now load-bearing

## Context
Reopened ADR-001 after three inputs changed the picture:
1. Team is one developer (R9 originally assumed a broader team).
2. Philosophy shifted from design-simulation-first to "build it and let players experiment" — iteration speed is now the top currency.
3. Lightweightness became a first-class criterion; UE5 measured poorly on it (40–115GB install, minutes-long editor/compile loops, shipped builds 200–400MB) while its heavy features (Nanite, Lumen, World Partition) serve nothing in a flat-shaded low-poly FPS.

Candidates re-scored with these inputs: Godot 4.7 (MIT, ~100MB editor, seconds-fast iteration, GDExtension links our C++ core), Bevy 0.20 (best technical fit for data-driven server sim, but pre-1.0, no editor, everything DIY), Unity (midweight, dominated on both lightness and openness), UE5 (heaviest; only advantage is production-scale netcode/terrain primitives we won't need until late, if ever), Quake-lineage engines (free netcode, wrong architecture), game modding platforms (viable only as external playtest venues, never as home — you'd be renting your own game).

## Decision
**Godot 4 (latest stable, 4.x) is the engine — for the PoC and for ongoing development.**
- PoC target: first-person greybox, 5–10 players listen server, full medical pipeline (hit → wound → down → revive → return).
- ADR-002 unchanged: gameplay logic in engine-agnostic `game/core/` (C++ via GDExtension), Godot as thin adapter (rendering/input/net transport/UI). No gameplay rules in GDScript beyond adapter calls; GDScript allowed for view glue and tooling.
- Content stays data-driven: `tools/medsim/data/*.json` remains canonical; a Godot import step loads the same tables.

## Engine-swap posture (explicit)
- Netcode/transport is ours regardless of engine (ADR-002 analysis stands); if Godot's transport ceiling or km-scale terrain proves real at production scale, **Bevy is the designated fallback server** (core ports unchanged, MIT-family, ECS fits our state profile), with UE5 only if shipped-production primitives become worth the weight.
- Revisit trigger: a PoC-validated design hitting Godot limitations we cannot engineer around — not discomfort.

## Alternatives considered (final)
- UE5 — rejected: weight without payoff at our scope; ADR-001's team-familiarity rationale weakened once the team was one person + agent pair.
- Bevy — deferred as fallback: right architecture, wrong maturity for "players experiment soon".
- Unity — rejected: no longer known-team, licensing friction, heavier than Godot with no compensating advantage.
- Modding (Arma/GMod/Squad) — reserved as external validation venues only.

## Consequences
- Fastest possible build-test-tweak loop; smallest toolchain footprint (~100MB editor; no accounts, no royalties).
- We own the netcode risk at production scale (~80% confidence per prior analysis); mitigations: C++ hot path, replay logs, bot stress harness (medsim extends to this).
- Console ports later require third-party porting (accepted; not a PoC concern).
- Pillar 0 test: passes — Godot's resource system is natively data-driven and the most mod-openable option considered.
