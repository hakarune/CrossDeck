#!/usr/bin/env python3
"""Generate the app call wrappers and the firmware call dispatch from calls.txt.

Outputs (relative to the repository runtime directory):
  sdk/deck_calls.h            app-side static inline wrappers, one ecall each
  firmware/deck_dispatch.inc  firmware/host-side unpacking into a Handler class
  tests/test_packing_generated.cpp  round-trip test of packing against unpacking

The packing rules are spec.md section 2.1. Run with no arguments to regenerate.
"""

from pathlib import Path
import random
import sys

HERE = Path(__file__).resolve().parent
CALLS_FILE = HERE / "calls.txt"
SDK_OUT = HERE / "sdk" / "deck_calls.h"
DISPATCH_OUT = HERE / "firmware" / "deck_dispatch.inc"
PACK_TEST_OUT = HERE / "tests" / "test_packing_generated.cpp"

SMALL_BITS = {"i16": 16, "u16": 16, "u8": 8}
INT_TYPES = {"i32", "u32", "i16", "u16", "u8"}
PTR_TYPES = {"buf", "out", "str"}
RETURN_TYPES = {"i32", "u32", "void", "noreturn"}


class Arg:
    def __init__(self, type_name, name):
        self.type = type_name
        self.name = name
        # Filled in by pack_layout: register index and bit offset.
        self.reg = 0
        self.offset = 0
        self.reg2 = None


class Call:
    def __init__(self, number, name, args, ret):
        self.number = number
        self.name = name
        self.args = args
        self.ret = ret


def parse_calls(path=CALLS_FILE):
    calls = []
    seen = set()
    for lineno, raw in enumerate(path.read_text().splitlines(), 1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        if "->" not in line:
            raise ValueError(f"{path}:{lineno}: missing '->'")
        left, ret = [part.strip() for part in line.split("->", 1)]
        if ret not in RETURN_TYPES:
            raise ValueError(f"{path}:{lineno}: bad return type {ret}")
        if "(" not in left or not left.endswith(")"):
            raise ValueError(f"{path}:{lineno}: bad declaration {left}")
        head, args_text = left.split("(", 1)
        args_text = args_text[:-1].strip()
        head_parts = head.split()
        if len(head_parts) != 2:
            raise ValueError(f"{path}:{lineno}: bad head {head}")
        number = int(head_parts[0])
        name = head_parts[1]
        if number in seen:
            raise ValueError(f"{path}:{lineno}: duplicate call number {number}")
        seen.add(number)
        args = []
        if args_text:
            for part in args_text.split(","):
                bits = part.strip().split()
                if len(bits) != 2:
                    raise ValueError(f"{path}:{lineno}: bad argument {part!r}")
                arg_type, arg_name = bits
                if arg_type not in INT_TYPES and arg_type not in PTR_TYPES:
                    raise ValueError(f"{path}:{lineno}: bad argument type {arg_type}")
                args.append(Arg(arg_type, arg_name))
        calls.append(Call(number, name, args, ret))
    if not calls:
        raise ValueError("no calls found")
    return sorted(calls, key=lambda c: c.number)


def pack_layout(call):
    """Assign each argument its register and bit offset; return register count."""
    reg_count = 0
    packing_open = False
    offset = 0
    for arg in call.args:
        if arg.type in SMALL_BITS:
            bits = SMALL_BITS[arg.type]
            if not packing_open or offset + bits > 32:
                reg_count += 1
                offset = 0
                packing_open = True
            arg.reg = reg_count - 1
            arg.offset = offset
            offset += bits
            if offset == 32:
                packing_open = False
        elif arg.type in PTR_TYPES:
            packing_open = False
            arg.reg = reg_count
            arg.reg2 = reg_count + 1
            reg_count += 2
        else:
            packing_open = False
            arg.reg = reg_count
            reg_count += 1
    if reg_count > 7:
        raise ValueError(f"call {call.name} needs {reg_count} registers, max is 7")
    return reg_count


def arg_c_params(arg, with_len=True):
    t = arg.type
    if t == "i32":
        return f"int32_t {arg.name}"
    if t == "u32":
        return f"uint32_t {arg.name}"
    if t == "i16":
        return f"int16_t {arg.name}"
    if t == "u16":
        return f"uint16_t {arg.name}"
    if t == "u8":
        return f"uint8_t {arg.name}"
    pointer = "const void*" if t == "buf" else ("void*" if t == "out" else "const char*")
    if with_len:
        return f"{pointer} {arg.name}, uint32_t {arg.name}_len"
    return f"{pointer} {arg.name}"


def arg_handler_params(arg):
    # The handler has validated guest memory only after it receives address and length.
    t = arg.type
    if t == "i32":
        return f"int32_t {arg.name}"
    if t == "u32":
        return f"uint32_t {arg.name}"
    if t == "i16":
        return f"int32_t {arg.name}"
    if t == "u16":
        return f"uint32_t {arg.name}"
    if t == "u8":
        return f"uint32_t {arg.name}"
    return f"uint32_t {arg.name}_addr, uint32_t {arg.name}_len"


def wrapper_call_arg_names(call):
    names = []
    for arg in call.args:
        if arg.type in PTR_TYPES:
            names.extend([arg.name, f"{arg.name}_len"])
        else:
            names.append(arg.name)
    return names


def pack_expression_for_arg(arg):
    """Return (reg, expression parts) as a list of C terms for each register."""
    t = arg.type
    if t == "i32":
        return [(arg.reg, f"((uint32_t)(int32_t){arg.name})")]
    if t == "u32":
        return [(arg.reg, f"((uint32_t){arg.name})")]
    if t == "i16":
        term = f"((uint32_t)(uint16_t)(int16_t){arg.name})"
        if arg.offset:
            term += f" << {arg.offset}"
        return [(arg.reg, term)]
    if t == "u16":
        term = f"((uint32_t)(uint16_t){arg.name})"
        if arg.offset:
            term += f" << {arg.offset}"
        return [(arg.reg, term)]
    if t == "u8":
        term = f"((uint32_t)(uint8_t){arg.name})"
        if arg.offset:
            term += f" << {arg.offset}"
        return [(arg.reg, term)]
    if t in PTR_TYPES:
        data = arg.name if t == "out" else f"DECK_IN({arg.name}, {arg.name}_len)"
        return [(arg.reg, f"((uint32_t)(uintptr_t){data})"), (arg.reg2, f"((uint32_t){arg.name}_len)")]
    raise ValueError(t)


def wrapper_registers(call, reg_count):
    parts = [[] for _ in range(reg_count)]
    for arg in call.args:
        for reg, expr in pack_expression_for_arg(arg):
            parts[reg].append(expr)
    return [" | ".join(p) for p in parts]


def generate_wrappers(calls):
    out = []
    out.append("/* Generated by runtime/gen_calls.py from runtime/calls.txt. Do not edit. */")
    out.append("#pragma once")
    out.append("#include <stddef.h>")
    out.append("#include <stdint.h>")
    out.append("")
    out.append("#ifdef DECK_HOST_TEST")
    out.append("extern uint32_t deck_host_ecall(uint32_t call_no, const uint32_t regs[7]);")
    out.append("#endif")
    out.append("")
    out.append("// A paged app's constants (spec 1.6) are not in its memory block, where calls")
    out.append("// read what they are passed: hand them a copy on the stack.")
    out.append("#ifdef DECK_PAGED")
    out.append("static inline const void* deck_copy_in(void* copy, const void* data, uint32_t len) {")
    out.append("  for (uint32_t i = 0; i < len; ++i) ((uint8_t*)copy)[i] = ((const uint8_t*)data)[i];")
    out.append("  return copy;")
    out.append("}")
    out.append("#define DECK_IN(data, len) \\")
    out.append("  ((uint32_t)(uintptr_t)(data) < 0x10000000u ? (const void*)(data) \\")
    out.append("                                             : deck_copy_in(__builtin_alloca(len), (data), (len)))")
    out.append("#else")
    out.append("#define DECK_IN(data, len) (data)")
    out.append("#endif")
    out.append("")
    for n in range(8):
        regs = ", ".join(f"uint32_t r{i}" for i in range(n))
        args = f"uint32_t call_no{', ' + regs if regs else ''}"
        out.append(f"static inline __attribute__((always_inline)) uint32_t deck_ecall{n}({args}) {{")
        out.append("#ifdef DECK_HOST_TEST")
        out.append("  uint32_t regs[7] = {0, 0, 0, 0, 0, 0, 0};")
        for i in range(n):
            out.append(f"  regs[{i}] = r{i};")
        out.append("  return deck_host_ecall(call_no, regs);")
        out.append("#else")
        for i in range(n):
            out.append(f'  register uint32_t a{i} __asm__("a{i}") = r{i};')
        out.append('  register uint32_t a7 __asm__("a7") = call_no;')
        clobbers = []
        for i in range(n):
            outputs = f'"+r"(a{i})' if i == 0 else None
            if i == 0:
                continue
            clobbers.append(f'"r"(a{i})')
        clobbers.append('"r"(a7)')
        if n == 0:
            out.append('  register uint32_t a0 __asm__("a0");')
            out.append('  __asm__ volatile("ecall" : "=r"(a0) : ' + ", ".join(clobbers) + ' : "memory");')
            out.append("  return a0;")
        else:
            out.append('  __asm__ volatile("ecall" : "+r"(a0) : ' + ", ".join(clobbers) + ' : "memory");')
            out.append("  return a0;")
        out.append("#endif")
        out.append("}")
        out.append("")

    for call in calls:
        reg_count = pack_layout(call)
        params = ", ".join(arg_c_params(arg) for arg in call.args) or "void"
        if call.ret == "noreturn":
            ret_type = "void"
            noreturn = ""
        elif call.ret == "void":
            ret_type = "void"
            noreturn = ""
        elif call.ret == "i32":
            ret_type = "int32_t"
            noreturn = ""
        else:
            ret_type = "uint32_t"
            noreturn = ""
        if call.ret == "noreturn":
            out.append("#ifdef DECK_HOST_TEST")
            out.append(f"static inline {ret_type} dsn_{call.name}({params}) {{")
            out.append("#else")
            out.append(f"static inline __attribute__((noreturn)) {ret_type} dsn_{call.name}({params}) {{")
            out.append("#endif")
        else:
            out.append(f"static inline{noreturn} {ret_type} dsn_{call.name}({params}) {{")
        exprs = wrapper_registers(call, reg_count)
        for i, expr in enumerate(exprs):
            out.append(f"  const uint32_t _r{i} = {expr};")
        call_args = ", ".join([str(call.number)] + [f"_r{i}" for i in range(reg_count)])
        if call.ret == "void":
            out.append(f"  (void)deck_ecall{reg_count}({call_args});")
        elif call.ret == "noreturn":
            out.append(f"  (void)deck_ecall{reg_count}({call_args});")
            out.append("#ifndef DECK_HOST_TEST")
            out.append("  __builtin_unreachable();")
            out.append("#endif")
        elif call.ret == "i32":
            out.append(f"  return (int32_t)deck_ecall{reg_count}({call_args});")
        else:
            out.append(f"  return (uint32_t)deck_ecall{reg_count}({call_args});")
        out.append("}")
        out.append("")
    return "\n".join(out)


def unpack_lines(arg):
    t = arg.type
    if t == "i32":
        return [f"      int32_t {arg.name} = (int32_t)regs[{arg.reg}];"]
    if t == "u32":
        return [f"      uint32_t {arg.name} = regs[{arg.reg}];"]
    if t == "i16":
        return [
            f"      int32_t {arg.name} = (int32_t)(int16_t)((regs[{arg.reg}] >> {arg.offset}) & 0xFFFFu);"
        ]
    if t == "u16":
        return [f"      uint32_t {arg.name} = (regs[{arg.reg}] >> {arg.offset}) & 0xFFFFu;"]
    if t == "u8":
        return [f"      uint32_t {arg.name} = (regs[{arg.reg}] >> {arg.offset}) & 0xFFu;"]
    return [
        f"      uint32_t {arg.name}_addr = regs[{arg.reg}];",
        f"      uint32_t {arg.name}_len = regs[{arg.reg2}];",
    ]


def handler_call_arg_names(arg):
    if arg.type in PTR_TYPES:
        return [f"{arg.name}_addr", f"{arg.name}_len"]
    return [arg.name]


def generate_dispatch(calls):
    out = []
    out.append("// Generated by runtime/gen_calls.py from runtime/calls.txt. Do not edit.")
    out.append("// Include after defining a Handler whose call_<name> methods take the unpacked")
    out.append("// arguments and return int32_t.")
    out.append("template <typename Handler>")
    out.append("static int32_t deck_dispatch_call(uint32_t call_no, const uint32_t* regs, Handler& handler) {")
    out.append("  switch (call_no) {")
    for call in calls:
        pack_layout(call)
        out.append(f"    case {call.number}: {{")
        for arg in call.args:
            out.extend(unpack_lines(arg))
        names = []
        for arg in call.args:
            names.extend(handler_call_arg_names(arg))
        out.append(f"      return handler.call_{call.name}({', '.join(names)});")
        out.append("    }")
    out.append("    default:")
    out.append("      return -1;")
    out.append("  }")
    out.append("}")
    out.append("")
    return "\n".join(out)


# ---------------------------------------------------------------------------
# Packing test generation


def c_literal_for(arg, rng):
    """Return (declaration lines, call argument names, expected value expression)."""
    name = arg.name
    if arg.type == "i32":
        v = rng.choice([-2147483648, -1, 0, 1, 2147483647, rng.randint(-2147483648, 2147483647)])
        return ([f"  int32_t {name} = {v};"], [name], f"(uint64_t)(uint32_t){name}")
    if arg.type == "u32":
        v = rng.choice([0, 1, 0xFFFFFFFF, 0x80000000, rng.randint(0, 0xFFFFFFFF)])
        return ([f"  uint32_t {name} = {v}u;"], [name], f"(uint64_t){name}")
    if arg.type == "i16":
        v = rng.choice([-32768, -1, 0, 1, 32767, rng.randint(-32768, 32767)])
        return ([f"  int16_t {name} = {v};"], [name], f"(uint64_t)(uint32_t){name}")
    if arg.type == "u16":
        v = rng.choice([0, 1, 0xFFFF, 0x8000, rng.randint(0, 0xFFFF)])
        return ([f"  uint16_t {name} = {v}u;"], [name], f"(uint64_t){name}")
    if arg.type == "u8":
        v = rng.choice([0, 1, 0xFF, 0x80, rng.randint(0, 0xFF)])
        return ([f"  uint8_t {name} = {v}u;"], [name], f"(uint64_t){name}")
    length = rng.randint(0, 32)
    # Keep the buffer address stable for the duration of the wrapper call.
    if arg.type == "buf":
        decls = [f"  uint8_t {name}_storage[64] = {{0}};", f"  const void* {name} = {name}_storage;",
                 f"  uint32_t {name}_len = {length}u;"]
        return (decls, [name, f"{name}_len"],
                [f"(uint64_t)(uint32_t)(uintptr_t){name}", f"(uint64_t){name}_len"])
    if arg.type == "out":
        decls = [f"  uint8_t {name}_storage[64] = {{0}};", f"  void* {name} = {name}_storage;",
                 f"  uint32_t {name}_len = {length}u;"]
        return (decls, [name, f"{name}_len"],
                [f"(uint64_t)(uint32_t)(uintptr_t){name}", f"(uint64_t){name}_len"])
    decls = [f'  const char* {name} = "text-for-{name}";', f"  uint32_t {name}_len = {length}u;"]
    return (decls, [name, f"{name}_len"],
            [f"(uint64_t)(uint32_t)(uintptr_t){name}", f"(uint64_t){name}_len"])


def generate_pack_test(calls):
    rng = random.Random(0xC0FFEE)
    out = []
    out.append("// Generated by runtime/gen_calls.py from runtime/calls.txt. Do not edit.")
    out.append("#define DECK_HOST_TEST 1")
    out.append("#include <cstdint>")
    out.append("#include <cstdio>")
    out.append("#include <cstddef>")
    out.append('#include "deck_calls.h"')
    out.append("")
    out.append("static uint32_t g_regs[7];")
    out.append("static uint32_t g_call_no = 0;")
    out.append("static uint32_t g_call_count = 0;")
    out.append("uint32_t deck_host_ecall(uint32_t call_no, const uint32_t regs[7]) {")
    out.append("  g_call_no = call_no;")
    out.append("  for (int i = 0; i < 7; ++i) g_regs[i] = regs[i];")
    out.append("  ++g_call_count;")
    out.append("  return 0;")
    out.append("}")
    out.append("")
    out.append("struct PackHandler {")
    out.append("  uint64_t vals[16];")
    out.append("  int count = 0;")
    out.append("  int32_t push(uint64_t value) {")
    out.append("    if (count < 16) vals[count] = value;")
    out.append("    ++count;")
    out.append("    return 0;")
    out.append("  }")
    for call in calls:
        params = ", ".join(arg_handler_params(arg) for arg in call.args) or "void"
        out.append(f"  int32_t call_{call.name}({params}) {{")
        for arg in call.args:
            for name in handler_call_arg_names(arg):
                out.append(f"    (void)push((uint64_t)(uint32_t){name});")
        out.append("    return 0;")
        out.append("  }")
    out.append("};")
    out.append("void deck_dispatch_call_test();")
    out.append('#include "deck_dispatch.inc"')
    out.append("")
    out.append("static int g_failures = 0;")
    out.append("")
    out.append("static void check_call(uint32_t no, PackHandler& h, const uint64_t* expected, int n) {")
    out.append("  if (g_call_no != no) {")
    out.append('    std::printf("call %u: wrong call number %u\\n", no, g_call_no);')
    out.append("    ++g_failures;")
    out.append("    return;")
    out.append("  }")
    out.append("  const uint32_t saved[7] = {g_regs[0], g_regs[1], g_regs[2], g_regs[3], g_regs[4], g_regs[5], g_regs[6]};")
    out.append("  (void)deck_dispatch_call(no, saved, h);")
    out.append("  if (h.count != n) {")
    out.append('    std::printf("call %u: unpacked %d args, expected %d\\n", no, h.count, n);')
    out.append("    ++g_failures;")
    out.append("    return;")
    out.append("  }")
    out.append("  for (int i = 0; i < n; ++i) {")
    out.append("    if (h.vals[i] != expected[i]) {")
    out.append('      std::printf("call %u: arg %d got %llu, expected %llu\\n", no, i,')
    out.append("                    (unsigned long long)h.vals[i], (unsigned long long)expected[i]);")
    out.append("      ++g_failures;")
    out.append("    }")
    out.append("  }")
    out.append("}")
    out.append("")
    for call in calls:
        out.append(f"static void test_{call.number}_{call.name}() {{")
        decl_lines = []
        call_args = []
        expected = []
        for arg in call.args:
            decls, names, exp = c_literal_for(arg, rng)
            decl_lines.extend(decls)
            call_args.extend(names)
            if isinstance(exp, list):
                expected.extend(exp)
            else:
                expected.append(exp)
        out.extend(decl_lines)
        out.append("  const uint32_t before = g_call_count;")
        out.append(f"  dsn_{call.name}({', '.join(call_args)});")
        out.append(f"  if (g_call_count != before + 1 || g_call_no != {call.number}) {{")
        out.append(f'    std::printf("call {call.number} {call.name}: wrapper did not ecall\\n");')
        out.append("    ++g_failures;")
        out.append("    return;")
        out.append("  }")
        if expected:
            out.append("  const uint64_t expected[] = {" + ", ".join(expected) + "};")
        else:
            out.append("  const uint64_t expected[1] = {0};")
        out.append(f"  PackHandler handler;")
        out.append(f"  check_call({call.number}, handler, expected, {len(expected)});")
        out.append("}")
        out.append("")
    out.append("int main() {")
    for call in calls:
        out.append(f"  test_{call.number}_{call.name}();")
    out.append("  if (g_failures != 0) {")
    out.append('    std::printf("packing tests: %d failures\\n", g_failures);')
    out.append("    return 1;")
    out.append("  }")
    out.append(f'  std::printf("packing tests: {len(calls)} calls passed\\n");')
    out.append("  return 0;")
    out.append("}")
    out.append("")
    return "\n".join(out)


def main():
    calls = parse_calls()
    SDK_OUT.parent.mkdir(parents=True, exist_ok=True)
    DISPATCH_OUT.parent.mkdir(parents=True, exist_ok=True)
    PACK_TEST_OUT.parent.mkdir(parents=True, exist_ok=True)
    for path, text in ((SDK_OUT, generate_wrappers(calls)),
                       (DISPATCH_OUT, generate_dispatch(calls)),
                       (PACK_TEST_OUT, generate_pack_test(calls))):
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text if text.endswith("\n") else text + "\n")
    print(f"wrote {SDK_OUT.relative_to(HERE)}, {DISPATCH_OUT.relative_to(HERE)}, "
          f"{PACK_TEST_OUT.relative_to(HERE)} ({len(calls)} calls)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
