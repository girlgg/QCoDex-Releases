#include "depot.hpp"

#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <bit>

namespace qcodex::asset_readers::frostbite {
    namespace {
        /// @brief 只对前 N 个常量身份按位置表组装。尾部的条件身份不写入缓冲。
        bool pack_collection(
            View table, std::span<const DepotParameter> parameters, Bytes &output, diagnostics::Failure &failure) {
            const auto capacity = little<std::uint32_t>(table, 8);
            const auto count = little<std::uint16_t>(table, 12);
            const auto identities = little<std::uint64_t>(table, 16);
            const auto spans = little<std::uint64_t>(table, 24);
            if (!capacity || capacity > 65536 || !contains(table, identities, count * 16u) ||
                !contains(table, spans, count * 8u)) {
                return invalid_content(failure, "Frostbite parameter collection has invalid field tables");
            }
            Bytes constants(capacity);
            for (std::size_t n = 0; n < count; ++n) {
                const auto id = table.subspan(identities + 16 * n, 16);
                const auto start = little<std::uint32_t>(table, spans + 8 * n);
                const auto length = little<std::uint32_t>(table, spans + 8 * n + 4);
                const auto field = std::ranges::find_if(parameters, [&](const DepotParameter &parameter) {
                    return std::ranges::equal(parameter.header, id);
                });
                if (field == parameters.end() || field->value.size() != length || !contains(constants, start, length)) {
                    return unavailable_content(failure, "Frostbite collection base field does not match its span");
                }
                std::ranges::copy(field->value, constants.begin() + start);
            }
            output = std::move(constants);
            return true;
        }

        constexpr std::size_t record_size = 168;

        /// @brief 27309814 的 ShaderState 记录。切片全部借用当前状态库的正文，不跨读取批次保存。
        struct ShaderDecision {
            View identities, nodes, values, children, leaves;

            bool read(View body, View record, diagnostics::Failure &failure) {
                const auto array = [&](std::size_t field, std::size_t stride, View &out) {
                    const auto count = little<std::uint32_t>(record, field);
                    const auto offset = little<std::uint64_t>(record, field + 4);
                    const auto size = std::uint64_t{count} * stride;
                    if (!contains(body, offset, size)) {
                        return false;
                    }
                    out = body.subspan(offset, size);
                    return true;
                };
                if (!array(48, 16, identities) || !array(60, 6, nodes) || !array(72, 8, values) ||
                    !array(84, 2, children) || !array(96, 8, leaves) || values.size() / 8 != children.size() / 2 ||
                    leaves.empty() || (nodes.empty() && leaves.size() != 8)) {
                    return invalid_content(failure, "Frostbite ShaderState has inconsistent decision arrays");
                }
                for (std::size_t at = 0; at < nodes.size(); at += 6) {
                    const auto slot = little<std::uint16_t>(nodes, at);
                    const std::size_t first = little<std::uint16_t>(nodes, at + 2);
                    const auto end = first + little<std::uint16_t>(nodes, at + 4);
                    if (slot >= identities.size() / 16 || first == end || end > children.size() / 2) {
                        return invalid_content(failure, "Frostbite ShaderState condition or edge range is invalid");
                    }
                    for (auto edge = first; edge < end; ++edge) {
                        const auto target = little<std::uint16_t>(children, 2 * edge);
                        if ((target & 0x8000u) != 0) {
                            if ((target & 0x7fffu) >= leaves.size() / 8) {
                                return invalid_content(failure, "Frostbite ShaderState leaf is outside the table");
                            }
                        } else if (target <= at / 6 || target >= nodes.size() / 6) {
                            return invalid_content(failure, "Frostbite ShaderState child must be a later node");
                        }
                    }
                }
                return true;
            }

            /// @brief 按声明槽读取有效的比较键，缺失或没有相等边时不选择任何叶。
            std::optional<std::uint16_t> select(std::span<const std::optional<std::uint64_t>> slots,
                std::uint16_t &last_slot,
                std::optional<std::size_t> transform_slot,
                std::optional<std::size_t> bone_slot,
                std::optional<std::size_t> gi_slot,
                const MeshShaderConditions &mesh,
                ShaderSelection &selection) const {
                if (nodes.empty()) {
                    return 0;
                }
                std::size_t at = 0;
                for (;;) {
                    const auto slot = little<std::uint16_t>(nodes, at);
                    last_slot = slot;
                    if (slot == gi_slot) {
                        selection.primary_gi = mesh.primary_gi;
                    }
                    if (slot == bone_slot) {
                        selection.bones_per_vertex = mesh.bones_per_vertex;
                    }
                    if (slot >= slots.size() || !slots[slot]) {
                        return {};
                    }
                    std::size_t edge = little<std::uint16_t>(nodes, at + 2);
                    const auto end = edge + little<std::uint16_t>(nodes, at + 4);
                    while (edge < end && little<std::uint64_t>(values, 8 * edge) != *slots[slot]) {
                        ++edge;
                    }
                    if (edge == end) {
                        return {};
                    }
                    if (slot == transform_slot) {
                        selection.transform_condition = identities.subspan(std::size_t{slot} * 16, 16);
                    }
                    const auto target = little<std::uint16_t>(children, 2 * edge);
                    if ((target & 0x8000u) != 0) {
                        return static_cast<std::uint16_t>(target & 0x7fffu);
                    }
                    at = std::size_t{target} * 6;
                }
            }
        };

        /** @brief 按 27309814 ShaderState 的原始输入、输出和函数键核验 GI 条件回调。
         * @note 50cfb56 的无照明数据路径请求 0，4fd48e0 按输入索引复制四字节。
         *       有世界光照贴图时必须由视图提供具体请求值。
         */
        bool primary_gi_callback(View body, View record, View identity) {
            static constexpr std::array<std::uint8_t, 16> output{
                0xfc, 0x5b, 0x60, 0x22, 0xdd, 0xa3, 0x33, 0xe4, 0xb9, 0x1a, 0x38, 0x53, 0x01, 0x00, 0xab, 0x5a};
            if (!std::ranges::equal(identity, output) || little<std::uint32_t>(record, 124) != 1 ||
                little<std::uint32_t>(record, 136) != 1) {
                return false;
            }
            static constexpr std::array<std::uint8_t, 16> request{
                0x8e, 0x71, 0x38, 0x88, 0x36, 0xe4, 0xa3, 0x3c, 0xb9, 0x1a, 0x38, 0x53, 0x01, 0x00, 0xdd, 0x66};
            const auto input = little<std::uint64_t>(record, 128);
            const auto entry = little<std::uint64_t>(record, 140);
            if (!contains(body, input, 16) || !contains(body, entry, 32) ||
                !std::ranges::equal(body.subspan(input, 16), request) ||
                !std::ranges::equal(body.subspan(entry, 16), output) || little<std::uint64_t>(body, entry + 24) != 0) {
                return false;
            }
            const auto callback = little<std::uint64_t>(body, entry + 16);
            return contains(body, callback, 16) && little<std::uint64_t>(body, callback) == 0x0e35f3d55efbf820ull &&
                little<std::uint64_t>(body, callback + 8) == 0;
        }

        /// @brief EXE 643723a 与 643744e 的单字节与四字节混合，种子为声明身份首八字节。
        std::uint64_t condition_key(View identity, std::uint32_t value, std::size_t width) {
            auto h =
                (little<std::uint64_t>(identity, 0) + 0x62992fc1u) * 0xd6d018f5u + std::uint64_t{value} * 0x30bc5b29u;
            h ^= std::rotr(h, width == 1 ? 37 : 26) * 0xa2aa033bu;
            h = (h ^ std::rotr(h, 28)) * 0xd6d018f5u;
            return h ^ std::rotr(h, 29);
        }

    }

    bool ContentRead::shader_resource(const asset::AssetRef &owner,
        std::string_view type,
        std::string_view name,
        const ShaderResource *&output,
        diagnostics::Failure &failure) {
        if (stop().stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        auto key = std::tuple{owner.source_path, owner.object_key, std::string(type), std::string(name)};
        auto found = shader_resources.find(key);
        if (found == shader_resources.end()) {
            ShaderResource source;
            if (!named_body(owner, {type}, name, source.body, failure) ||
                !crypto::sha256(std::as_bytes(std::span(source.body.bytes)), source.sha256, failure, stop())) {
                return false;
            }
            found = shader_resources.try_emplace(std::move(key), std::move(source)).first;
        }
        output = &found->second;
        return true;
    }

    bool ContentRead::index_shader_state(ShaderStateIndex &output, diagnostics::Failure &failure) const {
        Bytes meta;
        if (!decode_resmeta(output.file.location.metadata, meta, failure)) {
            return false;
        }
        const View bytes = output.file.bytes;
        if (meta.size() != 16 || bytes.size() < 32 || little<std::uint32_t>(meta, 12) ||
            little<std::uint64_t>(bytes, 4) != 32) {
            return unavailable_content(failure, "Frostbite ShaderState has an unverified source layout");
        }
        output.body_size = little<std::uint32_t>(meta, 0);
        const auto inline_offset = std::uint64_t{output.body_size} + little<std::uint32_t>(meta, 4);
        const auto inline_size = little<std::uint32_t>(meta, 8);
        output.records = little<std::uint32_t>(bytes, 0);
        if (inline_offset + inline_size != bytes.size() || inline_size < 4 ||
            std::uint64_t{output.records} * record_size + 32 > output.body_size) {
            return invalid_content(failure, "Frostbite ShaderState tables exceed their source ranges");
        }
        auto at = static_cast<std::size_t>(inline_offset) + 4;
        const auto entries = little<std::uint32_t>(bytes, at - 4);
        if (entries > (bytes.size() - at) / 12) {
            return invalid_content(failure, "Frostbite ShaderState inline entry is truncated");
        }
        output.entries.reserve(entries);
        for (std::uint32_t n = 0; n < entries; ++n) {
            if (stop().stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (!contains(bytes, at, 12)) {
                return invalid_content(failure, "Frostbite ShaderState inline entry is truncated");
            }
            const auto key = little<std::uint64_t>(bytes, at);
            const auto count = little<std::uint32_t>(bytes, at + 8);
            at += 12;
            const auto size = std::uint64_t{count} * 4;
            if (!contains(bytes, at, size)) {
                return invalid_content(failure, "Frostbite ShaderState inline indices are truncated");
            }
            const auto [entry, inserted] = output.entries.try_emplace(key, std::pair{at, count});
            if (!inserted) {
                entry->second.reset();
            }
            at += static_cast<std::size_t>(size);
        }
        return at == bytes.size() ||
            invalid_content(failure, "Frostbite ShaderState inline table leaves undeclared trailing bytes");
    }

    std::filesystem::path shader_toc(const asset::AssetRef &owner, const std::filesystem::path &root) {
        // 基础安装与更新包的原始 Data 下，game TOC 的路径前缀对应同名 ShaderState 库。
        const auto source_path = io::path_key(owner.source_path);
        const auto installation = io::path_key(root);
        const auto in_installation = source_path.lexically_relative(installation);
        auto directory = source_path.parent_path();
        while (directory != directory.root_path() && directory.filename() != L"data") {
            directory = directory.parent_path();
        }
        auto relative = source_path.lexically_relative(directory / L"win32");
        if (in_installation.empty() || *in_installation.begin() == L".." || directory.filename() != L"data" ||
            relative.empty() || *relative.begin() == L".." || relative.extension() != L".toc") {
            return {};
        }
        return relative;
    }

    bool ContentRead::shader_group(const asset::AssetRef &owner,
        std::uint64_t material_key,
        const ShaderStateIndex *&output,
        View &records,
        diagnostics::Failure &failure,
        bool *key_absent) {
        if (stop().stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto explicit_state = owner.type_id == shader_state_type;
        const auto scope =
            std::tuple{owner.source_path, owner.object_key, explicit_state ? owner.asset_id : std::string{}};
        auto cached = shader_states.find(scope);
        if (cached == shader_states.end()) {
            ShaderStateIndex index;
            if (explicit_state) {
                if (!root(owner, index.file, failure)) {
                    return false;
                }
            } else {
                auto relative = shader_toc(owner, installation_root());
                if (relative.empty() || *relative.begin() != L"game") {
                    return unavailable_content(
                        failure, "Frostbite material has no verified game TOC ShaderState route");
                }
                std::string uri;
                if (!io::encode_path(relative.replace_extension(), uri, failure)) {
                    return false;
                }
                std::ranges::replace(uri, '\\', '/');
                uri += "_win32_shaderstate_db";
                if (!named_body(owner, {shader_state_type}, uri, index.file, failure)) {
                    return false;
                }
            }
            if (!index_shader_state(index, failure)) {
                return false;
            }
            cached = shader_states.try_emplace(scope, std::move(index)).first;
        }
        const auto &state = cached->second;
        const auto found = state.entries.find(material_key);
        if (found == state.entries.end()) {
            if (key_absent) {
                *key_absent = true;
            }
            return unavailable_content(failure, "Frostbite material key is absent from the original ShaderState");
        }
        if (!found->second) {
            return invalid_content(failure, "Frostbite ShaderState repeats a material key");
        }
        const auto [offset, count] = *found->second;
        if (count == 0) {
            return unavailable_content(failure, "Frostbite ShaderState material has no technique records");
        }
        records = View(state.file.bytes).subspan(offset, std::size_t{count} * 4);
        output = &state;
        return true;
    }

    bool ContentRead::select_shaders(const asset::AssetRef &owner,
        std::uint64_t material_key,
        std::span<const DepotParameter> inputs,
        const MeshShaderConditions &mesh,
        std::vector<ShaderSelection> &output,
        bool &key_absent,
        diagnostics::Failure &failure) {
        key_absent = false;
        const ShaderStateIndex *state;
        View records;
        if (!shader_group(owner, material_key, state, records, failure, &key_absent)) {
            return false;
        }
        const auto body = View(state->file.bytes).first(state->body_size);
        std::vector<ShaderSelection> selected;
        struct CollectionBase {
            const ShaderResource *table = nullptr;
            std::vector<DepotParameter> fields;
        };
        std::map<std::uint64_t, CollectionBase> collections;
        const auto load = [&](std::uint64_t key) -> const CollectionBase * {
            auto [entry, inserted] = collections.try_emplace(key);
            auto &base = entry->second;
            if (inserted && !parameter_defaults(*this, key, state->file.ref, base.table, base.fields, failure)) {
                return nullptr;
            }
            return &base;
        };
        for (std::size_t at = 0; at < records.size(); at += 4) {
            if (stop().stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto &item = selected.emplace_back();
            item.record = little<std::uint32_t>(records, at);
            if (item.record >= state->records) {
                return invalid_content(failure, "Frostbite ShaderState refers to an absent technique record");
            }
            const auto record = body.subspan(32 + std::size_t{item.record} * record_size, record_size);
            item.technique = little<std::uint64_t>(record, 0);
            if (record[8] != 1 && record[8] != 3) {
                return unavailable_content(failure, "Frostbite ShaderState stage class is unsupported");
            }
            item.compute = record[8] == 3;
            ShaderDecision decision;
            if (!decision.read(body, record, failure)) {
                return false;
            }
            const auto collection_count = little<std::uint32_t>(record, 108);
            const auto collection_offset = little<std::uint64_t>(record, 112);
            if (!contains(body, collection_offset, std::uint64_t{collection_count} * 8)) {
                return invalid_content(failure, "Frostbite ShaderState collection list exceeds its body");
            }
            std::optional<std::size_t> transform_slot, bone_slot, gi_slot;
            const auto &mirrored_transform = mesh.mirrored_transform;
            std::vector<std::optional<std::uint64_t>> slots(decision.identities.size() / 16);
            for (std::size_t i = 0; i < slots.size(); ++i) {
                const auto identity = decision.identities.subspan(i * 16, 16);
                const auto matches = [&](const DepotParameter &field) {
                    return std::ranges::equal(field.header, identity);
                };
                // 27309814 RVA 916a480，Mesh:MirroredTransform 为单字节条件。按实际放置求值。
                static constexpr std::array<std::uint8_t, 16> mirrored{
                    0x25, 0xaf, 0x7a, 0x7b, 0x95, 0xe2, 0x38, 0x7f, 0x88, 0x7d, 0xab, 0xcf, 0x01, 0x00, 0x72, 0xff};
                if (mirrored_transform && std::ranges::equal(identity, mirrored)) {
                    slots[i] = condition_key(identity, *mirrored_transform, 1);
                    transform_slot = i;
                    continue;
                }
                // 27309814 RVA 916a548，条件类型 b13ddf8。只有区段提供了原值才可比较。
                static constexpr std::array<std::uint8_t, 16> bones{
                    0xf8, 0x47, 0x64, 0x58, 0xdc, 0xf6, 0x56, 0xb4, 0x84, 0x36, 0x94, 0x14, 0x01, 0x00, 0x5e, 0xd1};
                if (mesh.bones_per_vertex && std::ranges::equal(identity, bones)) {
                    slots[i] = condition_key(identity, *mesh.bones_per_vertex, 1);
                    bone_slot = i;
                    continue;
                }
                if (primary_gi_callback(body, record, identity)) {
                    gi_slot = i;
                    slots[i] = condition_key(identity, mesh.primary_gi, 4);
                    continue;
                }
                const auto local = std::ranges::find_if(inputs, matches);
                View bytes;
                if (local != inputs.end()) {
                    bytes = local->value;
                } else {
                    for (std::size_t j = 0; j < collection_count; ++j) {
                        const auto key = little<std::uint64_t>(body, collection_offset + j * 8);
                        const auto base = load(key);
                        if (!base) {
                            return false;
                        }
                        if (!base->table) {
                            continue;
                        }
                        // 声明表尾部的条件字段只有身份，不占常量缓冲寄存器。
                        const View table = base->table->body.bytes;
                        const auto offset = little<std::uint64_t>(table, 16);
                        const auto constants = little<std::uint16_t>(table, 12);
                        const auto conditions = little<std::uint16_t>(table, 14);
                        if (!contains(table, offset, std::size_t{16} * (constants + conditions))) {
                            return invalid_content(failure, "Frostbite collection condition headers are truncated");
                        }
                        for (std::size_t n = constants; n < constants + conditions; ++n) {
                            if (!std::ranges::equal(table.subspan(offset + 16 * n, 16), identity)) {
                                continue;
                            }
                            const auto field = std::ranges::find_if(base->fields, matches);
                            if (field != base->fields.end()) {
                                if (!bytes.empty()) {
                                    return unavailable_content(
                                        failure, "Frostbite condition has multiple collection sources");
                                }
                                bytes = field->value;
                                item.collection_defaults.emplace_back(identity);
                            }
                        }
                    }
                }
                if (bytes.size() == 1 || bytes.size() == 4) {
                    const auto value = bytes.size() == 1 ? bytes[0] : little<std::uint32_t>(bytes, 0);
                    slots[i] = condition_key(identity, value, bytes.size());
                } else if (bytes.empty() && local == inputs.end()) {
                    // 27309814 RVA 81a19d0 / 5f3866a 的 LodFadeState_None 与 93a58f0 的 Gi:TerrainProjectLightMaps。
                    static constexpr std::array<std::uint8_t, 16> fade{
                        0xed, 0x82, 0x1, 0x23, 0xf9, 0xbc, 0xfa, 0x98, 0xdd, 0x7d, 0xbf, 0x62, 0x1, 0x0, 0x48, 0x31};
                    static constexpr std::array<std::uint8_t, 16> projection{
                        0x3c, 0xd5, 0xff, 0x1f, 0x75, 0xb4, 0x62, 0x1c, 0x88, 0x7d, 0xab, 0xcf, 0x1, 0x0, 0xc3, 0x29};
                    // 27309814 RVA 9479ac8 与 916a560。视口在顶点阶段读取当前和历史矩阵，
                    // 仅已匹配计算蒙皮的分段提供预变形位置和历史流。
                    static constexpr std::array<std::uint8_t, 16> previous_position{
                        0xb9, 0x76, 0x5b, 0x44, 0x2b, 0x99, 0xf7, 0x3d, 0x88, 0x7d, 0xab, 0xcf, 0x01, 0x00, 0x28, 0x04};
                    static constexpr std::array<std::uint8_t, 16> skinned_as_rigid{
                        0x20, 0x6b, 0x4a, 0x50, 0x34, 0xdd, 0x75, 0xfa, 0x88, 0x7d, 0xab, 0xcf, 0x01, 0x00, 0xea, 0x21};
                    const bool lod = std::ranges::equal(identity, fade);
                    if (lod || std::ranges::equal(identity, projection) ||
                        std::ranges::equal(identity, previous_position) ||
                        std::ranges::equal(identity, skinned_as_rigid)) {
                        const bool enabled = mesh.predeformed &&
                            (std::ranges::equal(identity, previous_position) ||
                                std::ranges::equal(identity, skinned_as_rigid));
                        slots[i] = condition_key(identity, enabled, lod ? 4 : 1);
                        (enabled ? item.view_one_conditions : item.view_zero_conditions).emplace_back(identity);
                    }
                }
            }
            std::uint16_t last_slot = 0;
            item.leaf = decision.select(slots, last_slot, transform_slot, bone_slot, gi_slot, mesh, item);
            item.mirrored = !item.transform_condition.empty() && mirrored_transform.value_or(false);
            if (!item.leaf) {
                item.unresolved_identity = decision.identities.subspan(std::size_t{last_slot} * 16, 16);
                item.unmatched_value = slots[last_slot];
                continue;
            }
            item.permutation = little<std::uint64_t>(decision.leaves, std::size_t{*item.leaf} * 8);
            if (!item.permutation) {
                return invalid_content(failure, "Frostbite ShaderState selected a null program");
            }
            if (!expression_shader(state->file.ref, item.permutation, item.compute, item.shader, failure) ||
                !bind_material_parameters(item.shader, inputs, item.material_bindings, failure)) {
                return false;
            }
            for (auto &collection : item.shader.collections) {
                const auto base = load(collection.key);
                if (!base) {
                    return false;
                }
                if (!base->table || !little<std::uint16_t>(base->table->body.bytes, 12)) {
                    continue;
                }
                if (!pack_collection(base->table->body.bytes, base->fields, collection.base, failure)) {
                    return false;
                }
            }
        }
        output = std::move(selected);
        return true;
    }

    bool ContentRead::material_permutations(const asset::AssetRef &owner,
        std::uint64_t material_key,
        std::uint64_t technique,
        std::set<std::uint64_t> &permutations,
        asset::AssetRef &state_owner,
        diagnostics::Failure &failure) {
        const ShaderStateIndex *group;
        View records;
        if (!shader_group(owner, material_key, group, records, failure)) {
            return false;
        }
        const auto &state = *group;
        std::set<std::uint64_t> selected;
        const View bytes = state.file.bytes;
        for (std::size_t at = 0; at < records.size(); at += 4) {
            if (stop().stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto index = little<std::uint32_t>(records, at);
            if (index >= state.records) {
                return invalid_content(failure, "Frostbite ShaderState refers to an absent technique record");
            }
            const auto record = bytes.subspan(32 + std::size_t{index} * record_size, record_size);
            if (little<std::uint64_t>(record, 0) != technique) {
                continue;
            }
            ShaderDecision decision;
            if (!decision.read(bytes.first(state.body_size), record, failure)) {
                return false;
            }
            for (std::size_t j = 0; j < decision.leaves.size(); j += 8) {
                const auto value = little<std::uint64_t>(decision.leaves, j);
                if (!value) {
                    return invalid_content(failure, "Frostbite ShaderState contains a null terminal program");
                }
                selected.insert(value);
            }
        }
        if (selected.empty()) {
            return unavailable_content(failure, "Frostbite material technique is absent from the original ShaderState");
        }
        permutations = std::move(selected);
        state_owner = state.file.ref;
        return true;
    }
}
