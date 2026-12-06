"""Recompute recorded XM6 results with the host's independent CSV parser."""
import csv
import json
import re
from pathlib import Path

ROOT = Path(__file__).parent / "evidence"
CASES = ("unsynced_DISP1", "vblank_DISP1", "vblank_DISP0")
RUNS = {"PCG512": (512, 128, 4), "PCG128": (128, 64, 4),
        "PCG1024": (1024, 32, 16), "PCGWRAP": (4096, 2, 4),
        "PCGOVER": (4096, 2, 16), "PCGESC": (512, 512, 4)}


def verify(name, size, count, tick):
    log = (ROOT / (name + ".LOG")).read_text(encoding="ascii")
    with (ROOT / (name + ".CSV")).open(newline="", encoding="ascii") as f:
        rows = list(csv.DictReader(f))
    assert "Restore mismatches (PCG/sprites/palette/video/Timer-D): 0" in log
    result = {}
    for case in CASES:
        metrics = {}
        for kind in ("baseline", "transfer"):
            group = [r for r in rows if r["case"] == case and r["kind"] == kind]
            assert [int(r["index"]) for r in group] == list(range(len(group)))
            assert all(int(r["bytes"]) == (0 if kind == "baseline" else size)
                       and int(r["tick_us"]) == tick for r in group)
            valid = [r for r in group if int(r["flags"]) == 0]
            metrics[kind] = {"count": len(group), "valid": len(valid),
                "raw_us": (sum(int(r["copy_ticks"]) * tick for r in valid) /
                           len(valid)) if valid else None,
                "wrap": sum(bool(int(r["flags"]) & 1) for r in group),
                "outside": sum(bool(int(r["flags"]) & 2) for r in group)}
            assert not any(int(r["flags"]) & 4 for r in group)
            if name != "PCGESC":
                assert len(group) == (32 if kind == "baseline" else count)
            if name in ("PCG512", "PCG128", "PCG1024"):
                assert len(valid) == len(group)
        transfer, baseline = metrics["transfer"], metrics["baseline"]
        if transfer["valid"] and baseline["valid"]:
            metrics["net_est_us"] = transfer["raw_us"] - baseline["raw_us"]
            printed = re.search(re.escape(case) + r":.*?copy_raw=([\d.]+) us, "
                                r"baseline=([\d.]+) us.*?net_est=([\d.]+) us",
                                log, re.S)
            assert printed, case
            expected = (transfer["raw_us"], baseline["raw_us"], metrics["net_est_us"])
            assert all(abs(float(a) - b) <= 0.00051 for a, b in zip(printed.groups(), expected))
        assert re.search(re.escape(case) + r":.*readback_bad=0", log)
        result[case] = metrics
    assert sum(m[k]["count"] for m in result.values()
               for k in ("baseline", "transfer")) == len(rows)
    if name in ("PCGWRAP", "PCGOVER", "PCGESC"):
        assert "ratios suppressed" in log and "Net ratios:" not in log
    if name == "PCGWRAP":
        assert all(m["transfer"]["wrap"] == count for m in result.values())
    if name == "PCGOVER":
        assert all(result[c]["transfer"]["outside"] == count for c in CASES[1:])
    if name == "PCGESC":
        assert "STOP: Interrupted by ESC." in log
        assert sum(m["transfer"]["count"] for m in result.values()) < count * 3
    return result


if __name__ == "__main__":
    print(json.dumps({name: verify(name, *args) for name, args in RUNS.items()}, indent=2))
