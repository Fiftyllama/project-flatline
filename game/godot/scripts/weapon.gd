extends Node3D
## Weapon — Phase 1 hitscan stub with LAYERED detection (medical-system-v1.md §2):
## the ray passes through the outer body region and registers internal organ hits.
## Penetrating bullets reach organ hitboxes; brute weapons would stop at the shell.
## Greybox prop state persists across selection. Injury values are fictional game units.

const LOADOUT := [
	["A","plain",10], ["B","split",6], ["A","split",24], ["B","plain",36]
]
signal order(op: String, index: int)
var proxy := false
var feeds: Array[Dictionary] = []

func feed_state() -> Dictionary:
	return feeds[view.variant_index]

func profile() -> Dictionary:
	var tag: Array = LOADOUT[view.variant_index]
	return get_node("/root/MedicalData").impact_profiles[tag[0]][tag[1]]

func cycle() -> void:
	var feed := feed_state()
	if feed.chamber or feed.rounds <= 0: return
	feed.rounds -= 1
	feed.chamber = true

func swap_mag() -> void:
	var feed := feed_state()
	var old: int = feed.rounds
	feed.rounds = feed.spare
	feed.spare = old

func counter() -> String:
	var feed := feed_state()
	return "%s   %s   Mag %d  /  Spare %d" % [PROPS[view.variant_index],"+1" if feed.chamber else "EMPTY",feed.rounds,feed.spare]

const PENETRATION_STEPS := 4

@onready var cam: Camera3D = get_parent().get_node("Camera")
var _space: PhysicsDirectSpaceState3D

var view := preload("res://scripts/training_view.gd").new()
const PROPS := ["Pistol", "Bolt-action rifle", "SMG", "MG"]
const FEEL := [
	{ "pitch": 1.15, "kick": .82, "delay": .25, "repeat": false },
	{ "pitch": .76, "kick": 1.4, "delay": .92, "repeat": false },
	{ "pitch": 1.37, "kick": .58, "delay": .08, "repeat": true },
	{ "pitch": .62, "kick": 1.1, "delay": .15, "repeat": true },
]
var cooldown := 0.0
var mouse_down := false

func select_prop(index: int) -> void:
	view.variant_index = wrapi(index,0,PROPS.size())
	$Shot.pitch_scale = FEEL[view.variant_index].pitch
	view.queue_redraw()

var distance := 0.0
var trigger_down := false

func _ready() -> void:
	for entry in LOADOUT:
		feeds.append({"rounds":entry[2]-1,"spare":entry[2],"chamber":true})
	view.name = "Viewmodel"
	get_parent().get_node("HUD").add_child(view)
	_cue("Shot", 0.43, 116, 0.70, -7)
	_cue("Impact", 0.15, 650, 0.28, -9)
	_cue("Step", 0.14, 92, 0.32, -15)
	select_prop(0)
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

# Signed radians in screen axes. Only overflow rotates the camera.
const AIM_LIMIT := Vector2(.112, .076)
var aim_offset := Vector2.ZERO

func free_look(turn: Vector2) -> Vector2:
	if not get_parent().can_move(): return turn
	var wanted := aim_offset + turn
	aim_offset = wanted.clamp(-AIM_LIMIT, AIM_LIMIT)
	view.position = cam.unproject_position(cam.to_global(_local_direction()))
	return wanted - aim_offset

func _local_direction() -> Vector3:
	return Vector3(tan(aim_offset.x), -tan(aim_offset.y), -1)

func _physics_process(delta: float) -> void:
	var actor := get_parent() as CharacterBody3D
	view.visible = actor.can_move()
	if not view.visible: aim_offset = Vector2.ZERO
	view.position = cam.unproject_position(cam.to_global(_local_direction()))
	view.impairment = actor.ph.arm_load()
	var speed := Vector2(actor.velocity.x,actor.velocity.z).length() if actor.is_on_floor() else 0.0
	view.update_pose(delta, speed)
	cooldown = maxf(0, cooldown - delta)
	if Input.mouse_mode != Input.MOUSE_MODE_CAPTURED: mouse_down = false
	if (mouse_down or trigger_down) and FEEL[view.variant_index].repeat:
		_fire()
	if speed < .2 or not view.visible:
		distance = 0
	else:
		distance += speed * delta
		if distance >= clampf(speed*.29, .65, 1.65):
			distance = 0
			$Step.pitch_scale = randf_range(.92,1.06)
			$Step.play()

func choose(index:int) -> void:
	select_prop(index)
	if proxy: order.emit("choose",view.variant_index)

func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventJoypadButton and event.pressed and event.button_index == JOY_BUTTON_X and not get_parent().get_parent().get("debug_visible"):
		choose(view.variant_index + 1)
	if event is InputEventKey and event.pressed and event.keycode in [KEY_1, KEY_2, KEY_3, KEY_4]:
		choose(event.keycode - KEY_1)
		return
	if event is InputEventJoypadMotion and event.axis == JOY_AXIS_TRIGGER_RIGHT:
		if event.axis_value > .55 and not trigger_down:
			trigger_down = true
			_fire()
		elif event.axis_value < .25: trigger_down = false
	if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
		mouse_down = event.pressed and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED
		if mouse_down: _fire()
	if event.is_pressed() and not event.is_echo() and get_parent().can_move() and not get_parent().get_parent().get("debug_visible"):
		if event.is_action_pressed("swap_mag"):
			swap_mag()
			if proxy: order.emit("swap",0)
		elif event.is_action_pressed("cycle_prop"):
			cycle()
			if proxy: order.emit("cycle",0)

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
	var dir := (cam.global_basis * _local_direction()).normalized()
	for i in range(PENETRATION_STEPS):
		var to := from + dir * 100.0
		var query := PhysicsRayQueryParameters3D.create(from, to, 1)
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

func can_fire() -> bool:
	var actor := get_parent()
	if not actor.can_move() or not feed_state().chamber: return false
	var left: bool = actor.ph.limb_load("arm_l") < 1
	var right: bool = actor.ph.limb_load("arm_r") < 1
	return (left or right) if view.variant_index == 0 else (left and right)

func _fire() -> void:
	if proxy and (cooldown <= 0 or (view.variant_index == 1 and not feed_state().chamber)): order.emit("fire",view.variant_index)
	if view.variant_index == 1 and not feed_state().chamber:
		var actor = get_parent()
		if actor.can_move() and actor.ph.limb_load("arm_l") < 1 and actor.ph.limb_load("arm_r") < 1:
			cycle()
		return
	if cooldown > 0 or not can_fire(): return
	var feel: Dictionary = FEEL[view.variant_index]
	feed_state().chamber = false
	if view.variant_index != 1: cycle()
	cooldown = feel.delay
	view.kick = feel.kick
	if get_parent().team>=0 and not get_parent().is_physics_processing():
		get_parent().get_node("Report").play()
	else: $Shot.play()
	if proxy: return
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
		if casualty != null and casualty != h["casualty"]: break
		casualty = h["casualty"]
		if region == "" and h["region"] != "":
			region = h["region"]
		if organ == "" and h["organ"] != "":
			organ = h["organ"]
	if casualty and region != "":
		if get_parent().team>=0 and casualty.get("team")==get_parent().team: return
		# outer region damage + organ damage if the bullet reached an organ volume
		var impact := profile()
		casualty.take_hit(region, impact.brute, "brute", organ, impact)
		view.confirm = .14
		$Impact.play()
	else:
		print("Weapon: hit environment")
