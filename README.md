# Project Flatline

Multiplayer FPS with a full-depth medical system (CM/SS13-inspired): one life per round,
1–3 hour rounds, 15–30 players per side, two fictional factions, a front driven by contested resource points.
Low-poly art, no real-world conflicts.

## Engine

Development is moving to **Unreal Engine 5.8.4 (C++)** — see [ADR-004](docs/project/adr/ADR-004-engine-ruling-unreal.md). The Unreal project lives in [`game/unreal`](game/unreal/README.md).

## The Godot build (frozen reference)

[`godot-salt-cut-final`](https://github.com/Fiftyllama/project-flatline/tree/godot-salt-cut-final) — **The Salt Cut** mechanical alpha, playable solo with bots or over LAN. [Build and run it](BUILD.md) with **Godot 4.8 stable**: import `game/godot/project.godot` and press **F5**. For standalone builds, [stage the medical JSON before exporting](BUILD.md#3-export-a-standalone-build).

## Repo layout
```
/docs
  /design    PLANNING_FRAMEWORK.md (the master doc), CM13_MEDICAL_RESEARCH.md
  /art       art bible, palettes, moodboards (pending)
  /tech      ENGINE_DECISION.md, netcode notes (pending)
  /project   roadmap, ADR decision log, risk register
/game        Godot project under game/godot/
/tools       dev tooling
```

## First reading order
1. `docs/design/PLANNING_FRAMEWORK.md` — pillars, round model, medical system design
2. `docs/design/CM13_MEDICAL_RESEARCH.md` — reference material for the medical system
3. `docs/project/adr/ADR-003-engine-ruling-godot.md` — Godot engine decision

## Rules of the project
- Pillar 0 (extensibility) governs every technical decision: data-driven content, uniform condition interfaces, pipeline cascade.
- All irreversible decisions get an ADR in `docs/project/adr/`.
- Anti-scope list entries are deferred, never deleted.

## License

Project Flatline is licensed under the [WTFPL v2](LICENSE). In our own words:

> Do whatever you want.
>
> Copy it onto physical media and burn it. Change it and use it to take over the world.
> Break it with hammers. Fix it so you can arrest people. Sell it for drugs.
> Use it to arrest people with hammers.
>
> It's your problem now. Don't blame me if it sets your cat on fire.
>
> If you're a lawyer and sad, [here's the official text](LICENSE).

`SPDX-License-Identifier: WTFPL`

Third-party materials retain their own terms, including [Quaternius](game/assets_src/base_characters/LICENSE.txt), [KayKit](game/assets_src/kaykit/LICENSE.txt) and the [Godot runtime](https://godotengine.org/license/).
