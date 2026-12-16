#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Compare published Daily SDK-linked hosts; all scopes run serially per platform."""
import argparse
import hashlib
import html
import json
import math
import os
from pathlib import Path
import platform
import plistlib
import statistics
import subprocess
import sys
import tarfile
import uuid
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "test/perf"))
from gate import classify
from run_platform import ios_simulator
import transport

COVERAGE = {
    "macos": [("macos", True), ("macos", False), ("skity", True)],
    "ios": [("ios", True), ("ios", False), ("skity_coretext", True)],
    "android": [("android", True), ("android", False), ("skity", True)],
}
PHASES = ("setup", "layout", "draw", "cleanup", "total")


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def unpack(archive, destination):
    destination.mkdir(parents=True, exist_ok=False)
    with tarfile.open(archive) as package:
        members = package.getmembers()
        if any(
            Path(m.name).is_absolute()
            or ".." in Path(m.name).parts
            or not (m.isfile() or m.isdir())
            for m in members
        ):
            raise ValueError("unsafe Daily archive")
        package.extractall(destination)
    return destination


def verify_host(directory, sdk, target, manifest):
    data = json.loads((directory / "host.json").read_text())
    if (
        data.get("schema") != 1
        or data.get("platform") != target
        or data.get("source_sha") != manifest["source_sha"]
    ):
        raise ValueError("Daily host/source mismatch")
    for name, sha in data["files"].items():
        path = directory / name
        if (
            not path.resolve().is_relative_to(directory.resolve())
            or digest(path) != sha
        ):
            raise ValueError("Daily host checksum mismatch: " + name)
    description = json.loads((sdk / "sdk.json").read_text())
    if (
        description["source_sha"] != manifest["source_sha"]
        or description["platform"] != target
    ):
        raise ValueError("SDK archive does not match the Daily host")
    for record in data["sdk_records"]:
        if target == "android":
            with zipfile.ZipFile(sdk / "lynxtextra.aar") as aar:
                actual = hashlib.sha256(
                    aar.read("jni/" + data["arch"] + "/" + Path(record["path"]).name)
                ).hexdigest()
        elif target == "ios":
            xc = sdk / "LynxTextra.xcframework"
            info = plistlib.loads((xc / "Info.plist").read_bytes())
            entry = next(
                x
                for x in info["AvailableLibraries"]
                if x.get("SupportedPlatformVariant") == "simulator"
                and data["arch"] in x["SupportedArchitectures"]
            )
            actual = digest(
                xc / entry["LibraryIdentifier"] / "LynxTextra.framework/LynxTextra"
            )
        else:
            actual = digest(sdk / "lib/liblynxtextra.dylib")
        if actual != record["sha256"]:
            raise ValueError("Host was linked to different SDK bytes")
    return data


def validate(response, request, host):
    if not isinstance(response, dict) or response.get("error"):
        raise ValueError("native Daily benchmark failed: " + str(response))
    if (
        response.get("request_id") != request["request_id"]
        or response.get("revision") != host["source_sha"]
        or response.get("case") != request["case"]["id"]
        or response.get("cache_disabled") is not request["cache_disabled"]
    ):
        raise ValueError("stale/mismatched Daily response")
    identity = response["identity"]
    meta = host["metadata"]
    if identity.get("backend") != request["backend"] or any(
        identity.get(k) != meta[k]
        for k in ["benchmark", "dependencies", "fonts", "arch"]
    ):
        raise ValueError("Daily host environment/contract mismatch")
    output = response["output"]
    if any(
        not isinstance(output.get(k), str)
        or not output[k].isdigit()
        or len(output[k]) > 32
        for k in ["geometry", "pixels"]
    ):
        raise ValueError("invalid geometry/pixel signature")
    batches = response["batches"]
    if len(batches) != request["batches"]:
        raise ValueError("missing timing batches")
    for b in batches:
        if any(
            type(b.get(k)) not in (int, float) or not math.isfinite(b[k]) or b[k] <= 0
            for k in PHASES
        ):
            raise ValueError("invalid timing values")
        if not math.isclose(
            sum(b[k] for k in PHASES if k != "total"),
            b["total"],
            rel_tol=0.001,
            abs_tol=0.001,
        ):
            raise ValueError("phases do not span directly measured total")
    return response


def stage(hosts, cases, backend, disabled, rounds, directory, invoke):
    directory.mkdir(parents=True, exist_ok=False)
    records, issues, outputs = [], [], {}
    stream = None
    for trial in range(rounds):
        ordered = cases[trial % len(cases) :] + cases[: trial % len(cases)]
        versions = list(hosts)
        if trial % 2:
            versions.reverse()
        for version in versions:
            requests = [
                dict(
                    schema=1,
                    request_id=uuid.uuid4().hex,
                    revision=hosts[version]["source_sha"],
                    backend=backend,
                    case=c,
                    cache_disabled=disabled,
                    warmup=20,
                    batches=6,
                    iterations=100,
                )
                for c in ordered
            ]
            try:
                stream = invoke(version, requests)
                for request in requests:
                    response = validate(next(stream), request, hosts[version])
                    key = (version, request["case"]["id"])
                    if key in outputs and outputs[key] != response["output"]:
                        raise ValueError("unstable geometry/pixel output")
                    outputs[key] = response["output"]
                    record = dict(
                        round=trial, version=version, case=key[1], response=response
                    )
                    records.append(record)
                    with (directory / "samples.jsonl").open("a") as journal:
                        journal.write(json.dumps(record) + "\n")
            except (
                ValueError,
                TypeError,
                KeyError,
                OSError,
                TimeoutError,
                RuntimeError,
                StopIteration,
                subprocess.SubprocessError,
            ) as error:
                issues.append(dict(round=trial, version=version, reason=str(error)))
                # A protocol/correctness failure is not retried to obtain a pass.
                break
            finally:
                if stream is not None:
                    stream.close()
        if issues:
            break
        print(
            f'{backend} cache={"off" if disabled else "on"}: round {trial+1}/{rounds}',
            flush=True,
        )
    rows = []
    for case in cases:
        row = dict(case=case["id"], text=case["text"], status="invalid")
        values = {
            v: [r for r in records if r["case"] == case["id"] and r["version"] == v]
            for v in hosts
        }
        if all(len(v) == rounds for v in values.values()):
            metrics = {
                v: {
                    p: [
                        statistics.median(b[p] for b in r["response"]["batches"])
                        for r in rs
                    ]
                    for p in PHASES
                }
                for v, rs in values.items()
            }
            if "baseline" in hosts:
                row["output_equal"] = (
                    outputs["baseline", case["id"]] == outputs["candidate", case["id"]]
                )
                for p in PHASES:
                    row[p] = classify(
                        metrics["baseline"][p], metrics["candidate"][p], {}
                    )
                row["status"] = (
                    "output_changed"
                    if not row["output_equal"]
                    else "regression" if row["total"]["regression"] else "pass"
                )
            else:
                for p in PHASES:
                    row[p] = dict(
                        candidate_us=statistics.median(metrics["candidate"][p])
                    )
                row["status"] = "baseline"
        rows.append(row)
    report = dict(
        outputs={v: {c["id"]: outputs.get((v, c["id"])) for c in cases} for v in hosts},
        rounds=rounds,
        cases=rows,
        issues=issues,
        passed=not issues and all(r["status"] in ("pass", "baseline") for r in rows),
    )
    (directory / "report.json").write_text(
        json.dumps(report, ensure_ascii=False, indent=2)
    )
    return report


def compare(hosts, cases, backend, disabled, directory, invoke):
    result = stage(hosts, cases, backend, disabled, 8, directory / "initial", invoke)
    result["decision_stage"] = "initial"
    suspects = [r["case"] for r in result["cases"] if r["status"] == "regression"]
    if (
        suspects
        and not result["issues"]
        and all(r["status"] in ("pass", "regression") for r in result["cases"])
    ):
        initial = result
        result = stage(
            hosts, cases, backend, disabled, 16, directory / "confirmation", invoke
        )
        if result["outputs"] != initial["outputs"]:
            result["issues"].append(
                dict(reason="Geometry/pixels changed between timing stages")
            )
            result["passed"] = False
        result["initial_cases"] = initial["cases"]
        result.update(decision_stage="confirmation", initial_regressions=suspects)
    return dict(result, backend=backend, cache_disabled=disabled)


def is_mixed_marks_upgrade(previous, current):
    # Only the transition from the original 33 texts changes the reference.
    return len(previous) == 33 and current[:-2] == previous and [
        case["id"] for case in current[-2:]
    ] == ["Vai-Lao-Balinese-Han", "Runic-Tibetan-Sundanese-Han"]


def markdown(report):
    def text(value):
        return (
            html.escape(str(value))
            .replace("|", "/")
            .replace("`", "")
            .replace("\n", " ")
        )

    def metric(value):
        if not value:
            return "—"
        current = f"{value['candidate_us']:.2f}"
        return (
            current
            if "baseline_us" not in value
            else f"{value['baseline_us']:.2f} → {current} ({value['paired_percent']:+.2f}%)"
        )

    baseline = report.get("baseline") or "first Daily; no comparison"
    if report.get("previous_cpp_baseline"):
        baseline = "C API reference run; no comparison"
    if previous := report.get("previous_marks_baseline"):
        baseline = f"New mixed-mark reference; {previous} used the old texts and fonts"
    lines = [
        f"## Daily performance: {report['platform']}",
        f"Baseline: `{baseline}` · Current: `{report['candidate']}`",
        "",
        "CPU µs; total directly spans setup, layout, draw and cleanup. Clear/IPC are excluded.",
        "",
    ]
    if previous := report.get("previous_cpp_baseline"):
        lines += [f"Previous Daily `{previous}` used the C++ API benchmark.", ""]
    for scope in report.get("results", []):
        lines += [
            f"### {scope['backend']} / ShapeCache {'off' if scope['cache_disabled'] else 'on'}",
            f"{scope['rounds']} paired rounds; stage: {scope['decision_stage']}",
            "",
            "| Case / text preview | Layout | Draw | Cleanup | Total | Result |",
            "|---|---:|---:|---:|---:|---|",
        ]
        for row in scope["cases"]:
            lines.append(
                "| "
                + text(row["case"])
                + " / "
                + text(row["text"][:28])
                + " | "
                + " | ".join(
                    metric(row.get(p)) for p in ["layout", "draw", "cleanup", "total"]
                )
                + " | "
                + row["status"]
                + " |"
            )
        if scope["issues"]:
            lines += ["", text(json.dumps(scope["issues"], ensure_ascii=False))]
    if report.get("error"):
        lines += ["", text(report["error"])]
    return "\n".join(lines) + "\n"


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--platform", choices=COVERAGE, required=True)
    p.add_argument("--input", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    target = args.platform
    data = {}
    device = None
    owned = False
    installed = []
    adb = str(Path(os.environ.get("ANDROID_HOME", "")) / "platform-tools/adb")
    result = dict(
        platform=target, results=[], passed=False, candidate="unknown", baseline=None
    )
    try:
        for version in ["candidate", "baseline"]:
            folder = args.input / version
            if not folder.exists():
                continue
            manifest = json.loads((folder / "manifest.json").read_text())
            sdk = unpack(folder / ("sdk-" + target + ".tar.gz"), folder / "sdk")
            hostdir = unpack(
                folder / ("performance-" + target + ".tar.gz"), folder / "host"
            )
            host = verify_host(hostdir, sdk, target, manifest)
            host["directory"] = hostdir
            data[version] = host
            result[version] = host["source_sha"]
        candidate = data["candidate"]
        cases = json.loads((candidate["directory"] / "cases.json").read_text())["cases"]
        if "baseline" in data:
            old = data["baseline"]
            if old.get("textra_api") is None and candidate.get("textra_api") == "c":
                # The public API migration changed the measured call paths.
                result["previous_cpp_baseline"] = result["baseline"]
                result["baseline"] = None
                del data["baseline"]
            elif is_mixed_marks_upgrade(
                json.loads((old["directory"] / "cases.json").read_text())["cases"], cases
            ):
                result["previous_marks_baseline"] = result["baseline"]
                result["baseline"] = None
                del data["baseline"]
            elif (
                old["contract"] != candidate["contract"]
                or old["arch"] != candidate["arch"]
                or any(
                    old["metadata"][k] != candidate["metadata"][k]
                    for k in ["dependencies", "fonts"]
                )
            ):
                raise ValueError(
                    "Daily artifacts are not comparable: benchmark, architecture, renderer or fonts changed"
                )
        if target == "ios":
            device, owned = ios_simulator(None)
            subprocess.run(["xcrun", "simctl", "boot", device], capture_output=True)
            subprocess.run(
                ["xcrun", "simctl", "bootstatus", device, "-b"], check=True, timeout=300
            )
        elif target == "android":
            device = os.environ["ANDROID_SERIAL"]
        arch = (
            subprocess.check_output(
                [adb, "-s", device, "shell", "getprop", "ro.product.cpu.abi"], text=True
            ).strip()
            if target == "android"
            else platform.machine()
        )
        if candidate["arch"] != arch:
            raise ValueError("runner and Daily host architectures differ")
        result["environment"] = dict(
            architecture=arch,
            device=device or platform.node(),
            os=(
                subprocess.check_output(
                    [adb, "-s", device, "shell", "getprop", "ro.build.fingerprint"],
                    text=True,
                ).strip()
                if target == "android"
                else subprocess.check_output(["sw_vers"], text=True).strip()
            ),
        )
        if target == "ios":
            result["environment"]["simulators"] = json.loads(
                subprocess.check_output(
                    ["xcrun", "simctl", "list", "devices", "--json"], text=True
                )
            )
        states = {v: {} for v in data}
        for version, host in data.items():
            folder = host["directory"]
            package = host["package"]
            if target == "ios":
                with zipfile.ZipFile(folder / host["executable"]) as z:
                    if any(
                        Path(n).is_absolute() or ".." in Path(n).parts
                        for n in z.namelist()
                    ):
                        raise ValueError("Unsafe app archive")
                    z.extractall(folder / "installed")
                app = next((folder / "installed").glob("*.app"))
                (app / "perf_host").chmod(0o755)
                subprocess.run(
                    ["xcrun", "simctl", "install", device, str(app)], check=True
                )
                installed.append(package)
            elif target == "android":
                subprocess.run(
                    [
                        adb,
                        "-s",
                        device,
                        "install",
                        "--no-incremental",
                        "-r",
                        str(folder / host["executable"]),
                    ],
                    check=True,
                )
                installed.append(package)
            else:
                metadata = dict(host["metadata"], font_root=str(folder / "fonts"))
                (folder / "runtime.metadata.json").write_text(json.dumps(metadata))
                binary = folder / host["executable"]
                binary.chmod(0o755)

        def invoke(version, requests):
            host = data[version]
            folder = host["directory"]
            if target == "ios":
                stream = transport.ios_batch(
                    device, host["package"], requests, 90, states[version]
                )
            elif target == "android":
                stream = transport.android_batch(
                    adb, device, host["package"], requests, 90
                )
            else:
                # One serial SDK-linked process per version and round.
                from gate import JsonLinesAdapter

                adapter = JsonLinesAdapter(
                    [
                        str(folder / host["executable"]),
                        str(folder / "runtime.metadata.json"),
                    ],
                    args.output / (version + ".stderr"),
                )
                try:
                    for r in requests:
                        yield json.loads(adapter.invoke(r, 90).stdout)
                finally:
                    adapter.close()
                    adapter.stderr.close()
                return
            try:
                yield from stream
            finally:
                if target == "ios":
                    subprocess.run(
                        ["xcrun", "simctl", "terminate", device, host["package"]],
                        capture_output=True,
                        timeout=30,
                    )
                else:
                    subprocess.run(
                        [
                            adb,
                            "-s",
                            device,
                            "shell",
                            "am",
                            "force-stop",
                            host["package"],
                        ],
                        capture_output=True,
                        timeout=30,
                    )

        for backend, disabled in COVERAGE[target]:
            result["results"].append(
                compare(
                    data,
                    cases,
                    backend,
                    disabled,
                    args.output / (backend + ("-off" if disabled else "-on")),
                    invoke,
                )
            )
        result["passed"] = all(r["passed"] for r in result["results"])
    except (
        ValueError,
        TypeError,
        KeyError,
        OSError,
        RuntimeError,
        subprocess.SubprocessError,
    ) as error:
        result["error"] = str(error)
    finally:
        for package in installed:
            command = (
                ["xcrun", "simctl", "uninstall", device, package]
                if target == "ios"
                else [adb, "-s", device, "uninstall", package]
            )
            subprocess.run(command, capture_output=True, timeout=30)
        if owned:
            subprocess.run(
                ["xcrun", "simctl", "delete", device], capture_output=True, timeout=30
            )
        (args.output / "report.json").write_text(
            json.dumps(result, ensure_ascii=False, indent=2)
        )
        (args.output / "summary.md").write_text(markdown(result))
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
