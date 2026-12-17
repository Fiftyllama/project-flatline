extends SceneTree
## Player-as-casualty test — the player runs the same physiology and locks movement
## when downed/dead. Run: godot --headless --path game/godot -s res://tests/test_player.gd

var failures := 0
var scene: PackedScene

func check(name: String, cond: bool) -> void:
	if cond:
		prints("PASS", name)
	else:
		failures += 1
		prints("FAIL", name)

func _initialize() -> void:
	print("=== test_player (player-as-casualty) ===")
	scene = load("res://scenes/player.tscn")
	check("player scene loads", scene != null)
	var p = scene.instantiate()
	root.add_child(p)
	p.ph = p.get_node("Physiology")  # -s mode: @onready never fires; set manually
	# -s mode: _ready never fires; wire manually
	var dir := ProjectSettings.globalize_path("res://../../tools/medsim/data")
	for pair in [["physiology", "phys"], ["revive_rules", "revive_cfg"],
			["wounds", "wound_cfg"], ["organs", "organ_cfg"], ["blood_types", "blood_cfg"]]:
		var f := FileAccess.open(dir + "/" + pair[0] + ".json", FileAccess.READ)
		p.ph.set(pair[1], JSON.parse_string(f.get_as_text()) if f else {})

	var ph = p.ph
	check("player has physiology core", ph != null)
	check("player starts conscious + can move", p.can_move() == true)

	# take hits as the player
	p.take_hit("leg_r", 30.0)
	check("player hit -> wound in core", ph.wounds.size() == 1)
	check("player still mobile under threshold", p.can_move() == true)

	# damage-threshold downed
	var hits := 0
	while ph.state == ph.State.CONSCIOUS and hits < 40:
		p.take_hit("chest", 30.0)
		hits += 1
	check("player goes down", ph.state == ph.State.DOWNED)
	check("downed player cannot move", p.can_move() == false)
	check("player downed window active", ph.window_remaining_min() > 14.9)

	# revive unlocks movement
	check("player revive succeeds", p.revive() == true)
	check("revived player can move again", p.can_move() == true)

	# window expiry -> dead, still locked (re-down first: revive reset to CONSCIOUS)
	p.take_hit("chest", 30.0)  # threshold picture still exceeded -> down again
	check("player re-downs immediately after revive", ph.state == ph.State.DOWNED)
	ph.treated = false
	ph.tick(15.0 * 60.0 + 1.0)
	check("player dies on window expiry", ph.state == ph.State.DEAD)
	check("dead player cannot move", p.can_move() == false)

	# organ pipeline works on the player too
	var p2 = scene.instantiate()
	root.add_child(p2)
	p2.ph = p2.get_node("Physiology")
	for pair in [["physiology", "phys"], ["revive_rules", "revive_cfg"],
			["wounds", "wound_cfg"], ["organs", "organ_cfg"], ["blood_types", "blood_cfg"]]:
		var f := FileAccess.open(dir + "/" + pair[0] + ".json", FileAccess.READ)
		p2.ph.set(pair[1], JSON.parse_string(f.get_as_text()) if f else {})
	p2.take_hit("head", 85.0, "brute", "brain")
	check("headshot -> player true death", p2.ph.truly_dead == true)
	check("true-dead revive blocked", p2.revive() == false)

	print("=== test_player: %d failures ===" % failures)
	quit(1 if failures > 0 else 0)
