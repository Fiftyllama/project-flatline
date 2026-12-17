extends Node3D
## Main scene script — PoC entry point. HUD wiring + content pipeline check.

@onready var status_label: Label = $HUD/Status

var _events: Array = []


const CASES := ["eyes", "brute", "burn", "oxy", "tox", "heart", "lung_l", "lung_r", "liver", "ears", "brain", "leg_l", "leg_r", "arm_l", "arm_r","head","chest","groin","blood"]
var puppet := false
var selected := 0
var volumes := preload("res://scripts/volumes.gd").new()
var mask := ColorRect.new()

func _ready() -> void:
	var lan = preload("res://scripts/lan.gd").new()
	lan.name = "LAN"
	add_child(lan)
	$HUD/Reticle.hide()
	var vision := CanvasLayer.new()
	vision.name = "Vision"
	vision.layer = 2
	add_child(vision)
	mask.name = "Mask"
	mask.mouse_filter = Control.MOUSE_FILTER_IGNORE
	mask.material = ShaderMaterial.new()
	mask.material.shader = preload("res://scripts/vision.gdshader")
	vision.add_child(mask)
	mask.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	mask.hide()
	$HUD.layer = 3
	volumes.name = "Volumes"
	$HUD.add_child(volumes)
	volumes.bind($Mannequin)
	volumes.hide()
	status_label.add_theme_constant_override("outline_size", 5)
	status_label.add_theme_color_override("font_outline_color",Color.BLACK)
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
	if Input.is_action_just_pressed("lab_boxes"): volumes.visible = not volumes.visible
	if debug_visible and Input.is_action_just_pressed("lab_target"): puppet = not puppet
	var subject = $Mannequin.ph if puppet else $Player.ph
	if debug_visible:
		var step := int(Input.is_action_just_pressed("lab_next")) - int(Input.is_action_just_pressed("lab_prev"))
		selected = wrapi(selected + step, 0, CASES.size())
		var kind: String = CASES[selected]
		if Input.is_action_just_pressed("lab_heal"): subject.lab_heal(kind)
		elif Input.is_action_just_pressed("lab_dress"): subject.bandage(kind if kind in subject.REGIONS else "")
		elif Input.is_action_just_pressed("lab_tq"): subject.toggle_tourniquet(kind)
		elif Input.is_action_just_pressed("lab_reset"):
			subject.reset_test_subject()
		elif Input.is_action_just_pressed("lab_apply"):
			match kind:
				"brute", "burn": subject.take_hit("arm_l", 20, kind)
				"blood": subject.blood_ml = maxf(0,subject.blood_ml-500)
				"arm_l", "arm_r", "leg_l", "leg_r", "head", "groin", "chest": subject.take_hit(kind,20)
				"tox", "oxy": subject.apply_damage(20, kind)
				_: subject.apply_organ_damage(kind, 20)
	subject = $Player.ph
	var severity := clampf(float(subject.organ_damage.get("eyes",0)) / float(subject.organ_cfg.organs.eyes.destroyed_at), 0, 1)
	severity = maxf(severity,[0.0,.38,.81,1.0][$Player.ph.oxygen_band()])
	mask.visible = severity > 0
	mask.material.set_shader_parameter("severity",severity)

	_refresh()

func _reading(subject) -> String:
	var totals: Dictionary = subject._type_totals()
	return "%.0f ml   |   %.1f ml/min   |   brute %d   burn %d   oxy %d   tox %d" % [subject.blood_ml, 0.0 if subject.state == subject.State.DEAD else subject.bleed_rate_ml_min, totals.brute, totals.burn, totals.oxy, totals.tox]

func _refresh() -> void:
	var player = $Player
	var pose: String = ["STAND", "CROUCH", "PRONE"][player.stance]
	var lines := [pose + ("   /   Low ceiling" if player.blocked else "")]
	if not player.can_move() or debug_visible: lines.append(player.status())
	if debug_visible:
		var kind: String = CASES[selected]
		var target = $Mannequin.ph if puppet else player.ph
		var value: float = target.organ_damage.get(kind, target._type_totals().get(kind,0))
		if kind in target.REGIONS: value = target.limb_load(kind)*100
		if kind == "blood": value = target.blood_ml
		lines.append("%s  < %s %d >    Tab/Start target    Arrows/D-pad select   Down injure" % ["DUMMY" if puppet else "SELF",kind.to_upper(),value])
		lines.append("R/A repair selection   H/X reset subject   G/Y dress one   T/B toggle limb TQ")
		lines.append("Wounds %d   TQ %s   O2 net %+.1f/s   Stamina %d   %s" % [target.wounds.size(), str(target.tourniquets.keys()),target.oxygen_balance(),target.stamina,["Clear","Impaired","Delirious","Out"][target.oxygen_band()]])
		lines.append("YOU   " + _reading(player.ph))
		lines.append("DUMMY   " + _reading($Mannequin.ph))
		lines.append("Vital pair  |  You: %s  |  Dummy: %s" % [player.ph.arrest_cause if player.ph.arrest_cause else "active", $Mannequin.ph.arrest_cause if $Mannequin.ph.arrest_cause else "active"])
		lines.append($Mannequin.status())
		lines.append("F4 / R3  Organ boxes     F3 / D-pad up  Close")
		lines.append_array(_events.slice(0,2))
	else:
		var tool = $Player/Weapon
		lines.append("%s    1–4 / X  Switch    Free aim" % tool.PROPS[tool.view.variant_index])
		lines.append("Shift / L3  Sprint    C / B  Crouch    Z / Y  Prone    Q E / LB RB  Lean")
		lines.append("F5 / View  Reset course    F3 / D-pad up  Lab    F4 / R3  Boxes")
	status_label.text = "\n".join(lines)
