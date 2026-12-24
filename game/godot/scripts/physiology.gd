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
var stamina := 100.0
var sprinting := false
var exhausted := false
var support_oxy_s := 0.0
var wounds: Array = []
var tourniquets := {}
var tq_damage := {}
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
func take_hit(region: String, damage: float, type: String = "brute", organ: String = "", profile: Dictionary = {}) -> void:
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
		var flow := float(phys.bleed_rate_per_damage_ml_min) * damage
		if type == "burn": flow *= float(phys.bleed_burn_factor)
		wounds.append({"region":region,"type":type,"tier":tier,"damage":damage,"flow":profile.get("flow",flow),"dressed":false,
			"packed":false,"needs_pack":profile.get("deep",type=="brute" and damage>=float(phys.packing_threshold))})
		_recount()
	if organ != "":
		var amount: float = profile.get("internal",damage)
		var stages := int(_organ_rule(organ,"profile_hits",0))
		if stages > 0 and profile.has("internal"):
			amount = float(_organ_rule(organ,"destroyed_at",80))/stages
		if profile.get("critical",false) and organ=="brain":amount=float(_organ_rule(organ,"destroyed_at",80))
		apply_organ_damage(organ, amount)
		if profile.get("critical",false) and organ=="heart":go_down("heart trauma")
	_evaluate_state()
	hit_feedback.emit("%s %d %s%s" % [region, int(damage), type,
		("-> %s" % organ) if organ != "" else ""])

## Systemic damage channel (tox/oxy sources, e.g. incompatible transfusion §1.1).
func apply_damage(damage: float, type: String) -> void:
	if state == State.DEAD or truly_dead:
		return
	if type == "tox":
		tox_total = clampf(tox_total+damage,0,400)
	elif type == "oxy":
		oxy_total = clampf(oxy_total+damage,0,phys.oxy_arrest)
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
func oxygen_band() -> int:
	if not vital_pair_active() or oxy_total >= phys.oxy_blackout: return 3
	if oxy_total >= phys.oxy_delirium: return 2
	if oxy_total >= phys.oxy_blur: return 1
	return 0

func lung_output(slot: String) -> float:
	if organ_destroyed.get(slot,false): return 0.0
	var nominal := float(phys.brain_oxy_s)
	return nominal * float(_organ_rule(slot,"damaged_output",.5)) if _organ_damaged(slot) else nominal

func oxygen_balance() -> float:
	var demand := float(phys.brain_oxy_s)
	if _organ_damaged("brain"): demand *= float(_organ_rule("brain","demand_multiplier",2))
	if not vital_pair_active(): return -demand
	if organ_destroyed.get("heart",false): return -float(_organ_rule("heart","oxy_rate_destroyed_per_min",1200))/60.0
	var supply := lung_output("lung_l") + lung_output("lung_r")
	var penalty := 0.0
	if _organ_damaged("heart"):
		supply = minf(demand,supply)
		penalty += float(_organ_rule("heart","oxy_rate_damaged_per_min",6))/60.0
	var loss := clampf(1.0 - blood_ml/float(phys.blood_volume_ml),0,1)
	var delivery := clampf(1.0 - loss/(1.0-float(phys.critical_blood_fraction)),0,1)
	return maxf(0,supply)*delivery + support_oxy_s - demand - penalty

func _respire(delta: float) -> void:
	var net := oxygen_balance()
	if sprinting:
		stamina = maxf(0,stamina-phys.stamina_cost_s*delta)
		if stamina <= 0: exhausted = true
	elif net > 0 and stamina < 100 and oxygen_band()<3:
		var cost := minf(net*.5*delta,(100-stamina)/float(phys.stamina_per_oxy))
		stamina = minf(100,stamina+cost*phys.stamina_per_oxy)
		net -= cost/delta
		if stamina >= 20: exhausted = false
	oxy_total = clampf(oxy_total - net*delta,0,phys.oxy_arrest)
	if blood_ml <= phys.blood_volume_ml*phys.critical_blood_fraction and net < 0:
		oxy_total = maxf(oxy_total,phys.oxy_blackout)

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
			totals[t] = minf(400,totals[t]+float(region_damage[region].get(t,0.0)))
	return totals

func combined_damage() -> float:
	var sum := 0.0
	for v in _type_totals().values():
		sum += float(v)
	return sum

func _evaluate_state() -> void:
	if vital_pair_active() and oxy_total >= float(phys.oxy_arrest):
		go_down("oxygen failure")

func _tick_tox(minutes: float) -> void:
	var before := tox_total
	tox_total = clampf(before + (_tox_rate_per_min() - _tox_filter_per_min()) * minutes,0,400)
	if before <= 0: return
	var rates: Dictionary = phys.tox_organ_rates
	for organ in rates:
		apply_organ_damage(organ, float(rates[organ]) * minutes * before / 100.0)

func tick(delta: float) -> void:
	if state == State.DEAD or truly_dead:
		return
	for region in tourniquets:
		tourniquets[region] += delta
		var active := clampf(tourniquets[region] - phys.tourniquet_delay_s,0,delta)
		if active > 0:
			var parts: Dictionary = region_damage.get(region,{})
			var previous := float(parts.get("brute",0))
			parts.brute = maxf(previous,minf(400,previous+active*phys.tourniquet_damage_s))
			tq_damage[region] = tq_damage.get(region,0.0) + parts.brute - previous
			region_damage[region] = parts
	# §1: blood only drains over time
	blood_ml = maxf(0.0, blood_ml - bleed_rate_ml_min * delta / 60.0)
	if delta > 0: _respire(delta)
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
	oxy_total = phys.oxy_defib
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
	_recount()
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
	for collection in [organ_damage, organ_destroyed, region_damage, wounds, tourniquets, tq_damage]: collection.clear()
	blood_ml = phys.blood_volume_ml
	bleed_rate_ml_min = 0
	tox_total = 0
	oxy_total = 0
	window_remaining_s = 0
	treated = false
	stamina = 100
	exhausted = false
	sprinting = false
	support_oxy_s = 0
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

func _recount() -> void:
	bleed_rate_ml_min = 0
	if state == State.DEAD: return
	for wound in wounds:
		if wound.dressed or tourniquets.has(wound.region): continue
		bleed_rate_ml_min += wound.flow * (phys.packed_flow_fraction if wound.packed else 1.0)
	if state == State.DOWNED: bleed_rate_ml_min *= phys.arrest_flow_fraction

func pack_wound(index: int) -> bool:
	if index < 0 or index >= wounds.size(): return false
	var item: Dictionary = wounds[index]
	if item.dressed or item.packed or not item.needs_pack: return false
	item.packed = true
	_recount()
	return true

func dress_wound(index: int) -> bool:
	if index < 0 or index >= wounds.size(): return false
	var item: Dictionary = wounds[index]
	if item.dressed or (item.needs_pack and not item.packed): return false
	item.dressed = true
	_recount()
	return true

func bandage(region: String = "") -> bool:
	var worst := -1
	for i in wounds.size():
		var wound: Dictionary = wounds[i]
		if wound.dressed or (wound.needs_pack and not wound.packed): continue
		if region != "" and wound.region != region: continue
		if worst < 0 or wound.flow > wounds[worst].flow: worst = i
	return dress_wound(worst)

func toggle_tourniquet(region: String) -> void:
	if region not in ["leg_l","leg_r","arm_l","arm_r"]: return
	if not tourniquets.erase(region): tourniquets[region] = 0.0
	_recount()

func lab_heal(kind: String) -> void:
	# Isolated repair does not implicitly revive, refill blood or remove other trauma.
	if kind in REGIONS or kind in ["burn","brute"]:
		for i in range(wounds.size()-1,-1,-1):
			if wounds[i].region == kind or wounds[i].type == kind: wounds.remove_at(i)
		if kind in REGIONS:
			region_damage.erase(kind)
			tourniquets.erase(kind)
			tq_damage.erase(kind)
		else:
			if kind == "brute": tq_damage.clear()
			for key in region_damage: region_damage[key].erase(kind)
		_recount()
	elif kind in ORGANS:
		organ_damage.erase(kind)
		organ_destroyed.erase(kind)
	elif kind == "tox": tox_total = 0
	elif kind == "oxy": oxy_total = 0
	elif kind == "blood": blood_ml = phys.blood_volume_ml
