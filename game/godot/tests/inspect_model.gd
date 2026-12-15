extends SceneTree
## Prints the imported model's AABB so we can align the hitboxes. Run:
##   godot --headless --path game/godot -s res://tests/inspect_model.gd

func _initialize() -> void:
	var scene := load("res://assets/characters/base_characters/Superhero_Male_FullBody.gltf")
	if scene == null:
		print("MODEL: FAILED TO LOAD")
		quit(1)
		return
	var m = scene.instantiate()
	root.add_child(m)
	var aabb: AABB = AABB()
	var first := true
	for mesh in _find_meshes(m):
		if mesh is MeshInstance3D and mesh.mesh:
			var box: AABB = mesh.global_transform * mesh.get_aabb()
			if first:
				aabb = box
				first = false
			else:
				aabb = aabb.merge(box)
	print("MODEL AABB size: ", aabb.size)
	print("MODEL AABB pos : ", aabb.position)
	# skeleton bone names (first 30)
	var skel = _find_skeleton(m)
	if skel:
		var names: Array = []
		for i in range(mini(skel.get_bone_count(), 30)):
			names.append(skel.get_bone_name(i))
		print("BONES: ", ", ".join(names))
	else:
		print("BONES: none found")
	quit(0)

func _find_meshes(node, out: Array = []) -> Array:
	if node is MeshInstance3D:
		out.append(node)
	for c in node.get_children():
		_find_meshes(c, out)
	return out

func _find_skeleton(node) -> Node:
	if node is Skeleton3D:
		return node
	for c in node.get_children():
		var r = _find_skeleton(c)
		if r:
			return r
	return null
