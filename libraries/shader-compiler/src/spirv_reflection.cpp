#include <qcodex/localization/message.hpp>
#include "hlsl.hpp"
#include <spirv_reflect.h>
#include <algorithm>
#include <map>

namespace qcodex::shader {
    namespace {
        bool checked(SpvReflectResult value, diagnostics::Failure &operation_failure) {
            if (value != SPV_REFLECT_RESULT_SUCCESS) {
                operation_failure = diagnostics::Failure{"shader_reflection_failed",
                    qcodex::localization::message(
                        "message.spirv-reflection.spirv_reflect_result", {std::to_string(value)})};
                return false;
            }

            return true;
        }
        std::uint32_t rounded(std::uint32_t value, std::uint32_t alignment) {
            return (value + alignment - 1) / alignment * alignment;
        }
        Scalar scalar(const SpvReflectTypeDescription &type) {
            const auto width = type.traits.numeric.scalar.width;
            if (type.type_flags & SPV_REFLECT_TYPE_FLAG_FLOAT) {
                return width == 32 ? Scalar::f32 : width == 16 ? Scalar::f16 : Scalar::unknown;
            }
            if ((type.type_flags & SPV_REFLECT_TYPE_FLAG_INT) && width == 32) {
                return type.traits.numeric.scalar.signedness ? Scalar::i32 : Scalar::u32;
            }
            return type.type_flags & SPV_REFLECT_TYPE_FLAG_BOOL ? Scalar::boolean : Scalar::unknown;
        }
        /**
         * @brief 官方公开字段缺口的补充索引，不重复解释 descriptor 或 buffer 成员。
         * @note 固定 Reflect 的 ParseType 会将多维 ArrayStride 覆盖为最内层值；
         * Index / Sample / Centroid 也没有完整公开字段。Workgroup 变量没有公开枚举。
         * 输入已由 SPIRV-Tools 验证，仅保留这些消费者需要的操作数。
         */
        struct Supplement {
            struct Type {
                SpvOp op;
                std::vector<std::uint32_t> operands;
            };
            std::span<const std::uint32_t> words;
            std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> matrix_strides;
            std::map<std::uint32_t, Type> types;
            std::map<std::uint32_t, std::uint32_t> constants;
            std::vector<std::uint32_t> workgroup_types;
            std::map<std::uint32_t, std::map<SpvDecoration, std::uint32_t>> decorations;
            explicit Supplement(std::span<const std::uint32_t> words) : words(words) {
                for (std::size_t cursor = 5; cursor < words.size();) {
                    const auto count = words[cursor] >> 16;
                    const auto op = static_cast<SpvOp>(words[cursor] & 0xffff);
                    const auto instruction = words.subspan(cursor, count);
                    switch (op) {
                    case SpvOpTypeBool:
                    case SpvOpTypeInt:
                    case SpvOpTypeFloat:
                    case SpvOpTypeVector:
                    case SpvOpTypeMatrix:
                    case SpvOpTypeArray:
                    case SpvOpTypeRuntimeArray:
                    case SpvOpTypeStruct:
                    case SpvOpTypePointer: {
                        types.emplace(instruction[1], Type{op, {instruction.begin() + 2, instruction.end()}});
                        break;
                    }
                    case SpvOpConstant: {
                        if (count == 4) {
                            constants[instruction[2]] = instruction[3];
                        }
                        break;
                    }
                    case SpvOpVariable: {
                        if (instruction[3] == SpvStorageClassWorkgroup) {
                            workgroup_types.push_back(instruction[1]);
                        }
                        break;
                    }
                    case SpvOpMemberDecorate: {
                        if (instruction[3] == SpvDecorationMatrixStride) {
                            matrix_strides[{instruction[1], instruction[2]}] = instruction[4];
                        }
                        break;
                    }
                    case SpvOpDecorate: {
                        const auto decoration = static_cast<SpvDecoration>(instruction[2]);
                        if (decoration == SpvDecorationArrayStride || decoration == SpvDecorationIndex ||
                            decoration == SpvDecorationSample || decoration == SpvDecorationCentroid) {
                            decorations[instruction[1]][decoration] = count > 3 ? instruction[3] : 1;
                        }
                        break;
                    }
                    default: {
                        break;
                    }
                    }
                    cursor += count;
                }
            }
            const std::map<SpvDecoration, std::uint32_t> &decoration(std::uint32_t id) const {
                static const std::map<SpvDecoration, std::uint32_t> empty;
                const auto found = decorations.find(id);
                return found == decorations.end() ? empty : found->second;
            }
            /** @brief 数组递归会使固定 Reflect 丢失 MatrixStride，借官方 offset 字段定位所属成员。 */
            std::uint32_t matrix_stride(const SpvReflectBlockVariable &block) const {
                if (block.numeric.matrix.stride) {
                    return block.numeric.matrix.stride;
                }
                const auto offset = block.word_offset.offset;
                if (offset < 4 || offset >= words.size()) {
                    return 0;
                }
                const auto found = matrix_strides.find({words[offset - 3], words[offset - 2]});
                return found == matrix_strides.end() ? 0 : found->second;
            }
            /** @brief 仅计算 workgroup 逻辑存储需求，不用于 descriptor/主机 ABI 布局。 */
            bool workgroup_size(std::uint32_t id,
                std::uint32_t &size,
                std::uint32_t &alignment,
                diagnostics::Failure &failure,
                unsigned depth = 0) const {
                const auto found = types.find(id);
                if (found == types.end() || depth > 64) {
                    failure = {"unsupported_shader_layout", "Unsupported recursive or absent workgroup type"};
                    return false;
                }
                const auto &type = found->second;
                const auto &args = type.operands;
                size = 0;
                alignment = 1;
                switch (type.op) {
                case SpvOpTypeBool: {
                    size = alignment = 4;
                    break;
                }
                case SpvOpTypeInt:
                case SpvOpTypeFloat: {
                    if (args[0] != 16 && args[0] != 32) {
                        failure = {"unsupported_shader_layout", "Unsupported workgroup scalar width"};
                        return false;
                    }
                    size = alignment = args[0] / 8;
                    break;
                }
                case SpvOpTypePointer: {
                    return workgroup_size(args[1], size, alignment, failure, depth + 1);
                }
                case SpvOpTypeVector:
                case SpvOpTypeMatrix:
                case SpvOpTypeArray: {
                    std::uint32_t element_size, element_alignment;
                    if (!workgroup_size(args[0], element_size, element_alignment, failure, depth + 1)) {
                        return false;
                    }
                    auto count = args[1];
                    alignment = element_alignment;
                    if (type.op == SpvOpTypeVector) {
                        alignment *= count == 2 ? 2 : 4;
                        size = count * element_size;
                    } else {
                        if (type.op == SpvOpTypeArray) {
                            const auto length = constants.find(count);
                            if (length == constants.end()) {
                                failure = {"unsupported_shader_layout", "Specialized workgroup arrays are unsupported"};
                                return false;
                            }
                            count = length->second;
                        }
                        size = count * rounded(element_size, alignment);
                    }
                    break;
                }
                case SpvOpTypeStruct: {
                    for (const auto member : args) {
                        std::uint32_t member_size, member_alignment;
                        if (!workgroup_size(member, member_size, member_alignment, failure, depth + 1)) {
                            return false;
                        }
                        alignment = std::max(alignment, member_alignment);
                        size = rounded(size, member_alignment) + member_size;
                    }
                    size = rounded(size, alignment);
                    break;
                }
                default: {
                    failure = {"unsupported_shader_layout", "Unsupported workgroup storage type"};
                    return false;
                }
                }
                return true;
            }
        };
        /** @brief 从官方块成员和数值信息构造 gl-layout ABI；数组每层跨度使用补充原始装饰。 */
        bool block_layout(const SpvReflectBlockVariable &block,
            const Supplement &extra,
            bool uniform,
            std::shared_ptr<const TypeLayout> &output,
            diagnostics::Failure &failure,
            std::uint32_t array_dimension = 0,
            std::uint32_t array_type = 0,
            unsigned depth = 0) {
            if (!block.type_description || depth > 64) {
                failure = {"unsupported_shader_layout", "Recursive or absent buffer type is unsupported"};
                return false;
            }
            const auto &type = *block.type_description;
            auto layout = std::make_shared<TypeLayout>();
            // 固定 Reflect 对 runtime array 没有填充 BlockVariable.array，TypeDescription 保留了维数。
            const auto &array = type.traits.array;
            if (array_dimension < array.dims_count) {
                if (!array_type) {
                    array_type = type.id;
                }
                const auto raw = extra.types.find(array_type);
                const auto &decorations = extra.decoration(array_type);
                if (raw == extra.types.end() || !decorations.contains(SpvDecorationArrayStride) ||
                    (raw->second.op != SpvOpTypeArray && raw->second.op != SpvOpTypeRuntimeArray) ||
                    array.spec_constant_op_ids[array_dimension] != UINT32_MAX) {
                    failure = {"unsupported_shader_layout", "Absent array stride or specialized buffer length"};
                    return false;
                }
                layout->kind = TypeKind::array;
                if (!block_layout(block,
                        extra,
                        uniform,
                        layout->element,
                        failure,
                        array_dimension + 1,
                        raw->second.operands[0],
                        depth + 1)) {
                    return false;
                }
                layout->alignment = uniform ? rounded(layout->element->alignment, 16) : layout->element->alignment;
                layout->stride = decorations.at(SpvDecorationArrayStride);
                if (raw->second.op != SpvOpTypeRuntimeArray) {
                    layout->array_count = array.dims[array_dimension];
                }
                // 当前主机 ABI 的最小绑定包含一个 runtime 元素，而非官方 block.size 的零元素。
                layout->size = layout->stride * layout->array_count.value_or(1);
            } else if (type.type_flags & SPV_REFLECT_TYPE_FLAG_STRUCT) {
                layout->kind = TypeKind::structure;
                layout->alignment = uniform ? 16 : 1;
                for (std::uint32_t index = 0; index < block.member_count; ++index) {
                    const auto &member = block.members[index];
                    std::shared_ptr<const TypeLayout> child;
                    if (!block_layout(member, extra, uniform, child, failure, 0, 0, depth + 1)) {
                        return false;
                    }
                    layout->members.push_back(
                        {member.name ? member.name : "", member.offset, child->size, child->alignment, child});
                    layout->alignment = std::max(layout->alignment, child->alignment);
                    layout->size = std::max(layout->size, member.offset + child->size);
                }
                // 不从 padded_size 反推对齐；官方 offsets 与 gl-layout 标量/向量对齐共同决定布局。
                layout->size = rounded(layout->size, layout->alignment);
            } else {
                layout->scalar = scalar(type);
                if (layout->scalar == Scalar::unknown) {
                    failure = {"unsupported_shader_layout", "Unsupported SPIR-V buffer scalar width"};
                    return false;
                }
                const auto width = layout->scalar == Scalar::f16 ? 2u : 4u;
                layout->size = layout->alignment = width;
                if (type.type_flags & SPV_REFLECT_TYPE_FLAG_MATRIX) {
                    layout->kind = TypeKind::matrix;
                    layout->columns = block.numeric.matrix.column_count;
                    layout->rows = block.numeric.matrix.row_count;
                    layout->row_major = block.decoration_flags & SPV_REFLECT_DECORATION_ROW_MAJOR;
                    const auto lanes = layout->row_major ? layout->columns : layout->rows;
                    layout->alignment = width * (lanes == 2 ? 2 : 4);
                    if (uniform) {
                        layout->alignment = rounded(layout->alignment, 16);
                    }
                    layout->stride = extra.matrix_stride(block);
                    if (!layout->stride) {
                        failure = {"unsupported_shader_layout", "Missing matrix stride in buffer layout"};
                        return false;
                    }
                    layout->size = layout->stride * (layout->row_major ? layout->rows : layout->columns);
                } else if (type.type_flags & SPV_REFLECT_TYPE_FLAG_VECTOR) {
                    layout->kind = TypeKind::vector;
                    layout->rows = block.numeric.vector.component_count;
                    layout->size = width * layout->rows;
                    layout->alignment = width * (layout->rows == 2 ? 2 : 4);
                }
            }
            output = std::move(layout);
            return true;
        }
        bool dimension(
            const SpvReflectImageTraits &image, Dimension &operation_output, diagnostics::Failure &operation_failure) {
            switch (image.dim) {
            case SpvDim1D: {
                if (!image.arrayed) {
                    operation_output = Dimension::d1;
                    return true;
                }
                break;
            }
            case SpvDim2D: {
                operation_output = image.arrayed ? Dimension::d2_array : Dimension::d2;
                return true;
            }
            case SpvDim3D: {
                operation_output = Dimension::d3;
                return true;
            }
            case SpvDimCube: {
                operation_output = image.arrayed ? Dimension::cube_array : Dimension::cube;
                return true;
            }
            case SpvDimBuffer: {
            }
            case SpvDimSubpassData: {
                operation_output = Dimension::none;
                return true;
            }
            default: {
                break;
            }
            }
            operation_failure = diagnostics::Failure{"unsupported_shader_resource",
                qcodex::localization::message("message.spirv-reflection.unsupported_spir_v_image_dimension")};
            return false;
        }
        bool storage_format(
            SpvImageFormat format, std::string &operation_output, diagnostics::Failure &operation_failure) {
            switch (format) {
            case SpvImageFormatRgba32f: {
                operation_output = "rgba32float";
                return true;
            }
            case SpvImageFormatRgba16f: {
                operation_output = "rgba16float";
                return true;
            }
            case SpvImageFormatR32f: {
                operation_output = "r32float";
                return true;
            }
            case SpvImageFormatRgba8: {
                operation_output = "rgba8unorm";
                return true;
            }
            case SpvImageFormatRgba8Snorm: {
                operation_output = "rgba8snorm";
                return true;
            }
            case SpvImageFormatRg32f: {
                operation_output = "rg32float";
                return true;
            }
            case SpvImageFormatRg16f: {
                operation_output = "rg16float";
                return true;
            }
            case SpvImageFormatR11fG11fB10f: {
                operation_output = "rg11b10ufloat";
                return true;
            }
            case SpvImageFormatR16f: {
                operation_output = "r16float";
                return true;
            }
            case SpvImageFormatRgba16: {
                operation_output = "rgba16unorm";
                return true;
            }
            case SpvImageFormatRgb10A2: {
                operation_output = "rgb10a2unorm";
                return true;
            }
            case SpvImageFormatRg16: {
                operation_output = "rg16unorm";
                return true;
            }
            case SpvImageFormatRg8: {
                operation_output = "rg8unorm";
                return true;
            }
            case SpvImageFormatR16: {
                operation_output = "r16unorm";
                return true;
            }
            case SpvImageFormatR8: {
                operation_output = "r8unorm";
                return true;
            }
            case SpvImageFormatRgba16Snorm: {
                operation_output = "rgba16snorm";
                return true;
            }
            case SpvImageFormatRg16Snorm: {
                operation_output = "rg16snorm";
                return true;
            }
            case SpvImageFormatRg8Snorm: {
                operation_output = "rg8snorm";
                return true;
            }
            case SpvImageFormatR16Snorm: {
                operation_output = "r16snorm";
                return true;
            }
            case SpvImageFormatR8Snorm: {
                operation_output = "r8snorm";
                return true;
            }
            case SpvImageFormatRgba32i: {
                operation_output = "rgba32sint";
                return true;
            }
            case SpvImageFormatRgba16i: {
                operation_output = "rgba16sint";
                return true;
            }
            case SpvImageFormatRgba8i: {
                operation_output = "rgba8sint";
                return true;
            }
            case SpvImageFormatR32i: {
                operation_output = "r32sint";
                return true;
            }
            case SpvImageFormatRg32i: {
                operation_output = "rg32sint";
                return true;
            }
            case SpvImageFormatRg16i: {
                operation_output = "rg16sint";
                return true;
            }
            case SpvImageFormatRg8i: {
                operation_output = "rg8sint";
                return true;
            }
            case SpvImageFormatR16i: {
                operation_output = "r16sint";
                return true;
            }
            case SpvImageFormatR8i: {
                operation_output = "r8sint";
                return true;
            }
            case SpvImageFormatRgba32ui: {
                operation_output = "rgba32uint";
                return true;
            }
            case SpvImageFormatRgba16ui: {
                operation_output = "rgba16uint";
                return true;
            }
            case SpvImageFormatRgba8ui: {
                operation_output = "rgba8uint";
                return true;
            }
            case SpvImageFormatR32ui: {
                operation_output = "r32uint";
                return true;
            }
            case SpvImageFormatRgb10a2ui: {
                operation_output = "rgb10a2uint";
                return true;
            }
            case SpvImageFormatRg32ui: {
                operation_output = "rg32uint";
                return true;
            }
            case SpvImageFormatRg16ui: {
                operation_output = "rg16uint";
                return true;
            }
            case SpvImageFormatRg8ui: {
                operation_output = "rg8uint";
                return true;
            }
            case SpvImageFormatR16ui: {
                operation_output = "r16uint";
                return true;
            }
            case SpvImageFormatR8ui: {
                operation_output = "r8uint";
                return true;
            }
            case SpvImageFormatUnknown: {
                operation_output = "";
                return true;
            }

            default: {
                operation_failure = diagnostics::Failure{"unsupported_shader_resource",
                    qcodex::localization::message("message.spirv-reflection.unsupported_spir_v_storage_image_format")};
                return false;
            }
            }
        }
        bool interface(Reflection &out,
            const Supplement &extra,
            const SpvReflectInterfaceVariable &value,
            bool input,
            diagnostics::Failure &operation_failure) {
            // 官方 Component 缺失哨兵不是 packed IO；内建 SampleMask 数组有独立合同。
            const auto &d = extra.decoration(value.spirv_id);
            if (value.built_in < 0 &&
                ((value.component != UINT32_MAX && value.component != 0) || value.array.dims_count ||
                    value.numeric.matrix.column_count > 1)) {
                operation_failure = diagnostics::Failure{"unsupported_shader_interface",
                    qcodex::localization::message(
                        "message.spirv-reflection.component_packed_array_or_matrix_stage_variables_are_not_represented_by_this_host")};
                return false;
            }
            if (value.member_count) {
                for (std::uint32_t i = 0; i < value.member_count; ++i) {
                    if (!interface(out, extra, value.members[i], input, operation_failure)) {
                        return false;
                    }
                }
                return true;
            }
            if (value.built_in >= 0) {
                switch (value.built_in) {
                case SpvBuiltInSampleId: {
                    out.sample_index |= input;
                    break;
                }
                case SpvBuiltInSampleMask: {
                    if (input) {
                        out.input_sample_mask = true;
                    } else {
                        out.output_sample_mask = true;
                    }
                    break;
                }
                case SpvBuiltInFragDepth: {
                    out.fragment_depth |= !input;
                    break;
                }
                case SpvBuiltInFrontFacing: {
                    out.front_facing |= input;
                    break;
                }
                default: {
                    break;
                }
                }
                return true;
            }
            Variable v;
            v.name = value.name ? value.name : "";
            v.location = value.location;
            v.components = (std::max)(1u, value.numeric.vector.component_count);
            v.scalar = scalar(*value.type_description);
            if (d.contains(SpvDecorationIndex)) {
                v.blend_source = d.at(SpvDecorationIndex);
            }
            v.interpolation = (value.decoration_flags & SPV_REFLECT_DECORATION_FLAT) ? Interpolation::flat
                : (value.decoration_flags & SPV_REFLECT_DECORATION_NOPERSPECTIVE)    ? Interpolation::linear
                                                                                     : Interpolation::perspective;
            v.sampling = v.interpolation == Interpolation::flat ? Sampling::none
                : d.contains(SpvDecorationSample)               ? Sampling::sample
                : d.contains(SpvDecorationCentroid)             ? Sampling::centroid
                                                                : Sampling::center;
            (input ? out.inputs : out.outputs).push_back(std::move(v));

            return true;
        }
    } // namespace
    bool reflect_spirv(std::span<const std::uint32_t> words,
        std::string_view entry,
        Stage stage,
        Reflection &operation_output,
        diagnostics::Failure &operation_failure) {
        SpvReflectShaderModule module{};
        if (!checked(spvReflectCreateShaderModule(words.size_bytes(), words.data(), &module), operation_failure)) {
            return false;
        }

        struct Destroy {
            SpvReflectShaderModule &module;
            ~Destroy() {
                spvReflectDestroyShaderModule(&module);
            }
        } destroy{module};
        const std::string name(entry);
        const auto *point = spvReflectGetEntryPoint(&module, name.c_str());
        const auto expected = stage == Stage::vertex ? SPV_REFLECT_SHADER_STAGE_VERTEX_BIT
            : stage == Stage::fragment               ? SPV_REFLECT_SHADER_STAGE_FRAGMENT_BIT
                                                     : SPV_REFLECT_SHADER_STAGE_COMPUTE_BIT;
        if (!point || point->shader_stage != expected) {
            operation_failure = diagnostics::Failure{"invalid_shader_entry",
                qcodex::localization::message("message.spirv-reflection.spir_v_entry_point_has_an_unexpected_stage")};
            return false;
        }
        if (point->used_push_constant_count) {
            operation_failure = diagnostics::Failure{"unsupported_shader_resource",
                qcodex::localization::message(
                    "message.spirv-reflection.push_constants_are_not_represented_by_the_common_program_abi")};
            return false;
        }
        const Supplement extra(words);
        Reflection out;
        out.entry_point = name;
        out.stage = stage;
        if (stage == Stage::compute) {
            out.workgroup = {point->local_size.x, point->local_size.y, point->local_size.z};
        }
        for (const auto type : extra.workgroup_types) {
            std::uint32_t size, alignment;
            if (!extra.workgroup_size(type, size, alignment, operation_failure)) {
                return false;
            }
            out.workgroup_storage_size += size;
        }
        std::uint32_t count = 0;
        if (!checked(spvReflectEnumerateEntryPointDescriptorBindings(&module, name.c_str(), &count, nullptr),
                operation_failure)) {
            return false;
        }

        std::vector<SpvReflectDescriptorBinding *> bindings(count);
        if (!checked(spvReflectEnumerateEntryPointDescriptorBindings(&module, name.c_str(), &count, bindings.data()),
                operation_failure)) {
            return false;
        }

        for (const auto *b : bindings) {
            Resource r;
            r.group = b->set;
            r.binding = b->binding;
            r.name = b->name ? b->name : "";
            if (b->array.dims_count) {
                r.array_count = b->count;
            }
            const bool readonly =
                (b->decoration_flags | b->block.decoration_flags) & SPV_REFLECT_DECORATION_NON_WRITABLE;
            const bool writeonly =
                (b->decoration_flags | b->block.decoration_flags) & SPV_REFLECT_DECORATION_NON_READABLE;
            switch (b->descriptor_type) {
            case SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER: {
                r.kind = ResourceKind::uniform_buffer;
                break;
            }
            case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_BUFFER: {
                r.kind = readonly ? ResourceKind::readonly_storage_buffer : ResourceKind::storage_buffer;
                break;
            }
            case SPV_REFLECT_DESCRIPTOR_TYPE_SAMPLER: {
                r.kind = ResourceKind::sampler;
                break;
            }
            case SPV_REFLECT_DESCRIPTOR_TYPE_SAMPLED_IMAGE: {
                r.kind = b->image.depth == 1
                    ? (b->image.ms ? ResourceKind::depth_multisampled_texture : ResourceKind::depth_texture)
                    : (b->image.ms ? ResourceKind::multisampled_texture : ResourceKind::sampled_texture);
                break;
            }
            case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_IMAGE: {
                r.kind = readonly ? ResourceKind::storage_texture_read
                    : writeonly   ? ResourceKind::storage_texture_write
                                  : ResourceKind::storage_texture_readwrite;
                break;
            }
            case SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER: {
                r.kind = ResourceKind::readonly_texel_buffer;
                break;
            }
            case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER: {
                r.kind = ResourceKind::readwrite_texel_buffer;
                break;
            }
            case SPV_REFLECT_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR: {
                r.kind = ResourceKind::acceleration_structure;
                break;
            }
            case SPV_REFLECT_DESCRIPTOR_TYPE_INPUT_ATTACHMENT: {
                r.kind = ResourceKind::input_attachment;
                break;
            }
            default: {
                operation_failure = diagnostics::Failure{"unsupported_shader_resource",
                    qcodex::localization::message("message.spirv-reflection.unsupported_spir_v_descriptor_type")};
                return false;
            }
            }
            if (r.kind == ResourceKind::uniform_buffer || r.kind == ResourceKind::storage_buffer ||
                r.kind == ResourceKind::readonly_storage_buffer) {
                if (!block_layout(
                        b->block, extra, r.kind == ResourceKind::uniform_buffer, r.layout, operation_failure)) {
                    return false;
                }
                r.minimum_size = r.size_without_padding = r.layout->size;
                if (!r.layout->members.empty()) {
                    const auto &last = r.layout->members.back();
                    r.size_without_padding = static_cast<std::uint64_t>(last.offset) + last.size;
                }
            } else if (b->type_description->type_flags & SPV_REFLECT_TYPE_FLAG_EXTERNAL_IMAGE) {
                if (!dimension(b->image, r.dimension, operation_failure) ||
                    !storage_format(b->image.image_format, r.storage_format, operation_failure)) {
                    return false;
                }
                const auto sampled = scalar(*b->type_description);
                r.sample_kind = sampled == Scalar::f32 || sampled == Scalar::f16 ? SampleKind::floating
                    : sampled == Scalar::u32                                     ? SampleKind::unsigned_integer
                    : sampled == Scalar::i32                                     ? SampleKind::signed_integer
                                                                                 : SampleKind::unknown;
            }
            // Vulkan SPIR-V does not encode a SamplerState's filtering policy.
            // Leave it unknown; the material resource contract owns that policy.
            out.resources.push_back(std::move(r));
        }
        for (std::uint32_t i = 0; i < point->input_variable_count; ++i) {
            if (!interface(out, extra, *point->input_variables[i], true, operation_failure)) {
                return false;
            }
        }
        for (std::uint32_t i = 0; i < point->output_variable_count; ++i) {
            if (!interface(out, extra, *point->output_variables[i], false, operation_failure)) {
                return false;
            }
        }
        std::ranges::sort(out.resources, {}, [](const Resource &r) {
            return std::pair{r.group, r.binding};
        });
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::shader
