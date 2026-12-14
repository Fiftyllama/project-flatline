# ENGINE DECISION — Decision Matrix (DRAFT for ruling)
> Project Flatline. This doc prices each candidate against our hard requirements so we can rule, not debate.
> Rule target: decide within 1 week. Spike tasks at the bottom.

## 0. Hard requirements (priced in, non-negotiable — derived from the design docs)
| # | Requirement | Why it's hard |
|---|---|---|
| R1 | **Server-authoritative dedicated servers** for 40–80 players (target ~20–40/side, TBD §open) | Rounds are 1–3hr, community servers matter |
| R2 | **Per-player medical state: ~30+ replicated variables** (5 dmg types × 7 regions, blood vol, pain, fractures, organs, chem concentrations w/ metabolism ticks, death window, heart dmg, DNR) | Health is a first-class simulation, not an HP float |
| R3 | **Hours-persistent server state + rejoin tokens** (bodies, wounds, chems survive disconnects) | 3hr rounds WILL have disconnects |
| R4 | **Data-driven content layer** (wounds/drugs/surgeries as tables) — Pillar 0 | Extensibility is law |
| R5 | **Large terrain maps** (~2–4km) + command-layer tactical UI (map, markers, force picture) | Squad-style operational layer |
| R6 | **First-person core**: fast movement, hitscan/projectile hit reg with body-region hitboxes, lag compensation | It's still an FPS first |
| R7 | **Interaction systems**: drag/carry bodies, staged multi-second treatment actions, vehicle physics later | The medical game IS the interaction model |
| R8 | **Mod-friendly or at least data-moddable** | Longevity + our own iteration speed |
| R9 | **Team familiarity / hiring pool** — small team, low budget | The realest constraint |

## 1. Candidates × requirements (0=poor, 1=ok, 2=strong)
| Requirement | **Unreal 5** | **Unity 6** | **Godot 4** | **Custom/Other** |
|---|---|---|---|---|
| R1 80p dedicated servers | 2 (shipped precedents: Squad-alikes, large MP) | 2 (precedents exist, more plumbing) | 1 (no big-shooter precedent; improving fast) | 0 (death sentence for small team) |
| R2 heavy replicated state | 2 (FastArray + custom replication; full control) | 2 (full control, DIY netcode common w/ Netcode/FP) | 1 (roll your own over ENet/WebRTC) | 0 |
| R3 persistence/rejoin | 2 (server-travel + session mgr patterns documented) | 2 (same) | 1 (DIY) | 0 |
| R4 data-driven content | 1 (DataAssets fine, but BP drift risk — need discipline + C++ core) | 2 (ScriptableObjects excellent) | 2 (Resources/JSON trivial) | — |
| R5 large terrain + tactical UI | 2 (World Partition, proven at Squad/HLL scale) | 2 (terrain fine; UI fine; less big-map precedent) | 1 (terrain OK at km scale, fewer precedents) | — |
| R6 FPS hit reg | 2 (best-in-class tooling, lag comp primitives) | 2 (mature, many FPS templates) | 1 (doable, DIY lag comp) | — |
| R7 interaction/physics | 2 (Chaos physics, vehicles built in) | 2 (robust, vehicles later fine) | 1 (vehicles = hard work later) | — |
| R8 moddability | 1 (Lua/pak mods possible, sandboxed harder) | 2 (huge mod culture precedent) | 2 (open engine, easiest to open up) | — |
| R9 team familiarity | **???** | **???** | **???** | — |
| Licensing/cost | 5% royalty after $1M | per-seat subs after threshold | free (MIT) | — |
| **Total (excl. R9)** | **13/16** | **15/16** | **11/16** | — |

## 2. Reading of the matrix
- **No candidate fails outright; the spread is smaller than internet arguments suggest.** R9 (what the team already knows) is the tiebreaker and is worth more than any technical column — a team shipping in its known engine beats a team learning an engine while designing a novel game.
- **Unity edges the technical columns** (data-driven + moddability are our Pillar 0), with UE5 close behind (best large-MP + terrain precedents — literally the Squad/HLL stack).
- **Godot is viable only if** the team already lives in it AND accepts building netcode primitives (lag comp, replication shaper) that UE/Unity provide. Its extensibility/moddability story is the best of the three.
- **A crucial caveat on R2:** all three engines give raw capability, but our replication profile (30+ vars × 80 players × metabolism ticks) means we will be writing a custom replication layer REGARDLESS of engine choice. Budget for that as its own workstream (netcode spike #2 below) whichever wins.

## 3. Spike plan (1 week, post-ruling; both spikes must pass or we revisit)
1. **Netcode spike:** 50 bots + 5 humans on a greybox terrain; replicate a full medical state object per player (fake 30 vars changing every tick) + body-region hit reg. Measure: bandwidth/server tick cost at target player count.
2. **Interaction spike:** drag/carry a ragdoll body, start a multi-stage interruptible treatment action, rejoin mid-round and resume state. Feel test + persistence test.

## 4. Open decisions feeding the engine choice (resolve in parallel)
- **Player count / map size pairing** (§3.2): each 10 extra players/side adds ~330 replicated var-channels + a larger map. Decide 24/side vs 32/side vs 40/side target before pricing servers.
- **Server hosting model:** community-hosted (Squad model — favors robust dedicated server tooling) vs central official only (simpler, worse for a long-round niche game).
- **Tick rate target:** 30Hz server is probably enough (we're Squad-paced, not Quake-paced) — confirm with netcode spike; it changes server cost math 2x.

## 5. Decision log (ADR)
- [ ] ADR-001: engine choice — decided by: R9 + spike results. Date: ___
- [ ] ADR-002: replication approach (custom layer scope). Date: ___
- [ ] ADR-003: server hosting model. Date: ___
