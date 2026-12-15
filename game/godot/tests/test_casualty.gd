extends SceneTree
## Headless test for the casualty cascade. Run:
##   godot --headless --path game/godot -s res://tests/test_casualty.gd
## Exits 0 on pass, 1 on fail.

var failures := 0

func check(name: String, cond: bool) -> void:
	if cond:
		prints("PASS", name)
	else:
		failures += 1
		prints("FAIL", name)

func approx(a: float, b: float, eps: float = 0.01) -> bool:
	return absf(a - b) <= eps

func _inject_tables(casualty) -> void:
	# -s script mode doesn't instantiate autoloads; load canonical tables manually
	var dir := ProjectSettings.globalize_path("res://../../tools/medsim/data")
	for pair in [["wounds", "wound_cfg"], ["physiology", "phys"], ["revive_rules", "revive_cfg"]]:
		var f := FileAccess.open(dir + "/" + pair[0] + ".json", FileAccess.READ)
		if f == null:
			prints("FAIL", "table load: " + pair[0])
			failures += 1
			continue
		casualty.set(pair[1], JSON.parse_string(f.get_as_text()))

func _initialize() -> void:
	print("=== test_casualty ===")
	var scene := load("res://scenes/mannequin.tscn")
	check("mannequin scene loads", scene != null)
	var m = scene.instantiate()
	root.add_child(m)
	_inject_tables(m)  # -s mode has no autoloads; feed the canonical tables directly
	m._setup_visuals()  # -s mode never fires _ready; init visuals manually

	# --- basic hit + region damage ---
	m.take_hit("leg_r", 30.0)
	check("wound recorded", m.wounds.size() == 1)
	check("region damage tracked", approx(float(m.region_damage.get("leg_r", 0.0)), 30.0))
	check("still conscious", m.state == m.State.CONSCIOUS)
	check("blood dropped", m.blood_ml < 5000.0)

	# --- tier classification from the tables ---
	check("30 dmg = moderate tier", m.wounds[0]["tier"] == "moderate")
	m.take_hit("head", 50.0)
	check("50 dmg = critical tier", m.wounds[1]["tier"] == "critical")

	# --- bleed-out to DOWNED with revival window ---
	var hits := 0
	while m.state == m.State.CONSCIOUS and hits < 40:
		m.take_hit("chest", 30.0)
		hits += 1
	check("casualty went down", m.state == m.State.DOWNED)
	check("visual: downed plays Lie_Down", m.current_anim() == "Lie_Down")
	check("window started at 15 min", approx(m.window_remaining_min(), 15.0))
	var wound_count: int = m.wounds.size()

	# --- treated window decays at hold factor (0.25) ---
	m.treated = true
	m.tick(60.0)  # one minute hands-on -> 15s of window used = 0.25 min
	check("treated decay = 0.25 min", approx(m.window_remaining_min(), 15.0 - 0.25))
	check("blood pool grew with bleeding", m.blood_pool != null and m.blood_pool.radius > 0.02)
	m.treated = false

	# --- window expiry -> DEAD ---
	m.tick(15.0 * 60.0 + 1.0)
	check("window expired -> DEAD", m.state == m.State.DEAD)
	check("visual: dead plays Death_A", m.current_anim() == "Death_A")
	m.take_hit("leg_l", 10.0)
	check("dead ignores further hits", m.wounds.size() == wound_count)

	# --- revive resets the window fully; wounds persist (wound picture carries over) ---
	var m2 = scene.instantiate()
	root.add_child(m2)
	_inject_tables(m2)
	m2._setup_visuals()
	var h2 := 0
	while m2.state == m2.State.CONSCIOUS and h2 < 40:
		m2.take_hit("chest", 30.0)
		h2 += 1
	check("second casualty downed", m2.state == m2.State.DOWNED)
	var w_count: int = m2.wounds.size()
	m2.tick(5.0 * 60.0)  # five minutes pass
	m2.revive()
	check("revived -> CONSCIOUS", m2.state == m2.State.CONSCIOUS)
	check("visual: revive plays Lie_StandUp", m2.current_anim() == "Lie_StandUp")
	check("window fully reset on revive", approx(m2.window_remaining_min(), 15.0))
	check("wounds persist through revive (wound picture carries)", m2.wounds.size() == w_count)
	m2.take_hit("chest", 30.0)  # goes down again almost immediately
	check("down again immediately (untreated picture)", m2.state == m2.State.DOWNED)
	check("fresh window after second death", approx(m2.window_remaining_min(), 15.0))

	print("=== test_casualty: %d failures ===" % failures)
	quit(1 if failures > 0 else 0)
