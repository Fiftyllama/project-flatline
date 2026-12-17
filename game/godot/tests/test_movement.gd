extends SceneTree
var failed := 0
func check(label: String, ok: bool):
	print("PASS " if ok else "FAIL ", label)
	if not ok: failed += 1

func _initialize():
	call_deferred("run")

func frames(count: int):
	for i in count: await physics_frame

func run():
	var world = load("res://scenes/main.tscn").instantiate()
	root.add_child(world)
	current_scene = world
	var p = world.get_node("Player")
	await frames(40)
	Input.action_press("move_forward")
	await frames(2)
	check("gradual start", p.velocity.z < 0 and p.velocity.z > -4)
	await frames(20)
	var walk: float = -p.velocity.z
	Input.action_release("move_forward")
	await frames(12)
	check("braking", walk > 3 and absf(p.velocity.z) < 0.01)
	check("pad and stance bindings", InputMap.has_action("stance_crouch") and InputMap.has_action("look_right"))
	if InputMap.has_action("stance_crouch"):
		Input.action_press("stance_crouch")
		await frames(18)
		Input.action_release("stance_crouch")
		check("crouch physically lowers camera and capsule", p.cam.global_position.y < 1.25 and p.get_node("Body").shape.height < 1.4)
		Input.action_press("look_right")
		await frames(10)
		Input.action_release("look_right")
		check("right stick turns", p.rotation.y < -0.1)
	check("course loaded", world.has_node("LowGate"))
	p.rotation.y = 0
	p.position = Vector3(0,0.01,0)
	await frames(4)
	Input.action_press("stance_crouch")
	await frames(3)
	Input.action_release("stance_crouch")
	check("low gate blocks standing", p.stance == 1 and p.blocked)
	Input.action_press("stance_prone")
	await frames(12)
	Input.action_release("stance_prone")
	check("prone eye height", p.cam.global_position.y < 0.55)
	Input.action_press("tilt_right")
	await frames(12)
	check("lean", p.cam.position.x > 0.2)
	Input.action_release("tilt_right")
	Input.action_press("retry_course")
	await frames(6)
	Input.action_release("retry_course")
	check("restart from spawn", current_scene != world and current_scene.get_node("Player").position.z > 5)
	var actor = current_scene.get_node("Player")
	var tool = actor.get_node("Weapon")
	var patient = current_scene.get_node("Mannequin")
	check("gate blocks interaction", tool._aimed_casualty() == null)
	actor.position = Vector3(0,0.02,-5)
	await frames(5)
	check("patient selectable", tool._aimed_casualty() == patient)
	patient.ph.bleed_rate_ml_min = 20.0
	var press := InputEventKey.new()
	press.keycode = KEY_B
	press.pressed = true
	tool._unhandled_input(press)
	check("bandage reaches shared physiology", patient.ph.bleed_rate_ml_min == 0.0)
	Input.action_press("dash")
	Input.action_press("move_forward")
	await frames(22)
	check("sprint reaches higher speed", -actor.velocity.z > walk)
	Input.action_release("move_forward")
	Input.action_release("dash")
	await frames(40) # Let braking and the final footstep finish before teardown.
	print("movement failures: ", failed)
	quit(int(failed > 0))
