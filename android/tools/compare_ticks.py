#!/usr/bin/env python3
"""Compare two on-device tick captures from the same route.

    python3 android/tools/compare_ticks.py original30.zip native60.zip

Either input can also be a raw ticks.csv. From the same save, walk straight
at full stick for a few seconds, release quickly, and wait before repeating.
Compare like-for-like runs. These summaries do not align arbitrary routes.
"""
import argparse
import csv
import io
import math
import statistics
import zipfile
from collections import namedtuple
from pathlib import Path

Tick = namedtuple("Tick", "hz tick elapsed_us work_us field cinematic event actor "
                           "x y z yaw inertia buttons lx ly")
LIMIT = 8 * 1024 * 1024
CAP = 36_000


def read_ticks(path, hz):
    if path.stat().st_size > LIMIT + 65536:
        raise ValueError("oversized tick capture")
    if zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as archive:
            entries = [e for e in archive.infolist() if e.filename == "ticks.csv"]
            if len(entries) != 1 or entries[0].file_size > LIMIT:
                raise ValueError("expected one ticks.csv in the archive")
            with archive.open(entries[0]) as stream:
                data = stream.read(LIMIT + 1)
    else:
        with path.open("rb") as stream:
            data = stream.read(LIMIT + 1)
    if len(data) > LIMIT or not data.endswith(b"\n"):
        raise ValueError("oversized or incomplete ticks.csv")
    reader = csv.reader(io.StringIO(data.decode("ascii")), strict=True)
    if tuple(next(reader, ())) != Tick._fields:
        raise ValueError("unexpected ticks.csv header")
    rows = []
    for row in reader:
        if len(row) != len(Tick._fields) or len(rows) >= CAP:
            raise ValueError("unexpected tick count or row size")
        t = Tick(*[float(s) if i in (8, 9, 10, 11, 12, 14, 15) else int(s)
                   for i, s in enumerate(row)])
        if t.hz != hz:
            raise ValueError(f"{path.name} must be a {hz} Hz capture")
        if (not all(math.isfinite(v) and abs(v) < 1e39 for v in t) or
                min(t.tick, t.actor, t.elapsed_us, t.work_us, t.buttons) < 0 or
                any(f not in (0, 1) for f in (t.field, t.cinematic, t.event)) or
                (rows and (t.tick != rows[-1].tick + 1 or t.elapsed_us < rows[-1].elapsed_us))):
            raise ValueError(f"invalid sequence or values on line {reader.line_num}")
        rows.append(t)
    if not rows:
        raise ValueError("empty tick capture")
    return rows


def distance(a, b):
    return math.hypot(b.x - a.x, b.z - a.z)


def field_runs(rows):
    # Never measure movement across a change of scene, leader or missing pose.
    run = []
    for row in rows:
        eligible = row.field and not (row.cinematic or row.event) and row.actor
        if run and (not eligible or row.actor != run[-1].actor):
            yield run
            run = []
        if eligible:
            run.append(row)
    if run:
        yield run


def release_steps(run, i, horizon):
    """Count ticks from the last strong input to the first neutral sample."""
    # Physical sticks can report intermediate positions on their way back,
    # particularly at 60 Hz. Start measuring at neutral in both modes.
    def magnitude(p):
        return math.hypot(p.lx, p.ly)

    if (not i or i + horizon >= len(run) or run[i].inertia < .05 or
            magnitude(run[i]) > .2 or magnitude(run[i - 1]) <= .2):
        return 0
    if any(p.buttons or magnitude(p) > .2 for p in run[i:i + horizon + 1]):
        return 0

    # Require a steady push for 200 game ms followed by a return within
    # 100 game ms. Reject turns, isolated spikes and reversals on release.
    first = i - 1
    while first >= max(0, i - horizon) and magnitude(run[first]) < .65:
        first -= 1
    start = first + 1 - 2 * horizon
    if first < i - horizon or start < 0:
        return 0
    anchor = run[first]
    strength = magnitude(anchor)
    previous = strength
    for j in range(start, i):
        p = run[j]
        m = magnitude(p)
        if p.buttons or (j <= first and m < .65) or (j > first and m > previous + .02):
            return 0
        if p.lx * anchor.lx + p.ly * anchor.ly < .9 * m * strength:
            return 0
        previous = m
    return i - first


def metrics(rows):
    hz = rows[0].hz
    intervals, work, speed, decays, drift = [], [], [], [], []
    release_lengths, normalized = [], []
    horizon = hz // 10  # 3 or 6 updates, 100 ms of nominal game time
    for run in field_runs(rows):
        held = 0
        for i, t in enumerate(run):
            stick = math.hypot(t.lx, t.ly)
            held = held + 1 if stick >= .9 and not t.buttons else 0
            if not i:
                continue
            prev = run[i - 1]
            intervals.append((t.elapsed_us - prev.elapsed_us) / 1000)
            if t.work_us:
                work.append(t.work_us / 1000)
            # A pre-update position reflects the preceding stick sample.
            if held > hz // 2:
                speed.append(distance(prev, t) * hz)
            steps = release_steps(run, i, horizon)
            if steps:
                end = run[i + horizon]
                release_lengths.append(steps)
                decays.append(end.inertia / t.inertia)
                drift.append(distance(t, end))
                # A gradual return can already have slowed the character.
                normalized.append(drift[-1] / t.inertia)
    if not intervals or sum(intervals) <= 0:
        raise ValueError(f"{hz} Hz capture has no consecutive active field samples")

    def med(values):
        return statistics.median(values) if values else None

    def p95(values):
        return sorted(values)[math.ceil(.95 * len(values)) - 1] if values else None

    return {
        "Total ticks": len(rows),
        "Active field intervals": len(intervals),
        "Field time (s)": sum(intervals) / 1000,
        "Mean updates/s": 1000 * len(intervals) / sum(intervals),
        "Tick spacing p95 (ms)": p95(intervals),
        "Intervals > 1.5 periods (%)": 100 * sum(v > 1500 / hz for v in intervals) / len(intervals),
        "Work median (ms)": med(work),
        "Work p95 (ms)": p95(work),
        "Full-stick samples": len(speed),
        "Median XZ speed (units/game s)": med(speed),
        "Clean stick releases": len(decays),
        "One-tick returns": release_lengths.count(1),
        "Multi-tick returns": len(decays) - release_lengths.count(1),
        "Median inertia left after 100 game ms (%)": 100 * med(decays) if decays else None,
        "Median XZ drift after 100 game ms (units)": med(drift),
        "Median XZ drift / initial inertia": med(normalized),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("original30", type=Path)
    parser.add_argument("native60", type=Path)
    args = parser.parse_args()
    try:
        a = metrics(read_ticks(args.original30, 30))
        b = metrics(read_ticks(args.native60, 60))
    except (ValueError, OSError, OverflowError, RuntimeError, csv.Error, zipfile.BadZipFile) as error:
        parser.error(str(error))

    def fmt(v):
        return "n/a" if v is None else str(v) if isinstance(v, int) else f"{v:.3f}"

    print(f"{'Field gameplay':<45}{'Original 30':>14}{'Native 60':>14}")
    for key in a:
        print(f"{key:<45}{fmt(a[key]):>14}{fmt(b[key]):>14}")
    if CAP in (a["Total ticks"], b["Total ticks"]):
        print("Capture limit reached. Only the first 36,000 ticks were recorded.")
    print("Work is wall time between leaving and re-entering swap, including internal waits.")
    print("Pauses can skew cadence. Game time assumes nominal Hz. Compare matching routes.")
    print("Full stick requires 0.5 s held. Stops require 200 game ms at >=0.65, then <=0.2 within 100 game ms.")
    print("Stop measurements start at neutral. Compare drift per initial inertia when return speeds differ.")


if __name__ == "__main__":
    main()
