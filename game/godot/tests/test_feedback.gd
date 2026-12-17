extends SceneTree
var failures := 0
func check(label: String, ok: bool):
	print("PASS " if ok else "FAIL ", label)
	if not ok: failures += 1

func _initialize(): call_deferred("run")
func run():
	var world = load("res://scenes/main.tscn").instantiate()
	root.add_child(world)
	var player = world.get_node("Player")
	var tool = player.get_node("Weapon")
	var dummy = world.get_node("Mannequin")
	player.position = Vector3(0,0.02,-5)
	Input.action_press("move_right")
	for i in 23: await physics_frame
	Input.action_release("move_right")
	check("steps play while moving", tool.has_node("Step") and tool.get_node("Step").stream != null)
	player.velocity = Vector3.ZERO
	player.position = Vector3(0,0.02,-5)
	dummy.ph.apply_damage(300.0, "oxy")
	dummy.ph.tick(901.0)
	for i in 40: await physics_frame
	check("viewmodel visible", player.has_node("HUD/Viewmodel") and player.get_node("HUD/Viewmodel").is_visible_in_tree())
	player.cam.look_at(dummy.get_node("Chest").global_position)
	tool._fire()
	var started := {"Shot":tool.get_node("Shot").playing, "Impact":tool.get_node("Impact").playing}
	check("actual ray hits dead puppet on floor", dummy.ph.wounds.size() == 1 and dummy.ph.state == dummy.ph.State.DEAD)
	for cue in ["Shot", "Impact"]:
		var sound = tool.get_node_or_null(cue)
		check(cue + " plays waveform", sound != null and started[cue] and sound.stream.data.size() > 1000)
	tool.view.kick = 1.0
	tool.view.update_pose(0.15,0.0)
	check("heavy visual follow-through", tool.view.kick > 0.0)
	tool.view.update_pose(0.25,0.0)
	check("prop settles", tool.view.kick == 0.0)
	check("greybox variants", tool.has_method("select_prop"))
	if tool.has_method("select_prop"):
		tool.select_prop(1)
		check("second prop", tool.view.variant_index == 1)
		tool.select_prop(2)
		var n: int = dummy.ph.wounds.size()
		player.cam.look_at(dummy.get_node("Chest").global_position)
		tool._fire()
		check("heat placeholder adds burn",dummy.ph.wounds.size() > n and dummy.ph.wounds.back().type == "burn")
		player.take_hit("arm_l",100)
		check("arm injury reduces handling", player.ph.arm_load() > 0)
	player.ph.go_down()
	await process_frame
	await process_frame
	check("viewmodel hidden downed", player.has_node("HUD/Viewmodel") and not player.get_node("HUD/Viewmodel").visible)
	await create_timer(0.9).timeout
	print("feedback failures: ", failures)
	quit(int(failures > 0))
