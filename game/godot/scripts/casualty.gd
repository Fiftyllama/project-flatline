extends StaticBody3D
## Casualty — a shootable body with per-region hitboxes and the wound cascade.
## Phase 1: body-region hits + wound state. Phase 2 groundwork: blood/arrest/window.
## Adapter-layer note: this GDScript implementation is the PoC reference;
## per ADR-002 the rules move to game/core C++ once validated — tables stay canonical.

signal hit_feedback(text: String)
signal state_changed(old_state: int, new_state: int)

enum State { CONSCIOUS, DOWNED, DEAD }

const REGIONS := ["head", "chest", "groin", "arm_l", "arm_r", "leg_l", "leg_r"]

var state: int = State.CONSCIOUS
var blood_ml: float = 5000.0
var bleed_rate_ml_min: float = 0.0
var wounds: Array = []
var region_damage := {}
var window_remaining_s: float = 0.0
var treated: bool = false  # hands-on treatment: slows window decay (hold factor)

var phys: Dictionary = {}
var wound_cfg: Dictionary = {}
var revive_cfg: Dictionary = {}

var anim: AnimationPlayer
var blood_pool: CSGCylinder3D

func _ready() -> void:
	var md := get_node_or_null("/root/MedicalData")
	if md:
		phys = md.physiology
		wound_cfg = md.wounds
		revive_cfg = md.revive_rules
	blood_ml = float(phys.get("blood_volume_ml", 5000.0))
	_setup_visuals()

## Visual layer: animated body + blood pool. Adapter-side; rules live above.
func _setup_visuals() -> void:
	var model := get_node_or_null("Model")
	if model == null:
		return
	# fit the model to a 1.8m body height
	var size := _model_height(model)
	if size.y > 0.05:
		model.scale = Vector3.ONE * (1.8 / size.y)
	anim = _find_anim(model)
	if anim:
		anim.play("Idle")
	# blood pool: flat disc under the body, grows with cumulative blood loss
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

func _process(delta: float) -> void:
	tick(delta)

func tick(delta: float) -> void:
	if state == State.DEAD:
		return
	# bleeding drains blood volume (wounds -> bleed -> blood loss)
	var before := blood_ml
	blood_ml = maxf(0.0, blood_ml - bleed_rate_ml_min * delta / 60.0)
	_update_blood_pool(before - blood_ml)
	if state == State.DOWNED:
		var factor := 1.0
		if treated:
			factor = float(revive_cfg.get("window_rules", {}).get("hold_factor_active_treatment", 0.25))
		window_remaining_s -= delta * factor
		if window_remaining_s <= 0.0:
			window_remaining_s = 0.0
			_set_state(State.DEAD)
	# conscious casualties can bleed out into arrest too
	elif state == State.CONSCIOUS and blood_ml <= float(phys.get("arrest_blood_ml", 2400.0)):
		go_down()

## A hit landed on one of the 7 body regions.
func take_hit(region: String, damage: float, type: String = "brute") -> void:
	if state == State.DEAD:
		return
	if not REGIONS.has(region):
		push_error("Casualty: unknown region '%s'" % region)
		return
	var tier := _tier_for_damage(damage)
	wounds.append({"region": region, "type": type, "tier": tier, "damage": damage})
	region_damage[region] = float(region_damage.get(region, 0.0)) + damage
	# immediate loss on wounding + ongoing bleed from wound severity
	blood_ml -= float(phys.get("initial_blood_loss_per_damage_ml", 12.0)) * damage
	bleed_rate_ml_min += float(phys.get("bleed_rate_per_damage_ml_min", 2.5)) * damage * 0.1
	if state == State.CONSCIOUS and blood_ml <= float(phys.get("arrest_blood_ml", 2400.0)):
		go_down()
	var txt := "HIT %s: %d dmg [%s] — %s" % [region, int(damage), tier, _status_line()]
	hit_feedback.emit(txt)
	print("Casualty: ", txt)

func go_down() -> void:
	if state != State.CONSCIOUS:
		return
	var window_min := float(revive_cfg.get("window_rules", {}).get("length_min", 15.0))
	window_remaining_s = window_min * 60.0
	_set_state(State.DOWNED)
	print("Casualty: DOWNED — revival window %.0f min, blood %d ml" % [window_min, blood_ml])

func revive() -> void:
	if state != State.DOWNED:
		return
	# window resets fully on revive (design ruling); wounds PERSIST (wound picture carries over)
	var window_min := float(revive_cfg.get("window_rules", {}).get("length_min", 15.0))
	window_remaining_s = window_min * 60.0
	blood_ml = maxf(blood_ml, float(phys.get("arrest_blood_ml", 2400.0)) + 100.0)
	_set_state(State.CONSCIOUS)
	print("Casualty: REVIVED — window reset to %.0f min, blood %d ml" % [window_min, blood_ml])

func window_remaining_min() -> float:
	return window_remaining_s / 60.0

func status() -> String:
	return _status_line()

func _status_line() -> String:
	var s := "blood=%d ml" % blood_ml
	match state:
		State.CONSCIOUS: return "CONSCIOUS  " + s + "  wounds=%d" % wounds.size()
		State.DOWNED: return "DOWNED     %s  window=%.1f min  wounds=%d" % [s, window_remaining_min(), wounds.size()]
		_: return "DEAD       " + s

func _set_state(new_state: int) -> void:
	if state == new_state:
		return
	var old := state
	state = new_state
	_play_visual(new_state)
	state_changed.emit(old, new_state)

func _update_blood_pool(lost_ml: float) -> void:
	if blood_pool == null or lost_ml <= 0.0:
		return
	# pool area grows with cumulative loss: ~1.4m radius at full exsanguination
	var frac := (5000.0 - blood_ml) / 5000.0
	blood_pool.radius = clampf(sqrt(frac) * 1.4, 0.01, 1.4)
	blood_pool.visible = blood_ml < 4999.0

func _tier_for_damage(damage: float) -> String:
	var tiers: Dictionary = wound_cfg.get("wound_tiers", {})
	var best := "minor"
	for tier_name in tiers:
		var rng: Array = tiers[tier_name].get("damage_range", [0, 0])
		if damage >= float(rng[0]) and damage <= float(rng[1]):
			best = tier_name  # exact range match
	if damage > 70.0:
		best = "critical"
	return best
