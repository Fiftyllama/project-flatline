"""Round simulation: casualty generation, frontline, transport, rear line, revival windows.

Pipeline: engagement -> casualty -> (corpsman stabilize | arrest) -> transport ->
rear doctor queue (EDF triage: soonest window expiry first) -> revive/surgery ->
walk back to the line. Permadeath causes: unrecovered body, expired in transit,
queue overflow, triaged out, lost cause.
"""
import random

from .eventloop import EventLoop
from .metrics import Metrics
from .patient import Patient
from . import wounding

INF = float("inf")


class RoundSim:
    def __init__(self, cfg, scenario_name, revival_window_min=None, doctors=None, seed=0):
        self.cfg = cfg
        self.sc = cfg["scenarios"]["scenarios"][scenario_name]
        self.scenario_name = scenario_name
        sweep = cfg["scenarios"]["sweep"]
        self.window_min = (revival_window_min if revival_window_min is not None
                           else self.sc.get("revival_window_min", sweep["revival_window_min"][1]))
        self.n_docs = doctors if doctors is not None else self.sc.get("doctors", 2)
        self.round_min = float(self.sc["round_min"])
        self.force = self.sc["force_size"]
        self.n_corpsmen = self.sc["corpsmen"]
        self.phys = cfg["physiology"]
        self.transport_min = self.sc.get("transport_time_min", self.phys["transport_time_min"])
        self.hold = self.phys["active_treatment_window_hold_factor"]
        self.cpr_ext = self.phys["cpr_window_extension_min"]

        self.rng = random.Random(seed)
        self.loop = EventLoop()
        self.metrics = Metrics(self.round_min, self.force, self.n_corpsmen)
        self.patients = [Patient(i) for i in range(self.force)]
        for p in self.patients:
            p.blood = self.phys["blood_volume_ml"]
        self.fighting = set(range(self.force))
        self.corpsmen_free = self.n_corpsmen
        self.doctors_free = self.n_docs
        self.front_queue = []
        self.rear_queue = []

    # ---------------------------------------------------------------- run
    def run(self):
        for item in self.sc["schedule"]:
            if item["type"] == "stream":
                self._schedule_stream(item["engagement"], item["from_min"], item["until_min"])
            elif item["type"] == "event":
                self.loop.schedule(item["at_min"],
                                   lambda it=item: self._run_engagement(it["engagement"], stagger_max=0.0))
        t = 5.0
        while t <= self.round_min:
            self.loop.schedule(t, lambda: self.metrics.sample_strength(
                self.loop.now, len(self.fighting)))
            t += 5.0
        self.loop.run(self.round_min)
        self._finalize()
        return self.metrics

    # ------------------------------------------------------- event helpers
    def _schedule_guarded(self, p, delay, fn):
        """Schedule fn; it is dropped if the patient changed state (epoch) or died for good."""
        e = p.epoch
        def cb():
            if p.epoch == e and not p.terminal:
                fn()
        self.loop.schedule(delay, cb)

    def _schedule_expiry(self, p):
        """Window expiry. Guarded by (still dead, same projected window_end) so that
        window extensions/re-projections during treatment invalidate older events."""
        end = p.window_end
        def cb():
            if (not p.terminal and p.dead and p.window_end == end
                    and p.state in (Patient.ARRESTED, Patient.FIELD_TREAT, Patient.TRANSPORT,
                                    Patient.REAR_QUEUE, Patient.REAR_TREAT)):
                cause = {"arrested": "unrecovered", "field_treat": "unrecovered",
                         "transport": "in_transit", "rear_queue": "queue_overflow",
                         "rear_treat": "queue_overflow"}.get(p.state, "unrecovered")
                self._permadeath(p, cause)
        self.loop.schedule(max(0.0, end - self.loop.now), cb)

    # ------------------------------------------------ casualty generation
    def _schedule_stream(self, eng_id, next_at, until_min):
        if next_at >= until_min:
            return
        def fire():
            if self.loop.now < until_min:
                self._run_engagement(eng_id, stagger_max=0.0)
                eng = self.cfg["engagements"]["engagement_types"][eng_id]
                nxt = self.loop.now + self.rng.uniform(*eng["interval_min"])
                self._schedule_stream(eng_id, nxt, until_min)
        self.loop.schedule(next_at - self.loop.now, fire)

    def _run_engagement(self, eng_id, stagger_max):
        eng = self.cfg["engagements"]["engagement_types"][eng_id]
        if "casualty_range" in eng:
            count = self.rng.randint(*eng["casualty_range"])
            stagger = eng.get("duration_min", stagger_max)
        else:
            counts = {int(k): v for k, v in eng["casualty_counts"].items()}
            count = self.rng.choices(list(counts.keys()), weights=list(counts.values()), k=1)[0]
            stagger = stagger_max
        avail = sorted(self.fighting)
        if not avail:
            return
        victims = self.rng.sample(avail, min(count, len(avail)))
        mix = eng["severity_mix"]
        srcw = eng["wound_source_weights"]
        for pid in victims:
            sev = self.rng.choices(list(mix.keys()), weights=list(mix.values()), k=1)[0]
            if stagger > 0:
                self.loop.schedule(self.rng.uniform(0, stagger),
                                   lambda pid=pid, sev=sev, s=srcw: self._make_casualty(pid, sev, s))
            else:
                self._make_casualty(pid, sev, srcw)

    def _make_casualty(self, pid, sev, srcw):
        p = self.patients[pid]
        self.fighting.discard(pid)
        self.metrics.casualties_by_class[sev] += 1
        if sev == "lost":
            # rare irrecoverable state (decapitation analog) -- the honest exception
            self._permadeath(p, "lost_cause")
            return
        if sev == "light":
            p.set_state(Patient.SELF_AID)
            self._schedule_guarded(p, self.phys["self_aid_time_min"],
                                  lambda: self._return_to_line(p))
            return
        wounding.build_casualty(p, sev, srcw, self.rng, self.cfg)
        wounding.check_od(p, self.cfg, self.metrics)
        p.set_state(Patient.DOWNED)
        self.front_queue.append(p)
        if p.blood <= self.phys["arrest_blood_ml"]:
            self._arrest(p)          # finishing blow on an already-hurt player
            return
        if p.bleed_rate > 0:
            t = (p.blood - self.phys["arrest_blood_ml"]) / p.bleed_rate
            self._schedule_guarded(p, t, lambda: self._arrest(p))
        self._front_dispatch()

    def _arrest(self, p):
        if p.terminal or p.dead:
            return
        p.blood = self.phys["arrest_blood_ml"]
        p.set_state(Patient.ARRESTED)   # bump: kills any pending bleed-out event
        p.dead = True
        p.window_len = self.window_min  # fresh FULL window every death
        p.window_end = self.loop.now + self.window_min
        self.metrics.bump("arrests")
        self._schedule_expiry(p)
        self._front_dispatch()

    def _return_to_line(self, p):
        p.set_state(Patient.FIGHTING)
        self.fighting.add(p.id)

    # ------------------------------------------------------------ frontline
    def _front_dispatch(self):
        self.front_queue = [q for q in self.front_queue
                            if not q.terminal and q.state in (Patient.DOWNED, Patient.ARRESTED)]
        now = self.loop.now
        arrest_blood = self.phys["arrest_blood_ml"]

        def deadline(q):
            if q.state == Patient.ARRESTED:
                return q.window_end
            if q.bleed_rate > 0:
                return now + (q.blood - arrest_blood) / q.bleed_rate
            return INF

        while self.corpsmen_free > 0 and self.front_queue:
            p = min(self.front_queue, key=deadline)
            self.front_queue.remove(p)
            if p.state == Patient.DOWNED:
                self._start_stabilize(p)
            else:
                self._start_bag_or_fieldrevive(p)

    def _start_stabilize(self, p):
        d = wounding.stabilize_time(p, self.cfg)
        rate = p.bleed_rate
        self.corpsmen_free -= 1
        p.service_kind, p.service_start = "corpsman", self.loop.now
        p.set_state(Patient.FIELD_TREAT)  # bump: bleed-out handled analytically below
        self._schedule_guarded(p, d, lambda: self._stabilize_done(p, d, rate))

    def _stabilize_done(self, p, d, rate):
        now = self.loop.now
        self.corpsmen_free += 1
        p.service_kind = None
        self.metrics.bump("corpsman_busy_min", d)
        self.metrics.supplies["adv_trauma_kit"] += 1
        arrest_blood = self.phys["arrest_blood_ml"]

        if rate > 0 and (p.blood - rate * d) <= arrest_blood:
            # coded mid-treatment: window starts at the crossing moment
            t_cross = now - d + (p.blood - arrest_blood) / rate
            p.blood = arrest_blood
            p.set_state(Patient.ARRESTED)
            p.dead = True
            p.window_len = self.window_min
            p.window_end = t_cross + self.window_min
            self.metrics.bump("arrests")
            self._schedule_expiry(p)
            self.front_queue.append(p)
            self._front_dispatch()
            return

        if rate > 0:
            p.blood -= rate * d
        wounding.stop_bleeding(p)
        if "fracture" in p.conditions:
            p.splinted = True
            self.metrics.supplies["splint"] += 1
        if "shrapnel" in p.conditions:
            p.shrapnel_yanked = True
        plan = wounding.administer_plan(p, self.cfg, self.metrics)
        if plan:
            p.blood = min(self.phys["blood_volume_ml"],
                          p.blood + self.phys["iv_blood_restore_ml"])
            self.metrics.supplies["iv_kit"] += 1
            self.metrics.supplies["blood_bag"] += 1
        self.metrics.note_blood(p.blood)

        if wounding.needs_rear(p, self.cfg):
            p.set_state(Patient.TRANSPORT)
            self._schedule_guarded(p, self.transport_min, lambda: self._rear_arrive(p))
        else:
            self._send_walkback(p)
        self._front_dispatch()

    def _start_bag_or_fieldrevive(self, p):
        now = self.loop.now
        if wounding.field_eligible(p, self.cfg):
            d = self.cfg["treatments"]["field_revive"]["time_min"]
        else:
            d = self.cfg["treatments"]["bag_time_min"]
        self.corpsmen_free -= 1
        p.service_kind, p.service_start = "corpsman", now
        remaining = p.window_end - now
        # CPR/life support: window decays at hold_factor while under hands.
        # Re-project the expiry so it can fire mid-service if the window runs out.
        p.window_end = now + remaining / self.hold
        p.set_state(Patient.FIELD_TREAT)
        self._schedule_expiry(p)
        self._schedule_guarded(p, d, lambda: self._dead_service_done(p, d, remaining))

    def _dead_service_done(self, p, d, remaining_at_start):
        now = self.loop.now
        self.corpsmen_free += 1
        p.service_kind = None
        self.metrics.bump("corpsman_busy_min", d)
        consumed = self.hold * d
        if now >= p.window_end:
            # window ran out mid-service (expiry event fires/handled separately)
            return
        field = wounding.field_eligible(p, self.cfg)
        if field:
            self.metrics.bump("revives_field")
            self.metrics.revives_by_class[p.severity_class or "unknown"] += 1
            self.metrics.supplies["defib_charge"] += 1
            p.dead = False
            wounding.stop_bleeding(p)
            p.blood = min(self.phys["blood_volume_ml"],
                          p.blood + self.phys["iv_blood_restore_ml"])
            self._send_walkback(p)
        else:
            # bagged & stasis: window keeps ticking during transport, plus CPR extension
            self.metrics.supplies["stasis_bag"] += 1
            p.window_end = now + (remaining_at_start - consumed) + self.cpr_ext
            p.set_state(Patient.TRANSPORT)
            self._schedule_expiry(p)
            self._schedule_guarded(p, self.transport_min, lambda: self._rear_arrive(p))
        self._front_dispatch()

    # ------------------------------------------------------------ rear line
    def _rear_arrive(self, p):
        p.rear_arrival = self.loop.now
        p.set_state(Patient.REAR_QUEUE)
        self.rear_queue.append(p)
        self._rear_dispatch()

    def _rear_dispatch(self):
        """Doctor triage: revivable dead first (earliest window expiry), then living
        surgical patients (worst wound picture first). A dead patient whose window
        cannot cover the held treatment time is triaged out (expectant)."""
        self.rear_queue = [q for q in self.rear_queue if not q.terminal]
        while self.doctors_free > 0 and self.rear_queue:
            now = self.loop.now
            dead = [q for q in self.rear_queue if q.dead]
            if dead:
                p = min(dead, key=lambda q: q.window_end)
            else:
                p = max(self.rear_queue,
                        key=lambda q: wounding.difficulty_score(q, self.cfg))
            self.rear_queue.remove(p)
            self.metrics.rear_waits.append(now - p.rear_arrival)

            if p.dead:
                svc = wounding.doctor_service_time(p, self.cfg, alive=False)
                remaining = p.window_end - now
                consumed = self.hold * svc
                if consumed >= remaining:
                    # expectant: declaring costs the doctor the triage time
                    self.doctors_free -= 1
                    self.metrics.bump("triage_declares")
                    self._permadeath(p, "triaged_out")
                    declare = self.phys["triage_declare_time_min"]
                    self.loop.schedule(declare, lambda b=declare: self._doctor_freed(b))
                    continue
                self.doctors_free -= 1
                p.service_kind, p.service_start = "doctor", now
                p.window_end = now + remaining / self.hold   # life-support projection
                p.set_state(Patient.REAR_TREAT)
                self._schedule_expiry(p)
                self._schedule_guarded(p, svc, lambda: self._doctor_done(p, svc, was_alive=False))
            else:
                svc = wounding.doctor_service_time(p, self.cfg, alive=True)
                self.doctors_free -= 1
                p.service_kind, p.service_start = "doctor", now
                p.set_state(Patient.REAR_TREAT)
                self._schedule_guarded(p, svc, lambda: self._doctor_done(p, svc, was_alive=True))

    def _doctor_freed(self, busy):
        self.doctors_free += 1
        self.metrics.bump("doctor_busy_min", busy)
        self._rear_dispatch()

    def _doctor_done(self, p, svc, was_alive):
        if p.terminal:
            return
        now = self.loop.now
        self.doctors_free += 1
        p.service_kind = None
        self.metrics.bump("doctor_busy_min", svc)
        self.metrics.bump("processed")
        if was_alive:
            self.metrics.bump("surgeries_done")
        else:
            self.metrics.bump("revives_rear")
            self.metrics.revives_by_class[p.severity_class or "unknown"] += 1
            self.metrics.supplies["defib_charge"] += 1
            self.metrics.window_remaining_at_revive.append(max(0.0, p.window_end - now))
            p.dead = False
            p.blood = min(self.phys["blood_volume_ml"],
                          p.blood + self.phys["iv_blood_restore_ml"])
        for pr in wounding.pending_procedures(p, self.cfg, alive=was_alive):
            for s in self.cfg["surgeries"]["procedures"][pr]["supply"]:
                self.metrics.supplies[s] += 1
        wounding.cure_surgical(p, self.cfg)
        self._send_walkback(p)
        self._rear_dispatch()

    # ----------------------------------------------------------- transitions
    def _send_walkback(self, p):
        p.set_state(Patient.WALKBACK)
        t = self.phys["walkback_time_min"] * (
            1 + self.phys["pain_walkback_slowdown_per_tier"] * p.pain_tier)
        self._schedule_guarded(p, t, lambda: self._return_to_line(p))

    def _permadeath(self, p, cause):
        if p.terminal:
            return
        now = self.loop.now
        if p.service_kind == "corpsman":
            self.corpsmen_free += 1
            self.metrics.bump("corpsman_busy_min", now - p.service_start)
            p.service_kind = None
        elif p.service_kind == "doctor":
            self.doctors_free += 1
            self.metrics.bump("doctor_busy_min", now - p.service_start)
            p.service_kind = None
        p.terminal = True
        p.permadeath_cause = cause
        p.set_state(Patient.PERMADEAD)   # bump: invalidates all pending guarded events
        self.fighting.discard(p.id)
        self.metrics.permadeaths_by_cause[cause] += 1
        self.metrics.permadeaths_by_class[p.severity_class or "lost"] += 1
        # a death may have freed staff mid-service: refill their hands immediately
        self._front_dispatch()
        self._rear_dispatch()

    # ------------------------------------------------------------- finalize
    def _finalize(self):
        m = self.metrics
        for p in self.patients:
            m.note_blood(p.blood)
            if not p.terminal and p.state != Patient.FIGHTING:
                m.in_pipeline[p.state] += 1
        # queue hygiene: no terminal patient may linger in a queue
        self.front_queue = [q for q in self.front_queue if not q.terminal]
        self.rear_queue = [q for q in self.rear_queue if not q.terminal]
