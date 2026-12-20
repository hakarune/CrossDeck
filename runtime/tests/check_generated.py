#!/usr/bin/env python3
"""Check that the generated call bindings match calls.txt."""

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import gen_calls  # noqa: E402


def main():
    calls = gen_calls.parse_calls()
    expected = {
        gen_calls.SDK_OUT: gen_calls.generate_wrappers(calls),
        gen_calls.DISPATCH_OUT: gen_calls.generate_dispatch(calls),
        gen_calls.PACK_TEST_OUT: gen_calls.generate_pack_test(calls),
    }
    failed = False
    for path, text in expected.items():
        if not text.endswith("\n"):
            text += "\n"
        actual = path.read_text(encoding="utf-8") if path.exists() else ""
        if actual.replace("\r\n", "\n") != text:
            print(f"out of date: {path} (run runtime/gen_calls.py)")
            failed = True
    if failed:
        return 1
    print("generated call bindings are in sync")
    return 0


if __name__ == "__main__":
    sys.exit(main())
