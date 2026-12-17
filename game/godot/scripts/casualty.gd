extends StaticBody3D
## Casualty body — hitboxes + visuals over the shared Physiology core (ADR-002).
## All rules live in $Physiology (physiology.gd); this node is adapter-side.

signal hit_feedback(text: String)
signal state_changed(old_state: int, new_state: int)

var ph: Node  # $Physiology — assigned in _ready (tests may set directly)
var anim: AnimationPlayer
var blood_pool: CSGCylinder3D

func _ready() -> void:
	if ph == null:
		ph = get_node_or_null("Physiology")
	ph.hit_feedback.connect(func(t): hit_feedback.emit(t))
	ph.state_changed.connect(func(o, n): state_changed.emit(o, n))
	_setup_visuals()

func _process(_delta: float) -> void:
	_update_blood_pool()

func take_hit(region: String, damage: float, type: String = "brute", organ: String = "") -> void:
	ph.take_hit(region, damage, type, organ)
	_update_blood_pool()

func apply_organ_damage(organ: String, damage: float) -> void:
	ph.apply_organ_damage(organ, damage)

func revive() -> bool:
	var ok: bool = ph.revive()
	_update_blood_pool()
	return ok

func transfuse(bag: String, ml: float) -> void:
	ph.transfuse(bag, ml)

func status() -> String:
	var s: Dictionary = ph.summary()
	var dmg := "dmg[wounds=%d tox=%d oxy=%d]" % [s.wounds, int(s.tox), int(s.oxy)]
	match s.state:
		"CONSCIOUS": return "CONSCIOUS  blood=%d (%s) %s" % [s.blood_ml, s.blood_type, dmg]
		"DOWNED": return "DOWNED     blood=%d window=%.1f min %s" % [s.blood_ml, s.window_min, dmg]
		_: return "DEAD       blood=%d%s %s" % [s.blood_ml, " TRUE DEATH (brain)" if s.truly_dead else "", dmg]

func current_anim() -> String:
	return anim.current_animation if anim else ""

# ---- visuals ----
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
	ph.state_changed.connect(_on_state_changed)
	blood_pool = CSGCylinder3D.new()
	blood_pool.radius = 0.01
	blood_pool.height = 0.02
	blood_pool.position = Vector3(0, 0.011, 0)
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.45, 0.05, 0.05)
	blood_pool.material = mat
	add_child(blood_pool)

func _on_state_changed(_old: int, new_state: int) -> void:
	if anim == null:
		return
	match new_state:
		0:  # CONSCIOUS
			if anim.current_animation in ["Lie_Idle", "Lie_Down", "Death_A_Pose"]:
				anim.play("Lie_StandUp")
				anim.queue("Idle")
			elif not anim.is_playing() and anim.current_animation != "Idle":
				anim.play("Idle")
		1:  # DOWNED
			anim.play("Lie_Down")
			anim.queue("Lie_Idle")
		2:  # DEAD
			anim.play("Death_A")
			anim.queue("Death_A_Pose")

func _update_blood_pool() -> void:
	if blood_pool == null:
		return
	var frac: float = (5000.0 - ph.blood_ml) / 5000.0
	blood_pool.radius = clampf(sqrt(maxf(frac, 0.0)) * 1.4, 0.01, 1.4)
	blood_pool.visible = ph.blood_ml < 4999.0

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
