#!/usr/bin/env python3
r"""Paired A/B of render options or binaries (macOS; standard library only).

python3 tools/render_ab.py --out build/ab-bloom-1440 --size 2560x1440 --scenarios glow \
    --config compute=metal:CROWENGINE_METAL_BLOOM=compute \
    --config raster=metal:CROWENGINE_METAL_BLOOM=raster
python3 tools/render_ab.py --out build/ab-shadow --size 3840x2160 --scenarios lights \
    --config before=vulkan@build/ab-bins/before/CrowEngineRenderBench --config after=vulkan

A config is NAME=BACKEND[@BINARY][:KEY=VALUE,...]; without @BINARY the --bench
binary runs. Every round runs every config once per scenario and rotates their
order. Before each run the machine must be on AC power with thermal state 0
(waits up to two minutes, then stops). CROWENGINE_* variables of the calling
shell are removed, so only the listed options differ between configs.

summary.md: median FPS per config and, against the first config, the median of
the per-round ratios with [min..max]. Short paired comparison: it chooses a
default between options measured on this machine; it is not a long-run or
cross-device acceptance.
"""
import argparse
import json
import os
from pathlib import Path
import re
import statistics
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]
# Same sprite counts as the render_suite quick cases.
COUNTS = {"static": 100000, "moving": 100000, "sparse": 100000, "ysort": 50000}


def machine_state():
    thermal = subprocess.run(["osascript", "-l", "JavaScript", "-e",
                              'ObjC.import("Foundation"); $.NSProcessInfo.processInfo.thermalState'],
                             text=True, capture_output=True).stdout.strip()
    power = subprocess.run(["pmset", "-g", "batt"], text=True, capture_output=True).stdout
    return thermal, "AC Power" in power and "discharging" not in power


def wait_nominal(limit=120.0):
    start = time.time()
    while True:
        thermal, ac = machine_state()
        if thermal == "0" and ac:
            return
        if time.time() - start > limit:
            raise SystemExit(f"machine not nominal: thermal={thermal} ac={ac}")
        time.sleep(5)


def parse_config(spec, bench):
    name, sep, rest = spec.partition("=")
    if not sep or not name or not rest:
        raise SystemExit(f"bad --config {spec!r}; expected NAME=BACKEND[@BINARY][:KEY=VALUE,...]")
    target, _, options = rest.partition(":")
    backend, _, binary = target.partition("@")
    if backend not in ("opengl", "metal", "vulkan"):
        raise SystemExit(f"bad backend in --config {spec!r}")
    env = dict(kv.split("=", 1) for kv in options.split(",") if kv)
    return name, backend, Path(binary).resolve() if binary else bench, env


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--bench", type=Path, default=ROOT / "build/mac-release/CrowEngineRenderBench")
    parser.add_argument("--size", default="1280x720")
    parser.add_argument("--scenarios", nargs="+", required=True)
    parser.add_argument("--config", action="append", required=True)
    parser.add_argument("--rounds", type=int, default=3)
    parser.add_argument("--frames", type=int, default=600)
    parser.add_argument("--count", type=int, help="override every scenario's sprite count")
    args = parser.parse_args()

    width, _, height = args.size.partition("x")
    configs = [parse_config(spec, args.bench.resolve()) for spec in args.config]
    names = [c[0] for c in configs]
    if len(configs) < 2 or len(set(names)) != len(names):
        raise SystemExit("need at least two configs with distinct names")
    for _, _, binary, _ in configs:
        if not binary.is_file():
            raise SystemExit(f"missing binary: {binary}")
    args.out.mkdir(parents=True, exist_ok=False)
    base_env = {k: v for k, v in os.environ.items() if not k.startswith("CROWENGINE_")}
    base_env["CROWENGINE_PIPELINE_CACHE_DIR"] = str(args.out / "pipeline-cache")
    (args.out / "plan.json").write_text(json.dumps({
        "size": args.size, "frames": args.frames, "rounds": args.rounds, "scenarios": args.scenarios,
        "configs": [{"name": n, "backend": b, "binary": str(p), "env": e} for n, b, p, e in configs]}, indent=2))

    rows = []
    for r in range(args.rounds):
        for scenario in args.scenarios:
            shift = r % len(configs)
            for name, backend, binary, env in configs[shift:] + configs[:shift]:
                wait_nominal()
                count = args.count or COUNTS.get(scenario, 10000)
                cmd = [str(binary), backend, "--only", scenario, "--count", str(count),
                       "--width", width, "--height", height, "--frames", str(args.frames),
                       "--warmup", "20", "--warmup-seconds", "0.2", "--frame-depth", "3",
                       "--instrumentation", "throughput"]
                result = subprocess.run(cmd, cwd=ROOT, env={**base_env, **env}, text=True,
                                        capture_output=True, timeout=300)
                (args.out / f"{scenario}-{name}-r{r}.log").write_text(result.stdout + "\nSTDERR\n" + result.stderr)
                match = re.search(r"^RESULT \S+ ([\d.]+) ([\d.]+) ([\d.]+)", result.stdout, re.M)
                if result.returncode != 0 or not match:
                    raise SystemExit(f"run failed: {scenario} {name} round {r} rc={result.returncode}\n"
                                     + result.stderr[-2000:])
                row = {"round": r, "scenario": scenario, "config": name,
                       "frame_avg_ms": float(match.group(1)), "fps": float(match.group(3)),
                       "thermal_after": machine_state()[0]}
                rows.append(row)
                print(json.dumps(row), flush=True)
                with (args.out / "runs.jsonl").open("a") as f:
                    f.write(json.dumps(row) + "\n")

    ref = names[0]
    lines = ["| scenario | " + " | ".join(names) + " | " + " | ".join(f"{n}/{ref}" for n in names[1:]) + " |",
             "|---|" + "---:|" * (2 * len(names) - 1)]
    for scenario in args.scenarios:
        fps = {(x["round"], x["config"]): x["fps"] for x in rows if x["scenario"] == scenario}
        medians = [statistics.median(v for (_, n), v in fps.items() if n == name) for name in names]
        ratios = []
        for name in names[1:]:
            rs = sorted(fps[(r, name)] / fps[(r, ref)] for r in range(args.rounds))
            ratios.append(f"{statistics.median(rs):.3f} [{rs[0]:.3f}..{rs[-1]:.3f}]")
        lines.append(f"| {scenario} | " + " | ".join(f"{m:.0f}" for m in medians) + " | " + " | ".join(ratios) + " |")
    (args.out / "summary.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
