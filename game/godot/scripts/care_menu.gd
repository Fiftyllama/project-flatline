extends CanvasLayer
## The parent owns cursor capture and controller suspension. Physiology stays live.
@onready var player = get_node("../Player")
@onready var mannequin = get_node("../Mannequin")
@onready var kit = get_node("../Pack")
var patient
var targets := VBoxContainer.new()
var exam := HBoxContainer.new()
var region_filter := ""
var regions := {}
var matches: Array[int] = []
const LIMBS := {"arm_l":"Left arm","arm_r":"Right arm","leg_l":"Left leg","leg_r":"Right leg"}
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
	exam.add_theme_constant_override("separation",40)
	var diagram := Control.new()
	diagram.name = "Diagram"
	diagram.custom_minimum_size = Vector2(264,516)
	diagram.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	exam.add_child(diagram)
	# Front view: the patient's right is on the viewer's left.
	_region_button(diagram,"head","Head",Rect2(94,0,76,70))
	_region_button(diagram,"arm_r","R\narm",Rect2(0,78,60,194))
	_region_button(diagram,"chest","Chest",Rect2(68,78,128,110))
	_region_button(diagram,"arm_l","L\narm",Rect2(204,78,60,194))
	_region_button(diagram,"groin","Groin",Rect2(68,196,128,62))
	_region_button(diagram,"leg_r","R leg",Rect2(60,266,68,182))
	_region_button(diagram,"leg_l","L leg",Rect2(136,266,68,182))
	_region_button(diagram,"","All wounds",Rect2(0,470,264,46))
	for leg in [regions.leg_l,regions.leg_r]:
		leg.focus_neighbor_top = leg.get_path_to(regions.groin)
	var details := VBoxContainer.new()
	details.custom_minimum_size.x = 700
	details.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	details.add_theme_constant_override("separation",14)
	exam.add_child(details)
	heading = _label(details,"",30)
	status = _label(details,"")
	details.add_child(pager)
	var prev := _button(pager,"Previous","<   Previous wound",_step.bind(-1))
	next = _button(pager,"Next","Next wound   >",_step.bind(1))
	prev.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	next.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	cue = _label(details,"",22)
	cue.name = "Cue"
	cue.modulate = Color("f8d395")
	scan = _label(details,"")
	scan.name = "Scan"
	scan.modulate = Color("93e8dd")
	packing = _button(details,"Packing","",_apply.bind("packing"))
	dress = _button(details,"Dress","",_apply.bind("dressing"))
	tq = _button(details,"Tourniquet","",_apply.bind("tourniquet"))
	revive = _button(details,"Revive","Revive",_apply.bind("revive"))
	back = _button(details,"Back","Change patient",_choose)

func _region_button(parent:Control, region:String, title:String, rect:Rect2) -> void:
	var id := "AllWounds" if region.is_empty() else "Region_" + region
	var button := _button(parent,id,title,_filter.bind(region))
	button.position = rect.position
	button.size = rect.size
	button.toggle_mode = true
	button.add_theme_color_override("font_pressed_color",Color("93e8dd"))
	regions[region] = button

func _filter(region:String) -> void:
	if not patient: return
	region_filter = region
	index = 0
	for button in [pager.get_child(0),packing,dress,tq,revive,back]:
		button.focus_neighbor_left = button.get_path_to(regions[region])
	_refresh()
	if region != "" and matches.is_empty():
		regions[region].grab_focus()
	else:
		_focus_action()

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
	_filter("")

func _focus_action() -> void:
	for button in [packing,dress,revive,next,back]:
		if button.is_visible_in_tree():
			button.grab_focus()
			return

func _step(direction:int) -> void:
	if not patient or matches.is_empty(): return
	index = posmod(index + direction,matches.size())
	_refresh()

func _refresh() -> void:
	var ph = patient.ph
	matches.clear()
	var wounded := {}
	for i in ph.wounds.size():
		var key:String = ph.wounds[i].region
		wounded[key] = true
		if region_filter.is_empty() or key == region_filter: matches.append(i)
	for key in regions:
		var button:Button = regions[key]
		button.set_pressed_no_signal(key == region_filter)
		button.self_modulate = Color("f8d395") if wounded.has(key) else Color.WHITE
	var count := matches.size()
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
		if region_filter != "": cue.text += "    /    " + LIMBS.get(region_filter,region_filter.capitalize())
		return
	var w:Dictionary = ph.wounds[matches[index]]
	var region:String = LIMBS.get(w.region,String(w.region).capitalize())
	var deep:bool = w.needs_pack and not w.packed
	var sign := "Burn" if w.type == "burn" else "Open wound"
	if deep: sign = "Deep wound"
	if w.packed: sign = "Packed"
	if w.dressed: sign = "Dressed"
	cue.text = "%d of %d    /    %s    /    %s" % [index+1,count,region,sign]
	if scan.visible: scan.text += "\n%s    /    %s    /    %.1f damage" % [w.type,w.tier,w.damage]
	var alive:bool = ph.state != ph.State.DEAD
	var applied:bool = ph.tourniquets.has(w.region)
	var limb:bool = w.region in LIMBS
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
	elif index < matches.size():
		var wound_index := matches[index]
		if wound_index >= ph.wounds.size(): return
		var region:String = ph.wounds[wound_index].region
		if region_filter != "" and region_filter != region: return
		if item == "tourniquet" and ph.tourniquets.has(region):
			ph.toggle_tourniquet(region)
		elif kit.count_item(item) > 0:
			var accepted := false
			match item:
				"packing": accepted = ph.pack_wound(wound_index)
				"dressing": accepted = ph.dress_wound(wound_index)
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