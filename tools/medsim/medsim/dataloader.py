"""JSON data loading. The engine reads content tables; nothing medical is hardcoded."""
import json
from pathlib import Path

DATA_FILES = [
    "physiology", "wounds", "conditions", "treatments",
    "surgeries", "revive_rules", "drugs", "engagements", "scenarios",
]


def load_config(data_dir: Path) -> dict:
    cfg = {}
    for name in DATA_FILES:
        path = Path(data_dir) / f"{name}.json"
        with open(path, "r", encoding="utf-8") as f:
            cfg[name] = json.load(f)
    return cfg
