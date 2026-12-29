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
3. **A ladder of skill and knowledge, chosen per round.** Everyone does first aid; medics do life support; doctors do surgery (chemistry is deferred, 2026-12-26). Roles are chosen when joining the round (CM-style job selection), not learned or unlocked across rounds.
4. **Every loss has a readable cause.** When something bad happens to a player — a hit, a wound, an overdose, permanent death — the cause is discoverable in-world after the fact, through equipment and observable cues, never a hidden number or a god-HUD. Applies to gunplay (confirmed-hit cues, suppression distinguishable from a wound, strict anatomical hits) and medicine (scanner dose history, organ state) alike. Every permanent loss must let the player point at a reason: body unrecovered, supplies out, medics overwhelmed, triaged out.
5. **Long rounds, people not tickets.** 1–3 hour operations. Lives and casualty-care throughput are the only counters. (Front model is decided in §3, not here.)
6. **Original fiction.** Two invented factions, an original low-poly setting, no real-world uniforms, flags or conflicts. Art never gates mechanics.
- *Dropped in review:* "Depth through systems, not content" — too ambiguous to test against.

### Next playtest — dedicated session feedback
- Keep RO2/RS2 movement. Standard Procedures and Sub Rosa are references for sound and perceived impact, not weapon physics. Use original layered firing sounds, a brief animated kick and recovery, and distinct surface impacts. No simulated weapon rigid bodies or physics-driven handling. Preserve responsive controls and the existing magazine and chamber mechanics.
- Retain the smaller free-aim bounds. Camera motion begins with the smallest input and gradually takes the full movement at the edge. Avoid a dead zone, a jump at the limit or adding motion twice. Test reversing at either edge with mouse and stick.
- Trigger response is immediate locally. Only confirmed impacts indicate a player hit. Being struck should normally be noticeable without a lab HUD, but is deliberately not 100% unambiguous — pain is the main warning, and suppressed pain can make a hit easy to miss in chaos (medical v1 §7). Test guest-to-guest, host and solo. Include visible world impacts and distinct firing, fly-by and surface audio.
- Suppression must be distinguishable from a wound. Proposed first pass: brief sound and peripheral effects with recovery, no forced aim displacement. Compare a nearby miss, a blocked shot and a confirmed hit.
- Medical actions cost time. Show elapsed progress, interruption and completion to both players. Audit hospital timing against player timing. See medical-system-v1.md for revised lethality targets.
- Dev mode: independently select occupied slots per team; allow empty slots. Proposed: disable automatic victory/reset for diagnostic sessions, so one person and two friends can test without a forced round transition. Keep standard rules isolated.

## 2. Anti-scope list (explicit "no" list — every entry is DEFERRED, never deleted; Pillar 0 governs)
Single source of truth for what is out — deferrals ruled in other docs are collected here (review 2026-12-24).

**Game structure**
- No progression/meta between rounds (v1)
- **Vehicles: deferred, not banned.** Idea from the designer (2026-12-27): a brain can be put into a vehicle and drive it. Remote control belongs to the player, not the body (`UOperatorComponent`), so a vehicle can use it. Ship on foot + logistics transport; proper vehicles (Squad-style) are a designed-for-later milestone (see §3.1)
- MVP roles: Rifleman, Corpsman, Doctor, Squad Leader (chosen on joining a round). No automatic defences — deployed structures are always player-controlled. More roles later (engineer, team commander, etc.)
- No authored single-player campaign. No bots: every soldier is a player (ruling 2026-12-27, replaces bots for backfill and solo practice).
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
- **Handcuffs / prisoners: deferred.** Dragging already works on enemies, who break free by acting; cuffs would remove that (idea, 2026-12-26)
- MVP wound classes are ordinary, deep, fracture and arterial (needs suturing, added 2026-12-26) — embedded objects, burns and chest wounds are deferred
- No wound discovery mechanic yet — a self-check shows your wounds directly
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
- **Scale target: 20–120 players per round, so 10–60 per side** (ruling 2026-12-27; was 15–30 per side). Rules and slots must work at both ends. Salt Cut's 4v4 is an alpha test size only.

### 3.1 Front model: objectives are resources, not territory (RATIFIED — option C)
- **Map size:** about 1 km between the main bases (ruling 2026-12-27).
- **Map:** two main bases at opposite ends; the front lives between them and is emergent — where the forces actually are, not a scripted capture chain.
- **Contested points are resources:** holding them feeds your medical throughput and resupply; losing them thins your treatment capacity and therefore your front. The front moves because of what each side can hold and keep supplied.
- **MVP (ruling 2026-12-24): simple capture points generating a single resource, "points".** No point types yet (supply caches, aid stations, FOB sites are later variants).
- **Lulls have purpose:** logistics runs, FOB building, triage sorting, resupply.
- **Command layer:** Squad-style squad leads + a team command role see a strategic map: friendly positions, reported contacts, casualty/medevac status, supply state, casualty queue depth, revivable bodies, rear-line throughput. Medevac and supply become command-level decisions.
- **Squad unit structure:** SL + fireteam members incl. corpsman. Squads are the triage unit; the force picture aggregates squads.
- **Logistics spine:** supply routes connect the front to the rear medical line; vehicles (deferred) slot into this spine later (medevac runs, convoys).
- RO2/RS2 are the primary references for movement and map scale. Squad informs teamwork, not the pace of movement.
- *Supersedes:* Salt Cut's linked post chain 01→05 (to be replaced in the build).
- **Five resource points** (ruling 2026-12-27): one near each base, three across the middle. Taken like a base (stand in the zone; an enemy in it stops the clock). A point keeps paying its side after they leave, until the enemy takes it. Each side also gets a small income without any points. Starting values in `tools/medsim/data/round.json`. A side is only told its own pool.
- **Only the quartermaster spends the pool** (role ruling 2026-12-27). Built the same day: supply machine (one stack per purchase), organ printer (one part at a time, 30 s) and body machine (one body at a time, 2 minutes, comes without a brain and keeps until it gets one). Prices are starting guesses in `tools/medsim/data/supply.json`.
- **Roles are chosen once per round**, at your own base, and follow the player's brain into a new body.
- **Resource points generate supply points** into one shared pool; every machine (supply machine, organ printer, body machine) draws from it.

### 3.2 Long-round obligations (review 2026-12-24 — RATIFIED unless marked)
- **The brain is the player.** The player's session binds to it. The brain is the only organ that cannot be printed or manufactured: a new brain only enters the round when a player joins (medical v1 §10).
- **Unconscious-player experience:** while unconscious (down, in arrest, unviable or awaiting recovery), you can view your team's points of view and the map's cameras, and you can control your side's defensive structures — until you are recovered. A body-less brain in storage gets the same access (it is a "spectating" brain).
- **Permanent death** (brain unreachable): spectate or leave.
- **Squad leader's map (ruling and built 2026-12-27):** it shows the leader's own squad members. *(Assistant's reading: plus bases and resource points; no enemies and no other squads.)*
- **Disconnecting (ruling and built 2026-12-27):** the body stays in the world, inactive, in a visible "disconnected" state. *(Assistant's reading: it can be hurt, treated and moved like any other, and its player gets it back on return, with side, squad and role. Others can search it. A conscious disconnected soldier counts as standing for 2 minutes, then no longer keeps their side from losing. The place is kept until the round ends.)*
- **Mid-round joining (ruling 2026-12-24, replaces the fixed-count rule):** joining generates a new brain. If the base can produce a body (body machine, point cost), the joiner is put into it and comes out at base; if it can't, the brain waits in base storage as a spectating brain until a body is available.
  - *Built 2026-12-27; assistant's starting choices in `round.json`: in the first 5 minutes a newcomer simply starts at base. After that the base's body machine makes the body by itself as soon as the side has the points and the machine is free.*
- **Disconnects:** the body stays in the world, inert, until the player rejoins (rejoin token, persistent server-side state). No bot takeover. (Supersedes Salt Cut's bot handback.)
- **Recycling (rotating reserve):** at base, a player can recycle themselves, placing their brain in base storage. *(Open: whether a stored interface can be re-bodied later by its owner, and what happens to the body and its kit.)*
- **Defensive structures (MVP):** deployable, and **never automatic** — every structure must be controlled by a player: the one who deployed it, or a spectating brain (unconscious or in storage). 
  - **Rulings 2026-12-27, built the same day:** anyone may set one up, not only the buyer or a certain role. It fires only while someone controls it.
  - *(Assistant's starting choices: a turret takes MG magazines by hand, turns 80 degrees either way and can be shot to pieces; an awake soldier must stand beside it, an unconscious one or a stored brain controls it from anywhere; each base has one fixed turret and one fixed camera. Numbers in `devices.json`.)*
  - **MVP roster:** the main base is inherently a defensive structure (its defences are controlled the same way); **buildable turrets** are the deployable structure. Deploy cost comes from points.
  - **Cameras (MVP):** fixed cameras at the main base, plus buildable cameras (cost from points). Spectating brains can view them.

  - *(Open: control handover when several players want the same structure.)*
- **Pacing valves:** lulls come from the front's elasticity and the resource map (§3.1).

## 4. Win conditions (RATIFIED)
- **Take the enemy base:** hold a zone inside it for 60 seconds; any conscious defender in the zone stops the clock (ruling 2026-12-27; starting value), or
- **Collapse the enemy force:** a side is eliminated when none of its members is conscious — everyone is unconscious, in arrest, or dead. Consciousness is the test, regardless of location (a conscious patient in the hospital still counts as effective).
- **Friendly fire is on, at full damage** (ruling 2026-12-27). Griefing is a U5 question.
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

### 5.4 Medicines & overdose (chemistry deferred 2026-12-26: medicines are bought ready-made)
- CM roster whole-cloth to start, fictional names later; CM metabolism (bloodstream amounts, OD and critical-OD thresholds per drug). Dose history is visible on the scanner. Drugs are physical items in CM's container variety.
- Body-damage healers repair body damage and speed wound healing; drugs only treat organ symptoms — organs are fixed by surgery. Full rules: medical v1 §6.

### 5.5 Design deliverables
- [ ] Treatment & procedure table: tool, tier, duration (per procedure, playtest-tuned), effect, supply/part cost
- [ ] Throughput model on the v1 physiology (patients/hour vs casualty generation) — the balance backbone; medsim currently models the old HP system
- [ ] Window-length tuning rationale: what round pacing each value (5 vs 30 min) produces
- [ ] Resource economy: what each resource point feeds, printer inputs, part stock
- [ ] Medic kit loadout & resupply flow
- [ ] Wound type matrix for MVP: ordinary (dressing), deep (packing), fracture (splint / setting) × treatment, tier, tool, duration
- *Dropped 2026-12-24:* wound-picture difficulty score table — revive difficulty is emergent from wound, organ and blood state

## 6. Factions, roles & equipment (review 2026-12-24 — RATIFIED unless marked)

### 6.0 Factions
- **Tide** vs **Kiln** (working names). Fictional, deliberately not recognizable nationalities.
- **People, not soldiers (ruled 2026-12-29):** the base model must not look military. Armour, vests and similar gear are welcome, as separate things worn over ordinary clothes, and could become part of the inventory. My reading of the rest: Tide wears short waxed jackets with hoods, Kiln canvas coats with neck cloths, both with jeans, work boots and bare hands; the jacket's colour tells the sides apart. Vest, helmet and pack exist as models that fit anyone, but no item or rule uses them yet.
- **Symmetric for MVP:** same kit and rules, different looks. Asymmetry is deferred, not banned.

### 6.1 Roles (chosen on joining a round)
- **MVP roles:** Rifleman, Corpsman, Doctor, **Quartermaster**, **Squad Leader**.
- **Squad Leader** is the role that interacts with the operational layer (§3.1): strategic map, casualty/medevac status, supply state. *(Open: whether a team-wide command role is added above SLs later.)*
- **Role slots per team** (ruling 2026-12-27): one quartermaster per side, and squad leaders each with a set number of people under them. Built with starting values in `roles.json`: squads of 8 with one SL and one corpsman slot each, 2 doctors per side or one per 15 players if that is more, riflemen unlimited. Players are put in the first squad with room.
- **Interim quartermaster** (ruling 2026-12-27): when the real one is unconscious, without a body or brain, or inactive (2 minutes without input), or the side has none, anyone up can stand in at one of the side's machines. It ends when the real one is back.
- Medics are force multipliers but weak alone; killing medics is high-value target play.

### 6.2 Everything is an item
- **All equipment is a physical item:** weapons, magazines, medicine, tools, parts. Items live in the grid pack, can be dropped, picked up, looted and handed over. (Supersedes Salt Cut's per-weapon magazine counts and the "replenish reserves near home" shortcut.)
- **Weapons and ammunition as items** (rulings and built 2026-12-27):
  - Two weapon slots: one long gun, one sidearm. Spare guns take pack space.
  - Guns, magazines, bullet packs and loose bullets are items. A gun remembers its magazine and chambered round; a magazine keeps its own count and is refilled by hand, which takes time.
  - Two calibres to start with: pistol/SMG and rifle/MG. Guns of one calibre share bullets, not magazines.
  - In the inventory the exact number of rounds in a magazine is always shown. For the magazine in the gun, a long hold of R checks it.
  - One server rule moves every item (`UPackComponent::ServerTransfer`): pack, weapon slots, ground, coolers, unconscious bodies. Machines deliver through the same rule.
  - A reload takes the fullest magazine in the pack; the old one goes back with what is left in it. Unconscious soldiers of either side can be searched, conscious ones cannot.
  - *(Assistant's starting choices, not ruled: pack grid 6x5 instead of 6x4, each role's guns and magazines, 0.6 s per round by hand, prices. No role starts with the MG; it is bought.)*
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

## 9. Repo & process
```
/docs
  /design      PLANNING_FRAMEWORK.md (master), medical-system-v1.md (canonical medical spec),
               CM13_MEDICAL_RESEARCH.md (reference)
  /project     roadmap.md, adr/ (decision log), SALT_CUT.md (Godot alpha notes, frozen)
  /tech        ENGINE_DECISION.md (historical)
/game
  /godot       Godot Salt Cut alpha — frozen reference build (ADR-004)
  /unreal      UE 5.8.4 C++ project (U0 skeleton: game + medical-core modules, automation tests)
/tools/medsim  canonical content tables (data/*.json) + headless medical sim
```
- ADR for every irreversible decision (engine, netcode model, tick rate). Anti-scope changes are logged in §2.
- Design changes are patched in place in the canonical doc; superseded rules are marked, not silently deleted.

## 10. Milestones — Unreal (PROPOSED, not ratified; entry/exit criteria to be agreed)
- **U0 — Toolchain & skeleton:** Visual Studio, UE 5.8.4 C++ project, medical core as a pure C++ module, content tables importing, Godot test assertions ported to UE automation tests. *Exit:* core tests pass headless; Play-as-Client (in-editor dedicated server) boots.
- **U1 — FPS floor + replicated casualty:** RO2/RS2 movement, one weapon with server-authoritative hits and lag compensation, anatomical hit volumes incl. organs, confirmed-hit/suppression feedback. *Exit:* two clients shoot each other; wounds replicate; feel matches or beats Salt Cut.
- **U2 — Medical loop parity:** wound classes, field care, scanner, grid pack, everything-is-an-item, drag, defib, transfusion, medicines with CM metabolism (chemistry deferred), main-base theatre, brain removal/storage/re-bodying. *Exit:* Salt Cut's evac → surgery → return loop playable in UE.
- **U3 — Operational layer:** resource points, shared point pool, supply machine, organ printer, body machine, SL map, player-controlled defensive structures, mid-round join, inert disconnect + rejoin. *Exit:* a full round ends by base capture or force collapse, no time cap.
- **U4 — Scale:** source-built engine, standalone dedicated server, up to 60 per side, players only, SteamOS client (native Linux preferred, Proton fallback). *Exit:* a ~2h session on a dedicated server. Steps: `docs/design/U4_PLAN.md`.
- **U5 — Playtest with strangers** → feedback loop.

## 11. Risk register (refreshed 2026-12-24)
1. **Treatment input churn in first person** → per-procedure durations are data; playtests flag churn; cut interaction steps, never consequence depth.
2. **Replication volume at up to 60 per side** (120 players on one server). **Measured 2026-12-27** (`docs/tech/LOAD_TEST.md`): the server holds 40 players at 55-60 updates a second, drops to 28 at 60 players and 11 at 120. The time goes into sending every soldier to every player, not into bandwidth or game rules. **Solved the same day by switching to Iris**, Unreal's newer replication system: 56 updates a second at 60 players and 34 at 120. Near and aimed-at soldiers are sent every update, distant ones a few times a second (ruling 2026-12-27) (per-wound, organ and chemical state; items everywhere) → medical core is server-only; replicate only what is observable (scanner data on demand); set a per-player bandwidth budget in U1.
3. **Long waits while unconscious or in storage** → spectating brains get cameras and defensive structures; measure downtime per player per round.
4. **No-time-cap deadlock, or early collapse** → resource-fed point pool forces action; track round-length distribution in playtests.
5. **Too few players for a round** (no bots, ruling 2026-12-27) → rules and map must work from 10 per side; watch it in playtests.
6. **UE weight for a solo dev** (compile times, toolchain) → medical core unit-testable without the editor; launcher engine until U4.
7. **Scope creep** → §2 is law.

## 12. Immediate next actions
1. ~~Install Visual Studio 2022.~~ Done.
2. ~~Create the UE 5.8.4 C++ project in `game/unreal`.~~ Done.
3. ~~Medical core module + port the physiology test assertions.~~ Done: blood, wounds, OXY, toxin, organs, revival. Pain, fractures and splints added in U2. Medicines and organ surgery too.
4. U1: movement, four greybox weapons, anatomical hits, lag compensation and wound replication run on a training range. Accepted by the designer "for now" (2026-12-26). Still open: SteamOS run, packaged build.
5. U2 (in progress), slice 1 done: grid pack and dropped items, medical menu with three reading layers, timed and interruptible care, bone and artery hit volumes, fractures and splints, pain tiers, live table reload, CPR/defib/transfusion, drag and carry. Slice 2 done: painkillers, anaesthetic, antitoxin, overdoses, operating table, organ repair. Slice 3 done: organ removal, transplants, decay, organ cooler. Slice 4 done: severed limbs, stumps, limb removal and attachment. Slice 5 done: brains taken out, stored, repaired and put into a body, with their player spectating. The body machine moved to U3 (ruling 2026-12-27). Slice 6 done: while unconscious or under anaesthetic, click to watch any conscious soldier from outside; your own view returns on waking. Designer accepted U2 (2026-12-27). Stretchers moved to late U3. U3 build order (agreed 2026-12-27): (1) teams, bases and a round that ends (built 2026-12-27: map `Front`, rules in `tools/medsim/data/round.json`; the clock runs back when attackers leave; roles change only at the own base; spectating is own side only), (2) resource points and point pool (built 2026-12-27 on the 1 km `Front`; each weapon has its own range; since 2026-12-28 bullets have travel time and drop: what the shooter sees hit is what hits, and blood waits for the server), (3) supply machine, body machine, organ printer (built 2026-12-27), (4) turrets and cameras manned by downed players and stored brains, (5) SL map, mid-round join, rejoin after disconnect (4 and 5 built 2026-12-27). Stretchers postponed, no date (designer, 2026-12-27). U3 has not been played by hand yet.
6. Draft the wound type matrix (§5.5).
7. ~~Merge reviewed docs to `main`.~~ Done.
