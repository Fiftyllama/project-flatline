extends CharacterBody3D
## Minimal first-person controller (PoC stub — adapter layer, no gameplay rules here).

const SPEED := 6.0
const JUMP := 5.0
const SENS := 0.0025

@onready var cam: Camera3D = $Camera
var _pitch := 0.0

func _ready() -> void:
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED

func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion:
		rotate_y(-event.relative.x * SENS)
		_pitch = clampf(_pitch - event.relative.y * SENS, -1.4, 1.4)
		cam.rotation.x = _pitch
	elif event.is_action_pressed("jump") and is_on_floor():
		velocity.y = JUMP
	if event.is_action_pressed(&"ui_cancel"):
		Input.mouse_mode = Input.MOUSE_MODE_VISIBLE

func _physics_process(delta: float) -> void:
	var dir := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
	velocity.x = dir.x * SPEED
	velocity.z = dir.y * SPEED
	if not is_on_floor():
		velocity.y -= 9.8 * delta
	move_and_slide()
