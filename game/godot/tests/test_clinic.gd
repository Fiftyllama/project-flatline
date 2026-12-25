extends SceneTree

class Unit extends CharacterBody3D:
	var role := "Doctor"
	var kit := {}
	var ph = preload("res://scripts/physiology.gd").new()
	func _ready():
		add_child(ph)
		ph.set_process(false)

var a := Unit.new()
var b := Unit.new()
var rules
var failures := 0

func check(ok: bool, label: String):
	print("PASS " if ok else "FAIL ", label)
	if not ok: failures += 1

func _initialize():
	run.call_deferred()

func act(action: String, hospital := false):
	rules.start(a,b,action,hospital)
	rules.advance(40 if hospital else 14,[a,b])

func run():
	root.add_child(a)
	root.add_child(b)
	if not ResourceLoader.exists("res://scripts/clinical_rules.gd"):
		print("FAIL no clinical rules for timed wound care")
		quit(1)
		return
	rules = load("res://scripts/clinical_rules.gd").new()
	root.add_child(rules)
	var ph = b.ph
	ph.take_hit("head",8)
	ph.take_hit("leg_l",60,"brute","",{"deep":true})
	act("dress:1")
	check(not ph.wounds[1].dressed,"deep wound requires packing")
	var n = a.kit.stock.packing
	rules.start(a,b,"pack:1",false)
	rules.advance(.5,[a,b])
	check(a.kit.progress > 0 and not ph.wounds[1].packed,"delayed effect")
	rules.cancel(a)
	check(a.kit.stock.packing == n and not ph.treated,"cancel preserves stock")
	act("pack:1")
	act("dress:1")
	act("pack:1")
	check(ph.wounds[1].dressed and not ph.wounds[0].dressed and a.kit.stock.packing == n-1,"indexed treatment spends once")
	for i in 4: act("drug:painstop")
	check(ph.tox_total>0,"stacked chemistry causes OD")
	act("scan")
	check(a.kit.get("report",{}).get("history",[]).size()==4,"scanner records doses")
	act("dialysis")
	check(ph.tox_total>0,"dialysis locked outside hospital")
	act("dialysis",true)
	check(ph.tox_total==0,"dialysis clears OD")
	ph.blood_ml = 3000
	act("bag:A+")
	check(ph.blood_ml>3000 and ph.tox_total>0,"mismatched bag toxicity")
	ph.apply_organ_damage("heart",120)
	var before = ph.window_remaining_s
	act("cpr")
	act("cpr")
	check(is_equal_approx(ph.window_remaining_s,before+ph.revive_cfg.window_rules.cpr_extension_min*60),"one CPR extension")
	act("revive")
	check(ph.state==0 and ph.organ_destroyed.heart,"revive not organ gated")
	act("graft:heart")
	check(ph.organ_destroyed.heart,"no field graft")
	rules.start(a,b,"graft:heart",true)
	rules.advance(12,[a,b])
	check(ph.organ_destroyed.heart and a.kit.get("seconds_left",0)>0 and b.kit.get("receiving","")!="","theatre is timed and visible to both")
	rules.advance(30,[a,b])
	check(not ph.organ_destroyed.get("heart",false),"hospital transplant")
	ph.apply_organ_damage("eyes",50)
	act("repair:eyes",true)
	check(ph.organ_damage.get("eyes",0)==0,"repair selected organ")
	act("surgery:leg_l",true)
	check(ph.limb_load("leg_l")==0,"reconstruct dressed limb")
	a.role="Rifleman"
	act("bag:O-")
	check(ph.blood_ml==3400,"tier checked even with supplies")
	a.role="Doctor"
	rules.start(a,b,"dress:0",false)
	a.position.x += 1
	rules.advance(5,[a,b])
	check(not ph.wounds[0].dressed and not ph.treated,"movement interrupts")
	a.kit.stock.dressing = 0
	act("dress:0")
	check(not ph.wounds[0].dressed,"empty stack stays empty")
	if not ResourceLoader.exists("res://scripts/clinic.gd"):
		print("FAIL no playable clinic")
		quit(1)
		return
	var ui = load("res://scripts/clinic.gd").new()
	root.add_child(ui)
	var events := []
	ui.request.connect(func(s): events.append(s))
	ui.closed.connect(func(): events.append("closed"))
	a.kit = JSON.parse_string(JSON.stringify(a.kit))
	ui.open_for(a,b,true)
	await process_frame
	await process_frame
	pad(JOY_BUTTON_RIGHT_SHOULDER)
	pad(JOY_BUTTON_A)
	check(events==["scan"],"pad selects scanner via Life tab")
	ui.set_open(false)
	check(events.size()==1 and not ui.visible,"parent close silent")
	ui.open_for(a,b,false)
	pad(JOY_BUTTON_B)
	check(events.back()=="closed" and not ui.visible,"own close signals parent")
	print("clinic failures: ",failures)
	quit(int(failures>0))

func pad(button):
	var event := InputEventJoypadButton.new()
	event.button_index = button
	event.pressed = true
	root.push_input(event)
	event.pressed = false
	root.push_input(event)
