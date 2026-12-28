#!/usr/bin/env python3
"""Static APK inventory for developer diagnostics; never executes inspected code."""
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

EXPECTED_SHA = "484c11d66e236a62b2e88e9c6013bd4eaa50dcf1793ad62594aad9bfadab3b9f"


def sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def run(*args):
    p = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                       check=False, timeout=30, text=True, errors="replace")
    return p.returncode, p.stdout


def elf_info(path, archive_name):
    with path.open("rb") as stream:
        if stream.read(4) != b"\x7fELF":
            return None
    rc, output = run("readelf", "-W", "-h", "-n", "-d", str(path))
    def match(pattern):
        m = re.search(pattern, output, re.MULTILINE)
        return m.group(1).strip() if m else None
    sym_rc, symbols = run("nm", "-D", "--defined-only", str(path))
    exported = [line.split()[-1] for line in symbols.splitlines() if line.split()]
    interesting = [s for s in exported if re.search(
        r"FEXCore|FexGuest|shadps4|bachata|vortek|vk_icd|JNI_OnLoad|Java_|SDL_", s, re.I)]
    return {
        "entry": archive_name,
        "bytes": path.stat().st_size,
        "sha256": sha(path),
        "machine": match(r"^\s*Machine:\s*(.+)$"),
        "type": match(r"^\s*Type:\s*(.+)$"),
        "build_id": match(r"Build ID:\s*([0-9a-f]+)"),
        "needed": sorted(set(re.findall(r"\(NEEDED\).*\[([^\]]+)\]", output))),
        "readelf_exit_code": rc,
        "dynamic_symbols": len(exported) if sym_rc == 0 else None,
        "selected_public_symbols": interesting[:100],
    }


def extract(archive, entry, destination):
    # Use a controlled temp filename, never archive-controlled extraction paths.
    with archive.open(entry) as input_stream, destination.open("wb") as output_stream:
        shutil.copyfileobj(input_stream, output_stream)


def entries(archive):
    return [{"name": i.filename, "bytes": i.file_size, "compressed_bytes": i.compress_size}
            for i in archive.infolist() if not i.is_dir()]


def inspect(apk, out):
    out.mkdir(parents=True, exist_ok=True)
    digest = sha(apk)
    if digest != EXPECTED_SHA:
        raise SystemExit("APK hash does not match pinned official release")
    report = {"apk_sha256": digest, "apk_bytes": apk.stat().st_size,
              "native_elfs": [], "runtime_archives": [], "dex_files": []}
    with zipfile.ZipFile(apk) as z, tempfile.TemporaryDirectory(prefix="bachata-inspect-") as tmp:
        temp = Path(tmp)
        report["apk_entries"] = entries(z)
        report["dex_files"] = [e for e in report["apk_entries"]
                               if re.fullmatch(r"classes(?:\d+)?\.dex", e["name"])]
        for info in z.infolist():
            name = info.filename
            if info.is_dir():
                continue
            if name.startswith("lib/") and name.endswith(".so"):
                local = temp / "elf"
                extract(z, info, local)
                result = elf_info(local, name)
                if result:
                    report["native_elfs"].append(result)
            elif name.startswith("assets/") and name.endswith(".zip") and "runtime" in name.lower():
                local_zip = temp / "runtime.zip"
                extract(z, info, local_zip)
                try:
                    with zipfile.ZipFile(local_zip) as rt:
                        nested = {"entry": name, "sha256": sha(local_zip), "entries": entries(rt)}
                        report["runtime_archives"].append(nested)
                        for ri in rt.infolist():
                            if ri.is_dir() or not ri.file_size:
                                continue
                            # Magic test avoids assuming the native core uses a .so suffix.
                            with rt.open(ri) as stream:
                                magic = stream.read(4)
                            if magic != b"\x7fELF":
                                continue
                            local_elf = temp / "nested-elf"
                            extract(rt, ri, local_elf)
                            result = elf_info(local_elf, name + "!/" + ri.filename)
                            if result:
                                report["native_elfs"].append(result)
                except zipfile.BadZipFile:
                    report.setdefault("warnings", []).append("Not a standard ZIP: " + name)
    (out / "inventory.json").write_text(json.dumps(report, indent=2) + "\n")
    candidate = [e for e in report["native_elfs"]
                 if re.search(r"shadps4|fexcore|kyty|vortek|bachata", e["entry"], re.I)]
    lines = [
        "# Official Bachata v0.2.8 — APK static analysis",
        "",
        f"- SHA-256 verified: {digest}",
        f"- APK size: {report['apk_bytes']:,} bytes",
        f"- DEX files: {len(report['dex_files'])}",
        f"- Runtime archives: {len(report['runtime_archives'])}",
        f"- ELF binaries inspected: {len(report['native_elfs'])}",
        "",
        "## Core/runtime candidates",
        "",
        "| Archive entry | Architecture | Size (bytes) | Build ID |",
        "|---|---|---:|---|",
    ]
    for e in candidate[:100]:
        lines.append(f"| {e['entry']} | {e['machine']} | {e['bytes']:,} | {e['build_id'] or 'not present'} |")
    lines.extend(["", "This is static evidence, not a running emulator or recovered original C++ source."])
    (out / "summary.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))


def summarize_dex(directory, out):
    out.mkdir(parents=True, exist_ok=True)
    # Record application class paths, not decompiled code, resource contents or secrets.
    if directory.is_dir():
        files = sorted(p.relative_to(directory).as_posix() for p in directory.rglob("*.java"))
    else:
        files = []
    app = [name for name in files if re.match(r"(?:com|org)/bachatas4/", name, re.I)]
    (out / "app-class-paths.txt").write_text("\n".join(app) + ("\n" if app else ""))
    tags = {key: sum(key.lower() in name.lower() for name in app)
            for key in ["runtime", "vulkan", "driver", "session", "library", "settings", "diagnostic",
                        "Fex", "Kyty", "Frame", "Patch"]}
    rc_path = out / "jadx-exit-code.txt"
    status = rc_path.read_text().strip() if rc_path.exists() else "unknown"
    lines = ["## DEX analysis", "", f"- JADX exit status: {status}",
             f"- Decompiled Java/Kotlin-derived files: {len(files):,}",
             f"- Bachata package class files: {len(app):,}", "",
             "Application package path counts (names only):"]
    lines += [f"- {key}: {count}" for key, count in tags.items()]
    lines += ["", "Obfuscated code and native ARM64 binaries cannot be reconstructed into exact original source."]
    (out / "dex-summary.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "--summarize-dex":
        summarize_dex(Path(sys.argv[2]), Path(sys.argv[3]))
    elif len(sys.argv) == 3:
        inspect(Path(sys.argv[1]), Path(sys.argv[2]))
    else:
        raise SystemExit("usage: inspect_apk.py APK OUTPUT_DIR | --summarize-dex SOURCE_DIR OUTPUT_DIR")
