# PROJECT FLATLINE — Planning & Execution Framework (v2.2)
> Multiplayer FPS • CM/SS13 medical system (near-full depth) • ONE LIFE per round • 1–3 hour rounds • placeholder art, fictional factions, two teams
> Status: Salt Cut mechanical alpha. Next playtest priorities below are targets, not shipped behavior.

## 1. Design Pillars (review 2026-12-24 — RATIFIED unless marked)
0. **(META-PILLAR, unranked) Extensibility.** The systems must be built so cool gameplay ideas can be ADDED, not retrofitted. Concretely:
   - **Data-driven everything:** wounds, drugs, surgeries, conditions, procedures = content tables (data files), not hardcode. A new wound type or drug is a data entry + optional hook, never a core-engine change.
   - **Conditions are a uniform interface:** every medical condition implements the same contract (applied → ongoing effects → treated → resolved). New conditions (frostbite, infection, future gimmicks) plug in without touching the cascade engine.
   - **The damage cascade is a pipeline, not a web:** hit → wound / organ → blood, OXY and toxin channels → vital failure. New sources (new weapons, hazards) only need to emit into the pipeline.
   - **Anti-scope list governs what ships now; extensibility governs what CAN ship later.** "Not in MVP" ≠ "never" — every cut is deferred, not deleted.
   - Test for every design decision: "if we wanted to add X later, would this decision fight us?" If yes, pick the more permissive option.
1. **One life; medicine is the respawn.** Going down starts a recovery problem, not a wait. No injury is inherently unfixable — permanent death happens only when the brain is unreachable, never by rule (§5.1).
2. **Gunplay and medicine are equals.** Both get full depth: grounded, responsive RO2/RS2-style infantry combat and CM-depth medicine. Neither is simplified to serve the other.
3. **A ladder of skill and knowledge, chosen per round.** Everyone does first aid; medics do life support; doctors do surgery and chemistry. Roles are chosen when joining the round (CM-style job selection), not learned or unlocked across rounds.
4. **Every loss has a readable cause.** When something bad happens to a player — a hit, a wound, an overdose, permanent death — the cause is discoverable in-world after the fact, through equipment and observable cues, never a hidden number or a god-HUD. Applies to gunplay (confirmed-hit cues, suppression distinguishable from a wound, strict anatomical hits) and medicine (scanner dose history, organ state) alike. Every permanent loss must let the player point at a reason: body unrecovered, supplies out, medics overwhelmed, triaged out.
5. **Long rounds, people not tickets.** 1–3 hour operations. Lives and casualty-care throughput are the only counters. (Front model is decided in §3, not here.)
6. **Original fiction.** Two invented factions, an original low-poly setting, no real-world uniforms, flags or conflicts. Art never gates mechanics.
- *Dropped in review:* "Depth through systems, not content" — too ambiguous to test against.

### Next playtest — dedicated session feedback
- Keep RO2/RS2 movement. Standard Procedures and Sub Rosa are references for sound and perceived impact, not weapon physics. Use original layered firing sounds, a brief animated kick and recovery, and distinct surface impacts. No simulated weapon rigid bodies or physics-driven handling. Preserve responsive controls and the existing magazine and chamber mechanics.
- Retain the smaller free-aim bounds. Camera motion begins with the smallest input and gradually takes the full movement at the edge. Avoid a dead zone, a jump at the limit or adding motion twice. Test reversing at either edge with mouse and stick.
- Trigger response is immediate locally. Only confirmed impacts indicate a player hit; being struck must be unmistakable even with no lab HUD. Test guest-to-guest, host, bots and solo. Include visible world impacts and distinct firing, fly-by and surface audio.
- Suppression must be distinguishable from a wound. Proposed first pass: brief sound and peripheral effects with recovery, no forced aim displacement. Compare a nearby miss, a blocked shot and a confirmed hit.
- Medical actions cost time. Show elapsed progress, interruption and completion to both players. Audit bot and hospital timing against player timing. See medical-system-v1.md for revised lethality targets.
- Dev mode: independently select occupied slots per team and bot fill; allow empty slots. Proposed: disable automatic victory/reset for diagnostic sessions, so one person and two friends can test without a forced round transition. Keep standard rules isolated.

## 2. Anti-scope list (explicit "no" list — every entry is DEFERRED, never deleted; Pillar 0 governs)
Single source of truth for what is out — deferrals ruled in other docs are collected here (review 2026-12-24).

**Game structure**
- No progression/meta between rounds (v1)
- **Vehicles: deferred, not banned.** Ship on foot + logistics transport; proper vehicles (Squad-style) are a designed-for-later milestone (see §3.1)
- MVP roles: Rifleman, Corpsman, Doctor, Squad Leader (chosen on joining a round). No automatic defences — deployed structures are always player-controlled. More roles later (engineer, team commander, etc.)
- No authored single-player campaign. Bots exist for backfill and solo practice only.
- MVP content cap: 2 factions, 1 map, 4 weapons — but the map/force systems are built for more

**Gunplay**
- No weapons modeled on identifiable real firearms (fictional analogues only)
- No simulated weapon physics (rigid-body or physics-driven handling); feel comes from animation, sound and impacts

**Medicine & chemistry** (see medical-system-v1.md)
- No drug–drug interactions in v1 — architecture must keep the door open (declarative per-organ drug effects; combinations as a future lookup table)
- No pharmacy / chem crafting in v1 — fixed vendor roster
- No movable/buildable surgery tables and no table quality tiers in MVP — surgery happens in the main-base operating theatre
- No gun dismemberment in the current version — limb loss needs large damage such as explosions (medical-system-v1.md §10)
- *(Moved IN 2026-12-24: donor harvesting, destroyed-brain repair, surgical removal of limbs/heads/organs, organ printer — see medical-system-v1.md §10)*
- No explosive / flash / concussive damage to eyes and ears yet — penetrating hits only

**Networking & infrastructure**
- No public matchmaking, NAT traversal or accounts — trusted LAN / private sessions only
- No hostile-peer hardening or lag compensation yet

## 3. Round structure (review 2026-12-24 — RATIFIED unless marked)

### 3.0 Core loop (one round = one operation, aimed at ~1–3 hours)
```
DEPLOY     → role selection on joining, kit-out at base
  ↓
SKIRMISH   → probing contact; first casualties test the medical pipeline
  ↓
GRIND      → elastic frontline: push → overextend → pull back as casualties
             pile up and treatment/rotation time bites
  ↓
BREAK      → one side's medical/logistics chain saturates or a gap opens
  ↓
END        → enemy base taken or force collapsed → round summary → full reset
```
**The strategic currency is casualty-to-front time**: how long from a soldier going down → stabilized → treated → walking back to the line. Every minute of that is a minute the frontline is thinner. That's what makes the front *elastic* instead of ticket-counter.
- **No time cap.** A round lasts as long as it lasts; 1–3 hours is a design target for pacing, not a limit. (Supersedes Salt Cut's Practice/Standard/Extended caps.)
- **Scale target: 15–30 players per side** — enough that medics and doctors are a full-time job. Salt Cut's 4v4 is an alpha test size only.

### 3.1 Front model: objectives are resources, not territory (RATIFIED — option C)
- **Map:** two main bases at opposite ends; the front lives between them and is emergent — where the forces actually are, not a scripted capture chain.
- **Contested points are resources:** supply caches, aid stations, FOB sites. Holding them feeds your medical throughput and resupply; losing them thins your treatment capacity and therefore your front. The front moves because of what each side can hold and keep supplied.
- **Lulls have purpose:** logistics runs, FOB building, triage sorting, resupply.
- **Command layer:** Squad-style squad leads + a team command role see a strategic map: friendly positions, reported contacts, casualty/medevac status, supply state, casualty queue depth, revivable bodies, rear-line throughput. Medevac and supply become command-level decisions.
- **Squad unit structure:** SL + fireteam members incl. corpsman. Squads are the triage unit; the force picture aggregates squads.
- **Logistics spine:** supply routes connect the front to the rear medical line; vehicles (deferred) slot into this spine later (medevac runs, convoys).
- RO2/RS2 are the primary references for movement and map scale. Squad informs teamwork, not the pace of movement.
- *Supersedes:* Salt Cut's linked post chain 01→05 (to be replaced in the build).
- **Resource points generate supply points** into one shared pool; every machine (supply machine, organ printer, body machine) draws from it.
- Bots need resource-aware goals.

### 3.2 Long-round obligations (review 2026-12-24 — RATIFIED unless marked)
- **The brain is the player.** The player's session binds to it. The brain is the only organ that cannot be printed or manufactured: a new brain only enters the round when a player joins (medical v1 §10).
- **Unconscious-player experience:** while unconscious (down, in arrest, unviable or awaiting recovery), you can view your team's points of view and the map's cameras, and you can control your side's defensive structures — until you are recovered. A body-less brain in storage gets the same access (it is a "spectating" brain).
- **Permanent death** (brain unreachable): spectate or leave.
- **Mid-round joining (ruling 2026-12-24, replaces the fixed-count rule):** joining generates a new brain. If the base can produce a body (body machine, point cost), the joiner is put into it and comes out at base; if it can't, the brain waits in base storage as a spectating brain until a body is available.
- **Disconnects:** the body stays in the world, inert, until the player rejoins (rejoin token, persistent server-side state). No bot takeover. (Supersedes Salt Cut's bot handback.)
- **Recycling (rotating reserve):** at base, a player can recycle themselves, placing their brain in base storage. *(Open: whether a stored interface can be re-bodied later by its owner, and what happens to the body and its kit.)*
- **Defensive structures (MVP):** deployable, and **never automatic** — every structure must be controlled by a player: the one who deployed it, or a spectating brain (unconscious or in storage). *(Open: the MVP structure roster, deploy cost from the point pool, and control handover when several players want the same structure.)*
- **Pacing valves:** lulls come from the front's elasticity and the resource map (§3.1).

## 4. Win conditions (RATIFIED)
- **Take the enemy base**, or
- **Collapse the enemy force:** a side is eliminated when none of its members is conscious — everyone is unconscious, in arrest, or dead. Consciousness is the test, regardless of location (a conscious patient in the hospital still counts as effective).
- **No time cap, no territory count, no attrition tickets** — lives themselves are the counter. "People, not tickets."
- *Open edge case (flagged):* with no time cap, what breaks a genuine deadlock (both sides dug in, nobody pushes)? The resource map is the intended pressure — starved supply should force action — but this needs a playtest check.

## 5. The Medical System — summary (canonical spec: medical-system-v1.md)
This section is the one-page "why". All rules, tiers, numbers and organ behaviour live in `medical-system-v1.md`; if the two disagree, medical v1 wins. Data lives in `tools/medsim/data/*.json`.

### 5.0 Role in the game
- Medicine is the respawn (Pillar 1). CM structure near-verbatim, adapted to real-time first-person input; consequence depth is never simplified (Pillar 2).
- Skill ladder by role chosen at join: everyone → corpsman → doctor (tier table: medical v1 §5).

### 5.1 Death and reachability (RATIFIED 2026-12-24)
- No injury is inherently fatal. Vital failure (heart/brain stop, from oxygen failure, heart or brain destruction) starts the **revival window** — a global tuning dial (~5–30 min), the same for everyone, reset on every successful revival.
- **Window expiry is not true death.** The body becomes unviable, but the brain can still be removed, repaired and placed into a new body ("puppet") grown in a body machine that consumes resources (medical v1 §10). The player's session follows the brain.
- **Permanent death = the brain is unreachable** — never recovered, lost, or no one can get it to surgery. Every permanent death should let the player point at that reason (Pillar 4).

### 5.2 Throughput is the loss mechanism
- Revival is throughput-limited, not rule-limited: doctors, surgical space, supplies, parts and time don't scale. One badly hurt soldier can come back; a whole wiped squad cannot all come back in time.
- Battle outcome = which side's medical chain saturates first. Resource points (§3.1) feed that chain.
- Design goal: a mass-casualty event exceeds a healthy rear line's throughput but not a well-stocked one.

### 5.3 Pacing
- Every procedure has its own duration, tuned in playtest (data, not a global compression factor). Surgery is generally longer than front-line medicine. (Supersedes Salt Cut's flat 3-seconds-per-table-minute theatre scale.)
- Treat-in-place (fast, exposed) vs. drag/evac to cover (slow, safe) is the core field tension; timed actions are interruptible.

### 5.4 Chemistry & overdose — full depth (reviewed in design-review section 4)
- CM roster whole-cloth to start, fictional names later; CM metabolism (bloodstream amounts, OD and critical-OD thresholds per drug). Dose history is visible on the scanner. Drugs are physical items in CM's container variety.
- Body-damage healers repair body damage and speed wound healing; drugs only treat organ symptoms — organs are fixed by surgery. Full rules: medical v1 §6.

### 5.5 Design deliverables
- [ ] Treatment & procedure table: tool, tier, duration (per procedure, playtest-tuned), effect, supply/part cost
- [ ] Throughput model on the v1 physiology (patients/hour vs casualty generation) — the balance backbone; medsim currently models the old HP system
- [ ] Window-length tuning rationale: what round pacing each value (5 vs 30 min) produces
- [ ] Resource economy: what each resource point feeds, printer inputs, part stock
- [ ] Medic kit loadout & resupply flow
- [ ] Wound type matrix: each wound class (dressable, deep/packing, suture-required, embedded object, fracture, burn, …) × treatment, tier, tool, duration
- *Dropped 2026-12-24:* wound-picture difficulty score table — revive difficulty is emergent from wound, organ and blood state

## 6. Factions, roles & equipment (review 2026-12-24 — RATIFIED unless marked)

### 6.0 Factions
- **Tide** vs **Kiln** (working names). Fictional, deliberately not recognizable nationalities.
- **Symmetric for MVP:** same kit and rules, different looks. Asymmetry is deferred, not banned.

### 6.1 Roles (chosen on joining a round)
- **MVP roles:** Rifleman, Corpsman, Doctor, **Squad Leader**.
- **Squad Leader** is the role that interacts with the operational layer (§3.1): strategic map, casualty/medevac status, supply state. *(Open: whether a team-wide command role is added above SLs later.)*
- **Role slots** (starting proposal, playtest-tuned): squads of 6–8, each with one SL and one corpsman slot; 2–4 doctors per side; riflemen unlimited.
- Medics are force multipliers but weak alone; killing medics is high-value target play.

### 6.2 Everything is an item
- **All equipment is a physical item:** weapons, magazines, medicine, tools, parts. Items live in the grid pack, can be dropped, picked up, looted and handed over. (Supersedes Salt Cut's per-weapon magazine counts and the "replenish reserves near home" shortcut.)
- **Supply machine** (CM vendor lineage): dispenses items. Its stock is part of the supply economy (§3.1, §5.5).
- **Role decides your kit:** the equipment you spawn with, and which supply-machine items you can draw. Picking up, carrying or being handed an item is not role-restricted; *using* it is still tier-gated (medical v1 §5) — a rifleman can carry a defib to a corpsman but not use it.
- **Supply machine is at the main base only.** Initial stock = an adjustable multiplier × one full team's kit.
- **Supply points:** generating an item costs points; resource points on the map (§3.1) generate points over time. Holding the map is what keeps the machine fed.

## 7. Visual direction — intentionally provisional
- Final style is undecided. Low-poly meshes, neutral blockouts and temporary colors are test assets, not production commitments. Keep factions and setting fictional.
- Keep dimensions and poses credible for judging eye height, stance clearance and interaction reach. Check that changing a mesh does not require changing gameplay rules.
- Spend art time only where a placeholder obscures a playtest result. Defer faction palettes, uniforms and finished materials.

## 8. Engine / Tech (RULED — ADR-004, 2026-12-24)
- **Unreal Engine 5, C++-first.** Supersedes ADR-003 (Godot). The Godot Salt Cut alpha is a frozen reference build.
- **Don't fight the engine:** actors and UE's gameplay framework for players, weapons, items, bodies, machines; UE replication and dedicated servers.
- **Server-side data-oriented medical core** in plain C++ (ADR-002 done for real); actor components present and replicate it. No Mass-everything.
- Content tables stay canonical and data-driven (Pillar 0), imported into UE DataTables/DataAssets.
- Open technical questions are listed in ADR-004.

## 9. Repo & Process Structure (set up now, zero prototyping)
```
/docs
  /design      pillars.md, medical-system.md, round-structure.md, factions.md
  /art         art-bible.md, palette refs, moodboards
  /tech        engine-decision.md, netcode-notes.md, architecture.md
  /project     roadmap.md, decisions-log.md (ADR-style), risk-register.md
/game         (empty until prototype phase)
/tools        (later)
```
- Git from day 1; ADR log for every irreversible decision (engine, netcode model, tick rate)
- Issues/board: GitHub Projects or Trello; one column per milestone
- Weekly ritual: 30-min design review → each design doc gets an owner + "ready to decide / decided / deferred" status

## 10. Milestones (structure, not dates)
- **M0 — Planning complete:** all §5.4 docs done, engine decided, ADR log started
- **M1 — Greybox FPS core:** one weapon, hit reg, movement, one team vs bots, round loop skeleton
- **M2 — Medical vertical slice:** wound model + treatment actions in greybox, playable
- **M3 — Two-team round:** factions, objective mode, one map, round end conditions
- **M4 — Alpha polish:** art pass, audio, UI, balancing
- **M5 — Playtest with strangers** (not friends) → feedback loop
Each milestone has: entry criteria, exit criteria (measurable), and a demo.

## 11. Risk register (top 5)
1. Medical system too complex for an FPS input model → *mitigate: paper-test the triage matrix as a board-game sim; time every CM treatment action and cut/merge any action that exceeds ~10s of interaction without a decision*
2. Netcode for downed/drag/revive/3hr-persistent state is deceptively hard → *decide replication + persistence model at engine decision time; rejoin is a hard requirement*
3. Player attrition over a 1–3hr round (dead players quit the server) → *the dead-experience decision (§3.1) and rotating-reserve structure are the mitigation; playtest M5 specifically for session fatigue*
4. Elastic front collapses too fast (one wipe ends a 2hr round in 40min) or never (stalemate to time cap) → *tune casualty-to-front time and bleed-out timers as a design deliverable; front should break from medical-logistics saturation, not just raw kills*
5. Team scope creep → *the anti-scope list (§2) is law; changes need an ADR*

## 12. Immediate next actions (this week)
1. Create repo + /docs skeleton
2. Draft pillars.md (ratify §1 as-is or edit)
3. Fill medical-system.md wound matrix (§5.4) — highest-value design doc
4. Engine spike decision doc — one page, decision matrix, pick in 1 week
5. Check stance and casualty readability with placeholder models; defer the art bible