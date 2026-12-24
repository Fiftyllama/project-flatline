extends SceneTree
var fails:=0
func ck(label:String,ok:bool):
	print("PASS " if ok else "FAIL ",label)
	if not ok:fails+=1
func _initialize():call_deferred("run")
func wait(n):
	for i in n:await physics_frame
func run():
	var world=load("res://scenes/campaign.tscn").instantiate()
	root.add_child(world)
	ck("dev controls",world.has_method("set_bots"))
	if not world.has_method("set_bots"): quit(1);return
	world.deploy("dev","",0,"Doctor")
	world.set_bots(0,0)
	await wait(4)
	ck("solo dev",world.units[0].visible and not world.units[4].visible and world.front.winner==-1)
	world.set_bots(0,1)
	var me=world.units[0];var other=world.units[4]
	var tool=me.get_node("Weapon")
	world.front.humans[4]=true
	other.position=me.position+Vector3.RIGHT*5
	other.rotation.y=PI/2
	await wait(5)
	ck("one opponent",other.visible and not world.units[5].visible)
	var origin:Vector3=me.cam.global_position
	var head=other.get_node("Head")
	var point:Vector3=head.global_position+Vector3(0,.143,0)
	var inner:float=tool.free_look(Vector2(.005,0)).x
	tool.free_look(Vector2(.13,0))
	var outer:float=tool.free_look(Vector2(.005,0)).x
	ck("camera contribution grows with offset",inner>0 and outer>inner and outer<.005)
	tool.aim_offset=Vector2.ZERO
	tool.select_prop(1)
	tool.resolve(origin,origin.direction_to(point))
	ck("grazed skull not brain",other.ph.wounds.size()==1 and other.ph.organ_damage.is_empty() and other.ph.vital_pair_active())
	tool.resolve(origin,origin.direction_to(other.get_node("Brain").global_position))
	ck("brain intersection terminal",other.ph.truly_dead)
	other.ph.reset_test_subject()
	var bot=other.get_node("Weapon")
	bot.resolve(other.cam.global_position,Vector3.LEFT)
	ck("same anatomical path for bots",not me.ph.wounds.is_empty())
	me.ph.reset_test_subject()
	world.pressure=0
	world.present(4,-1,origin+Vector3(5,0,1),origin+Vector3(3,0,1),true)
	ck("short blocked path",world.pressure==0)
	world.present(4,-1,origin+Vector3(5,0,1),origin+Vector3(-3,0,1),false)
	ck("suppression is not injury",world.pressure>0 and me.ph.wounds.is_empty())
	ck("animated feedback",world.effects.get_child_count()>0 and tool.confirmed_hits==2)
	world.front.remaining=.01
	await wait(130)
	ck("recovery, no dev round end",world.pressure==0 and not world.ended)
	print("pass failures: ",fails)
	quit(int(fails>0))
