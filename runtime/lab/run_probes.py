#!/usr/bin/env python3
"""Run the two genuine FEX guest-CPU probes on a native ARM64 Linux runner."""
import json
import os
import platform
import subprocess
import sys
import time
from pathlib import Path

MARKERS = {
    "fexcore-smoke": [
        "FEXCORE_SMOKE_OK revision=f2b679f6028ce1c38875233aecfcf5d3f8ebecec gpr=ok stack=ok fp=ok threads=ok tls=ok callback=ok invalidation=ok",
    ],
    "fexcore-guest-harness": [
        "FEXCORE_GUEST_ENGINE_OK revision=f2b679f6028ce1c38875233aecfcf5d3f8ebecec gpr=ok rflags=ok xmm=ok bridge=ok threads=ok tls=ok unaligned=ok invalidation=ok teardown=ok",
        "FEXCORE_GUEST_CPU_OK caller_mapping=ok thread_lifetime=ok invalidation=ok thread_isolation=ok overlap_rejected=ok nested_callback=ok",
        "HLE_VENEER_OK scalar=ok pointer=ok function_pointer=ok vector=ok stack=ok mapping=ok",
    ],
}


def run_one(directory, name, markers, timeout_seconds=45):
    start = time.monotonic()
    result = {"probe": name, "status": "failed", "exit_code": None, "output": ""}
    try:
        process = subprocess.run(
            [str((directory / name).resolve())],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            timeout=timeout_seconds, check=False,
            env={**os.environ, "GLIBC_TUNABLES": "glibc.pthread.rseq=0"},
        )
        result["exit_code"] = process.returncode
        result["output"] = process.stdout.decode("utf-8", errors="replace")[-65536:]
        lines = {line.strip() for line in result["output"].splitlines()}
        result["missing_markers"] = [marker for marker in markers if marker not in lines]
        if process.returncode == 0 and not result["missing_markers"]:
            result["status"] = "passed"
    except subprocess.TimeoutExpired as error:
        result["status"] = "timeout"
        result["output"] = (error.stdout or b"").decode("utf-8", errors="replace")[-65536:]
    except OSError as error:
        result["error"] = str(error)
    result["duration_ms"] = round((time.monotonic() - start) * 1000)
    print(f'{name}: {result["status"]} ({result["duration_ms"]} ms)')
    return result


def main(directory, report_path):
    architecture = platform.machine()
    page_size = os.sysconf("SC_PAGE_SIZE")
    report = {"schema_version": 1, "architecture": architecture, "page_size": page_size,
              "environment": "native-linux; not Android or game compatibility", "probes": []}
    if architecture not in ("aarch64", "arm64") or page_size != 4096:
        report["status"] = "blocked"
        report["reason"] = "requires native ARM64 with 4096-byte pages"
    else:
        report["probes"] = [run_one(directory, name, markers) for name, markers in MARKERS.items()]
        report["status"] = "passed" if all(p["status"] == "passed" for p in report["probes"]) else "failed"
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(report["status"])
    return 0 if report["status"] == "passed" else 1


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: run_probes.py PROBE_DIRECTORY REPORT_JSON")
    raise SystemExit(main(Path(sys.argv[1]), Path(sys.argv[2])))
