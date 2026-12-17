extends Node
## Physiology — the complete medical state machine (medical-system-v1.md, fully ratified).
## This is the PoC "core": pure rules + state, no visuals, no scene dependency.
## Both the casualty body AND the player compose this node (ADR-002 in miniature).
## Canonical data: tools/medsim/data/*.json

signal hit_feedback(text: String)
signal state_changed(old_state: int, new_state: int)

enum State { CONSCIOUS, DOWNED, DEAD }

const REGIONS := ["head", "chest", "groin", "arm_l", "arm_r", "leg_l", "leg_r"]
const ORGANS := ["brain", "heart", "lung_l", "lung_r", "liver", "eyes", "ears"]
const DAMAGE_TYPES := ["brute", "burn", "tox", "oxy"]

# ---- core physiology state ----
var state: int = State.CONSCIOUS
var truly_dead: bool = false          # §2.5: destroyed brain; object NEVER deleted
var blood_type: String = "O-"
var blood_ml: float = 5000.0
var bleed_rate_ml_min: float = 0.0
var region_damage := {}               # region -> {type: float} (brute/burn per region)
var tox_total: float = 0.0
var oxy_total: float = 0.0
var wounds: Array = []
var organ_damage := {}                # organ -> float (0..100+)
var organ_destroyed := {}             # organ -> bool
var window_remaining_s: float = 0.0
var treated: bool = false
var arrest_cause := ""

func vital_pair_active() -> bool:
	return state == State.CONSCIOUS and not truly_dead

# ---- config (canonical tables) ----
var phys: Dictionary = {}
var wound_cfg: Dictionary = {}
var revive_cfg: Dictionary = {}
var organ_cfg: Dictionary = {}
var blood_cfg: Dictionary = {}

func _ready() -> void:
	var md := get_node_or_null("/root/MedicalData")
	if md:
		phys = md.physiology
		wound_cfg = md.wounds
		revive_cfg = md.revive_rules
		organ_cfg = md.organs
		blood_cfg = md.blood_types

func _process(delta: float) -> void:
	tick(delta)

# ============================================================
## §1 Blood: NEVER lost instantly; bleeds over time from carried damage.
func take_hit(region: String, damage: float, type: String = "brute", organ: String = "") -> void:
	# Physical damage persists after death. State evaluation still forbids revival.
	if not REGIONS.has(region):
		push_error("Physiology: unknown region '%s'" % region)
		return
	if DAMAGE_TYPES.has(type):
		var per: Dictionary = region_damage.get(region, {})
		per[type] = float(per.get(type, 0.0)) + damage
		region_damage[region] = per
	if type == "brute" or type == "burn":
		var tier := _tier_for_damage(damage)
		wounds.append({"region": region, "type": type, "tier": tier, "damage": damage})
		var burn_f := float(phys.get("bleed_burn_factor", 0.4))
		bleed_rate_ml_min += float(phys.get("bleed_rate_per_damage_ml_min", 2.5)) \
			* damage * (burn_f if type == "burn" else 1.0)
	if organ != "":
		apply_organ_damage(organ, damage)
	_evaluate_state()
	hit_feedback.emit("%s %d %s%s" % [region, int(damage), type,
		("-> %s" % organ) if organ != "" else ""])

## Systemic damage channel (tox/oxy sources, e.g. incompatible transfusion §1.1).
func apply_damage(damage: float, type: String) -> void:
	if state == State.DEAD or truly_dead:
		return
	if type == "tox":
		tox_total += damage
	elif type == "oxy":
		oxy_total += damage
	_evaluate_state()

## §2 Organs: transplant-shaped units — slot + state + typed effects from organs.json.
func apply_organ_damage(organ: String, damage: float) -> void:
	if not ORGANS.has(organ):
		push_error("Physiology: unknown organ '%s'" % organ)
		return
	organ_damage[organ] = clampf(float(organ_damage.get(organ, 0.0)) + damage, 0.0, 200.0)
	organ_destroyed[organ] = organ_destroyed.get(organ, false)
	var destroyed_at := float(_organ_rule(organ, "destroyed_at", 80.0))
	if not organ_destroyed.get(organ, false) and organ_damage[organ] >= destroyed_at:
		organ_destroyed[organ] = true
		_on_organ_destroyed(organ)

func _on_organ_destroyed(organ: String) -> void:
	match organ:
		"brain":
			truly_dead = true
			arrest_cause = "brain destroyed"
			window_remaining_s = 0
			_set_state(State.DEAD)
		"heart":
			go_down("heart destroyed")
		"liver":
			pass  # tox generation handled continuously in _tox_rate
	# transplant door: organ stays a valid, addressable unit — nothing is removed

func _organ_rule(organ: String, key: String, fallback) -> Variant:
	var spec: Dictionary = organ_cfg.get("organs", {}).get(
		"lungs" if organ.begins_with("lung_") else organ, {})
	return spec.get(key, fallback)

## Continuous organ-driven rates — all from tables, nothing hardcoded per-organ.
func _oxy_rate_per_min() -> float:
	var rate := 0.0
	if blood_ml <= float(phys.get("arrest_blood_ml", 2400.0)):
		var deficit := 1.0 - blood_ml / float(phys.arrest_blood_ml)
		rate += float(phys.oxy_rate_low_blood_per_min) * deficit
	if organ_destroyed.get("heart", false):
		rate += float(_organ_rule("heart", "oxy_rate_destroyed_per_min", 1200.0))
	elif _organ_damaged("heart"):
		rate += float(_organ_rule("heart", "oxy_rate_damaged_per_min", 6.0))
	# §2.1 lungs as a set: one damaged slot = modest; both destroyed = untreatable spiral
	var both_dead: bool = organ_destroyed.get("lung_l", false) and organ_destroyed.get("lung_r", false)
	if both_dead:
		rate += float(_organ_rule("lungs", "oxy_rate_set_destroyed_per_min", 45.0))
	else:
		var damaged_slots := 0
		for slot in ["lung_l", "lung_r"]:
			if _organ_damaged(slot) or organ_destroyed.get(slot, false):
				damaged_slots += 1
		rate += damaged_slots * float(_organ_rule("lungs", "oxy_rate_per_damaged_slot_per_min", 8.0))
	return rate

func _tox_rate_per_min() -> float:
	if organ_destroyed.get("liver", false):
		return float(_organ_rule("liver", "tox_rate_destroyed_per_min", 10.0))
	return 0.0

func _tox_filter_per_min() -> float:
	if _organ_damaged("liver") or organ_destroyed.get("liver",false):
		return 0.0
	return float(_organ_rule("liver", "tox_filter_per_min", 3.0))

func _organ_damaged(organ: String) -> bool:
	return organ_damage.get(organ, 0.0) >= float(_organ_rule(organ, "damaged_at", 40.0)) \
		and not organ_destroyed.get(organ, false)

# ============================================================
## Totals are for presentation, not a death predicate.
func _type_totals() -> Dictionary:
	var totals := {"brute": 0.0, "burn": 0.0, "tox": tox_total, "oxy": oxy_total}
	for region in region_damage:
		for t in ["brute", "burn"]:
			totals[t] += float(region_damage[region].get(t, 0.0))
	return totals

func combined_damage() -> float:
	var sum := 0.0
	for v in _type_totals().values():
		sum += float(v)
	return sum

func _evaluate_state() -> void:
	if vital_pair_active() and oxy_total >= float(phys.get("oxy_arrest",200.0)):
		go_down("oxygen failure")

func _tick_tox(minutes: float) -> void:
	var before := tox_total
	tox_total = maxf(0, before + (_tox_rate_per_min() - _tox_filter_per_min()) * minutes)
	if before <= 0: return
	var rates: Dictionary = phys.tox_organ_rates
	for organ in rates:
		apply_organ_damage(organ, float(rates[organ]) * minutes * before / 100.0)

func tick(delta: float) -> void:
	if state == State.DEAD or truly_dead:
		return
	# §1: blood only drains over time
	blood_ml = maxf(0.0, blood_ml - bleed_rate_ml_min * delta / 60.0)
	oxy_total += _oxy_rate_per_min() * delta / 60.0
	var was_arrested := state == State.DOWNED
	_tick_tox(delta / 60.0)
	if was_arrested and state == State.DOWNED:
		var factor := 1.0
		if treated:
			factor = float(revive_cfg.get("window_rules", {}).get("hold_factor_active_treatment", 0.25))
		window_remaining_s -= delta * factor
		if window_remaining_s <= 0.0:
			window_remaining_s = 0.0
			_set_state(State.DEAD)
	_evaluate_state()

func go_down(cause: String = "arrest") -> void:
	if state != State.CONSCIOUS:
		return
	var window_min := float(revive_cfg.get("window_rules", {}).get("length_min", 15.0))
	window_remaining_s = window_min * 60.0
	arrest_cause = cause
	_set_state(State.DOWNED)

## §4: revival is NEVER organ-gated; post-revive trajectory is. Defib damages the heart.
func revive() -> bool:
	if state != State.DOWNED or truly_dead:
		return false
	apply_organ_damage("heart", float(_organ_rule("heart", "defib_shock_damage", 12.0)))
	var window_min := float(revive_cfg.get("window_rules", {}).get("length_min", 15.0))
	window_remaining_s = window_min * 60.0
	arrest_cause = ""
	_set_state(State.CONSCIOUS)
	return true

## §1.1 IV/transfusion: compatible = restore; incompatible = tox.
func transfuse(bag_type: String, ml: float) -> void:
	if state == State.DEAD or truly_dead:
		return
	var compat: Array = blood_cfg.get("compatibility", {}).get(blood_type, [bag_type])
	blood_ml = minf(blood_ml + ml, float(phys.get("blood_volume_ml", 5000.0)))
	if not compat.has(bag_type):
		apply_damage(float(blood_cfg.get("incompatible_tox_per_100ml", 8.0)) * (ml / 100.0), "tox")

func window_remaining_min() -> float:
	return window_remaining_s / 60.0

func summary() -> Dictionary:
	return {
		"state": ["CONSCIOUS", "DOWNED", "DEAD"][state],
		"truly_dead": truly_dead,
		"blood_ml": blood_ml,
		"blood_type": blood_type,
		"bleed_rate": bleed_rate_ml_min,
		"wounds": wounds.size(),
		"tox": tox_total,
		"oxy": oxy_total,
		"window_min": window_remaining_min(),
	}

func _set_state(new_state: int) -> void:
	if state == new_state:
		return
	var old := state
	state = new_state
	state_changed.emit(old, new_state)

func _tier_for_damage(damage: float) -> String:
	var tiers: Dictionary = wound_cfg.get("wound_tiers", {})
	var best := "minor"
	for tier_name in tiers:
		var rng: Array = tiers[tier_name].get("damage_range", [0, 0])
		if damage >= float(rng[0]) and damage <= float(rng[1]):
			best = tier_name
	if damage > 70.0:
		best = "critical"
	return best

## Sandbox only; does not replace the brain or grant an in-round revive.
func reset_test_subject() -> void:
	for collection in [organ_damage, organ_destroyed, region_damage, wounds]: collection.clear()
	blood_ml = phys.blood_volume_ml
	bleed_rate_ml_min = 0
	tox_total = 0
	oxy_total = 0
	window_remaining_s = 0
	treated = false
	truly_dead = false
	arrest_cause = ""
	_set_state(State.CONSCIOUS)

func limb_load(region: String) -> float:
	var parts: Dictionary = region_damage.get(region, {})
	return clampf((float(parts.get("brute",0)) + float(parts.get("burn",0))) / float(phys.get("limb_failure",100)), 0, 1)

func crawl_only() -> bool:
	return limb_load("leg_l") >= 1 and limb_load("leg_r") >= 1

func arm_load() -> float:
	return (limb_load("arm_l") + limb_load("arm_r")) * .5
