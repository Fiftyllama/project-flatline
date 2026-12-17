extends Node
## MedicalData autoload — loads the canonical content tables.
## Single source of truth: tools/medsim/data/*.json (ADR-002, ADR-003).
## The PoC reads them directly; the C++ core will read the same files later.

const DATA_DIR := "res://../../tools/medsim/data"

var wounds: Dictionary = {}
var drugs: Dictionary = {}
var conditions: Dictionary = {}
var treatments: Dictionary = {}
var surgeries: Dictionary = {}
var revive_rules: Dictionary = {}
var physiology: Dictionary = {}
var organs: Dictionary = {}
var blood_types: Dictionary = {}
var impact_profiles: Dictionary = {}
var engagements: Dictionary = {}

func _ready() -> void:
	load_all()

func load_all() -> void:
	for tbl in ["wounds", "drugs", "conditions", "treatments",
				"surgeries", "revive_rules", "physiology", "organs",
				"blood_types", "engagements", "impact_profiles"]:
		var data := _load_table(tbl)
		if data == null:
			push_error("MedicalData: failed to load table '%s'" % tbl)
		set(tbl, data)
	var counts := {}
	for tbl in ["wounds", "drugs", "conditions", "treatments", "surgeries"]:
		counts[tbl] = _entry_count(get(tbl))
	prints("MedicalData: loaded", str(counts))

func _load_table(name: String) -> Dictionary:
	# In exported builds DATA_DIR won't exist; content gets imported to res:// then.
	var path := DATA_DIR + "/" + name + ".json"
	var abs := ProjectSettings.globalize_path(path)
	var f := FileAccess.open(abs, FileAccess.READ)
	if f == null:
		# fallback: copy baked into res://content/
		f = FileAccess.open("res://content/" + name + ".json", FileAccess.READ)
		if f == null:
			return {}
	return JSON.parse_string(f.get_as_text())

func _entry_count(data) -> int:
	if data == null:
		return 0
	if data is Dictionary:
		return data.size()
	if data is Array:
		return data.size()
	return 0
