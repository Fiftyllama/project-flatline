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
1. **One life; medicine is the respawn.** Going down starts a recovery problem, not a wait. No injury is inherently unfixable — permanent death is a reachability failure (care didn't reach you before the revival window expired), never a rule.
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
- MVP roles: Rifleman, Corpsman, Doctor (chosen on joining a round). More roles later (Squad-structure extras: engineer, officer, etc.)
- No authored single-player campaign. Bots exist for backfill and solo practice only.
- MVP content cap: 2 factions, 1 map, 4 weapons — but the map/force systems are built for more

**Gunplay**
- No weapons modeled on identifiable real firearms (fictional analogues only)
- No simulated weapon physics (rigid-body or physics-driven handling); feel comes from animation, sound and impacts

**Medicine & chemistry** (see medical-system-v1.md)
- No drug–drug interactions in v1 — architecture must keep the door open (declarative per-organ drug effects; combinations as a future lookup table)
- No pharmacy / chem crafting in v1 — fixed vendor roster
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
- *Open (proposal, not ruled):* the exact resource-point roster and what each feeds (e.g. cache → kit restock, aid station → forward treatment, FOB → forward rally/supply). Bots need resource-aware goals.

### 3.2 Long-round obligations
- **Reconnect/rejoin:** mid-round disconnects WILL happen in a long round. Persistent server-side body/state + rejoin token is a hard requirement, not a nice-to-have.
- **Dead-player experience (RESOLVED):** properly dead = spectate or leave. Honesty is the retention strategy. Dying "cheap" is the real retention killer — mitigated by the drawn-out death pipeline, not by entertainment for ghosts. Still design a decent free-cam/squad spectate.
- **Pacing valves:** lulls come from the front's elasticity and the resource map (§3.1).
- **Session-friendly structure:** allow "rotating reserve" so players can sub out at a base/backline without dying.

## 4. Win conditions (RATIFIED)
- **Take the enemy base**, or
- **Collapse the enemy force:** a side is eliminated when none of its members is conscious — everyone is unconscious, in arrest, or dead. Consciousness is the test, regardless of location (a conscious patient in the hospital still counts as effective).
- **No time cap, no territory count, no attrition tickets** — lives themselves are the counter. "People, not tickets."
- *Open edge case (flagged):* with no time cap, what breaks a genuine deadlock (both sides dug in, nobody pushes)? The resource map is the intended pressure — starved supply should force action — but this needs a playtest check.

## 5. The Medical System (the differentiator — design first)
Adopt the CM system near-verbatim in *structure*, adapted to real-time input. It's already well-tuned for the learn-it-in-layers curve we want: basics for everyone, intermediate for most, specialist depth for a few. With one life per round, this system is the respawn loop — permanent death should be rare and almost always a *team failure* (nobody stabilized, body not recovered, supplies gone).

### 5.0 Skill tiers (the CM ladder — define who can do what per action)
- **Tier 1 — everyone (first aid):** bandage, tourniquet, pain pills, basic diagnosis prompt, drag casualties
- **Tier 2 — medics (combat life support):** IVs, splints/braces, advanced meds, injectors, stabilizing criticals fast, field triage
- **Tier 3 — doctors (specialist role, backline):** surgery, organ/ fracture repair, complex revival, supply crafting/packing
- Slow treatment cast times + interruptibility = the medic's vulnerability gameplay. Tier gating creates the doctor "career" some players specialize in, and gives a strategic backline worth attacking/defending.

### 5.1 Wound model
- Body regions: head, torso, arms, legs (hitmask zones)
- Wound types: **bleeding** (drains HP over time → downed → dead), **fracture/immobilize** (limb disabled: leg = limp/slow, arm = can't aim two-handed), **burn** (from fictional energy weapons), **organs/torso crit** (later milestone)
- Severity tiers per wound: minor → moderate → critical → lethal-timer

### 5.2 The revival window (how "death" works with one life)
**No fatal blow is unfixable within its window.** Going down is the start of a countdown, not an end:
- **One revival window per death: a global gameplay variable, ~5–30 min from the moment you die to the moment you're unviable.** The window length is NOT derived from wounds — it's a fixed tuning dial for round pacing, the same for everyone.
- **The wound picture (totality of accumulated wounds, types, severity) sets how HARD the revive is**, not how long the window is: specialization tier required, treatment time, supply cost. Minor "death" (arrest from blood loss) → medic with IVs; catastrophic (burned to a crisp, massive trauma) → doctor + full surgical setup + 25 min of team time.
- **The window resets on successful revival — even if you cardiac arrest immediately after.** Each death is a fresh countdown at the full window length. The limit is throughput and supplies, not a rule.
- Edge case (flagged, unresolved): since the window never shortens, a doctor-adjacent squad could cycle one patient through many deaths — mitigation is that difficulty/supply cost accumulates per wound picture, so cycling burns rear-line throughput. Decide explicitly whether wound-picture severity persists (untreated wounds carry over between deaths) or partially clears on revive.
- **Revival is throughput-limited, not rule-limited.** One crispy Marine CAN come back after 25 minutes — a whole burnt squad CANNOT, because doctors, supplies, surgical space, and time don't scale. Mass-casualty events saturate the medical chain and that *is* the loss mechanism.
- Therefore death is a **triage queue**: the enemy creates casualties faster than your rear line can process them. Battle outcome = which medical system saturates first.
- Once the window closes, it's permanent: spectate or leave. That's the honest deal — "you have one life, but the medics can win it back."
- Design rule: deaths that feel cheap must be rare; a player who bleeds out permanently should almost always be able to point at a *reason* (body unrecovered, supplies out, medics overwhelmed, triaged out by the doctor).

### 5.3 Triage & treatment decisions (the CM depth)
- Anyone can do basic first aid (bandage stops bleed, slowly) — expensive consumable, limited
- Medic class does real treatment: trauma kit actions with cast times, interruptible
- **The core tension:** treat in place (vulnerable, revives fast) vs. drag/evac to cover (slow, safe). Self-aid vs. teammate priority.
- Pain system (light version): untreated critical wounds cause sway/vignette — treated pain fades
- Downed state: bleed-out timer instead of instant death; medics (and only medics) can stabilize to extend/rollback it

### 5.3b Chemistry & overdose — IN SCOPE, full depth (revised ruling)
Medicine is treated with the same seriousness as gunplay: real drugs, real doses, real consequences.
- **Full chem roster in the CM spirit:** per-damage-type healers, all-rounders, painkiller ladder, stabilizers, organ-symptom blockers, revive boosters (epinephrine analogues). Fictional names, real dosage logic.
- **Overdose is a genuine state:** each drug has a threshold; crossing it causes NEW problems (toxin-type damage, heart strain, hallucination-style effects, brain damage at extremes). Yoloing 4 painkiller injectors = you wake up poisoned, and your corpsman gets a scanner readout showing exactly what you did to yourself.
- **Consequences are social AND systemic:** dosage history is visible on the health scanner — the corpsman doesn't have to guess who abused injectors, the machine rats you out. Expect (and design for) the "you absolute muppet" culture that CM corpsmen already have.
- **Skill expression:** knowing what NOT to give (interactions, cumulative OD, giving the wrong heal-type) is the intermediate/ specialist tier skill, just like CM. OD treatment (our dialysis analogue) is doctor-tier work.
- **MVP boundary:** fixed vendor drug roster (no pharmacy crafting yet — that's a later milestone's depth layer, like CM's research/chem roles). Overdose, thresholds, and OD treatment are MVP.

### 5.4 Resource economy per round (throughput is the real resource)
- Medics/ doctors carry finite supplies; resupply points are map objectives — contested by design
- Surgical space, doctor attention, and time are the scarce strategic resources; supplies are the scarcity you fight over
- Design goal: mass-casualty events (one grenade/squad wipe attempt) must exceed a healthy rear line's throughput, but not exceed a well-stocked one

### 5.5 Design deliverables
- [ ] Wound type × severity matrix (effects, treatment, duration)
- [ ] Treatment action table (tool, cast time, effect, which tier can perform)
- [ ] Wound-picture difficulty score → revive requirements (minimum tier, treatment time, supply cost). Window length is a separate global tuning dial — keep the two tables independent.
- [ ] Window-length tuning rationale: what round-pacing behavior each value (5 vs. 30 min) produces
- [ ] Throughput model: patients/hour a full rear line can process vs. casualty generation rates per engagement type (this is the balance backbone)
- [ ] Bleed-out / stabilize / triage-ruleset diagram
- [ ] Medic kit loadout & resupply flow diagram

## 6. Factions & Classes
- Two fictional factions, invented names/aesthetics (e.g. "Levant Free Companies" vs "Meridian Security Directive" — placeholder). Deliberately NOT recognizable nationalities.
- Classes (MVP): Rifleman, Medic, Support (later: Engineer/Officer)
- Rock-paper: Medic is force multiplier but weak alone; killing medics is high-value target play

## 7. Visual direction — intentionally provisional
- Final style is undecided. Low-poly meshes, neutral blockouts and temporary colors are test assets, not production commitments. Keep factions and setting fictional.
- Keep dimensions and poses credible for judging eye height, stance clearance and interaction reach. Check that changing a mesh does not require changing gameplay rules.
- Spend art time only where a placeholder obscures a playtest result. Defer faction palettes, uniforms and finished materials.

## 8. Engine / Tech decision (DECIDE FIRST — gating item)
Decision matrix, pick by milestone needs:
- **Godot 4** — free, good 3D, lighter, smaller community for netcode answers
- **Unreal 5** — top-tier FPS netcode patterns & docs, heavier, Blueprint risk of spaghetti
- **Unity (v6+)** — most FPS/netcode tutorials & asset ecosystem, licensing friction
Criteria: server authority ease (dedicated server), rollback/replication quality for hit reg, team familiarity, deployment cost.
**Recommendation:** pick what the team already knows; if greenfield, evaluate UE5 vs Godot with a 1-week spike (post-planning).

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