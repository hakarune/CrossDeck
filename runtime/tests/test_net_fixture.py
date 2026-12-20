#!/usr/bin/env python3
"""Build netcheck and run it in deck-run against the DECK_NET_ROOT fixture."""
import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import run_app_tests  # noqa: E402


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--runner", required=True)
    parser.add_argument("--runtime-dir", required=True)
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--riscv-gcc", default=None)
    args = parser.parse_args()
    gcc = run_app_tests.find_riscv_gcc(args.riscv_gcc)
    if not gcc:
        print("SKIP: riscv32-esp-elf-gcc not found")
        return 0
    objcopy = gcc.replace("riscv32-esp-elf-gcc", "riscv32-esp-elf-objcopy")
    runtime = Path(args.runtime_dir)
    out_dir = Path(args.build_dir) / "netcheck"
    out_dir.mkdir(parents=True, exist_ok=True)
    source = runtime / "tests" / "fixtures" / "netcheck" / "app.c"
    elf = out_dir / "app.elf"
    binary = out_dir / "app.bin"
    cmd = [gcc, "-march=rv32im", "-mabi=ilp32", "-Os", "-ffreestanding", "-nostdlib",
           "-ffunction-sections", "-fdata-sections", "-fno-builtin", "-Wall", "-Wextra",
           "-I", str(runtime / "sdk"), "-T", str(runtime / "sdk" / "app.ld"),
           "-Wl,--gc-sections", "-Wl,--build-id=none", "-Wl,--no-warn-rwx-segments",
           str(runtime / "sdk" / "start.S"), str(source), "-o", str(elf)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0 or "warning:" in r.stderr:
        sys.stderr.write(r.stdout + r.stderr)
        return 1
    subprocess.run([objcopy, "-O", "binary", str(elf), str(binary)], check=True)
    with tempfile.TemporaryDirectory() as fs_root:
        env = dict(os.environ)
        env["DECK_SCREEN"] = "480x800"
        env["DECK_NET_ROOT"] = str(runtime / "tests" / "fixtures" / "netroot")
        env["DECK_FS_ROOT"] = fs_root
        result = subprocess.run([args.runner, str(binary)], input="", capture_output=True, text=True, env=env)
    if result.returncode != 0 or "exit 0" not in result.stdout:
        print("net fixture test failed")
        print(result.stdout)
        return 1
    print("net fixture test: passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
