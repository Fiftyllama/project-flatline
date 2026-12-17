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
- Restoration (IV / transfusion) exists in principle — treat as a supply-item mechanic, not a rule.

## 2. Organs (the v1 organ set: liver, heart, brain, lungs, eyes, ears)
General rules:
- Organ damage is tracked per organ with graded severity.
- **Critical damage destroys an organ's function.** Function can be lost without the organ
  being "gone" — and the door stays open for surgical repair of destroyed organs, including
  the brain (see §2.5 — this is why brain death is special-cased, not impossible-by-rule).
- Organ damage sources: TBD (open question OQ-2) — default proposal: penetrating/extreme
  torso and head trauma rolls organ damage; explosions for eyes/ears.

### 2.1 Lungs
- **Damaged:** cause oxygen damage (impaired gas exchange).
- **Destroyed:** oxygen damage at a rate that is *effectively untreatable with medicine* —
  medicine still works mechanically, but the oxy damage accrues faster than any but the most
  optimal treatment can counter. Design intent: a destroyed lung is a dying patient you can
  only slow down; the fix is surgical/structural (one good lung can suffice? — OQ-2b: does one
  destroyed lung while the other is intact just halve capacity rather than doom the player?).

### 2.2 Liver
- **Healthy:** passively filters toxin damage at a low rate (the body's own detox).
- **Damaged:** filtering stops (no passive tox removal).
- **Destroyed:** actively CAUSES toxin damage (failing organ poisons the body).
- Design note: this makes the liver the silent killer — tox accumulates invisibly and the
  patient degrades without obvious trauma. Scanner-relevant.

### 2.3 Heart
- Listed in the organ set; behavior NOT YET specified by designer (OQ-1).
- Working assumption from CM lineage for discussion: damaged heart → impaired circulation
  (accelerated oxy damage, reduced treatment effectiveness); destroyed → cardiac arrest
  (the defib's target state — and defib itself should damage the heart, making careless
  revival create more work, per CM's heartbreak loop).

### 2.4 Eyes & Ears
- Damage graded; effects on the corresponding channel:
  - **Eyes → vision** (graded: blur → tunnel → blind)
  - **Ears → sound** (graded: muffle → tinnitus → deaf)
- Sources presumably flash/explosive/concussive (OQ-2).

### 2.5 Brain — THE special case
- **Damaged:** interaction impairment — delayed inputs, mirrored view, other cognition-warping
  effects. (These are gameplay-feel effects, deliberately adversarial to the player's control.)
- **Destroyed: equals death.** Moreover, the brain is what the player's login session is
  bound to: destroyed brain = the one state that should be treated as TRUE death — no
  revival window, no recovery — even though the system keeps the door open for brain repair
  as a future possibility (OQ-3: confirm brain destruction is the single non-revivable state
  at v1, i.e. "lost cause" alongside decapitation-style total destruction).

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
- **OQ-1:** Heart behavior — damaged/destroyed rules? (Proposal in §2.3.)
- **OQ-2:** What damages organs — is it brute-cascade rolls from severe hits, penetrating
  weapons only, explosion-driven? And eyes/ears sources?
- **OQ-2b:** One lung destroyed, other intact = survivable at half capacity, or doomed?
- **OQ-3:** Confirm: destroyed brain is the ONLY non-revivable "true death" at v1?
- **OQ-4:** Blood restoration: IV/transfusion in v1 scope, or deferred?
