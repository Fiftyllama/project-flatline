extends CharacterBody3D
## Player — movement (adapter) + body hitboxes + shared Physiology core.
## THE player is a casualty: takes hits, bleeds, goes downed, dies. First-person
## downed/death UX lives here (medical-system-v1.md applied to self).

signal player_status(text: String)

const HEIGHTS := [1.8, 1.22, 0.8]
const SPEEDS := [4.4, 2.45, 1.25]
const SENS := 0.0025
var role := "Rifleman"
var team := -1
var kit := {}
var towing := false
var stance := 0
var blocked := false
@onready var body: CollisionShape3D = $Body

@onready var cam: Camera3D = $Camera
@onready var damage_vignette: ColorRect = $HUD/DamageVignette
var ph: Node  # $Physiology — assigned in _ready (tests may set directly)

var _pitch := 0.0


func _ready() -> void:
	if ph == null:
		ph = get_node_or_null("Physiology")
	body.shape = body.shape.duplicate()
	_bind_controls()
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
	ph.state_changed.connect(_on_state_changed)
	ph.hit_feedback.connect(func(t): _emit_status())

func can_move() -> bool:
	return ph.oxygen_band() < 3

func take_hit(region: String, damage: float, type: String = "brute", organ: String = "", profile: Dictionary = {}) -> void:
	ph.take_hit(region, damage, type, organ, profile)
	_emit_status()

func revive() -> bool:
	return ph.revive()

func transfuse(bag: String, ml: float) -> void:
	ph.transfuse(bag, ml)

func _emit_status() -> void:
	player_status.emit(status())

func status() -> String:
	var s: Dictionary = ph.summary()
	var txt := ""
	match s.state:
		"CONSCIOUS": txt = "HP: blood %d ml (%s), wounds %d" % [s.blood_ml, s.blood_type, s.wounds]
		"DOWNED": txt = "DOWNED! revival window: %.1f min — someone can still save you" % s.window_min
		_: txt = "DEAD%s" % (" — brain destroyed. That's it." if s.truly_dead else " — window expired.")
	return txt

func _on_state_changed(_old: int, _new: int) -> void:
	_emit_status()

func _bind_controls() -> void:
	if not InputMap.has_action("fine_angle"):
		InputMap.add_action("fine_angle")
		var mouse := InputEventMouseButton.new()
		mouse.button_index = MOUSE_BUTTON_RIGHT
		InputMap.action_add_event("fine_angle", mouse)
		var lt := InputEventJoypadMotion.new()
		lt.axis = JOY_AXIS_TRIGGER_LEFT
		lt.axis_value = 1
		InputMap.action_add_event("fine_angle",lt)
	var actions := ["move_left", "move_right", "move_forward", "move_back", "look_left", "look_right", "look_up", "look_down"]
	for i in actions.size():
		var action: String = actions[i]
		if not InputMap.has_action(action): InputMap.add_action(action, 0.18)
		var axis := InputEventJoypadMotion.new()
		axis.axis = i >> 1
		axis.axis_value = -1.0 if i % 2 == 0 else 1.0
		if not InputMap.action_has_event(action, axis): InputMap.action_add_event(action, axis)
	var binds := {"stance_crouch":[KEY_C,JOY_BUTTON_B], "stance_prone":[KEY_Z,JOY_BUTTON_Y],
		"dash":[KEY_SHIFT,JOY_BUTTON_LEFT_STICK], "jump":[KEY_SPACE,JOY_BUTTON_A],
		"tilt_left":[KEY_Q,JOY_BUTTON_LEFT_SHOULDER], "tilt_right":[KEY_E,JOY_BUTTON_RIGHT_SHOULDER],
		"retry_course":[KEY_F5,JOY_BUTTON_BACK], "details":[KEY_F3,JOY_BUTTON_DPAD_UP],
		"lab_prev":[KEY_LEFT,JOY_BUTTON_DPAD_LEFT], "lab_next":[KEY_RIGHT,JOY_BUTTON_DPAD_RIGHT],
		"lab_apply":[KEY_DOWN,JOY_BUTTON_DPAD_DOWN], "lab_reset":[KEY_H,JOY_BUTTON_X],
		"swap_mag":[KEY_R,JOY_BUTTON_DPAD_LEFT],"cycle_prop":[KEY_F,JOY_BUTTON_DPAD_RIGHT],
		"lab_target":[KEY_TAB,JOY_BUTTON_START], "lab_heal":[KEY_R,JOY_BUTTON_A],
		"lab_dress":[KEY_G,JOY_BUTTON_Y], "lab_tq":[KEY_T,JOY_BUTTON_B],
		"lab_boxes":[KEY_F4,JOY_BUTTON_RIGHT_STICK]}
	for action in binds:
		if not InputMap.has_action(action): InputMap.add_action(action)
		var key := InputEventKey.new()
		key.physical_keycode = binds[action][0]
		var button := InputEventJoypadButton.new()
		button.button_index = binds[action][1]
		for event in [key, button]:
			if not InputMap.action_has_event(action, event): InputMap.action_add_event(action, event)

func _look(turn: Vector2) -> void:
	turn = $Weapon.free_look(turn)
	rotate_y(-turn.x)
	_pitch = clampf(_pitch - turn.y, -1.4, 1.4)
	cam.rotation.x = _pitch

func _input(event: InputEvent) -> void:
	if event.is_action_pressed("ui_cancel"):
		Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	elif event is InputEventMouseButton and event.pressed and Input.mouse_mode != Input.MOUSE_MODE_CAPTURED:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
		get_viewport().set_input_as_handled()
	elif event is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		_look(event.screen_relative * SENS)

func _set_stance(next: int) -> void:
	if ph.crawl_only(): next = 2
	elif ph.oxygen_band() >= 2: next = maxi(1,next)
	var height: float = HEIGHTS[next]
	if height > body.shape.height:
		var query := PhysicsShapeQueryParameters3D.new()
		var capsule: CapsuleShape3D = body.shape.duplicate()
		capsule.height = height
		query.shape = capsule
		query.transform = global_transform.translated(Vector3.UP * (height * 0.5 + 0.005))
		query.exclude = [get_rid()]
		blocked = not get_world_3d().direct_space_state.intersect_shape(query, 1).is_empty()
		if blocked: return
	blocked = false
	stance = next
	body.shape.height = height
	body.position.y = height * 0.5
	if team >= 0: return # Match avatar owns area transforms.
	for child in get_children():
		if child is Area3D:
			if not child.has_meta("standing_y"): child.set_meta("standing_y", child.position.y)
			child.position.y = float(child.get_meta("standing_y")) * height / HEIGHTS[0]
			child.scale.y = height / HEIGHTS[0]

func _physics_process(delta: float) -> void:
	var stick := Input.get_vector("look_left", "look_right", "look_up", "look_down", 0.16)
	_look(stick * stick.length() * 3.1 * delta)
	move_intent(delta,controls())

func controls() -> Dictionary:
	return {"move":Input.get_vector("move_left","move_right","move_forward","move_back",.16),
		"lean":Input.get_axis("tilt_left","tilt_right"),"dash":Input.is_action_pressed("dash"),
		"jump":Input.is_action_just_pressed("jump"),"crouch":Input.is_action_just_pressed("stance_crouch"),
		"prone":Input.is_action_just_pressed("stance_prone")}

func move_intent(delta: float, keys: Dictionary) -> void:
	var mobile := can_move()
	ph.sprinting = false
	if mobile and ph.oxygen_band()==2 and stance==0: _set_stance(1)
	if (not mobile or ph.crawl_only()) and stance != 2: _set_stance(2)
	if mobile:
		var lab_pad: bool = get_parent().get("debug_visible") == true and (Input.is_joy_button_pressed(0,JOY_BUTTON_A) or Input.is_joy_button_pressed(0,JOY_BUTTON_Y) or Input.is_joy_button_pressed(0,JOY_BUTTON_B))
		if not lab_pad and keys.get("crouch",false): _set_stance(0 if stance == 1 else 1)
		if not lab_pad and keys.get("prone",false): _set_stance(0 if stance == 2 else 2)
		if not lab_pad and keys.get("jump",false) and is_on_floor():
			if stance == 0: velocity.y = 4.5
			else: _set_stance(0)
		var move: Vector2 = keys.get("move",Vector2.ZERO)
		var dash: bool = keys.get("dash",false) and not towing and stance == 0 and move.y < -0.3
		dash = dash and not ph.exhausted and ph.oxygen_band() == 0
		ph.sprinting = dash and is_on_floor()
		var speed: float = 7.1 if dash else SPEEDS[stance]
		speed *= [1.0,.72,.4,0.0][ph.oxygen_band()]
		if stance != 2: speed *= 1.0 - .48 * maxf(ph.limb_load("leg_l"),ph.limb_load("leg_r"))
		if towing: speed *= .52
		var goal := basis * Vector3(move.x, 0, move.y) * speed
		var accel := 32.0 if move.is_zero_approx() else 23.0
		var horizontal := Vector3(velocity.x, 0, velocity.z).move_toward(goal, accel * delta)
		velocity.x = horizontal.x
		velocity.z = horizontal.z
	else:
		velocity.x = 0
		velocity.z = 0
	if not is_on_floor(): velocity.y -= 12.0 * delta
	move_and_slide()
	var eye: float = [1.62, 1.05, 0.47][stance] if mobile else 0.3
	cam.position.y = move_toward(cam.position.y, eye, delta * 5.5)
	var lean: float = keys.get("lean",0.0) if mobile else 0.0
	var reach := move_toward(cam.position.x, lean * 0.32, delta * 2.0)
	cam.position.x = reach
	cam.rotation.z = -reach * 0.48
	damage_vignette.color.a = clampf(ph.oxy_total / 450.0 + (1.0 - ph.blood_ml / ph.phys.blood_volume_ml)*.35, 0.0, 0.55) if mobile else 0.55
