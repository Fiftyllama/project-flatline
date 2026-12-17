extends SceneTree

var failures := 0

func _initialize() -> void:
	call_deferred("run")

func check(label: String, ok: bool) -> void:
	print("PASS " if ok else "FAIL ", label)
	if not ok: failures += 1

func endpoint():
	var view := SubViewport.new()
	view.own_world_3d = true
	root.add_child(view)
	var player = load("res://scenes/player.tscn").instantiate()
	view.add_child(player)
	player.set_physics_process(false)
	var lan = load("res://scripts/lan.gd").new()
	lan.name = "LAN"
	view.add_child(lan)
	return lan

func run() -> void:
	if not ResourceLoader.exists("res://scripts/lan.gd"):
		check("LAN adapter exists", false)
		quit(1)
		return
	var host = endpoint()
	var guest = endpoint()
	check("offline by default", host.peer == null and guest.peer == null)
	var port := randi_range(30000, 45000)
	check("listen", host.start("--host", port) == OK)
	check("join", guest.start("--join=127.0.0.1", port) == OK)
	host.player.position.x = 4
	guest.player.position.x = 1
	for i in 120:
		await physics_frame
		if host.avatar.visible and guest.avatar.visible: break
	check("two visible block avatars", host.avatar.visible and guest.avatar.visible and host.avatar.get_child(0) is MeshInstance3D)
	check("bidirectional positions", host.avatar.position.x == 1 and guest.avatar.position.x == 4)
	guest.player.position.x = 3
	for i in 15: await physics_frame
	check("movement replicated", host.avatar.position.x == 3)
	var patient = guest.player.ph
	patient.take_hit("arm_l", 20)
	patient.take_hit("arm_r", 20)
	var flow: float = patient.bleed_rate_ml_min
	var key := InputEventKey.new()
	key.pressed = true
	key.keycode = KEY_J
	host._unhandled_input(key)
	for i in 15: await physics_frame
	check("one dressing", patient.bleed_rate_ml_min > 0 and patient.bleed_rate_ml_min < flow)
	patient.apply_damage(300,"oxy")
	for i in 15: await physics_frame
	check("blackout distinct from arrest",host.tag.text.contains("UNCONSCIOUS") and not host.conscious)
	patient.go_down()
	guest.player.position.x = -4
	for i in 15: await physics_frame
	key.keycode = KEY_K
	host._unhandled_input(key)
	for i in 15: await physics_frame
	check("no distant revival", not guest.player.can_move())
	guest.player.position.x = 3
	for i in 15: await physics_frame
	host._unhandled_input(key)
	for i in 15: await physics_frame
	check("nearby revival", guest.player.can_move())
	print("LAN failures: ", failures)
	quit(int(failures > 0))
