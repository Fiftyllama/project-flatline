extends Node
## Main scene script — PoC entry point. Verifies the content pipeline on boot.

func _ready() -> void:
	var md := get_node("/root/MedicalData")
	if md and md.wounds.is_empty():
		push_error("Main: medical tables failed to load — content pipeline broken")
	else:
		prints("Main: content pipeline OK — PoC scene ready")
