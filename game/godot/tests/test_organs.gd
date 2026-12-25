extends SceneTree
var failures:=0
func check(label:String,ok:bool):
	print("PASS " if ok else "FAIL ",label)
	if not ok: failures+=1
func _initialize(): call_deferred("run")
func run():
	var world=load("res://scenes/main.tscn").instantiate()
	root.add_child(world)
	var tool=world.get_node("Player/Weapon")
	var a=world.get_node("Mannequin").ph
	a.set_process(false)
	a.take_hit("arm_l",20)
	a.tick(120)
	print("TRACE blood ",a.blood_ml," brute ",a._type_totals().brute)
	check("bleeding alone never increases brute",a._type_totals().brute==20 and a.blood_ml<5000)
	a.toggle_tourniquet("arm_l")
	var blood:float=a.blood_ml
	a.tick(a.phys.tourniquet_delay_s+5)
	print("TRACE tourniquet blood ",a.blood_ml," brute ",a._type_totals().brute)
	check("TQ damage tracked separately",a.blood_ml==blood and a._type_totals().brute>20 and a.get("tq_damage")!=null)
	for i in 4:
		tool.select_prop(i)
		var profile=tool.profile()
		for slot in ["brain","lung_l","lung_r","liver","heart"]:
			a.reset_test_subject()
			var count:=4 if slot=="liver" else (1 if slot=="brain" and i!=0 else 2)
			for n in count:
				a.take_hit("chest",profile.brute,"brute",slot,profile)
				if n==0 and slot=="brain" and i==0: check("brain doubles demand",a.oxygen_balance()==0)
				if n==0 and slot.begins_with("lung"): check("half lung",a.oxygen_balance()==a.phys.brain_oxy_s*.5)
				if n==0 and slot=="heart" and i!=0: check("heart arrest without destruction",a.state==a.State.DOWNED and not a.truly_dead)
				if n==0 and slot=="heart" and i==0:
					for frame in 480: a.tick(1.0/60)
					print("TRACE heart 8s ",a.oxy_total)
					check("delirium within seconds",a.oxygen_band()==2)
				check("%s stage %d"%[slot,n+1],a.organ_destroyed.get(slot,false)==(n+1==count))
			if slot.begins_with("lung"): check("other lung sustains demand",a.oxygen_balance()==0)
	for actor in [world.get_node("Player"),world.get_node("Mannequin")]:
		check("organ scale",actor.get_node("Heart").get_child(0).shape.size.x<.14)
	check("narrow free aim",tool.AIM_LIMIT.is_equal_approx(Vector2(.112,.076)))
	tool.select_prop(1)
	tool._fire()
	var n:int=tool.feed_state().rounds
	tool._fire()
	check("second click cycles only",tool.feed_state().chamber and tool.feed_state().rounds==n-1)
	# The low-pitch cue can outlast a fixed scene timer on the dummy mixer.
	for sound in tool.get_children():
		if sound is AudioStreamPlayer: sound.stop()
	await create_timer(.5).timeout
	print("organ failures: ",failures)
	quit(int(failures>0))
