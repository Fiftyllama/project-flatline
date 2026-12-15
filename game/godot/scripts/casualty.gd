extends StaticBody3D
## Casualty — a shootable body with per-region hitboxes and the wound cascade.
## Phase 1: body-region hits + wound state. Phase 2 groundwork: blood/arrest/window.
## Adapter-layer note: this GDScript implementation is the PoC reference;
## per ADR-002 the rules move to game/core C++ once validated — tables stay canonical.

signal hit_feedback(text: String)
signal state_changed(old_state: int, new_state: int)

enum State { CONSCIOUS, DOWNED, DEAD }

const REGIONS := ["head", "chest", "groin", "arm_l", "arm_r", "leg_l", "leg_r"]

var state: int = State.CONSCIOUS
var blood_ml: float = 5000.0
var bleed_rate_ml_min: float = 0.0
var wounds: Array = []
var region_damage := {}
var window_remaining_s: float = 0.0
var treated: bool = false  # hands-on treatment: slows window decay (hold factor)

@onready var phys: Dictionary = MedicalData.physiology
@onready var wound_cfg: Dictionary = MedicalData.wounds
@onready var revive_cfg: Dictionary = MedicalData.revive_rules

func _ready() -> void:
	blood_ml = float(phys.get("blood_volume_ml", 5000.0))

func _process(delta: float) -> void:
	tick(delta)

func tick(delta: float) -> void:
	if state == State.DEAD:
		return
	# bleeding drains blood volume (wounds -> bleed -> blood loss)
	blood_ml = maxf(0.0, blood_ml - bleed_rate_ml_min * delta / 60.0)
	if state == State.DOWNED:
		var factor := 1.0
		if treated:
			factor = float(revive_cfg.get("window_rules", {}).get("hold_factor_active_treatment", 0.25))
		window_remaining_s -= delta * factor
		if window_remaining_s <= 0.0:
			window_remaining_s = 0.0
			_set_state(State.DEAD)
	# conscious casualties can bleed out into arrest too
	elif state == State.CONSCIOUS and blood_ml <= float(phys.get("arrest_blood_ml", 2400.0)):
		go_down()

## A hit landed on one of the 7 body regions.
func take_hit(region: String, damage: float, type: String = "brute") -> void:
	if state == State.DEAD:
		return
	if not REGIONS.has(region):
		push_error("Casualty: unknown region '%s'" % region)
		return
	var tier := _tier_for_damage(damage)
	wounds.append({"region": region, "type": type, "tier": tier, "damage": damage})
	region_damage[region] = float(region_damage.get(region, 0.0)) + damage
	# immediate loss on wounding + ongoing bleed from wound severity
	blood_ml -= float(phys.get("initial_blood_loss_per_damage_ml", 12.0)) * damage
	bleed_rate_ml_min += float(phys.get("bleed_rate_per_damage_ml_min", 2.5)) * damage * 0.1
	if state == State.CONSCIOUS and blood_ml <= float(phys.get("arrest_blood_ml", 2400.0)):
		go_down()
	var txt := "HIT %s: %d dmg [%s] — %s" % [region, int(damage), tier, _status_line()]
	hit_feedback.emit(txt)
	print("Casualty: ", txt)

func go_down() -> void:
	if state != State.CONSCIOUS:
		return
	var window_min := float(revive_cfg.get("window_rules", {}).get("length_min", 15.0))
	window_remaining_s = window_min * 60.0
	_set_state(State.DOWNED)
	print("Casualty: DOWNED — revival window %.0f min, blood %d ml" % [window_min, blood_ml])

func revive() -> void:
	if state != State.DOWNED:
		return
	# window resets fully on revive (design ruling); wounds PERSIST (wound picture carries over)
	var window_min := float(revive_cfg.get("window_rules", {}).get("length_min", 15.0))
	window_remaining_s = window_min * 60.0
	blood_ml = maxf(blood_ml, float(phys.get("arrest_blood_ml", 2400.0)) + 100.0)
	_set_state(State.CONSCIOUS)
	print("Casualty: REVIVED — window reset to %.0f min, blood %d ml" % [window_min, blood_ml])

func window_remaining_min() -> float:
	return window_remaining_s / 60.0

func status() -> String:
	return _status_line()

func _status_line() -> String:
	var s := "blood=%d ml" % blood_ml
	match state:
		State.CONSCIOUS: return "CONSCIOUS  " + s + "  wounds=%d" % wounds.size()
		State.DOWNED: return "DOWNED     %s  window=%.1f min  wounds=%d" % [s, window_remaining_min(), wounds.size()]
		_: return "DEAD       " + s

func _set_state(new_state: int) -> void:
	if state == new_state:
		return
	var old := state
	state = new_state
	state_changed.emit(old, new_state)

func _tier_for_damage(damage: float) -> String:
	var tiers: Dictionary = wound_cfg.get("wound_tiers", {})
	var best := "minor"
	for tier_name in tiers:
		var rng: Array = tiers[tier_name].get("damage_range", [0, 0])
		if damage >= float(rng[0]) and damage <= float(rng[1]):
			best = tier_name  # exact range match
	if damage > 70.0:
		best = "critical"
	return best
