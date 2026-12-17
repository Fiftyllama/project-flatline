extends CharacterBody3D
## Player — movement (adapter) + body hitboxes + shared Physiology core.
## THE player is a casualty: takes hits, bleeds, goes downed, dies. First-person
## downed/death UX lives here (medical-system-v1.md applied to self).

signal player_status(text: String)

const SPEED := 6.0
const SPRINT_SPEED := 9.0
const JUMP := 5.0
const SENS := 0.0025
const CAM_UP := 0.6
const CAM_DOWN := 0.35

@onready var cam: Camera3D = $Camera
@onready var damage_vignette: ColorRect = $HUD/DamageVignette
var ph: Node  # $Physiology — assigned in _ready (tests may set directly)

var _pitch := 0.0
var _cam_height := CAM_UP

func _ready() -> void:
	if ph == null:
		ph = get_node_or_null("Physiology")
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
	ph.state_changed.connect(_on_state_changed)
	ph.hit_feedback.connect(func(t): _emit_status())

func can_move() -> bool:
	return ph.state == ph.State.CONSCIOUS

func take_hit(region: String, damage: float, type: String = "brute", organ: String = "") -> void:
	ph.take_hit(region, damage, type, organ)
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
	player_status.emit(txt)
	return txt

func _on_state_changed(_old: int, _new: int) -> void:
	_emit_status()

func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion:
		rotate_y(-event.relative.x * SENS)
		_pitch = clampf(_pitch - event.relative.y * SENS, -1.4, 1.4)
		cam.rotation.x = _pitch
	if event.is_action_pressed("jump") and is_on_floor() and can_move():
		velocity.y = JUMP
	if event.is_action_pressed(&"ui_cancel"):
		Input.mouse_mode = Input.MOUSE_MODE_VISIBLE

func _physics_process(delta: float) -> void:
	# downed/dead: camera sinks, no movement — look only
	var target := CAM_UP if ph.state == ph.State.CONSCIOUS else CAM_DOWN
	_cam_height = lerpf(_cam_height, target, delta * 3.0)
	cam.position.y = _cam_height
	if can_move():
		var sprint := Input.is_key_pressed(KEY_SHIFT)
		var speed := SPRINT_SPEED if sprint else SPEED
		var input := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
		var fwd := -cam.global_transform.basis.z
		fwd.y = 0.0
		fwd = fwd.normalized()
		var right := cam.global_transform.basis.x
		right.y = 0.0
		right = right.normalized()
		var dir := (fwd * -input.y + right * input.x) * speed
		velocity.x = dir.x
		velocity.z = dir.z
	else:
		velocity.x = 0.0
		velocity.z = 0.0
	if not is_on_floor():
		velocity.y -= 9.8 * delta
	move_and_slide()
	# damage vignette: redness scales with total damage picture
	if damage_vignette:
		var dmg: float = ph.combined_damage()
		damage_vignette.color.a = clampf(dmg / 600.0, 0.0, 0.55) \
			if ph.state != ph.State.DEAD else 0.7
