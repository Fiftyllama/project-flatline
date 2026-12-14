# CM13 (CM-SS13) Medical System — Research Reference
> Sources: cm-ss13.com wiki — Guide to Medicine, Surgery, Doctor, Marines pages (retrieved Dec 2026)
> Purpose: reference material for porting the system's *structure* to a real-time FPS. Not verbatim copy specs.

## 1. Damage model (5 damage types)
| Type | Cause | Primary treatments |
|---|---|---|
| **Brute** | gunfire, melee, explosives | gauze, adv. trauma kit, Bicaridine, cryo |
| **Burn** | fire, acid, electricity, cold | ointment, adv. burn kit, Kelotane/Dermaline, cryo |
| **Toxin** | poison, overdose, blood loss | Dylovene, Tricordrazine, dialysis |
| **Oxygen (suffocation)** | blood loss, organ damage, dying | Dexalin/Dexalin+, Inaprovaline, CPR |
| **Genetic** | radiation | Ryetalyn, cryo |

Key insight: the four main types form a *cascade* — brute → bleeding → blood loss → oxygen damage → death. Treating the symptom (oxy) without the cause (bleed) is wasted work. This cascade is the teaching engine of the whole system.

## 2. Body & wound structures layered on damage
- **Body regions:** head (incl. eyes/brain), chest, groin, arms/hands, legs/feet. Damage is per-limb, not a global HP bar.
- **Conditions (rolled from extreme damage, not guaranteed):**
  - **Bleeding** — scales with wound severity; treated with gauze or adv. trauma kit
  - **Fractures** — brute over ~25 (limbs) / ~50 (head/chest/groin); splints only STOP effects (slowdown, drop chance, escalation), surgery repairs
  - **Internal bleeding** — from armor-piercing/extreme brute or moving on unsplinted fracture; surgery only
  - **Organ damage** (heart, lungs, liver, kidney, brain, eyes) — each organ has distinct cascading symptoms (heart → oxy damage + unrevivable at 30 dmg; lung → oxy death spiral; liver/kidney → toxin buildup). Peridaxon only stops symptoms, never heals; surgery is the only cure
  - **Eschar/severe burn** — burn wounds that chems alone cannot heal; needs burn kits/surgery
  - **Shrapnel/embedded objects** — ongoing damage, yank or surgically remove
  - **Missing limb / decapitation** — limb replacement surgery
- **Pain:** 7 tiers (none → paincrit), causes slowdown, blurry vision, stutters, knockdowns; suppressed by painkillers (Tramadol < Oxycodone), overdosing *increases* the effect. Pain is the universal "you're hurt" signal that drives self-aid and makes untreated wounds matter even when not lethal.

## 3. The death & revival pipeline (the part our design centers on)
1. **Hard crit** (>150 total damage): unconscious, oxy damage accumulates → death at 200 total.
2. **Death:** starts a **~5-minute defib window** (close to our 5–30 gameplay variable).
3. **Window management mechanics (all portable to FPS):**
   - **CPR** — any player, ~4s per pump, adds ~7s to the window; skill-gated speed (medics faster)
   - **Stasis bag** — halts blood loss, IB progression, and chem metabolism during transport (the "pause the timer" logistics item)
   - **Defibrillator** — 7s windup, skill-gated, limited charges; fails if total damage > 200, so you must *treat damage down first* (triage before revive!)
   - **Heart damage from defib itself** — each shock damages the heart; careless defib creates "heartbreak" (unrevivable until surgery). Beautiful self-balancing loop
   - **Revived → die again → window resets** (confirmed: "If someone is brought back with a defib then die immediately afterwards, their death timer is reset")
   - **DNR:** dead players can opt out; medics see it via HUD icon
   - **Lost causes:** decapitation, chestburst, braindead — irrecoverable states (for us: the rare "truly dead instantly" cases)
4. **Pre-revive checklist loop:** scan → apply trauma/burn kits to get under 200 → epinephrine boost → defib → stabilize. This is a genuine multi-minute *procedure* with decisions, roles, and parallel actions (one marine CPRs while doctor tends wounds).

## 4. Skill/role ladder (who can do what)
- **Everyone:** basic first aid kit items (gauze, ointment, splints, basic autoinjectors "First-Aid"/"Pain-Stop"), CPR, dragging, yanking shrapnel. Effectiveness/speed of everything scales with medical skill.
- **Squad Hospital Corpsman (medic):** health analyzer, adv. trauma/burn kits, stronger injectors, blood bags, defib (skill-gated), splinting competence, medevac beacon.
- **Doctor (ship-side):** all surgery (level 1 & 2), chemistry, triage authority. CMO manages. Nurse supports + chemistry. Researcher unlocks AutoDoc upgrades.
- **Structure:** field (squad medic, quick fixes, stabilizing) vs. rear (doctor, definitive care, surgery) — the medevac/transport layer connects them.

## 5. Equipment & infrastructure (the logistics layer)
- **Diagnosis:** health analyzer (handheld scan), HealthMate HUD (see health bars + revivability icons at a glance + triage hologram tags), advanced body scanner (full internal report, ship-side), Cryo/sleeper/AutoDoc as ship-side throughput machines.
- **Transport:** drag → roller bed → medevac stretcher (airlift to dropship) → stasis bag combo. Transport time is the strategic cost.
- **Supplies:** vendors (NanoMed/WeyMed), requisitioned crates, chemistry-crafted meds; autoinjectors are refillable, not disposable.
- **Surgery needs a surface:** operating table > portable surgical bed > roller bed (quality tiers). Field surgery is possible but worse.

## 6. Surgery structure (why doctors specialize)
- Multi-step procedures with specific tool sequences: IMS (or scalpel→retractor→hemostat) → open ribcage if needed → fix organ with trauma kit/nanopaste → close ribcage → close incision (cautery/surgical line).
- Surgeries: bone repair, internal bleeding (Fix-O-Vein), organ repair, foreign object removal, eschar removal, limb replacement, brain damage, eye repair, amputation, head reattachment.
- Each step is seconds-long with a wrong-tool failure chance; procedures take real minutes and can be **combined** in one open-chest session (the doctor's optimization skill: fix IB + shrapnel + organs + bones in one pass).
- Anesthesia matters: lung damage prevents breathing anesthetic → use painkillers instead.
- Tools have "malpractice" substitutes (kitchen knife for scalpel, 75% success) — skill/kit improvisation.

## 7. Chemistry (optional layer for us)
- ~20 chemicals: healers per damage type (Bicaridine/Kelotane/Dylovene/Dexalin), all-rounder Tricordrazine, stabilizer Inaprovaline, painkillers, Peridaxon (organ symptom blocker), epinephrine (revive booster), OD thresholds per chem (OD causes new damage types — friendly fire via medicine).
- Custom mixing/crafting in pharmacy; emergency autoinjector = pre-mixed cocktail.
- Portable version for FPS: fixed autoinjector set, no crafting — or keep pharmacy as a doctor-side activity later.

## 8. Netcode-relevant state (what an FPS must replicate)
Per-player: per-limb damage (5 types × ~7 regions), bleed rate, blood volume, pain level, fracture flags + splint flags, organ damage vector, embedded objects, chem concentrations with metabolism ticks, death window timer, heart damage, DNR flag, consciousness state. Plus world items: supplies counts, machine states, body positions. This is a LOT of authoritative server state — engine/netcode decision must treat medical as a first-class replication problem, not an FPS-health-bar afterthought.
