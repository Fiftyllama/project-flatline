"""Wound-picture generation, damage-cascade rolls, difficulty scoring, treatment times.

Every number comes from the JSON tables; this module only implements the pipeline
structure (roll -> condition -> score -> requirement).
"""
import random


def _weighted(rng, weights):
    keys = list(weights.keys())
    return rng.choices(keys, weights=[weights[k] for k in keys], k=1)[0]


def build_casualty(p, sev_class, source_weights, rng, cfg):
    """Sample a wound picture for a casualty of `sev_class` and roll the damage cascade.

    Wounds ACCUMULATE on repeat casualties (untreated history carries over),
    which is the design's mitigation against cycling one patient through
    many deaths: difficulty rises each cycle.
    """
    wcfg = cfg["wounds"]
    rules = cfg["conditions"]["roll_rules"]
    phys = cfg["physiology"]
    p.severity_class = sev_class
    p.n_casualties += 1

    prof = wcfg["severity_classes"][sev_class]
    n = rng.randint(*prof["wound_count"])
    new_wounds = []
    for _ in range(n):
        wtype = _weighted(rng, source_weights)
        region = _weighted(rng, wcfg["regions"])
        tier = _weighted(rng, prof["tier_weights"])
        damage = rng.uniform(*wcfg["wound_tiers"][tier]["damage_range"])
        new_wounds.append({"type": wtype, "region": region, "tier": tier,
                           "damage": damage, "bleeding": False, "treated": False})
    p.wounds.extend(new_wounds)

    for w in new_wounds:
        if rng.random() < rules["bleeding_chance_by_wound_tier"][w["tier"]]:
            w["bleeding"] = True
            p.add_condition(rules["bleeding_condition_by_wound_tier"][w["tier"]])
        fr = rules["fracture"]
        if (w["type"] == "brute" and w["region"] in fr["regions"]
                and w["damage"] >= fr["min_brute_damage"]
                and rng.random() < fr["chance_per_eligible_wound"]):
            p.add_condition("fracture")
        if w["type"] == "brute" and w["tier"] == "critical":
            ib = rules["internal_bleeding"]
            if w["region"] in ib["regions"] and rng.random() < ib["chance_per_critical_brute"]:
                p.add_condition("internal_bleeding")
            od = rules["organ_damage"]
            if w["region"] in od["by_region"] and rng.random() < od["chance_per_critical_brute"]:
                p.add_condition(rng.choice(od["by_region"][w["region"]]))
        if (w["type"] == "burn" and w["tier"] == "critical"
                and rng.random() < rules["eschar"]["chance_per_critical_burn"]):
            p.add_condition("eschar")
        if w["type"] == "blast" and rng.random() < rules["shrapnel"]["chance_per_blast_wound"]:
            p.add_condition("shrapnel")

    # physiology: initial hemorrhage from the new wounds, ongoing bleed rate, pain
    loss = sum(w["damage"] for w in new_wounds) * phys["initial_blood_loss_per_damage_ml"]
    p.blood = max(50.0, p.blood - loss)
    p.bleed_rate = sum(w["damage"] for w in p.wounds if w["bleeding"]) * phys["bleed_rate_per_damage_ml_min"]
    p.pain_tier = compute_pain(p, cfg)

    # pre-existing self-medication (the scanner will rat them out later)
    sm = cfg["drugs"]["self_medication"]
    if sev_class in sm["chance_by_severity"] and rng.random() < sm["chance_by_severity"][sev_class]:
        p.dose_units[sm["drug"]] = p.dose_units.get(sm["drug"], 0) + rng.randint(*sm["extra_doses_range"])
    return p


def compute_pain(p, cfg):
    wcfg = cfg["wounds"]
    cdefs = cfg["conditions"]["conditions"]
    total = sum(wcfg["wound_tiers"][w["tier"]]["pain_weight"] for w in p.wounds)
    total += sum(cdefs[c]["pain_weight"] for c in p.conditions)
    return min(float(cfg["physiology"]["pain_max_tier"]), total)


def total_damage(p):
    return sum(w["damage"] for w in p.wounds)


def difficulty_score(p, cfg):
    """Wound-picture totality -> revive difficulty score (NOT window length)."""
    rw = cfg["revive_rules"]["score"]
    cdefs = cfg["conditions"]["conditions"]
    s = rw["damage_weight"] * total_damage(p) + rw["pain_weight"] * p.pain_tier
    for cid in p.conditions:
        s += cdefs[cid]["score_weight"]
    return s


def stabilize_time(p, cfg):
    t = cfg["treatments"]["stabilize"]
    wcfg = cfg["wounds"]
    d = t["base_time_min"]
    for w in p.wounds:
        if not w["treated"]:
            d += wcfg["wound_tiers"][w["tier"]]["stabilize_cost_min"]
    if "fracture" in p.conditions and not p.splinted:
        d += t["fracture_splint_add_min"]
    if "shrapnel" in p.conditions and not p.shrapnel_yanked:
        d += t["shrapnel_yank_add_min"]
    return d


def field_eligible(p, cfg):
    """Low-difficulty arrest: a T2 corpsman can defib at the frontline."""
    fr = cfg["revive_rules"]["field_revive"]
    cdefs = cfg["conditions"]["conditions"]
    if difficulty_score(p, cfg) >= fr["max_score"]:
        return False
    return all(cdefs[c]["field_treatable"] for c in p.conditions)


def needs_rear(p, cfg):
    cdefs = cfg["conditions"]["conditions"]
    return any(cdefs[c]["requires_rear"] for c in p.conditions)


def pending_procedures(p, cfg, alive):
    """Procedure ids a doctor must run for this patient (set = combined in one session)."""
    cdefs = cfg["conditions"]["conditions"]
    procs = set()
    for cid in p.conditions:
        c = cdefs[cid]
        proc = c.get("procedure")
        if not proc:
            continue
        if alive or c.get("blocks_revive"):
            procs.add(proc)
    return procs


def doctor_service_time(p, cfg, alive):
    surg = cfg["surgeries"]
    d = 0.0
    if not alive:
        d += surg["revive_base_time_min"]
    for pr in pending_procedures(p, cfg, alive):
        d += surg["procedures"][pr]["time_min"]
    return d


def stop_bleeding(p):
    for w in p.wounds:
        w["bleeding"] = False
        w["treated"] = True
    p.bleed_rate = 0.0
    for cid in list(p.conditions):
        if cid.startswith("bleeding_"):
            p.remove_condition(cid)


def cure_surgical(p, cfg):
    """Doctor-tier cure: remove every condition that has a surgical procedure."""
    cdefs = cfg["conditions"]["conditions"]
    for cid in list(p.conditions):
        if cdefs[cid].get("procedure"):
            p.remove_condition(cid)
    p.pain_tier = compute_pain(p, cfg)


def check_od(p, cfg, metrics=None):
    """Overdose: crossing a drug's threshold creates NEW problems (toxin damage)."""
    drugs = cfg["drugs"]
    for drug, units in p.dose_units.items():
        if units > drugs["drugs"][drug]["od_threshold"] and "toxin_od" not in p.conditions:
            p.add_condition("toxin_od")
            p.pain_tier = compute_pain(p, cfg)
            if metrics is not None:
                metrics.bump("od_events")


def administer_plan(p, cfg, metrics=None):
    """Corpsman administers the severity's drug plan; OD state may appear."""
    drugs = cfg["drugs"]
    plan = drugs["admin_plans_by_severity"].get(p.severity_class, [])
    for drug in plan:
        p.dose_units[drug] = p.dose_units.get(drug, 0) + 1
    check_od(p, cfg, metrics)
    return plan
