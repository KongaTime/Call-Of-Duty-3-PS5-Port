"""Specialize the runtime's scaled Vulkan resolve shaders for CoD3's 4× preset."""

import argparse
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from build_direct_color_resolve import direct_color_resolve


SHADERS = (
    "resolve_fast_32bpp_1x2xmsaa", "resolve_fast_32bpp_4xmsaa",
    "resolve_fast_64bpp_1x2xmsaa", "resolve_fast_64bpp_4xmsaa",
    "resolve_full_8bpp", "resolve_full_16bpp", "resolve_full_32bpp",
    "resolve_full_64bpp", "resolve_full_128bpp",
)


def specialize(assembly):
    instructions = {}
    lines = assembly.splitlines()
    for line in lines:
        match = re.fullmatch(r"\s*(%\S+) = (Op\S+)(?: (.*))?", line)
        if match:
            instructions[match[1]] = (match[2], (match[3] or "").split())

    def operands(identifier, opcode):
        actual, args = instructions.get(identifier, (None, []))
        return args if actual == opcode else []

    def constant(identifier):
        args = operands(identifier, "OpConstant")
        return int(args[1], 0) if len(args) == 2 else None

    def vector(identifier, values):
        args = operands(identifier, "OpConstantComposite")
        return len(args) == 3 and [constant(part) for part in args[1:]] == values

    matches = []
    for identifier, (opcode, args) in instructions.items():
        if opcode != "OpBitwiseAnd" or len(args) != 3 or not vector(args[2], [7, 7]):
            continue
        shifted = operands(args[1], "OpShiftRightLogical")
        if len(shifted) != 3 or not vector(shifted[2], [16, 19]):
            continue
        coordinates = operands(shifted[1], "OpCompositeConstruct")
        if len(coordinates) != 3 or coordinates[1] != coordinates[2]:
            continue
        loaded = operands(coordinates[1], "OpLoad")
        pointer = operands(loaded[1], "OpAccessChain") if len(loaded) >= 2 else []
        if len(pointer) != 3 or constant(pointer[2]) != 1:
            continue
        if operands(pointer[1], "OpVariable")[-1:] != ["PushConstant"]:
            continue
        matches.append((identifier, args[0]))

    if len(matches) != 1:
        raise ValueError(f"Expected one packed resolve scale read, found {len(matches)}")
    identifier, vector_type = matches[0]
    uint_type, vector_width = operands(vector_type, "OpTypeVector")
    if vector_width != "2" or operands(uint_type, "OpTypeInt") != ["32", "0"]:
        raise ValueError("Unexpected type for the resolve scale")
    scale = "%cod3_scale4"
    scalar = "%cod3_uint4"
    decl = [f"{scalar} = OpConstant {uint_type} 4",
            f"{scale} = OpConstantComposite {vector_type} {scalar} {scalar}"]
    pattern = re.compile(re.escape(identifier) + r"(?![A-Za-z0-9_])")
    revised = []
    for line in lines:
        if re.match(r"\s*" + re.escape(identifier) + r"\s*=", line):
            continue
        if decl and re.search(r"= OpFunction\b", line):
            revised.extend(decl)
            decl = []
        revised.append(pattern.sub(scale, line))
    return "\n".join(revised) + "\n"


def run(*args):
    subprocess.run(args, check=True)


def build(source, output):
    result = ["// Generated from the runtime's Vulkan shaders by build_resolve_specialization.py.",
              "namespace cod3_resolve {"]
    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp)
        original, asm, specialized, optimized = (
            folder / name for name in ("input.spv", "shader.spvasm", "specialized.spv", "output.spv")
        )
        direct_variants = []

        def emit(name, text):
            asm.write_text(text)
            run("spirv-as", "--target-env", "vulkan1.0", asm, "-o", specialized)
            run("spirv-val", "--target-env", "vulkan1.0", specialized)
            run("spirv-opt", "--target-env=vulkan1.0", "-O", specialized, "-o", optimized)
            run("spirv-val", "--target-env", "vulkan1.0", optimized)
            result.append(f"inline constexpr uint32_t {name}[] = {{")
            words = [value for (value,) in struct.iter_unpack("<I", optimized.read_bytes())]
            for i in range(0, len(words), 8):
                result.append("    " + ", ".join(f"0x{v:08x}" for v in words[i:i + 8]) + ",")
            result.append("};")

        for shader in SHADERS:
            header = source / f"{shader}_scaled_cs.h"
            data = header.read_text().split("#endif", 1)[1]
            words = [int(value, 16) for value in re.findall(r"0x[\da-fA-F]{8}", data)]
            original.write_bytes(struct.pack(f"<{len(words)}I", *words))
            run("spirv-dis", "--raw-id", original, "-o", asm)
            try:
                text = specialize(asm.read_text())
                emit(shader, text)
                if shader in (SHADERS[0], SHADERS[6]):
                    for variant, multisampled, native in (
                        ("1x", False, False), ("2x", True, True), ("2x_using_4x", True, False)
                    ):
                        name = f"direct_{shader}_{variant}"
                        emit(name, direct_color_resolve(text, multisampled, native))
                        direct_variants.append(name)
            except ValueError as error:
                raise ValueError(f"{header.name}: {error}") from error
    result.append("struct Shader { const uint32_t* words; size_t size; };")
    result.append("inline constexpr Shader shaders[] = {")
    result.extend(f"    {{{shader}, sizeof({shader})}}," for shader in SHADERS)
    result.append("};")
    result.append("inline constexpr Shader direct_color_shaders[] = {")
    result.extend(f"    {{{shader}, sizeof({shader})}}," for shader in direct_variants)
    result.append("};")
    result.append("}  // namespace cod3_resolve")
    text = "\n".join(result) + "\n"
    if not output.exists() or output.read_text() != text:
        output.write_text(text)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    build(args.source, args.output)
