extends StaticBody3D
## Casualty body — hitboxes + visuals over the shared Physiology core (ADR-002).
## All rules live in $Physiology (physiology.gd); this node is adapter-side.

signal hit_feedback(text: String)
signal state_changed(old_state: int, new_state: int)

var ph: Node  # $Physiology — assigned in _ready (tests may set directly)
var upright := {}
var fall: Tween
var surfaces := {}
var lying := false
var fallen := 0.0
var blood_pool: Decal

func _ready() -> void:
	if ph == null:
		ph = get_node_or_null("Physiology")
	ph.hit_feedback.connect(func(t): hit_feedback.emit(t))
	ph.state_changed.connect(func(o, n): state_changed.emit(o, n))
	_setup_visuals()

func _process(_delta: float) -> void:
	_update_blood_pool()
	_sync_pose()

func take_hit(region: String, damage: float, type: String = "brute", organ: String = "", profile: Dictionary = {}) -> void:
	ph.take_hit(region, damage, type, organ, profile)
	if surfaces.has(region):
		var mat: StandardMaterial3D = surfaces[region]
		mat.albedo_color = Color("ff6942")
		create_tween().tween_property(mat, "albedo_color", Color("ae665b"), 0.24)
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

func _block(parent: Node3D, dimensions: Vector3, offset: Vector3, tint: Color) -> StandardMaterial3D:
	var part := MeshInstance3D.new()
	part.name = "Shell" if offset == Vector3.ZERO else "Accent"
	var mesh := BoxMesh.new()
	mesh.size = dimensions
	part.mesh = mesh
	part.position = offset
	var mat := StandardMaterial3D.new()
	mat.albedo_color = tint
	part.material_override = mat
	parent.add_child(part)
	return mat

func _setup_visuals() -> void:
	# Visuals follow the same local transforms as the physical regions.
	for area in get_children():
		if not area is Area3D: continue
		upright[area] = area.transform
		var region := String(area.name).to_snake_case()
		if region not in ph.REGIONS: continue
		var size: Vector3 = area.get_child(0).shape.size
		var tint := Color("d8e2de") if region != "groin" else Color("394858")
		surfaces[region] = _block(area, size * 0.97, Vector3.ZERO, tint)
	_block($Head, Vector3(.29,.09,.03), Vector3(0,.015,.154), Color("233243"))
	_block($Chest, Vector3(.53,.1,.02), Vector3(0,.18,.15), Color("ff9233"))
	for arm in [$ArmL,$ArmR]:
		_block(arm, Vector3(.16,.085,.16), Vector3(0,.15,0), Color("ff9233"))
	ph.state_changed.connect(func(_old,_new): _sync_pose())
	blood_pool = Decal.new()
	blood_pool.top_level = true
	blood_pool.cull_mask = 2
	var ramp := Gradient.new()
	ramp.colors = PackedColorArray([Color("72161b"),Color("561019"),Color("56101900")])
	ramp.offsets = PackedFloat32Array([0.0,.91,1.0])
	var texture := GradientTexture2D.new()
	texture.gradient = ramp
	texture.fill = GradientTexture2D.FILL_RADIAL
	texture.fill_from = Vector2(.5,.5)
	texture.fill_to = Vector2(.5,1)
	blood_pool.texture_albedo = texture
	blood_pool.hide()
	add_child(blood_pool)

func _sync_pose() -> void:
	var target_down: bool = ph.crawl_only() or ph.oxygen_band() == 3
	if target_down == lying: return
	lying = target_down
	if fall: fall.kill()
	fall = create_tween().set_process_mode(Tween.TWEEN_PROCESS_PHYSICS)
	var target := 1.0 if lying else 0.0
	fall.tween_method(_pose, fallen, target, 0.42).set_trans(Tween.TRANS_QUAD).set_ease(Tween.EASE_IN_OUT)

func _pose(amount: float) -> void:
	fallen = amount
	var pivot := Transform3D(Basis(Vector3.RIGHT, -PI * .5 * amount), Vector3.UP * .18 * amount)
	for area in upright: area.transform = pivot * upright[area]

func _update_blood_pool() -> void:
	if blood_pool == null:
		return
	var loss := maxf(0.0,5000.0-ph.blood_ml)
	if loss < 1:
		blood_pool.hide()
		return
	if not blood_pool.visible:
		blood_pool.global_position = global_position
		blood_pool.show()
	var width := .18 + sqrt(loss/5000.0)*2.5
	blood_pool.size = Vector3(width,.14,width*.81)
