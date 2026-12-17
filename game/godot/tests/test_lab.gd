extends SceneTree
var failures := 0
func check(label: String, ok: bool):
	print("PASS " if ok else "FAIL ", label)
	if not ok: failures += 1
func _initialize(): call_deferred("run")
func press(action: String):
	Input.action_press(action)
	await process_frame
	await process_frame
	Input.action_release(action)
	await process_frame
func run():
	var world = load("res://scenes/main.tscn").instantiate()
	root.add_child(world)
	var body = world.get_node("Mannequin")
	var ph = body.ph
	ph.set_process(false)
	body.take_hit("arm_l", 30)
	print("RATE ", ph.bleed_rate_ml_min, " ml/min")
	check("no instant loss", ph.blood_ml == 5000)
	ph.tick(60)
	check("table rate, no hidden multiplier", is_equal_approx(ph.blood_ml, 5000.0 - 30.0 * ph.phys.bleed_rate_per_damage_ml_min))
	var player = world.get_node("Player")
	check("lab input available", InputMap.has_action("lab_apply"))
	if InputMap.has_action("lab_apply"):
		await press("lab_apply")
		check("no accidental damage", player.ph.organ_damage.is_empty())
		await press("details")
		await press("lab_apply")
		await press("lab_apply")
		check("self eyes only", player.ph.organ_damage.get("eyes",0) == 40 and not ph.organ_damage.has("eyes"))
		var vision = world.get_node("Vision/Mask")
		check("impaired view", vision.visible and vision.material.get_shader_parameter("severity") > 0)
		await press("lab_next")
		await press("lab_apply")
		check("self wound", player.ph.wounds.size() == 1)
		await press("lab_reset")
		check("restore self only", not vision.visible and player.ph.wounds.is_empty() and ph.wounds.size() == 1)
		await press("lab_boxes")
		var boxes = world.get_node("HUD/Volumes")
		check("organ boxes bound to real shapes", boxes.visible and boxes.shapes.size() == 8)
		check("readout", world.get_node("HUD/Status").text.contains("ml/min"))
		await press("lab_boxes")
		check("hide overlay", not boxes.visible)
	check("paired ears outside brain", body.has_node("EarL") and absf(body.get_node("EarL").position.x) > .12 and body.has_node("EarR"))
	check("heart raised", body.get_node("Heart").position.y > 1.3)
	player.take_hit("leg_l",110)
	player.take_hit("leg_r",110)
	Input.action_press("move_forward")
	Input.action_press("dash")
	for i in 18: await physics_frame
	await press("jump")
	check("only crawl", player.stance == 2 and player.velocity.length() > 0 and player.velocity.length() < 1.6)
	Input.action_release("move_forward")
	Input.action_release("dash")
	check("fine angle available",InputMap.has_action("fine_angle"))
	if InputMap.has_action("fine_angle"):
		var yaw: float = player.rotation.y
		Input.action_press("fine_angle")
		player._look(Vector2(.2,0))
		check("fine yaw",absf(player.rotation.y-yaw) < .12 and absf(player.rotation.y-yaw) > .01)
		Input.action_release("fine_angle")
	print("lab failures: ", failures)
	quit(int(failures > 0))
