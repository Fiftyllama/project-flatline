extends SceneTree

var failures := 0

func _initialize() -> void:
	call_deferred("run")

func check(label: String, ok: bool) -> void:
	print("PASS " if ok else "FAIL ", label)
	if not ok: failures += 1

func run() -> void:
	var path := "res://scripts/field_avatar.gd"
	check("field avatar available", ResourceLoader.exists(path))
	if failures:
		quit(1)
		return
	var actor = load("res://scenes/player.tscn").instantiate()
	root.add_child(actor)
	actor.set_physics_process(false)
	var rest := {}
	for child in actor.get_children():
		if child is Area3D: rest[child] = child.transform
	var camera: Transform3D = actor.get_node("Camera").transform
	var body: Transform3D = actor.get_node("Body").transform
	var avatar = load(path).new()
	actor.add_child(avatar)
	avatar.configure(0, "Rifleman", false)
	check("remote geometry only", avatar.visible and not avatar.find_children("*", "MeshInstance3D", true, false).is_empty() and avatar.find_children("*", "CollisionObject3D", true, false).is_empty())
	var scarf = avatar.get_node("Chest/Scarf")
	var west: Color = scarf.material_override.albedo_color
	for role in ["Rifleman", "Corpsman", "Doctor", "Support"]:
		avatar.configure(1, role, false)
		check(role + " kit visible", avatar.get_node("Chest/" + role).is_visible_in_tree())
	var east: Color = scarf.material_override.albedo_color
	check("teal vs orange", west.g > west.r and east.r > east.g)
	avatar.pose(0, true, false, .12)
	check("opposed stride", actor.get_node("LegL").position.z * actor.get_node("LegR").position.z < 0)
	avatar.pose(1, false, false, 1.0)
	check("crouched head", actor.get_node("Head").position.y < 1.3)
	avatar.pose(1, true, false, .04)
	var feet_clear := true
	for label in ["LegL", "LegR"]:
		var foot: Vector3 = actor.get_node(label).transform * Vector3(0,-.44,0)
		feet_clear = feet_clear and foot.y > -.04
	check("crouched stride above floor", feet_clear)
	avatar.pose(2, false, false, 1.0)
	var prone: Vector3 = actor.get_node("Head").position
	check("prone head forward", prone.y < .65 and prone.z < -.5)
	avatar.configure(0, "Doctor", true)
	avatar.pose(2, false, true, .1)
	var falling: float = actor.get_node("Head").position.y
	avatar.pose(2, false, true, 1.0)
	var head = actor.get_node("Head")
	check("hidden local still falls", not avatar.visible and prone.y > falling and falling > head.position.y and head.position.y < .3)
	check("fallen organ follows shell", actor.get_node("Brain").transform.is_equal_approx(head.transform) and actor.get_node("Heart").position.y < .3)
	for part in avatar.get_children():
		check(str(part.name) + " aligned", part.transform.is_equal_approx(actor.get_node(str(part.name)).transform))
	await physics_frame
	await physics_frame
	var ray := PhysicsRayQueryParameters3D.create(head.global_position + Vector3.UP, head.global_position - Vector3.UP)
	ray.collide_with_bodies = false
	ray.collide_with_areas = true
	check("fallen head ray", actor.get_world_3d().direct_space_state.intersect_ray(ray).get("collider") == head)
	avatar.pose(0, false, false, 1.0)
	var restored := true
	for area in rest: restored = restored and area.transform.is_equal_approx(rest[area])
	check("all regions and organs restored", restored)
	check("camera and capsule untouched", actor.get_node("Camera").transform == camera and actor.get_node("Body").transform == body)
	var view_path := "res://scripts/waste_view.gd"
	check("match view available", ResourceLoader.exists(view_path))
	if ResourceLoader.exists(view_path):
		var weapon = actor.get_node("Weapon")
		weapon.set_physics_process(false)
		weapon.view.free()
		weapon.view = load(view_path).new()
		actor.get_node("HUD").add_child(weapon.view)
		var overflow: Vector2 = weapon.free_look(Vector2(.03, .01))
		var marker: Vector2 = weapon.view.position
		check("independent aim", overflow.x>0 and overflow.x<.03 and marker.x > root.size.x * .5)
		for i in 4:
			weapon.select_prop(i)
			weapon.view.kick = 1.0
			weapon.view.confirm = .14
			weapon.view.update_pose(.02, 4.0)
			await process_frame
			await process_frame
			check(weapon.PROPS[i] + " pose retains aim", weapon.view.variant_index == i and weapon.view.kick < 1.0 and weapon.view.position == marker)
	print("avatar failures: ", failures)
	quit(int(failures > 0))
