#!/usr/bin/env python3
"""Compile the Slang shaders in res/shaders/ to one SPIR-V module each.

Every [shader("stage")] entry point in a .slang file is compiled into
<name>.spv next to the source, with all entry points in the same module.
For example:

    res/shaders/triangle.slang -> res/shaders/triangle.spv
        (contains both vertMain and fragMain)

Usage:
    python compile_shaders.py
    python compile_shaders.py --force
    python compile_shaders.py --slangc /path/to/slangc

slangc is looked up in $SLANGC, then PATH, then a few common install
locations. Pass --slangc if it lives somewhere else.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SHADER_DIR = ROOT / "res" / "shaders"

# [shader("vertex")] followed by optional attributes and a function signature.
# The entry point name is the identifier right before the parameter list.
ENTRY_RE = re.compile(
    r'\[\s*shader\s*\(\s*"([^"]+)"\s*\)\s*\]'
    r'(?:\s*\[[^\]]*\])*'
    r'\s*[^;{}()]*?\b([A-Za-z_]\w*)\s*\(',
    re.S,
)


def run(cmd):
    print("$", " ".join(str(c) for c in cmd), flush=True)
    return subprocess.run(cmd, cwd=ROOT).returncode


def find_slangc(explicit):
    candidates = []
    if explicit:
        candidates.append(Path(explicit).expanduser())

    env = os.environ.get("SLANGC")
    if env:
        candidates.append(Path(env).expanduser())

    which = shutil.which("slangc")
    if which:
        candidates.append(Path(which))

    candidates.extend([
        Path.home() / ".local" / "bin" / "slangc",
        Path("/opt/slang/bin/slangc"),
        Path("/usr/local/bin/slangc"),
        Path("/usr/bin/slangc"),
    ])

    for candidate in candidates:
        if candidate.is_file() and os.access(candidate, os.X_OK):
            return candidate.resolve()
    return None


def strip_comments(source):
    source = re.sub(r"/\*.*?\*/", "", source, flags=re.S)
    source = re.sub(r"//[^\n]*", "", source)
    return source


def parse_entries(source):
    entries = []
    seen = set()
    for match in ENTRY_RE.finditer(strip_comments(source)):
        stage = match.group(1).lower()
        entry = match.group(2)
        key = (stage, entry)
        if key not in seen:
            seen.add(key)
            entries.append(key)
    return entries


def main() -> int:
    parser = argparse.ArgumentParser(description="Compile Slang shaders to SPIR-V.")
    parser.add_argument("--slangc", default=None,
                        help="path to slangc (default: $SLANGC or PATH)")
    parser.add_argument("--force", action="store_true",
                        help="delete existing .spv files and recompile everything")
    args = parser.parse_args()

    slangc = find_slangc(args.slangc)

    if not SHADER_DIR.is_dir():
        print(f"error: shader directory not found: {SHADER_DIR}", file=sys.stderr)
        return 1

    shaders = sorted(SHADER_DIR.glob("*.slang"))
    if not shaders:
        print(f"error: no .slang files found in {SHADER_DIR}", file=sys.stderr)
        return 1

    pending = []
    for shader in shaders:
        entries = parse_entries(shader.read_text(encoding="utf-8"))
        if not entries:
            print(f"warning: no [shader(...)] entry points found in {shader.name}",
                  file=sys.stderr)
            continue

        out = shader.with_suffix(".spv")
        if not args.force and out.exists() and out.stat().st_mtime >= shader.stat().st_mtime:
            print(f"up to date: {out.relative_to(ROOT)}")
            continue

        pending.append((shader, entries, out))

    if pending and slangc is None:
        print(
            "error: slangc not found. Install the Slang SDK, put slangc on PATH, "
            "or pass --slangc /path/to/slangc (you can also set $SLANGC).",
            file=sys.stderr,
        )
        return 1

    if args.force and pending:
        for spv in SHADER_DIR.glob("*.spv"):
            print(f"removing {spv.relative_to(ROOT)}")
            spv.unlink()

    compiled = []
    for shader, entries, out in pending:
        cmd = [str(slangc), str(shader), "-target", "spirv"]
        for stage, entry in entries:
            cmd += ["-entry", entry, "-stage", stage]
        cmd += ["-o", str(out)]

        if run(cmd) != 0:
            print(f"error: failed to compile {shader.name}", file=sys.stderr)
            return 1
        if not out.exists():
            print(f"error: slangc did not produce {out.relative_to(ROOT)}",
                  file=sys.stderr)
            return 1
        compiled.append(out)

    if not compiled:
        if any(SHADER_DIR.glob("*.spv")):
            print("All shaders are up to date.")
        else:
            print("error: no .spv files were produced", file=sys.stderr)
            return 1
    else:
        print("\nCompiled shaders:")
        for out in compiled:
            print(f"  {out.relative_to(ROOT)}  ({out.stat().st_size} bytes)")

    return 0


if __name__ == "__main__":
    sys.exit(main())
