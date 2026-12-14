#!/usr/bin/env python3
"""Project Flatline medical-system simulation: run all scenarios + parameter sweeps.

Sweeps the revival-window dial (5/15/30 min) x rear-line capacity (doctors 1/2/3)
for each scenario (baseline skirmish, single mass-casualty event, double MCI,
sustained grind), prints console tables and writes RESULTS.md.

Usage:  python run_scenarios.py [--quick]
  --quick: 2 seeds instead of the configured count (fast smoke run)
"""
import sys
import time
from pathlib import Path

BASE = Path(__file__).resolve().parent
sys.path.insert(0, str(BASE))

from medsim.dataloader import load_config                    # noqa: E402
from medsim.roundsim import RoundSim                         # noqa: E402
from medsim.patient import Patient                           # noqa: E402
from medsim import report                                    # noqa: E402


def run_one(cfg, scenario, window, docs, seed):
    sim = RoundSim(cfg, scenario, window, docs, seed=seed)
    metrics = sim.run()
    return metrics.summary(docs, window), sim.metrics


# --------------------------------------------------------------- self-checks
def selfcheck(cfg):
    checks = []

    def check(name, ok, detail=""):
        checks.append((name, bool(ok), detail))

    # 1) revival window fully resets on each new death, even immediately after a revive
    sim = RoundSim(cfg, "baseline_skirmish", 15, 1, seed=7)
    p = sim.patients[0]
    sim.fighting.discard(p.id)
    p.set_state(Patient.DOWNED)
    sim._arrest(p)
    w1 = p.window_end - sim.loop.now
    p.dead = False                      # revived
    p.set_state(Patient.DOWNED)
    sim._arrest(p)                      # dies again immediately
    w2 = p.window_end - sim.loop.now
    check("window resets on re-death", abs(w1 - 15) < 1e-9 and abs(w2 - 15) < 1e-9,
          f"first death window={w1:.1f}min, immediate re-death window={w2:.1f}min")

    # 2) physiological + queue invariants across probe runs at the extremes
    probe_cfgs = [("baseline_skirmish", 5, 1), ("sustained_grind", 30, 3), ("mci_single", 15, 2)]
    ok_states = True
    ok_blood = True
    ok_queues = True
    ok_count = True
    det = []
    for sc, w, d in probe_cfgs:
        sim = RoundSim(cfg, sc, w, d, seed=3)
        m = sim.run()
        s = m.summary(d, w)
        for pat in sim.patients:
            if pat.state not in Patient.ALL_STATES:
                ok_states = False
            if pat.terminal != (pat.state == Patient.PERMADEAD):
                ok_states = False
        n_term = sum(1 for pat in sim.patients if pat.terminal)
        n_pipe = sum(m.in_pipeline.values())
        n_fight = sum(1 for pat in sim.patients if pat.state == Patient.FIGHTING)
        if n_term + n_pipe + n_fight != len(sim.patients):
            ok_count = False
        if m.min_blood_ever < cfg["physiology"]["arrest_blood_ml"] - 1e-6:
            ok_blood = False
        if any(q.terminal for q in sim.front_queue + sim.rear_queue):
            ok_queues = False
        if not (0 <= sim.corpsmen_free <= sim.n_corpsmen and 0 <= sim.doctors_free <= d):
            ok_queues = False
        if s["permadeaths"] > s["casualties"] or s["revives_rear"] + s["revives_field"] > s["arrests"] + 1e-9:
            ok_count = False
        det.append(f"{sc}(w{w},d{d}): cas={s['casualties']:.0f} pd={s['permadeaths']:.0f} "
                   f"rev={s['revives_rear'] + s['revives_field']:.0f}")
    check("all patients in valid terminal/pipeline states", ok_states)
    check("player accounting closes (terminal+pipeline+fighting=force)", ok_count, "; ".join(det))
    check("blood volume never drops below the arrest threshold", ok_blood)
    check("queues consistent, staff pools bounded, no terminal in queues", ok_queues)

    # 3) determinism: same seed -> identical results
    import math
    s1, _ = run_one(cfg, "mci_single", 15, 2, seed=11)
    s2, _ = run_one(cfg, "mci_single", 15, 2, seed=11)
    check("deterministic under fixed seed",
          all((math.isnan(s1[k]) and math.isnan(s2[k])) or abs(s1[k] - s2[k]) < 1e-12
              for k in s1 if isinstance(s1[k], (int, float)) and not isinstance(s1[k], bool)))
    return checks


# ------------------------------------------------------------------- sweep
def main():
    t0 = time.time()
    quick = "--quick" in sys.argv
    cfg = load_config(BASE / "data")
    sweep = cfg["scenarios"]["sweep"]
    seeds = 2 if quick else sweep["seeds"]
    sweep = dict(sweep, seeds=seeds)

    print("Running self-checks...")
    checks = selfcheck(cfg)
    all_ok = all(ok for _, ok, _ in checks)
    for name, ok, detail in checks:
        print(f"  [{'PASS' if ok else 'FAIL'}] {name} {detail}")
    if not all_ok:
        print("SELF-CHECKS FAILED -- aborting before sweep.")
        return 1

    scenarios = list(cfg["scenarios"]["scenarios"].keys())
    results = {}
    raw_timelines = {}
    total = len(scenarios) * len(sweep["revival_window_min"]) * len(sweep["doctors"]) * seeds
    done = 0
    for name in scenarios:
        results[name] = {}
        for w in sweep["revival_window_min"]:
            for d in sweep["doctors"]:
                summaries = []
                timelines = []
                for seed in range(seeds):
                    s, m = run_one(cfg, name, w, d, seed)
                    summaries.append(s)
                    timelines.append(m.strength_timeline)
                    done += 1
                results[name][(w, d)] = report.aggregate(summaries)
                raw_timelines.setdefault(name, {})[(w, d)] = timelines
        print(f"  scenario {name}: {done}/{total} runs done")

    console = report.render_console(cfg, results, raw_timelines, sweep, checks)
    print(console)

    md = report.build_results_md(cfg, results, raw_timelines, sweep, checks)
    out_path = BASE / "RESULTS.md"
    out_path.write_text(md, encoding="utf-8")
    print(f"\nWrote {out_path}  ({time.time() - t0:.1f}s total, {total} runs)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
