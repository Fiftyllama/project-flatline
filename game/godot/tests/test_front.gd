extends SceneTree

class Actor extends CharacterBody3D:
	var ph := preload("res://scripts/physiology.gd").new()

var units := []
var points := []
var front
var failures := 0

func _initialize() -> void:
	call_deferred("run")

func check(label: String, ok: bool) -> void:
	print("PASS " if ok else "FAIL ", label)
	if not ok: failures += 1

func box(body: PhysicsBody3D, size: Vector3, height: float) -> void:
	var shape := CollisionShape3D.new()
	shape.shape = BoxShape3D.new()
	shape.shape.size = size
	shape.position.y = height
	body.add_child(shape)

func frames(n: int) -> void:
	for step in n:
		await physics_frame
		front.advance(1.0 / 60)

func run() -> void:
	if not ResourceLoader.exists("res://scripts/front.gd"):
		check("match available", false)
		quit(1)
		return
	front = load("res://scripts/front.gd").new()
	root.add_child(front)
	front.rng.seed = 2026
	for x in range(-40, 41, 20): points.append(Vector3.RIGHT * x)
	for i in 8:
		var actor=load("res://scenes/player.tscn").instantiate()
		root.add_child(actor)
		actor.set_physics_process(false)
		actor.set_process_input(false)
		actor.get_node("Weapon").set_physics_process(false)
		actor.team=i/4
		actor.collision_layer=2
		actor.collision_mask=1
		actor.position = Vector3(-36 if i < 4 else 36, 0, (i % 4) * 2)
		units.append(actor)
		front.humans[i] = true
	front.setup(units, points)
	check("bases only", front.owners == [0,-1,-1,-1,1] and front.remaining == 3600)
	units[0].position = points[2]
	front.advance(20)
	check("cannot skip link", front.owners[2] == -1)
	units[0].position = points[1]
	front.advance(1)
	check("requires hold", front.owners[1] == -1)
	units[4].position = points[1]
	front.advance(10)
	check("contested", front.owners[1] == -1)
	units[4].position = Vector3(30,0,10)
	for i in range(1,5):
		units[0].position = points[i]
		front.advance(10)
	check("enemy base wins", front.winner == 0 and front.owners.count(0) == 5)
	var clock: float = front.remaining
	front.advance(60)
	check("result frozen", front.remaining == clock and not front.status_text().is_empty())
	front.setup(units, points)
	front.remaining = 1
	front.advance(2)
	check("time draw", front.winner == 2 and front.remaining == 0)
	front.setup(units, points)
	units[4].position = points[3]
	front.remaining = 10
	front.advance(10)
	check("time territory", front.winner == 1)
	front.setup(units, points)
	for i in 3: units[i].ph.go_down()
	front.advance(.1)
	check("potential rescuer", front.winner == -1)
	units[3].ph.apply_damage(units[3].ph.phys.oxy_blackout, "oxy")
	front.advance(.1)
	check("reversible blackout not a wipe", front.winner == -1)
	units[3].ph.go_down()
	front.advance(.1)
	check("no rescuer", front.winner == 1)
	var floor_body := StaticBody3D.new()
	root.add_child(floor_body)
	box(floor_body, Vector3(100,1,40), -.5)
	var wall := StaticBody3D.new()
	root.add_child(wall)
	wall.position.x = -30
	box(wall, Vector3(1,4,30), 2)
	for i in 8:
		units[i].ph.reset_test_subject()
		units[i].position = Vector3(-36 if i < 4 else 36,0, (i % 4)*2)
		units[i].velocity=Vector3.ZERO
	units[0].position.y = 1
	units[4].position = Vector3(-24,0,0)
	front.setup(units, points)
	front.humans.erase(0)
	await frames(220)
	check("moves, lands, blocked", units[0].position.x > -35 and units[0].position.x < -30 and units[0].is_on_floor())
	check("wall blocks shots", units[4].ph.wounds.is_empty())
	wall.queue_free()
	await frames(360)
	check("engages exposed enemy", not units[4].ph.wounds.is_empty())
	check("human untouched by pilot", units[4].position == Vector3(-24,0,0) and units[0].ph.wounds.is_empty())
	units[4].position = Vector3(36,0,0)
	units[0].position = Vector3(-30,0,0)
	units[1].position = Vector3(-25,0,0)
	units[1].ph.take_hit("leg_l", 70, "brute", "", {"deep": true})
	units[1].ph.go_down()
	front.setup(units, points)
	await frames(100)
	check("approaches before care", units[0].position.x > -29 and not units[1].ph.vital_pair_active())
	await frames(440)
	check("packs and dresses", units[1].ph.wounds[0].packed and units[1].ph.bleed_rate_ml_min == 0)
	check("revives in range", units[1].ph.vital_pair_active() and units[1].ph.organ_damage.has("heart"))
	for i in 8:
		units[i].ph.reset_test_subject()
		units[i].position = Vector3(-36 if i < 4 else 36,0,[0,-8,8,2][i%4])
	units[0].ph.sprinting = true
	front.humans.clear()
	front.setup(units, points)
	await frames(1)
	check("takeover clears human sprint", not units[0].ph.sprinting)
	await frames(660)
	check("both squads hold home links", front.owners[1] == 0 and front.owners[3] == 1)
	for n in 4500:
		if front.winner >= 0: break
		await physics_frame
		front.advance(1.0/60)
	print("seeded match: ", front.status_text(), " remaining ", front.remaining)
	check("bot match resolves", front.winner >= 0)
	print("front failures: ", failures)
	quit(int(failures > 0))
