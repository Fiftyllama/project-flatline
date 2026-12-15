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
	# wire every mannequin's feedback to the HUD
	_connect_casualties()
	status_label.text = "LMB fire at mannequin — ESC release mouse"

func _connect_casualties() -> void:
	for child in get_children():
		if child.has_signal("hit_feedback"):
			child.hit_feedback.connect(_on_hit_feedback)
			child.state_changed.connect(_on_state_changed)

func _on_hit_feedback(text: String) -> void:
	_events.push_front(text)
	if _events.size() > 6:
		_events.pop_back()
	_refresh()

func _on_state_changed(old_state: int, new_state: int) -> void:
	var names := ["CONSCIOUS", "DOWNED", "DEAD"]
	_events.push_front(">>> %s -> %s" % [names[old_state], names[new_state]])
	if _events.size() > 6:
		_events.pop_back()
	_refresh()

func _process(_delta: float) -> void:
	_refresh()

func _refresh() -> void:
	var lines := ["[LMB fire — ESC mouse]"]
	for child in get_children():
		if child.has_method("status"):
			lines.append(child.name + ": " + child.status())
	lines.append("")
	lines.append_array(_events)
	status_label.text = "\n".join(lines)
