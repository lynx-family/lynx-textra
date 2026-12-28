# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
"""Compare two iOS simulator builds and TextKit 1 in fresh processes."""

import argparse
import json
import random
import subprocess
from pathlib import Path
from statistics import median

CASES = Path(__file__).resolve().parents[1] / "cases.json"
METRICS = ("warmup", "init", "setup", "layout", "draw", "first_layout", "total")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--device", default="booted")
    parser.add_argument("--cold", action="store_true")
    parser.add_argument("--rounds", type=int, default=5)
    args = parser.parse_args()
    if args.rounds < 1:
        parser.error("--rounds must be positive")
    cases = json.loads(CASES.read_text())["cases"]
    order = list(range(len(cases)))
    engines = [("main", args.baseline, 0), ("textkit", args.baseline, 1),
               ("candidate", args.candidate, 0)]
    rng = random.Random(381)
    samples = {}
    signatures = {}
    for i in range(args.rounds):
        rng.shuffle(order)
        for index in order:
            offset = (index + i) % len(engines)
            for engine, binary, mode in engines[offset:] + engines[:offset]:
                command = ["xcrun", "simctl", "spawn", args.device,
                           str(binary.resolve()), str(CASES), str(index),
                           str(mode + 2 * args.cold)]
                fields = subprocess.check_output(command, text=True, timeout=60).split()
                case = cases[index]["id"]
                if len(fields) != 11 or fields[1] != case:
                    raise ValueError(fields)
                if not mode and signatures.setdefault(case, fields[8:]) != fields[8:]:
                    raise ValueError(f"Geometry or pixels changed for {case}")
                values = list(map(float, fields[:1] + fields[2:8]))
                samples.setdefault((case, engine), []).append(values)
                print(engine, *fields, flush=True)
    print("case engine", *METRICS, "(microseconds)")
    for key, rows in sorted(samples.items()):
        print(*key, *(round(median(column), 2) for column in zip(*rows)))


if __name__ == "__main__":
    main()
