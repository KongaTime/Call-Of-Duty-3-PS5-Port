"""Replace the scaled resolve's EDRAM loads with RGBA8 render-target fetches."""

import re


def direct_color_resolve(assembly, multisampled, native_2x):
    # Preserve destination tiling, pixel offsets, endian conversion, and the
    # sample selection performed by the original resolve shader.
    source, = re.findall(r"OpDecorate (%\w+) DescriptorSet 0\s*$", assembly, re.M)
    dest, = re.findall(r"OpDecorate (%\w+) DescriptorSet 1\s*$", assembly, re.M)
    push, push_type = re.findall(r"(%\w+) = OpVariable (%\w+) PushConstant", assembly)[0]
    uint, = re.findall(r"(%\w+) = OpTypeInt 32 0", assembly)
    int32, = re.findall(r"(%\w+) = OpTypeInt 32 1", assembly)
    glsl, = re.findall(r'(%\w+) = OpExtInstImport "GLSL.std.450"', assembly)
    float_types = re.findall(r"(%\w+) = OpTypeFloat 32", assembly)
    float32 = float_types[0] if float_types else "%dc_float"
    coords, = re.findall(rf"(%\w+) = OpTypeVector {int32} 2\b", assembly)
    colors = re.findall(rf"(%\w+) = OpTypeVector {float32} 4\b", assembly)
    rgba = colors[0] if colors else "%dc_rgba"
    push_member = re.findall(rf"(%\w+) = OpTypePointer PushConstant {uint}\b", assembly)[0]
    if not re.search(rf"{push_type} = OpTypePointer PushConstant ", assembly):
        raise ValueError("Unsupported resolve push constants")

    pointers = {}
    revised = []
    load_count = 0
    for line in assembly.splitlines():
        access = re.fullmatch(rf"\s*(%\w+) = OpAccessChain %\w+ {source} %\w+ (%\w+)", line)
        if access:
            pointers[access[1]] = access[2]
            continue
        load = re.fullmatch(r"\s*(%\w+) = OpLoad (%\w+) (%\w+)", line)
        if load and load[3] in pointers:
            index = pointers.pop(load[3])
            if load[2] == uint:
                line = f"{load[1]} = OpFunctionCall {uint} %dc_fetch {index}"
            elif re.search(rf"{load[2]} = OpTypeVector {uint} 4\b", assembly):
                line = f"{load[1]} = OpFunctionCall {load[2]} %dc_fetch4 {index}"
                uint4 = load[2]
            else:
                raise ValueError("Unsupported EDRAM load type")
            load_count += 1
        elif re.search(rf"(?<!\w){source}(?!\w)", line):
            if "OpDecorate" not in line and "OpVariable" not in line:
                raise ValueError("Unsupported EDRAM buffer reference")
            continue
        elif f"OpDecorate {dest} DescriptorSet 1" in line:
            line = line.replace("DescriptorSet 1", "DescriptorSet 0")
        revised.append(line)
    if not load_count or pointers:
        raise ValueError("Unmatched EDRAM load")

    decorations = ["OpDecorate %dc_image Binding 0", "OpDecorate %dc_image DescriptorSet 1"]
    declarations = []
    if not float_types:
        declarations.append(f"{float32} = OpTypeFloat 32")
    if not colors:
        declarations.append(f"{rgba} = OpTypeVector {float32} 4")
    declarations.extend([
        f"%dc_image_type = OpTypeImage {float32} 2D 0 0 {int(multisampled)} 1 Unknown",
        "%dc_image_ptr = OpTypePointer UniformConstant %dc_image_type",
        "%dc_image = OpVariable %dc_image_ptr UniformConstant",
        f"%dc_fetch_type = OpTypeFunction {uint} {uint}",
    ])
    for value in (0, 1, 2, 3, 6, 13, 320, 20480, 1023, 2047):
        declarations.append(f"%dc_c{value} = OpConstant {uint} {value}")

    # Resolve shaders index 320 x 64 sample tiles at 4x draw scale.
    # Decode each address back into the matching sample of the host image.
    sample_code = ""
    sample_y = "%dc_y"
    image_operand = "Lod %dc_c0"
    if multisampled:
        sample_y = "%dc_pixel_y"
        image_operand = "Sample %dc_sample"
        mapping = "OpBitwiseXor" if native_2x else "OpIMul"
        mapping_constant = 1 if native_2x else 3
        sample_code = f"""
%dc_sample_bit = OpBitwiseAnd {uint} %dc_y %dc_c1
%dc_sample = {mapping} {uint} %dc_sample_bit %dc_c{mapping_constant}
%dc_pixel_y = OpShiftRightLogical {uint} %dc_y %dc_c1
"""
    function = f"""
%dc_fetch = OpFunction {uint} Inline %dc_fetch_type
%dc_index = OpFunctionParameter {uint}
%dc_entry = OpLabel
%dc_edram_ptr = OpAccessChain {push_member} {push} %dc_c0
%dc_edram = OpLoad {uint} %dc_edram_ptr
%dc_pitch = OpBitwiseAnd {uint} %dc_edram %dc_c1023
%dc_base_shifted = OpShiftRightLogical {uint} %dc_edram %dc_c13
%dc_base = OpBitwiseAnd {uint} %dc_base_shifted %dc_c2047
%dc_tile = OpUDiv {uint} %dc_index %dc_c20480
%dc_tile_sub = OpISub {uint} %dc_tile %dc_base
%dc_tile_relative = OpBitwiseAnd {uint} %dc_tile_sub %dc_c2047
%dc_tile_x = OpUMod {uint} %dc_tile_relative %dc_pitch
%dc_tile_y = OpUDiv {uint} %dc_tile_relative %dc_pitch
%dc_sample_in_tile = OpUMod {uint} %dc_index %dc_c20480
%dc_in_tile_x = OpUMod {uint} %dc_sample_in_tile %dc_c320
%dc_in_tile_y = OpUDiv {uint} %dc_sample_in_tile %dc_c320
%dc_base_x = OpIMul {uint} %dc_tile_x %dc_c320
%dc_x = OpIAdd {uint} %dc_base_x %dc_in_tile_x
%dc_base_y = OpShiftLeftLogical {uint} %dc_tile_y %dc_c6
%dc_y = OpIAdd {uint} %dc_base_y %dc_in_tile_y
{sample_code}
%dc_ix = OpBitcast {int32} %dc_x
%dc_iy = OpBitcast {int32} {sample_y}
%dc_coord = OpCompositeConstruct {coords} %dc_ix %dc_iy
%dc_texture = OpLoad %dc_image_type %dc_image
%dc_color = OpImageFetch {rgba} %dc_texture %dc_coord {image_operand}
%dc_packed = OpExtInst {uint} {glsl} PackUnorm4x8 %dc_color
OpReturnValue %dc_packed
OpFunctionEnd
"""
    if any(" %dc_fetch4 " in line for line in revised):
        declarations.append(f"%dc_fetch4_type = OpTypeFunction {uint4} {uint}")
        function += f"""
%dc_fetch4 = OpFunction {uint4} Inline %dc_fetch4_type
%dc_vec_index = OpFunctionParameter {uint}
%dc_vec_entry = OpLabel
%dc_first = OpShiftLeftLogical {uint} %dc_vec_index %dc_c2
%dc_second = OpIAdd {uint} %dc_first %dc_c1
%dc_third = OpIAdd {uint} %dc_first %dc_c2
%dc_fourth = OpIAdd {uint} %dc_first %dc_c3
%dc_r0 = OpFunctionCall {uint} %dc_fetch %dc_first
%dc_r1 = OpFunctionCall {uint} %dc_fetch %dc_second
%dc_r2 = OpFunctionCall {uint} %dc_fetch %dc_third
%dc_r3 = OpFunctionCall {uint} %dc_fetch %dc_fourth
%dc_vector = OpCompositeConstruct {uint4} %dc_r0 %dc_r1 %dc_r2 %dc_r3
OpReturnValue %dc_vector
OpFunctionEnd
"""
    first_type = next(i for i, line in enumerate(revised) if " = OpType" in line)
    revised[first_type:first_type] = decorations
    first_function = next(i for i, line in enumerate(revised) if " = OpFunction " in line)
    revised[first_function:first_function] = declarations
    return "\n".join(revised) + "\n" + function
