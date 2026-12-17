extends SceneTree
## Physiology v2 test suite — one check per ratified rule in medical-system-v1.md.
## Run: godot --headless --path game/godot -s res://tests/test_physiology.gd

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
	m.blood_type = "A+"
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
	print("=== test_physiology: §1 blood, §2 organs, §3 thresholds, §4 revival, §1.1 transfusion ===")
	scene = load("res://scenes/mannequin.tscn")
	check("mannequin loads", scene != null)

	# ---- §1: blood is NEVER lost instantly; bleeds over time ----
	var m = fresh()
	m.take_hit("leg_r", 30.0)
	check("§1 no instant blood loss on hit", approx(m.blood_ml, 5000.0))
	check("§1 bleed rate accrued from wound", m.bleed_rate_ml_min > 0.0)
	m.tick(60.0)
	check("§1 blood drains over time", m.blood_ml < 5000.0)

	# ---- §3: downed at ~200 single type (CM-lineage example numbers) ----
	var m2 = fresh()
	for i in range(6):  # 6 x 30 = 180 brute, still up
		m2.take_hit("chest", 30.0)
	check("§3 under single-type threshold = still conscious", m2.state == m2.State.CONSCIOUS)
	m2.take_hit("chest", 30.0)  # 210 >= 200
	check("§3 single-type threshold 200 -> DOWNED", m2.state == m2.State.DOWNED)
	check("§4 window active at 15 min", approx(m2.window_remaining_min(), 15.0))
	# ---- §3: death at higher threshold ----
	var m3 = fresh()
	m3.state = m3.State.DOWNED
	m3.window_remaining_s = 900.0
	m3.apply_damage(220.0, "oxy")  # 220 < dead_single 260 -> still downed
	check("§3 dead_single not yet reached", m3.state == m3.State.DOWNED)
	m3.apply_damage(100.0, "oxy")  # oxy 320 >= 260 -> DEAD
	check("§3 dead_single threshold 260 -> DEAD", m3.state == m3.State.DEAD)

	# ---- §2.3 heart: damaged accelerates oxy ----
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
	m5.go_down()
	check("§4 destroyed heart is downed", m5.state == m5.State.DOWNED)
	check("§4 revive on destroyed heart succeeds (never organ-gated)", m5.revive() == true)
	check("§4 revived to CONSCIOUS first", m5.state == m5.State.CONSCIOUS)
	m5.tick(10.0)  # 10s at 1200 oxy/min = 200 oxy -> re-downed
	check("§2.3 re-arrest within seconds (oxy spiral)", m5.state != m5.State.CONSCIOUS)

	# ---- §2.1 lungs as a set: one damaged = modest oxy; both destroyed = spiral ----
	var m6 = fresh()
	m6.apply_organ_damage("lung_l", 50.0)
	m6.tick(60.0)
	var one_lung_oxy: float = m6.oxy_total
	check("§2.1 one damaged lung gives oxy rate", one_lung_oxy > 0.0)
	var m7 = fresh()
	m7.apply_organ_damage("lung_l", 90.0)
	m7.apply_organ_damage("lung_r", 90.0)
	m7.tick(60.0)
	check("§2.1 both lungs destroyed = much larger oxy rate", m7.oxy_total > one_lung_oxy * 4.0)

	# ---- §2.2 liver: healthy filters tox; damaged stops; destroyed generates ----
	var m8 = fresh()
	m8.apply_damage(20.0, "tox")
	m8.tick(60.0)
	check("§2.2 healthy liver filters tox", m8.tox_total < 20.0)
	var m9 = fresh()
	m9.apply_organ_damage("liver", 50.0)  # damaged: no filter
	m9.apply_damage(20.0, "tox")
	m9.tick(60.0)
	check("§2.2 damaged liver stops filtering", approx(m9.tox_total, 20.0))
	var m10 = fresh()
	m10.apply_organ_damage("liver", 90.0)  # destroyed: generates tox
	m10.tick(60.0)
	check("§2.2 destroyed liver generates tox", m10.tox_total > 0.0)

	# ---- §2.5 brain: destroyed = TRUE death, object never deleted, revive blocked ----
	var m11 = fresh()
	m11.go_down()
	m11.apply_organ_damage("brain", 90.0)
	check("§2.5 brain destroyed -> truly_dead", m11.truly_dead)
	check("§2.5 brain object retained (never deleted)", m11.organ_damage.has("brain"))
	check("§2.5 revive blocked on true death", m11.revive() == false)

	# ---- §2.5 headshot first-pass linkage: severe head trauma destroys brain ----
	var m12 = fresh()
	m12.take_hit("head", 85.0, "brute", "brain")
	check("§2.5 headshot-brain first-pass linkage -> true death", m12.truly_dead)

	# ---- §1.1 transfusion: compatible restores; incompatible toxifies ----
	var m13 = fresh()
	m13.blood_ml = 3000.0
	m13.blood_type = "A+"
	m13.transfuse("A-", 600.0)
	check("§1.1 compatible transfusion restores blood", approx(m13.blood_ml, 3600.0))
	check("§1.1 compatible causes no tox", approx(m13.tox_total, 0.0))
	var m14 = fresh()
	m14.blood_type = "A+"
	m14.transfuse("B+", 500.0)
	check("§1.1 incompatible transfusion toxifies", m14.tox_total > 0.0)

	# ---- §2 organ units are transplant-shaped state (swap-ready) ----
	var m15 = fresh()
	m15.apply_organ_damage("liver", 90.0)
	m15.organ_damage["liver"] = 0.0
	m15.organ_destroyed["liver"] = false  # a "transplant" is exactly this state operation
	m15.tick(60.0)
	check("§2 transplant = state swap (liver replaced, tox generation stops)", m15.tox_total <= 0.01)

	print("=== test_physiology: %d failures ===" % failures)
	quit(1 if failures > 0 else 0)
