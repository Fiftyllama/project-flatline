extends StaticBody3D
## Casualty — physiology v2 per docs/design/medical-system-v1.md (fully ratified spec).
## PoC reference implementation (adapter layer); rules move to the C++ core per ADR-002.
## Canonical data: tools/medsim/data/{physiology,organs,blood_types,revive_rules,wounds}.json
##
## Spec refs in comments: §1 blood over time (never instant loss), §2 organs as
## transplant-shaped units, §3 downed/dead thresholds, §4 revival never organ-gated,
## §5 tier gating, §6 CM drug roster (tables later), §7 pain (later).

signal hit_feedback(text: String)
signal state_changed(old_state: int, new_state: int)

enum State { CONSCIOUS, DOWNED, DEAD }

const REGIONS := ["head", "chest", "groin", "arm_l", "arm_r", "leg_l", "leg_r"]
const ORGANS := ["brain", "heart", "lung_l", "lung_r", "liver", "eyes", "ears"]
const DAMAGE_TYPES := ["brute", "burn", "tox", "oxy"]

# ---- core physiology state (all server-authoritative candidates) ----
var state: int = State.CONSCIOUS
var truly_dead: bool = false          # §2.5: destroyed brain; object NEVER deleted
var blood_type: String = "O-"
var blood_ml: float = 5000.0
var bleed_rate_ml_min: float = 0.0
var region_damage := {}              # region -> {type: float} (brute/burn per region)
var tox_total: float = 0.0           # global tox channel
var oxy_total: float = 0.0           # global oxy channel
var wounds: Array = []
var organ_damage := {}               # organ -> float (0..100+); destroyed = organ set logic
var organ_destroyed := {}            # organ -> bool
var window_remaining_s: float = 0.0
var treated: bool = false

# ---- config (canonical tables; defaults mirror the JSON) ----
var phys: Dictionary = {}
var wound_cfg: Dictionary = {}
var revive_cfg: Dictionary = {}
var organ_cfg: Dictionary = {}
var blood_cfg: Dictionary = {}

# ---- visuals ----
var anim: AnimationPlayer
var blood_pool: CSGCylinder3D

func _ready() -> void:
	_load_tables()
	blood_ml = float(phys.get("blood_volume_ml", 5000.0))
	_setup_visuals()

func _load_tables() -> void:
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
## §1 Blood: NEVER lost instantly on damage; bleeds over time from carried damage.
func take_hit(region: String, damage: float, type: String = "brute", organ: String = "") -> void:
	if state == State.DEAD or truly_dead:
		return
	if not REGIONS.has(region):
		push_error("Casualty: unknown region '%s'" % region)
		return
	# per-region brute/burn; tox/oxy are systemic channels applied via apply_damage()
	if DAMAGE_TYPES.has(type):
		var per: Dictionary = region_damage.get(region, {})
		per[type] = float(per.get(type, 0.0)) + damage
		region_damage[region] = per
	if type == "brute" or type == "burn":
		var tier := _tier_for_damage(damage)
		wounds.append({"region": region, "type": type, "tier": tier, "damage": damage})
		# ongoing bleed scales with wound severity; burns bleed less (§1: over time only)
		var burn_f := float(phys.get("bleed_burn_factor", 0.4))
		bleed_rate_ml_min += float(phys.get("bleed_rate_per_damage_ml_min", 2.5)) \
			* damage * 0.1 * (burn_f if type == "burn" else 1.0)
	# §2: penetrating damage reaching an organ hitbox damages that organ
	if organ != "":
		apply_organ_damage(organ, damage)
	_evaluate_state()
	var txt := "HIT %s: %d %s%s — %s" % [region, int(damage), type,
		(" -> %s" % organ) if organ != "" else "", _status_line()]
	hit_feedback.emit(txt)
	print("Casualty: ", txt)

## Systemic damage (tox/oxy sources, e.g. incompatible transfusion §1.1).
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
		push_error("Casualty: unknown organ '%s'" % organ)
		return
	organ_damage[organ] = clampf(float(organ_damage.get(organ, 0.0)) + damage, 0.0, 200.0)
	organ_destroyed[organ] = organ_destroyed.get(organ, false)
	var destroyed_at := float(_organ_rule(organ, "destroyed_at", 80.0))
	if not organ_destroyed.get(organ, false) and organ_damage[organ] >= destroyed_at:
		organ_destroyed[organ] = true
		_on_organ_destroyed(organ)
	var damaged_at := float(_organ_rule(organ, "damaged_at", 40.0))
	if organ_damage[organ] >= damaged_at:
		_on_organ_damaged(organ)
	print("Casualty: %s damage now %d%s" % [organ, int(organ_damage[organ]),
		" (DESTROYED)" if organ_destroyed.get(organ, false) else ""])

func _on_organ_destroyed(organ: String) -> void:
	match organ:
		"brain":
			# §2.5 RATIFIED: destroyed brain = TRUE death at v1; object never deleted.
			truly_dead = true
			_set_state(State.DEAD)
			print("Casualty: BRAIN DESTROYED — true death. Object retained (never deleted).")
		"heart":
			# §2.3: destroyed heart => arrest + oxy death in seconds; defib works but futile
			print("Casualty: HEART DESTROYED — circulation failure imminent.")
		"lung_l", "lung_r":
			print("Casualty: lung slot destroyed (%s)" % organ)
		"liver":
			# §2.2: destroyed liver actively CAUSES tox damage
			print("Casualty: LIVER DESTROYED — tox generation active.")
	# transplant door: organ stays a valid, addressable unit — nothing is removed

func _on_organ_damaged(organ: String) -> void:
	pass  # graded effect hooks resolved continuously in _oxy_rate/_tox_rate

func _organ_rule(organ: String, key: String, fallback) -> Variant:
	# lung slots (lung_l/lung_r) inherit the "lungs" set spec
	var spec: Dictionary = organ_cfg.get("organs", {}).get(
		"lungs" if organ.begins_with("lung_") else organ, {})
	return spec.get(key, fallback)

## Continuous organ-driven rates (all from tables; nothing hardcoded per-organ).
func _oxy_rate_per_min() -> float:
	var rate := 0.0
	# low blood feeds oxy (§1 cascade)
	if blood_ml <= float(phys.get("arrest_blood_ml", 2400.0)):
		rate += float(phys.get("oxy_rate_low_blood_per_min", 10.0))
	# heart (§2.3)
	if organ_destroyed.get("heart", false):
		rate += float(_organ_rule("heart", "oxy_rate_destroyed_per_min", 1200.0))
	elif _organ_damaged("heart"):
		rate += float(_organ_rule("heart", "oxy_rate_damaged_per_min", 6.0))
	# lungs (§2.1 — set: one damaged = half-rate, both destroyed = untreatable spiral)
	var lung_damage_max := _lung_set_worst()
	if lung_damage_max >= float(_lung_rule("destroyed_at", 80.0)) \
			and organ_destroyed.get("lung_l", false) and organ_destroyed.get("lung_r", false):
		rate += float(_lung_rule("oxy_rate_set_destroyed_per_min", 45.0))
	else:
		var damaged_slots := 0
		for slot in ["lung_l", "lung_r"]:
			if _organ_damaged(slot) or organ_destroyed.get(slot, false):
				damaged_slots += 1
		rate += damaged_slots * float(_lung_rule("oxy_rate_per_damaged_slot_per_min", 8.0))
	return rate

func _tox_rate_per_min() -> float:
	# §2.2 liver: healthy = passive filter; damaged = no filter; destroyed = tox generation
	if organ_destroyed.get("liver", false):
		return float(_organ_rule("liver", "tox_rate_destroyed_per_min", 10.0))
	return 0.0

func _tox_filter_per_min() -> float:
	if _organ_damaged("liver"):
		return 0.0  # damaged: filtering stops
	return float(_organ_rule("liver", "tox_filter_per_min", 3.0))

func _organ_damaged(organ: String) -> bool:
	return organ_damage.get(organ, 0.0) >= float(_organ_rule(organ, "damaged_at", 40.0)) \
		and not organ_destroyed.get(organ, false)

func _lung_set_worst() -> float:
	return maxf(float(organ_damage.get("lung_l", 0.0)), float(organ_damage.get("lung_r", 0.0)))

func _lung_rule(key: String, fallback) -> Variant:
	return organ_cfg.get("organs", {}).get("lungs", {}).get(key, fallback)

# ============================================================
## §3 Thresholds: downed ~200 single type / ~400 combined; death higher (CM-lineage).
func _type_totals() -> Dictionary:
	var totals := {"brute": 0.0, "burn": 0.0, "tox": tox_total, "oxy": oxy_total}
	for region in region_damage:
		for t in ["brute", "burn"]:
			totals[t] += float(region_damage[region].get(t, 0.0))
	return totals

func _combined_damage() -> float:
	var sum := 0.0
	for v in _type_totals().values():
		sum += float(v)
	return sum

func _evaluate_state() -> void:
	if truly_dead or state == State.DEAD:
		return
	var totals := _type_totals()
	var downed_single := float(phys.get("downed_single_type", 200.0))
	var downed_comb := float(phys.get("downed_combined", 400.0))
	var dead_single := float(phys.get("dead_single_type", 260.0))
	var dead_comb := float(phys.get("dead_combined", 480.0))
	var max_type := 0.0
	for v in totals.values():
		max_type = maxf(max_type, float(v))
	# death thresholds apply from any state
	if max_type >= dead_single or _combined_damage() >= dead_comb:
		_set_state(State.DEAD)
		return
	# downed: threshold damage OR blood-loss arrest (§3: both feed downed)
	if state == State.CONSCIOUS and (max_type >= downed_single \
			or _combined_damage() >= downed_comb \
			or blood_ml <= float(phys.get("arrest_blood_ml", 2400.0))):
		go_down()

func tick(delta: float) -> void:
	if state == State.DEAD or truly_dead:
		return
	# §1: blood only drains over time
	var before := blood_ml
	blood_ml = maxf(0.0, blood_ml - bleed_rate_ml_min * delta / 60.0)
	_update_blood_pool(before - blood_ml)
	# systemic channels
	oxy_total += _oxy_rate_per_min() * delta / 60.0
	tox_total = maxf(0.0, tox_total + (_tox_rate_per_min() - _tox_filter_per_min()) * delta / 60.0)
	# revival window (§4: unchanged mechanics)
	if state == State.DOWNED:
		var factor := 1.0
		if treated:
			factor = float(revive_cfg.get("window_rules", {}).get("hold_factor_active_treatment", 0.25))
		window_remaining_s -= delta * factor
		if window_remaining_s <= 0.0:
			window_remaining_s = 0.0
			_set_state(State.DEAD)
	_evaluate_state()

func go_down() -> void:
	if state != State.CONSCIOUS:
		return
	var window_min := float(revive_cfg.get("window_rules", {}).get("length_min", 15.0))
	window_remaining_s = window_min * 60.0
	_set_state(State.DOWNED)
	print("Casualty: DOWNED — window %.0f min, blood %d ml, brute %d oxy %d tox %d" % [
		window_min, blood_ml, int(_type_totals()["brute"]), int(oxy_total), int(tox_total)])

## §4 RATIFIED: revival is NEVER organ-gated — but post-revive trajectory is.
## §2.3: defib works on a destroyed heart; the oxy spiral re-kills in seconds.
func revive() -> bool:
	if state != State.DOWNED or truly_dead:
		return false
	# each shock damages the heart (CM heartbreak, ratified)
	apply_organ_damage("heart", float(_organ_rule("heart", "defib_shock_damage", 12.0)))
	var window_min := float(revive_cfg.get("window_rules", {}).get("length_min", 15.0))
	window_remaining_s = window_min * 60.0
	_set_state(State.CONSCIOUS)
	# organ state intentionally NOT inspected here: physics decides what happens next
	print("Casualty: REVIVED — window reset %.0f min; heart damage now %d%s" % [
		window_min, int(organ_damage.get("heart", 0.0)),
		" (DESTROYED — re-arrest imminent)" if organ_destroyed.get("heart", false) else ""])
	return true

## §1.1 IV/transfusion: compatible = blood restore; incompatible = tox damage.
func transfuse(bag_type: String, ml: float) -> void:
	if state == State.DEAD or truly_dead:
		return
	var compat: Array = blood_cfg.get("compatibility", {}).get(blood_type, [bag_type])
	blood_ml = minf(blood_ml + ml, float(phys.get("blood_volume_ml", 5000.0)))
	if not compat.has(bag_type):
		var tox := float(blood_cfg.get("incompatible_tox_per_100ml", 8.0)) * (ml / 100.0)
		apply_damage(tox, "tox")
		print("Casualty: INCOMPATIBLE TRANSFUSION %s -> %s patient: +%.0f tox" % [bag_type, blood_type, tox])
	else:
		print("Casualty: transfused %d ml of %s (compatible)" % [int(ml), bag_type])

func window_remaining_min() -> float:
	return window_remaining_s / 60.0

func status() -> String:
	return _status_line()

# ============================================================
# ---- visuals (adapter-side) ----
func _setup_visuals() -> void:
	var model := get_node_or_null("Model")
	if model == null:
		return
	var size := _model_height(model)
	if size.y > 0.05:
		model.scale = Vector3.ONE * (1.8 / size.y)
	anim = _find_anim(model)
	if anim:
		anim.play("Idle")
	blood_pool = CSGCylinder3D.new()
	blood_pool.radius = 0.01
	blood_pool.height = 0.02
	blood_pool.position = Vector3(0, 0.011, 0)
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.45, 0.05, 0.05)
	blood_pool.material = mat
	add_child(blood_pool)

func _model_height(model: Node) -> Vector3:
	var aabb := AABB()
	var first := true
	for node in _find_all(model, "MeshInstance3D"):
		if node.mesh == null:
			continue
		var box: AABB = node.global_transform * node.get_aabb()
		if first:
			aabb = box
			first = false
		else:
			aabb = aabb.merge(box)
	return aabb.size

func _find_all(node: Node, type: String, out: Array = []) -> Array:
	if node.is_class(type):
		out.append(node)
	for c in node.get_children():
		_find_all(c, type, out)
	return out

func _find_anim(node: Node) -> AnimationPlayer:
	if node is AnimationPlayer:
		return node
	for c in node.get_children():
		var r = _find_anim(c)
		if r:
			return r
	return null

func current_anim() -> String:
	return anim.current_animation if anim else ""

func _play_visual(state: int) -> void:
	if anim == null:
		return
	match state:
		State.DOWNED:
			anim.play("Lie_Down")
			anim.queue("Lie_Idle")
		State.DEAD:
			anim.play("Death_A")
			anim.queue("Death_A_Pose")
		State.CONSCIOUS:
			if anim.current_animation in ["Lie_Idle", "Lie_Down", "Death_A_Pose"]:
				anim.play("Lie_StandUp")
				anim.queue("Idle")
			elif not anim.is_playing() and anim.current_animation != "Idle":
				anim.play("Idle")

func _update_blood_pool(lost_ml: float) -> void:
	if blood_pool == null or lost_ml <= 0.0:
		return
	var frac := (5000.0 - blood_ml) / 5000.0
	blood_pool.radius = clampf(sqrt(frac) * 1.4, 0.01, 1.4)
	blood_pool.visible = blood_ml < 4999.0

# ============================================================
func _status_line() -> String:
	var t := _type_totals()
	var s := "blood=%d ml (%s) dmg[b=%d bu=%d tox=%d oxy=%d]" % [
		blood_ml, blood_type, int(t["brute"]), int(t["burn"]), int(tox_total), int(oxy_total)]
	match state:
		State.CONSCIOUS: return "CONSCIOUS  " + s + "  wounds=%d" % wounds.size()
		State.DOWNED: return "DOWNED     %s  window=%.1f min" % [s, window_remaining_min()]
		_: return "DEAD       " + s + ("  TRUE DEATH (brain)" if truly_dead else "")

func _set_state(new_state: int) -> void:
	if state == new_state:
		return
	var old := state
	state = new_state
	_play_visual(new_state)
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
