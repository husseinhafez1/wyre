#!/usr/bin/env python3
"""Compile the shaders in res/shaders/ by driving CMake's `shaders` target.

Output .spv files are written next to the sources (e.g. triangle.vert -> triangle.vert.spv).

Usage:
    python compile_shaders.py              # compile changed shaders
    python compile_shaders.py --force      # delete existing .spv files and recompile all
    python compile_shaders.py --build-dir out --generator Ninja
"""

import argparse
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SHADER_DIR = ROOT / "res" / "shaders"


def run(cmd):
    print("$", " ".join(str(c) for c in cmd), flush=True)
    return subprocess.run(cmd, cwd=ROOT).returncode


def main() -> int:
    parser = argparse.ArgumentParser(description="Compile GLSL shaders via CMake.")
    parser.add_argument("--build-dir", default="build", help="CMake build directory (default: build)")
    parser.add_argument("--generator", default=None, help="CMake generator, e.g. Ninja (only used when configuring)")
    parser.add_argument("--config", default="Debug", help="Config for multi-config generators (default: Debug)")
    parser.add_argument("--force", action="store_true", help="delete existing .spv files first to force a full recompile")
    args = parser.parse_args()

    if shutil.which("cmake") is None:
        print("error: cmake not found in PATH", file=sys.stderr)
        return 1

    if not SHADER_DIR.is_dir():
        print(f"error: shader directory not found: {SHADER_DIR}", file=sys.stderr)
        return 1

    build_dir = (ROOT / args.build_dir).resolve()

    if args.force:
        for spv in SHADER_DIR.glob("*.spv"):
            print(f"removing {spv.relative_to(ROOT)}")
            spv.unlink()

    # Configure if this build directory hasn't been configured yet.
    if not (build_dir / "CMakeCache.txt").exists():
        configure = ["cmake", "-S", ROOT, "-B", build_dir, "-DCMAKE_BUILD_TYPE=" + args.config]
        if args.generator:
            configure += ["-G", args.generator]
        if run(configure) != 0:
            print("error: CMake configure failed", file=sys.stderr)
            return 1

    # Build only the shaders target (does not build the whole project).
    build = ["cmake", "--build", build_dir, "--target", "shaders", "--config", args.config]
    if run(build) != 0:
        print("error: shader compilation failed", file=sys.stderr)
        return 1

    spv_files = sorted(SHADER_DIR.glob("*.spv"))
    if not spv_files:
        print("warning: no .spv files were produced", file=sys.stderr)
        return 1

    print("\nCompiled shaders:")
    for spv in spv_files:
        print(f"  {spv.relative_to(ROOT)}  ({spv.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())