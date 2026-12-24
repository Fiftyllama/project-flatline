extends Node
## Host only. The kit contains only values suitable for a JSON snapshot.
const LIMBS := ["leg_l","leg_r","arm_l","arm_r"]
const PLAY_SECONDS_PER_PROCEDURE_MINUTE := 3.0
var jobs := {}
@onready var data = get_node("/root/MedicalData")
const BRANDS := {"painstop":"Pulse • stamina", "firstaid_mix":"Flux • mixed healing",
	"tramadol_x":"Glide • stamina+", "bicaridine_x":"Weave • brute",
	"kelotane_x":"Frost • burn", "epinephrine_x":"Arc • oxygen debt",
	"peridaxon_x":"Halo • oxygen support", "dylovene_x":"Clear • toxin"}

func chart(ph) -> Dictionary:
	if not ph.has_meta("chart"):
		ph.set_meta("chart",{"history":[],"load":{},"cpr":false,"support":0.0,"od":false})
	return ph.get_meta("chart")


static func tier(role: String) -> int:
	return {"Doctor":3,"Corpsman":2}.get(role,1)

func prepare(actor):
	if actor.kit.has("stock"): return
	var level := tier(actor.role)
	var stock := {"packing":2,"dressing":4,"tourniquet":2,"scanner":int(level>=2),"splint":3}
	for key in BRANDS:
		if level >= data.drugs.drugs[key].tier: stock[key] = 6 if level >= 2 else 4
	if level>=2:
		stock.merge({"revive":4,"O-":2,"A+":3,"surgery":4})
		stock.packing = 8
		stock.dressing = 12
	if level==3: stock.merge({"dialysis":3,"repair":6,"graft":3})
	actor.kit = {"stock":stock,"equipped":false,"progress":0,"task":"","note":"Ready"}

func start(actor,patient,action:String,at_hospital:bool) -> String:
	prepare(actor)
	if action == "cancel":
		cancel(actor)
		return actor.kit.note
	if jobs.has(actor): return "Already working"
	for other in jobs.values():
		if other.patient == patient:
			actor.kit.note = "Patient already under care"
			return actor.kit.note
	prepare(patient)
	var spec := _spec(actor,patient,action,at_hospital)
	if spec.is_empty() or actor.kit.stock.get(spec.item,0) <= 0 and spec.item != "":
		actor.kit.note = "Unavailable: check target, role, site and stock"
		return actor.kit.note
	jobs[actor] = {"patient":patient,"action":action,"site":at_hospital,"elapsed":0.0,
		"from":actor.global_position,"to":patient.global_position,"spec":spec}
	actor.kit.task = action
	actor.kit.seconds_left=spec.seconds
	patient.kit.receiving=action
	actor.kit.note = "Stay still • close to interrupt"
	patient.ph.treated = true
	return actor.kit.note

func cancel(actor):
	if not jobs.has(actor): return
	var patient = jobs[actor].patient
	jobs.erase(actor)
	if is_instance_valid(patient):
		patient.ph.treated = false
		patient.kit.receiving=""
	if is_instance_valid(actor):
		actor.kit.seconds_left=0
		actor.kit.progress = 0
		actor.kit.task = ""
		actor.kit.note = "Interrupted • no stock spent"

func advance(delta:float,units:Array):
	for unit in units:
		prepare(unit)
		var c := chart(unit.ph)
		if unit.ph.state == 2: continue
		for key in c.load.keys():
			c.load[key] -= delta
			if c.load[key]<=0: c.load.erase(key)
		if c.support>0:
			c.support -= delta
			if c.support<=0: unit.ph.support_oxy_s -= unit.ph.phys.brain_oxy_s

	for actor in jobs.keys():
		var j: Dictionary = jobs[actor]
		var p = j.patient
		if not is_instance_valid(actor) or not is_instance_valid(p) or actor not in units or p not in units \
			or actor.ph.oxygen_band()==3 or p.ph.state == 2 or actor.global_position.distance_to(j.from) > .65 \
			or p.global_position.distance_to(j.to) > .65:
			cancel(actor)
			continue
		j.elapsed += delta
		actor.kit.progress = j.elapsed / j.spec.seconds
		actor.kit.seconds_left=maxf(0,j.spec.seconds-j.elapsed)
		p.kit.receiving="%s  •  %.1fs"%[j.action,actor.kit.seconds_left]
		if actor.kit.progress < 1:
			if j.spec.has("stages"):
				var steps:Array = j.spec.stages
				actor.kit.note = "In progress • " + steps[int(actor.kit.progress*steps.size())]
			continue
		cancel(actor)
		var spec := _spec(actor,p,j.action,j.site)
		if spec.is_empty(): continue
		if spec.item != "":
			if actor.kit.stock.get(spec.item,0) <= 0: continue
			actor.kit.stock[spec.item] -= 1
		actor.kit.note = _apply(actor,p,j.action)

func _spec(a,p,action:String,site:bool) -> Dictionary:
	var ph = p.ph
	if not a.ph.vital_pair_active() or ph.state == 2 or ph.truly_dead: return {}
	var op := action.get_slice(":",0)
	var arg := action.get_slice(":",1) if ":" in action else ""
	if action != (op if arg == "" else op+":"+arg): return {}
	var level := tier(a.role)
	if a.ph.oxygen_band()==3 or a.ph.arm_load()>=1: return {}
	match action:
		"scan":
			if level>=2 and a.kit.stock.get("scanner",0)>0: return {"item":"","seconds":1.0}
		"cpr":
			if ph.state==1: return {"item":"","seconds":4.0}
		"revive":
			if ph.state==1 and level>=2: return {"item":action,"seconds":5.0}
		"dialysis":
			if level==3 and site and (ph.tox_total>0 or chart(ph).od):
				return procedure(action,"dialysis")
	match op:
		"drug":
			if arg in BRANDS and level>=data.drugs.drugs[arg].tier: return {"item":arg,"seconds":1.5}
		"bag":
			if arg in ["O-","A+"] and level>=2 and ph.blood_ml<ph.phys.blood_volume_ml:
				return {"item":arg,"seconds":4.0}
		"repair","graft":
			if level==3 and site and arg in ph.ORGANS and ph.organ_damage.get(arg,0)>0:
				if ph.organ_destroyed.get(arg,false)==(op=="graft") and not (arg=="brain" and op=="graft"):
					return procedure(op,"organ_repair")
		"splint","surgery":
			if arg not in ph.REGIONS or ph.limb_load(arg)<=0: return {}
			if op=="splint":
				if arg in LIMBS and ph.region_damage[arg].get("brute",0)>0: return {"item":op,"seconds":2.0}
			elif level>=2:
				for w in ph.wounds:
					if w.region==arg and not w.dressed: return {}
				return procedure(op,"fracture_repair")
		"pack","dress":
			var i := arg.to_int()
			if str(i)!=arg or i<0 or i>=ph.wounds.size(): return {}
			var w:Dictionary = ph.wounds[i]
			if w.dressed or (op=="pack") != (w.needs_pack and not w.packed): return {}
			return {"item":"packing" if op=="pack" else "dressing","seconds":2.0 if tier(a.role)>1 else 3.5}
		"clamp","release":
			if arg in LIMBS and ph.tourniquets.has(arg)==(op=="release"):
				return {"item":"" if op=="release" else "tourniquet","seconds":1.0}
	return {}

func _apply(a,p,action:String) -> String:
	var ph = p.ph
	var arg := action.get_slice(":",1) if ":" in action else ""
	match action.get_slice(":",0):
		"pack": ph.pack_wound(arg.to_int())
		"dress": ph.dress_wound(arg.to_int())
		"clamp","release": ph.toggle_tourniquet(arg)
		"scan":
			a.kit.equipped = true
			var c := chart(ph)
			a.kit.report = {"patient":str(p.name),"history":c.history.duplicate(),"od":c.od,
				"blood":ph.blood_ml,"type":ph.blood_type,"tox":ph.tox_total,"oxy":ph.oxy_total,
				"load":c.load.duplicate(),"organs":ph.organ_damage.duplicate(),"lost":ph.organ_destroyed.duplicate(),
				"match":ph.blood_cfg.compatibility.get(ph.blood_type,[]),"flow":ph.bleed_rate_ml_min}
			return "Scan stored • repeat to update"
		"cpr":
			if chart(ph).cpr: return "CPR • held window only"
			chart(ph).cpr = true
			ph.window_remaining_s += ph.revive_cfg.window_rules.cpr_extension_min*60
			return "CPR • extended window"
		"revive":
			ph.revive()
			chart(ph).cpr = false
		"bag": ph.transfuse(arg,ph.blood_cfg.transfusion_rate_ml_min*2)
		"repair","graft":
			ph.organ_damage[arg] = 0.0
			ph.organ_destroyed[arg] = false
		"surgery":
			ph.region_damage.erase(arg)
			ph.tq_damage.erase(arg)
		"splint": heal(ph,arg,"brute",45 if tier(a.role)>=2 else 12)
		"dialysis":
			ph.tox_total = 0
			chart(ph).load.clear()
			chart(ph).od = false
		"drug": return dose(ph,arg,a==p)
	return "Completed • " + action

func procedure(item:String,key:String) -> Dictionary:
	var cfg:Dictionary = data.surgeries.procedures[key]
	return {"item":item,"seconds":cfg.time_min*PLAY_SECONDS_PER_PROCEDURE_MINUTE,"stages":cfg.stages}

func heal(ph,region,kind,amount):
	var parts: Dictionary = ph.region_damage[region]
	parts[kind] = maxf(0,parts.get(kind,0)-amount)

# One game charge decays per minute. A scanner records the stack at application.
func dose(ph,key:String,own:bool) -> String:
	var c := chart(ph)
	c.load[key] = c.load.get(key,0)+60
	var count := ceili(c.load[key]/60.0)
	var limit := int(data.drugs.drugs[key].od_threshold)
	var od := count>limit
	var entry := "%s • %s %d/%d%s" % ["Self" if own else "Team",BRANDS[key].get_slice(" ",0),count,limit," OD" if od else ""]
	c.history.push_front(entry)
	if c.history.size()>20: c.history.pop_back()
	if od:
		c.od = true
		ph.apply_damage(60,"tox")
		ph.apply_organ_damage("heart" if key=="epinephrine_x" else "liver",18)
		if count>limit+1: ph.apply_organ_damage("brain",12)
		return entry + " • hospital filter needed"
	match key:
		"painstop","tramadol_x":
			ph.stamina = minf(100,ph.stamina+(30 if key=="painstop" else 60))
			ph.exhausted = false
		"firstaid_mix","bicaridine_x","kelotane_x":
			for region in ph.region_damage:
				if key!="kelotane_x": heal(ph,region,"brute",8 if key=="firstaid_mix" else 20)
				if key!="bicaridine_x": heal(ph,region,"burn",8 if key=="firstaid_mix" else 20)
		"epinephrine_x": ph.apply_damage(-65,"oxy")
		"peridaxon_x":
			if c.support<=0: ph.support_oxy_s += ph.phys.brain_oxy_s
			c.support = 45.0
		"dylovene_x": ph.apply_damage(-30,"tox")
	return entry
