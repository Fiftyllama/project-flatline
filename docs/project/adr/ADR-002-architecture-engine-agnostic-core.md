# ADR-002: Engine-agnostic simulation core + thin engine adapter
- **Status:** accepted
- **Date:** 2026-12-14
- **Deciders:** Aves Maximus (solo developer)
- **Supersedes:** none; complements ADR-001

## Context
Team is ONE developer. This is a PoC, but everything must remain developable long-term,
and an engine swap must stay viable if UE5 stops being the right call (cost, licensing,
performance, direction changes). ADR-001 chose UE5 — this decision constrains HOW we use it.

## Decision
**All gameplay logic lives in an engine-agnostic core; UE5 is a thin adapter.**

- `game/core/` — pure C++17 library (no UE types, no UE includes, no third-party runtime deps):
  medical cascade, wound model, chem/OD system, revival windows, triage, round/force state.
  Same domain model as `tools/medsim` (which remains the fast, headless reference
  implementation and cross-check: core and medsim must produce the same results from the
  same JSON tables).
- `game/ue/` (Flatline UE project) — thin adapter: input, rendering, audio, UI, replication,
  networking glue. UE types convert to/from core DTOs at the boundary. No gameplay rules in
  Blueprints or in UE-side C++; BPs may only call adapter APIs.
- **Content is data, single source:** the JSON tables in `tools/medsim/data/` are the canonical
  content (wounds, drugs, conditions, surgeries, engagements). A build step imports them to UE
  DataTables; medsim reads them directly; any future engine reads them directly.
- **Testing:** core is unit-testable headless (CLI test runner, no engine). CI-able if repo goes remote.

## Alternatives considered
- All-in UE5 (fastest PoC) — rejected: gameplay rules welded to UObjects kill engine-swap
  viability and slow the iteration the medical tuning needs.
- Full abstraction framework upfront — rejected: over-engineering for a solo PoC. The line is
  "no gameplay rules in the adapter," not "zero engine types ever."

## Consequences
- Engine swap cost drops to rewriting one adapter (~rendering/net/IO) — core + content port free.
- Cost: a conversion layer and slightly less idiomatic UE code. Worth it.
- Blueprints restricted to view/side concerns; drift risk from ADR-001 is structurally contained.
- PoC scope realism for one dev: greybox first, small map, 5–10 players via PIE/listen server
  before dedicated 40-player infra. The sim already validates design numbers, so the PoC's
  job is FEEL, not balance.
- Pillar 0 test: passes — this is the strongest possible extensibility posture.
