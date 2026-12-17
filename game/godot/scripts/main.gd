extends Node3D
## Main scene script — PoC entry point. HUD wiring + content pipeline check.

@onready var status_label: Label = $HUD/Status

var _events: Array = []
var _player_status := ""

func _ready() -> void:
	var md := get_node("/root/MedicalData")
	if md and md.wounds.is_empty():
		push_error("Main: medical tables failed to load — content pipeline broken")
	else:
		prints("Main: content pipeline OK")
	for child in get_children():
		if child.has_signal("player_status"):
			child.player_status.connect(_on_player_status)
		if child.has_signal("hit_feedback"):
			child.hit_feedback.connect(_on_hit_feedback)
	_refresh()

func _on_player_status(text: String) -> void:
	_player_status = text
	_refresh()

func _on_hit_feedback(text: String) -> void:
	_events.push_front(text)
	if _events.size() > 6:
		_events.pop_back()

func _process(_delta: float) -> void:
	_refresh()

func _refresh() -> void:
	var lines := ["[LMB fire — ESC mouse — WASD + Shift sprint]"]
	lines.append("YOU: " + _player_status if _player_status != "" else "")
	for child in get_children():
		if child.has_method("status") and child.name != "Player":
			lines.append(child.name + ": " + child.status())
	lines.append("")
	lines.append_array(_events)
	status_label.text = "\n".join(lines)
