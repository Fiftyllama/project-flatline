extends SceneTree
func _initialize():call_deferred("run")
func snap(tag):
	for i in 8: await process_frame
	await RenderingServer.frame_post_draw
	print(tag,root.get_texture().get_image().save_png(OS.get_environment("FLATLINE_CAPTURE_DIR").path_join("cut-"+tag+".png")))
func run():
	var world=load("res://scenes/campaign.tscn").instantiate()
	root.add_child(world)
	await snap("lobby")
	world.deploy("solo","",0,"Doctor")
	await snap("field")
	world.units[0].take_hit("arm_l",50)
	world.toggle_care(true)
	await snap("clinic")
	world.close_panel()
	world.toggle_pack()
	await snap("pack")
	world.close_panel()
	world.front.remaining=.1
	for i in 22: await physics_frame
	await snap("result")
	quit()
