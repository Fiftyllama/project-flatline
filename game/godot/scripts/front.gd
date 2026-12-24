extends Node
## Driven only by the offline/host physics loop. Physiology owns its own clock.
const RADIUS := 4.0
const HOLD := 6.0
const ROUND_SECONDS := 3600.0

var inactive:Dictionary={}
var sandbox:=false
var humans: Dictionary = {}
var owners: Array = []
var winner := -1
var remaining := ROUND_SECONDS
var rng := RandomNumberGenerator.new()
var _cooldown := []
var _kits := []
var _rescue := {}
var _units: Array
var _points: Array
var _held: Array = []

func setup(units: Array, points: Array) -> void:
	_units = units
	_points = points
	owners = [0, -1, -1, -1, 1]
	_held = [0., 0., 0., 0., 0.]
	winner = -1
	remaining = ROUND_SECONDS
	_kits.clear()
	for i in units.size():
		_kits.append({"dress": 8, "pack": 4, "shock": 3, "blood": 2, "patient": -1, "elapsed": 0.})
	_cooldown.clear()
	for i in units.size(): _cooldown.append(rng.randf_range(.4, 1.2))

func _team(i: int) -> int:
	return 0 if i < 4 else 1

func _active(i: int) -> bool:
	return not inactive.has(i) and _units[i].ph.oxygen_band() < 3

func _frontier(team: int) -> int:
	var p := 0 if team == 0 else 4
	while p >= 0 and p < 5 and owners[p] == team:
		p += 1 if team == 0 else -1
	return p

func advance(delta: float) -> void:
	if winner != -1 or delta <= 0: return
	if not sandbox:
		delta = minf(delta, remaining)
		remaining = maxf(0, remaining - delta)
	_assign_aid()
	for i in _units.size():
		if not humans.get(i, false) and not inactive.has(i): _pilot(i, delta)
	if sandbox:return
	var present := [0, 0, 0, 0, 0]
	var viable := [false, false]
	for i in _units.size():
		var team := _team(i)
		var ph = _units[i].ph
		if not _active(i):
			# A blackout can resolve unaided; arrest requires a conscious ally.
			if ph.vital_pair_active() and ph.oxygen_balance() > 0: viable[team] = true
			continue
		viable[team] = true
		for p in _points.size():
			if _units[i].global_position.distance_squared_to(_points[p]) <= RADIUS * RADIUS:
				present[p] |= 1 << team
	if not viable[0] or not viable[1]:
		winner = 2 if viable[0] == viable[1] else (0 if viable[0] else 1)
		return
	# Snapshot both links so a single long tick cannot cascade down the chain.
	var links := [_frontier(0), _frontier(1)]
	for p in _points.size():
		var side := 0 if present[p] == 1 else 1
		if present[p] not in [1, 2] or p != links[side]:
			_held[p] = 0.
			continue
		_held[p] += delta
		if _held[p] >= HOLD:
			owners[p] = side
			_held[p] = 0.
			if p == 0 or p == 4: winner = side
	if remaining <= 0 and winner == -1:
		var lead := owners.count(0) - owners.count(1)
		winner = 2 if lead == 0 else (0 if lead > 0 else 1)

func _clear(i: int, j: int) -> bool:
	var body: CharacterBody3D = _units[i]
	var end: Vector3 = _units[j].global_position + Vector3.UP * (1.2 if _active(j) else .4)
	var query := PhysicsRayQueryParameters3D.create(body.global_position + Vector3.UP * 1.4, end)
	query.exclude = [body.get_rid()]
	var hit := body.get_world_3d().direct_space_state.intersect_ray(query)
	return hit.is_empty() or hit.collider == _units[j]

func _enemy(i: int) -> int:
	var best := 32.0
	var target := -1
	for j in _units.size():
		if _team(i) == _team(j) or not _active(j): continue
		var distance: float = _units[i].global_position.distance_to(_units[j].global_position)
		if distance < best and _clear(i, j):
			target = j
			best = distance
	return target

func _shoot(i: int, j: int) -> void:
	var distance: float = _units[i].global_position.distance_to(_units[j].global_position)
	_cooldown[i] = rng.randf_range(.75, 1.45)
	var chance := clampf(.72 - distance * .017 - _units[i].ph.arm_load() * .3, .08, .7)
	var actor=_units[i]
	var victim=_units[j]
	var tool=actor.get_node_or_null("Weapon")
	if not tool:return
	var origin:Vector3=actor.get_node("Head").global_position
	var dest:Vector3=victim.get_node("Chest").global_position
	var offset:=Vector3(0,rng.randf_range(-.62,.52),rng.randf_range(-.44,.44))
	if rng.randf()>chance:offset.z+=1.15 if rng.randf()>.5 else -1.15
	tool.select_prop(2)
	if actor.ph.arm_load()>=1:return
	tool.resolve(origin,origin.direction_to(dest+offset))

func _route(i: int) -> Vector3:
	var goal: Vector3 = _points[_frontier(_team(i))]
	var pos: Vector3 = _units[i].global_position
	var slot := i % 4
	if absf(pos.x - goal.x) > 6:
		goal.z += [0., -8., 8., 0.][slot]
	else:
		goal.z += [0., -2., 2., 0.][slot]
		if slot == 3: goal.x += -2 if _team(i) == 0 else 2
	return goal

func _needs(j: int, kit: Dictionary) -> bool:
	var ph = _units[j].ph
	if ph.treated or ph.truly_dead or ph.state == ph.State.DEAD: return false
	if ph.state == ph.State.DOWNED and kit.shock > 0: return true
	if ph.blood_ml < ph.phys.blood_volume_ml * .7 and kit.blood > 0: return true
	if ph.bleed_rate_ml_min <= 0: return false
	for wound in ph.wounds:
		if wound.dressed or ph.tourniquets.has(wound.region): continue
		if wound.needs_pack and not wound.packed:
			if kit.pack > 0: return true
		elif kit.dress > 0: return true
	return false

func _assign_aid() -> void:
	# One rescuer per team leaves others free to fight and hold the link.
	_rescue.clear()
	for team in 2:
		var best := INF
		var rescuer := -1
		var patient := -1
		var squad := range(team * 4, team * 4 + 4)
		for i in squad:
			if humans.get(i, false) or not _active(i): continue
			for j in squad:
				if inactive.has(j) or not _needs(j, _kits[i]): continue
				var distance: float = _units[i].global_position.distance_to(_units[j].global_position)
				if distance > 30 or (i != j and not _clear(i, j)): continue
				var score := distance + (35. if _active(j) else 0.)
				if _kits[i].patient == j: score -= 2
				if score < best:
					best = score
					rescuer = i
					patient = j
		if rescuer >= 0: _rescue[rescuer] = patient
	for i in _units.size():
		var kit: Dictionary = _kits[i]
		var next: int = _rescue.get(i, -1)
		if kit.patient != next:
			kit.patient = next
			kit.elapsed = 0.

func _aid(i: int, j: int, delta: float) -> void:
	var kit: Dictionary = _kits[i]
	kit.elapsed += delta
	if kit.elapsed < 2.0: return
	kit.elapsed = 0.
	var ph = _units[j].ph
	if kit.dress > 0 and ph.bandage():
		kit.dress -= 1
		return
	if kit.pack > 0:
		for index in ph.wounds.size():
			if ph.pack_wound(index):
				kit.pack -= 1
				return
	if kit.blood > 0 and ph.blood_ml < ph.phys.blood_volume_ml * .7:
		ph.transfuse("O-", ph.phys.iv_blood_restore_ml)
		kit.blood -= 1
	elif kit.shock > 0 and ph.revive():
		kit.shock -= 1

func _pilot(i: int, delta: float) -> void:
	var body: CharacterBody3D = _units[i]
	body.ph.sprinting = false
	var direction := Vector3.ZERO
	var speed := 4.0
	if _active(i):
		_cooldown[i] -= delta
		var enemy := _enemy(i)
		var goal := _route(i)
		var facing := goal
		var patient: int = _rescue.get(i, -1)
		if patient >= 0 and (enemy < 0 or not _active(patient)):
			goal = _units[patient].global_position
			facing = goal
			if body.global_position.distance_to(goal) <= 1.8:
				goal = body.global_position
				_aid(i, patient, delta)
			else:
				_kits[i].elapsed = 0.
		elif enemy >= 0:
			_kits[i].elapsed = 0.
			facing = _units[enemy].global_position
			if _cooldown[i] <= 0: _shoot(i, enemy)
			speed = 2.2
			if body.global_position.distance_to(facing) < 5: goal = body.global_position
		var offset := goal - body.global_position
		offset.y = 0
		if offset.length() > .5:
			direction = offset.normalized()
			if body.is_on_wall() and direction.dot(body.get_wall_normal()) < -.85:
				direction = direction.rotated(Vector3.UP, 1.1 if i % 2 else -1.1)
		facing.y = body.global_position.y
		if body.global_position.distance_squared_to(facing) > .01: body.look_at(facing)
		if body.ph.crawl_only(): speed = .8
		if body.ph.treated: direction = Vector3.ZERO # Hold still for a human medic.
	body.velocity.x = direction.x * speed
	body.velocity.z = direction.z * speed
	body.velocity.y = maxf(-30, body.velocity.y - 20 * delta)
	body.move_and_slide()

func status_text() -> String:
	if winner != -1: return ["A wins", "B wins", "Draw"][winner]
	var seconds := ceili(remaining)
	var flags := PackedStringArray()
	for p in owners.size():
		var label: String = ["-", "A", "B"][owners[p] + 1]
		if _held[p] > 0: label += " %d%%" % int(100 * _held[p] / HOLD)
		flags.append(label)
	return "%02d:%02d  %s" % [floori(seconds / 60.0), seconds % 60, " | ".join(flags)]
