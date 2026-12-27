# Medical System v1 — Physiology First
> Source: designer design-dump (Aves Maximus), 2026-12-16. This document is canonical over any
> prior implementation reading. Physiology before wound-layer detail, per designer priority.
> Status: DRAFT — ratified sections marked; open questions at bottom are designer's call.

## 1. Blood & blood loss
- Blood volume is a per-player pool (~5000 ml reference, tunable).
- **Blood is NEVER lost instantly on damage.** All blood loss happens over time, driven by
  the damage a player carries (wounds cause ongoing bleeding; severity and count set the rate).
- Each hit creates a separate wound. Ordinary wounds accept a dressing; deep wounds require packing before dressing. Each action targets one wound and never restores blood or limb function. Arrest suppresses flow without erasing wounds. Revival restores the untreated portion. Provisional: 15% flow in arrest, zero on permanent death; packing leaves 25% until dressed. Fictional caliber family and round type select separate wound, flow, body and internal damage values in impact_profiles.json, not real ballistic data. Limb tourniquets suppress all current and subsequent wound flow on that limb. Removing one exposes undressed wounds. Configurable delayed local damage does not create recursive bleeding.
- Consequences of low blood: oxygen cascade (blood volume -> oxygen supply -> oxygen damage),
  leading to unconsciousness and arrest at thresholds.
- The gameplay care menu is separate from the unrestricted debug lab. Unaided inspection gives observable cues; better equipment unlocks measurements. Supplies are finite grid items. Multiplayer is parked for this iteration.
### 1.1 IV & blood types (RATIFIED — v1 scope)
- **IV/transfusion is in v1** as a treatment path for restoring blood volume.
- **Simple A/B/AB/O ± blood-type ruleset** (not ultra-complicated like real life):
  - Blood products carry a type; patients carry a type.
  - **Incompatible transfusion → toxin damage.** (No hemolytic simulation depth —
    just the wrong-type penalty, tuned as tox rate.)
  - Compatibility matrix to be authored as a small canonical table
    (can donate-to / can receive-from per type incl. O-neg universal donor, AB-universal
    receiver — exact matrix is a data-entry decision at implementation time).

## 2. Organs (the v1 organ set: liver, heart, brain, lungs, eyes, ears)
General rules:
- Organ damage is tracked per organ with graded severity.
- **Critical damage destroys an organ's function.** Function can be lost without the organ
  being "gone" — and the door stays open for surgical repair of destroyed organs, including
  the brain (see §2.5 — this is why brain death is special-cased, not impossible-by-rule).
- Organ damage sources (RATIFIED): **two channels**
  1. **Physical:** penetrating damage (knives, bullets, shrapnel-class) that physically
     reaches an organ's hitbox damages that organ. Architectural consequence: organs need
     real hitboxes INSIDE the body volumes — hitscan/penetration must pass through the outer
     body and register on internal organ volumes (layered hit detection).
  2. **Pharmacological:** overdose effects can damage organs, and some drugs may damage
     specific organs even within safe dosage. Additionally (OPEN DOOR, NOT V1): **drug-drug
     interactions** — drug A safe alone, drug B safe alone, combined → organ damage (specific
     or all organs). V1 will NOT implement interactions, but the chem/organ architecture must
     not preclude them: drug effects as declarative data keyed by organ, and combination rules
     as a future lookup table, not conditional spaghetti. (Pillar 0 ruling — "open for, not
     necessarily in V1".)
  Explosive/concussive sources for eyes/ears remain a likely later addition (tuning detail,
  not ratified).

### 2.1 Independent lungs (playtest ruling)
Each lung supplies one healthy brain's baseline demand. One registered organ hit halves its output, a second disables that lung. One remaining healthy lung exactly balances a healthy brain at full blood volume, with no stamina or OXY recovery surplus. The other lung is independent. A damaged but functioning brain consumes double its usual amount. See §2.5 for immediate loss of function. The liver fails on the fourth direct hit. Prior toxin damage still counts. These staged effects supersede ammo-specific internal values for these organs; they do not change surface wounds.

### 2.2 Liver
- **Healthy:** passively filters toxin damage at a low rate (the body's own detox).
- **Damaged:** filtering stops (no passive tox removal).
- **Destroyed:** actively CAUSES toxin damage (failing organ poisons the body).
- Design note: this makes the liver the silent killer — tox accumulates invisibly and the
  patient degrades without obvious trauma. Scanner-relevant.

### 2.3 Heart
- Next playtest target: most direct heart hits cause immediate arrest, not delayed delirium. The revival window still applies. Pistol exception under consideration: serious trauma on the first hit, arrest on a second. Keep arrest separate from permanent organ destruction.
- **Damaged:** impaired circulation → accelerated oxygen damage, reduced treatment effectiveness.
- **Destroyed:** cardiac arrest — the defib's target state. Defib shocks damage the heart
  (careless revival creates worse patients — CM's heartbreak loop, kept deliberately).
- **Defib on a destroyed heart (RATIFIED):** it IS defibable — the revive works — but it
  won't help: a non-functioning heart delivers oxygen damage fast enough to kill within
  seconds. You get them back, they arrest again almost immediately. Real fix is
  surgery/transplant. (Design intent: no hard rule blocks a revive; physics does.)
- **TRANSPLANTS (designer ruling):** the organ system must support organ transplants as a
  future capability. Architectural consequence: an organ is a swappable unit (slot + state +
  typed effects), never hardcoded physiology logic — swapping a liver is a data/state operation.
  Applies to all six organs; brain transplant stays technically possible per §2.5's open door,
  with all the session-binding questions that implies (parked, not solved).

### 2.4 Eyes & Ears
- Damage graded; effects on the corresponding channel:
  - **Eyes → vision** (graded: blur → tunnel → blind)
  - **Ears → sound** (graded: muffle → tinnitus → deaf)
- Damage sources for eyes/ears beyond penetrating hits (flash/explosive/concussive) remain
  a likely later addition — tuning detail, not ratified.

### 2.5 Brain — THE special case (RATIFIED)
- **Damaged:** interaction impairment — delayed inputs, mirrored view, other cognition-warping
  effects. (These are gameplay-feel effects, deliberately adversarial to the player's control.)
- **Strict anatomical hit detection (ratified):** a hit to the outer head that misses the brain can still cause a wound and bleeding, but does not itself cause brain trauma, arrest or instant death. A direct brain hit requires intersection with the brain volume. Apply the same rule to chest versus heart, for bot and human attacks alike. Next playtest target: most direct brain hits immediately destroy the brain (patient goes down, window starts); a pistol may cause trauma on the first hit and destruction on the second.
- **Destroyed: a vital failure like any other, NOT true death** (supersedes the earlier OQ-3 ruling, 2026-12-24). A destroyed brain stops heart and brain function and starts the revival window; it is repairable or replaceable through surgery (§10). **A defib cannot restart a patient whose brain is destroyed** — repair the brain first (ruling 2026-12-25). A destroyed heart still allows a revive (§2.3). No injury is inherently unfixable — permanent death is a *reachability* failure, never a rule.
- **The player's session binds to the brain.** The brain is a fully persisted, addressable object: it follows a removed head, a transplant or any future container. Where the brain goes, the player goes.

### 2.6 Bones and arteries (ruling 2026-12-26)
- **Bones are hit volumes like organs.** A bone breaks only from hits on the bone itself: two rifle hits (`organs.json` → `bone.breaks_at`). Flesh hits never break it. First set: one long bone per arm and leg. Skull, ribs and pelvis are not modelled yet.
- **Arteries are hit volumes too, in arms and legs only** (ruling 2026-12-26): inner upper arms and inner thighs. One hit opens one and makes a wound that **needs suturing** (corpsman or doctor). It bleeds far faster than an ordinary wound and anyone looking can see it. A dressing never holds. Packing slows it and a tourniquet stops it, so anyone can buy time until it is sutured.
- One bullet can hit flesh, an organ, a bone and an artery together, depending only on what it passes through.
- **Everything here is tunable:** values and volumes live in `tools/medsim/data` and reload live (F6 on the range).

## 3. Vital failure — replaces aggregate death thresholds
- Body damage causes bleeding over time and functional penalties, never direct death by total. Both legs disabled means crawl only. Arm damage slows handling. Two disabled arms prevent held-item use. **Limbs (ruling 2026-12-24):** body regions stay arm/leg (no separate hands or feet in MVP). Two-handed weapons fired with one functional arm suffer severe recoil and handling penalties (playtest-tuned); one-handed weapons and items work normally with one arm. Reloading with one arm takes longer. A missing leg has no stopgap — crawl until surgery replaces it; broken legs are handled with splints.
- The heart and brain function together. Oxygen failure or destruction of the heart stops both and starts the revival window (DOWNED). Brain destruction is a vital failure like heart failure (§2.5). Window expiry makes the BODY unviable, not the player: the brain can be removed, repaired and placed into a new body. Permanent death = the brain is unreachable (never recovered, lost).
- Low blood increases oxygen damage; lungs and liver feed the oxygen and toxin channels independently. Remaining toxin damages organs at different rates over time. No direct toxin-total kill.
- Brain demand X/s; healthy lungs supply 2X/s. Blood loss reduces delivery. At 60% loss, a deficit enforces blackout; enough external support can counter it. Surplus heals OXY and can refill a separate stamina pool. No refill on a deficit. Sprint drains stamina.
- Below 100 OXY: normal. 100–149: blur and slowed movement. 150–249: delirious, severe visual restriction, crouch/prone only. Provisional interpretation: 250–399 unconscious with circulation (no revival timer), 400 arrest. Damage channels display at most 400; wounds are retained independently.
- Successful defib sets OXY to 200. It does not restore blood, close wounds or repair organs. A destroyed heart can result in immediate deterioration after revival.
- Simulation rates and limb failure points are sandbox tuning, not medical guidance. See physiology.json and organs.json.

## 4. Revival rules (RATIFIED)
- **For a viable patient, non-brain organ damage does not block revival.** A destroyed organ doesn't block the
  defib — it just means the revived patient won't necessarily live long after (oxy spiral
  from dead lungs, seconds-long re-arrest from a destroyed heart, tox buildup from a dead
  liver). Revival is never organ-gated; the post-revive trajectory is organ-gated.
- Revival window mechanics per prior rulings (reset on revive, hold factor under treatment,
  global length dial) unchanged.

## 5. Treatment tier gating (RATIFIED)
| Tier | Capabilities |
|---|---|
| **Everyone** | bandage, tourniquet, drag, hands-on check (pulse/breathing), splints (slow to apply), autoinjectors |
| **Corpsman (Tier 2)** | defib, splints (fast to apply), using normal medicine (non-autoinjector drug use), IV & transfusion, BASIC (minor) surgery: embedded object / shrapnel removal, suturing, fracture setting, chest seal / decompression |
| **Doctor (Tier 3)** | everything a corpsman can do incl. IV & transfusion; ADVANCED surgery |
- Limb reattachment is surgery, not field medicine — doctor tier (ruling 2026-12-24). Corpsman minor surgery is the list above; everything involving organs, the brain, limbs, the printer or the body machine is doctor-tier advanced surgery.
- Durations are per procedure and playtest-tuned; surgery is generally longer than front-line medicine.
- **Splints (revised 2026-12-24):** the same splint has the same effect whoever applies it — only the application time differs (everyone slow, corpsman fast). A splint reduces fracture pain and prevents further damage from moving on the broken bone. Fixing the fracture itself is corpsman fracture setting or surgery. (Supersedes the earlier "untrained splint is ineffective" grading.)

## 6. Drug roster (RATIFIED)
- **Borrow whole-cloth from CM to start with.** Rename to fictional brands as an art pass
  later, but mechanics (drug list, effects, OD thresholds, organ effects) start as CM's.
- **Metabolism: CM's model** (ruling 2026-12-24). A chemical exists as an amount in the bloodstream that metabolises over time. Each drug has an overdose threshold and a separate critical-overdose threshold, each with its own effects. Supersedes Salt Cut's dose stacks.
- **Containers: CM's variance** (§10) — bottles, syringes drawn to a chosen dose, pill packs, autoinjectors, IV bags. Choosing the dose is the skill that makes overdose the player's fault.
- **Translating CM damage-type healers to this physiology** (ruling 2026-12-24):
  - Brute / burn healers (Bicaridine / Kelotane lineage) **repair body damage** on regions/limbs and **speed up healing of wounds**. They do **not** repair organs.
  - **Organ damage is treated, never fixed, by drugs** — Peridaxon-style symptom suppression only. Fixing an organ is surgery (§10).
  - Channel healers map directly: Dexalin lineage → OXY, Dylovene lineage → toxin, epinephrine lineage → revival support.
- **Chemistry is deferred; medicines are bought ready-made** (ruling 2026-12-26). They come from the supply machine for points (U3); until then from role kits and a free cabinet on the range. **Overdoses stay for now, to be revisited.**
- **First medicines in the game** (`drugs.json` → `medicines`): Pain-Stop (mild, anyone), Toradol-S (medium) and Oxikodon (strong) for corpsmen, Somnalin (anaesthetic, doctor), Dyloven (antitoxin, corpsman), Deksalin (oxygen, corpsman). Only the strongest painkiller counts. Overdose limits follow CM; rates are playtest values. An overdose poisons, a critical one also stops the breathing.
- **Deksalin treats OXY directly, for a while** (ruling 2026-12-27). It heals OXY as long as it is in the blood, even without working lungs, and cures no cause. It needs a pulse and cannot lift a blood-loss blackout. *(Starting values: 12 OXY/s for a minute per dose; a third dose in quick succession is an overdose and poisons.)*
- **Dyloven purges every other chemical in the blood**, medicine or not, besides clearing toxin (ruling 2026-12-27). Painkillers, anaesthetic and Deksalin go too, so a patient can wake up or feel surgery. *(Starting value: 30 units a minute of each, about 50 per dose.)*
- No pharmacy mixing in v1 (deferred; anti-scope). Drawing doses from bottles is not crafting.
- Canonical drug table: to be transcribed from CM when chemistry is scheduled; no research pass scheduled now.

## 7. Pain system (IN SCOPE — designer ruling 2026-12-24)
- Pain mechanics are in. CM's model as the base: graded pain tiers with slowdown/vision effects, painkiller ladder with OD.
- **Screen vignette comes mainly from pain**, not from damage in general.
- **Bleeding out blacks you out slowly** — a gradual fade driven by blood loss/OXY, distinct from the pain vignette, so the player can tell "I'm hurting" from "I'm fading".
- Splints reduce fracture pain (§5).
- **Pain is graded, not added up** (ruling 2026-12-27): the worst single source counts in full, all others together only in part (`pain.json` → `other_share`, 30%). Pain per wound was raised to match (one rifle hit: 29, mild; three: 46, moderate).
- **Treated wounds keep hurting** (rulings 2026-12-27): 70% of the wound's pain right after dressing or suturing, fading over 10 minutes to 40%. It never goes below that by itself. **Only surgery removes it:** a doctor repairs the wound on the table (10 s, one suture), which removes its damage too. Damage without a wound (a damaged limb put back on, a tourniquet left too long) hurts at the 40% level and is repaired the same way.
- **Effects** (ruling 2026-12-24): pain vignette, slower movement, aim shake, slower handling, forced crouch at high pain, collapse at paincrit — scaled by tier.
- **Tiers:** CM reference (pain as % of max): none · mild (20) · discomforting (30) · moderate (40) · distressing (60) · severe/softcrit (75) · horrible/paincrit (85). In CM, toxin causes the most pain, burns second, oxygen damage none; overdosing a painkiller doubles its effect. **All 7 tiers adopted** (ruling 2026-12-24); players feel a gradient, not tier names. 
- **Pain and OXY never share a switch** (ruling 2026-12-24):
  - **Consciousness is decided only by OXY, blood, the brain and anaesthetic.** Pain never knocks you out and never feeds OXY (deliberate departure from CM). Paincrit is a **collapse**: awake, but unable to fight or move properly.
  - Painkillers therefore change how you feel and act, never whether you survive.
- **One visual language per source**, so the player can read what is wrong from *how* the screen is wrong:
  - pain → edge vignette that closes in and pulses
  - blood loss / OXY → slow whole-screen dim and desaturation, ending in blackout
  - delirium (OXY 150–249) → distortion / warping
  - eyes → blur → tunnel → blind
  - brain damage → control effects (input delay, mirroring), no visual layer
- **Stacking penalties: worst wins.** For each effect type (movement speed, handling speed, aim stability) the single worst source applies; sources do not add up. Hard limits stay absolute (delirium = crouch/prone only; disabled legs = crawl). First try — revisit after playtest.
- **Anaesthesia (ruling 2026-12-26, option B):** surgery is painless if the patient has a strong enough painkiller while awake, or is put fully under by a separate anaesthetic. Operating without either is possible: it hurts badly and each step can fail because the patient flinches. The risk falls with the relief given and is shown to the surgeon. Anaesthetic is the one drug that decides consciousness. Lung damage rules out gas anaesthetic — use other drugs.
- **Self-check:** opening the medical menu with no target examines yourself; the menu *is* the act of checking (yourself or someone else). Checking yourself tells you whether and where you're hit. *(Deferred: having to discover wounds rather than seeing them on a check.)*
- **Painkillers mask, they don't heal** (ruling 2026-12-24): a heavily medicated soldier can be shot several times and not "feel it" — no pain vignette, no pain slowdown — while bleeding, OXY and organ damage carry on underneath. The slow blood-loss blackout is then the only internal warning. Teammates can still see the bleeding (§11.2); the scanner shows the doses (Pillar 4).
- **Being hit is a cue, not a guarantee** (ruling 2026-12-24): a hit still produces its impact (thud, physical reaction), so a hit out of nowhere normally tells you something happened. But pain is the main "I'm hit" warning; with pain suppressed, in a loud, chaotic fight, a soldier can mistake the thud for something else. "I'm hit" is deliberately not 100% unambiguous. Pillar 4 is satisfied after the fact (bleeding, scanner, dose history), not by a guaranteed in-the-moment signal.

## 8. Wound layer (physiology built; wound-type depth is the next refinement pass)
- **Distinct wound classes are required** (ruling 2026-12-24) — revive difficulty emerges from the wound picture plus organ and blood state, so the wound classes carry that weight:
  - ordinary wounds — accept a dressing (exists)
  - deep wounds — need packing before dressing (exists)
  - suture-required wounds — bleed until sutured (corpsman minor surgery)
  - embedded objects / shrapnel — must be removed before the wound can close (corpsman minor surgery)
  - fractures — splint (anyone; corpsman faster) stops pain/further damage; corpsman setting or surgery fixes (§5)
  - **MVP = ordinary, deep, fracture** (ruling 2026-12-24) **plus arterial wounds that need suturing** (ruling 2026-12-26, §2.6). Deferred, not deleted: embedded objects/shrapnel, burns, chest wounds needing seal/decompression. Corpsman minor surgery in MVP is therefore fracture setting and suturing; extraction and chest seal arrive with their wound classes.
- **Moving people** (ruling 2026-12-26): anyone can be dragged or carried, conscious or not. Any action by a conscious person being moved ends it; looking around does not. The same rules apply to enemies. CPR is open to everyone.
- Each class is a data entry with its own treatment chain (Pillar 0), not special-case code.

## 9. Implementation order derived from this doc
1. Blood model correction (remove instant loss) — supersedes current code
2. Organ state vectors + per-organ effect hooks (uniform condition interface per Pillar 0)
3. Oxy/toxin damage channels with liver filtering loop
4. Perception effects (eyes/ears) — needs audio/visual hooks in adapter
5. Brain interaction-warp effects — adapter-side, core decides
6. Wound-layer refinement pass

## 10. Surgery: repair, removal, replacement (designer ruling 2026-12-24)
- **Brains, organs and body parts are repairable through surgery.**
- **Limbs, heads and organs are removable through surgery.**
- **Replacing an organ or limb is faster than repairing it.** Replacement costs a part; repair costs surgical time. That is the doctor's trade-off.
- **Body machine** (separate from the organ printer): produces new bodies ("puppets") for a recovered brain, and consumes resources. Placeholder name. A body takes 2 minutes to make (starting value, ruling 2026-12-27); resource cost is a deliverable. Built in U3 with the point pool.
- **First surgery in the game** (2026-12-26): doctor opens the head or chest on a table, repairs organs one by one with nanopaste, and closes. Destroyed organs take longer. An open incision bleeds. Several repairs share one incision. The organ printer and the body machine are not built yet.
- **Moving brains in the game** (2026-12-27): a doctor takes a brain out through an open head and puts it in the same way. The player leaves with their brain, spectates (their brain, or any conscious soldier) and wakes in whatever body it goes into; the body then still needs a defib. A brain decays and cools like any organ. Anyone can put brains into, or take them out of, base brain storage, which repairs 10 points a minute (`organs.json` → `brain_storage`; playtest value) and hands a brain back once it is below the impaired level: 4 to 6 minutes for a ruined one. A ruined brain cannot be put into a body. A brain is never deleted with the pack that holds it. Not yet built: manning turrets and cameras (U3), limiting views to your own team (no teams yet), rejoining after a disconnect. A doctor can also repair a ruined brain inside a head on the table (kept for now, ruling 2026-12-27; revisit after playtests, since it is much faster than storage).
- **Severed limbs in the game** (2026-12-27): a single explosion of 60 damage or more takes a limb off (`organs.json` → `limb`; playtest values); bullets never do. It leaves an arterial stump: pack or tourniquet to buy time, suture to close. The limb becomes an item that keeps the damage it had before, does not decay and does not fit a cooler. On the table a doctor attaches one from the pack or the ground in reach (15 s), which also closes the stump, or takes one off cleanly (10 s). Left and right are separate. A limb too damaged to use can be repaired wound by wound or replaced. No explosives exist yet; F7 on the range stands in for them.
- **Organs outside a body decay; a container keeps them fresh** (ruling 2026-12-26). In the game: a loose organ in a pack or on the ground takes damage on the normal organ scale (`organs.json` → `decay`: impaired after 5 minutes, destroyed after 10; playtest values). An organ cooler holds 4 and stops decay completely. A transplanted organ keeps the damage it had. **Brains decay too** (ruling 2026-12-26): a brain that decays too far is not permanently lost, but must be returned to base and repaired before it can be used. **An organ cooler keeps brains fresh too; at base the brain goes into brain storage, which slowly repairs it** (rulings 2026-12-27). Meanwhile its player can spectate and man things (turrets, cameras). **Severed limbs do not decay** (ruling 2026-12-26).
- **Transplants in the game** (2026-12-26): take out, then put in, through an open incision. Together 14 s against 20-30 s for a repair. Taking the heart stops the patient, and a defib does nothing until a heart is back in. 
- **Surgery needs a table.** MVP: an operating theatre at each main base; one table quality (no CM-style surface tiers). Movable/buildable surgery tables are deferred.
- **Organ printer:** available, and consumes resources to produce replacement parts — every organ except the brain.
- **The brain cannot be generated by any machine.** A new brain only enters the round when a player joins (framework §3.2); with no body available it waits in base storage. Brains can be repaired, removed, stored and transplanted, never printed. Resource type and print time are a design deliverable, not yet set; the printer should hook into the §3.1 supply economy.
- **Medicine and chems are physical items** (in the grid pack, droppable, stockable, lootable) — not abstract menu charges.
- Architectural consequence (Pillar 0, already ruled in §2.3): organs and limbs are swappable units (slot + state + typed effects); a removed part is a persisted object, not a deleted one.
- **Destroyed brains are repairable** (OQ-5). True death is not inherent to any injury. After window expiry the brain may need to be removed, repaired and placed into a new body ("puppet"). Permanent death = the brain is unreachable.
- **Donor harvesting is in** (OQ-6): parts removed from one body can be transplanted into another, alongside printed and stocked parts.
- **Dismemberment from damage** (OQ-7): limbs can be lost to large enough damage to the limb (e.g. explosions). Guns in the current version do NOT dismember.
- **Removed head with an intact brain is a viable patient** (OQ-8). Decapitation is not true death; the brain (and the player's session) persists in the head.
- **Drugs use CM's container variance** (OQ-9): bottles, syringes drawn to a chosen dose, pill packs, autoinjectors, IV bags. Dose is a player choice, which is what makes overdose a skill issue.

## 11. Medical states and readability (designer ruling 2026-12-24)
### 11.1 State ladder
1. **Healthy**
2. **Impaired** — OXY 100–149 or limb damage: blur, slowed movement; still fighting.
3. **Delirious** — OXY 150–249: severe visual restriction, crouch/prone only.
4. **Unconscious, circulating** — OXY 250–399 or blood-loss blackout: no revival window; breathing; combat-ineffective.
5. **Arrest (DOWNED)** — OXY 400, or heart/brain destroyed: revival window running.
6. **Unviable body** — window expired; the brain must be extracted.
7. **Brain only** — removed, in a severed head, or in storage: a spectating brain.
8. **Permanently lost** — brain unreachable.

### 11.2 Three layers of reading a body (Pillar 4)
- **By eye:** conscious or not (posture, movement), visible bleeding, bandages, splints, tourniquets, limb state, missing limbs.
- **By touch — hands-on check, everyone can do it:** pulse and breathing, slowly. This is what tells unconscious from arrest; "is he dead or just out?" is answered by getting to the body.
- **Scanner only:** organ state, blood volume, OXY, bloodstream doses, revival window remaining.

## 12. Presentation and animation (designer ruling 2026-12-24)
- **Going down — hybrid:** a short physics-blended fall that settles into a few authored lying poses (back, front, side). The server owns the body's position (bodies are gameplay objects: treated, dragged, operated on); limp/physics detail is client-side cosmetic. No free-ragdoll bodies.
- **Treatment animations by action type, not per item:** wrap (bandage, splint, tourniquet), inject, compressions (CPR), defib paddles, surgical tool work. First person shows your hands; third person shows a medic kneeling and working — readable to allies, and it marks the high-value target to the enemy.
- **Moving casualties:**
  - **Drag** — slow; the dragger can fire a one-handed weapon.
  - **Carry** (fireman's carry) — faster; hands full, no firing.
  - **Stretchers** — in. One downed patient, two carriers, decent movement speed. Designed to be loadable into vehicles if vehicles arrive (Pillar 0).
- **Visible wounded movement** (§11.2 "by eye" layer): limp, crawl, one-handed weapon hold, paincrit collapse pose, delirious stagger.

## Open questions (designer's call — answers get folded in and ratified)
- ~~OQ-1: Heart~~ RATIFIED (§2.3) — proposal accepted; organ transplants required as future capability.
- ~~OQ-2: organ damage sources~~ RATIFIED (§2 preamble) — penetrating damage reaching organ hitboxes.
- ~~OQ-2b: single destroyed lung~~ RATIFIED (§2.1) — independent output; one down = half total capacity.
- ~~OQ-3~~ SUPERSEDED 2026-12-24 by OQ-5 — destroyed brain is repairable; no true death by injury.
- ~~OQ-4: IV/transfusion~~ RATIFIED (§1.1) — in v1, simple A/B/AB/O ± types, incompatible = tox damage.

- ~~OQ-5~~ RATIFIED (§10): "Brains are fixable" — does that include a *destroyed* brain? If yes, true death narrows to window expiry (and possibly brain removal/loss).
- ~~OQ-6~~ RATIFIED (§10): Can removed organs/limbs/heads be transplanted into another patient (donor harvesting from the fallen), or are replacements only printed/stocked?
- ~~OQ-7~~ RATIFIED (§10): Can limbs be lost through damage (dismemberment), or only removed surgically?
- ~~OQ-8~~ RATIFIED (§10): Head removal: is a removed head with an intact brain a viable patient (brain preserved), or is decapitation true death?
- ~~OQ-9~~ RATIFIED (§10): Item form for drugs: CM-style containers (bottles, syringes drawn to a dose, pill packs, autoinjectors), or fixed-dose items only?
