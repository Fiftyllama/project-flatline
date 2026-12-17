extends SceneTree
## Casualty lifecycle test — v2 physiology model.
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
	_inject(m)
	m._setup_visuals()
	return m

func _inject(c) -> void:
	var dir := ProjectSettings.globalize_path("res://../../tools/medsim/data")
	for pair in [["physiology", "phys"], ["revive_rules", "revive_cfg"],
			["wounds", "wound_cfg"], ["organs", "organ_cfg"], ["blood_types", "blood_cfg"]]:
		var f := FileAccess.open(dir + "/" + pair[0] + ".json", FileAccess.READ)
		if f == null:
			prints("FAIL", "table load: " + pair[0])
			failures += 1
			continue
		c.set(pair[1], JSON.parse_string(f.get_as_text()))

func _initialize() -> void:
	print("=== test_casualty (lifecycle, v2 physiology) ===")
	scene = load("res://scenes/mannequin.tscn")
	check("mannequin scene loads", scene != null)
	var m = fresh()

	# --- hits create wounds + bleed rate; blood only drains over time (§1) ---
	m.take_hit("leg_r", 30.0)
	check("wound recorded", m.wounds.size() == 1)
	check("30 dmg = moderate tier", m.wounds[0]["tier"] == "moderate")
	check("bleed rate accrued", m.bleed_rate_ml_min > 0.0)
	m.tick(60.0)
	check("blood drains over time", m.blood_ml < 5000.0)
	check("blood pool grew", m.blood_pool != null and m.blood_pool.radius > 0.02)

	# --- damage-threshold downed + window lifecycle (§3, §4) ---
	var hits := 0
	while m.state == m.State.CONSCIOUS and hits < 40:
		m.take_hit("chest", 30.0)
		hits += 1
	check("casualty went down (threshold path)", m.state == m.State.DOWNED)
	check("visual: downed plays Lie_Down", m.current_anim() == "Lie_Down")
	check("window started at 15 min", approx(m.window_remaining_min(), 15.0))
	var wound_count: int = m.wounds.size()

	# --- treated window decays at hold factor (§4) ---
	m.treated = true
	m.tick(60.0)
	check("treated decay = 0.25 min", approx(m.window_remaining_min(), 15.0 - 0.25))
	m.treated = false

	# --- window expiry -> DEAD ---
	m.tick(15.0 * 60.0 + 1.0)
	check("window expired -> DEAD", m.state == m.State.DEAD)
	check("visual: dead plays Death_A", m.current_anim() == "Death_A")
	var dead_blood: float = m.blood_ml
	m.take_hit("leg_l", 10.0)
	check("dead ignores further hits", m.wounds.size() == wound_count)

	# --- revive resets window fully; wounds persist (wound picture carries) ---
	var m2 = fresh()
	var h2 := 0
	while m2.state == m2.State.CONSCIOUS and h2 < 40:
		m2.take_hit("chest", 30.0)
		h2 += 1
	check("second casualty downed", m2.state == m2.State.DOWNED)
	var w_count: int = m2.wounds.size()
	m2.tick(5.0 * 60.0)
	check("revive succeeds", m2.revive() == true)
	check("revived -> CONSCIOUS", m2.state == m2.State.CONSCIOUS)
	check("visual: revive plays Lie_StandUp", m2.current_anim() == "Lie_StandUp")
	check("window fully reset on revive", approx(m2.window_remaining_min(), 15.0))
	check("wounds persist through revive", m2.wounds.size() == w_count)
	m2.take_hit("chest", 30.0)  # one more hit re-crosses the threshold
	check("down again immediately (untreated picture)", m2.state == m2.State.DOWNED)
	check("fresh window after second death", approx(m2.window_remaining_min(), 15.0))

	print("=== test_casualty: %d failures ===" % failures)
	quit(1 if failures > 0 else 0)
