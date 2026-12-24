extends SceneTree
var failures:=0
func _initialize():call_deferred("run")
func endpoint():
	var v:=SubViewport.new()
	v.own_world_3d=true
	root.add_child(v)
	var world=load("res://scenes/campaign.tscn").instantiate()
	v.add_child(world)
	return world
func wait(n):
	for i in n:await physics_frame
func ck(label:String,ok:bool):
	print("PASS " if ok else "FAIL ",label)
	if not ok:failures+=1
func run():
	var host=endpoint()
	host.dedicated=true
	host.deploy("devhost","",0,"Doctor")
	var west=endpoint()
	west.deploy("join","127.0.0.1",0,"Doctor")
	await wait(36)
	ck("no bot backfill",west.dev and west.front.inactive.size()==7)
	var east=endpoint()
	east.deploy("join","127.0.0.1",1,"Support")
	await wait(36)
	ck("two opposing guests",west.slot==0 and east.slot==4 and east.front.inactive.size()==6)
	host.units[0].position=Vector3(-30,0,0)
	host.units[4].position=Vector3(-24,0,0)
	await wait(24)
	var shooter=east.units[4]
	var tool=shooter.get_node("Weapon")
	shooter.rotation.y=PI*.5
	shooter.cam.rotation.x=-.055
	tool._fire()
	ck("instant presentation without fake confirmation",tool.view.flash>0 and tool.confirmed_hits==0)
	await wait(24)
	ck("guests get distinct cues",tool.confirmed_hits==1 and west.strikes==1 and east.strikes==0)
	host.set_bots(1,2)
	await wait(20)
	ck("host bot changes replicate",west.front.inactive.size()==3 and east.front.inactive.size()==3)
	host.set_bots(0,0)
	host.restart()
	await wait(32)
	ck("dev reset preserves peers",west.epoch==1 and east.epoch==1 and west.units[0].ph.wounds.is_empty() and west.front.inactive.size()==6)
	var ally=endpoint()
	ally.deploy("join","127.0.0.1",0,"Corpsman")
	await wait(36)
	ck("same faction peer joins",ally.slot==1)
	host.units[0].position=Vector3(-30,0,0)
	host.units[1].position=Vector3(-26,0,0)
	host.units[4].position=Vector3(-22,0,0)
	await wait(24)
	var friendly=west.units[0].get_node("Weapon")
	west.units[0].rotation.y=-PI*.5
	west.units[0].cam.rotation.x=-.08
	friendly._fire()
	await wait(25)
	ck("teammate wounded on server and guest",host.units[1].ph.wounds.size()==1 and ally.units[1].ph.bleed_rate_ml_min>0)
	ck("friendly hit feedback",friendly.confirmed_hits==1 and ally.strikes==1)
	ck("shooter and opponent behind teammate untouched",host.units[0].ph.wounds.is_empty() and host.units[4].ph.wounds.is_empty())
	print("dev peers failures: ",failures)
	quit(int(failures>0))
