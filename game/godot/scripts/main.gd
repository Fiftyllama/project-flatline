extends Node3D
## Main scene script — PoC entry point. HUD wiring + content pipeline check.

@onready var status_label: Label = $HUD/Status

var _events: Array = []


func _ready() -> void:
	var md := get_node("/root/MedicalData")
	if md and md.wounds.is_empty():
		push_error("Main: medical tables failed to load — content pipeline broken")
	else:
		prints("Main: content pipeline OK")
	for child in get_children():
		if child.has_signal("hit_feedback"):
			child.hit_feedback.connect(_on_hit_feedback)
	_refresh()

func _on_hit_feedback(text: String) -> void:
	_events.push_front(text)
	if _events.size() > 6:
		_events.pop_back()

var debug_visible := false

func _process(_delta: float) -> void:
	if Input.is_action_just_pressed("retry_course"):
		get_tree().reload_current_scene()
		return
	if Input.is_action_just_pressed("details"):
		debug_visible = not debug_visible
	_refresh()

func _refresh() -> void:
	var player = $Player
	var pose: String = ["STAND", "CROUCH", "PRONE"][player.stance]
	var lines := [pose + ("   /   Low ceiling" if player.blocked else "")]
	if not player.can_move() or debug_visible: lines.append(player.status())
	if debug_visible:
		lines.append($Mannequin.status())
		lines.append_array(_events)
	else:
		lines.append("Shift / L3  Sprint    C / B  Crouch    Z / Y  Prone    Q E / LB RB  Lean")
		lines.append("F5 / View  Reset course    F3 / D-pad up  Details")
	status_label.text = "\n".join(lines)
