extends SceneTree
var fails := 0
func ck(label:String, result:bool):
	print("PASS " if result else "FAIL ",label)
	if not result: fails+=1
func _initialize(): call_deferred("run")
func wait(n):
	for i in n: await physics_frame
func run():
	if not ResourceLoader.exists("res://scenes/campaign.tscn"):
		ck("deploy scene exists",false)
		quit(1)
		return
	var world=load("res://scenes/campaign.tscn").instantiate()
	root.add_child(world)
	current_scene=world
	await wait(3)
	ck("deploy screen",world.units.is_empty() and world.lobby.visible)
	world.deploy("solo", "", 0, "Doctor")
	await wait(6)
	ck("8 combatants",world.units.size()==8 and world.front.humans.size()==1)
	var me=world.units[0]
	var buddy=world.units[1]
	ck("one camera",root.get_camera_3d()==me.cam and me.role=="Doctor")
	ck("hospital",world.hospital(0))
	var start:Vector3=me.position
	Input.action_press("move_forward")
	await wait(20)
	Input.action_release("move_forward")
	ck("advance towards midpoint",me.position.x>start.x+.3)
	buddy.position=me.position+Vector3.RIGHT*1.1
	buddy.ph.go_down()
	world.intent({"op":"drag"})
	ck("drag teammate",world.drags.get(0,-1)==1)
	world.intent({"op":"drag"})
	ck("release teammate",not world.drags.has(0))
	world.toggle_care()
	ck("examine buddy",world.clinic.visible and world.patient==1)
	world.close_panel()
	world.toggle_pack()
	ck("grid reflects role supplies",world.pack.count_item("packing")==me.kit.stock.packing)
	world.pack._equipped=true
	ck("inventory",world.pack.visible and not world.clinic.visible)
	world.close_panel()
	var prior:float=me.ph.blood_ml
	world.apply_order(0,{"op":"heal","blood":9999})
	ck("no remote lab",me.ph.blood_ml==prior)
	world.front.remaining=.01
	await wait(10)
	ck("timer result",world.front.winner!=-1)
	world.restart()
	await wait(10)
	ck("clean rematch",world.front.winner==-1 and world.units[1].ph.vital_pair_active())
	print("campaign failures: ",fails)
	quit(int(fails>0))
