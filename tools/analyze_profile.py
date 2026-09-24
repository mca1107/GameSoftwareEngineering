"""Summarize one console profiling session (stdin or explicitly captured JSONL files)."""
import argparse
import collections
import json
import math
import sys
from pathlib import Path


def stats(values):
    values = sorted(v for v in values if math.isfinite(v))
    if not values:
        return None
    return {
        "samples": len(values),
        "mean": sum(values) / len(values),
        "p95": values[max(0, math.ceil(len(values) * 0.95) - 1)],
        "max": values[-1],
    }


def summarize(paths):
    sessions = {path.stem.rsplit("-", 1)[0] for path in paths}
    if len(sessions) > 1:
        raise ValueError("Choose captures from one session only; frame IDs reset on each launch.")

    def lines():
        for path in paths:
            with path.open(encoding="utf-8") as stream:
                yield from stream
    return summarize_lines(lines())


def summarize_lines(lines):
    frames, gpu = {}, {}
    invalid_lines = 0
    for line in lines:
        try:
            record = json.loads(line)
            if record.get("schema_version") != 1:
                raise ValueError("Unsupported profiling schema")
            event, frame_id = record["event"], record["frame_id"]
            if event == "frame":
                frames[frame_id] = record
            elif event == "gpu_frame":
                gpu[frame_id] = record["gpu_elapsed_ms"]
        except (json.JSONDecodeError, KeyError, ValueError):
            invalid_lines += 1
    scopes = collections.defaultdict(float)
    scope_calls = collections.Counter()
    for frame in frames.values():
        for phase in ("render", "between_frames"):
            for name, value in frame[phase]["cpu_inclusive_ms"].items():
                scopes[f"{phase}.{name}"] += value
            for name, value in frame[phase]["scope_calls"].items():
                scope_calls[f"{phase}.{name}"] += value
    slowest = sorted(frames.values(), key=lambda f: f["display_cpu_ms"], reverse=True)[:20]
    return {
        "schema_version": 1,
        "frame_count": len(frames),
        "gpu_matched_frames": sum(frame_id in gpu for frame_id in frames),
        "invalid_or_partial_lines": invalid_lines,
        "logger_dropped_records_total": max(
            (f["logger_dropped_records_total"] for f in frames.values()), default=0
        ),
        "display_cpu_ms": stats(f["display_cpu_ms"] for f in frames.values()),
        "frame_interval_ms": stats(
            f["frame_interval_ms"] for f in frames.values() if f["frame_interval_ms"] > 0
        ),
        "draw_calls": stats(f["render"]["counters"]["draw_calls"] for f in frames.values()),
        "gpu_elapsed_ms": stats(gpu[i] for i in frames if i in gpu),
        "inclusive_cpu_hotspots": [
            {"scope": name, "total_ms": total, "calls": scope_calls[name]}
            for name, total in sorted(scopes.items(), key=lambda item: item[1], reverse=True)
        ],
        "slowest_display_frames": [
            {
                "frame_id": f["frame_id"],
                "screen": f["screen"],
                "chapter": f["chapter"],
                "display_cpu_ms": f["display_cpu_ms"],
                "gpu_elapsed_ms": gpu.get(f["frame_id"]),
                "draw_calls": f["render"]["counters"]["draw_calls"],
            }
            for f in slowest
        ],
        "interpretation": (
            "CPU scopes are inclusive and overlap. Do not sum them into total frame time. "
            "Display CPU includes present/wait; between_frames includes update/input/loading. "
            "Missing GPU results are unavailable, not zero."
        ),
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("paths", type=Path, nargs="*")
    args = parser.parse_args()
    result = summarize(args.paths) if args.paths else summarize_lines(sys.stdin)
    print(json.dumps(result, ensure_ascii=False, indent=2, allow_nan=False))
