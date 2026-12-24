extends SceneTree
func _initialize():call_deferred("run")
func endpoint():
	var v:=SubViewport.new()
	v.own_world_3d=true
	root.add_child(v)
	var world=load("res://scenes/campaign.tscn").instantiate()
	v.add_child(world)
	return world
func run():
	var server=endpoint()
	if server.get("dedicated")==null:
		print("FAIL no dedicated option")
		quit(1);return
	server.dedicated=true
	server.deploy("host","",0,"Doctor")
	var a=endpoint()
	var b=endpoint()
	a.deploy("join","127.0.0.1",0,"Doctor")
	for i in 30:await physics_frame
	var waiting:bool=server.slot==-1 and server.front.remaining==3600 and a.slot>=0
	b.deploy("join","127.0.0.1",1,"Corpsman")
	for i in 45:await physics_frame
	var started:bool=server.front.remaining<3600 and b.slot>=4 and server.seats.size()==2
	server.front.remaining=.01
	for i in 540:await physics_frame
	print("waiting ",waiting," started ",started," round ",server.epoch," peers ",a.epoch," ",b.epoch)
	var failed:=int(not (waiting and started and server.epoch==1 and a.epoch==1 and b.epoch==1))
	print("dedicated failures: ",failed)
	quit(failed)
