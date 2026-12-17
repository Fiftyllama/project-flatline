# Medical System v1 — Physiology First
> Source: designer design-dump (Aves Maximus), 2026-12-16. This document is canonical over any
> prior implementation reading. Physiology before wound-layer detail, per designer priority.
> Status: DRAFT — ratified sections marked; open questions at bottom are designer's call.

## 1. Blood & blood loss
- Blood volume is a per-player pool (~5000 ml reference, tunable).
- **Blood is NEVER lost instantly on damage.** All blood loss happens over time, driven by
  the damage a player carries (wounds cause ongoing bleeding; severity and count set the rate).
  *This supersedes the current implementation's "initial blood loss per hit" — that immediate-
  loss component must be removed in the next code pass.*
- Consequences of low blood: oxygen cascade (blood volume -> oxygen supply -> oxygen damage),
  leading to unconsciousness and arrest at thresholds.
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

### 2.1 Lungs (RATIFIED — treated as a SET for simplicity, not individually)
- **Set damaged (one of two):** causes oxygen damage at half the rate of full failure —
  survivable, degraded.
- **Set destroyed (both):** oxygen damage at a rate that is *effectively untreatable with
  medicine* — medicine still works mechanically, but the oxy damage accrues faster than any
  but the most optimal treatment can counter. Design intent: full lung destruction is a dying
  patient you can only slow down; the fix is surgical/structural.

### 2.2 Liver
- **Healthy:** passively filters toxin damage at a low rate (the body's own detox).
- **Damaged:** filtering stops (no passive tox removal).
- **Destroyed:** actively CAUSES toxin damage (failing organ poisons the body).
- Design note: this makes the liver the silent killer — tox accumulates invisibly and the
  patient degrades without obvious trauma. Scanner-relevant.

### 2.3 Heart (RATIFIED — proposal accepted)
- **Damaged:** impaired circulation → accelerated oxygen damage, reduced treatment effectiveness.
- **Destroyed:** cardiac arrest — the defib's target state. Defib shocks damage the heart
  (careless revival creates worse patients — CM's heartbreak loop, kept deliberately).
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
- **Destroyed: equals TRUE death at v1** — the only non-revivable state; the revival window does
  not apply (the player's session binds to the brain). **BUT the brain object/state is NEVER
  deleted:** a destroyed brain remains a fully persisted, addressable game object. This is a
  deliberate architectural ruling so "fixing a totally destroyed brain" can open later
  (exotic surgery, faction macguffin, whatever) without any engine work — the door is not just
  unlocked, it's un-bricked. No content is scheduled for it in v1; the ruling is that nothing
  in the system may foreclose it.

## 3. Wound layer
- Wounds WILL be modeled (per-region wounds exist already) but per designer priority the
  **physiology engine comes first**; wound-type depth is a later refinement pass on top of it.

## 4. Implementation order derived from this doc
1. Blood model correction (remove instant loss) — supersedes current code
2. Organ state vectors + per-organ effect hooks (uniform condition interface per Pillar 0)
3. Oxy/toxin damage channels with liver filtering loop
4. Perception effects (eyes/ears) — needs audio/visual hooks in adapter
5. Brain interaction-warp effects — adapter-side, core decides
6. Wound-layer refinement pass

## Open questions (designer's call — answers get folded in and ratified)
- ~~OQ-1: Heart~~ RATIFIED (§2.3) — proposal accepted; organ transplants required as future capability.
- ~~OQ-2: organ damage sources~~ RATIFIED (§2 preamble) — penetrating damage reaching organ hitboxes.
- ~~OQ-2b: single destroyed lung~~ RATIFIED (§2.1) — lungs are a set; one down = half capacity.
- **OQ-3: RATIFIED (§2.5)** — destroyed brain = the only true death at v1, but the brain object
  is never deleted; total-brain-destruction repair stays architecturally open for the future.
- ~~OQ-4: IV/transfusion~~ RATIFIED (§1.1) — in v1, simple A/B/AB/O ± types, incompatible = tox damage.
