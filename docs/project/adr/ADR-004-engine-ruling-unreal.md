# ADR-004: Engine ruling — move to Unreal Engine 5 now
- **Status:** accepted
- **Date:** 2026-12-24
- **Deciders:** Aves Maximus (solo developer) + Hermes (engineering)
- **Supersedes:** ADR-003 (Godot 4). Reinterprets ADR-002 (engine-agnostic core) — see Decision.

## Context
The 2026-12-24 design review changed the target game that ADR-003 was scored against:
1. **Scale:** 15–30 players per side (raised to 20–120 per round, 2026-12-27) (ADR-003 targeted a 5–10 player listen-server PoC).
2. **Server-authoritative state per player is heavy:** per-wound state, organs, blood, bloodstream chemical amounts with CM metabolism, items as physical objects everywhere (weapons, magazines, medicine, parts), machines drawing from a shared point pool.
3. **Infrastructure the design now requires:** dedicated servers, persistent inert bodies on disconnect with rejoin, mid-round joining, unconscious players controlling cameras/defences — and responsive RO2/RS2-grade gunplay (Pillar 2), which at this scale needs client prediction and lag compensation.
4. **The Godot build's own limits are known:** the Salt Cut alpha is 4v4 with host authority, client movement prediction only, no lag compensation and no hostile-peer hardening; all networking was custom.
5. **Little is lost by moving now:** all gameplay logic is GDScript (`game/core` never materialised), so ADR-002's "port the core, swap the adapter" was never real. Every later Godot feature would raise the rewrite cost.

Honesty note: ADR-003's revisit trigger was "a PoC-validated design hitting Godot limitations we cannot engineer around". This is not a measured Godot failure — it is a **scope change** that moves the project into the territory (dedicated servers, replication at scale, FPS netcode) that ADR-003 itself named as UE5's only advantage. Weight and iteration cost (ADR-003's reasons) remain real costs accepted with this decision.

## Decision
**Unreal Engine 5 is the engine, effective now.** Development moves to a C++ UE5 project; the Godot project becomes a frozen reference.

Architecture — **don't fight the engine:**
- **Actors / UE gameplay framework** for players, weapons, items, bodies, machines, cameras and defensive structures: standard replication, CharacterMovement prediction, possession, dedicated server.
- **Data-oriented, server-side medical core** in plain C++ (wounds, organs, blood, OXY/toxin channels, chemistry and metabolism, vital failure). Pure simulation, no rendering; actor components present and replicate its results. This is ADR-002's engine-agnostic core done for real. ECS libraries (flecs/EnTT) allowed inside the core if useful; **no Mass-everything** (Mass gameplay/replication is experimental and actor netcode is the reason we're switching).
- **Content stays data-driven (Pillar 0):** the medical tables (`tools/medsim/data/*.json`) remain canonical and import into UE DataTables / DataAssets; conditions keep the uniform interface. GAS is a candidate for condition/effect plumbing, to be evaluated against the physiology model — not assumed.
- **C++-first; Blueprint** for view glue, UI and tuning only — no gameplay rules in Blueprint.

## What carries over from Godot
- All design docs and rulings (engine-independent).
- Canonical content tables.
- The test scenarios as behaviour specs: each Godot test suite's assertions become UE automation tests for the medical core.
- The Salt Cut alpha as a playable reference for feel and medical flow (tag the final Godot commit).

## Alternatives considered
- **Stay on Godot (A)** — rejected: the networking the design now requires would be built from scratch; cheaper to switch before more is built.
- **Time-boxed UE spike first (C)** — rejected by the designer in favour of committing now.
- **ECS-everything via Mass** — rejected: fights the engine; experimental replication.

## Consequences
- Heavy toolchain and slower iteration loop accepted.
- **Dedicated server builds require a source-built engine** (launcher builds cannot build server targets) — needed by the time dedicated servers are tested.
- **Linux/SteamOS clients** need UE's Linux cross-compile toolchain on Windows; Deck performance must be re-established.
- Third-party assets: re-import CC0 packs (licences travel with them).
- Pillar 0 test: actors + data core + data tables keep every "add X later" door open (vehicles, new conditions, drug interactions, new organs).

## Platforms (2026-12-24)
- Primary target: **SteamOS / Steam Machine** (and Deck). Native Linux builds are highly desirable but not required — Windows builds under Proton are the fallback.
- Installed: launcher builds of UE 5.8.4 and 5.9.0 at `C:/Users/pragos/Epic Games/`. No Visual Studio toolchain yet (required for C++).

## Implementation notes
- 2026-12-25: the medical tables are read directly from JSON by `FlatlineContent` instead of being imported into DataTables/DataAssets. The JSON stays the only copy to edit, and the core needs no UObjects. Revisit if designers need to edit values in the editor.

## Open technical questions (not blocking this ruling)
- Exact UE version (5.8.4 vs 5.9.0).
- Source-built engine now or later (needed only to package a standalone dedicated server; PIE can run a dedicated server in-process for development).
- GAS vs custom condition framework for the medical core's effect plumbing.
- Iris vs classic replication.
