#!/usr/bin/env python3
"""Build the sample apps with the RISC-V compiler and run them in deck-run."""

import argparse
import os
import subprocess
import sys
from pathlib import Path

CASES = {
    "hello": {"input": "c\n"},
    "dice": {"input": "c\nc\nb\n"},
    "lights": {"input": "t160,250;\nn\n>\nc\nb\n"},
    "selftest": {"input": ""},
}


# Every sample app is also built as a paged image (spec 1.6) and run twice: with
# room for all of its code, and with room for only the smallest number of pages.
PAGED_MEM = 32768
PAGED_CACHE = 8192


def find_riscv_gcc(explicit):
    if explicit and Path(explicit).exists():
        return explicit
    candidates = [shutil_which("riscv32-esp-elf-gcc")]
    home = Path(os.path.expanduser("~"))
    for base in (home, Path(os.environ.get("USERPROFILE", str(home)))):
        candidates.append(str(base / ".platformio/packages/toolchain-riscv32-esp/bin/riscv32-esp-elf-gcc"))
    for candidate in candidates:
        if candidate and Path(candidate).exists():
            return candidate
    return None


def shutil_which(name):
    import shutil
    return shutil.which(name)


def build_app(gcc, runtime_dir, build_dir, app, paged=False):
    objcopy = gcc.replace("riscv32-esp-elf-gcc", "riscv32-esp-elf-objcopy")
    out_dir = Path(build_dir) / (f"{app}-paged" if paged else app)
    out_dir.mkdir(parents=True, exist_ok=True)
    elf = out_dir / "app.elf"
    binary = out_dir / "app.bin"
    cmd = [
        gcc, "-march=rv32im", "-mabi=ilp32", "-Os", "-ffreestanding", "-nostdlib",
        "-ffunction-sections", "-fdata-sections", "-fno-builtin", "-Wall", "-Wextra",
        "-I", str(runtime_dir / "sdk"),
        "-T", str(runtime_dir / "sdk" / ("paged.ld" if paged else "app.ld")),
        *(["-DDECK_PAGED", "-Xlinker", f"--defsym=APP_MEM={PAGED_MEM}", "-Xlinker", f"--defsym=APP_CACHE={PAGED_CACHE}"]
          if paged else []),
        "-Wl,--gc-sections", "-Wl,--build-id=none", "-Wl,--no-warn-rwx-segments",
        str(runtime_dir / "sdk" / "start.S"),
        str(runtime_dir / "apps" / app / "app.c"),
        "-o", str(elf),
    ]
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        sys.stderr.write(result.stdout + result.stderr)
        raise SystemExit(f"build failed for {app}")
    if "warning:" in result.stderr:
        sys.stderr.write(result.stderr)
        raise SystemExit(f"warnings while building {app}")
    subprocess.run([objcopy, "-O", "binary", str(elf), str(binary)], check=True)
    return binary


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--runner", required=True)
    parser.add_argument("--runtime-dir", required=True)
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--expected-dir", required=True)
    parser.add_argument("--riscv-gcc", default=None)
    args = parser.parse_args()

    gcc = find_riscv_gcc(args.riscv_gcc)
    if not gcc:
        print("SKIP: riscv32-esp-elf-gcc not found")
        return 0

    runtime_dir = Path(args.runtime_dir)
    expected_dir = Path(args.expected_dir)
    failed = 0
    runs = [(app, case, paged, cap) for app, case in CASES.items()
            for paged, cap in ((False, None), (True, None), (True, PAGED_MEM + PAGED_CACHE))]
    for app, case, paged, cap in runs:
        binary = build_app(gcc, runtime_dir, args.build_dir, app, paged)
        env = dict(os.environ)
        if cap:
            env["DECK_MEM_CAP"] = str(cap)
        env.setdefault("DECK_SCREEN", "480x800")
        env.setdefault("DECK_RANDOM_SEED", "12648430")
        result = subprocess.run([args.runner, str(binary)], input=case["input"], capture_output=True,
                                text=True, env=env)
        expected_path = expected_dir / f"{app}.out"
        expected = expected_path.read_text(encoding="utf-8").replace("\r\n", "\n")
        actual = result.stdout.replace("\r\n", "\n")
        if actual != expected:
            print(f"{app}: output differs from {expected_path}")
            for i, (a, e) in enumerate(zip(actual.splitlines(), expected.splitlines())):
                if a != e:
                    print(f"  line {i + 1}: got  {a!r}")
                    print(f"  line {i + 1}: want {e!r}")
                    break
            if len(actual.splitlines()) != len(expected.splitlines()):
                print(f"  line counts: got {len(actual.splitlines())}, want {len(expected.splitlines())}")
            failed += 1
            continue
        if app == "selftest":
            if result.returncode != 0:
                print(f"{app}: selftest failed with exit code {result.returncode}")
                failed += 1
            continue
        # deck-run returns the app's exit code; it must match the printed exit line.
        exit_lines = [line for line in actual.splitlines() if line.startswith("exit ")]
        if not exit_lines or int(exit_lines[-1].split()[1]) != result.returncode:
            print(f"{app}: process exit code {result.returncode} does not match exit line")
            failed += 1
        if "fault" in actual or "load error" in actual:
            print(f"{app}: fault or load error in output")
            failed += 1
    if failed:
        print(f"sample app tests: {failed} failed")
        return 1
    print("sample app tests: passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
