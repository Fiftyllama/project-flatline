extends SceneTree
## Casualty lifecycle test — body over shared physiology; includes visuals wiring.
## Run: godot --headless --path game/godot -s res://tests/test_casualty.gd

var failures := 0
var scene: PackedScene

func check(name: String, cond: bool) -> void:
	if cond:
		prints("PASS", name)
	else:
		failures += 1
		prints("FAIL", name)

func approx(a: float, b: float, eps: float = 0.01) -> bool:
	return absf(a - b) <= eps

func fresh():
	var m = scene.instantiate()
	root.add_child(m)
	m.ph = m.get_node("Physiology")  # -s mode: no @onready/_ready
	_inject(m.ph)

	return m

func _inject(p) -> void:
	var dir := ProjectSettings.globalize_path("res://../../tools/medsim/data")
	for pair in [["physiology", "phys"], ["revive_rules", "revive_cfg"],
			["wounds", "wound_cfg"], ["organs", "organ_cfg"], ["blood_types", "blood_cfg"]]:
		var f := FileAccess.open(dir + "/" + pair[0] + ".json", FileAccess.READ)
		if f == null:
			prints("FAIL", "table load: " + pair[0])
			failures += 1
			continue
		p.set(pair[1], JSON.parse_string(f.get_as_text()))

func _initialize() -> void:
	call_deferred("run")

func run() -> void:
	print("=== test_casualty (body lifecycle over shared core) ===")
	scene = load("res://scenes/mannequin.tscn")
	check("mannequin scene loads", scene != null)
	var m = fresh()
	var ph = m.ph

	# --- §1 over the body: hit -> wound + bleed; blood over time only ---
	m.take_hit("leg_r", 30.0)
	check("wound recorded in core", ph.wounds.size() == 1)
	check("30 dmg = moderate tier", ph.wounds[0]["tier"] == "moderate")
	check("bleed rate accrued", ph.bleed_rate_ml_min > 0.0)
	ph.tick(60.0)  # physiology child ticks itself in-game via _process; -s tests drive it directly
	check("blood drains over time", ph.blood_ml < 5000.0)
	m._update_blood_pool()  # adapter visual sync (runs via _process in-game)
	check("blood pool grew", m.blood_pool != null and m.blood_pool.radius > 0.02)

	# --- damage-threshold downed + window lifecycle ---
	var hits := 0
	while ph.state == ph.State.CONSCIOUS and hits < 40:
		m.take_hit("chest", 30.0)
		hits += 1
	check("casualty went down (threshold path)", ph.state == ph.State.DOWNED)
	check("original mannequin geometry", m.has_node("Chest/Shell") and not m.has_node("Model"))
	ph.set_process(false)
	for i in 40: await physics_frame
	check("fallen shapes follow body", m.get_node("Chest").position.y < 0.3 and m.get_node("Head").position.z < -1.0)
	check("window started at 15 min", approx(ph.window_remaining_min(), 15.0))
	var wound_count: int = ph.wounds.size()

	# --- treated window decays at hold factor ---
	ph.treated = true
	ph.tick(60.0)
	check("treated decay = 0.25 min", approx(ph.window_remaining_min(), 15.0 - 0.25))
	ph.treated = false

	# --- window expiry -> DEAD ---
	ph.tick(15.0 * 60.0 + 1.0)
	check("window expired -> DEAD", ph.state == ph.State.DEAD)
	check("dead stays horizontal", m.get_node("Chest").position.y < 0.3)
	m.take_hit("leg_l", 10.0)
	check("postmortem wound recorded", ph.wounds.size() == wound_count + 1)
	check("no new window or revival", ph.window_remaining_s == 0 and not m.revive())

	# --- revive resets window; wounds persist ---
	var m2 = fresh()
	var ph2 = m2.ph
	var h2 := 0
	while ph2.state == ph2.State.CONSCIOUS and h2 < 40:
		m2.take_hit("chest", 30.0)
		h2 += 1
	check("second casualty downed", ph2.state == ph2.State.DOWNED)
	var w_count: int = ph2.wounds.size()
	ph2.tick(5.0 * 60.0)
	check("revive succeeds via body API", m2.revive() == true)
	check("revived -> CONSCIOUS", ph2.state == ph2.State.CONSCIOUS)
	ph2.set_process(false)
	for i in 40: await physics_frame
	check("revive restores upright pose", m2.get_node("Chest").position.y > 1.1)
	check("window fully reset on revive", approx(ph2.window_remaining_min(), 15.0))
	check("wounds persist through revive", ph2.wounds.size() == w_count)
	m2.take_hit("chest", 30.0)
	check("down again immediately (untreated picture)", ph2.state == ph2.State.DOWNED)
	check("fresh window after second death", approx(ph2.window_remaining_min(), 15.0))

	print("=== test_casualty: %d failures ===" % failures)
	quit(1 if failures > 0 else 0)