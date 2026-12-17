extends SceneTree
var failures := 0
func check(label:String,ok:bool):
	print("PASS " if ok else "FAIL ",label)
	if not ok: failures+=1
func _initialize(): call_deferred("run")
func run():
	var world = load("res://scenes/main.tscn").instantiate()
	root.add_child(world)
	var dummy = world.get_node("Mannequin")
	var a = dummy.ph
	a.set_process(false)
	a.take_hit("leg_l",20)
	var baseline:float=a.bleed_rate_ml_min
	a.go_down()
	check("arrest slows loss",a.bleed_rate_ml_min < baseline)
	a.tick(60)
	check("effective flow matches display",is_equal_approx(5000-a.blood_ml,a.bleed_rate_ml_min))
	check("revival restores unclosed flow",a.revive() and a.bleed_rate_ml_min==baseline)
	await physics_frame
	await process_frame
	await process_frame # Observe after the adapter's first idle update.
	check("pool projects on ground",dummy.blood_pool is Decal and dummy.blood_pool.visible and dummy.blood_pool.top_level)
	var mark:Vector3=dummy.blood_pool.global_position
	dummy.position.x+=2
	await process_frame
	check("mark stays behind",dummy.blood_pool.global_position==mark)
	check("two wound paths",a.has_method("pack_wound"))
	if a.has_method("pack_wound"):
		check("ordinary wound dress once",not a.pack_wound(0) and a.dress_wound(0) and not a.dress_wound(0))
		a.take_hit("leg_l",50)
		check("deep wound rejects dressing",not a.dress_wound(1) and not a.bandage())
		check("packing precedes dressing",a.pack_wound(1) and not a.pack_wound(1) and a.dress_wound(1) and a.bleed_rate_ml_min==0)
	var tool=world.get_node("Player/Weapon")
	check("per-prop feed",tool.has_method("feed_state"))
	if tool.has_method("feed_state"):
		tool.select_prop(1)
		var feed=tool.feed_state()
		var initial:int=feed.rounds
		tool._fire()
		tool.cooldown=0
		check("manual cycle pending",not feed.chamber and not tool.can_fire())
		tool.select_prop(0)
		check("independent state",tool.feed_state().chamber)
		tool.select_prop(1)
		tool.cycle()
		check("ready after cycle",feed.chamber and feed.rounds==initial-1)
		tool.cycle()
		check("no duplicate debit",feed.rounds==initial-1)
		var spare:int=feed.spare
		tool.swap_mag()
		check("swap retains chamber and partial magazine",feed.chamber and feed.rounds==spare and feed.spare==initial-1)
		check("fictional wound profiles",tool.profile().deep and tool.profile().brute<30 and tool.profile().flow>75)
		var profile=tool.profile()
		a.reset_test_subject()
		dummy.take_hit("chest",profile.brute,"brute","liver",profile)
		check("independent damage channels",a.organ_damage.liver==20 and a.wounds[0].damage==profile.brute and a.bleed_rate_ml_min==profile.flow and a.wounds[0].needs_pack)
		await create_timer(.65).timeout
	check("modal controls",world.has_method("set_panel"))
	if world.has_method("set_panel"):
		world.set_panel("Pack")
		check("inventory exclusively open",world.get_node("Pack").visible and not world.get_node("Care").visible)
		check("input paused not physiology",not tool.is_physics_processing() and not world.get_node("Player").is_physics_processing() and world.get_node("Player/Physiology").is_processing())
		world.set_panel("Care")
		check("care exclusively open",not world.get_node("Pack").visible and world.get_node("Care").visible)
		world.set_panel("")
		check("control resumes",tool.is_physics_processing() and world.get_node("Player").is_physics_processing())
	var self_ph=world.get_node("Player").ph
	self_ph.go_down()
	world.set_panel("Care")
	check("no self revival menu in arrest",world.panel.is_empty())
	print("field failures: ",failures)
	quit(int(failures>0))
