extends SceneTree
var failures := 0
func check(label:String,ok:bool):
	print("PASS " if ok else "FAIL ",label)
	if not ok: failures += 1
func _initialize(): call_deferred("run")
func frames(n):
	for i in n: await physics_frame
func run():
	var world = load("res://scenes/main.tscn").instantiate()
	root.add_child(world)
	var dummy = world.get_node("Mannequin")
	var player = world.get_node("Player")
	check("LAN mothballed",not world.has_node("LAN"))
	player._look(Vector2(.01,0))
	check("small motion splits between camera and free aim",player.rotation.y<0 and player.rotation.y>-.01 and is_equal_approx(player.get_node("Weapon").aim_offset.x-player.rotation.y,.01))
	var a = dummy.ph
	a.set_process(false)
	for leg in ["leg_l","leg_r"]: dummy.take_hit(leg,100)
	await frames(35)
	check("both legs force dummy prone",dummy.fallen > .99 and a.vital_pair_active())
	a.reset_test_subject()
	a.take_hit("arm_l",20)
	a.take_hit("arm_l",30)
	a.take_hit("chest",10)
	check("wound treatment",a.has_method("bandage"))
	if a.has_method("bandage"):
		check("one dressing",a.bandage("arm_l") and a.bleed_rate_ml_min == 75)
		a.toggle_tourniquet("arm_l")
		check("whole limb only",a.bleed_rate_ml_min == 25)
		a.tick(a.phys.tourniquet_delay_s)
		check("grace",a.limb_load("arm_l")==.5)
		a.tick(2)
		check("delayed damage",a.limb_load("arm_l")>.5)
		a.toggle_tourniquet("arm_l")
		check("uncovered wound resumes",a.bleed_rate_ml_min==75)
	a.reset_test_subject()
	a.apply_organ_damage("lung_l",90)
	a.apply_organ_damage("lung_r",90)
	a.tick(32)
	check("lung set fails rapidly",a.oxy_total>=250 and a.vital_pair_active())
	a.reset_test_subject()
	a.blood_ml=2000
	a.tick(1)
	check("60 percent loss incapacitates",a.oxy_total>=250 and a.vital_pair_active())
	a.go_down()
	check("shock to 200",a.revive() and a.oxy_total==200)
	a.reset_test_subject()
	var b=player.ph
	b.set_process(false)
	for val in [99,100,150,250,400]:
		b.oxy_total = 0
		b.apply_damage(val,"oxy")
		await frames(3)
		await process_frame
		await process_frame
		check("band %d"%val,player.can_move()==(val<250) and b.vital_pair_active()==(val<400) and (val<150 or player.stance>=1) and world.mask.visible==(val>=100))
	if b.get("stamina") != null:
		b.revive()
		b.stamina=10
		b.tick(1)
		check("surplus pays stamina and recovery",b.stamina>10 and b.oxy_total<200)
		var reserve:float=b.stamina
		b.apply_organ_damage("lung_l",100)
		b.apply_organ_damage("lung_r",100)
		b.tick(1)
		check("no regen with deficit",b.stamina==reserve)
	b.reset_test_subject()
	a.reset_test_subject()
	a.apply_organ_damage("lung_l",90)
	a.tick(10)
	check("one healthy lung has no surplus",a.oxygen_balance()==0 and a.oxy_total==0)
	a.reset_test_subject()
	a.apply_organ_damage("lung_l",45)
	a.tick(10)
	check("half capacity leaves half a brain surplus",a.oxygen_balance()==a.phys.brain_oxy_s*.5)
	a.reset_test_subject()
	a.blood_ml=2000
	a.support_oxy_s=12
	a.tick(1)
	check("sufficient external support counters deficit",a.oxy_total==0)
	a.reset_test_subject()
	check("no support on reset",a.support_oxy_s==0)
	print("recovery failures: ",failures)
	quit(int(failures>0))
