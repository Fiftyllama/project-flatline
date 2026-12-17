extends SceneTree
## Physiology core test suite — tests physiology.gd DIRECTLY (no scene, no visuals).
## This is the ADR-002 core test: pure rules. Run:
##   godot --headless --path game/godot -s res://tests/test_physiology.gd

var failures := 0
var ph_script: GDScript

func check(name: String, cond: bool) -> void:
	if cond:
		prints("PASS", name)
	else:
		failures += 1
		prints("FAIL", name)

func approx(a: float, b: float, eps: float = 0.01) -> bool:
	return absf(a - b) <= eps

func fresh() -> Node:
	var p = ph_script.new()
	root.add_child(p)
	var dir := ProjectSettings.globalize_path("res://../../tools/medsim/data")
	for pair in [["physiology", "phys"], ["revive_rules", "revive_cfg"],
			["wounds", "wound_cfg"], ["organs", "organ_cfg"], ["blood_types", "blood_cfg"]]:
		var f := FileAccess.open(dir + "/" + pair[0] + ".json", FileAccess.READ)
		if f == null:
			prints("FAIL", "table load: " + pair[0])
			failures += 1
			continue
		p.set(pair[1], JSON.parse_string(f.get_as_text()))
	p.blood_type = "A+"
	return p

func _initialize() -> void:
	print("=== test_physiology (core rules, no scene) ===")
	ph_script = load("res://scripts/physiology.gd")
	check("physiology script loads", ph_script != null)

	# ---- §1: blood never lost instantly; bleeds over time ----
	var m = fresh()
	m.take_hit("leg_r", 30.0)
	check("§1 no instant blood loss on hit", approx(m.blood_ml, 5000.0))
	check("§1 bleed rate accrued from wound", m.bleed_rate_ml_min > 0.0)
	m.tick(60.0)
	check("§1 blood drains over time", m.blood_ml < 5000.0)

	var m2 = fresh()
	m2.take_hit("leg_l", 600.0)
	check("no body total kill", m2.state == m2.State.CONSCIOUS and m2.blood_ml == 5000)
	m2.blood_ml = 1000
	m2.tick(1)
	check("low blood drives oxy before arrest", m2.state == m2.State.CONSCIOUS and m2.oxy_total > 0)
	m2.tick(180)
	check("blood loss eventually arrests", m2.state == m2.State.DOWNED)
	var m3 = fresh()
	m3.apply_damage(400,"oxy")
	check("oxygen arrest starts full window", m3.state == m3.State.DOWNED and m3.window_remaining_min() == 15)
	m3.tick(30)
	check("arrest does not skip window", m3.state == m3.State.DOWNED and m3.window_remaining_s == 870)
	check("revive resets", m3.revive())
	m3.tick(.1)
	check("healthy post-shock recovery", m3.vital_pair_active() and m3.oxy_total < 200)
	var toxic = fresh()
	toxic.apply_damage(500,"tox")
	check("toxin not instant death", toxic.state == toxic.State.CONSCIOUS)
	toxic.tick(20)
	check("different organ toxicity rates", toxic.organ_damage.get("liver",0) > toxic.organ_damage.get("heart",0) and toxic.organ_damage.get("heart",0) > 0)

	# ---- §2.3 heart ----
	var m4 = fresh()
	m4.take_hit("chest", 45.0, "brute", "heart")
	check("§2.3 heart damaged at 45", m4.organ_damage.get("heart", 0.0) >= 40.0 \
			and not m4.organ_destroyed.get("heart", false))
	m4.tick(60.0)
	check("§2.3 damaged heart adds oxy over time", m4.oxy_total > 0.0)

	# ---- §2.3 destroyed heart: defib works, oxy spiral re-kills in seconds ----
	var m5 = fresh()
	m5.apply_organ_damage("heart", 90.0)
	check("§2.3 heart destroyed at 90", m5.organ_destroyed["heart"])
	check("heart destruction immediately arrests", m5.state == m5.State.DOWNED)
	check("§4 destroyed heart is downed", m5.state == m5.State.DOWNED)
	check("§4 revive on destroyed heart succeeds (never organ-gated)", m5.revive() == true)
	check("§4 revived to CONSCIOUS first", m5.state == m5.State.CONSCIOUS)
	m5.tick(10.0)
	check("§2.3 re-arrest within seconds (oxy spiral)", m5.state != m5.State.CONSCIOUS)

	# ---- §2.1 independent lung function ----
	var m6 = fresh()
	m6.apply_organ_damage("lung_l", 50.0)
	m6.tick(60.0)
	var one_lung_oxy: float = m6.oxy_total
	check("§2.1 one damaged lung still covers demand", one_lung_oxy == 0 and m6.oxygen_balance()>0)
	var m7 = fresh()
	m7.apply_organ_damage("lung_l", 90.0)
	m7.apply_organ_damage("lung_r", 90.0)
	m7.tick(60.0)
	check("§2.1 both lungs destroyed = much larger oxy rate", m7.oxy_total == 400)

	# ---- §2.2 liver ----
	var m8 = fresh()
	m8.apply_damage(20.0, "tox")
	m8.tick(60.0)
	check("§2.2 healthy liver filters tox", m8.tox_total < 20.0)
	var m9 = fresh()
	m9.apply_organ_damage("liver", 50.0)
	m9.apply_damage(20.0, "tox")
	m9.tick(60.0)
	check("§2.2 damaged liver stops filtering", approx(m9.tox_total, 20.0))
	var m10 = fresh()
	m10.apply_organ_damage("liver", 90.0)
	m10.tick(60.0)
	check("§2.2 destroyed liver generates tox", m10.tox_total > 0.0)

	# ---- §2.5 brain ----
	var m11 = fresh()
	m11.go_down()
	m11.apply_organ_damage("brain", 90.0)
	check("§2.5 brain destroyed -> truly_dead", m11.truly_dead)
	check("§2.5 brain object retained (never deleted)", m11.organ_damage.has("brain"))
	check("§2.5 revive blocked on true death", m11.revive() == false)

	# ---- §2.5 headshot first-pass linkage ----
	var m12 = fresh()
	m12.take_hit("head", 85.0, "brute", "brain")
	check("§2.5 headshot-brain first-pass linkage -> true death", m12.truly_dead)

	# ---- §1.1 transfusion ----
	var m13 = fresh()
	m13.blood_ml = 3000.0
	m13.transfuse("A-", 600.0)
	check("§1.1 compatible transfusion restores blood", approx(m13.blood_ml, 3600.0))
	check("§1.1 compatible causes no tox", approx(m13.tox_total, 0.0))
	var m14 = fresh()
	m14.transfuse("B+", 500.0)
	check("§1.1 incompatible transfusion toxifies", m14.tox_total > 0.0)

	# ---- §2 transplant = state swap ----
	var m15 = fresh()
	m15.apply_organ_damage("liver", 90.0)
	m15.organ_damage["liver"] = 0.0
	m15.organ_destroyed["liver"] = false
	m15.tick(60.0)
	check("§2 transplant = state swap (tox generation stops)", m15.tox_total <= 0.01)

	# ---- §5 tier-relevant: defib shock damages heart each time ----
	var m16 = fresh()
	m16.go_down()
	m16.revive()
	check("§2.3 each defib shock damages the heart", m16.organ_damage.get("heart", 0.0) >= 12.0)

	print("=== test_physiology: %d failures ===" % failures)
	quit(1 if failures > 0 else 0)
