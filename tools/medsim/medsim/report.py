"""Console tables + RESULTS.md generation (numbers come straight from the runs)."""
from pathlib import Path

CAUSE_ORDER = ["unrecovered", "in_transit", "queue_overflow", "triaged_out", "lost_cause"]
CAUSE_SHORT = {
    "unrecovered": "unrecov", "in_transit": "transit", "queue_overflow": "q-overflow",
    "triaged_out": "triaged", "lost_cause": "lost",
}


def aggregate(summaries):
    """Mean across seeds (numeric keys averaged; counter dicts merged then averaged)."""
    n = len(summaries)
    agg = {}
    for k in summaries[0]:
        vals = [s[k] for s in summaries]
        if k in ("causes", "casualties_by_class", "revives_by_class", "permadeaths_by_class"):
            merged = {}
            for d in vals:
                for kk, vv in d.items():
                    merged[kk] = merged.get(kk, 0) + vv
            agg[k] = {kk: vv / n for kk, vv in merged.items()}
        elif isinstance(vals[0], (int, float)) and not isinstance(vals[0], bool):
            agg[k] = sum(vals) / n
        else:
            agg[k] = vals[0]
    return agg


def _grid(title, row_labels, col_labels, cells, fmt="{:>9.1f}"):
    lines = ["", title]
    lines.append("{:<16}".format("") + "".join("{:>11}".format(c) for c in col_labels))
    for rl, row in zip(row_labels, cells):
        lines.append("{:<16}".format(str(rl)) + "".join("{:>11}".format(fmt.format(v)) for v in row))
    return "\n".join(lines)


def scenario_block(name, cfg, res, sweep, width=None):
    """All console tables for one scenario. res[(window, doctors)] -> aggregated summary."""
    sc = cfg["scenarios"]["scenarios"][name]
    windows = sweep["revival_window_min"]
    docs = sweep["doctors"]
    out = []
    sep = "=" * 78
    out.append(sep)
    out.append(f" SCENARIO {name}  (round {sc['round_min']} min, force {sc['force_size']}, "
               f"corpsmen {sc['corpsmen']}; mean of {sweep['seeds']} seeds)")
    out.append(sep)

    def cellgrid(title, key, fmt="{:>9.1f}", scale=1.0):
        cells = [[res[(w, d)][key] * scale for d in docs] for w in windows]
        return _grid(title, [f"window={w}min" for w in windows],
                     [f"docs={d}" for d in docs], cells, fmt)

    out.append(cellgrid(" Permadeaths (players lost for good)", "permadeaths"))
    out.append(cellgrid(" Doctor-processed patients per hour (revives + surgeries)",
                        "processed_per_hour"))
    out.append(cellgrid(" Avg frontline effective strength (%)", "avg_strength",
                         fmt="{:>9.0f}", scale=100.0))

    # permadeath cause breakdown, all 9 configs
    out.append("")
    out.append(" Window expirations / losses by cause (mean players):")
    hdr = "{:<18}".format("config") + "".join("{:>11}".format(CAUSE_SHORT[c]) for c in CAUSE_ORDER)
    out.append(hdr)
    for w in windows:
        for d in docs:
            causes = res[(w, d)]["causes"]
            row = "{:<18}".format(f"w={w},docs={d}")
            row += "".join("{:>11}".format(f"{causes.get(c, 0):.1f}") for c in CAUSE_ORDER)
            out.append(row)

    head = res[(sweep["revival_window_min"][1], docs[1])]
    out.append("")
    out.append(f" Headline (window={head['window_min']}min, docs={head['doctors']}): "
               f"casualties={head['casualties']:.1f}, arrests={head['arrests']:.1f}, "
               f"field revives={head['revives_field']:.1f}, rear revives={head['revives_rear']:.1f}, "
               f"surgeries={head['surgeries_done']:.1f}")
    out.append(f"   doctor utilization={head['doctor_util'] * 100:.0f}%, "
               f"corpsman utilization={head['corpsman_util'] * 100:.0f}%, "
               f"OD events={head['od_events']:.1f}, avg rear queue wait={head['avg_rear_wait']:.1f} min, "
               f"still-in-pipeline at round end={head['in_pipeline_end']:.1f}")
    return "\n".join(out)


def strength_curve_table(title, raw, keys, step=15):
    """Mean frontline strength over time. keys: list of (label, scenario, window, doctors)."""
    merged = {}
    max_t = 0
    for label, sc, w, d in keys:
        for tl in raw[sc][(w, d)]:
            for t, s in tl:
                merged.setdefault((label, int(t)), []).append(s)
                max_t = max(max_t, int(t))
    if not merged:
        return ""
    out = ["", f" {title} (% of force)"]
    out.append("{:<10}".format("t(min)") + "".join("{:>18}".format(lbl) for lbl, *_ in keys))
    for t in range(0, max_t + 1, step):
        row = "{:<10}".format(t)
        for lbl, *_ in keys:
            vals = merged.get((lbl, t))
            row += "{:>18}".format(f"{sum(vals) / len(vals) * 100:.0f}" if vals else "-")
        out.append(row)
    return "\n".join(out)


def render_console(cfg, results, raw, sweep, checks):
    sep = "#" * 78
    parts = [sep, "# PROJECT FLATLINE -- medical-system simulation results", sep]
    parts.append("")
    parts.append("Validation self-checks:")
    for name, ok, detail in checks:
        parts.append(f"  [{'PASS' if ok else 'FAIL'}] {name}: {detail}")
    parts.append("")
    parts.append("Headline at window=15min, doctors=2 (mean of seeds):")
    hdr = "{:<20}{:>11}{:>13}{:>13}{:>10}{:>12}{:>11}".format(
        "scenario", "casualties", "proc/hr", "permadead", "pd%", "avg str%", "doc util%")
    parts.append(hdr)
    wmid = sweep["revival_window_min"][1]
    dmid = sweep["doctors"][1]
    for name, res in results.items():
        s = res[(wmid, dmid)]
        parts.append("{:<20}{:>11.1f}{:>13.1f}{:>13.1f}{:>10.0f}{:>12.0f}{:>11.0f}".format(
            name, s["casualties"], s["processed_per_hour"], s["permadeaths"],
            s["pd_rate"] * 100, s["avg_strength"] * 100, s["doctor_util"] * 100))
    for name, res in results.items():
        parts.append(scenario_block(name, cfg, res, sweep))
    return "\n".join(parts)


def _g(results, sc, w, d, key):
    return results[sc][(w, d)][key]


def _md_grid(title, rows, cols, cells, fmt="{:.1f}"):
    lines = [f"**{title}**", "",
             "| config | " + " | ".join(str(c) for c in cols) + " |",
             "|" + "---|" * (len(cols) + 1)]
    for rl, row in zip(rows, cells):
        lines.append(f"| {rl} | " + " | ".join(fmt.format(v) for v in row) + " |")
    return "\n".join(lines)


def _md_scenario_section(name, cfg, res, sweep):
    sc = cfg["scenarios"]["scenarios"][name]
    windows = sweep["revival_window_min"]
    docs = sweep["doctors"]
    rows = [f"window={w} min" for w in windows]
    cols = [f"{d} doctor{'s' if d > 1 else ''}" for d in docs]
    out = [f"## Scenario: `{name}`",
           f"`{sc['round_min']}` min round, force of {sc['force_size']} "
           f"({sc['corpsmen']} corpsmen at the front). Values are means over "
           f"{sweep['seeds']} seeds.", ""]

    cells = [[res[(w, d)]["permadeaths"] for d in docs] for w in windows]
    out.append(_md_grid("Permadeaths (players lost for good)", rows, cols, cells))
    out.append("")

    cells = [[res[(w, d)]["processed_per_hour"] for d in docs] for w in windows]
    out.append(_md_grid("Doctor-processed patients per hour (revives + surgeries)", rows, cols, cells))
    out.append("")

    cells = [[res[(w, d)]["avg_strength"] * 100 for d in docs] for w in windows]
    out.append(_md_grid("Average frontline effective strength (%)", rows, cols, cells, fmt="{:.0f}"))
    out.append("")

    lines = ["**Window expirations / losses by cause (mean players)**", "",
             "| config | " + " | ".join(CAUSE_SHORT[c] for c in CAUSE_ORDER) + " |",
             "|" + "---|" * (len(CAUSE_ORDER) + 1)]
    for w in windows:
        for d in docs:
            causes = res[(w, d)]["causes"]
            lines.append(f"| w={w}, docs={d} | " +
                         " | ".join(f"{causes.get(c, 0):.1f}" for c in CAUSE_ORDER) + " |")
    out.append("\n".join(lines))

    head = res[(windows[1], docs[1])]
    out += ["",
            f"Headline (window={head['window_min']} min, {head['doctors']} doctors): "
            f"**{head['casualties']:.1f} casualties**, {head['arrests']:.1f} arrests, "
            f"{head['revives_field']:.1f} field revives, {head['revives_rear']:.1f} rear revives, "
            f"{head['surgeries_done']:.1f} surgeries; doctor utilization "
            f"{head['doctor_util'] * 100:.0f}%, corpsman utilization {head['corpsman_util'] * 100:.0f}%; "
            f"{head['od_events']:.1f} overdose events; {head['in_pipeline_end']:.1f} players still "
            f"in the medical pipeline when the round ended.",
            ""]
    return "\n".join(out)


def build_results_md(cfg, results, raw, sweep, checks):
    windows = sweep["revival_window_min"]
    docs = sweep["doctors"]
    wmid, dmid = windows[1], docs[1]
    L = []
    L.append("# Medical-system simulation results (Project Flatline)")
    L.append("")
    L.append(f"Generated by `tools/medsim/run_scenarios.py` -- discrete-event simulation of one "
             f"round's medical pipeline. Parameter sweep: revival window "
             f"({', '.join(str(w) for w in windows)} min) x rear-line capacity "
             f"({', '.join(str(d) for d in docs)} doctors), {sweep['seeds']} seeds per cell, "
             f"{len(results) * len(windows) * len(docs) * sweep['seeds']} runs total.")
    L.append("")
    L.append("## Model")
    L.append("")
    L.append("```")
    L.append("engagement -> casualty (wound picture: 7 regions x wound tiers, condition rolls)")
    L.append("  -> frontline: 4 corpsmen stabilize (stop bleed, splint, IV, drug plan) /")
    L.append("     cardiac arrest -> revival window starts (FULL window, resets on each revive)")
    L.append("     low-difficulty arrest -> T2 field revive (defib) at the frontline")
    L.append("     high-difficulty arrest -> stasis bag + CPR extension -> transport (9 min)")
    L.append("  -> rear line: doctor queue, EDF triage (soonest window expiry first);")
    L.append("     revive = base sequence + surgery for each revive-blocking condition;")
    L.append("     expectant patients whose window can't cover held treatment time -> triaged out")
    L.append("  -> revived/repaired -> walk back (pain-slowed) -> fighting again")
    L.append("```")
    L.append("")
    L.append("Key data-driven parameters (see `data/*.json` for the full tables):")
    phys = cfg["physiology"]
    L.append("")
    L.append("| parameter | value |")
    L.append("|---|---|")
    L.append(f"| blood volume / arrest threshold | {phys['blood_volume_ml']} ml / {phys['arrest_blood_ml']} ml |")
    L.append(f"| transport / walk-back | {phys['transport_time_min']} / {phys['walkback_time_min']} min |")
    L.append(f"| CPR window extension | +{phys['cpr_window_extension_min']} min at bagging |")
    L.append(f"| window decay under active treatment (hold) | x{phys['active_treatment_window_hold_factor']} |")
    L.append(f"| field-revive score threshold (T2) | < {cfg['revive_rules']['field_revive']['max_score']} |")
    L.append(f"| revive base + procedures | {cfg['surgeries']['revive_base_time_min']} min + procedure times "
             f"(IB 8, organ 12, eschar 6, dialysis 10, fracture 4, shrapnel 3) |")
    L.append("")
    L.append("## Validation self-checks")
    L.append("")
    for name, ok, detail in checks:
        L.append(f"- [{'x' if ok else ' '}] **{'PASS' if ok else 'FAIL'}** {name}"
                 + (f" -- {detail}" if detail else ""))
    L.append("")
    L.append("## Headline (window = 15 min, 2 doctors)")
    L.append("")
    L.append("| scenario | casualties | processed/hr | permadeaths | pd rate | avg strength | doctor util |")
    L.append("|---|---|---|---|---|---|---|")
    for name, res in results.items():
        s = res[(wmid, dmid)]
        L.append(f"| {name} | {s['casualties']:.1f} | {s['processed_per_hour']:.1f} | "
                 f"{s['permadeaths']:.1f} | {s['pd_rate'] * 100:.0f}% | "
                 f"{s['avg_strength'] * 100:.0f}% | {s['doctor_util'] * 100:.0f}% |")
    L.append("")
    for name, res in results.items():
        L.append(_md_scenario_section(name, cfg, res, sweep))
        L.append("")

    # frontline strength over time: the saturation picture
    L.append("## Frontline effective strength over time")
    L.append("")
    L.append(strength_curve_table(
        "Sustained grind, window=15 min: 1 vs 3 doctors",
        raw, [("1 doctor", "sustained_grind", 15, 1), ("3 doctors", "sustained_grind", 15, 3)]))
    L.append("")
    L.append(strength_curve_table(
        "Single mass-casualty event, window=30 min: 1 vs 2 vs 3 doctors",
        raw, [("1 doctor", "mci_single", 30, 1), ("2 doctors", "mci_single", 30, 2),
              ("3 doctors", "mci_single", 30, 3)]))
    L.append("")

    # ---------------- insights (numbers computed from the run) ----------------
    def cat_save(w, d, sc="mci_single"):
        r = results[sc][(w, d)]
        cas = r["casualties_by_class"].get("catastrophic", 0)
        rev = r["revives_by_class"].get("catastrophic", 0)
        return (rev / cas * 100) if cas else float("nan")

    mci_load = _g(results, "mci_single", 30, 3, "doctor_busy_min")
    L.append("## Design insights")
    L.append("")
    L.append(f"1. **The revival window is the dial that decides *which* wound pictures are revivable at all.** "
             f"At window=5 min almost every death expires before or during transport "
             f"(in-transit/unrecovered expirations dominate: "
             f"{_g(results, 'mci_single', 5, 3, 'causes').get('in_transit', 0) +
                _g(results, 'mci_single', 5, 3, 'causes').get('unrecovered', 0):.1f} of "
             f"{_g(results, 'mci_single', 5, 3, 'permadeaths'):.1f} losses in the single-MCI scenario even with 3 doctors) "
             f"-- only frontline field-revives can beat a 5-minute window, so the rear line becomes surgery-only. "
             f"At window=15 min, catastrophic patients become knife-edge triage calls "
             f"(catastrophic save rate {cat_save(15, 3):.0f}% with 3 doctors); at 30 min they are routinely savable "
             f"({cat_save(30, 3):.0f}%). **Recommendation: 15 min is the floor, 30 min is where the full "
             f"T3 surgery fantasy actually functions** -- and only because active treatment holds the window at "
             f"x{phys['active_treatment_window_hold_factor']}: without life-support decay, even 30 min cannot cover "
             f"9 min transport + ~25 min of surgery. The window must be tuned *together* with the hold factor, "
             f"not independently.")
    L.append("")
    L.append(f"2. **One mass-casualty event is absorbable; two are not -- saturation is the intended break.** "
             f"One barrage costs roughly {mci_load / max(_g(results, 'mci_single', 30, 3, 'revives_rear') + _g(results, 'mci_single', 30, 3, 'surgeries_done'), 1):.0f} min "
             f"of doctor time per processed patient ({mci_load:.0f} doctor-minutes total with 3 doctors on scene). "
             f"A healthy rear line (2-3 doctors) clears a single event inside the round with few losses "
             f"(single MCI, window=30: {_g(results, 'mci_single', 30, 2, 'permadeaths'):.1f} permadeaths at 2 doctors, "
             f"{_g(results, 'mci_single', 30, 3, 'permadeaths'):.1f} at 3), while the double-MCI scenario -- the same "
             f"rear line hit twice 45 min apart -- loses "
             f"{_g(results, 'mci_double', 30, 2, 'permadeaths'):.1f} players at 2 doctors. "
             f"The front doesn't break from kills; it breaks when the medical queue depth outlives the window.")
    L.append("")
    grind_end_1 = _g(results, "sustained_grind", 15, 1, "end_strength") * 100
    grind_end_3 = _g(results, "sustained_grind", 15, 3, "end_strength") * 100
    L.append(f"3. **Rear-line capacity is the round's true throttle.** In the sustained grind "
             f"(assault-tempo contact for 180 min), 1 doctor ends the round at "
             f"{grind_end_1:.0f}% frontline strength and 3 doctors at {grind_end_3:.0f}% "
             f"(window=15 min). Casualty *generation* was identical across those cells -- the entire "
             f"difference is medical throughput, which is exactly the 'elastic front' behavior the design wants: "
             f"aggression converts into queue depth, queue depth into unrecovered windows, unrecovered windows "
             f"into a permanently thinner line. Two doctors per 40-player force is the knife's edge "
             f"(doctor utilization {_g(results, 'sustained_grind', 15, 2, 'doctor_util') * 100:.0f}%); "
             f"one doctor is a scheduled collapse.")
    L.append("")
    L.append("## Caveats")
    L.append("")
    L.append("- Supply stock is tracked (consumption per run) but never depletes; medevac/stretcher teams and "
             "surgical tables are assumed unlimited -- doctors are the only rear-line bottleneck.")
    L.append("- Corpsman treatment is non-preemptive (real play is interruptible, which would make the front "
             "slightly *worse* than modeled under fire).")
    L.append("- Defib heart damage, chem metabolism rates, and painkiller interactions are simplified to "
             "dosage-counting with data-driven OD thresholds; a full chem tick model is engine work.")
    L.append("- Bystander/returning players are never re-wounded while inside the medical pipeline; casualties "
             "are only drawn from players currently at the line.")
    L.append("")
    return "\n".join(L)
