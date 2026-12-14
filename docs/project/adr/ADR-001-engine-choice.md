# ADR-001: Engine choice — Unreal Engine 5
- **Status:** accepted
- **Date:** 2026-12-14
- **Deciders:** Aves Maximus

## Context
Engine decision matrix (docs/tech/ENGINE_DECISION.md) scored UE5 13/16, Unity 15/16, Godot 11/16, custom 0.
R9 (team familiarity) was declared the tiebreaker worth more than any technical column.

## Decision
**Unreal Engine 5, C++-first.** Team knows UE5 best; R9 overrides Unity's marginal column wins.
Squad/HLL-scale large-MP and World Partition terrain precedents match our operational layer directly.

## Alternatives considered
Unity 6 (better data-driven/modding scores) — lost on team familiarity.
Godot 4 (best extensibility) — lost on team familiarity + no large-MP precedent.
Custom — rejected outright (small team, novel game).

## Consequences
- Core systems (medical cascade, replication, condition interface) live in **C++**; Blueprints for content/scripting only. Blueprint drift is the named risk to Pillar 0.
- Data-driven content via UDataTable / UDataAsset for wounds, drugs, surgeries, conditions.
- We still write a custom replication layer (R2 budget) — Iris as the baseline, custom condition delta-replication on top.
- 5% royalty after $1M gross; Unreal-standard .gitignore already in repo.
- Pillar 0 test: passing — UE5's gameplay framework + data tables support adding content systems without engine fights.
