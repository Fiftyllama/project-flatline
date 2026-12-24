extends SceneTree

var failures := 0
var space: PhysicsDirectSpaceState3D

func _initialize() -> void:
	call_deferred("run")

func check(ok: bool, label: String) -> void:
	if not ok:
		print("FAIL ", label)
		failures += 1

func hit(a: Vector3, b: Vector3) -> Vector3:
	return space.intersect_ray(PhysicsRayQueryParameters3D.create(a, b)).get("position", Vector3.INF)

func clear_box(center: Vector3, size: Vector3) -> bool:
	var box := BoxShape3D.new()
	box.size = size
	var query := PhysicsShapeQueryParameters3D.new()
	query.shape = box
	query.transform.origin = center
	return space.intersect_shape(query).is_empty()

func run() -> void:
	if not ResourceLoader.exists("res://scripts/wastes.gd"):
		print("FAIL missing wasteland")
		quit(1)
		return
	var map: Node3D = load("res://scripts/wastes.gd").new()
	root.add_child(map)
	await physics_frame
	await physics_frame
	space = map.get_world_3d().direct_space_state
	for z in [-8, 0, 8]:
		check(clear_box(Vector3(0, 1.2, z), Vector3(99, 2.3, 2)), "lane %d" % z)
		for x in range(-48, 49, 4):
			var p := Vector3(x, 0, z)
			check(hit(p + Vector3.UP, p + Vector3.DOWN).distance_to(p) < 0.01, "floor %s" % p)
	for edge in [Vector3(50, 0, 0), Vector3(0, 0, 18)]:
		for sign_x in [-1, 1]:
			var wall: Vector3 = edge * sign_x + Vector3.UP
			check(hit(wall + wall.direction_to(Vector3.UP) * 2, wall - wall.direction_to(Vector3.UP) * 2).distance_to(wall) < 0.02, "wall %s" % wall)
	for s in [-1, 1]:
		var cot := Vector3(40*s, 0, 4*s)
		check(clear_box(cot + Vector3.UP * 1.1, Vector3(2, 2.1, 6)), "open triage entrance")
		check(hit(cot + Vector3.UP, cot + Vector3.UP*5).is_finite(), "triage roof")
		check(clear_box(Vector3(s*36, 1.1, 0), Vector3(3, 2.1, 12)), "spawn")
		for z in [4, 12]:
			var a := Vector3(-32, 0.75, s*z)
			check(hit(a, a + Vector3.RIGHT*32).is_finite(), "west cover %s" % a)
			check(hit(a + Vector3.RIGHT*64, a + Vector3.RIGHT*32).is_finite(), "east cover %s" % a)
	check(not map.find_children("*", "DirectionalLight3D", true, false).is_empty(), "sun")
	check(map.get_world_3d().environment != null and map.get_world_3d().environment.sky != null, "sky")
	check(map.has_method("set_owners"), "objective ownership")
	if map.has_method("set_owners"):
		map.call("set_owners", [0, 0, -1, 1, 1])
		var colors: Array[Color] = []
		for i in 5:
			var marker := map.get_node("Relay%d" % i) as MeshInstance3D
			check(marker.position.x == 20*i-40 and marker.position.z == 0, "relay %d" % i)
			colors.append(marker.material_override.albedo_color)
		check(colors[0] == colors[1] and colors[0].g > colors[0].r, "teal west")
		check(colors[4] == colors[3] and colors[4].r > colors[4].g, "orange east")
		check(colors[2] != colors[0] and colors[2] != colors[4], "neutral center")
		map.call("set_owners", [0, -1, 1, 1, 1])
		check(map.get_node("Relay1").material_override.albedo_color == colors[2], "neutralize")
		check(map.get_node("Relay2").material_override.albedo_color == colors[4], "capture")
	if "--views" in OS.get_cmdline_user_args() and DisplayServer.get_name() != "headless":
		var camera := Camera3D.new()
		map.add_child(camera)
		var shots := {
			"west": [Vector3(-35, 1.7, 1), Vector3(-40, 1.6, -3)],
			"lane": [Vector3(-30, 1.7, 0), Vector3(0, 1.7, 0)],
			"overview": [Vector3(0, 53, 22), Vector3.ZERO],
		}
		DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path("res://.godot"))
		for shot in shots:
			camera.look_at_from_position(shots[shot][0], shots[shot][1])
			await RenderingServer.frame_post_draw
			var image := root.get_texture().get_image()
			check(image.save_png("res://.godot/wastes_%s.png" % shot) == OK, shot)
	print("wastes failures: ", failures)
	quit(int(failures > 0))
