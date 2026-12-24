extends SceneTree
var fails:=0
func _initialize(): call_deferred("run")
func ck(label:String,ok:bool):
	print("PASS " if ok else "FAIL ", label)
	if not ok:fails+=1
func steps(n):
	for i in n:await physics_frame
func endpoint():
	var v:=SubViewport.new()
	v.own_world_3d=true
	root.add_child(v)
	var world=load("res://scenes/campaign.tscn").instantiate()
	v.add_child(world)
	return world
func run():
	var host=endpoint()
	var guest=endpoint()
	host.deploy("host","",0,"Doctor")
	guest.deploy("join","127.0.0.1",1,"Support")
	for i in 150:
		await physics_frame
		if guest.slot>=0:break
	ck("host assigns live slot",guest.slot>=4 and host.front.humans.size()==2)
	if guest.slot>=0:
		var i:int=guest.slot
		var remote=host.units[i]
		var local=guest.units[i]
		ck("team and role",local.role=="Support" and remote.team==1)
		var start:Vector3=remote.position
		Input.action_press("move_forward")
		await steps(26)
		Input.action_release("move_forward")
		await steps(12)
		ck("host simulates guest controls",remote.position.distance_to(start)>.45 and local.position.distance_to(remote.position)<1.5)
		remote.take_hit("arm_l",25)
		await steps(15)
		ck("wounds arrive",local.ph.wounds.size()==remote.ph.wounds.size() and local.ph.wounds.size()>0)
		guest.intent({"op":"heal","blood":9999})
		await steps(6)
		ck("host rejects forged healing",remote.ph.blood_ml<=5000)
		for index in 8: host.front.humans[index]=true
		host.units[0].position=Vector3(-31,0,0)
		remote.position=Vector3(-27,0,0)
		await steps(16)
		local.rotation.y=PI*.5
		local._pitch=-.08
		local.cam.rotation.x=-.08
		await steps(12)
		var injuries:int=host.units[0].ph.wounds.size()
		local.get_node("Weapon")._fire()
		await steps(24)
		ck("guest gets confirmed impact",local.get_node("Weapon").get("confirmed_hits")==1)
		ck("host receives distinct hit pulse",host.get("strikes")==1)
		ck("remote impact resolves on host",host.units[0].ph.wounds.size()>injuries)
		ck("replicated impact",guest.units[0].ph.wounds.size()==host.units[0].ph.wounds.size())
		guest.toggle_care(true)
		guest.clinic.request.emit("dress:0")
		await steps(235)
		ck("remote care completed and replicated",remote.ph.wounds[0].dressed and local.ph.wounds[0].dressed)
		guest.close_panel()
		host.front.remaining=.01
		await steps(20)
		ck("match result replicates",guest.ended and guest.front.winner==host.front.winner)
		host.restart()
		await steps(30)
		ck("peers share fresh round",not guest.ended and guest.epoch==host.epoch and guest.slot==i)
		guest.get_parent().queue_free()
		await steps(60)
		ck("bot takes disconnected slot",not host.front.humans.has(i))
	print("network match failures: ",fails)
	quit(int(fails>0))
