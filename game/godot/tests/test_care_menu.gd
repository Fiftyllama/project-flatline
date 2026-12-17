extends SceneTree

class Kit extends Node:
	var stock := {"packing":1, "dressing":1, "tourniquet":1}
	var scanner := false
	func has_scanner() -> bool: return scanner
	func count_item(key:String) -> int: return stock.get(key,0)
	func consume(key:String) -> bool:
		if count_item(key) < 1: return false
		stock[key] -= 1
		return true

class Actor extends CharacterBody3D:
	var ph = preload("res://scripts/physiology.gd").new()
	func _init():
		add_child(ph)
		ph.set_process(false)

var failures := 0
var care
var player := Actor.new()
var dummy := Actor.new()
var kit := Kit.new()

func check(label:String, ok:bool):
	print("PASS " if ok else "FAIL ", label)
	if not ok: failures += 1

func ui(id:String): return care.find_child(id,true,false)
func shown(id:String) -> bool: return ui(id) != null and ui(id).is_visible_in_tree()
func _initialize(): call_deferred("run")
func run():
	root.size = Vector2i(1152,720)
	player.name = "Player"
	dummy.name = "Mannequin"
	kit.name = "Pack"
	root.add_child(player)
	root.add_child(dummy)
	root.add_child(kit)
	dummy.position.x = 5
	check("care menu available",ResourceLoader.exists("res://scripts/care_menu.gd"))
	if failures: quit(1); return
	care = load("res://scripts/care_menu.gd").new()
	root.add_child(care)
	check("closed initially",not care.visible)
	care.set_open(true)
	await process_frame
	check("select self first, distant mannequin unavailable", ui("Self").has_focus() and ui("Nearby").disabled)
	dummy.position.x = 1
	await process_frame
	await process_frame
	check("nearby mannequin available",not ui("Nearby").disabled)
	ui("Nearby").pressed.emit()
	check("second stage has a way back",shown("Back") and not shown("Self"))
	ui("Back").pressed.emit()
	check("focus restored",ui("Nearby").has_focus())
	dummy.ph.take_hit("chest",10)
	dummy.ph.take_hit("leg_r",50,"brute","",{"deep":true})
	ui("Nearby").pressed.emit()
	check("ordinary wound has dressing",shown("Dress") and not shown("Packing"))
	if shown("Next"):
		ui("Next").pressed.emit()
		check("deep wound needs packing first",shown("Packing") and not shown("Dress"))
		check("unaided cues", "Deep" in ui("Cue").text and not shown("Scan"))
		kit.scanner = true
		await process_frame
		await process_frame
		check("scanner live detail",shown("Scan") and "ml/min" in ui("Scan").text and "50" in ui("Scan").text)
		check("full scanner and actions fit",root.get_visible_rect().encloses(care.exam.get_global_rect()))
		ui("Packing").pressed.emit()
		check("packing spent on selected wound",kit.stock.packing == 0 and dummy.ph.wounds[1].packed and shown("Dress"))
		ui("Dress").pressed.emit()
		check("dressed only selected wound",dummy.ph.wounds[1].dressed and not dummy.ph.wounds[0].dressed and kit.stock.dressing == 0)
		ui("Previous").pressed.emit()
		check("empty kit hides dressing",not shown("Dress"))
	check("no chest tourniquet",not shown("Tourniquet"))
	dummy.ph.go_down()
	await process_frame
	await process_frame
	check("revive is offered when downed",shown("Revive"))
	if shown("Revive"):
		ui("Revive").pressed.emit()
		check("revive restores response",dummy.ph.vital_pair_active() and not shown("Revive"))
	ui("Back").pressed.emit()
	kit.scanner = false
	kit.stock.dressing = 1
	player.ph.take_hit("arm_l",10)
	ui("Self").pressed.emit()
	await process_frame
	await process_frame
	check("live refresh keeps action focus",ui("Dress").has_focus())
	check("scanner removed, no stale detail",not shown("Scan") and ui("Scan").text == "")
	check("limb offers tourniquet",shown("Tourniquet"))
	if shown("Tourniquet"):
		ui("Tourniquet").pressed.emit()
		check("tourniquet controls flow",player.ph.bleed_rate_ml_min == 0 and kit.stock.tourniquet == 0)
		check("removal still offered",shown("Tourniquet") and "Remove" in ui("Tourniquet").text)
		ui("Tourniquet").pressed.emit()
		check("removal restores flow",player.ph.bleed_rate_ml_min > 0 and not shown("Tourniquet"))
	var key := InputEventKey.new()
	key.keycode = KEY_ENTER
	key.pressed = true
	root.push_input(key)
	key.pressed = false
	root.push_input(key)
	check("Enter dresses self",player.ph.wounds[0].dressed)
	var pad := InputEventJoypadButton.new()
	pad.button_index = JOY_BUTTON_A
	pad.pressed = true
	root.push_input(pad)
	pad.pressed = false
	root.push_input(pad)
	check("pad confirm changes patient",shown("Self"))
	await process_frame
	await process_frame
	pad.button_index = JOY_BUTTON_DPAD_DOWN
	pad.pressed = true
	root.push_input(pad)
	pad.pressed = false
	root.push_input(pad)
	check("D-pad moves focus",ui("Nearby").has_focus())
	var mouse := InputEventMouseButton.new()
	mouse.button_index = MOUSE_BUTTON_LEFT
	mouse.position = ui("Nearby").get_global_rect().get_center()
	mouse.pressed = true
	root.push_input(mouse,true)
	mouse.pressed = false
	root.push_input(mouse,true)
	await process_frame
	await process_frame
	check("mouse selects mannequin",shown("Next"))
	check("exam fits viewport",root.get_visible_rect().encloses(care.exam.get_global_rect()))
	for region in dummy.ph.REGIONS:
		check("diagram includes " + region,shown("Region_" + region))
	if shown("Region_leg_r"):
		mouse.position = ui("Region_leg_r").get_global_rect().get_center()
		mouse.pressed = true
		root.push_input(mouse,true)
		mouse.pressed = false
		root.push_input(mouse,true)
		check("mouse isolates right leg",not shown("Next") and "Right leg" in ui("Cue").text and "1 of 1" in ui("Cue").text)
		dummy.ph.take_hit("arm_l",5)
		dummy.ph.take_hit("leg_r",8,"burn")
		kit.stock.dressing = 1
		await process_frame
		await process_frame
		ui("Next").pressed.emit()
		check("live filtered pager skips other regions",shown("Next") and "2 of 2" in ui("Cue").text and "Burn" in ui("Cue").text)
		ui("Dress").pressed.emit()
		check("filtered care uses actual wound index",dummy.ph.wounds[3].dressed and not dummy.ph.wounds[2].dressed and kit.stock.dressing == 0)
		pad.button_index = JOY_BUTTON_DPAD_LEFT
		pad.pressed = true
		root.push_input(pad)
		pad.pressed = false
		root.push_input(pad)
		check("pad left from pager reaches previous",ui("Previous").has_focus())
		pad.pressed = true
		root.push_input(pad)
		pad.pressed = false
		root.push_input(pad)
		check("left from controls returns to selected leg",ui("Region_leg_r").has_focus())
		key.keycode = KEY_UP
		key.pressed = true
		root.push_input(key)
		key.pressed = false
		root.push_input(key)
		check("up reaches groin",ui("Region_groin").has_focus())
		pad.button_index = JOY_BUTTON_A
		pad.pressed = true
		root.push_input(pad)
		pad.pressed = false
		root.push_input(pad)
		check("empty region keeps focus for browsing",ui("Region_groin").has_focus() and "Groin" in ui("Cue").text)
		ui("Region_head").pressed.emit()
		check("empty region hides wound actions","No visible wounds" in ui("Cue").text and not shown("Next") and not shown("Tourniquet") and not shown("Dress"))
		ui("AllWounds").pressed.emit()
		check("all wounds restores full pager",shown("Next") and "1 of 4" in ui("Cue").text)
	dummy.position.x = 8
	await process_frame
	await process_frame
	check("range loss exits exam",shown("Self") and ui("Nearby").disabled)
	care.set_open(false)
	check("closing releases focus",root.gui_get_focus_owner() == null)
	print("care failures: ",failures)
	quit(int(failures>0))
