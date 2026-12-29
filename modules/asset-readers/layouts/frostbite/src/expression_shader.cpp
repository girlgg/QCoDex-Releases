#include "depot.hpp"

#include <qcodex/crypto/sha256.hpp>

#include <algorithm>
#include <format>

namespace qcodex::asset_readers::frostbite {
    namespace {
        /// @brief 解块后校验 RES 的正文、重定位表与原生资源键，返回的切片借用来源缓存。
        bool resource_body(
            const ShaderResource &source, std::uint64_t expected, View &body, diagnostics::Failure &failure) {
            Bytes meta;
            if (!decode_resmeta(source.body.location.metadata, meta, failure)) {
                return false;
            }
            const View bytes = source.body.bytes;
            if (meta.size() != 16 || little<std::uint64_t>(meta, 8) != expected) {
                return invalid_content(failure, "Frostbite shader resource key mismatch: " + source.body.name);
            }
            const auto size = little<std::uint32_t>(meta, 0);
            const auto relocations = little<std::uint32_t>(meta, 4);
            if (std::uint64_t{size} + relocations != bytes.size() || relocations % 4) {
                return invalid_content(failure, "Frostbite shader resource has invalid segments");
            }
            body = bytes.first(size);
            for (std::size_t at = size; at < bytes.size(); at += 4) {
                const auto field = little<std::uint32_t>(bytes, at);
                if (!contains(body, field, 8) || little<std::uint64_t>(body, field) > size) {
                    return invalid_content(failure, "Frostbite shader relocation exceeds the resource body");
                }
            }
            return true;
        }

        /** @brief 从绑定签名和根槽初始化数据取得实际寄存器。实例入口不参与寄存器映射。 */
        bool resolve_range(const ExpressionShader &shader, ShaderBinding &table) {
            if (table.source == 1) {
                return table.slot == 0xff && table.category == 2;
            }
            const auto signature = shader.signature;
            const auto root = shader.root;
            if (signature.size() < 20 || root.size() < 12 ||
                little<std::uint64_t>(signature, 0) != little<std::uint64_t>(shader.shared, 8)) {
                return false;
            }
            const auto count = little<std::uint32_t>(signature, 8);
            const auto slots = little<std::uint64_t>(signature, 12);
            const auto initial = little<std::uint64_t>(root, 4);
            if (table.slot >= count || little<std::uint32_t>(root, 0) != count ||
                !contains(signature, slots, std::uint64_t{count} * 16) ||
                !contains(root, initial, std::uint64_t{count} * 16)) {
                return false;
            }
            const auto slot = slots + table.slot * 16;
            const auto ranges = little<std::uint64_t>(signature, slot);
            const auto range_count = little<std::uint32_t>(signature, slot + 8);
            if (table.range >= range_count || !contains(signature, ranges, std::uint64_t{range_count} * 10)) {
                return false;
            }
            const auto at = ranges + table.range * 10;
            const auto type = little<std::uint16_t>(signature, at);
            if (!((table.category == 0 && type == 1) || (table.category == 1 && type == 2) ||
                    (table.category == 2 && (type == 3 || type == 4)))) {
                return false;
            }
            table.range_type = type;
            table.space = signature[at + 3];
            table.register_base = little<std::uint16_t>(signature, at + 6);
            table.slot_offset = little<std::uint16_t>(signature, at + 8);
            const auto registers = little<std::uint16_t>(signature, at + 4);
            const auto extent = little<std::uint32_t>(root, initial + table.slot * 16 + 12);
            const auto used = table.category == 2 ? 1u : table.capacity;
            return (registers == 0 || used <= registers) && table.slot_offset <= extent &&
                used <= extent - table.slot_offset;
        }

        bool append_table(ExpressionShader &shader, View bytes, std::uint8_t source, diagnostics::Failure &failure) {
            if (bytes.empty()) {
                return true;
            }
            const std::size_t header = source == 3 ? 4 : 0;
            if (!contains(bytes, header, 12)) {
                return invalid_content(failure, "Frostbite binding table header is incomplete");
            }
            const auto count = little<std::uint32_t>(bytes, header);
            const auto start = little<std::uint64_t>(bytes, header + 4);
            if (!contains(bytes, start, std::uint64_t{count} * 56)) {
                return invalid_content(failure, "Frostbite binding records exceed the table");
            }
            for (std::size_t i = 0; i < count; ++i) {
                const auto record = bytes.subspan(start + 56 * i, 56);
                auto &table = shader.bindings.emplace_back();
                table.capacity = little<std::uint32_t>(record, 8);
                table.source = record[12];
                table.category = record[13];
                table.slot = record[14];
                table.range = record[15];
                if (table.source != source || !resolve_range(shader, table)) {
                    return invalid_content(
                        failure, "Frostbite binding record disagrees with its signature or root slot");
                }
                const auto fields = little<std::uint16_t>(record, 16);
                const auto identities = little<std::uint64_t>(record, 32);
                const auto mappings = little<std::uint64_t>(record, 40);
                if (!contains(bytes, identities, fields * 16u) || !contains(bytes, mappings, fields * 8u)) {
                    return invalid_content(failure, "Frostbite binding input map exceeds the table");
                }
                table.identities = bytes.subspan(identities, fields * 16u);
                table.mappings = bytes.subspan(mappings, fields * 8u);
            }
            return true;
        }

        /// @brief 读取共享体 +104 的 60 字节状态块和 +164 的附件组数组。+96 的独立键不参与解码。
        bool raster_state(ExpressionShader &shader, diagnostics::Failure &failure) {
            const auto bytes = shader.shared;
            if (bytes.size() < 176) {
                return invalid_content(failure, "Frostbite raster state header is incomplete");
            }
            const auto count = little<std::uint32_t>(bytes, 164);
            const auto offset = little<std::uint64_t>(bytes, 168);
            if (count == 0 || !contains(bytes, offset, std::uint64_t{count} * 12)) {
                return invalid_content(failure, "Frostbite attachment profiles exceed the shared permutation");
            }
            auto &state = shader.raster.emplace();
            // 56afc4d..52 把共享体 +59h 复制至程序 +111h，独立于 K 中的比较和写掩码。
            state.stencil_reference = bytes[89];
            const auto sampler_count = little<std::uint32_t>(bytes, 76);
            const auto sampler_offset = little<std::uint64_t>(bytes, 80);
            if (sampler_count) {
                if (!contains(bytes, sampler_offset, std::uint64_t{sampler_count} * 8)) {
                    return invalid_content(failure, "Frostbite sampler table exceeds the shared state");
                }
                state.samplers = bytes.subspan(sampler_offset, std::size_t{sampler_count} * 8);
            }
            const auto packed = bytes.subspan(104, 60);
            state.packed = packed;
            state.profiles = bytes.subspan(offset, std::size_t{count} * 12);
            state.cull = (packed[7] >> 1) & 3;
            state.front_ccw = (packed[7] & 8) != 0;
            state.depth_clip = (packed[7] & 16) != 0;
            state.depth_test = (packed[8] & 1) != 0;
            state.depth_write = (packed[8] & 2) != 0;
            state.stencil_test = (packed[8] & 4) != 0;
            state.depth_compare = (packed[8] >> 3) & 7;
            state.alpha_to_coverage = (packed[15] & 32) != 0;
            state.independent_blend = (packed[15] & 64) != 0;
            for (std::size_t i = 0; i < count; ++i) {
                const auto profile = state.profiles.subspan(i * 12, 12);
                if (profile[9] > 8) {
                    return invalid_content(failure, "Frostbite attachment count exceeds the raster state");
                }
                for (std::size_t target = 0; target < profile[9]; ++target) {
                    if (state.blend(target)[4] > 15) {
                        return invalid_content(failure, "Frostbite color write mask exceeds four channels");
                    }
                }
            }
            return true;
        }

        /// @brief 字节码目录使用 GUID 文本顺序，前三个数值字段按小端读取。
        std::string stage_name(View id) {
            return std::format("shaders/bytecode/{:08x}-{:04x}-{:04x}-{}-{}",
                little<std::uint32_t>(id, 0),
                little<std::uint16_t>(id, 4),
                little<std::uint16_t>(id, 6),
                hex_bytes(id.subspan(8, 2)),
                hex_bytes(id.subspan(10, 6)));
        }

        /// @brief 排列直接引用的 RC2S 只有一个阶段。检查容器边界、阶段与 DXIL 位码范围。
        bool stage_container(View bytes, std::uint16_t kind, View &container) {
            if (bytes.size() < 36 || little<std::uint64_t>(bytes, 24) != 32 ||
                little<std::uint32_t>(bytes, 32) != 0x53324352u) {
                return false;
            }
            const auto length = little<std::uint32_t>(bytes, 12);
            if (length < 40 || !contains(bytes, 32, length)) {
                return false;
            }
            const View payload = bytes.subspan(32, length);
            constexpr std::array<std::uint8_t, 4> magic{'D', 'X', 'B', 'C'};
            const auto start = std::ranges::search(payload, magic).begin();
            const auto offset = static_cast<std::size_t>(start - payload.begin());
            if (offset < 4 || !contains(payload, offset, 32)) {
                return false;
            }
            const View dx = payload.subspan(offset);
            if (little<std::uint32_t>(payload, offset - 4) != dx.size() || little<std::uint32_t>(dx, 24) != dx.size()) {
                return false;
            }
            const auto count = little<std::uint32_t>(dx, 28);
            const auto header = 32 + std::uint64_t{count} * 4;
            if (header > dx.size()) {
                return false;
            }
            std::map<std::size_t, std::size_t> chunks;
            bool matched = false;
            for (std::size_t i = 0; i < count; ++i) {
                const std::size_t at = little<std::uint32_t>(dx, 32 + i * 4);
                if (at < header || !contains(dx, at, 8)) {
                    return false;
                }
                const auto size = little<std::uint32_t>(dx, at + 4);
                const auto end = at + 8 + size;
                const auto next = chunks.lower_bound(at);
                if (end > dx.size() || (next != chunks.end() && end > next->first) ||
                    (next != chunks.begin() && std::prev(next)->second > at)) {
                    return false;
                }
                chunks.emplace_hint(next, at, end);
                if (little<std::uint32_t>(dx, at) != 0x4c495844u) {
                    continue;
                }
                const View part = dx.subspan(at + 8, size);
                if (matched || size < 24 || little<std::uint16_t>(part, 2) != kind ||
                    std::uint64_t{little<std::uint32_t>(part, 4)} * 4 != size ||
                    little<std::uint32_t>(part, 8) != 0x4c495844u) {
                    return false;
                }
                const auto code = 8ull + little<std::uint32_t>(part, 16);
                const auto code_size = little<std::uint32_t>(part, 20);
                if (code < 24 || code_size < 4 || !contains(part, code, code_size) ||
                    little<std::uint32_t>(part, code) != 0xdec04342u) {
                    return false;
                }
                matched = true;
            }
            if (matched) {
                container = dx;
            }
            return matched;
        }
    }

    bool bind_material_parameters(const ExpressionShader &shader,
        std::span<const DepotParameter> parameters,
        std::vector<MaterialBinding> &output,
        diagnostics::Failure &failure) {
        std::vector<MaterialBinding> result;
        for (const auto &table : shader.bindings) {
            // 27309814，set1 的 t0 是实例缓冲，随后为武器的五张、载具的四张或人物、显示屏的一张图像，末项为软件流。
            const auto set1 =
                table.source == 0 && shader.shared.size() >= 40 ? little<std::uint64_t>(shader.shared, 32) : 0ull;
            // 带风人物在 t1 绑定风场，图案后移到 t2。
            const bool wind_character = set1 == 17866101826804321404ull || set1 == 6830938049322039053ull;
            // 徽章 t1 仍是 Depot 图案，t2..9 由人物原始覆盖包按身份单独解析。
            const bool patch = set1 == 11456225366959407416ull || set1 == 421061589477125065ull;
            const bool opaque_lens = set1 == 4919977693197398764ull;
            const auto maps = patch                                                   ? 9u
                : wind_character                                                      ? 2u
                : (set1 == 4277924972285240755ull || set1 == 11689505268512510020ull) ? 4u
                : (set1 == 48794438107141820ull || set1 == 7460374734334411085ull || set1 == 6027722710294438541ull ||
                      set1 == 16943033153722559071ull || set1 == 18384460643968038905ull)
                ? 1u
                : (set1 == 7639651311696075020ull || set1 == 15051231607923344285ull) ? 5u
                                                                                      : 0u;
            // 镜片的 t0 是开孔深度，t1 是实例缓冲，只有 t2 由 Depot 提供。t3 留空，t4 起是软件流。
            const bool lens = set1 == 9773030381710090838ull || set1 == 985225976449064339ull;
            const bool draw_images = table.source == 0 && table.category == 0 && !table.space && !table.register_base &&
                ((opaque_lens && table.capacity == 19 && table.identities.size() == 48 &&
                     hex_bytes(table.identities) ==
                         "93b0df4f54b2f3953dd584cc010061a8bcd369d33e4cf5d73dd584cc010064cc07dcf4adf1a9f33d3dd584cc10000f04") ||
                    (maps && table.capacity == 17 + maps && table.identities.size() == (2 + maps) * 16) ||
                    (lens && table.capacity == 20 && table.identities.size() == 64 &&
                        hex_bytes(table.identities) ==
                            "bfe8d822276e746d3dd584cc0100b71293b0df4f54b2f3953dd584cc010061a8"
                            "bcd369d33e4cf5d73dd584cc010064cc07dcf4adf1a9f33d3dd584cc10000f04"));
            if (table.source != 2 && !draw_images) {
                continue;
            }
            auto &binding = result.emplace_back();
            binding.table = table;
            const auto count = table.identities.size() / 16;
            if (table.category == 2 && table.capacity > 65536) {
                return invalid_content(failure, "Frostbite constant buffer exceeds the shader register limit");
            }
            binding.arguments.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                const auto row = table.mappings.subspan(i * 8, 8);
                if (draw_images) {
                    if (opaque_lens ? i != 1
                            : lens  ? i != 2
                                    : (i == 0 || i == maps + 1 || (wind_character && i == 1) || (patch && i > 1))) {
                        continue;
                    }
                    if (little<std::uint32_t>(row, 0) != i || row[6] != 3) {
                        return invalid_content(failure, "Frostbite draw texture layout differs from its native set");
                    }
                }
                auto &arg = binding.arguments.emplace_back();
                arg.identity = table.identities.subspan(i * 16, 16);
                arg.destination = little<std::uint32_t>(row, 0);
                arg.type = row[6];
                arg.auxiliary = row[7];
                if (little<std::uint16_t>(row, 4) != 0xffff || arg.destination >= table.capacity ||
                    !((table.category == 2 && arg.type == 10) ||
                        (table.category == 0 && (arg.type == 3 || arg.type == 4 || arg.type == 5 || arg.type == 7)))) {
                    return unavailable_content(failure, "Frostbite material binding has an unsupported destination");
                }
                for (const auto &field : parameters) {
                    if (!std::ranges::equal(field.header, arg.identity)) {
                        continue;
                    }
                    if (arg.present) {
                        return unavailable_content(failure, "Frostbite material input has duplicate identities");
                    }
                    arg.present = true;
                    arg.value = field.value;
                }
                if (!arg.present) {
                    continue;
                }
                if (table.category == 0) {
                    if (little<std::uint32_t>(arg.identity, 8) != depot_texture_parameter ||
                        (!arg.value.empty() && arg.value.size() != 32)) {
                        return invalid_content(failure, "Frostbite material texture reference has an invalid layout");
                    }
                    continue;
                }
                // 数组元素间保留原生 16 字节步长。末项后面的对齐字节不属于参数值。
                const auto end = i + 1 == count ? table.capacity : little<std::uint32_t>(table.mappings, (i + 1) * 8);
                if (end > table.capacity || arg.destination + arg.value.size() + arg.auxiliary != end) {
                    return invalid_content(failure, "Frostbite material constant size differs from the binding span");
                }
            }
            if (table.category == 2 && count && binding.arguments.front().destination == 0 &&
                std::ranges::all_of(binding.arguments, &MaterialBinding::Argument::present)) {
                binding.constants.resize(table.capacity);
                for (const auto &arg : binding.arguments) {
                    std::ranges::copy(arg.value, binding.constants.begin() + arg.destination);
                }
            }
        }
        output = std::move(result);
        return true;
    }

    /** @brief 以图中字段身份验证 b0，防止两种调度布局仅因寄存器相同而混用。
     * @note 27309814 单发射器写入见 RVA 039C8330..039C8446 与 039C98B0..039C99C0。
     */
    static bool emitter_constants(EmitterProgram &program, diagnostics::Failure &failure) {
        static constexpr EmitterConstant spawn[] = {
            {0xa8537b11, 0, 4}, {0x75a82939, 4, 4}, {0xac97627d, 8, 4}, {0x4c480655, 12, 4}, {0xedbc4e5a, 16, 32}};
        static constexpr EmitterConstant simulation[] = {{0xa8537b11, 0, 4},
            {0x75a82939, 4, 4},
            {0x621eae38, 8, 4},
            {0xac97627d, 12, 4},
            {0x4c480655, 16, 4},
            {0x7c75d0c0, 20, 4},
            {0x7c75d0c1, 24, 4},
            {0x7c75d0c2, 28, 4},
            {0x9947fb56, 32, 32}};
        std::ranges::sort(program.constants, {}, &EmitterConstant::offset);
        if ((program.constant_bytes == 48 && std::ranges::equal(program.constants, spawn)) ||
            (program.constant_bytes == 64 && std::ranges::equal(program.constants, simulation))) {
            return true;
        }
        return unavailable_content(failure, "Unsupported BF emitter dispatch constant layout");
    }

    /** @brief 仅接收 stage_container 已核验区块边界的 DXBC。对照发射器图与计算阶段的实际槽集合。 */
    static bool verify_emitter_bindings(View dx, EmitterProgram &program, diagnostics::Failure &failure) {
        View info;
        const auto chunks = little<std::uint32_t>(dx, 28);
        for (std::size_t i = 0; i < chunks; ++i) {
            const auto at = little<std::uint32_t>(dx, 32 + i * 4);
            if (little<std::uint32_t>(dx, at) != 0x30565350u) {
                continue;
            }
            if (!info.empty()) {
                return invalid_content(failure, "Duplicate BF emitter PSV0");
            }
            info = dx.subspan(std::size_t{at} + 8, little<std::uint32_t>(dx, at + 4));
            if (info.size() < 60 || little<std::uint32_t>(info, 0) != 48 || info[28] != 5 ||
                little<std::uint32_t>(info, 56) != 24) {
                return unavailable_content(failure, "Unsupported BF emitter compute PSV0 layout");
            }
        }
        if (info.empty()) {
            return invalid_content(failure, "Missing BF emitter PSV0");
        }
        for (std::size_t i = 0; i < 3; ++i) {
            program.threads[i] = little<std::uint32_t>(info, 40 + i * 4);
        }
        if (program.threads != std::array{64u, 1u, 1u}) {
            return unavailable_content(failure, "Unsupported BF emitter thread group");
        }
        const auto count = little<std::uint32_t>(info, 52);
        if (count > (info.size() - 60) / 24) {
            return invalid_content(failure, "Truncated BF emitter PSV0 bindings");
        }
        std::set<std::uint32_t> srvs, samplers, uavs;
        bool constants = false;
        for (std::size_t i = 0; i < count; ++i) {
            const auto row = info.subspan(60 + i * 24, 24);
            const auto type = little<std::uint32_t>(row, 0);
            const auto slot = little<std::uint32_t>(row, 8);
            if (little<std::uint32_t>(row, 4) != 0 || little<std::uint32_t>(row, 12) != slot) {
                return unavailable_content(failure, "Unsupported BF emitter register space or array");
            }
            if (type == 2 && !slot && !constants) {
                constants = true;
            } else if (type == 1) {
                samplers.insert(slot);
            } else if (type >= 3 && type <= 5) {
                if (slot == 4 && type != 5) {
                    return invalid_content(failure, "BF emitter properties must use a structured SRV");
                }
                srvs.insert(slot);
            } else if (type >= 6 && type <= 9) {
                if (!slot && type != 7) {
                    return invalid_content(failure, "BF emitter particles must use a raw UAV");
                }
                uavs.insert(slot);
            } else {
                return unavailable_content(failure, "Unsupported BF emitter resource type or constant register");
            }
        }
        if (!constants || program.srvs != srvs || program.samplers != samplers || program.uavs != uavs) {
            return invalid_content(failure, "BF emitter graph and compute shader bindings disagree");
        }
        return true;
    }

    bool ContentRead::emitter_program(
        const asset::AssetRef &owner, std::string_view rid, EmitterProgram &output, diagnostics::Failure &failure) {
        Body graph;
        if (!body(owner, "native:frostbite:res:78791c75", rid, graph, failure)) {
            return false;
        }
        EmitterProgram program;
        program.resource_id = rid;
        program.graph_asset = graph.ref.asset_id;
        const View bytes = graph.bytes;
        // 27309814。五表后紧接阶段 GUID，尾部逐表重复原始大小。
        constexpr std::array strides{12u, 8u, 6u, 8u, 8u};
        std::size_t at = 0;
        for (std::size_t i = 0; i < strides.size(); ++i) {
            if (!contains(bytes, at, 4)) {
                return invalid_content(failure, "Truncated BF emitter graph count");
            }
            const auto size = 4ull + std::uint64_t{little<std::uint32_t>(bytes, at)} * strides[i];
            if (size > 0xffffffffull || !contains(bytes, at, size)) {
                return invalid_content(failure, "BF emitter graph table exceeds resource");
            }
            // 表 0、3 共同声明只读资源。表 1 是常量字段，表 2 和表 4 分别声明采样器和可写资源。
            if (i == 1) {
                if (size != 44 && size != 76) {
                    return unavailable_content(failure, "Unsupported BF emitter constant field count");
                }
                for (std::size_t row = at + 4; row < at + size; row += strides[i]) {
                    program.constants.push_back({little<std::uint32_t>(bytes, row),
                        little<std::uint16_t>(bytes, row + 4),
                        little<std::uint16_t>(bytes, row + 6)});
                }
            } else {
                auto &slots = i == 2 ? program.samplers : i == 4 ? program.uavs : program.srvs;
                for (std::size_t row = at + 4; row < at + size; row += strides[i]) {
                    const auto slot = little<std::uint16_t>(bytes, row + (i == 2 ? 4 : 6));
                    if (!slots.insert(slot).second) {
                        return invalid_content(failure, "Duplicate BF emitter resource slot");
                    }
                    if ((i == 3 && slot == 4 && little<std::uint32_t>(bytes, row) != 0x21cf4eb2) ||
                        (i == 4 && !slot && little<std::uint32_t>(bytes, row) != 0x7b914111) || (i == 0 && slot == 4)) {
                        return unavailable_content(failure, "Unknown BF emitter properties or particle binding");
                    }
                }
            }
            program.table_sizes[i] = static_cast<std::uint32_t>(size);
            at += size;
        }
        if (bytes.size() - at != 48) {
            return unavailable_content(failure, "Unsupported BF emitter graph trailer");
        }
        for (std::size_t i = 0; i < strides.size(); ++i) {
            if (little<std::uint32_t>(bytes, at + 24 + i * 4) != program.table_sizes[i]) {
                return invalid_content(failure, "BF emitter graph table sizes disagree");
            }
        }
        if (!program.srvs.contains(4) || !program.uavs.contains(0)) {
            return invalid_content(failure, "Missing BF emitter properties or particle binding");
        }
        program.constant_bytes = little<std::uint32_t>(bytes, at + 20);
        if (!emitter_constants(program, failure)) {
            return false;
        }
        const auto name = stage_name(bytes.subspan(at, 16));
        program.uuid = name.substr(std::string_view("shaders/bytecode/").size());
        const ShaderResource *source;
        View code;
        if (!shader_resource(graph.ref, "native:frostbite:res:0e2b02f7", name, source, failure) ||
            !resource_body(*source, 0, code, failure)) {
            return false;
        }
        View dx;
        if (!stage_container(code, 5, dx)) {
            return invalid_content(failure, "BF emitter stage is not a compute shader");
        }
        if (!verify_emitter_bindings(dx, program, failure) ||
            !crypto::sha256(std::as_bytes(dx), program.stage_sha256, failure, stop())) {
            return false;
        }
        program.stage_asset = source->body.ref.asset_id;
        output = std::move(program);
        return true;
    }

    bool ContentRead::expression_shader(const asset::AssetRef &owner,
        std::uint64_t key,
        bool compute,
        ExpressionShader &result,
        diagnostics::Failure &failure) {
        ExpressionShader parsed;
        const auto resource = [&](std::string_view type, std::string_view prefix, std::uint64_t id, View &data) {
            const ShaderResource *source;
            const auto name = std::format("expressionshader/{}{}", prefix, id);
            return shader_resource(owner, type, name, source, failure) && resource_body(*source, id, data, failure);
        };
        const auto type = compute ? "native:frostbite:res:95ce62dd" : "native:frostbite:res:d489facb";
        if (!resource(type, "permutation", key, parsed.permutation)) {
            return false;
        }
        const auto bytes = parsed.permutation;
        const std::size_t first = compute ? 16 : 32;
        if ((bytes.size() != first + 16 && (compute || bytes.size() != first + 32)) ||
            little<std::uint64_t>(bytes, 8) != first || (!compute && little<std::uint64_t>(bytes, 24) != 0)) {
            return invalid_content(failure, "Frostbite permutation has invalid stage offsets");
        }
        const auto shared_type = compute ? "native:frostbite:res:879ba711" : "native:frostbite:res:250047b2";
        if (!resource(shared_type, "permutationshareddata/", little<std::uint64_t>(bytes, 0), parsed.shared)) {
            return false;
        }
        if (parsed.shared.size() < 64) {
            return invalid_content(failure, "Frostbite shared permutation header is incomplete");
        }
        if (!compute && !raster_state(parsed, failure)) {
            return false;
        }
        if (!compute &&
            !resource(
                "native:frostbite:res:7d98f632", "inputlayout/", little<std::uint64_t>(bytes, 16), parsed.layout)) {
            return false;
        }
        const auto binding = [&](std::size_t at, std::string_view type_id, std::string_view prefix, View &data) {
            const auto id = little<std::uint64_t>(parsed.shared, at);
            return !id || resource(type_id, prefix, id, data);
        };
        if (!binding(0, "native:frostbite:res:589bb36e", "passbinding/", parsed.pass) ||
            !binding(8, "native:frostbite:res:6a5be5db", "bindingsignature/", parsed.signature) ||
            !binding(56, "native:frostbite:res:a8957ed6", "rootslotinitdata/", parsed.root)) {
            return false;
        }
        for (std::size_t i = 0; i < parsed.sets.size(); ++i) {
            if (!binding(24 + i * 8, "native:frostbite:res:a19b025d", "bindingset/", parsed.sets[i])) {
                return false;
            }
        }
        for (auto at = first; at < bytes.size(); at += 16) {
            const auto index = (at - first) / 16;
            const auto id = bytes.subspan(at, 16);
            const auto name = stage_name(id);
            const ShaderResource *source;
            View body;
            if (!shader_resource(owner, "native:frostbite:res:0e2b02f7", name, source, failure) ||
                !resource_body(*source, 0, body, failure)) {
                return false;
            }
            const std::uint16_t kind = compute ? 5 : (index == 0 ? 1 : 0);
            if (!stage_container(body, kind, parsed.stages[index])) {
                return invalid_content(failure, "Frostbite shader container does not match its stage: " + name);
            }
            if (!crypto::sha256(std::as_bytes(parsed.stages[index]), parsed.stage_digests[index], failure, stop())) {
                return false;
            }
        }
        if (!append_table(parsed, parsed.sets[0], 2, failure) || !append_table(parsed, parsed.sets[1], 0, failure) ||
            !append_table(parsed, parsed.sets[2], 1, failure) || !append_table(parsed, parsed.pass, 3, failure)) {
            return false;
        }
        if (!compute) {
            const auto count = (little<std::uint32_t>(parsed.shared, 16) >> 4) & 3u;
            const auto at = little<std::uint64_t>(parsed.shared, 48);
            if (count > 2 || (count && !contains(parsed.shared, at, count * 16))) {
                return invalid_content(failure, "Frostbite collection records exceed raster shared data");
            }
            for (std::uint32_t n = 0; n < count; ++n) {
                const auto record = parsed.shared.subspan(at + 16 * n, 16);
                auto &collection = parsed.collections.emplace_back();
                collection.key = little<std::uint64_t>(record, 0);
                auto &table = collection.table;
                table.category = 2;
                table.range = record[8];
                table.slot = record[9];
                if (!resolve_range(parsed, table) || table.slot != 3 ||
                    (n && parsed.collections.front().table.range == table.range)) {
                    return invalid_content(failure, "Frostbite collection does not match a unique root range");
                }
            }
        }
        result = std::move(parsed);
        return true;
    }
}
