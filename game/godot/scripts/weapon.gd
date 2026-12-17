extends Node3D
## Weapon — Phase 1 hitscan stub with LAYERED detection (medical-system-v1.md §2):
## the ray passes through the outer body region and registers internal organ hits.
## Penetrating bullets reach organ hitboxes; brute weapons would stop at the shell.
## Fire: LMB (while mouse captured). Held keys: [B] bandage-test, [V] defib-test (PoC tools).

const HIT_DAMAGE := 30.0
const PENETRATION_STEPS := 4

@onready var cam: Camera3D = get_parent().get_node("Camera")
var _space: PhysicsDirectSpaceState3D

var view := preload("res://scripts/training_view.gd").new()
const PROPS := ["Standard", "Compact", "Heat pulse"]
func select_prop(index: int) -> void:
	view.variant_index = wrapi(index,0,PROPS.size())
	$Shot.pitch_scale = [1.0,1.28,.61][view.variant_index]

var distance := 0.0
var trigger_down := false

func _ready() -> void:
	view.name = "Viewmodel"
	get_parent().get_node("HUD").add_child(view)
	_cue("Shot", 0.43, 116, 0.70, -7)
	_cue("Impact", 0.15, 650, 0.28, -9)
	_cue("Step", 0.14, 92, 0.32, -15)
	_space = get_world_3d().direct_space_state

# Short, deterministic synthesized sounds. No external audio assets.
func _cue(label: String, length_s: float, hz: float, noise: float, gain: float) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 207
	var wav := AudioStreamWAV.new()
	wav.mix_rate = 22050
	wav.format = AudioStreamWAV.FORMAT_16_BITS
	var samples := PackedByteArray()
	samples.resize(2 * int(length_s * wav.mix_rate))
	var low := 0.0
	for i in range(samples.size() >> 1):
		var t := float(i) / wav.mix_rate
		var u := t / length_s
		var raw := rng.randf_range(-1, 1)
		low = lerpf(low, raw, 0.23)
		var tone := sin(TAU * hz * t * (1.0 - .42 * u))
		var value := (tone * (1-noise) + noise * lerpf(low,raw,exp(-28*u))) * exp(-6*u)
		if label == "Shot":
			var thump := sin(TAU * (87.0 - 28.0*u) * t) * exp(-10.0*u)
			value = tanh(value * 2.1 + thump * 0.66 + low * 0.4 * exp(-3.8*u))
		samples.encode_s16(i*2, int(value * 30000))
	wav.data = samples
	var sound := AudioStreamPlayer.new()
	sound.name = label
	sound.stream = wav
	sound.volume_db = gain
	sound.max_polyphony = 4
	add_child(sound)

func _physics_process(delta: float) -> void:
	var actor := get_parent() as CharacterBody3D
	view.visible = actor.can_move()
	view.impairment = actor.ph.arm_load()
	var speed := Vector2(actor.velocity.x,actor.velocity.z).length() if actor.is_on_floor() else 0.0
	view.update_pose(delta, speed)
	if speed < .2 or not view.visible:
		distance = 0
	else:
		distance += speed * delta
		if distance >= clampf(speed*.29, .65, 1.65):
			distance = 0
			$Step.pitch_scale = randf_range(.92,1.06)
			$Step.play()

func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventJoypadButton and event.pressed and event.button_index == JOY_BUTTON_X and not get_parent().get_parent().get("debug_visible"):
		select_prop(view.variant_index + 1)
	if event is InputEventKey and event.pressed and event.keycode in [KEY_1, KEY_2, KEY_3]:
		select_prop(event.keycode - KEY_1)
		return
	if event is InputEventJoypadMotion and event.axis == JOY_AXIS_TRIGGER_RIGHT:
		if event.axis_value > .55 and not trigger_down:
			trigger_down = true
			_fire()
		elif event.axis_value < .25: trigger_down = false
	if event is InputEventMouseButton and event.pressed \
			and event.button_index == MOUSE_BUTTON_LEFT \
			and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		_fire()
	elif event is InputEventKey and event.pressed:
		var casualty = _aimed_casualty()
		if event.keycode == KEY_B and casualty:
			casualty.ph.bleed_rate_ml_min = maxf(casualty.ph.bleed_rate_ml_min - 60.0, 0.0)
			print("PoC bandage: reduced bleed rate to ", casualty.ph.bleed_rate_ml_min, " ml/min")
		elif event.keycode == KEY_V and casualty:
			casualty.revive()

func _aimed_casualty():
	var hits := _ray_hits()
	for h in hits:
		if h["organ"] != "":
			return h["casualty"]
		if h["region"] != "":
			return h["casualty"]
	return null

## Layered raycast: returns outer region + any organ volumes pierced along the ray.
func _ray_hits() -> Array:
	var results := []
	var from := cam.global_position
	var dir := -cam.global_transform.basis.z
	for i in range(PENETRATION_STEPS):
		var to := from + dir * 100.0
		var query := PhysicsRayQueryParameters3D.create(from, to)
		query.collide_with_areas = true
		query.collide_with_bodies = true
		query.exclude = _excluded()
		var hit := _space.intersect_ray(query)
		if hit.is_empty():
			break
		var collider: Object = hit["collider"]
		var entry := {"pos": hit["position"], "region": "", "organ": "", "casualty": null}
		if collider is Area3D:
			var body = collider.get_parent()
			if body != null and body.has_method("take_hit"):
				entry["casualty"] = body
				var n: String = collider.get_meta("organ", str(collider.name).to_snake_case())
				if _is_organ(n):
					entry["organ"] = n
				else:
					entry["region"] = _norm_region(n)
					entry["casualty"] = body
		results.append(entry)
		# advance origin just past this hit and continue the ray (layered penetration)
		from = hit["position"] + dir * 0.01
		if entry["region"] == "" and entry["organ"] == "":
			break  # environment — no penetration
	return results

func _excluded() -> Array[RID]:
	var arr: Array[RID] = []
	var player := get_parent()
	if player is CollisionObject3D:
		arr.append(player.get_rid())
	for child in player.get_children():
		if child is Area3D: arr.append(child.get_rid())
	return arr

const ORGAN_NAMES := ["brain", "heart", "lung_l", "lung_r", "liver", "eyes", "ears"]

func _is_organ(n: String) -> bool:
	return ORGAN_NAMES.has(n)

func _norm_region(n: String) -> String:
	if n.begins_with("arml"): return "arm_l"
	if n.begins_with("armr"): return "arm_r"
	if n.begins_with("legl"): return "leg_l"
	if n.begins_with("legr"): return "leg_r"
	return n

func _fire() -> void:
	if not get_parent().can_move(): return
	view.kick = 1.0
	$Shot.play()
	var hits := _ray_hits()
	if hits.is_empty():
		print("Weapon: miss")
		return
	var region := ""
	var organ := ""
	var casualty = null
	for h in hits:
		if h["casualty"] == null:
			continue
		casualty = h["casualty"]
		if region == "" and h["region"] != "":
			region = h["region"]
		if organ == "" and h["organ"] != "":
			organ = h["organ"]
	if casualty and region != "":
		# outer region damage + organ damage if the bullet reached an organ volume
		match view.variant_index:
			0: casualty.take_hit(region, HIT_DAMAGE, "brute", organ)
			1: casualty.take_hit(region, 18.0, "brute", organ)
			2: casualty.take_hit(region, 20.0, "burn")
		view.confirm = .14
		$Impact.play()
	else:
		print("Weapon: hit environment")
