"""Metrics collection per simulated round."""
from collections import Counter, defaultdict


class Metrics:
    def __init__(self, round_min, force_size, n_corpsmen):
        self.round_min = float(round_min)
        self.force_size = force_size
        self.n_corpsmen = n_corpsmen
        self.counters = defaultdict(float)
        self.casualties_by_class = Counter()
        self.permadeaths_by_cause = Counter()
        self.permadeaths_by_class = Counter()
        self.revives_by_class = Counter()
        self.supplies = Counter()
        self.strength_timeline = []          # (t, strength fraction)
        self.window_remaining_at_revive = []  # rear revives only
        self.rear_waits = []                  # queue wait before doctor service/triage
        self.in_pipeline = Counter()          # by state, at round end
        self.min_blood_ever = float("inf")

    def bump(self, key, n=1):
        self.counters[key] += n

    def note_blood(self, blood):
        if blood < self.min_blood_ever:
            self.min_blood_ever = blood

    def sample_strength(self, t, fighting):
        self.strength_timeline.append((t, fighting / self.force_size))

    def summary(self, doctors, window_min):
        round_h = self.round_min / 60.0
        tl = [s for _, s in self.strength_timeline]
        causes = dict(self.permadeaths_by_cause)
        permadeaths = sum(causes.values())
        casualties = sum(self.casualties_by_class.values())
        waits = self.rear_waits
        return {
            "window_min": window_min,
            "doctors": doctors,
            "casualties": casualties,
            "casualties_by_class": dict(self.casualties_by_class),
            "permadeaths_by_class": dict(self.permadeaths_by_class),
            "revives_by_class": dict(self.revives_by_class),
            "arrests": self.counters["arrests"],
            "revives_field": self.counters["revives_field"],
            "revives_rear": self.counters["revives_rear"],
            "surgeries_done": self.counters["surgeries_done"],
            "processed": self.counters["processed"],
            "processed_per_hour": self.counters["processed"] / round_h,
            "permadeaths": permadeaths,
            "pd_rate": (permadeaths / casualties) if casualties else 0.0,
            "causes": causes,
            "avg_strength": sum(tl) / len(tl) if tl else float("nan"),
            "min_strength": min(tl) if tl else float("nan"),
            "end_strength": tl[-1] if tl else float("nan"),
            "doctor_util": self.counters["doctor_busy_min"] / (doctors * self.round_min),
            "corpsman_util": self.counters["corpsman_busy_min"] / (self.n_corpsmen * self.round_min),
            "doctor_busy_min": self.counters["doctor_busy_min"],
            "corpsman_busy_min": self.counters["corpsman_busy_min"],
            "od_events": self.counters["od_events"],
            "avg_rear_wait": sum(waits) / len(waits) if waits else 0.0,
            "avg_window_left_at_revive": (sum(self.window_remaining_at_revive) / len(self.window_remaining_at_revive)
                                         if self.window_remaining_at_revive else float("nan")),
            "in_pipeline_end": sum(self.in_pipeline.values()),
            "min_blood_ever": self.min_blood_ever,
        }
