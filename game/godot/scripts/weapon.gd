extends Node3D
## Weapon — Phase 1 hitscan stub with LAYERED detection (medical-system-v1.md §2):
## the ray passes through the outer body region and registers internal organ hits.
## Penetrating bullets reach organ hitboxes; brute weapons would stop at the shell.
## Greybox prop state persists across selection. Injury values are fictional game units.

const LOADOUT := [
	["A","plain",10], ["B","split",6], ["A","split",24], ["B","plain",36]
]
signal order(op: String, index: int)
signal resolved(victim, start:Vector3, end:Vector3, surface:bool)
var confirmed_hits := 0
var proxy := false
var feeds: Array[Dictionary] = []

func feed_state() -> Dictionary:
	return feeds[view.variant_index]

func profile() -> Dictionary:
	var tag: Array = LOADOUT[view.variant_index]
	var result:Dictionary=get_node("/root/MedicalData").impact_profiles[tag[0]][tag[1]].duplicate()
	result.critical = view.variant_index != 0
	return result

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
	_cue("Snap", .082, 980, .86, -9)
	_cue("Tail", .59, 110, .93, -13)
	_cue("Strike", .21, 77, .55, -5)
	_cue("Pass", .17, 1460, .74, -14)
	_cue("Stone", .12, 420, .8, -15)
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
		if label == "Tail": value=low*exp(-3*u)*sin(PI*u)*2.0
		if label == "Pass": value=(tone*.25+low*.62)*sin(PI*u)
		if label == "Shot":
			var thump := sin(TAU * (87.0 - 28.0*u) * t) * exp(-10.0*u)
			value = tanh(value * 2.1 + thump * 0.66 + low * 0.4 * exp(-3.8*u))
		samples.encode_s16(i*2, int(clampf(value,-1,1) * 30000))
	wav.data = samples
	var sound := AudioStreamPlayer.new()
	sound.name = label
	sound.stream = wav
	sound.volume_db = gain
	sound.max_polyphony = 4
	add_child(sound)

# Signed radians in screen axes. Split turn between the view and bounded offset without losing input.
const AIM_LIMIT := Vector2(.112, .076)
var aim_offset := Vector2.ZERO

func free_look(turn: Vector2) -> Vector2:
	if not get_parent().can_move(): return turn
	var previous := aim_offset
	for i in 2:
		if turn[i] == 0: continue
		var bound:float=AIM_LIMIT[i]
		var angle:=asin(clampf(previous[i]/bound,-1,1))
		angle=clampf(angle+.8*turn[i]/bound,-PI*.5,PI*.5)
		aim_offset[i]=bound*sin(angle)
	view.position = cam.unproject_position(cam.to_global(_local_direction()))
	return turn - (aim_offset - previous)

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
	return trace(cam.global_position,(cam.global_basis*_local_direction()).normalized())

func trace(origin: Vector3, dir: Vector3) -> Array:
	var results:=[]
	var skip:=_excluded()
	var first=null
	for i in 16:
		var query:=PhysicsRayQueryParameters3D.create(origin,origin+dir*100.0,1,skip)
		query.collide_with_areas=true
		var hit:=_space.intersect_ray(query)
		if hit.is_empty():break
		var obj=hit.collider
		var entry:={"pos":hit.position,"region":"","organ":"","casualty":null}
		if not obj is Area3D:
			if first==null:results.append(entry)
			break
		skip.append(obj.get_rid())
		var actor=obj.get_parent()
		if not actor.has_method("take_hit"):continue
		if first!=null and first!=actor:break
		first=actor
		entry.casualty=actor
		var key:String=obj.get_meta("organ",String(obj.name).to_snake_case())
		if _is_organ(key):entry.organ=key
		else:entry.region=_norm_region(key)
		results.append(entry)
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
	if get_parent().team<0 or get_parent().is_physics_processing():
		$Shot.play()
		$Snap.pitch_scale=feel.pitch
		$Snap.play()
		$Tail.play()
		view.flash=.055
	if proxy:return
	resolve(cam.global_position,(cam.global_basis*_local_direction()).normalized())

func confirm_hit():
	confirmed_hits+=1
	view.confirm=.18
	$Impact.play()

func resolve(origin:Vector3,dir:Vector3):
	var hits:=trace(origin,dir)
	var victim=null
	var region:=""
	var organ:=""
	var end:Vector3=origin+dir*100 if hits.is_empty() else hits[0].pos
	for hit in hits:
		if hit.casualty==null:break
		if region=="" and hit.region!="":region=hit.region
		if organ=="" and hit.organ!="":organ=hit.organ
		victim=hit.casualty
	var surface:=not hits.is_empty() and victim==null
	# Friendly fire uses the same wound and organ rules. Never resolve a self-hit.
	if victim and victim != get_parent() and region!="":
		var impact:=profile()
		victim.take_hit(region,impact.brute,"brute",organ,impact)
		if get_parent().team<0: confirm_hit()
	else:victim=null
	resolved.emit(victim,origin,end,surface)
	return victim
