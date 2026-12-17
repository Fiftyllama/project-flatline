extends CanvasLayer
## The parent owns cursor capture and controller suspension. Physiology stays live.
@onready var player = get_node("../Player")
@onready var mannequin = get_node("../Mannequin")
@onready var kit = get_node("../Pack")
var patient
var targets := VBoxContainer.new()
var exam := VBoxContainer.new()
var me: Button
var nearby: Button
var back: Button
var index := 0
var heading: Label
var status: Label
var cue: Label
var scan: Label
var pager := HBoxContainer.new()
var next: Button
var dress: Button
var packing: Button
var tq: Button
var revive: Button

func _label(parent:Control, text:String, pixels:int = 19) -> Label:
	var line := Label.new()
	line.text = text
	line.add_theme_font_size_override("font_size",pixels)
	parent.add_child(line)
	return line

func _button(parent:Control, id:String, text:String, action:Callable) -> Button:
	var button := Button.new()
	button.name = id
	button.text = text
	button.custom_minimum_size.y = 46
	button.add_theme_font_size_override("font_size",19)
	button.pressed.connect(action)
	parent.add_child(button)
	return button

func _ready() -> void:
	layer = 50
	hide()
	var shade := ColorRect.new()
	shade.color = Color("10171bf7")
	add_child(shade)
	shade.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	var center := CenterContainer.new()
	shade.add_child(center)
	center.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	for stage in [targets,exam]:
		center.add_child(stage)
		stage.add_theme_constant_override("separation",14)
	targets.custom_minimum_size.x = 460
	_label(targets,"01    /    Choose patient",30)
	me = _button(targets,"Self","Self",_select.bind(player))
	nearby = _button(targets,"Nearby","Mannequin",_select.bind(mannequin))
	_label(targets,"Arrows / D-pad    •    Enter / A    •    M to close",17)
	exam.custom_minimum_size.x = 660
	heading = _label(exam,"",30)
	status = _label(exam,"")
	exam.add_child(pager)
	var prev := _button(pager,"Previous","<   Previous wound",_step.bind(-1))
	next = _button(pager,"Next","Next wound   >",_step.bind(1))
	prev.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	next.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	cue = _label(exam,"",22)
	cue.name = "Cue"
	cue.modulate = Color("f8d395")
	scan = _label(exam,"")
	scan.name = "Scan"
	scan.modulate = Color("93e8dd")
	packing = _button(exam,"Packing","",_apply.bind("packing"))
	dress = _button(exam,"Dress","",_apply.bind("dressing"))
	tq = _button(exam,"Tourniquet","",_apply.bind("tourniquet"))
	revive = _button(exam,"Revive","Revive",_apply.bind("revive"))
	back = _button(exam,"Back","Change patient",_choose)

func set_open(open:bool) -> void:
	visible = open
	if open: _choose()
	else: patient = null

func _in_reach() -> bool:
	var a:Vector3 = player.global_position + Vector3.UP * 0.5
	var b:Vector3 = mannequin.global_position + Vector3.UP * 0.5
	if a.distance_to(b) > 2.5: return false
	var query := PhysicsRayQueryParameters3D.create(a,b,1,[player.get_rid(),mannequin.get_rid()])
	return player.get_world_3d().direct_space_state.intersect_ray(query).is_empty()

func _process(_delta:float) -> void:
	if not visible: return
	nearby.disabled = not _in_reach()
	nearby.text = "Mannequin   /   Out of reach" if nearby.disabled else "Mannequin"
	if patient == mannequin and nearby.disabled: _choose()
	if patient: _refresh()
	if not get_viewport().gui_get_focus_owner():
		(back if patient else me).grab_focus()

func _choose() -> void:
	var previous = patient
	patient = null
	exam.hide()
	targets.show()
	nearby.disabled = not _in_reach()
	(nearby if previous == mannequin and not nearby.disabled else me).grab_focus()

func _select(actor:Node3D) -> void:
	if not visible or (actor == mannequin and not _in_reach()): return
	patient = actor
	targets.hide()
	exam.show()
	index = 0
	_refresh()
	_focus_action()

func _focus_action() -> void:
	for button in [packing,dress,revive,next,back]:
		if button.is_visible_in_tree():
			button.grab_focus()
			return

func _step(direction:int) -> void:
	if not patient or patient.ph.wounds.is_empty(): return
	index = posmod(index + direction,patient.ph.wounds.size())
	_refresh()

func _refresh() -> void:
	var ph = patient.ph
	var count:int = ph.wounds.size()
	index = clampi(index,0,maxi(0,count-1))
	heading.text = "02    /    Examine    •    " + ("Self" if patient == player else "Mannequin")
	status.text = "Unresponsive" if ph.oxygen_band() == 3 else "Responsive"
	if ph.state == ph.State.DEAD: status.text = "No signs of life"
	if ph.bleed_rate_ml_min > 0: status.text += "    /    Visible bleeding"
	pager.visible = count > 1
	scan.visible = kit.has_scanner()
	scan.text = ""
	if scan.visible:
		scan.text = "Scanner    •    %d ml blood    /    %.1f ml/min loss    /    O₂ deficit %.1f" % [ph.blood_ml,ph.bleed_rate_ml_min,ph.oxy_total]
	revive.visible = ph.state == ph.State.DOWNED and not ph.truly_dead
	if not count:
		packing.hide()
		dress.hide()
		tq.hide()
		cue.text = "No visible wounds"
		return
	var w:Dictionary = ph.wounds[index]
	var region:String = {"arm_l":"Left arm","arm_r":"Right arm","leg_l":"Left leg","leg_r":"Right leg"}.get(w.region,String(w.region).capitalize())
	var deep:bool = w.needs_pack and not w.packed
	var sign := "Burn" if w.type == "burn" else "Open wound"
	if deep: sign = "Deep wound"
	if w.packed: sign = "Packed"
	if w.dressed: sign = "Dressed"
	cue.text = "%d of %d    /    %s    /    %s" % [index+1,count,region,sign]
	if scan.visible: scan.text += "\n%s    /    %s    /    %.1f damage" % [w.type,w.tier,w.damage]
	var alive:bool = ph.state != ph.State.DEAD
	var applied:bool = ph.tourniquets.has(w.region)
	var limb:bool = w.region in ["arm_l","arm_r","leg_l","leg_r"]
	var supply:int = kit.count_item("tourniquet")
	tq.visible = alive and limb and (applied or (not w.dressed and supply > 0))
	tq.text = "Remove tourniquet" if applied else "Apply tourniquet    × %d" % supply
	if applied: status.text += "    /    Tourniquet on " + region.to_lower()
	var item := "packing" if deep else "dressing"
	var stock:int = kit.count_item(item)
	var available:bool = alive and not w.dressed and stock > 0
	packing.visible = available and deep
	dress.visible = available and not deep
	if not alive or w.dressed: return
	if stock < 1:
		cue.text += "    •    No " + item
		return
	var action := packing if deep else dress
	action.text = ("Pack wound" if deep else "Dress wound") + "    × %d" % stock


func _apply(item:String) -> void:
	if not visible or not patient or player.ph.oxygen_band() == 3: return
	if patient == mannequin and not _in_reach():
		_choose()
		return
	var ph = patient.ph
	if ph.state == ph.State.DEAD: return
	if item == "revive":
		ph.revive()
	elif index < ph.wounds.size():
		var region:String = ph.wounds[index].region
		if item == "tourniquet" and ph.tourniquets.has(region):
			ph.toggle_tourniquet(region)
		elif kit.count_item(item) > 0:
			var accepted := false
			match item:
				"packing": accepted = ph.pack_wound(index)
				"dressing": accepted = ph.dress_wound(index)
				"tourniquet":
					ph.toggle_tourniquet(region)
					accepted = ph.tourniquets.has(region)
			if accepted: kit.consume(item)
	_refresh()
	_focus_action()

# Some runtimes provide keyboard-only default UI bindings. Keep the fallback
# local to this overlay rather than changing the project's InputMap.
func _input(event:InputEvent) -> void:
	if not visible or not event is InputEventJoypadButton: return
	var action:String = {
		JOY_BUTTON_A:"ui_accept", JOY_BUTTON_DPAD_UP:"ui_up", JOY_BUTTON_DPAD_DOWN:"ui_down",
		JOY_BUTTON_DPAD_LEFT:"ui_left", JOY_BUTTON_DPAD_RIGHT:"ui_right"
	}.get(event.button_index,"")
	if action.is_empty() or event.is_action(action): return
	get_viewport().set_input_as_handled()
	var translated := InputEventAction.new()
	translated.action = action
	translated.pressed = event.pressed
	get_viewport().push_input(translated)
