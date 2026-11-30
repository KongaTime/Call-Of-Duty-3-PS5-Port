"""Connect the generated campaign scheduler to ReXGlue host fibers."""

from pathlib import Path
import re


def edit_function(root, address, transform):
    signature = f"DEFINE_REX_FUNC(sub_{address}) {{"
    for path in root.glob("cod3_recomp.*.cpp"):
        source = path.read_text(encoding="utf-8")
        start = source.find(signature)
        if start == -1:
            continue
        end = source.index("\n}\n", start)
        before = source[start:end]
        after = transform(before)
        if after != before:
            source = source[:start] + after + source[end:]
            if '#include "script_fibers.h"' not in source:
                source = '#include "script_fibers.h"\n' + source
            path.write_text(source, encoding="utf-8", newline="\n")
        return
    raise ValueError(f"Missing generated function {address}")


def replace_once(text, original, replacement):
    if text.count(original) != 1:
        raise ValueError(f"Unexpected generated code around {original.strip()}")
    return text.replace(original, replacement, 1)


def scheduler(body):
    if "cod3::ResumeScript" in body:
        return body
    prologue = "\tctx.r1.u32 = ea;\n"
    body = replace_once(body, prologue, prologue +
                        "\tconst uint32_t scheduler_sp = ctx.r1.u32;\n"
                        "\tuint32_t script_key = 0;\n"
                        "\tPPCContext scheduler_context;\n")
    guest_switch = "\tctx.r1.u64 = ctx.r11.u64 | ctx.r10.u64;\n"
    body = replace_once(body, guest_switch,
                        "\tscript_key = REX_LOAD_U32(ctx.r1.u32 + 436);\n"
                        "\tscheduler_context = ctx;\n" + guest_switch)
    switch_index = body.index(guest_switch)
    ret = body.index("\treturn;", switch_index)
    body = body[:ret] + (
        "\t{\n"
        "\t\tconst auto script = cod3::ResumeScript(script_key);\n"
        "\t\tif (script.jump_address) ppc_longjmp(script.jump_address, script.jump_value);\n"
        "\t\tif (script.finished) {\n"
        "\t\t\tctx = scheduler_context;\n"
        "\t\t\tctx.r1.u32 = scheduler_sp - 8192;\n"
        "\t\t\tgoto loc_cod3_script_finished;\n"
        "\t\t}\n"
        "\t}\n"
    ) + body[ret:]
    return replace_once(body, "\tsub_823C0B98(ctx, base);\n",
                        "\t{\n"
                        "\t\tconst auto script = cod3::StartScript(ctx, base,\n"
                        "\t\t    REX_LOAD_U32(scheduler_sp + 436), sub_823C0B98);\n"
                        "\t\tif (script.jump_address) ppc_longjmp(script.jump_address, script.jump_value);\n"
                        "\t}\n"
                        "loc_cod3_script_finished:\n")


YIELD_CALL = re.compile(
    r"(\tctx\.r11\.s64 = -?\d+;\n(?:\t//[^\n]*\n)?"
    r"\tctx\.r11\.s64 = ctx\.r11\.s64 \+ -?\d+;\n(?:\t//[^\n]*\n)?"
    r"\tctx\.r11\.u64 = REX_LOAD_U32\(ctx\.r11\.u32 \+ (?:76|80)\);\n(?:\t//[^\n]*\n)?"
    r"\tctx\.ctr\.u64 = ctx\.r11\.u64;\n(?:\t//[^\n]*\n)?"
    r"\tctx\.lr = 0x[0-9A-F]+;\n"
    r"\tREX_CALL_INDIRECT_FUNC\(ctx\.ctr\.u32\);\n)"
    r"(?!\treturn;)")


def patch_fibers(generated, levels):
    default = generated / "default"
    edit_function(default, "824A6150", scheduler)
    edit_function(default, "824A3040", lambda body: body if "cod3::DestroyScript" in body else
                  replace_once(body, "\tREX_FUNC_PROLOGUE();\n",
                               "\tREX_FUNC_PROLOGUE();\n\tcod3::DestroyScript(ctx.r3.u32);\n"))
    for path in default.glob("cod3_recomp.*.cpp"):
        source = path.read_text(encoding="utf-8")
        # The scheduler jump is also used from non-script native frames.
        # Only an active script fiber yields to its caller first.
        jump = "\tppc_longjmp(ctx.r3.u32, ctx.r4.s32);"
        hook = "\tif (cod3::YieldScript(ctx.r3.u32, ctx.r4.s32)) return;"
        if jump not in source or hook in source:
            continue
        if '#include "script_fibers.h"' not in source:
            source = '#include "script_fibers.h"\n' + source
        path.write_text(source.replace(jump, hook + "\n" + jump), encoding="utf-8", newline="\n")
    for level in levels:
        count = 0
        for path in (generated / level).glob("cod3_recomp.*.cpp"):
            source = path.read_text(encoding="utf-8")
            updated, added = YIELD_CALL.subn(r"\1\treturn;  // Resumed script yield.\n", source)
            if added:
                path.write_text(updated, encoding="utf-8", newline="\n")
            count += added + source.count("// Resumed script yield.")
        if level == "saint_lo" and count == 0:
            raise ValueError("No script suspension points found in Saint-Lô")
        print(f"{level}: {count} script suspension points")


if __name__ == "__main__":
    import sys
    patch_fibers(Path(__file__).resolve().parents[1] / "generated", sys.argv[1:])
