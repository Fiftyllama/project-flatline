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
	dummy.ph.go_down()
	dummy.ph.tick(dummy.ph.window_remaining_s + 1.0)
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
	check("four named props", tool.PROPS == ["Pistol", "Bolt-action rifle", "SMG", "MG"])
	if tool.PROPS.size() == 4:
		tool._physics_process(0.5)
		var counts := []
		var pitches := []
		var kicks := []
		var trigger := InputEventJoypadMotion.new()
		trigger.axis = JOY_AXIS_TRIGGER_RIGHT
		for index in 4:
			var key := InputEventKey.new()
			key.keycode = KEY_1 + index
			key.pressed = true
			tool._unhandled_input(key)
			check("key selects prop %d" % index, tool.view.variant_index == index)
			var n: int = dummy.ph.wounds.size()
			trigger.axis_value = 1
			tool._unhandled_input(trigger)
			check("distinct sound and motion %d" % index, not pitches.has(tool.get_node("Shot").pitch_scale) and not kicks.has(tool.view.kick))
			pitches.append(tool.get_node("Shot").pitch_scale)
			kicks.append(tool.view.kick)
			for frame in 30: tool._physics_process(1.0/60)
			trigger.axis_value = 0
			tool._unhandled_input(trigger)
			counts.append(dummy.ph.wounds.size() - n)
			tool._fire()
			if index < 2: check("single press recovery %d" % index, dummy.ph.wounds.size()-n == 2-index)
			n = dummy.ph.wounds.size()
			for frame in 60: tool._physics_process(1.0/60)
			check("release stops repeats",dummy.ph.wounds.size() == n)
		check("single and distinct held cadences",counts[0] == 1 and counts[1] == 1 and counts[2] > counts[3] and counts[3] > 1)
	var bandage := InputEventKey.new()
	bandage.keycode = KEY_B
	bandage.pressed = true
	tool._unhandled_input(bandage)
	check("outside care no free dressing", not dummy.ph.wounds.any(func(item): return item.dressed))
	check("bounded free aim available", tool.has_method("free_look"))
	if tool.has_method("free_look"):
		player.position.z += 3.0
		player.cam.look_at(dummy.get_node("Chest").global_position)
		var center: Vector2 = root.get_visible_rect().size * .5
		var small := Vector2(.025,-.015)
		var rest: Vector2 = tool.free_look(small)
		check("small turn stays inside view",rest.x>0 and rest.x<small.x and rest.y<0 and (rest+tool.aim_offset).is_equal_approx(small) and tool.view.position.x > center.x and tool.view.position.y < center.y)
		var spill: Vector2 = tool.free_look(Vector2(1,0))
		check("large turn overflows and ray leaves dummy",spill.x > .75 and spill.x < 1 and tool._aimed_casualty() == null)
		check("edge passes full turn",tool.free_look(Vector2.RIGHT).is_equal_approx(Vector2.RIGHT))
		tool.free_look(Vector2(-tool.AIM_LIMIT.x*PI/(2*.8),-small.y))
		check("reversal restores ray and marker",tool.view.position.is_equal_approx(center) and tool._aimed_casualty() == dummy)
	player.take_hit("arm_l",player.ph.phys.limb_failure)
	check("arm injury reduces handling", player.ph.arm_load() > 0 and player.can_move())
	for failed in [1,2]:
		if failed == 2: player.take_hit("arm_r",player.ph.phys.limb_failure)
		for index in 4:
			tool.select_prop(index)
			tool._physics_process(1.0)
			var before: int = dummy.ph.wounds.size()
			tool._fire()
			var allowed: bool = failed == 1 and index == 0
			check("%d failed, prop %d" % [failed,index], dummy.ph.wounds.size() == before + int(allowed) and (tool.view.kick > 0) == allowed)
	player.ph.go_down()
	await process_frame
	await process_frame
	check("viewmodel hidden downed", player.has_node("HUD/Viewmodel") and not player.get_node("HUD/Viewmodel").visible)
	await create_timer(0.9).timeout
	print("feedback failures: ", failures)
	quit(int(failures > 0))
