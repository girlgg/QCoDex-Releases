#include "ebx.hpp"
#include "depot.hpp"

#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <cstring>
#include <format>

namespace qcodex::asset_readers::frostbite {
    bool display_descriptor(ContentRead &read,
        const asset::AssetRef &asset,
        const Ebx &ebx,
        std::size_t object,
        DisplayDescriptor &output,
        diagnostics::Failure &failure) {
        if (ebx.objects.empty() || object != ebx.object(0) || ebx.type(object) != "46f01e18110918abf9cb0f251c904c17" ||
            ebx.signature(object) != "b3745f8e") {
            return invalid_content(failure, "BF screen render target does not match the referenced root");
        }
        std::string key;
        Body resource;
        if (!ebx.resource(object + 32, key, failure) ||
            !read.body(asset, "native:frostbite:res:41d57e10", key, resource, failure)) {
            return false;
        }
        if (resource.bytes.size() != 36) {
            return unavailable_content(failure, "BF screen render target descriptor layout is unverified");
        }
        output = {resource.ref.asset_id,
            little<std::uint32_t>(resource.bytes, 16),
            little<std::uint32_t>(resource.bytes, 20)};
        return true;
    }

    bool DepotView::parse(View bytes, std::string_view resmeta, diagnostics::Failure &failure) {
        Bytes meta;
        if (!decode_resmeta(resmeta, meta, failure)) {
            return false;
        }
        if (meta.size() != 16 || little<std::uint32_t>(meta, 8) != 0x01190003) {
            return unavailable_content(failure, "Frostbite ShaderBlockDepot ResMeta revision is unsupported");
        }
        const auto size = little<std::uint32_t>(meta, 0);
        const auto relocation_size = little<std::uint32_t>(meta, 4);
        if (size < 16 || std::uint64_t{size} + relocation_size != bytes.size() || relocation_size % 4) {
            return invalid_content(failure, "ShaderBlockDepot body or relocation extent differs from ResMeta");
        }
        const auto table_at = little<std::uint64_t>(bytes, 0);
        const auto table_size = std::uint64_t{little<std::uint32_t>(meta, 12)} * 16;
        if (!contains(bytes.first(size), table_at, table_size)) {
            return invalid_content(failure, "ShaderBlockDepot key table exceeds the body");
        }
        body = bytes.first(size);
        table = body.subspan(table_at, table_size);
        relocations = bytes.subspan(size, relocation_size);
        return true;
    }

    bool DepotView::entry(std::size_t ordinal, DepotEntry &output, diagnostics::Failure &failure) const {
        if (ordinal >= count()) {
            return invalid_content(failure, "ShaderBlockDepot entry is outside the original key table");
        }
        const auto at = ordinal * 16;
        const auto descriptor = little<std::uint64_t>(table, at + 8);
        if (!contains(body, descriptor, 24)) {
            return invalid_content(failure, "ShaderBlockDepot descriptor exceeds the body");
        }
        const auto payload = little<std::uint64_t>(body, descriptor);
        const auto length = little<std::uint64_t>(body, descriptor + 16);
        if (length < 4 || !contains(body, payload, length)) {
            return invalid_content(failure, "ShaderBlockDepot parameter payload exceeds the body");
        }
        output = {
            little<std::uint64_t>(table, at), static_cast<std::size_t>(descriptor), body.subspan(payload, length)};
        return true;
    }

    bool depot_parameters(View bytes, std::vector<DepotParameter> &output, diagnostics::Failure &failure) {
        constexpr std::pair<std::uint32_t, unsigned> widths[]{{0x14a0b1c1, 4},
            {0x25f81af1, 12},
            {0x34791132, 4},
            {0x390bb649, 4},
            {0x39ab6941, 8},
            {0x48ecee3e, 4},
            {0x56403cba, 4},
            {0x56b8d054, 4},
            {0x65163e5c, 4},
            {0x68b06dfb, 4},
            {0x6f07e870, 4},
            {0x80f40524, 4},
            {0x8182bee2, 4},
            {0xa08d014b, 4},
            {0xa1c34f4a, 4},
            {0xbb4b3d1c, 4},
            {0xdef2e1a5, 16},
            {0xf682b971, 4}};
        if (bytes.size() < 4) {
            return invalid_content(failure, "ShaderBlockDepot parameter payload has no record count");
        }
        const auto count = little<std::uint32_t>(bytes, 0);
        if (count > (bytes.size() - 4) / 17) {
            return invalid_content(failure, "ShaderBlockDepot parameter count exceeds its payload");
        }
        std::vector<DepotParameter> result;
        result.reserve(count);
        std::size_t at = 4;
        for (std::size_t n = 0; n < count; ++n) {
            if (!contains(bytes, at, 17)) {
                return invalid_content(failure, "ShaderBlockDepot parameter header is truncated");
            }
            DepotParameter parameter;
            parameter.header = bytes.subspan(at, 16);
            const auto flags = little<std::uint16_t>(parameter.header, 12);
            at += 16;
            std::uint64_t size;
            if (parameter.type() == depot_texture_parameter) {
                const auto present = bytes[at];
                if (present > 1 || flags != 1) {
                    return invalid_content(failure, "ShaderBlockDepot Texture reference flags are inconsistent");
                }
                parameter.control = bytes.subspan(at, 1);
                ++at;
                size = present * 32u;
            } else {
                const auto width =
                    std::ranges::find(widths, parameter.type(), &std::pair<std::uint32_t, unsigned>::first);
                if (width == std::end(widths)) {
                    return unavailable_content(failure, "ShaderBlockDepot parameter type has no verified layout");
                }
                if (!contains(bytes, at, 4)) {
                    return invalid_content(failure, "ShaderBlockDepot parameter has no element count");
                }
                const auto elements = little<std::uint32_t>(bytes, at);
                if ((flags & 0x7fffu) != elements) {
                    return invalid_content(failure, "ShaderBlockDepot parameter flags differ from its element count");
                }
                parameter.control = bytes.subspan(at, 4);
                at += 4;
                size = elements ? (std::uint64_t{elements} - 1) * 16 + width->second : 0;
            }
            if (!contains(bytes, at, size)) {
                return invalid_content(failure, "ShaderBlockDepot parameter value exceeds its payload");
            }
            parameter.value = bytes.subspan(at, size);
            result.push_back(parameter);
            at += size;
        }
        if (at != bytes.size()) {
            return invalid_content(failure, "ShaderBlockDepot parameters leave undeclared trailing bytes");
        }
        output = std::move(result);
        return true;
    }

    /** @brief 读取已核验的集合声明与基础参数。未知集合返回空表，不尝试按名称推断。 */
    bool parameter_defaults(ContentRead &read,
        std::uint64_t key,
        const asset::AssetRef &owner,
        const ShaderResource *&table,
        std::vector<DepotParameter> &fields,
        diagnostics::Failure &failure) {
        struct CollectionSource {
            std::uint64_t key;
            std::string_view name, depot, table_id, depot_id, table_digest, depot_digest;
        };
        // Build 27309814，分别核对集合键、两项 RES 身份及解包正文。
        static constexpr CollectionSource sources[]{
            {0xfd81291dc4db2707ull,
                "common/fx/emittergraph/_expressionshaders/sharedparams/categories/spc_effectscommon",
                "shaderblockdepot_spc_3364ce7e-46a7-4eb6-92d4-d7fe5a43ef7b",
                "0xeabdafe0ce2f5575",
                "0x4dcd7706a541adc9",
                "f0dfa568a3015052209e4a251ca4fc5497bc1e9b42c3f666e8559a1ede836e4e",
                "96c28cdfe2538b7806dabf5493173ed69d6ec0681e1378c7d790cc9d4499a1a3"},
            {0xd2a095efabc305b2ull,
                "common/shaders/shaderparametercollection/character/spc_character",
                "shaderblockdepot_spc_e346f018-e892-4668-a81a-373e2f06f50a",
                "0x9f11279b72557d47",
                "0xbed3a410c3bedabf",
                "e3efe045899f8bb633f237a1c6b16425d92727cc0a8cee6188d949ccae398684",
                "a66ceb9af2183dab1697145ad6b0d305468ec0de222c02a7d89a172194a3d598"},
            {0x2d37208ddba388e2ull,
                "common/shaders/shaderparametercollection/lighting/spc_lighting",
                "shaderblockdepot_spc_425ce0cf-0296-4b3b-82be-e37fcc833caf",
                "0x40d966b4fa143da7",
                "0xfaf40cc873365449",
                "73c64ddb7a4849a80f5909ebea02fa67b5f4dd6df8f0bee16991903c51a3c07d",
                "21a61a29a28a7bc67c50f2fb52d0c7993ed33a0006ee44815fcf7bba30faf2df"},
            {global_color_collection,
                "common/shaders/shaderparametercollection/common/spc_globalparameters",
                "shaderblockdepot_spc_4d73b8f7-0819-4093-b368-f6c3db3a0e42",
                "0xb1eb0722c5a767db",
                "0x05c3f05a80ed1eef",
                "90f7d592db238f1957bfe533fa0e15e0c3b431d22f84acbeb2eb4e93e93a11fd",
                "fa5eba71f141f8e3835b75d46c48b8afe49cef19c489bbdbe4ea5a6eb7c259ea"},
            {0x497985c7a3180335ull,
                "common/shaders/shaderparametercollection/spc_materialtype",
                "shaderblockdepot_spc_639df115-68d7-4cd9-9cdb-bad6ddf4f158",
                "0xb715527dc8f3cc85",
                "0x477df67371dee3d1",
                "3f06a7d202ef79f372c0cf5c0f453393dd1690a5d15443988a5ed6913a268bec",
                "88bcb6ec87529f625438ee97a805e5a6c8db00a556540e5f35270b81af477a0a"},
            {0x64317a15628d794dull,
                "common/shaders/shaderparametercollection/hardware/spc_hardware",
                "shaderblockdepot_spc_cc46bc06-f8c2-438e-8a6a-d9c930f38fbb",
                "0x9c95179e66263745",
                "0x3a8453bfe86816eb",
                "ffa73c610a5ed1ba08a1b52714372c2b526db43bdbca6bb242a986fcb4549e7b",
                "941357115c3219611f9f9ec01c6eefa6720469cd17d8a607bdb4b6ac3eb35a83"},
            {0x9a101b8c4cadf4c1ull,
                "common/shaders/shaderparametercollection/spc_shaderoptions",
                "shaderblockdepot_spc_27c0cfe9-b4af-49d3-a21c-1b342a7235d4",
                "0x45aa7543245cb6d5",
                "0x3c418cc7f8dee9bd",
                "b4cca734fc8de61a97c17ce9e592c6c536eeca81321fff4d47b81f9c0c2c45d0",
                "16296af4ee82b5f2937aa2084a10e326b7d136ecdb14d2931c7ac1429e0915a9"}};
        const auto source = std::ranges::find(sources, key, &CollectionSource::key);
        if (source == std::end(sources)) {
            table = nullptr;
            fields.clear();
            return true;
        }
        const ShaderResource *defaults;
        if (!read.shader_resource(owner, "native:frostbite:res:f434940d", source->name, table, failure) ||
            !read.shader_resource(table->body.ref, depot_type, source->depot, defaults, failure)) {
            return false;
        }
        if (table->sha256 != source->table_digest || table->body.ref.native_key != source->table_id ||
            defaults->sha256 != source->depot_digest || defaults->body.ref.native_key != source->depot_id) {
            return unavailable_content(failure, "Frostbite parameter collection has unverified defaults");
        }
        DepotView depot;
        DepotEntry entry;
        if (!depot.parse(defaults->body.bytes, defaults->body.location.metadata, failure) ||
            !depot.entry(0, entry, failure)) {
            return false;
        }
        const View bytes = table->body.bytes;
        if (entry.key != key || bytes.size() < 32 || little<std::uint64_t>(bytes, 0) != entry.key) {
            return invalid_content(failure, "Frostbite parameter collection does not match its source defaults");
        }
        return depot_parameters(entry.parameters, fields, failure);
    }

    namespace {
        /** @brief 84689a1a 按 Color0.B 读取的四组选项。原始 Set1/Set2 与 SPO 使用相同的完整参数标识。 */
        struct CharacterPatchBinding {
            std::string_view enabled, color, normal;
        };
        constexpr CharacterPatchBinding character_patch_bindings[]{
            {"b3b7820f5dcc614e4a4fc3a1018029b0",
                "3feadd523507b4583dd584cc0100d385",
                "102f3160edb44b593dd584cc0100d385"},
            {"5b28a9756558604e4a4fc3a1018029b0",
                "dbc0eb37e2a955f53dd584cc0100d485",
                "582982c517f1aaf53dd584cc0100d485"},
            {"54d510a891f0634e4a4fc3a1018029b0",
                "81b913cf02c476713dd584cc0100d485",
                "88f5b213a1b609713dd584cc0100d485"},
            {"82a1d9e106b0624e4a4fc3a1018029b0",
                "395439f36eaa17cc3dd584cc0100d185",
                "9b0bfb6b9b0568cd3dd584cc0100d185"},
        };

    }

    bool material_depot(const asset::AssetRef &ref) {
        return ref.type_id == depot_type;
    }

    bool read_material(ContentRead &read,
        const asset::AssetRef &ref,
        const asset::MaterialReadOptions &options,
        asset::SourceMaterial &output,
        diagnostics::Failure &failure) {
        if (options.program_source &&
            (!options.preview_instance || options.native_fields || !options.entry_ordinal ||
                options.program_source->type_id != shader_state_type ||
                options.program_source->catalog_id != ref.catalog_id ||
                options.program_source->identity != ref.identity)) {
            failure = {"invalid_preview",
                "Frostbite requires an explicit Depot entry and a ShaderState from the same catalog"};
            return false;
        }
        Body depot;
        DepotView view;
        if (!read.root(ref, depot, failure) || !view.parse(depot.bytes, depot.location.metadata, failure)) {
            return false;
        }
        if (!options.entry_ordinal && view.count() != 1) {
            return unavailable_content(failure, "Frostbite material preview requires one explicit Depot entry");
        }
        DepotEntry entry;
        asset::SourceMaterial result;
        result.asset = ref;
        const auto &shader_scope = options.program_source ? *options.program_source : depot.ref;
        std::vector<DepotParameter> fields;
        if (!view.entry(options.entry_ordinal.value_or(0), entry, failure) ||
            !depot_parameters(entry.parameters, fields, failure)) {
            return false;
        }
        BundleMaterials programs(read, options.image_options, shader_scope);
        asset::MaterialData prepared;
        if (!programs.standalone(depot.ref, entry.key, fields, result.appearance, prepared, failure)) {
            return false;
        }
        if (!prepared.adaptation || prepared.adaptation->candidates.empty() ||
            !prepared.adaptation->candidates.front().instance) {
            return unavailable_content(failure, "Frostbite Depot entry has no standalone shader program");
        }
        result.appearance.materials.push_back(std::move(prepared));
        const auto &candidate = result.appearance.materials.front().adaptation->candidates.front();
        result.inspection_json = std::format(
            R"({{"compiled_key":"{}","descriptor_offset":{},"parameter_count":{},"parameter_bytes":{},"preview_algorithm":"{}","shader_state":{}}})",
            resource_key(entry.key),
            entry.descriptor_offset,
            little<std::uint32_t>(entry.parameters, 0),
            entry.parameters.size(),
            candidate.instance->algorithm,
            result.appearance.materials.front().inspection_json);
        if (!read.seal(ref, result, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }

    bool BundleMaterials::bundle(const asset::AssetRef &ref, Bundle *&output, diagnostics::Failure &failure) {
        const auto scope = std::pair{ref.source_path, ref.object_key};
        auto found = bundles.find(scope);
        if (found == bundles.end()) {
            std::vector<catalog::CatalogEntry> members;
            if (!content.bundle_members(ref, depot_type, members, failure)) {
                return false;
            }
            Bundle result;
            result.bodies.reserve(members.size());
            for (const auto &member : members) {
                Body body;
                DepotView directory;
                if (!content.occurrence(member, body, failure) ||
                    !directory.parse(body.bytes, body.location.metadata, failure)) {
                    return false;
                }
                for (std::size_t i = 0; i < directory.count(); ++i) {
                    DepotEntry entry;
                    if (!directory.entry(i, entry, failure)) {
                        return false;
                    }
                    auto [row, inserted] =
                        result.entries.try_emplace(entry.key, Source{result.bodies.size(), entry.parameters});
                    if (!inserted && !std::ranges::equal(row->second.parameters, entry.parameters)) {
                        row->second.ambiguous = true;
                    }
                }
                result.bodies.push_back(std::move(body));
            }
            found = bundles.emplace(scope, std::move(result)).first;
        }
        output = &found->second;
        return true;
    }

    bool BundleMaterials::resolve(
        const Bundle &bundle, std::uint64_t key, const Source *&output, diagnostics::Failure &failure) {
        const auto found = bundle.entries.find(key);
        if (found == bundle.entries.end()) {
            return unavailable_content(failure, "Frostbite compiled material key has no original group payload");
        }
        if (found->second.ambiguous) {
            return unavailable_content(
                failure, "Frostbite compiled material key has conflicting original group payloads");
        }
        output = &found->second;
        return true;
    }

    bool BundleMaterials::map_programs(const asset::AssetRef &owner,
        std::uint64_t key,
        std::vector<ShaderSelection> &output,
        diagnostics::Failure &failure) {
        std::vector<DepotParameter> fields;
        if (!parameters(owner, key, fields, failure)) {
            return false;
        }
        bool absent = false;
        // 5f1060e..5f1066d 的三个选择位属于绘制视图。这里不把独立运动记录替代为海洋运动变体。
        return content.select_shaders(owner, key, fields, {}, output, absent, failure);
    }

    bool BundleMaterials::map_surface_images(const asset::AssetRef &owner,
        std::uint64_t key,
        const ShaderSelection &program,
        asset::AppearanceData &appearance,
        std::span<std::uint32_t> indices,
        diagnostics::Failure &failure) {
        Bundle *scope;
        const Source *source;
        if (!bundle(owner, scope, failure) || !resolve(*scope, key, source, failure)) {
            return false;
        }
        std::vector<View> references(indices.size());
        for (const auto &binding : program.material_bindings) {
            const auto &table = binding.table;
            if (table.source != 2 || table.category != 0 || table.space || table.register_base != 32) {
                continue;
            }
            for (const auto &argument : binding.arguments) {
                if (argument.destination >= references.size() || !argument.present ||
                    argument.value.size() != ExportIdentity{}.size() || !references[argument.destination].empty()) {
                    return unavailable_content(failure, "Invalid BF map surface texture mapping in set0");
                }
                references[argument.destination] = argument.value;
            }
        }
        if (std::ranges::any_of(references, [](View ref) {
            return ref.empty();
        })) {
            return unavailable_content(failure, "Incomplete BF map surface texture references starting at t32");
        }
        return images(scope->bodies[source->body].ref, references, appearance, indices, failure, true);
    }

    bool BundleMaterials::verify_emitter_binding(const asset::AssetRef &first,
        std::uint64_t first_key,
        const asset::AssetRef &next,
        std::uint64_t next_key,
        const MeshShaderConditions &conditions,
        diagnostics::Failure &failure) {
        Bundle *left, *right;
        if (!bundle(first, left, failure) || !bundle(next, right, failure)) {
            return false;
        }
        if (left != right) {
            return unavailable_content(failure, "BF emitter mesh members require separate material bundles");
        }
        if (first_key == next_key) {
            return true;
        }
        const Source *a, *b;
        if (!resolve(*left, first_key, a, failure) || !resolve(*right, next_key, b, failure)) {
            return false;
        }
        // 不同编译键可指向同一份参数。禁止只按像素程序、贴图名或已打包的常量判等。
        if (a->body != b->body || !std::ranges::equal(a->parameters, b->parameters)) {
            return unavailable_content(failure, "BF emitter mesh members require distinct source parameters");
        }
        std::vector<DepotParameter> fields;
        std::vector<ShaderSelection> lhs, rhs;
        bool absent = false;
        if (!depot_parameters(a->parameters, fields, failure) ||
            !content.select_shaders(shader_scope, first_key, fields, conditions, lhs, absent, failure) ||
            !content.select_shaders(shader_scope, next_key, fields, conditions, rhs, absent, failure)) {
            return false;
        }
        if (lhs.empty() || !std::ranges::equal(lhs, rhs, [](const ShaderSelection &x, const ShaderSelection &y) {
            return x.record == y.record && x.leaf && x.leaf == y.leaf && x.permutation == y.permutation;
        })) {
            return unavailable_content(failure, "BF emitter mesh members require different ShaderState selections");
        }
        return true;
    }

    bool BundleMaterials::emitter_programs(const asset::AssetRef &owner,
        std::uint64_t key,
        const MeshShaderConditions &conditions,
        std::vector<ShaderSelection> &programs,
        std::optional<std::size_t> &field_count,
        bool &absent,
        diagnostics::Failure &failure) {
        absent = false;
        field_count.reset();
        Bundle *scope;
        if (!bundle(owner, scope, failure)) {
            return false;
        }
        std::vector<DepotParameter> fields;
        if (scope->entries.contains(key)) {
            const Source *source = nullptr;
            if (!resolve(*scope, key, source, failure) || !depot_parameters(source->parameters, fields, failure)) {
                return false;
            }
            field_count = fields.size();
        }
        if (!content.select_shaders(shader_scope, key, fields, conditions, programs, absent, failure)) {
            return false;
        }
        // 不能用组缺失推断零参数。每条技术都要完成选叶且原生 set0 键为零。
        if (!field_count && (programs.empty() || !std::ranges::all_of(programs, [](const auto &item) {
            return item.leaf && item.shader.shared.size() >= 32 && little<std::uint64_t>(item.shader.shared, 24) == 0 &&
                item.material_bindings.empty();
        }))) {
            return unavailable_content(
                failure, "BF emitter has no parameter group and its selected techniques do not prove an empty set0");
        }
        return true;
    }

    bool BundleMaterials::parameters(const asset::AssetRef &owner,
        std::uint64_t key,
        std::vector<DepotParameter> &output,
        diagnostics::Failure &failure) {
        Bundle *scope;
        const Source *source;
        return bundle(owner, scope, failure) && resolve(*scope, key, source, failure) &&
            depot_parameters(source->parameters, output, failure);
    }

    bool BundleMaterials::variation_table(
        const asset::AssetRef &ref, const Variations *&output, diagnostics::Failure &failure) {

        const BundleIdentity scope{ref.source_path, ref.object_key};
        if (auto found = variation_tables.find(scope); found != variation_tables.end()) {
            output = &found->second;
            return true;
        }
        std::vector<catalog::CatalogEntry> members;
        if (!content.bundle_members(ref, mesh_variation_database_type, members, failure)) {
            return false;
        }
        Variations result;
        for (const auto &member : members) {
            Body body;
            Ebx ebx;
            if (!content.occurrence(member, body, failure) || !ebx.parse(body.bytes, failure)) {
                return false;
            }
            if (ebx.objects.empty() || ebx.signature(ebx.object(0)) != "4faa0082") {
                return unavailable_content(failure, "Frostbite MeshVariationDb has an unverified source layout");
            }
            View entries;
            if (!ebx.array(ebx.object(0) + 32, 40, entries, failure)) {
                return false;
            }
            for (std::size_t at = 0; at < entries.size(); at += 40) {
                if (content.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto entry = entries.subspan(at, 40);
                if (!little<std::uint64_t>(entry, 8) || little<std::uint32_t>(entry, 24) || entry[32] ||
                    entry[33] > 1 || entry[34]) {
                    continue;
                }
                const auto begin = static_cast<std::size_t>(entry.data() - ebx.bytes.data());
                View mesh, slots;
                if (!ebx.external(begin + 8, mesh, failure) || !ebx.array(begin, 40, slots, failure)) {
                    return false;
                }
                VariationKey key{{}, little<std::uint32_t>(entry, 28)};
                std::ranges::copy(mesh, key.first.begin());
                Variation row;
                row.asset_id = body.ref.asset_id;
                row.row = static_cast<std::uint32_t>(at / 40);
                // Build 26325108：14509072E 从原始 +0x21 复制标志，网格实例在 145EB368A 接受条目后再更新标志。
                row.instance_flag = entry[33];
                for (std::size_t offset = 0; offset < slots.size(); offset += 40) {
                    View material;
                    if (!little<std::uint64_t>(slots, offset)) {
                        row.slots.emplace_back();
                        continue;
                    }
                    const auto field = static_cast<std::size_t>(slots.data() - ebx.bytes.data()) + offset;
                    if (!ebx.external(field, material, failure)) {
                        return false;
                    }
                    auto &instance = row.slots.emplace_back();
                    if (std::ranges::equal(material.first(16), mesh.first(16))) {
                        std::ranges::copy(material.last(16), instance.begin());
                    }
                }
                const auto [record, inserted] = result.try_emplace(std::move(key), std::move(row));
                if (!inserted &&
                    (record->second.slots != row.slots || record->second.instance_flag != row.instance_flag)) {
                    record->second.ambiguous = true;
                }
            }
        }
        output = &variation_tables.emplace(scope, std::move(result)).first->second;
        return true;
    }

    bool BundleMaterials::bind_placement(const asset::AssetRef &group,
        std::span<const asset::AssetRef *const> ancestors,
        const Ebx &ebx,
        std::optional<std::uint32_t> requested_selector,
        std::string_view selector_asset,
        const MeshSectionSource &section,
        std::uint32_t mesh_index,
        asset::MeshData &mesh,
        asset::AppearanceData &appearance,
        diagnostics::Failure &failure,
        CameraDepth *camera_depth) {
        if (!ebx.exported_count) {
            return unavailable_content(failure, "Frostbite static section has no exported MeshAsset");
        }
        const auto object = ebx.object(0);
        // 三种已核验布局都从 +48 读取 MeshMaterial 指针数组。
        if (!ebx.mesh_layout(object)) {
            return unavailable_content(failure, "Frostbite static MeshAsset has no verified material slot layout");
        }
        const asset::AssetRef *scope = &group;
        const Variations *variations;
        if (!variation_table(group, variations, failure)) {
            return false;
        }
        auto selector = requested_selector.value_or(0);
        VariationKey key{{}, selector};
        std::ranges::copy(ebx.file_guid, key.first.begin());
        std::ranges::copy(ebx.bytes.subspan(object - 16, 16), key.first.begin() + 16);
        auto selected = variations->find(key);
        if (!requested_selector && selected == variations->end()) {
            // 单独打开网格时没有实例选择量。以完整文件和根导出身份限定同组候选。
            selected = variations->lower_bound(key);
            if (selected == variations->end() || selected->first.first != key.first) {
                return unavailable_content(failure, "BF mesh has no matching variation in its own bundle");
            }
            auto next = std::next(selected);
            if (next != variations->end() && next->first.first == key.first) {
                return unavailable_content(failure, "BF mesh requires an explicit variation selection");
            }
            selector = selected->first.second;
        }
        if (requested_selector && selector == 0) {
            for (auto parent = ancestors.rbegin(); selected == variations->end() && parent != ancestors.rend();
                ++parent) {
                if (!variation_table(**parent, variations, failure)) {
                    return false;
                }
                scope = *parent;
                selected = variations->find(key);
            }
        }
        if (selected == variations->end()) {
            return unavailable_content(
                failure, "Frostbite static placement has no original scoped MeshVariationDb entry");
        }
        if (selected->second.ambiguous) {
            return unavailable_content(
                failure, "Frostbite static placement has conflicting original variation entries");
        }
        View slots;
        if (!ebx.array(object + 48, 8, slots, failure)) {
            return false;
        }
        const auto slot = section.original_material;
        if (slot >= slots.size() / 8 || slot >= selected->second.slots.size()) {
            return unavailable_content(failure, "Frostbite static section has no matching original material slot");
        }
        std::size_t material;
        if (!ebx.internal(static_cast<std::size_t>(slots.data() - ebx.bytes.data()) + slot * 8, material, failure)) {
            return false;
        }
        if (material < 48 || !std::ranges::equal(ebx.bytes.subspan(material - 16, 16), selected->second.slots[slot])) {
            return unavailable_content(failure, "Frostbite static variation does not name the MeshAsset material slot");
        }
        // 27309814 RVA 5116265..5116289。位 4 关闭时不相加。仅接纳已核验且不使用槽参数的表面与运动、独立深度和阴影排列。
        const auto compiled_key = section.additive_variation ? section.compiled_key + selector : section.compiled_key;
        if (bind(*scope,
                *scope,
                compiled_key,
                section,
                mesh_index,
                mesh,
                appearance,
                failure,
                nullptr,
                !section.additive_variation,
                camera_depth)) {
            appearance.model_slots.back().source = asset::MaterialBindingSource{selected->second.asset_id,
                group.asset_id,
                scope->asset_id,
                std::string(selector_asset),
                hex_bytes(ebx.file_guid),
                hex_bytes(ebx.bytes.subspan(object - 16, 16)),
                selected->second.row,
                slot,
                selector,
                compiled_key};
            return true;
        }
        if (failure.code == "bf_transparent_depth_absent" || failure.code == "unsupported_content" ||
            failure.code == "missing_dependency" || failure.code == "ambiguous_dependency") {
            failure.message = failure.message +
                localization::Text(std::format(" [compiled key {:016x}, variation {:08x}]", compiled_key, selector));
        }
        return false;
    }

    namespace {
        /// @brief 以当前 Depot 字段序号标识原生槽。同一字段可在多个技术中使用不同寄存器。
        struct BoundTexture {
            std::uint32_t ordinal;
            View identity;
            std::uint32_t image;
        };

        /// @brief 运行时目标只携带资源描述。不得将描述字节当作图像或替换成同名贴图。
        struct DisplayTarget {
            const ShaderSelection *selection = nullptr;
            View reference;
            DisplayDescriptor depot;
            const DisplayConnection *connection = nullptr;
        };

        /// @brief 27309814，76c9b8f9 的 %16 采样 set1 t1，%20 和 %40 另行读取 set0。
        bool display_target(ContentRead &read,
            const asset::AssetRef &depot,
            const ShaderSelection &item,
            DisplayTarget &target,
            diagnostics::Failure &failure) {
            if (item.technique != 0x9aa440ed54361fc0ull || !item.leaf ||
                item.shader.stage_digests[1] != "76c9b8f9b096381f6391a5cb237c9b3c60a4f10dcf2665aa2e7cea8a9ffacd67" ||
                item.shader.shared.size() < 40 ||
                little<std::uint64_t>(item.shader.shared, 32) != 18384460643968038905ull) {
                return true;
            }
            for (const auto &binding : item.material_bindings) {
                if (binding.table.source != 0 || binding.table.category != 0 || binding.arguments.size() != 1) {
                    continue;
                }
                const auto &arg = binding.arguments.front();
                if (arg.destination != 1 || hex_bytes(arg.identity) != "050a500555ec3ed23dd584cc0100c072" ||
                    !arg.present || arg.value.empty()) {
                    continue;
                }
                if (target.selection || arg.value.size() != 32) {
                    return invalid_content(failure, "Invalid BF screen render target binding");
                }
                Body asset;
                Ebx ebx;
                std::size_t object = 0;
                if (!read.body(depot,
                        "native:frostbite:ebx:46f01e18110918abf9cb0f251c904c17",
                        hex_bytes(arg.value.last(16)),
                        asset,
                        failure) ||
                    !ebx.parse(asset.bytes, failure) || !ebx.export_object(arg.value.first(16), object, failure)) {
                    return false;
                }
                if (!std::ranges::equal(ebx.file_guid, arg.value.last(16))) {
                    return invalid_content(failure, "BF screen target file differs from its material reference");
                }
                if (!display_descriptor(read, asset.ref, ebx, object, target.depot, failure)) {
                    return false;
                }
                target.selection = &item;
                target.reference = arg.value;
            }
            return true;
        }

        bool fixture_parameter(std::string_view source) {
            return source == "fixture_color_intensity" || source == "fixture_provider_default";
        }

        /** @brief 27309814，RVA 507cf00 按 set2 步长复制实例。只解读直接字节映射，保留动态来源。 */
        void instance_inputs(ShaderSelection &item,
            std::span<const DepotParameter> fields,
            const std::optional<FixtureEmission> &emission,
            const MeshShaderConditions &conditions) {
            const auto found = std::ranges::find(item.shader.bindings, 1, &ShaderBinding::source);
            if (found == item.shader.bindings.end() || found->slot != 0xff || found->category != 2) {
                return;
            }
            const auto &table = *found;
            const auto count = table.identities.size() / 16;
            for (std::size_t i = 0; i < count; ++i) {
                const auto row = table.mappings.subspan(i * 8, 8);
                const auto begin = little<std::uint32_t>(row, 0);
                // 两个间接标识一起占一个地址字，紧邻下一直接字段。
                const auto indirect = [&](std::size_t index) {
                    return index + 2 < count && little<std::uint64_t>(table.mappings, index * 8) == 0xffffffffull &&
                        little<std::uint64_t>(table.mappings, (index + 1) * 8) == 0x1ffffffffull &&
                        hex_bytes(table.identities.subspan(index * 16, 32)) ==
                        "39614f7a88bad968f596c7321200b91172b00fadbe1ad9202405f48001008613";
                };
                if (indirect(i)) {
                    const auto next = little<std::uint32_t>(table.mappings, (i + 2) * 8);
                    if (next < 4 || next > table.capacity || (!i && next != 4)) {
                        item.instance_fields.clear();
                        return;
                    }
                    item.instance_fields.emplace_back(
                        table.identities.subspan(i * 16, 32), View{}, next - 4, 4, "render_bones_address");
                    ++i;
                    continue;
                }
                const auto end = i + 1 == count ? table.capacity
                    : indirect(i + 1)           ? little<std::uint32_t>(table.mappings, (i + 3) * 8) - 4
                                                : little<std::uint32_t>(table.mappings, (i + 1) * 8);
                if (little<std::uint16_t>(row, 4) != 0xffff || row[6] != 10 || row[7] != 0 || begin >= end ||
                    end > table.capacity || (!i && begin)) {
                    item.instance_fields.clear();
                    return;
                }
                const auto identity = table.identities.subspan(i * 16, 16);
                auto &input = item.instance_fields.emplace_back(identity, View{}, begin, end - begin, "missing");
                const auto key = hex_bytes(identity);
                // 4085eb0、408a48e..408a501：Serac:LightFixtureParameters.ColorIntensity。
                const bool fixture_field =
                    emission && key == "8512da2b1113a063a5e1f2de0100a300" && input.width == emission->bytes.size();
                if (fixture_field && !emission->provider_default) {
                    input.source = "fixture_color_intensity";
                    input.value = emission->bytes;
                } else if (conditions.lod_index && key == "ee2e4cfeeb21373b321179340100adad" && input.width == 4) {
                    // 27309814，5216116..5216133 注册 Serac:LodIndexNode.LodIndex。
                    input.source = "lod_index";
                    input.value = *conditions.lod_index;
                } else if (key == "8b294922c0076bb72405f4800100c4d1" && input.width == 4) {
                    input.source = "transform_address";
                } else if (key == "481f9170a83dbeb7a398be850400b214" && input.width == 64) {
                    input.source = "stream_offsets";
                } else if (key == "1b9217077fc0ce872405f48001005049" && input.width == 4) {
                    input.source = "wind_index";
                } else {
                    for (const auto &field : fields) {
                        if (!std::ranges::equal(identity, field.header)) {
                            continue;
                        }
                        if (input.source != "missing") {
                            input.source = "ambiguous";
                            input.value = {};
                            break;
                        }
                        if (field.value.size() != input.width) {
                            input.source = "size_mismatch";
                            continue;
                        }
                        input.value = field.value;
                        input.source = "depot";
                    }
                    if (fixture_field && input.source == "missing") {
                        input.source = "fixture_provider_default";
                        input.value = emission->bytes;
                    }
                    // 27309814，5215ff6 的 InstanceMatrixVecs。5f32fc6..5f33038 为静态初始帧
                    // 写入同一组三行到当前和历史。动态实例另由 5f34685..5f346cb 写入。
                    if (input.source == "missing" && key == "19a287d84a6973a4a5e1f2de0300e85e" && begin == 0 &&
                        input.width == 48 && table.capacity == 116) {
                        static constexpr auto initial = std::bit_cast<std::array<std::uint8_t, 48>>(
                            std::array<float, 12>{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0});
                        input.source = "edge_initial_matrix";
                        input.value = initial;
                    }
                }
            }
        }

        /// @brief t0 刚体表含变换地址与十六个流偏移，风场表在变换地址前还有风场索引。
        // 27309814 的若干顶点程序仅实例索引的 TEXCOORD 编号不同。核对完整指令、寄存器和实例字段后
        // 共用同一入口，软件流仍按各自声明读取。保留原始阶段摘要用于程序选择和诊断。
        // 27309814。cb0[0..3] 提供当前投影，速度另带历史投影，实例首项及选择位位于最后一行。
        bool draw_projection(const ShaderSelection &item) {
            if (item.shader.shared.size() < 40) {
                return false;
            }
            const auto set = little<std::uint64_t>(item.shader.shared, 32);
            if (set == 4919977693197398764ull) {
                return std::ranges::any_of(item.shader.bindings, [](const ShaderBinding &binding) {
                    return binding.source == 0 && binding.category == 2 && !binding.register_base && !binding.space &&
                        binding.capacity == 400 && binding.mappings.size() == 168 &&
                        little<std::uint32_t>(binding.mappings, 56) == 284 &&
                        little<std::uint32_t>(binding.mappings, 72) == 300;
                });
            }
            // 1P 镜片在投影之后还绑定逆投影，实例字位于 cb0[8]。
            if (set == 8669137597273313876ull) {
                return std::ranges::any_of(item.shader.bindings, [](const ShaderBinding &binding) {
                    return binding.source == 0 && binding.category == 2 && !binding.register_base && !binding.space &&
                        binding.capacity == 144 && binding.mappings.size() == 48 &&
                        little<std::uint32_t>(binding.mappings, 32) == 128 &&
                        little<std::uint32_t>(binding.mappings, 40) == 132;
                });
            }
            const bool motion = set == 8658473122056685089ull || set == 1994842818189804762ull;
            if (!motion && set != 7460374734334411085ull && set != 8285215613031111052ull &&
                set != 3515473558133356259ull && set != 6830938049322039053ull && set != 1621585309164230725ull &&
                set != 188341449709485740ull && set != 11689505268512510020ull && set != 15051231607923344285ull &&
                set != 400708363356553842ull && set != 421061589477125065ull && set != 11988832833743930360ull) {
                return false;
            }
            return std::ranges::any_of(item.shader.bindings, [&](const ShaderBinding &binding) {
                if (binding.source != 0 || binding.category != 2 || binding.register_base || binding.space ||
                    binding.capacity != (motion ? 144u : 80u) || binding.mappings.size() != (motion ? 64u : 48u)) {
                    return false;
                }
                // Mesh:RenderFov 和视图输入间接生成矩阵，速度排列另取上一帧视图。
                const auto indirect_count = motion ? 6u : 4u;
                if (binding.identities.size() != (indirect_count + 2) * 16 ||
                    hex_bytes(binding.identities.first(64)) !=
                        "6a7837990db45931c1b1a01401009036b6bfe21008a28c9e6341fcf3010033f6"
                        "2054fd4a312ee3d76341fcf301001422256e31dac6aa2d2b887dabcf010029e6" ||
                    (motion &&
                        hex_bytes(binding.identities.subspan(64, 32)) !=
                            "1a2ed87d2eaef42f6341fcf3010074998f4bbbf1d967529f6341fcf301000b0c") ||
                    hex_bytes(binding.identities.last(32)) !=
                        "34d8dcbf0e093e192405f4800100b1308328604c910f72a54a4fc3a10100acbf") {
                    return false;
                }
                for (std::uint64_t i = 0; i < indirect_count; ++i) {
                    if (little<std::uint64_t>(binding.mappings, i * 8) != ((i << 32) | 0xffffffffull)) {
                        return false;
                    }
                }
                const auto words = binding.mappings.last(16);
                return little<std::uint64_t>(words, 0) == (0x000affff00000000ull | (binding.capacity - 16)) &&
                    little<std::uint64_t>(words, 8) == (0x080affff00000000ull | (binding.capacity - 12));
            });
        }

        /** @brief 27309814 散布绘制的 t0..2 已按瓦片和页内序号解码，t3 起仍使用原网格软件流。
         * @note 仅对已还原瓦片变换的放置复用相同的矩阵、切线基底和 UV 运算。
         */
        std::string_view scatter_vertex_entry(const ShaderSelection &item) {
            if (item.compute || item.shader.shared.size() < 40 ||
                little<std::uint64_t>(item.shader.shared, 32) != 651761717131238895ull) {
                return {};
            }
            const auto &tables = item.shader.bindings;
            const auto offsets = std::ranges::find_if(tables, [](const ShaderBinding &t) {
                return t.source == 0 && t.category == 2 && t.capacity == 64 &&
                    hex_bytes(t.identities) == "481f9170a83dbeb7a398be850400b214" &&
                    hex_bytes(t.mappings) == "00000000ffff0a00";
            });
            const auto buffers = std::ranges::find_if(tables, [](const ShaderBinding &t) {
                return t.source == 0 && t.category == 0 && t.capacity == 19 &&
                    hex_bytes(t.identities) ==
                    "bd6d48131c6660ba3dd584cc01003b3c6173fa0469f3728b3dd584cc0100197aa15929ccaf5757233dd584cc0100013f07dcf4adf1a9f33d3dd584cc10000f04" &&
                    hex_bytes(t.mappings) == "00000000ffff010001000000ffff010002000000ffff010003000000ffff0100";
            });
            if (offsets == tables.end() || buffers == tables.end()) {
                return {};
            }
            const auto &stages = item.shader.stage_digests;
            if (stages[0] == "ee86b0f5c47703a3d7f584e0cb9f72cb2059054f37e763be71eca27e070c03c8" &&
                stages[1] == "d6a46ebc218382068ebb4abfb3ebdd4634967fbdf815b4c1590b0de6ec3f48dd") {
                return "staticTintLayer";
            }
            if (stages[0] == "6c5d11dad30570f8ed45a55010aff6d1e125207e36ca8c659a257151085a8989" &&
                stages[1] == "cf204c4db7288823e56cd85f665a4b39d46c2751566fb6e26a416a29253b81b9") {
                return "staticMotion";
            }
            if (stages[0] == "095c4d21b0b0586b8cb72fee8cf63aef3ac5761973599af6295c8227295addf9" && stages[1].empty()) {
                return "staticDepth";
            }
            return {};
        }

        constexpr std::string_view direct_uv4_static_vertex =
            "947ad76c75930ed2d360c136c8c7d8a0acc78bfd40cbf7ef8b94f34167a8d112";
        constexpr std::string_view direct_uv4_part_vertex =
            "91a5dad7b1d7e202487cb3b32103d9a2322f55543dc7618c5ab9db8689085d07";

        // 27309814 发射器技术由 b0 的流偏移直接寻址，从 t3 起读取网格。
        // 不要求独立网格使用的 set2，也不把实际选中的程序替换成网格变体。
        std::string_view emitter_vertex_entry(const ShaderSelection &item) {
            const auto &shader = item.shader;
            if (item.compute || shader.shared.size() < 48 || little<std::uint64_t>(shader.shared, 40) ||
                !item.instance_fields.empty()) {
                return {};
            }
            const auto draw = little<std::uint64_t>(shader.shared, 32);
            const auto &digest = shader.stage_digests[0];
            if (draw == 5825523167480867028ull &&
                digest == "5a22a9d36c19e9b1a76dd5bc09117d6f9cbbb0d3760f4896850568ff5cd7832a") {
                return "shellThermal";
            }
            if (draw != 12727719123297204080ull) {
                return {};
            }
            if (digest == "72bede5e9a9e54ad6c3790c612e97401173b5631882bc2b39aa43b153d182320") {
                return "clusterSurface";
            }
            if (digest == "7ed4c37da63b064a529e5c3c611b339c82894536df7bc72518fe49ffbb86478f") {
                return "clusterMotion";
            }
            if (digest == "6c40725cb90b8c901c395db2c375d5b4552d8a65b9e88ded410860506ba72631") {
                return "clusterMask";
            }
            if (digest == "c5c7aa61f8d7e4b7a06ce5a8b10cf5a53134c16f75f8ce4332ebe6ed7bd36369") {
                return "debrisAtlasSurface";
            }
            if (digest == "fc4eed2796c5a7ca2fb0308f3bc15252d784449b5cedab333ff9998229fa61d0") {
                return "debrisAtlasMask";
            }
            if (digest == "02e99d4fb05f87090573bbb8de84cb40226c3f3ec641fde5073e9663d36550a7") {
                return "debrisTint";
            }
            if (digest == "223a4213932576141ceec4f02739de0c4170bf152f354f16c454b60ee885fc19") {
                return "debrisMask";
            }
            if (digest == "fa15a149a1cf7613987c5f4fd758fac9d4eed1b7e9020f06054de7a30f5d1c70") {
                return "debrisDepth";
            }
            if (digest == "ce1c9d8b5c11ce4fca05448d70b8d2aaaa67da0858566c5bf7ec31e0ff2815d0") {
                return "debrisSurface";
            }
            if (digest == "24cbe1baeaf6d54d8d1c209aed5e5f03ee4e46d25b1bc1159b5ab67933422ab0") {
                return "debrisMotion";
            }
            return {};
        }

        std::string_view vertex_entry(ShaderSelection &item) {
            auto &float_position = item.float_position;
            const auto instance = std::ranges::find_if(item.shader.bindings, [](const ShaderBinding &table) {
                return table.source == 1 && table.slot == 0xff;
            });
            if (item.compute || instance == item.shader.bindings.end()) {
                return {};
            }
            const auto &digest = item.shader.stage_digests[0];
            const auto &inputs = item.instance_fields;
            // 0ab89c8f / 92bc633a。实例起始即流表，末字由像素程序读取。
            if (instance->capacity == 68 && inputs.size() == 2 && inputs[0].source == "stream_offsets" &&
                inputs[0].offset == 0 && inputs[1].offset == 64 && inputs[1].source == "depot" &&
                inputs[1].width == 4 && hex_bytes(inputs[1].identity) == "0254febbb62e58d6c1b1a0140180c3fd" &&
                item.shader.shared.size() >= 48 &&
                little<std::uint64_t>(item.shader.shared, 32) == 16620883751137856179ull &&
                little<std::uint64_t>(item.shader.shared, 40) == 16388286500488626809ull) {
                if (digest == "f11f5b127e61a0b4dad7c1f915ac805864f0b7993bc87dc6ee1f27aceec995f1") {
                    return "waterScreenVertex";
                }
                if (digest == "8715133084c591bfcf1baae50a21f718688e9976f03febe68f9b3bd969bae0e9") {
                    return "waterDistortionVertex";
                }
            }
            if (digest == "c8e74f6291b4810712770b83a9c6fe5397a044069e0b9bd131f6699177745611" &&
                instance->capacity == 72 && little<std::uint64_t>(item.shader.shared, 40) == 17530958960396562023ull &&
                inputs.size() == 3 && inputs[0].source == "depot" && inputs[0].offset == 0 && inputs[0].width == 4 &&
                inputs[1].source == "transform_address" && inputs[1].offset == 4 &&
                inputs[2].source == "stream_offsets" && inputs[2].offset == 8) {
                float_position = true;
                return "meniscusBlurVertex";
            }
            if (digest == "feb64705d8064e4bfe1544c39bcc25fe6e1c246e60b246c5ea1728c9816b75b2" &&
                instance->capacity == 72 && little<std::uint64_t>(item.shader.shared, 40) == 1794277497231628222ull &&
                inputs.size() == 3 && inputs[0].source == "depot" && inputs[0].offset == 0 && inputs[0].width == 4 &&
                inputs[1].source == "transform_address" && inputs[1].offset == 4 &&
                inputs[2].source == "stream_offsets" && inputs[2].offset == 8) {
                float_position = true;
                return "skinMeniscus";
            }
            const bool rigid_lash = digest == "d4604941dea691f73f00433e1dd27fef93235d84b4d956b3db243d563dee80a5";
            const bool rigid_fringe = digest == "78e985732899b0ec6811394ce2b81db9db619ecc31526dc8c3ecb49f601dab80";
            const bool lash = digest == "1479d58c780401d56fa4ea8da323d1e190ed43a315e02c1bfc07eb01d01e6d90";
            // 同一像素程序可配不同的位置精度、切线基和权重组，按已核对的顶点程序选择。
            struct CardLayout {
                std::string_view surface, forward, depth;
                bool float_position, float_uv, four;
            };
            static constexpr CardLayout card_layouts[]{
                {"35db7b0535d3704edaa8909d034c43d0529fcf9c8c7e6921f5a6da39704eff51",
                    "b6845d0c4a41edb4f7994a3ffafe11c039791bc16c947e1b4a9043b3f9271291",
                    "215b6f7abfeca550e0250e5c03a0af71eda1fd1e521b9d80a1057af7242b05ee",
                    false,
                    false,
                    false},
                {"fa44767fd30a8758464d23ae56f15402f253026ebe285fa82f9a85fc18af1844",
                    "7d36f44f08d8db379aace5059bfdea7f5c7de4144292955d88d4a1287acffd7a",
                    "160dea019f721fc00e78c51375c47464d2002b088d628f8febee3ecbc3d778d0",
                    false,
                    false,
                    true},
                {"5437e8b0e1579142816bba7732117857ae22745dab51fb6fa4e7ecd2c47e7986",
                    "c21e2d5dd2faf6e8acea5a0687ada1a64ba4653a6e043c904b6c016737f167ba",
                    "c5ede23d70998ba572e99c89839a6815bd76ffb9e0b812a8eb8f04094e9c4a06",
                    true,
                    false,
                    false},
                {"143d3528ba1524783b54625086cc301235e15ef11ee94faeaaa0a7b9211baef8",
                    "946520aba736054e676aac9dfeb5000c43ad956e4d4b287ed2b4f8e7ee5c423b",
                    "b6ab2f256d4506d0ab0f806744cb45c3a13025153933f68929008e3012a920e7",
                    true,
                    false,
                    true},
                {"330c257c1f60d3163bd223d9ff53cfc5927b13c1855407181b6c19bf5f5cfcf0",
                    "56741411083b31156474a0983f5397a63f98d2b0ebaaaa1de12541acbefb873f",
                    "edc62ad6371b5d7740cf9bbe5ab5ab54ca3afe68d3dd9d923e18bcba6f3d6c7e",
                    false,
                    true,
                    false},
                {"a8aff21a321418edd8f635290a4e952b81ab24260ebe65dd3c870668803ddb6d",
                    "0e72040e97f1be6fddedca20d998b8b9bf97a24a4b41feeb1f2ee7667f29fecb",
                    "a16b700d229131ae4043d52abc383716bad3ad3c00efd79334a0affd92a122eb",
                    false,
                    true,
                    true},
                {"2f0b444b5030f3371ee710190bcc1bcfa890c4724144ca40c206a19a2ff3918f",
                    "6a881a3e717b43bb9dad75fc43582ac38b0fd9d5f9923a8837df29555b5c3a03",
                    "a4651c837d2a1c7374292417f6441a76e08928d84cf0876766ca8b3b3dd1c680",
                    true,
                    true,
                    false},
                {"489b1109fdf55921acf9cd94515eb4f48ed2adca96141dd1d36b77b3db0f7c76",
                    "7d5e0a81fa6c7fd4a656876a4864648ca11369170e16bcee5b6ddfb880eea1a9",
                    "68de376672cc6af2641869f1f106bcfd12c7e6d3b1a00fbccbb20179c85809c2",
                    true,
                    true,
                    true},
            };
            for (const auto &layout : card_layouts) {
                if (digest == layout.depth) {
                    if (instance->capacity != 68 ||
                        little<std::uint64_t>(item.shader.shared, 40) != 3145314611154297880ull || inputs.size() != 2 ||
                        inputs[0].source != "transform_address" || inputs[0].offset != 0 ||
                        inputs[1].source != "stream_offsets" || inputs[1].offset != 4) {
                        return {};
                    }
                    float_position = layout.float_position;
                    item.card_float_uv = layout.float_uv;
                    return layout.four ? "cardDepth" : "cardEightDepth";
                }
            }
            const auto card = std::ranges::find_if(card_layouts, [&](const auto &layout) {
                return layout.surface == digest || layout.forward == digest;
            });
            if ((card != std::end(card_layouts) || rigid_lash || rigid_fringe || lash ||
                    digest == "a3ef076b88da0dec5907c1a4d09e46eb9ce765769b1dc30ae53608f755b4fd68") &&
                instance->capacity == 72 && little<std::uint64_t>(item.shader.shared, 40) == 6037756176328689780ull &&
                inputs.size() == 3 && inputs[0].source == "lod_index" && inputs[0].offset == 0 &&
                inputs[0].width == 4 && inputs[1].source == "transform_address" && inputs[1].offset == 4 &&
                inputs[2].source == "stream_offsets" && inputs[2].offset == 8) {
                if (card != std::end(card_layouts)) {
                    item.four_weights = card->four;
                    float_position = card->float_position;
                    item.card_float_uv = card->float_uv;
                    return card->surface == digest ? "cardVertex" : "cardForwardVertex";
                }
                float_position = true;
                return rigid_lash  ? "rigidLashVertex"
                    : rigid_fringe ? "rigidLashForwardVertex"
                    : lash         ? "lashVertex"
                                   : "lashForwardVertex";
            }
            const bool rigid_eye = digest == "a4d3d50e7f8773b6bdc2d5044d43c5577f1dbc6d41520963b7b43371a34d0982";
            const bool eye = rigid_eye || digest == "5ce62fc73b08bbaea712fd03c175c144a3a5bd357c5bbaf7013f05da54028dfb";
            const bool standard_eye = digest == "d8b58e9e16e469ff28b0974b49fed826c5b4860ed4d18973b4f41c59d453ed72";
            const bool rigid_part = digest == "efd8a72ce056d7ce23a779b10051c2f29630661b0a82902535491ee3cfdc9809";
            if (rigid_part || eye || standard_eye ||
                digest == "d67c2acf94772a8ff6ccd01d57305c814edf65cce0f91ae0f7a898f2ba1bb19a" ||
                digest == "530a854ad52392438a96e6b7e3491ee207a4223229372beeee2d29b004b0fcdf") {
                const auto address = standard_eye ? 20u : eye ? 68u : 8u;
                if (instance->capacity !=
                        (standard_eye ? 96u
                                : eye ? 160u
                                      : 80u) ||
                    inputs.size() !=
                        (standard_eye ? 7u
                                : eye ? 19u
                                      : 5u) ||
                    little<std::uint64_t>(item.shader.shared, 40) !=
                        (standard_eye ? 11467671671080639607ull
                                : eye ? 16675664613015992706ull
                                      : 6223280912517578151ull) ||
                    !std::ranges::all_of(inputs, [&](const auto &field) {
                    if ((eye && field.offset == 16) || (standard_eye && field.offset == 0)) {
                        return field.source == "lod_index" && field.width == 4;
                    }
                    if (field.offset == address) {
                        return field.source == "transform_address" && field.width == 4;
                    }
                    if (field.offset == address + 4) {
                        return field.source == "stream_offsets" && field.width == 64;
                    }
                    return field.source == "depot" && field.width % 4 == 0 && field.offset % 4 == 0;
                })) {
                    return {};
                }
                float_position = true;
                return rigid_part  ? "rigidFacePartVertex"
                    : rigid_eye    ? "rigidEyeVertex"
                    : standard_eye ? "standardEyeVertex"
                    : eye          ? "eyeVertex"
                                   : "facePartVertex";
            }
            const bool rigid_face = digest == "99375b5c5fb2f961486780f1db301d39a51c5f50f344a29c4c5a8a5fda9e0b6a";
            const bool rigid_standard = digest == "3892d5b25e220b1159ca4eedd1a22f52a039e613fc1a2691162b94f25b385b37";
            const bool standard_face =
                rigid_standard || digest == "36638354ab29c741ca6a9716dfe0bb015f0e74261161ef63514f8d64973cbfbd";
            const auto transform_offset = standard_face ? 76u : 284u;
            if (instance->capacity == (standard_face ? 156u : 388u) &&
                little<std::uint64_t>(item.shader.shared, 40) ==
                    (standard_face ? 8929410217209937170ull : 17261745283392195262ull) &&
                (standard_face || rigid_face ||
                    digest == "7688118e8b1fe463b9b3ea66712deca6b0e382c83049d67cd83295c948fd987f") &&
                inputs.size() == (standard_face ? 21u : 47u) &&
                std::ranges::all_of(inputs, [transform_offset](const auto &field) {
                if (field.offset == transform_offset) {
                    return field.source == "transform_address" && field.width == 4;
                }
                if (field.offset == transform_offset + 4) {
                    return field.source == "stream_offsets" && field.width == 64;
                }
                return field.source == "depot" && field.width % 4 == 0 && field.offset % 4 == 0;
            })) {
                float_position = true;
                return rigid_standard ? "rigidStandardFaceVertex"
                    : rigid_face      ? "rigidFaceVertex"
                    : standard_face   ? "standardFaceVertex"
                                      : "faceVertex";
            }
            if (instance->capacity == 80 && little<std::uint64_t>(item.shader.shared, 40) == 13654529728638495773ull &&
                inputs.size() == 3 && inputs[0].source == "depot" && inputs[0].offset == 0 && inputs[0].width == 12 &&
                inputs[1].source == "transform_address" && inputs[1].offset == 12 &&
                inputs[2].source == "stream_offsets" && inputs[2].offset == 16) {
                if (digest == "5d3350ddadc48b04b12ea27df5717ee46dc34a7c3e982a51e1f043058cd30f11") {
                    return "matrixPaneLayer";
                }
                if (digest == "325900379b99ce0c68a6188cf7dc4c0e51492ec73fe16f74d91e119af0135aac") {
                    return "rigidPaneLayer";
                }
                if (digest == "94d96d936961042e82571bf8e485e5578ba93deaa1266eb9f369f4f2bc4c218f") {
                    return "matrixPaneMask";
                }
                if (digest == "6d4ad28f6d75f485e17dd4ee0ac5e1c6fcea4ea1491535c5aca2401d9e910808") {
                    return "rigidPaneMask";
                }
                if (digest == "2ebee78504af9c06804c2b8d9d0e71adfb6b740e48a74d752ad767624bbeb0d8") {
                    return "staticPaneMask";
                }
                if (digest == "69b3a025b983beead6a68374d1868e1420d5683517ce44a552287b68420636f9") {
                    return "staticPaneLayer";
                }
            }
            if (instance->capacity == 92 && little<std::uint64_t>(item.shader.shared, 40) == 16202511050396597681ull &&
                inputs.size() == 4 && inputs[0].source == "depot" && inputs[0].offset == 0 && inputs[0].width == 12 &&
                inputs[1].source == "depot" && inputs[1].offset == 12 && inputs[1].width == 12 &&
                inputs[2].source == "transform_address" && inputs[2].offset == 24 &&
                inputs[3].source == "stream_offsets" && inputs[3].offset == 28) {
                if (little<std::uint64_t>(item.shader.shared, 32) == 873635316803841787ull) {
                    if (digest == "1f55c5181fc22a1c2dbe6bb0c6ed218de1b1e38cf4548c1117d1f1c79195ca37") {
                        return "skinClearGlass";
                    }
                    if (digest == "4b5ac9e42ce34b5597236cbe17108afaa2ed965cad12d182f68afcb90b5c1d0d") {
                        return "skinClearGlassField";
                    }
                }
                if (digest == "6bcfa68e38bcf0f0e54616f63ddc2eb2eb3cb723d027dde1ba91740bcabf39d4") {
                    return "staticGlassField";
                }
                if (digest == "b38a6b9536467a332fd77c60c64fc03b13c1a481f03f7b03e656a4d65b28c414") {
                    return "rigidGlassField";
                }
                if (digest == "3a8432f3690c749f4839ca334dcc5f56956ffc1fb50721f6257133ffae042993") {
                    return "staticGlass";
                }
                if (digest == "ff91db685b192ae4c57ca7f01984525d6da89a30245c975ea122040d5e24332a") {
                    float_position = true;
                    return "rigidGlass";
                }
                if (digest == "6e514556424d26e178270304463c6a43fca9a01cf2843fcd65d09ff96cc27dfe") {
                    return "staticGlassLayer";
                }
                // e5ca1cec %100..128 从 t10 取矩阵，%2503..2519 只读 t4、t5 两组 UV。
                if (digest == "e5ca1cecc84c68671fdb81eaef3f0a44b137a08b4189e53d50611dd177c98312") {
                    return "matrixGlass";
                }
                if (digest == "9ac7c058b81ad3390da1296d4450462a8f7a3c252e4d27fec962a9bdae571bd9") {
                    return "matrixGlassLayer";
                }
                if (digest == "670e36c37a2f807ae51d166de34f48dba2663c33cff022a4a1d4c870310535be") {
                    float_position = true;
                    return "rigidGlassLayer";
                }
                if (digest == "6aaf32a9ca8f5d12c5cc3ea2af439c1732af8d5f2fb1ad18548e205420db3fae") {
                    return "rigidGlassLayer";
                }
                if (digest == "704af362ab56d98c562da94182ace5adf410c3c6d4b01843da25fc9fa832142d") {
                    return "rigidGlass";
                }
            }
            const bool float_selector = digest == "d2c285b5a209ad9ba2840e8652a44840dd305f9e161501efdb1ce79f263e3a6f";
            if (instance->capacity == 120 && little<std::uint64_t>(item.shader.shared, 40) == 6407776173336152795ull &&
                inputs.size() == 12 && inputs[4].source == "render_bones_address" &&
                inputs[5].source == "transform_address" && inputs[6].source == "stream_offsets" &&
                hex_bytes(inputs[1].identity) == "730814e98506c18aa5e1f2de0180070e" &&
                (float_selector || digest == "89fcec2a37939d284b0d03432ae8bcb73a6a3b0e6a77e4223e2eff7f6ea8c3ad")) {
                constexpr std::array offsets{0u, 4u, 20u, 24u, 28u, 32u, 36u, 100u, 104u, 108u, 112u, 116u, 120u};
                for (std::size_t i = 0; i < inputs.size(); ++i) {
                    if (inputs[i].offset != offsets[i] || inputs[i].width != offsets[i + 1] - offsets[i] ||
                        ((i < 4 || i > 6) && inputs[i].source != "depot")) {
                        return {};
                    }
                }
                float_position = float_selector;
                return "skinSelector";
            }
            if (instance->capacity == 116 && little<std::uint64_t>(item.shader.shared, 40) == 3935562205520664231ull &&
                inputs.size() == 11 && inputs[4].source == "transform_address" && inputs[4].offset == 28 &&
                inputs[5].source == "stream_offsets" && inputs[5].offset == 32 &&
                hex_bytes(inputs[1].identity) == "730814e98506c18aa5e1f2de0180070e") {
                constexpr std::array offsets{0u, 4u, 20u, 24u, 28u, 32u, 96u, 100u, 104u, 108u, 112u, 116u};
                for (std::size_t i = 0; i < inputs.size(); ++i) {
                    if (inputs[i].offset != offsets[i] || inputs[i].width != offsets[i + 1] - offsets[i] ||
                        (i != 4 && i != 5 && inputs[i].source != "depot")) {
                        return {};
                    }
                }
                if (draw_projection(item)) {
                    if (digest == "91ac66d14177746be0a09e25dfc0984d30d5ce917a3f8dc749a97400063e96ce") {
                        return "staticDrawSelector";
                    }
                    const bool full = digest == "e05c29df25e432e3c3486702d73e214c5ed3f3b59190e76c1783f082d4b8dc16";
                    if (full || digest == "bafcb5a386e502499798b55020c7f5cc9dc31469bcefe452baaa801b4c7ebe91") {
                        float_position = full;
                        return "skinDrawSelector";
                    }
                }
                if (digest == "88516f4c7e0d37b07392826f415b41dcf0727ecabc1aacc2d970eb0d385802db") {
                    return "skinCompactSelector";
                }
                if (digest == "e60e95af355526f3b05e3200c815efe1b0a3b3143213bd766c4250eff006958a") {
                    return "matrixSelector";
                }
                if (digest == "71990ff77a7b2f77cfbc64fd64caf2e65f1801e8b3a3a4050c62a518268efcdd") {
                    float_position = true;
                    return "selectorAlpha";
                }
                if (digest == "1c45b46c7df2ca4fdf761af92fc6a76e8aa555a3feb6a0cfacf65b830900448b") {
                    return "staticSelector";
                }
                if (digest == "99f9bd38a12060be6c5bc186a1b81a13e99164460d2dc0ecac7c6b9c8f46864e") {
                    return "selectorAlpha";
                }
            }
            // 80a856a0 的 set2 在原色开关前插入风索引。关闭损伤时不访问损伤矩阵。
            if (instance->capacity == 144 && little<std::uint64_t>(item.shader.shared, 40) == 9106830562357947168ull &&
                little<std::uint64_t>(item.shader.shared, 32) == 4606370377203816357ull && inputs.size() == 6 &&
                inputs[0].source == "missing" && inputs[0].offset == 0 && inputs[0].width == 64 &&
                hex_bytes(inputs[0].identity) == "63b2539405d0b37bf3d3b2ff0100457b" &&
                inputs[1].source == "wind_index" && inputs[1].offset == 64 && inputs[2].source == "missing" &&
                inputs[2].offset == 68 && inputs[2].width == 4 &&
                hex_bytes(inputs[2].identity) == "99304c6e738a2ead4a4fc3a10100ca83" &&
                inputs[3].source == "transform_address" && inputs[3].offset == 72 &&
                inputs[4].source == "stream_offsets" && inputs[4].offset == 76 && inputs[5].source == "missing" &&
                inputs[5].offset == 140 && inputs[5].width == 4 &&
                hex_bytes(inputs[5].identity) == "8a8962f3fb1e76c34a4fc3a1010051bc") {
                if (digest == "80a856a04b829ff52816c93331a187b20495c738873500bc59258676d55d1b68") {
                    return "windPartUV4";
                }
            }
            // 39bf1fcd 还使用 +64 的实例分支。独立观察显式选原材质颜色，关闭 +136 的动态损伤。
            if (instance->capacity == 140 && little<std::uint64_t>(item.shader.shared, 40) == 17191068649800743405ull &&
                little<std::uint64_t>(item.shader.shared, 32) == 4506868922802730573ull && inputs.size() == 5 &&
                inputs[0].source == "missing" && inputs[0].offset == 0 && inputs[0].width == 64 &&
                hex_bytes(inputs[0].identity) == "63b2539405d0b37bf3d3b2ff0100457b" && inputs[1].source == "missing" &&
                inputs[1].offset == 64 && inputs[1].width == 4 &&
                hex_bytes(inputs[1].identity) == "99304c6e738a2ead4a4fc3a10100ca83" &&
                inputs[2].source == "transform_address" && inputs[2].offset == 68 &&
                inputs[3].source == "stream_offsets" && inputs[3].offset == 72 && inputs[4].source == "missing" &&
                inputs[4].offset == 136 && inputs[4].width == 4 &&
                hex_bytes(inputs[4].identity) == "8a8962f3fb1e76c34a4fc3a1010051bc") {
                // 695d2d73、5e067bf4 与各自四 UV 程序的 36 个共同输出逐项一致。
                if (digest == "dca79479bd405e98102e29aac55d09425b2741e7c5f65ab998b56a429ed8baa5") {
                    float_position = true;
                    return "staticIntactLayered";
                }
                if (digest == "dd203324381ee534810128c2c8ff4b5ef49f248148f6ff50c4f3daec442bfbb0") {
                    return "staticIntactLayered";
                }
                if (digest == "a687e250d7a1932ab64c5bdf11741eb408983f294c78e2635754eb8d04c8a9ca") {
                    return "rigidIntactLayered";
                }
                if (digest == "552197f98d18f87e93f0bd433caa1bfaaf67475585c364e8b256f953b10a6646") {
                    return "matrixIntactLayered";
                }
                if (digest == "dfb66c92c4836095e299eca2bd9dfd3ba51609460188d95bf880ac38f5792cf6") {
                    return "matrixIntactUV4";
                }
                if (digest == "43773ef28868dfe314eda6c06ba6fba90510d82567945404f03d53e89cd5f5d9") {
                    return "rigidIntactUV4";
                }
                if (digest == "74d45569d41f72e63de1a16cf15fc08244f8f2456ef58977d6b2a6eae853474d") {
                    return "staticIntactUV4";
                }
                if (digest == "f226730da6d9210118099a3ee20b3bfecf575bf4c59ecfe801b3f24163917b46") {
                    float_position = true;
                    return "rigidIntactUV4";
                }
                if (digest == "11a8adc27a1349ef36d1b70e6759f4f2bc4c8d248b7d077380065f31795a665a") {
                    float_position = true;
                    return "staticIntactUV4";
                }
            }
            // b7613fb6 的 t4..t19 对应流表 +68。未破坏视图仅上传 +64 起的连续 17 个字。
            if (instance->capacity == 136 && little<std::uint64_t>(item.shader.shared, 40) == 8659665961988822660ull &&
                little<std::uint64_t>(item.shader.shared, 32) == 4506868922802730573ull && inputs.size() == 4 &&
                inputs[0].source == "missing" && inputs[0].offset == 0 && inputs[0].width == 64 &&
                hex_bytes(inputs[0].identity) == "63b2539405d0b37bf3d3b2ff0100457b" &&
                inputs[1].source == "transform_address" && inputs[1].offset == 64 &&
                inputs[2].source == "stream_offsets" && inputs[2].offset == 68 && inputs[3].source == "missing" &&
                inputs[3].offset == 132 && inputs[3].width == 4 &&
                hex_bytes(inputs[3].identity) == "8a8962f3fb1e76c34a4fc3a1010051bc") {
                if (digest == "c29ca0ca13af72dd10866e0a8d6ea41d695d04d3172674110facd8f0361a248d") {
                    return "staticGroundBlendUV2";
                }
                if (digest == "298d671bcb7088a09ffd2ec63cd7a352fb8ae69d05c2bf39cd37c2514481d2c1") {
                    return "staticGroundBlend";
                }
                // b0bd656d 与 01083180 的 35 个共同输出分量一致，少写附加层使用的局部 XYZ。
                if (digest == "b0bd656d884eb6beb444645624cd18e3d6110695b494050f5f3689cd8fe16f47") {
                    return "staticIntactProjected";
                }
                if (digest == "01083180f7bcc865f8a22c7569ce687f20296b0158adc13723de14fc163d20d2") {
                    return "staticIntactProjectedLayer";
                }
                if (digest == "c010af71bf78c60751fe4d687dfe0b3bd601c054ce34ed59f21a6054c6e6f70f") {
                    return "intactProjectedLayer";
                }
                if (digest == "ce87bb50452365f3d0a41f2494b03fdd70fc0b33d9131028ab468dd4bae1b408") {
                    float_position = true;
                    return "intactProjectedLayer";
                }
                if (digest == "34644c99305d3be2bc548a67d5f9055c80014ba7fe923be9715884ffe24c15d3") {
                    float_position = true;
                    return "intactProjected";
                }
                if (digest == "b7613fb652beee887e557720bdf1e8142e23a6a3ed39d397b76e468404de0bc9") {
                    return "intactProjected";
                }
            }
            if (instance->capacity == 96 && little<std::uint64_t>(item.shader.shared, 40) == 2526149639687541824ull &&
                inputs.size() == 9 && inputs[5].source == "transform_address" && inputs[5].offset == 20 &&
                inputs[6].source == "stream_offsets" && inputs[6].offset == 24 &&
                std::ranges::all_of(inputs, [](const auto &field) {
                return field.offset == 20 || field.offset == 24 || (field.source == "depot" && field.width == 4);
            })) {
                if (digest == "cd3e127e7ef5054933f915138e68427af736811b158f50cf688ce435cce75554") {
                    return "skinCoatingArray";
                }
                if (digest == "72e28b32d1043d4d546db2ba71374d87c81a8bfc1917e89bec2564ea587b12b8") {
                    return "staticCoatingArray";
                }
                if (digest == "0f5994c7c1ab361f9ca96eeb32fb37808aa4b115ff845d442adae0cebf6f5122") {
                    float_position = true;
                    return "rigidCoatingArray";
                }
                // 892bc91c %77..109。96 字节记录，t10 低半字选矩阵，t9 最高字节给磨损权重。
                if (digest == "892bc91ce177dbedc5832e618f397675e289ca39c768e01daf9115507bc90c77") {
                    return "matrixCoatingArray";
                }
                if (digest == "842dd7d73a6b693a82473dd06f39433c64bd16ffa8345366fa5d1c59e4139b47") {
                    return "rigidCoatingArray";
                }
                if (digest == "f36bdd03ca586b90a126acb813aded025e0784a9a3c5c2de72e8b5dfb91697c2") {
                    float_position = true;
                    return "staticPanel";
                }
                if (digest == "ef28b54c748b07adc399232f02574f968b677221dcdf9b1a6d4b84883d7efa0a") {
                    return "staticPanel";
                }
                // daabc63c %77..89 取 t10 低半字选部件矩阵，其余流沿用 96 字节面板布局。
                if (digest == "daabc63cd0ff7daeaad3113394f50d3d79eb089b014a319ec6550d534e672b21") {
                    return "matrixPanel";
                }
                if (digest == "0016a722de1448159a06ead3476cc48d3f42375c1ab6135e66f9fe8d6f101600") {
                    return "rigidPanel";
                }
                if (digest == "8f4814d588af6a3dba174fd61aa47fb8eb820ef909dbc365d24ed54ad4588b38") {
                    return "matrixPaint";
                }
                if (digest == "6f0cfa2f0bd6ceb8dcc0427698aac4311a0db73e371ea5b9ff6e3bd537166ef0") {
                    return "rigidPaint";
                }
                if (digest == "721c77aef213ee3dc9cc54e15c691cbff2cb9e70923f301b07a3daaa425f53e5") {
                    return "staticPaint";
                }
            }
            const auto set2 = little<std::uint64_t>(item.shader.shared, 40);

            if ((set2 == 958498962875644209ull || set2 == 7639012675827768932ull || set2 == 2141407851929190802ull) &&
                inputs.size() >= 3 && inputs[0].source == "depot" && inputs[0].offset == 0 &&
                inputs[0].value.size() == 4 && inputs[1].source == "transform_address" && inputs[1].offset == 4 &&
                inputs[2].source == "stream_offsets" && inputs[2].offset == 8 && inputs[2].width == 64) {
                const auto resources = little<std::uint64_t>(item.shader.shared, 24);
                const auto state = little<std::uint64_t>(item.shader.shared, 32);
                if (set2 == 958498962875644209ull && resources == 6081064104794025378ull && inputs.size() == 3 &&
                    instance->capacity == 72 && hex_bytes(inputs[0].identity) == "adebb46cb83c1d1fc1b1a01401803bc9" &&
                    ((state == 873635316803841787ull &&
                         digest == "86f1f41fa48820d351d958da3111f6cb3cda03d58a6f5749babdfb96b949acff") ||
                        (state == 8285215613031111052ull && draw_projection(item) &&
                            digest == "f24f38a4450fffe21bc34cb372fccd1b9e7e7fa74c096c60d3183e6607e31f5e"))) {
                    return "skinSignal";
                }
                if (set2 == 2141407851929190802ull && state == 11435872140838836193ull && inputs.size() == 3 &&
                    instance->capacity == 72 && hex_bytes(inputs[0].identity) == "bc5b4e2f0c9a667b4a4fc3a101801434" &&
                    (resources == 7808674677104882432ull || resources == 16998036155507195352ull) &&
                    digest == "91c23a6debdd6813beed05d99232bd5d0d06c51b18d798fb9296b598f1a9a134") {
                    return "weaponMaskDepth";
                }
                if (set2 == 2141407851929190802ull && state == 400708363356553842ull && inputs.size() == 3 &&
                    instance->capacity == 72 && hex_bytes(inputs[0].identity) == "bc5b4e2f0c9a667b4a4fc3a101801434" &&
                    draw_projection(item)) {
                    if (resources == 16998036155507195352ull) {
                        if (digest == "feb315cce607e7d2ba1cce5367384ae24d5cd41a71d971df18cef75e6b780f55") {
                            item.float_position = true;
                            return "staticWeaponMaskDepth";
                        }
                        if (digest == "df5025dd7ddb6d6e3e80f40a264ff4e4b5e0db7f7e37c33bb1b445403441c264") {
                            return "staticWeaponMaskDepth";
                        }
                        if (digest == "4771ad106c1b407abe9e3f732f2d890da4ce278b9f6b6d3657c53ef6aaf23f24" ||
                            digest == "9d39a14a2c39dca012bc4bed3278ca39d8cf0dcf7eb67c49cd33567da31100a2") {
                            item.float_position =
                                digest == "9d39a14a2c39dca012bc4bed3278ca39d8cf0dcf7eb67c49cd33567da31100a2";
                            return "weaponMaskDepth";
                        }
                    }
                    if ((resources == 16998036155507195352ull || resources == 7808674677104882432ull) &&
                        digest == "f083bca7366cf983f18d882bab0e71f4fcb633708c21d961e2620fe40ddb60fe") {
                        return "weaponMaskDepth";
                    }
                }
                if (set2 == 7639012675827768932ull && resources == 2993996916057341261ull && inputs.size() == 4 &&
                    instance->capacity == 84 && hex_bytes(inputs[0].identity) == "08bda3ba565b4941c1b1a01401803d5b" &&
                    inputs[3].source == "depot" && inputs[3].offset == 72 && inputs[3].value.size() == 12 &&
                    hex_bytes(inputs[3].identity) == "f899a1da60027ed9f11af8250180581e" &&
                    ((state == 11435872140838836193ull &&
                         digest == "572842fd2363555e84b3119d5f65d8477f6cc0bf1c6b1708c62d3943623decfc") ||
                        (state == 400708363356553842ull && draw_projection(item) &&
                            (digest == "7cee6998ffb1db57e76312cc9c6ed0a5766a3082e3ef3724aff2ab776134d690" ||
                                digest == "e35703f8e9c04d4749b51ca57f80fdb7bada8702c0c31a38795cb5adc76998b9")))) {
                    item.float_position = digest == "e35703f8e9c04d4749b51ca57f80fdb7bada8702c0c31a38795cb5adc76998b9";
                    return "skinMaskedGlass";
                }
                return {};
            }
            // 镜片实例的径向排列多一个相位字，贴图环带排列少一个缩放字。
            const bool float_reticle = digest == "f6c75d7a362b70a9151bf257549a8c6296d3b7955226c6b441600b8f8692e434";
            const bool static_radial = set2 == 2684647697209312353ull &&
                digest == "cadb317df52dd305b22505e59ef46d2469db8a677d3a485a4a1b0f5148f46cd8";
            const bool opaque_lens =
                float_reticle || digest == "dfac32b887a5f48f796fdbc55587da5aa0a6965432e3bfbd8c3019d1b43ae33c";
            const bool radial_lens = set2 == 2684647697209312353ull;
            const bool mapped_lens = set2 == 15218259632171079194ull;
            const bool float_edge = digest == "4113242264e77302b26c1904269e34e04f6f460c85c9608efee9c8df372c9a15";
            const bool edge_reticle =
                float_edge || digest == "eafcb4fe7ccdb177dd200424dc267f4312a26a57a662d39fe975995411287f29";
            if (mapped_lens || radial_lens || set2 == 3893368649116621698ull) {
                // 4cc14db5 的 Half4 位置沿用 eafcb4fe 的解码，六处实例加载均前移一个字。
                const bool float_mapped = digest == "2e55a4299bfa37bf26296a2e618698cc6d48ac4be6c0295433a088d416a32411";
                const bool half_mapped = digest == "4cc14db5a3f72d2da2fea7f4c8a401d1c226d3251b2c120e2827bad9c10e0f09";
                if (mapped_lens && ((!float_mapped && !half_mapped) || !draw_projection(item))) {
                    return {};
                }
                if ((opaque_lens || edge_reticle) && (opaque_lens != radial_lens || !draw_projection(item))) {
                    return {};
                }
                const auto shift = radial_lens ? 4u : 0u;
                const auto matches =
                    [&](std::size_t index, std::uint32_t offset, std::uint32_t width, std::string_view identity) {
                    const auto &field = inputs[index];
                    return field.offset == offset && field.width == width && field.source == "depot" &&
                        field.value.size() == width && hex_bytes(field.identity) == identity;
                };
                const bool float_lens =
                    !radial_lens && digest == "ccd8a27e09d2f4dbcac188d3c975b99bf0fa1a2810ebdff02ff1ac3290c2b074";
                const auto first = radial_lens ? 2u : 1u;
                const auto tail = first + (mapped_lens ? 1u : 2u);
                const auto transform = mapped_lens ? 24u : 28u + shift;
                const auto &shared = item.shader.shared;
                if (little<std::uint64_t>(shared, 24) !=
                        (mapped_lens           ? 13445447171030100245ull
                                : edge_reticle ? 9957181801246855882ull
                                : opaque_lens  ? 16481407330678475080ull
                                : radial_lens  ? 14896028078037802179ull
                                               : 18346416238770898106ull) ||
                    little<std::uint64_t>(shared, 32) !=
                        (mapped_lens || opaque_lens || edge_reticle ? 4919977693197398764ull
                                : radial_lens && !static_radial     ? 985225976449064339ull
                                                                    : 9773030381710090838ull) ||
                    (!mapped_lens && !opaque_lens && !edge_reticle && !static_radial && !float_lens &&
                        digest !=
                            (radial_lens ? "cf102a74d4d2a160d99aa2bcba915b7cfaf5a3617df5560bb8121ca3215fcccf"
                                         : "ea3a2c9e8d3632fa686bca2c37fd237555c4e46a855f56acf9c14fe82d1ab57b")) ||
                    inputs.size() != tail + 6 || instance->capacity != transform + 76 ||
                    !matches(0, 0, 4, "b6dbde39a604f32332117934018028a4") ||
                    (radial_lens && !matches(1, 4, 4, "7fb8ced81a65fb39c1b1a01401800e4f")) ||
                    !matches(first, 4 + shift, 12, "31857d3d8d35c645f11af82501803888") ||
                    (!mapped_lens && !matches(first + 1, 16 + shift, 4, "f65b617602f0b64dc1b1a014018011d7")) ||
                    !matches(tail, transform - 8, 4, "7f0a75992c3ca37bc1b1a0140180130d") ||
                    !matches(tail + 1, transform - 4, 4, "f53523d2b534fa97c1b1a014018004dc") ||
                    inputs[tail + 2].offset != transform || inputs[tail + 2].width != 4 ||
                    inputs[tail + 2].source != "transform_address" || inputs[tail + 3].offset != transform + 4 ||
                    inputs[tail + 3].width != 64 || inputs[tail + 3].source != "stream_offsets" ||
                    !matches(tail + 4, transform + 68, 4, "38111d4c9a1658bb4a4fc3a1018011a6") ||
                    !matches(tail + 5, transform + 72, 4, "8d38219bc024d3f7c1b1a01401807e11")) {
                    return {};
                }
                item.float_position = float_lens || float_reticle || static_radial || float_edge || float_mapped;
                if (mapped_lens) {
                    return "skinMappedReticle";
                }
                if (edge_reticle) {
                    return "skinEdgeReticle";
                }
                if (static_radial) {
                    return "staticRadialGlass";
                }
                if (opaque_lens) {
                    return "skinReticle";
                }
                return radial_lens ? "skinRadialGlass" : "skinScopeGlass";
            }
            const bool patch_bank = set2 == 8997326853215342384ull;
            if (patch_bank || set2 == 14634799749524651370ull) {
                const auto transform = patch_bank ? 136u : 132u;
                if (instance->capacity != transform + 100 || inputs.size() != 34 + unsigned(patch_bank) ||
                    little<std::uint64_t>(item.shader.shared, 24) != 519193403101141934ull ||
                    little<std::uint64_t>(item.shader.shared, 32) !=
                        (draw_projection(item) ? 421061589477125065ull : 11456225366959407416ull) ||
                    !std::ranges::all_of(inputs, [&](const auto &field) {
                    if (field.offset == transform + 4) {
                        return field.source == "stream_offsets";
                    }
                    if (field.offset == transform) {
                        return field.source == "transform_address";
                    }
                    if (patch_bank && field.offset == 112) {
                        return field.source == "render_bones_address";
                    }
                    return field.source == "depot" && field.width % 4 == 0;
                })) {
                    return {};
                }
                if (draw_projection(item)) {
                    if (patch_bank ||
                        item.shader.stage_digests[1] !=
                            "1865863fd4429bc142b7fa9e50ebbf397506f77a2c4b32fcc8d713352c17a2d6") {
                        return {};
                    }
                    if (digest == "e9575df043c14c3fcd4762099f2da7e19a725b77efac5da5dd423f322d656a19") {
                        item.four_weights = true;
                        return "skinPatch";
                    }
                    if (digest == "352c041ce95ec16031f07ca84e5a76a5136a2bb38f15eea138de7e0e010cce14") {
                        item.four_weights = true;
                        float_position = true;
                        return "skinPatch";
                    }
                    if (digest == "cfb7bc77eb2ad4f5bc829ca8b23ddd0593ac23f629b4d783aaa900924479add3") {
                        return "skinPatch";
                    }
                    if (digest == "bbb8d9bdfe2dae2034593fbe04ece869f2de51bb09438ebceca71bd40fe039f9") {
                        float_position = true;
                        return "skinPatch";
                    }
                    return {};
                }
                if (item.shader.stage_digests[1] ==
                    "1865863fd4429bc142b7fa9e50ebbf397506f77a2c4b32fcc8d713352c17a2d6") {
                    return {};
                }
                if (!patch_bank && digest == "be33efd3aa0055ef427f396590fe8fb706ca481c14f8003d82e13f83246f7850" &&
                    item.shader.stage_digests[1] ==
                        "e3cb6c22074f1ef99a99b41e4a12ed77b063d7e1f320b168e3bfbd9025be11c5") {
                    return "staticPatch";
                }
                // 1f753b11 %70..184。单地址布局的八权重使用 +132 变换和 +172..184 的两组索引与权重。
                if (digest ==
                    (patch_bank ? "b676f47cc5fd75884869ef70ee7d7f4648d255d9a0bc7e74b61ed815be042d3a"
                                : "1f753b11bc335785699fd4ce6c12809061e8f282243af6f2b0ebdba1a2e18c6b")) {
                    return "skinPatch";
                }
                if (digest ==
                    (patch_bank ? "4356c36f20731a57176cdbac32ce30b6efcbcc5cc5ba1eb1f9144fe692587c97"
                                : "6cbec80bd0e95aea97b001b9458cd08c6539edf1dee619e96b76bc6e2382d1ef")) {
                    item.four_weights = true;
                    return "skinPatch";
                }
                return {};
            }
            const bool dual_patch = set2 == 8170836243190139328ull;
            if (dual_patch || set2 == 2619231017895343828ull) {
                const auto transform = dual_patch ? 20u : 16u;
                if (instance->capacity != transform + 68 || inputs.size() != 6 + unsigned(dual_patch) ||
                    little<std::uint64_t>(item.shader.shared, 24) != 18063817068077024043ull ||
                    little<std::uint64_t>(item.shader.shared, 32) !=
                        (draw_projection(item) ? 11988832833743930360ull : 4577252537516661095ull) ||
                    !std::ranges::all_of(inputs, [&](const auto &field) {
                    if (field.offset == transform + 4) {
                        return field.source == "stream_offsets";
                    }
                    if (field.offset == transform) {
                        return field.source == "transform_address";
                    }
                    if (field.offset == 16) {
                        return field.source == "render_bones_address";
                    }
                    return field.offset < 16 && field.width == 4 && field.source == "depot";
                })) {
                    return {};
                }
                if (draw_projection(item)) {
                    if (dual_patch ||
                        item.shader.stage_digests[1] !=
                            "5e3e9ce2c57f07d56061cd29aaedef6dbce6db4be868f5bbb5594e09d0fd5768") {
                        return {};
                    }
                    if (digest == "8f97e8337d98a15ee5e3bad83c7b196e92c034d1c87265240dfe213722ae3f24") {
                        item.four_weights = true;
                        return "patchDepth";
                    }
                    if (digest == "1d803bf4a0d9494a42445cfe87e6e6d9e01613d45c9b97d63fbf81679d3fb00c") {
                        item.four_weights = true;
                        float_position = true;
                        return "patchDepth";
                    }
                    if (digest == "613cb699db0b3fed4b696b99276c3a6c4ea257f2360340be36a57b09f69cc466") {
                        return "patchDepth";
                    }
                    if (digest == "58962f2e2b4227e069d514dfe38b9ed12e42ad0a22ffd0a70f01928a953fa301") {
                        float_position = true;
                        return "patchDepth";
                    }
                    return {};
                }
                if (item.shader.stage_digests[1] ==
                    "5e3e9ce2c57f07d56061cd29aaedef6dbce6db4be868f5bbb5594e09d0fd5768") {
                    return {};
                }
                if (!dual_patch && digest == "1ffc32e7e9e87a9882292cbac5302025a89f134b32a72f4a5ecec8e7b99f40d8" &&
                    item.shader.stage_digests[1] ==
                        "56b31221ee9bb4eb162166a34b90e84aa08b120a882b66d3dfd6e7723879b530") {
                    return "staticPatchDepth";
                }
                // deb4b9b4 采用 +16 变换，+24..36 是八权重流，+40..48 是颜色与两组 UV。
                if (digest ==
                    (dual_patch ? "8c73d82d65417211be510ee5a078446958de479ead6d4e895f28f30771aefb64"
                                : "deb4b9b4cb8875a46187f77cbd9505e3bd066eeadf59a7893a5d9eb8f0244f74")) {
                    return "patchDepth";
                }
                // 223a6af4 与 1d81dfbb 都只取四个权重，前者在 +32 取权重并将颜色和 UV 后移两槽。
                if (!dual_patch && digest == "223a6af4ed6cf182ce3294069d6859be2c4d3e8c7589bdc23942d1632d24854c") {
                    item.four_weights = true;
                    return "patchDepth";
                }
                if (digest ==
                    (dual_patch ? "070bf6cdf87a7f18be71c9287c587a275016f6c729500d59b42693dccd851c3e"
                                : "1d81dfbba9212fd8ff3fbe1d27e9962f3eab6596c8440f8ad9452dc289f9056a")) {
                    item.four_weights = true;
                    item.compact_mask = true;
                    return "patchDepth";
                }
                return {};
            }
            if (set2 == 1966115611757735798ull && instance->capacity == 72 && inputs.size() == 3 &&
                inputs[0].source == "transform_address" && inputs[0].offset == 0 &&
                inputs[1].source == "stream_offsets" && inputs[1].offset == 4 && inputs[2].source == "depot" &&
                inputs[2].offset == 68 && inputs[2].value.size() == 4) {
                if (digest == "e1a22de8803358681fbd4b3f86d4b47d17d73463eff2bf1eb66c5b2f051a5214") {
                    return "poolVertex";
                }
            }
            if (set2 == 1537880030466578998ull && instance->capacity == 84 && inputs.size() == 6 &&
                inputs[0].offset == 0 && inputs[1].offset == 4 && inputs[2].offset == 8 &&
                inputs[2].source == "transform_address" && inputs[3].offset == 12 &&
                inputs[3].source == "stream_offsets" && inputs[4].offset == 76 && inputs[5].offset == 80 &&
                std::ranges::all_of(inputs, [](const auto &field) {
                return field.offset == 8 || field.offset == 12 || (field.source == "depot" && field.value.size() == 4);
            })) {
                if (digest == "c54d92bd917296108c9e4aba6e6bfe632f06569a8ee9406acba848d3f75e3b87") {
                    return "timerVertex";
                }
            }
            // 9d88d4a9 + dc21ef1b：发光强度来自 ColorIntensity，颜色可由 Depot 或贴图替换。
            if (set2 == 9856572467499652483ull && instance->capacity == 116 && inputs.size() == 9 &&
                inputs[4].offset == 28 && inputs[4].source == "transform_address" && inputs[5].offset == 32 &&
                inputs[5].source == "stream_offsets" && inputs[7].offset == 100 && inputs[7].value.size() == 12 &&
                inputs[8].offset == 112 && inputs[8].value.size() == 4) {
                if (digest == "6174b7c2a78f8801c117ea64babe7461bb635400356c51128ac877e24dab3eaa" ||
                    digest == "cdb2b4d1b3db208e5f613ad21b0cf239dbbbccf964aec9fced6da4ff0fa3570c") {
                    return "displayVertex";
                }
                if (digest == "6f54f4b3ba0c5e1a782243d63498b9fcfcf7b7b0dcf41bc6daedc3154d5d25c1") {
                    float_position = true;
                    return "staticDisplay";
                }
                if (digest == "e217d203b021b36c969795859995f92a0ee5d057be9ec26c090bc84387f9a547" ||
                    digest == "ffeab87a6e67287ec489cd39550759bf3befa14a532ff0650ea16711a06031af") {
                    return "staticDisplay";
                }
            }
            if (set2 == 1125303692174757447ull && instance->capacity == 120 && inputs.size() == 10 &&
                inputs[2].offset == 8 && fixture_parameter(inputs[2].source) && inputs[4].offset == 28 &&
                inputs[4].source == "transform_address" && inputs[6].offset == 36 &&
                inputs[6].source == "stream_offsets" && inputs[5].offset == 32 && inputs[5].value.size() == 4 &&
                inputs[8].offset == 104 && inputs[8].value.size() == 12 && inputs[9].offset == 116 &&
                inputs[9].value.size() == 4) {
                if (digest == "4b5fa9a2b6888a986d95d5574892654cec5d32aa2b44cbd48b4f82644a2e4097") {
                    return "matrixFixture";
                }
                if (digest == "9d88d4a990d1c60e56f7316dba1a21a90edae3247a8593eda379ee4bd142e7c7") {
                    return "fixtureVertex";
                }
                if (digest == "7f8ff82ce1af4b3643e9469ad143d321e8d0097e9e4748e78cac3773772e42a3") {
                    return "staticFixture";
                }
                if (digest == "0a5ab5e8be41f2d5587183b3e4ec8525514ee380942895f5c0398d6549203659") {
                    return "matrixFixtureUV4";
                }
                if (digest == "0addd01e068161df8a9f7b87f83a476b46b98c745c5379261fd0f05a5efc05f1") {
                    return "staticFixtureUV4";
                }
                if (digest == "2ec973fa789004ac66ce71f80aa4ad1610489b6acf4d575be3ab3abdbac56b4a") {
                    return "directFixtureUV4";
                }
                if (digest == "802f4ac5a2a85993ec3d9a86f6657d7a359770e8c4c8fec89e91952ee9fe08af") {
                    return "rigidFixtureUV4";
                }
                return {};
            }
            // 面罩的辅助骨骼表、投影来源、位置格式与权重组分别由顶点程序确定。
            struct VisorVertex {
                std::string_view hash;
                std::string_view entry;
                bool auxiliary;
                bool projected;
                bool full_position;
                bool four_weights;
            };
            static constexpr VisorVertex visor_vertices[]{
                {"060986fe9408e2a57ff2fc29a838c32e10d6466ac026e4ce021f02a6c983f0a5",
                    "skinVisor",
                    false,
                    false,
                    false,
                    true},
                {"62531d680bd23f628afa391c2abbdbd186c15a20945874ec36f696689ad1f256",
                    "skinVisor",
                    false,
                    false,
                    true,
                    true},
                {"cb4bdb03bff08373422feaee1cfcd72c7eeb4f7eea9745df78e3ab6e995ca09d",
                    "skinVisor",
                    false,
                    false,
                    false,
                    false},
                {"e3cd42a3e93763c37e49c4de26a238f7a079c27464e39fe3a932a9077e2367b6",
                    "skinMarkedVisor",
                    false,
                    false,
                    false,
                    true},
                {"3a07e87e8cd50e1d2363f1d4fc55821e2540275c6c20334c26829b652fef729f",
                    "skinMarkedVisor",
                    false,
                    false,
                    true,
                    true},
                {"f742ba8d632e60c40be7b8599da5afdebe2fee13401bf1fce682bca1eabd51b7",
                    "skinMarkedVisor",
                    false,
                    false,
                    true,
                    false},
                {"cd5377f5d84f6f9648fb0d9a521cf6e76c3b48f31676d2a0cc1961dab71b0434",
                    "skinVisor",
                    false,
                    true,
                    false,
                    true},
                {"0a69c6d4ddbb5fb7af8573c91729d421af5ae1601fafa237753cf4a27420a70b",
                    "skinVisor",
                    false,
                    true,
                    true,
                    true},
                {"49179465e0d634d877bf84684da1df8c7ce58cd311611ecebfe3ea4987d1303a",
                    "skinVisor",
                    false,
                    true,
                    false,
                    false},
                {"49d2aa90ebb858f1e77e4d2decdca75802033a845c54fc48c3539aa70c4d6995",
                    "skinVisor",
                    false,
                    true,
                    true,
                    false},
                {"2bf142c1e00c4f57f78739ebb4e61e8444fc215628c872060694be28a77c907f",
                    "skinMarkedVisor",
                    false,
                    true,
                    false,
                    true},
                {"bfbacd05013d9bd7b82cd9eb401c1aa84bf00caec9c33308816f4b853b0cbdda",
                    "skinVisor",
                    true,
                    false,
                    false,
                    true},
                {"8463ac1da27dc9d2e53898b151e80b776e77d9ede4e9553b77c38affe41827f3",
                    "skinVisor",
                    true,
                    false,
                    true,
                    true},
                {"2e8668d7c41c240c1b6c74e824e83fc132cc0e00ac47f6e4f6ba687915187cfe",
                    "skinVisor",
                    true,
                    false,
                    false,
                    false},
                {"8d00afe1e468427786b22ae83b3c97a0797506fe52cb7513961fde568c2ee988",
                    "skinVisor",
                    true,
                    false,
                    true,
                    false},
                {"8f5f180a5862e9f163f846508b8adeb8b23d1c0d7f4a7668c605f96aa36ee406",
                    "skinMarkedVisor",
                    true,
                    false,
                    false,
                    true},
                {"a1733ec00e22faefecf068ad282c4b8889277259b8f9379fe17dcf297b879d15",
                    "skinMarkedVisor",
                    true,
                    false,
                    true,
                    true},
                {"835e1786c7d414bad9d68daa14d680d54cf933438dfd1ab33e0f72ef7b739c05",
                    "skinMarkedVisor",
                    true,
                    false,
                    true,
                    false}};
            if (const auto v = std::ranges::find(visor_vertices, digest, &VisorVertex::hash);
                v != std::end(visor_vertices)) {
                const auto set1 = little<std::uint64_t>(item.shader.shared, 32);
                if ((v->projected ? set1 != 8285215613031111052ull || !draw_projection(item)
                                  : set1 != 873635316803841787ull) ||
                    (v->auxiliary ? set2 != 13380142613959540992ull || instance->capacity != 72 || inputs.size() != 3 ||
                                inputs[0].source != "render_bones_address"
                                  : set2 != 3145314611154297880ull || instance->capacity != 68 || inputs.size() != 2) ||
                    inputs[inputs.size() - 2].source != "transform_address" ||
                    inputs.back().source != "stream_offsets") {
                    return {};
                }
                float_position = v->full_position;
                item.four_weights = v->four_weights;
                return v->entry;
            }
            // 3a95e0df 的变换地址和流表在 +160 和 +164，t18 在 +220。
            if (set2 == 15966227833979037896ull && instance->capacity == 232 &&
                little<std::uint64_t>(item.shader.shared, 32) == 4506868922802730573ull && inputs.size() == 7 &&
                inputs[0].offset == 0 && inputs[0].width == 64 && inputs[0].source == "missing" &&
                inputs[1].offset == 64 && inputs[1].width == 80 && inputs[1].source == "missing" &&
                inputs[2].offset == 144 && inputs[2].width == 12 && inputs[2].source == "depot" &&
                inputs[2].value.size() == 12 && hex_bytes(inputs[2].identity) == "f37a44ff845bfd8ef11af8250180bca6" &&
                inputs[3].offset == 156 && inputs[3].source == "missing" && inputs[4].offset == 160 &&
                inputs[4].source == "transform_address" && inputs[5].offset == 164 &&
                inputs[5].source == "stream_offsets" && inputs[6].offset == 228 && inputs[6].source == "missing" &&
                (digest == "a24bb1074ee6e27abc3035c728002ee13927b08a8341a9a08023611e982c042f" ||
                    digest == "3edbe21f96a30e05f331fe9afe015f08b62180f6876e267241fad6eb332cf314")) {
                // 3edbe21f %40..52 从 +164 指向的 Half4 流按 8 字节取 XYZ。
                float_position = digest == "a24bb1074ee6e27abc3035c728002ee13927b08a8341a9a08023611e982c042f";
                return "paletteVertex";
            }
            if (set2 == 3145314611154297880ull && instance->capacity == 68 && inputs.size() == 2 &&
                inputs[0].source == "transform_address" && inputs[1].source == "stream_offsets") {
                const auto draw = little<std::uint64_t>(item.shader.shared, 32);
                if (draw == 14550637335615638610ull &&
                    digest == "69ba67a214edfc3c1d1ef97c9a57f9787b5a7a1e128a85f1d0c1d37b8d6aef1f") {
                    return "skinDepth";
                }
                if (little<std::uint64_t>(item.shader.shared, 24) == 1934294477217269590ull &&
                    ((draw_projection(item) &&
                         digest == "e085cbecc75a6d439657c3dca3cde26230b5ea9894385abd4482b36805be25c7" &&
                         item.shader.stage_digests[1] ==
                             "eaa6108f9becb01537fa1e4c49279e7a6e0d0b5363f30262d1b02d87a76af78a") ||
                        (draw == 2960472835955637460ull &&
                            digest == "cf736bd8d2f4e185dd5cfa4f286e9f2ce1a1b3546d71266a3c1b61849c43390c" &&
                            item.shader.stage_digests[1] ==
                                "77c2c59d6fd008f9da6a04cbfe19b40bc3b50db1990294bc3e2cdd2efbc25440"))) {
                    return "skinLens";
                }
                if (digest == "87700709c7d826c8c1324712b40188f5c25da6e79812881298fdab1b00f072ba") {
                    return "skinDecal";
                }
                if (draw_projection(item)) {
                    if (digest == "a1546705fbfba7c865b877e06f433604abdd3e0c3ddda38ba4c5663a27f5ef35") {
                        float_position = true;
                        return "skinCanopy";
                    }
                    if (little<std::uint64_t>(item.shader.shared, 32) == 3515473558133356259ull) {
                        const auto resources =
                            std::ranges::find_if(item.shader.bindings, [](const ShaderBinding &table) {
                            return table.source == 0 && table.category == 0 && !table.register_base && !table.space;
                        });
                        if (resources == item.shader.bindings.end() || resources->capacity != 18 ||
                            hex_bytes(resources->mappings) != "00000000ffff030001000000ffff010002000000ffff0100" ||
                            hex_bytes(resources->identities) !=
                                "bfe8d822276e746d3dd584cc0100b71293b0df4f54b2f3953dd584cc010061a8"
                                "07dcf4adf1a9f33d3dd584cc10000f04") {
                            return {};
                        }
                        if (digest == "0f24113cc7a0a633e32812498df265c26ee99275e83d0168853e5829438cc06f") {
                            return "armMaskDepth";
                        }
                        if (digest == "7a38a317d343bdfe17b074cc522122d874dd6b2fc9c5347627ea718cecd032cd") {
                            float_position = true;
                            return "armMaskDepth";
                        }
                        if (digest == "2f9d5a08990f7f02d9b10a3dd69aabef00fde1449679f59db9087213ca3a8288") {
                            return "skinEightDepth";
                        }
                        if (digest == "2f9289acf808f2c93f292ca44dbc7b829a973441f53fb3541bd6e68dabb8bb1a") {
                            float_position = true;
                            return "skinEightDepth";
                        }
                        if (digest == "49c4130d6a7857ad9604daaad64e2fb77da8f7a5452244e2bfb651100a74008d") {
                            item.four_weights = true;
                            return "skinEightDepth";
                        }
                        if (digest == "c1a79ee5187790bac25dec223c67ffc708b8582bef40336bbf638c4438c4ba8f") {
                            item.four_weights = true;
                            float_position = true;
                            return "skinEightDepth";
                        }
                        if (digest == "107a05295abdc2d825d998ac165b98cd1fcc61da5dbe8c2f6712bc556421bd9d") {
                            return "skinDepth";
                        }
                        if (digest == "0ce9d6c8cd7c45638b94b9c6c6e13789209642d324f4025494041eaea878011b") {
                            float_position = true;
                            return "skinDepth";
                        }
                        return {};
                    }
                    if (digest == "40052b4362d950e91e8e70195e64b1a7e9139d40e965c145e9aee3906ce8e8d8") {
                        return "skinEightDepth";
                    }
                    if (digest == "24e5ff0d857d5ec02736bb21a6eadf5bbaa76b0cd772f52d3ff1c7299de4b352") {
                        float_position = true;
                        return "skinEightDepth";
                    }
                    if (digest == "4884331f6c8de6aef222e0f0c4ab7b42a880b49c25a193f7ca71d6ac68ed73f3") {
                        return "skinEightMotion";
                    }
                    if (digest == "85121d3d8f0b278280902e636fc530eef50f38a80ead38e53606e959d635ad43") {
                        float_position = true;
                        return "skinEightMotion";
                    }
                    if (digest == "7c4809d55bfd5c29e886c6af80c0a1de45c5abd5b416184b9df74357a0b1f4e5") {
                        return "skinMotion";
                    }
                }
                if (digest == "5df34a072f75d799518a9fca28220a3d30c547a8b288e7bab9c505c87a66aac0") {
                    return "characterSelectorDepth";
                }
                if (digest == "eb4a202c6992592e8a14e0f73ebd9fb75b02ca7f6fe9b82f9fa18dbf67408f04") {
                    item.four_weights = true;
                    return "characterSelectorDepth";
                }
                // fa5cca49 的独立遮罩区段。四权重流分紧凑 Half4 与保留第二组位置的 Float3。
                if (digest == "debb90e60d13507650070db1a9a8d111d7e0c789078a165f46d76fae6eb772b5") {
                    item.compact_mask = true;
                    item.four_weights = true;
                    return "characterMaskDepth";
                }
                if (digest == "d104aab060435c0cdfebd6a2cbd068cd59205eb558de29bb6b85f5848e0553a0") {
                    item.four_weights = true;
                    float_position = true;
                    return "characterMaskDepth";
                }
                if (digest == "209b2618eb54803fa4ea84a0386481f077ee33dcbc90f1ffcd0aaa3a5d361e7d") {
                    return "characterMaskDepth";
                }
                if (digest == "e46e17d1bf4cb9cbedbb88715bb92637b3d03b21cf5f23c580982e7e55506594") {
                    float_position = true;
                    return "characterMaskDepth";
                }
                if (digest == "a8ab47f05e57678f1d5243932a72adfca13eabe755071db3a913b777365c2de0") {
                    item.four_weights = true;
                    float_position = true;
                    return "maskedCharacterDepth";
                }
                if (digest == "dcb335119334bd532a9967930155a54e95f98ad8a6b70002af6249b6a2d70535" ||
                    digest == "307f4b6f80889648047901b530d3f8d46d344ae92a654a0abca48dd7d2d8df4e") {
                    float_position = true;
                    return "maskedCharacterDepth";
                }
                if (digest == "d264e94ba426f6bc7435f0b008bb9d9868cf491fb0637721b4fa12bcde5bcc6e") {
                    return "poolDistortionVertex";
                }
                // 8f5d006f 与 8c26406f 只在关闭的雾路径中使用不同的采样器槽。
                if (digest == "12c7ae82ab5ff63bd6ee90c66bc123cca1c848e2698fb0757d14b551c9fe75e8" ||
                    digest == "b1937b70ac347e8177ad5cd287a0df005a8fcafeabdebe4aa1dc3759f3d085cb") {
                    return "softFlowVertex";
                }
                if (digest == "3a74550edc8b9217142ab94c1d5bc268cf8e62f80851c15f076fdfdc58c8d8a1") {
                    return "scrollMaskVertex";
                }
                if (digest == "c9ce8ad97e53d95e5fd0b08182326bebd020df46ea55cadd3fc8149ba2bfdbf0") {
                    return "poolVertex";
                }
                if (digest == "3efede36e4c8883e74e501add71d3c2182d82c79aac37ba91f536c0c7a20873c") {
                    return "staticDepth";
                }
                if (digest == "18d7a37fea2aa80d1081efc57e54a99208f727815159e8868e55be05e4ad9df8") {
                    return "staticHeightLayer";
                }
                if (digest == "67c7b67aa367a4ec5d3e2accae6ce2dab12e2bfa180695c3422b7f25b095f8c2") {
                    float_position = true;
                    return "skinCanopy";
                }
                if (digest == "f3d5ae47cf7c078186870aa4e6e8f8264f9e5802a4c4f27475b1be732ca8ab5f") {
                    return "skinCanopy";
                }
                if (digest == "4ec9f26273ab59f89955dc3193f693736c6741be2913e0fd4fba1610b16197a9") {
                    float_position = true;
                    return "skinEightDepth";
                }
                if (digest == "c709dabf947461f3c9e3c798cd13e0e6d5788151e82359ead4fbc8154c074563") {
                    item.four_weights = true;
                    float_position = true;
                    return "skinEightDepth";
                }
                if (digest == "ae118e6c56eec8ae11aab87c1c38e28d222866d0b22f5f4f2899a624c50d8009") {
                    return "skinEightLens";
                }
                if (digest == "7f5910b0c1ad01572fa5c2447933d3a4bf7bd8a50352394724b9dab9bda7a3d4") {
                    return "eyeMotion";
                }
                if (digest == "e45b941d56c8a36c197de368943a41671bb4887d08857d214e5d6e5123e5b156") {
                    return "faceMotion";
                }
                if (digest == "a6d589ac24502ce81948132633feebafb63d707e8dd890ea98c3b45ebbfa8caa") {
                    return "skinEightDepth";
                }
                if (digest == "1ba018a4cfe2a97373aa3806b272a2ebcb25c1134e79de61753926eaf59d504c") {
                    return "skinMotion";
                }
                if (digest == "714a3ca5c866fb8a0a438f90bce6072cad2203e674aacc160fa09337fda15aac") {
                    return "skinEightMotion";
                }
            }
            if (set2 == 14400216432736841151ull && instance->capacity == 116 && inputs.size() == 3 &&
                inputs[0].source == "edge_initial_matrix" && inputs[1].source == "transform_address" &&
                inputs[1].offset == 48 && inputs[2].source == "stream_offsets" && inputs[2].offset == 52) {
                // 88ca8074 %84..158 和 %221..259 先乘初始矩阵，666b6d47 %131..251
                // 两帧都乘相同的单位矩阵。只在此布局将其消去，后 68 字节保持静态绘制的布局。
                if (digest == "6287ced5646d18075df2db6b2ed9de201814fb600e29c9f14b3334845262d045") {
                    return "staticDepth";
                }
                if (digest == "b164c35383566ba6bd841c478f251fee8f87068d0bdbc90edfd56e3f778b332c") {
                    return "staticMaskDepth";
                }
                // 15d9bdbe 使用同一初始矩阵，仅传 t15 的选择字和第一组 UV，不读取部件号。
                if (digest == "15d9bdbeaf9f09db3a8a9efa0b7c9d2700a27c068628b9681513aab6d6db9093" &&
                    little<std::uint64_t>(item.shader.shared, 24) == 11233180290605221821ull &&
                    little<std::uint64_t>(item.shader.shared, 32) == 873635316803841787ull) {
                    return "edgeCompactBands";
                }
                if (digest == "88ca807420514079900e3412eb3f6848543fab809a191650189c9d28cdf0e183") {
                    return "edgeTintBands";
                }
                if (digest == "666b6d47015a441a9ed844230d95d5a17f9aa06ea2c590b86a2754fdaa4df638") {
                    return "edgeMotion";
                }
            }
            if (set2 == 14276016108374565388ull && instance->capacity == 72 && inputs.size() == 3 &&
                inputs[0].source == "depot" && inputs[0].offset == 0 && inputs[0].value.size() == 4 &&
                inputs[1].source == "transform_address" && inputs[1].offset == 4 &&
                inputs[2].source == "stream_offsets" && inputs[2].offset == 8 &&
                digest == "b90ce0d24dace7ba9bf780f2c691301f939d7b188aef927cf983e65e49917b45") {
                return "vehicleTint";
            }
            if (set2 == 3219496473719058077ull && instance->capacity == 72 && inputs.size() == 3 &&
                inputs[0].source == "depot" && inputs[0].offset == 0 && inputs[0].value.size() == 4 &&
                hex_bytes(inputs[0].identity) == "5f8935ce77694db6c1b1a0140180593e" &&
                inputs[1].source == "transform_address" && inputs[1].offset == 4 &&
                inputs[2].source == "stream_offsets" && inputs[2].offset == 8) {
                if (digest == "7160c2c889cce43a233f1db83df8f5f41b76d65c8474543426f998b38d79c950") {
                    return "heightDepth";
                }
                if (digest == "535543da7ab10aca4f49ee2a2640920090b2812e0b0a7fb939a2c2777cbd803f") {
                    return "partHeightDepth";
                }
            }
            if (set2 == 15670333368432675129ull && instance->capacity == 72 && inputs.size() == 3 &&
                inputs[0].source == "depot" && inputs[0].offset == 0 && inputs[0].value.size() == 4 &&
                inputs[1].source == "transform_address" && inputs[1].offset == 4 &&
                inputs[2].source == "stream_offsets" && inputs[2].offset == 8) {
                if (digest == "3cbb53d8571d169310ef8ab5be07b94167deeec58137e4e183dbd12f759afdf4" ||
                    digest == "09a19f6b3809f5f0d8102bacaa98fd4a23dca9c7a562ce66ca489e9fad4cf670") {
                    float_position = digest == "09a19f6b3809f5f0d8102bacaa98fd4a23dca9c7a562ce66ca489e9fad4cf670";
                    return "radialDetail";
                }
                if (digest == "d847147ec141edd34f5d106f22926c67f0aabe95a89c7c088ab6d02a8f403383") {
                    return "radialSurface";
                }
                if (digest == "1b5b46acf20d7da582159d2a31bbb320073e0f0e3d8cce11ca7a0c32db42a467") {
                    float_position = true;
                    return "radialSurface";
                }
                if (digest == "1a2db4e03544862b5c6ef3666000753d58b78fc078ecc2134a5ed9d62a72842f") {
                    return "radialMotion";
                }
                if (digest == "a3de24736cad4a6809afddc702823b5086654692124af84cead3a1437175fe33") {
                    float_position = true;
                    return "radialMotion";
                }
                if (digest == "dd6d52007856ba466860d7a42b93314340dd6b42cf0e8c602267827f31c117ec") {
                    return "radialDepth";
                }
                if (digest == "7d2c8cbfc0540a20a0ff0d8a2c6983b404a4d289b3a9ebd3b643e8f9f63f6ef0") {
                    float_position = true;
                    return "radialDepth";
                }
            }
            if (set2 == 4290077398881833930ull && instance->capacity == 140 && inputs.size() == 5 &&
                little<std::uint64_t>(item.shader.shared, 32) == 4606370377203816357ull &&
                inputs[0].source == "missing" && inputs[0].offset == 0 && inputs[0].width == 64 &&
                hex_bytes(inputs[0].identity) == "63b2539405d0b37bf3d3b2ff0100457b" &&
                inputs[1].source == "wind_index" && inputs[1].offset == 64 && inputs[2].source == "transform_address" &&
                inputs[2].offset == 68 && inputs[3].source == "stream_offsets" && inputs[3].offset == 72 &&
                inputs[4].source == "missing" && inputs[4].offset == 136 && inputs[4].width == 4 &&
                hex_bytes(inputs[4].identity) == "8a8962f3fb1e76c34a4fc3a1010051bc") {
                if (digest == "8b88bd6dfc52a378d70b7e09e96882bb7716e2a05fc52e92f9b82d9c44782aca") {
                    return "rotorProjected";
                }
            }
            if (set2 == 2821546812294046773ull && instance->capacity == 72 && inputs.size() == 3 &&
                inputs[0].source == "wind_index" && inputs[1].source == "transform_address" &&
                inputs[2].source == "stream_offsets") {
                if (draw_projection(item)) {
                    if (little<std::uint64_t>(item.shader.shared, 32) == 188341449709485740ull) {
                        const auto resources =
                            std::ranges::find_if(item.shader.bindings, [](const ShaderBinding &table) {
                            return table.source == 0 && table.category == 0 && !table.register_base && !table.space;
                        });
                        if (resources == item.shader.bindings.end() || resources->capacity != 19 ||
                            hex_bytes(resources->mappings) !=
                                "00000000ffff030001000000ffff010002000000ffff010003000000ffff0100" ||
                            hex_bytes(resources->identities) !=
                                "bfe8d822276e746d3dd584cc0100b71293b0df4f54b2f3953dd584cc010061a8"
                                "775cfb50c25c844d3dd584cc01003ee307dcf4adf1a9f33d3dd584cc10000f04") {
                            return {};
                        }
                        if (digest == "2bd7d925127e87b08cafcc7d562af85a17ccbcfae6924f1eba682eab43517589") {
                            return "armWindMaskDepth";
                        }
                        if (digest == "da91ed429d3345a8b5eeb5c92533034b85eae2aeaed10db0ee0f2d78535ee723") {
                            float_position = true;
                            return "armWindMaskDepth";
                        }
                        return {};
                    }
                    if (digest == "9e5021f8ce7e3a87d6827e370bf35004f3cff24d84d5e2d85168149b5fa1fa53") {
                        item.four_weights = true;
                        return "skinWindDepth";
                    }
                    if (digest == "a6fe70360ee767ef990c404a1d6b4008d14dbfce4b4f19ef308c25eabdbde7b9") {
                        return "skinWindDepth";
                    }
                    if (digest == "dbc33d32aaff77cc828eb723504ea4bbd35088b15a72fe02cdef74d20e2f9830") {
                        float_position = true;
                        return "skinWindDepth";
                    }
                    if (digest == "5d7056aa9d7d8256865041677a8b6a26bc309fe187803d1b968a8297f69ee905") {
                        return "skinWindMotion";
                    }
                    if (digest == "ce39123671e96e02ac22b81023a990cd828d47fad8ab3905ca280e063482c9e2") {
                        float_position = true;
                        return "skinWindMotion";
                    }
                    if (digest == "1de843d94e6f5766ec6d6c065067cd574a23f4fbbca93197ddf5bd137a960abd") {
                        item.four_weights = true;
                        return "skinWindMotion";
                    }
                    return {};
                }
                if (digest == "3fc330a6a2fba41fae20be10fc566a670e80bac14df9cdef202ed8d3408514d6") {
                    item.four_weights = true;
                    return "skinWindDepth";
                }
                if (digest == "1d124e5752a7c1143987b1dc4c60a3a93e18e9594f4d4534dc0602037e6eff60") {
                    item.four_weights = true;
                    float_position = true;
                    return "skinWindDepth";
                }
                if (digest == "967f0f7f6ce0700f8753c100b6aa87389eb91ef097390b79607fdca7d5b3be1f") {
                    float_position = true;
                    item.four_weights = true;
                    return "skinWindMotion";
                }
                if (digest == "8997922ebd797533e2885732c8062ca6702e785bbb9efcdeabe4dcabc665a643") {
                    float_position = true;
                    return "skinSurfaceDepth";
                }
                if (digest == "6927fe85810811a2965aebf9ea2685f71ea332dd0c73ddbe9991c637b17a5e88") {
                    float_position = true;
                    item.four_weights = true;
                    return "skinSurfaceDepth";
                }
                if (digest == "d3a8f729d2d815d6895f4ea469174c77d2d5a257a81125ccfe90c8d7bce952c5") {
                    float_position = true;
                    return "skinWindMotion";
                }
                if (digest == "3e580bb5bac1d6956c871e842c9ea0f6296e7275e3778c035a97ff870ce00c34") {
                    item.four_weights = true;
                    return "skinWindMotion";
                }
                if (digest == "9e6a43b23752a9549bb9e612471025e9cc403bf3043320c8d8ec1d8b7649f71a") {
                    float_position = true;
                    item.four_weights = true;
                    return "skinWindMotion";
                }
                if (digest == "5ea945d42fab9246311d3d590341e63f6bfc9ce4e497619e618694789386e0db") {
                    return "rotorWeighted";
                }
                if (digest == "0602f1611ddc636a9ae9fdf8f9f6a1b6a0654e8e7522c1827defe9334f9ed470") {
                    return "rotorMaskDepth";
                }
                if (digest == "f28c0ab1e2f8f8719c7a621f5e990efd98ad18ee4955dc4b992603237e59828e") {
                    return "staticRotorSurface";
                }
                if (digest == "5d9d5ef42bce4984dd2e095fd109b3303b66053022dec936b414578a6b1317ad") {
                    return "staticRotorMotion";
                }
                if (digest == "44abd4d6d21cd765d18ff20e89f05bf0b92ccce080d57ee251ea058e7aae88fe") {
                    return "staticRotorDepth";
                }
                if (digest == "6cfc7d0ccc2826351a54486fb528084b943ef580cce7985f74735f04df95f378") {
                    return "rotorSurface";
                }
                if (digest == "6a322983e8cf5273893445786c4a96c540bca5b78a93b025c65535536b106b59") {
                    return "rotorMotion";
                }
                if (digest == "96210b2efe034dd129d9e098f1a168b72316aac44abd716b1fe5bc59497b665a") {
                    return "rotorDepth";
                }
                // 1cc53600 %52..65 与 44199189 %87..99。表面第八个流、深度第二个流存放同一部件号。
                if (digest == "1cc5360025ac9fedc7b335b8c39c1c992448ae74f207c7644431f9f3d3e4957e") {
                    return "matrixWindStem";
                }
                if (digest == "44199189e9a0d7511428b458f122f2c9f14d0ed576b65af26d0ecb6a8013127b") {
                    return "matrixWindStemDepth";
                }
                // 27309814 的 72 字节矩阵叶片。部件号选择矩阵，风权重另取自独立流。
                if (digest == "219718c6d59b5d21c475150f077fb561158e7bfed4b94af84eeb6b5b9e0cb3c7") {
                    return "matrixWindLeaf";
                }
                if (digest == "820acecc83559841ff4dda0c52d41196aebdd9a25fe5b3597892ea77f8f1cba6") {
                    return "matrixWindPlantMotion";
                }
                if (digest == "decefbb277ff7eddc57e9a9ec64fbc85ecb371535b84245bb16b6874383c0ab3") {
                    return "matrixWindLeafDepth";
                }
                if (digest == "0b9781781ad2296cf103f9bafec23cc5ee98acd564c9232f31e38152a217a15d") {
                    return "partStem";
                }
                if (digest == "fa880689d91f104991f10ad9c5e06b728c68a38faae165783e8acaec6f21fa1e" ||
                    digest == "f8fc492416ed5d31b4cf8bd6acc21d162077c2184a9478c0154e64942319d5e3") {
                    return "partLeaf";
                }
                if (digest == "f5cbcbbf56532547584ca6bb24aae8b31d88782944cb547d8bb5712d378e71b7") {
                    return "partPlantMotion";
                }
                if (digest == "a5bb60084249a89b8b1423a658e90ed9593d875066e37400288472b789818bc0") {
                    return "partStemDepth";
                }
                if (digest == "fe8316b5b2bc3eab6587e2c3f74f0c81abec396d227660669fe49aa614edf378") {
                    return "partLeafDepth";
                }
                if (digest == "1adb6228fc87d07b1919257cb94738c62bf86420a0db19d12bc20cb6c925dc5e") {
                    return "partLeafShadow";
                }
                if (digest == "fc9914505ac50eb139c01408e6dc984f090486c122ab73b30d77b2f3213eb8c0") {
                    return "stemVertex";
                }
                if (digest == "696b9b6812f2569ff71cd2c1817c76e4ac5f531f4dc8b70430afbd87ea337263") {
                    return "volumeLeafVertex";
                }
                // 72 字节布局，流表位于 +8。此组只读取变换和物理流，不取风场。
                if (digest == "d3bae52b7aa038d84a0c069e37777331b7a022ce16f30cb0d86b3e6aadce096f") {
                    return "fixedLeaf";
                }
                if (digest == "90723efbd6983900f7707ce8e6818a01f4766431db05ee2d76a392d365a417bd") {
                    return "fixedLeafMotion";
                }
                if (digest == "2c6d0d7141ba7c883460fd6927ea00a7734bf913c6814d9c292aef5207e15e24") {
                    return "fixedLeafDepth";
                }
                if (digest == "c6263419659b0d20dee2c7454e4f91b4d6924e8d5b5e52ee1bb5adc008ad65a9") {
                    return "swayLeaf";
                }
                if (digest == "b1a73bfb1967396115171c94729d49f07f6f4546fb0cbaec7bc7f8399c175620") {
                    return "groundGrass";
                }
                if (digest == "791937ac8d65bff907f3699f2d2518b97f3e2b156fc2dfc91d7ce0aed04bc3bd") {
                    return "grassMotion";
                }
                if (digest == "d0ca4483bd764a0c1ae0d545c05ae4051e5ea7a75f2010edf59ad9e6950e8517") {
                    return "grassDepth";
                }
                if (digest == "86339b004d740fedf896e28cb4ab0a940c1d87084a6c1c77809d325a3fb69c92") {
                    return "grassShadow";
                }
                if (digest == "8cd7d6e3d9e3fda18e6bd4184f761b06174d3ec9fd638813b7bd60552ff5aae8") {
                    return "swayMaskDepth";
                }
                if (digest == "0f1d0b39d0ae8e7481fa79cd7cc70cbbdae2d4d8e3ba9627e2763fa3e24c5036") {
                    return "swayLeafDepth";
                }
                if (digest == "fec71583ea563c97a0b3216fdfc62e73ecaa183e9d8ab599a53ee517c390911b") {
                    return "swayLeafMotion";
                }
                if (digest == "a3e8c9eb01fb2e69276ab46ed6a34f88b64620ff65fe34e662683817ea39babd") {
                    return "leafShadow";
                }
                if (digest == "aadb379c2ef7aed82d108b395858a40bec4361e21e43d50ce0ad96ca0ae46be5") {
                    return "leafVertex";
                }
                if (digest == "ef8c72d276c5988859d664df9c75bc75a45daaff3fe9e97518eed9bb7ef71792") {
                    return "plantMotion";
                }
                if (digest == "5682ae1b2d76962ce8ef7717f30defddbbfb277950785437bb1518b504904a27") {
                    return "stemDepth";
                }
                if (digest == "d76de6cbc01723ebce52de4b6a99482d8bcb586efb833ad76b36cd5203a79344") {
                    return "leafDepth";
                }
                if (digest == "c9645f3621051a8c14d0f32c8732bb3de3978842a98fca686fd9d9c1da263d00") {
                    return "leafShadow";
                }
                if (digest == "7a98fa83b5067229a3210a011c978e6d0857bc0827509f74258a790ec3b85e23") {
                    float_position = true;
                    return "skinWindDepth";
                }
                if (digest == "c89f902aea8eb5a1d34c911534f272b4680a82056275429992881ad6d1978906") {
                    return "skinWindDepth";
                }
                if (digest == "27f2418e18b76a67490f2d0a0525d4aaeab7aaf422807674de5736fe10defd51") {
                    float_position = true;
                    return "skinWindMotion";
                }
                if (digest == "8f6d1319cca84b27e29b1b4fc7d247e00b5ed87ac5ab10599a04d7b2b5899b06") {
                    return "skinWindMotion";
                }
            }
            if (instance->capacity == 72 && set2 == 13380142613959540992ull && inputs.size() == 3 &&
                inputs[0].source == "render_bones_address" && inputs[1].source == "transform_address" &&
                inputs[2].source == "stream_offsets") {
                // fa5cca49 双骨骼表。四权重也有两种流表，不能从 Float3 或 Half4 推算 UV 位置。
                const bool padded_mask = digest == "ea0943d389b29dd5000c13109a24523978b3707bbadedd1a11584347d768b544";
                const bool compact_float_mask =
                    digest == "6c34abd512c21c165e436bac379335fd71ba44883e8d1622272fcb8926f5c8ef";
                if (digest == "4870999abbf2e860148b91772c10443949219ff36dac5fe643e195623d86b267" ||
                    compact_float_mask || padded_mask) {
                    item.four_weights = true;
                    item.compact_mask = !padded_mask;
                    float_position = compact_float_mask;
                    return "characterMaskDepth";
                }
                const bool float_mask = digest == "3349229e9aad9e9e9acf797ba8c9bacd1f30f8de5662cb1104d9f67ddc4cb6d1";
                if (digest == "9d10c3f38cc18ea009cf5d2035d4f550fb7e00ed36abf8c8c02af04b857e695f" || float_mask) {
                    float_position = float_mask;
                    return "characterMaskDepth";
                }
                if (digest == "d421ef22ec97bb6c41c957b131966ca06a0ed1ce0d76f733fdeab0349518f27d") {
                    return "characterSelectorDepth";
                }
                if (digest == "5f4937f0ebd4ae659a69711a68c905cce4c18e42d78fdce03607fd739e9ceb5a") {
                    item.four_weights = true;
                    return "characterSelectorDepth";
                }
                if (digest == "4a5a8c43cb3f8adab888fc387507f9753938e6c6a31cbcf1d991dc5e55d88c20") {
                    return "skinEightLens";
                }
                if (digest == "2629f3474794772c1c3815b1819c77d11612f9ee22f80b9b0202086751264bcd") {
                    return "skinLens";
                }
                if (digest == "d879ffccbc25ebe2619d050d4975aecd4f24f21c282c75880db433ffe4795cf7") {
                    float_position = true;
                    return "skinLens";
                }
                if (digest == "bccef9076146675a4fcf47bb664015bbedaf6da0f7bab2f6e49f8b5f5c60bfcf") {
                    return "skinDecal";
                }
                // 7e6e30d7 %93、%97 从双表记录 +20 指向的 t4 取权重，仅使用第一组。
                if (digest == "7e6e30d78323eee49cea5db96e43f4892edba809e226c0406a4ed484a0be37d4") {
                    item.four_weights = true;
                    float_position = true;
                    return "skinEightDepth";
                }
                if (digest == "974d448dffce27beb353883e60c909618b2cb79fa7596df8a0be685b2e330fab") {
                    float_position = true;
                    return "skinDepth";
                }
                if (digest == "4520fe3cb07a01e5532bf1db5e4cae7e498f382c153b94c81c7a99602a1bea71") {
                    float_position = true;
                    return "skinMotion";
                }
                if (digest == "e8beaa33e97431691bf07b6a5584d656b4cc89f72cf6821600b9bf9bde270083") {
                    return "skinDepth";
                }
                if (digest == "df8cf7843d3c78de3da34f5af608d238b1f2eb3b0f42ed2ca7140d4d075f0eb7") {
                    return "vehicleDepth";
                }
                if (digest == "4adeff4f93dd26ff8113761cdc22ae3f6f6f553950696651df81c08232bd05c5") {
                    return "skinMotion";
                }
                if (digest == "809c0cc8ed8a3ef16434548720db17df643f0ca27172a717c5473a46df6e3195") {
                    float_position = true;
                    return "skinEightDepth";
                }
                if (digest == "0a32e71672d43541bde6d52783c65241487dca6935da6bee3574d88cedba9c11") {
                    return "skinEightDepth";
                }
                if (digest == "a67f5c2ba1f1f121dc41a750a7720997d3dd7478e1aa07c36b7a1f747019e512") {
                    float_position = true;
                    return "skinEightMotion";
                }
                if (digest == "cbb778f6d62128b4f985e3bbe4a5f0b6cb3bdbab23fe4c45f197e7854e08dac2") {
                    return "skinEightMotion";
                }
            }
            const bool static_vehicle = digest == "c658d8a974416db4ec52b40dc3000345252b0647e6fd6915ee79706ee07d0b56";
            const bool rigid_vehicle = digest == "e4d02580148439a050d7d1c587d8311669192c4f6cdb1fe2013bd564f4093a91";
            const bool eight_vehicle =
                digest == "76c12caaba24a92f32c058183073ca3988a981df261cb229ee72d7d269c072e3" && draw_projection(item);
            const bool cockpit = eight_vehicle ||
                (digest == "1405c4c4975a256fe348c4481ba1982fc2b2f964753b7f491e2741085d763dba" && draw_projection(item));
            const bool compact_skin = cockpit ||
                digest == "db23d5be9fc6e6586faf15599d10723de6cd63ad41df9ccde4be9421d37feda3" ||
                (digest == "30cdab9cb2ab2cd4ab1e692bac84ec24e3fc2b8414899256e722e514e3d32025" &&
                    draw_projection(item)) ||
                digest == "15ba2ee80b2b319595cafc014651a1a33f6fab3d822b6608539f0e79d00d96a4";
            if (set2 == 9527518006804313352ull && instance->capacity == 664 && inputs.size() == 109 &&
                (static_vehicle || rigid_vehicle || compact_skin ||
                    digest == "da59349c25335648320dee691d66ca51beec9342334008600aa9ee31bfc970b2") &&
                std::ranges::all_of(inputs, [](const auto &field) {
                if (field.offset == 404) {
                    return field.source == "transform_address" && field.width == 4;
                }
                if (field.offset == 408) {
                    return field.source == "stream_offsets" && field.width == 64;
                }
                return field.source == "depot" && field.offset % 4 == 0 && field.width % 4 == 0 && field.width <= 664 &&
                    field.offset <= 664 - field.width && field.width == field.value.size();
            })) {
                float_position =
                    cockpit || digest == "db23d5be9fc6e6586faf15599d10723de6cd63ad41df9ccde4be9421d37feda3";
                return eight_vehicle ? "skinEightVehicle"
                    : static_vehicle ? "staticVehicle"
                    : rigid_vehicle  ? "rigidVehicle"
                    : compact_skin   ? "skinCompactVehicle"
                                     : "matrixVehicle";
            }
            // 视图投影的 Float3 玻璃。前向和折射必须同时匹配位置精度和变换方式。
            const bool float_compact_field =
                digest == "7cfb0a4e857393dec1b179c304eb630807362ca629baa255ebc6a714b2e5a2f3";
            const bool float_compact_glass =
                digest == "4bd7e68495f6d807c63831844897a8228326a712b61dd9036ee9af38ccaa5337";
            const bool float_rigid_field = digest == "97964c45853d0cedf81af110e123b726f0454c743a25c9274ea4f06d0eb7680e";
            const bool float_rigid_glass = digest == "e6a6a8e65fa0003c67d90977f5018026f906036d879d52b99532d90355313e23";
            const bool projected_float_field =
                digest == "1eb35db65ba97a78ec34e319894aac98901ae2c5dc3567f914ee11626b744372";
            const bool projected_field =
                projected_float_field || digest == "5fe66f3e83f419c98f1dd27adba8b4c7d452cdd134ea0dc97d4c0f0ea089d94b";
            const bool compact_field = float_compact_field || projected_field ||
                digest == "541815f0616bae8a68ee8161e873d1e0d10b2b05e54cacc960dd8391eded59c8";
            const bool projected_float_glass =
                digest == "6baaf12ab4ab648ced42693cadcedd2a6007bb00c222fcd075f0d20c81866b11";
            const bool projected_glass =
                projected_float_glass || digest == "0641ae3ecb6865059f587faa117f6d782b6aabe23150eea5b998b0113c5aa02b";
            const bool compact_glass = float_compact_glass ||
                digest == "a9791e1558744286cf3eb57e91a1e132ddc655d5d0abdf6f2d3c0cde2eff4dfc" ||
                (projected_glass && draw_projection(item));
            const bool matrix_glass = digest == "73952c1ae24dc08c7699736c42f9db7bcc1d5acec4a4ffe8813003b3115e3c06";
            const bool static_glass = digest == "4fc1ae505725d1e0c8f4cfc8f74edd850549c419473af77e9c7b809e5fcb6a52";
            const bool matrix_field = digest == "a3d6b91c2951717b199fa2a3a881c22df99165fb787917d04364e3b5c75846e8";
            const bool static_field = digest == "9d4744982315ee084b6649759d26caf1bba9f79a584e02776d579518359bfb5e";
            const bool rigid_field =
                float_rigid_field || digest == "fa7a02e9c6425107d03b9f0374a5cb7529eafa726b7bc099b8c7768bf7fd7fbf";
            if (set2 == 2011677781064198870ull && instance->capacity == 100 && inputs.size() == 6 &&
                (float_rigid_glass || digest == "0c2cab0b358f9ac3b45e3013af924f0e0bc032552b20917bc0c25a54c659b734" ||
                    compact_glass || compact_field || matrix_glass || static_glass || matrix_field || static_field ||
                    rigid_field) &&
                inputs[4].source == "transform_address" && inputs[5].source == "stream_offsets") {
                constexpr std::array offsets{0u, 4u, 16u, 20u, 32u, 36u, 100u};
                for (std::size_t i = 0; i < inputs.size(); ++i) {
                    if (inputs[i].offset != offsets[i] || inputs[i].width != offsets[i + 1] - offsets[i] ||
                        (i < 4 && (inputs[i].source != "depot" || inputs[i].value.size() != inputs[i].width))) {
                        return {};
                    }
                }
                if (compact_field) {
                    if (little<std::uint64_t>(item.shader.shared, 32) !=
                        (projected_field ? 4088246511484088119ull : 873635316803841787ull)) {
                        return {};
                    }
                    float_position = projected_float_field || float_compact_field;
                    return "compactGlassField";
                }
                float_position = projected_float_glass || float_compact_glass || float_rigid_field || float_rigid_glass;
                if (matrix_field || static_field || rigid_field) {
                    return matrix_field ? "matrixVehicleField"
                        : static_field  ? "staticVehicleField"
                                        : "rigidVehicleField";
                }
                return matrix_glass ? "matrixVehicleGlass"
                    : static_glass  ? "staticVehicleGlass"
                    : compact_glass ? "skinCompactGlass"
                                    : "rigidVehicleGlass";
            }
            const bool float_skin_glass = digest == "e82cd8bad79f5adcb3e02a4137c0b05dbd44d3029bf1b37650a87f6c4a1a1797";
            const bool float_glass_field = digest == "5c75a431a1a01ffd43e3efe4c9cb34c5547ee7dfe8e765d65c84172fd0434411";
            const bool glass_field =
                float_glass_field || digest == "297ad245512d89cb9cfe2cae22bfef542b21b91ecd909b80b9669d913ff0ab68";
            if (set2 == 17569784808227766859ull && instance->capacity == 104 && inputs.size() == 7 &&
                (glass_field || float_skin_glass ||
                    digest == "bab1bf56cf476526b2a97c047c2f6efa26a9bf0c4f6f0f9e7e32ba641ed06a5d") &&
                inputs[4].source == "render_bones_address" && inputs[5].source == "transform_address" &&
                inputs[6].source == "stream_offsets") {
                constexpr std::array offsets{0u, 4u, 16u, 20u, 32u, 36u, 40u, 104u};
                for (std::size_t i = 0; i < inputs.size(); ++i) {
                    if (inputs[i].offset != offsets[i] || inputs[i].width != offsets[i + 1] - offsets[i] ||
                        (i < 4 && (inputs[i].source != "depot" || inputs[i].value.size() != inputs[i].width))) {
                        return {};
                    }
                }
                float_position = float_skin_glass || float_glass_field;
                return glass_field ? "vehicleGlassField" : "skinVehicleGlass";
            }
            if (set2 == 13101174551931191665ull && instance->capacity == 104 && inputs.size() == 11 &&
                ((digest == "01e35184db132c9c6c0cf3eae5cfd8a6c951af131de01e0b6601cdfbc9bdf08d" &&
                     draw_projection(item)) ||
                    digest == "e217352df16aafdb0c0c64bb39971ddab4454a15aa3a4b606788cc066a185afe" ||
                    digest == "b7418743d5b12d60604a9cc1f86e370e0853a79baf9a9206ba4b93db74d2d5dc") &&
                inputs[4].source == "transform_address" && inputs[5].source == "stream_offsets") {
                constexpr std::array offsets{0u, 4u, 8u, 12u, 16u, 20u, 84u, 88u, 92u, 96u, 100u, 104u};
                for (std::size_t i = 0; i < inputs.size(); ++i) {
                    if (inputs[i].offset != offsets[i] || inputs[i].width != offsets[i + 1] - offsets[i] ||
                        ((i < 4 || i > 5) && (inputs[i].source != "depot" || inputs[i].value.size() != 4))) {
                        return {};
                    }
                }
                if (draw_projection(item)) {
                    return "skinVehicleDepth";
                }
                return digest == "b7418743d5b12d60604a9cc1f86e370e0853a79baf9a9206ba4b93db74d2d5dc"
                    ? "partVehicleSingleShadow"
                    : "partVehicleDepth";
            }
            const bool blade_depth = set2 == 9953680328912066300ull && instance->capacity == 80 && inputs.size() == 5 &&
                digest == "6bebb7f43e3c566c7156c3ae187c0b1e369f35b7bd499c03aff6093716f9d88e";
            const bool blade_motion = set2 == 18017463323402079357ull && instance->capacity == 88 &&
                inputs.size() == 7 && digest == "0a8565d9bd4f1e8c5aa021d0564222dce70466d05deb4100dd96fb11b1b1b269";
            const bool blade = set2 == 12833197932855251406ull && instance->capacity == 544 && inputs.size() == 81 &&
                digest == "0c662e7f9823e1ed8be2689505a4b0d4a4f5127f49cfa1c93ab4ac0ebe7b04d2";
            if (blade || blade_depth || blade_motion) {
                const auto bones = blade ? 312u : blade_depth ? 4u : 8u;
                const auto transform = blade ? 324u : bones + 4;
                for (const auto &field : inputs) {
                    if (field.offset == bones || field.offset == transform || field.offset == transform + 4) {
                        if (field.source !=
                                (field.offset == bones              ? "render_bones_address"
                                        : field.offset == transform ? "transform_address"
                                                                    : "stream_offsets") ||
                            field.width != (field.offset == transform + 4 ? 64u : 4u)) {
                            return {};
                        }
                    } else if (field.source != "depot" || field.offset % 4 || field.width % 4 ||
                        field.width != field.value.size() || (!blade && field.width != 4) ||
                        field.width > instance->capacity || field.offset > instance->capacity - field.width) {
                        return {};
                    }
                }
                return blade ? "skinBlade" : blade_depth ? "bladeDepth" : "bladeMotion";
            }
            if (set2 == 10887635136320764550ull && instance->capacity == 88 && inputs.size() == 7 &&
                (digest == "924a67dbf116660aa2be4ae6b7426bc6a6a6a703761f7e91c05f1caa20364d5c" ||
                    (digest == "65c1cadcb1f1f6287a1412d5e3d04b1a4d1419959b01b175e2f6d849ab5e1399" &&
                        draw_projection(item)) ||
                    digest == "ede9a2066a4e24be88eeeb0d9ead54a657772692b2b3322952277b686ecc6a4f") &&
                inputs[4].source == "transform_address" && inputs[5].source == "stream_offsets") {
                constexpr std::array offsets{0u, 4u, 8u, 12u, 16u, 20u, 84u, 88u};
                for (std::size_t i = 0; i < inputs.size(); ++i) {
                    if (inputs[i].offset != offsets[i] || inputs[i].width != offsets[i + 1] - offsets[i] ||
                        ((i < 4 || i == 6) && (inputs[i].source != "depot" || inputs[i].value.size() != 4))) {
                        return {};
                    }
                }
                float_position = digest == "924a67dbf116660aa2be4ae6b7426bc6a6a6a703761f7e91c05f1caa20364d5c" ||
                    digest == "65c1cadcb1f1f6287a1412d5e3d04b1a4d1419959b01b175e2f6d849ab5e1399";
                return "flightGauges";
            }
            const bool compact_gauge = digest == "8916433295fef499cdbd1050f9494514b00e887dce062277f74d3bef3e66d4db";
            const bool projected_gauge = digest == "3b030bde832b7c6e55f5571875004fe421b9ff4c4a4d3b9fc6d43b4938cb0e7d" ||
                digest == "4684904e2f569975ba1c3765cabd74bc08a859b4b21b87c50a02e5b66ffd6abb";
            if (set2 == 15505359271422112395ull && instance->capacity == 88 && inputs.size() == 7 &&
                (compact_gauge || projected_gauge) && projected_gauge == draw_projection(item) &&
                inputs[3].source == "transform_address" && inputs[4].source == "stream_offsets") {
                constexpr std::array offsets{0u, 4u, 8u, 12u, 16u, 80u, 84u, 88u};
                for (std::size_t i = 0; i < inputs.size(); ++i) {
                    if (inputs[i].offset != offsets[i] || inputs[i].width != offsets[i + 1] - offsets[i] ||
                        ((i < 3 || i > 4) && (inputs[i].source != "depot" || inputs[i].value.size() != 4))) {
                        return {};
                    }
                }
                float_position = digest == "3b030bde832b7c6e55f5571875004fe421b9ff4c4a4d3b9fc6d43b4938cb0e7d";
                return "skinGauges";
            }
            const bool float_gauge = digest == "d1bc35e6248520f0e93b7cede07bc9b08003d409c31fb82795906a2479676488";
            if (set2 == 13747400683640351111ull && instance->capacity == 92 && inputs.size() == 8 &&
                (float_gauge || digest == "464ee5c00f6ea8949da0e9da5465fd8cd670d515d3b527c161ad0075c4a45ee7") &&
                std::ranges::all_of(inputs, [](const auto &field) {
                if (field.offset == 8) {
                    return field.source == "render_bones_address" && field.width == 4;
                }
                if (field.offset == 16) {
                    return field.source == "transform_address" && field.width == 4;
                }
                if (field.offset == 20) {
                    return field.source == "stream_offsets" && field.width == 64;
                }
                return field.source == "depot" && field.width == 4 && field.value.size() == 4;
            })) {
                float_position = float_gauge;
                return "skinGauges";
            }
            // 独立相机遮罩与阴影用相同的 108 字节双表记录，顶点 UV 和像素入口不同。
            const bool float_vehicle_camera =
                digest == "fa7768b9ab97a4183214c715ba035ee90ea7b3ab95c20f0e93e785232c942df0";
            const bool vehicle_camera =
                float_vehicle_camera || digest == "327b90358e30c4ac9ef52788203932e935e5abd5f21fd3dc5b40db2bab7dcfaa";
            const bool float_vehicle_shadow =
                digest == "6da35ffbd83ff4a8539e021bd3a9d1c997e2304e06cd154a13e8434266cfca22";
            if (set2 == 7092730343885022439ull && instance->capacity == 108 && inputs.size() == 12 &&
                (digest == "a6f32483d9a35a8ef88a521c04e60923f5212f59fcc9c4fa240aae2b10f05533" || float_vehicle_shadow ||
                    vehicle_camera) &&
                inputs[4].source == "render_bones_address" && inputs[5].source == "transform_address" &&
                inputs[6].source == "stream_offsets") {
                constexpr std::array offsets{0u, 4u, 8u, 12u, 16u, 20u, 24u, 88u, 92u, 96u, 100u, 104u, 108u};
                for (std::size_t i = 0; i < inputs.size(); ++i) {
                    if (inputs[i].offset != offsets[i] || inputs[i].width != offsets[i + 1] - offsets[i] ||
                        ((i < 4 || i > 6) && (inputs[i].source != "depot" || inputs[i].value.size() != 4))) {
                        return {};
                    }
                }
                float_position = float_vehicle_shadow || float_vehicle_camera;
                return vehicle_camera ? "skinVehicleDepth" : "vehicleShadow";
            }
            if (set2 == 7092730343885022439ull && instance->capacity == 108 && inputs.size() == 12 &&
                digest == "cab4cfa7db07adb617343c657f108e9c541cc1ff48601448fe23d523b0d6e400") {
                return "vehicleMaskDepth";
            }
            const bool float_vehicle = digest == "053f61cb5403b1e920c8b898601cb954a45835d1610ad45479a74341da15ef7b";
            if (set2 == 4638204290065226348ull && instance->capacity == 668 && inputs.size() == 110 &&
                std::ranges::all_of(inputs,
                    [](const auto &field) {
                if (field.offset == 384) {
                    return field.source == "render_bones_address" && field.width == 4;
                }
                if (field.offset == 408) {
                    return field.source == "transform_address" && field.width == 4;
                }
                if (field.offset == 412) {
                    return field.source == "stream_offsets" && field.width == 64;
                }
                return field.source == "depot" && field.offset % 4 == 0 && field.width % 4 == 0 && field.width <= 668 &&
                    field.offset <= 668 - field.width && field.width == field.value.size();
            }) &&
                (digest == "895d452213de4045a94ea54e7da275f199ecf36a661100e9e90f3bdad6c786fc" || float_vehicle)) {
                float_position = float_vehicle;
                return "skinVehicle";
            }
            if (set2 == 562925057578611737ull && instance->capacity == 76 && inputs.size() == 4 &&
                inputs[0].source == "wind_index" && inputs[1].source == "render_bones_address" &&
                inputs[2].source == "transform_address" && inputs[3].source == "stream_offsets") {
                if (digest == "a4dd9c4a69484c9603e6234e21f1452a6bc1b34b19f9c9d379fb52f13ca2b182") {
                    item.four_weights = true;
                    return "skinWindDepth";
                }
                if (digest == "f32b7afbedb5c23587bc908a7613fca47a3b65f1a453fba199cde9813579f253") {
                    item.four_weights = true;
                    float_position = true;
                    return "skinWindDepth";
                }
                if (digest == "77ff993c1a4c48cb0f11f243df5ba946c71a43431223df9dae79f2a8a5fc27fd") {
                    item.four_weights = true;
                    return "skinWindMotion";
                }
                if (digest == "81a7028e4aa512182015e4b83359062f69bebf557fc62a351fd79f5b144ba7d1") {
                    float_position = true;
                    item.four_weights = true;
                    return "skinWindMotion";
                }
                if (digest == "287069680af7969dba3874b52ae3dbfd2530b8938cce745155dd666f8d6ab9d3") {
                    float_position = true;
                    return "skinWindDepth";
                }
                if (digest == "d534814246b2875bb86d5d0ec0f464776f2bdae3749a7b651c0095a7af80999e") {
                    return "skinWindDepth";
                }
                if (digest == "d6ef2bf2b9c879c3f1dad33ab8175e4c67a5ac018b6912a21c1bbb2fb16aaf6d") {
                    float_position = true;
                    return "skinWindMotion";
                }
                if (digest == "aa81de77375c81324b93efa81106d6223ab97cd4bd04f4ede6b66228558d4ef1") {
                    return "skinWindMotion";
                }
            }
            // b7c47345 与 be90e3a4。双表在 +96 插入 RenderBones 地址，变换和流表随后偏移四字节。
            const bool masked_dual = set2 == 11140459642041639946ull;
            const auto address_offset = masked_dual ? 120u : 116u;
            if ((masked_dual || set2 == 1073444803475536245ull) && instance->capacity == address_offset + 96 &&
                inputs.size() == (masked_dual ? 30u : 29u) && std::ranges::all_of(inputs, [&](const auto &field) {
                if (masked_dual && field.offset == 96) {
                    return field.source == "render_bones_address" && field.width == 4;
                }
                if (field.offset == address_offset) {
                    return field.source == "transform_address" && field.width == 4;
                }
                if (field.offset == address_offset + 4) {
                    return field.source == "stream_offsets" && field.width == 64;
                }
                return field.source == "depot" && field.width % 4 == 0;
            })) {
                if (masked_dual) {
                    // 两张骨骼表。t11/t13 为第一组，八权重另取 t12/t14。位置格式独立选择。
                    const bool float_four =
                        digest == "91211c73bf8beee4532cf264189b9a7741846e937501d379ce870d400013dde0";
                    if (digest == "a9bc0884115860e1045799231cbb4e9edae19be02c15c7a5a25fb6d7753be9d2" || float_four) {
                        item.four_weights = true;
                        float_position = float_four;
                        return "skinMaskedCharacter";
                    }
                    const bool float_eight =
                        digest == "ebe963e1ce0c76d8b42b8b282b03d6a419cf60234224b1cfa87e9cf56a5724ee";
                    if (digest == "be90e3a465139193c09ede83ec00b99c5694db56eccb7773b413da047d25321b" || float_eight) {
                        float_position = float_eight;
                        return "skinMaskedCharacter";
                    }
                    return {};
                }
                if (digest == "951a8f62486525c3bd144605d241dfcdac0b2f2f9db8944748dd7e16db6563a6") {
                    return "skinMaskedCharacter";
                }
                if (digest == "f6fbe4273d71e8cfa1f6bc7eae2ff6e1a509ad13cc29b8376600aeae11aa2b3b") {
                    item.four_weights = true;
                    return "skinMaskedCharacter";
                }
                // 45e7ad79 与 36c735dc 的 SSA 相同，读取 t11、t13。八权重还读取 t12、t14。
                if (digest == "45e7ad79cdefaac8f346e1cf87aa0ae7a2d63f2346e05dce78208800dc909446" ||
                    digest == "36c735dc6c3b112b96c791a72e54f154067f1f5d4e5fbeb3d0e5fd340f5fb5ce") {
                    item.four_weights = true;
                    float_position = true;
                    return "skinMaskedCharacter";
                }
                if (digest == "b7c47345a12732b22a0eac0895ae0ddd892e8a0c42adfb9f506b7ba3f03b6082" ||
                    digest == "8ccd6a728d8b9ce6cbd89965034eda66a6a22b37fdb49a4230359eb7021ca9c7") {
                    float_position = true;
                    return "skinMaskedCharacter";
                }
                return {};
            }
            // 4f57fcc7 在 +76 插入第二骨骼表，投影取自视图。单表的 4dc0f302 取视图投影，6bfe80b1 取绘制投影。
            const bool dual_response = set2 == 14391435526910136916ull;
            const auto response_shift = dual_response ? 4u : 0u;
            const bool single_view_response =
                digest == "792c61d66265bdf8f231bb5d705346313c009d7319e05220387ba360a91530ec" ||
                digest == "9ac8ac64f97fd011db2d5009f942e0adb146cfa4add8326dfc5747412cfd1711";
            if ((dual_response || set2 == 1698405625928526493ull) && instance->capacity == 176 + response_shift &&
                inputs.size() == 24 + unsigned(dual_response) &&
                little<std::uint64_t>(item.shader.shared, 32) ==
                    ((dual_response || single_view_response) ? 873635316803841787ull : 8285215613031111052ull) &&
                draw_projection(item) != (dual_response || single_view_response) &&
                std::ranges::all_of(inputs, [&](const auto &field) {
                if (dual_response && field.offset == 76) {
                    return field.source == "render_bones_address";
                }
                if (field.offset == 92 + response_shift) {
                    return field.source == "transform_address";
                }
                if (field.offset == 96 + response_shift) {
                    return field.source == "stream_offsets";
                }
                return field.source == "depot" && field.width % 4 == 0;
            })) {
                if (dual_response) {
                    const bool half_eight =
                        digest == "a1ed96e900c0bdba68570d59c4fe92dc2b4215a203ddfddf87e0482ee3fab7e0";
                    const bool float_eight =
                        digest == "1be5ec243f92cfb6a27e166a2c2df34754fb6329f7b02ee87fc30832daf744e8";
                    const bool half_four = digest == "5a29792b1d72c1fc0ded8edfec1c0508e259c9d73d70457e29f54b1c72de038d";
                    const bool float_four =
                        digest == "ede4ea289fe3eccfd4377e5269eeb8989061315f027db958bfc4481bb89a929d";
                    if (!half_eight && !float_eight && !half_four && !float_four) {
                        return {};
                    }
                    item.four_weights = half_four || float_four;
                    float_position = float_eight || float_four;
                    return "skinResponseCharacter";
                }
                if (single_view_response) {
                    item.four_weights = digest == "792c61d66265bdf8f231bb5d705346313c009d7319e05220387ba360a91530ec";
                    return "skinResponseCharacter";
                }
                if (digest == "04a1e6acf759124ae42bd3a87b9cafe4f0448ff2cc76ae40343e21e16f8d3de8") {
                    return "skinResponseCharacter";
                }
                if (digest == "b5c02204aa626b3a914e38dc2a5ca2928307dc49e9971095c030f137752649b4") {
                    float_position = true;
                    return "skinResponseCharacter";
                }
                if (digest == "a9ca470d2129b363014e5b4b54f630b40d46eb1a162c49ec74873e256154e2ce") {
                    item.four_weights = true;
                    return "skinResponseCharacter";
                }
                if (digest == "a9750bf9ca6ced4b8a845176afed4946dc33fc243c7088f53abf4156e262dda5") {
                    item.four_weights = true;
                    float_position = true;
                    return "skinResponseCharacter";
                }
                return {};
            }
            const bool single = set2 == 3116340078672828602ull || set2 == 3369456438760173170ull;
            const bool wind_character = set2 == 3369456438760173170ull || set2 == 1672506491523376518ull;
            const auto shift = (wind_character ? 4u : 0u) + (single ? 0u : 4u);
            if (((single && instance->capacity == 252 + shift && inputs.size() == 37 + shift / 4) ||
                    (set2 == 1672506491523376518ull && instance->capacity == 260 && inputs.size() == 39) ||
                    (set2 == 17185551272474037203ull && instance->capacity == 256 && inputs.size() == 38)) &&
                std::ranges::all_of(inputs, [&](const auto &field) {
                if (wind_character && field.offset == 104) {
                    return field.source == "wind_index";
                }
                if (!single && field.offset == 116 + shift) {
                    return field.source == "render_bones_address";
                }
                if (field.offset == 140 + shift) {
                    return field.source == "transform_address";
                }
                if (field.offset == 144 + shift) {
                    return field.source == "stream_offsets";
                }
                return field.source == "depot" && field.width % 4 == 0;
            })) {
                // 27309814。t1/t2 的位置解码、每顶点影响组数、骨骼表来源和风场各自独立。
                struct CharacterVertex {
                    std::string_view hash;
                    bool single_bank;
                    bool wind;
                    bool float3;
                    bool four_weights;
                };
                if (draw_projection(item) && single && !wind_character) {
                    if (digest == "8e2c18846cb42fe5e62867003bd923d76addd9e384a2386f9524652b44a741e8") {
                        return "skinCharacter";
                    }
                    if (digest == "0336b0921461716641e834e3a779f92828396c816218799a4f828ecaa5f10883") {
                        item.four_weights = true;
                        return "skinCharacter";
                    }
                    if (digest == "3e7779d3db24a1e07be95428b8fee1436a6a2e0be3613030e9c75737422e3c28") {
                        float_position = true;
                        return "skinCharacter";
                    }
                    return {};
                }
                // 27309814。两个静态角色附件都只读 t2..6 和对象矩阵，不访问骨骼表。
                if (set2 == 3116340078672828602ull && !draw_projection(item) &&
                    (digest == "7f6c781ed901181fee56e8505661add3da9ab2779bc326a42e26c832b9f78644" ||
                        digest == "b1c1688dd9dc04e47d00755d2d555ff95cbd39b73359d52faa073a103709fb85")) {
                    float_position = digest == "b1c1688dd9dc04e47d00755d2d555ff95cbd39b73359d52faa073a103709fb85";
                    return "staticCharacter";
                }
                static constexpr CharacterVertex variants[]{
                    {"25c9912fc7a6f84f03fc1b859e2c4794cdf5adca1b0fee0a9c3c23a8778a0e7e", true, false, true, true},
                    {"60e62c056f2909f480e1fcef26fc342ddc2a270ec5a7fc31af071d4c96441d45", true, false, true, true},
                    {"ec736b6f9b3511ac98af10dfa24acb1fc7f519ef920d987145c092b6977bf975", true, false, false, true},
                    {"b796a08a6ea7454ed6aee038a87937b9673378a2a66b3154754bac1069f23738", true, false, false, false},
                    {"91c0c1b4a0ea36a62df85b57fb878c0cc148657af6008afb2589358752e271e1", true, false, true, false},
                    {"b3feb2d365e718d14ac97d67dcdf824e3b003361f650c0b53b36873062dfb06b", true, false, true, false},
                    {"24ae3493bff3a2beb9b7babdb0b1e145ec1eebaf3fb8f81e83613029466091c5", false, false, true, true},
                    {"a5511fc5ee8f5c638a1b3059af3c1fe501da046d101b22666f4f801e4b7b169f", false, false, false, true},
                    {"e5e9137d51345b6e0aa1daf91f3864bafb2ab1abc286e85c54a18ac7bddd2f46", false, false, true, false},
                    {"041e8d5b25354e09fe69220d1fdb505050aba2574e244854299cc2ecc7208676", false, false, false, false},
                    {"54de5871beeda99a487b6a3b0569806ef933d716b69486587c13edd1915bb43f", true, true, true, true},
                    {"4619c98415be4e00561f1b35082bb5d5294a7fd726eef83a5345d668d6861baa", true, true, true, true},
                    {"4113ee88dc3af7aedee7fc2899e65ff329bcef8d3eecbcff8a9bd27efce6070b", true, true, false, true},
                    {"3871313d9a5b893df30f3288335666622c220c2784c1d011f1701682dc54f35a", true, true, true, false},
                    {"e0498a54c7711f1cc63f1cd6347cf8c01f0b9623a3246a02c7035c94858dcf07", true, true, true, false},
                    {"6e37f7c4410f414b7c159728e1e68c1616204cb4c0d4c0d33790e149ccdc206a", true, true, false, false},
                    {"131f86264785a303c66b4ef650bbda7b7b0e9e7885e88b834572ce128a88a9c7", true, true, true, false},
                    {"a0085b23140464e41314c54f7ed2e444a3875ef5a1f26e501346dd6edecd8b41", true, true, false, true},
                    {"43e022c7ed6b6680bd98fa3d7969e33f045c7754b687ef80004c0cefd87a3834", true, true, false, false},
                    {"72b65435b25ce423bf500b3815826b10e28655edb3b5b64fb3425ee45e49c79b", false, true, true, true},
                    {"9235e6ac4122bd2883925daa28605cf98d6d0173ca05a82b41b1b595dc41facf", false, true, false, true},
                    {"c4ca0f267677c6f1c9438547a7918e91314fe1768a06a491a557bb3aadbad490", false, true, true, false},
                    {"e896f9e8adebe6434f5ee4a5126b8a8ee47880adb47eb6bac60e721db5600898", false, true, false, false},
                };
                const auto variant = std::ranges::find(variants, digest, &CharacterVertex::hash);
                if (variant == std::end(variants) || variant->single_bank != single ||
                    variant->wind != wind_character) {
                    return {};
                }
                item.four_weights = variant->four_weights;
                float_position = variant->float3;
                return wind_character ? "skinWindCharacter" : "skinCharacter";
            }
            const bool float_array_weapon =
                digest == "d39f0783b29c6e8d7686c5b5b3a280d19f38e54ca682a2048dbc4cb7932b15a3";
            const bool float_weapon = digest == "dbe3af764627440fc9185f4f2308a0ee4afe985c6df42275d862a6ed691af15d";
            const bool float_static_array =
                digest == "79c8aa38e4c76b541f486f0545b6e6e6ac77bb527d7d4931b11180a99477d115";
            const bool static_array_weapon = float_static_array ||
                digest == "02450944976066fd0d6cc0031c170452cfb3e362d08d2a6e8b9b9aeedb0ce988" ||
                digest == "a3b97ae2b954b848d82bbca359e53312d2d9c083d0e0daa9a83acf76d80c0a31";
            const bool array_weapon = instance->capacity == 656 && set2 == 11440269406282170154ull &&
                inputs.size() == 106 &&
                (static_array_weapon || float_array_weapon ||
                    digest == "8985c4d83cc2c243530ceca621289e40a509c311281551d309285d00fb78bac7" ||
                    digest == "cfd44525923c2b502fb48b55a7712c9bef5bf557ae6e2a92d5dec76cb233a97e");
            const bool static_weapon = digest == "7eda10ff7564f5f87c6601b8d7e9249b14f8603e1d38b336fafcf687fcc09d82";
            const bool weapon = instance->capacity == 592 && set2 == 4311739361652689783ull && inputs.size() == 96 &&
                (static_weapon || float_weapon ||
                    digest == "7fa4b74c186645e644ab9b94129f6f5c82dbd93f46ac87f51229fe66cb05640a" ||
                    digest == "119ff5cee53574536f396839140061d6f05234c0f97c58d2f353451a5850e230");
            if ((weapon || array_weapon) && std::ranges::all_of(inputs, [&](const auto &field) {
                if (field.offset == (array_weapon ? 392u : 352u)) {
                    return field.source == "transform_address" && field.width == 4;
                }
                if (field.offset == (array_weapon ? 404u : 364u)) {
                    return field.source == "stream_offsets" && field.width == 64;
                }
                return field.source == "depot" && field.offset % 4 == 0 && field.width % 4 == 0 &&
                    field.offset <= instance->capacity && field.width <= instance->capacity - field.offset &&
                    field.value.size() == field.width;
            })) {
                float_position = float_weapon || float_array_weapon || float_static_array;
                return static_array_weapon ? "staticWeaponArray"
                    : array_weapon         ? "skinWeaponArray"
                    : static_weapon        ? "staticWeapon"
                                           : "skinWeapon";
            }
            if (instance->capacity == 104 && little<std::uint64_t>(item.shader.shared, 40) == 8527768776126132776ull &&
                inputs.size() == 11 && inputs[6].source == "transform_address" && inputs[6].offset == 24 &&
                inputs[7].source == "stream_offsets" && inputs[7].offset == 28 &&
                std::ranges::all_of(inputs, [](const auto &field) {
                return field.offset == 24 || field.offset == 28 || (field.source == "depot" && field.width == 4);
            })) {
                if (digest == "99575d06886a587e6fcea50dff88dec9d0b61a30bc7ed2630852a8bd0ab1a8c0") {
                    return "matrixCoating";
                }
                if (digest == "d682507ea2fbb453a98d3ed3bba57f2a478a5525606294251fab178aab3ebb8b") {
                    return "rigidCoating";
                }
                if (digest == "e27323a7d793eb591e50c6bc6a432602f93825687cd8f18251c199989e0c4e4f") {
                    float_position = true;
                    return "staticCoating";
                }
                if (digest == "e657b2e349c5cd65d29b5fa484107de4acf99eb09d03a5e2562371e80507dd17") {
                    return "staticCoating";
                }
            }
            if (instance->capacity == 72 && inputs.size() == 3 && inputs[0].source == "wind_index" &&
                inputs[1].source == "transform_address" && inputs[2].source == "stream_offsets") {
                if (digest == "83306e0d7b1da286d8a14dc2406c6beeaef5244ed5db693a2cace1a196a4d047") {
                    return "windPartLayeredUV4";
                }
                if (digest == "9134f2dd916cb446c855f33d9291ee0b5aeada4960841e01fa0bfc42d264fd64") {
                    return "windPartDepth";
                }
                if (digest == "c8a7318b01e876b03fcf484275246927ce72af23012d5fa797dace1277c7b31f") {
                    return "windPartMotion";
                }
                if (digest == "1d8b6ddda628bc8bbd311f115c8031fe600383d7d1405deb7472e1a386c445cd") {
                    return "windPartMaskDepth";
                }
                if (digest == "af54608c3a8df09d706abc1c216a00ac4099295102352d638fa0e6d0af0ec845") {
                    return "windLeaf";
                }
                if (digest == "dc67d3006e672b973a98ae8b4bd170579b21a95d0ecbfd5c5eb7b20de4d137db") {
                    return "windLeafMotion";
                }
                if (digest == "61f154689668c28e9f51a8c7a371e1778eeed00f59ee3ea3c943056456ca4e35") {
                    return "windLeafDepth";
                }
                if (digest == "0e30439732bbdc9f83dc8e481f1cddfb565d615063c87aa2d1cf56fcd20e9cf3") {
                    return "windLayered";
                }
                if (digest == "c268b80e0323da69c4fe3787745dc54d3231d89efab75adf9d19c3f533418c7d" ||
                    digest == "4608e55ba2e027c537350cdb21bf67cc7b130277025e90a3ba07ae9e31e21d73") {
                    return "windLayeredUV4";
                }
                if (digest == "15329ce72010ac6287205c24ddef30ffcee37ad99be902ad1ad03b0729e83f52" ||
                    digest == "29885410cd66a66d8b69cb026e5a5d55801971efbf7b0f8898f5a5d6e8ab7056") {
                    return "windLayerMotion";
                }
                if (digest == "f2bf87a5a1f2f3ba8450323f3d08337eb596b9bd33d842e79cd13c2128ee51cb") {
                    return "windSingleMaskDepth";
                }
                if (digest == "9df4c1a74ac5b4aeace802a6807aac1383e91f9d2c05fdc785f4ad9af13bea73") {
                    return "windLayerMaskDepth";
                }
                if (digest == "0cf1150633747f1fd97f58c758ed25e6224d3f3c61ea2e90e0fa4698230b50fe") {
                    return "windLayerDepth";
                }
                if (digest == "8ec159d74035fba2920e5b1e1a98b4baa6998dedbde7efd9d48519ea6b947df6") {
                    float_position = true;
                    return "partCable";
                }
                if (digest == "09d764ad989a9314bcbc937dda4a56df9a482b67e7693ba001513c9071ea2d92") {
                    float_position = true;
                    return "partCableDepth";
                }
                if (digest == "8625174aed04601a4842b698f480fc22fc3bb3e487f8d1bff8476a286c725314") {
                    float_position = true;
                    return "partCableMotion";
                }
                if (digest == "ea146e84aac13e7170581bc0c7d50d9c347d2e494694790a07b444561332072a") {
                    float_position = true;
                    return "staticCable72";
                }
                if (digest == "f7df8d997df5c93b2e7a4e6ff7ee51ea4f62d89cbdb7b0bd40c3046b98f2aeba") {
                    float_position = true;
                    return "staticCable72Depth";
                }
                if (digest == "2e60f5cf735b5ed510537aa25069ebb3408fc89709ced0e00f00b89d46a77d9e") {
                    float_position = true;
                    return "staticCable72Motion";
                }
                if (digest == "68d64f50a68798f107942124d54ec6717b696f144dc9d4ba2b0c949aa0d4dcac") {
                    float_position = true;
                    return "windCable";
                }
                if (digest == "2b35fcaaacb9abe1f806276407ebdac2107a3bc26cfc1e828222213fb380c2f7") {
                    float_position = true;
                    return "windCableDepth";
                }
                if (digest == "ff9892b0d78e4051bff09e6d3c3117d04c3bad69ed86269cfc0e107933e9bf06") {
                    float_position = true;
                    return "windCableMotion";
                }
                if (digest == "cfc7991d6ffb32322d6e4d4807720027bd108e91e22f0315a1584153337d1e94") {
                    return "clothVertex";
                }
                if (digest == "5fcf08e27c5c6550d4a909c9e2c7544a0192774550abe69d6849b9c83257d752") {
                    return "clothDepth";
                }
                if (digest == "dc5f05e4f37bbc8b45593f7035e5ccde24d3c9eb107b064fbe2e013b352d8a5d") {
                    return "clothMotion";
                }
            }
            if (instance->capacity != 68 || inputs.size() != 2 || inputs[0].source != "transform_address" ||
                inputs[1].source != "stream_offsets") {
                return {};
            }
            float_position = true;
            if (digest == "185069eaabe209bda2aa84155037a02b862bf026a6e85fec8c54d540bfc3511e") {
                return "staticCable";
            }
            if (!item.view_one_conditions.empty() &&
                digest == "fd9415cb814cdde7c0ef6d0f5934a37ef13df0998dee0830f8784f54118b574f") {
                return "preSkinDepth";
            }
            if (digest == "fd9415cb814cdde7c0ef6d0f5934a37ef13df0998dee0830f8784f54118b574f" ||
                digest == "c5438961c354b71f5538bfdac64746b0639ffa8cbd3aa50182ef3bdcc5131a26" ||
                digest == "7127e9ac1ad28385e679483e08a28a79ddb0ea556e4e1eca34da3884ad0867dd" ||
                digest == "c0c25a921d45a521b3cac92ca261cf4cea3f758cc2f3f245464d191bdd670720" ||
                digest == "c2de0fac93c2ebc2ed660e594346145692945305db69b330a3978ce89586c651" ||
                digest == "b75d6f6960bbe11f8d5d05a3c1e5b178cf603b6034c07e492fd3f050f801c827") {
                return "staticDepth";
            }
            if (digest == "9e03807c16b5a1d5c6ab25e76018c7e0e0992c21d33f82cf8ec1d9a759004856" ||
                digest == "f7c5de5a95f82eb5d148c21c071e53c3f53a9c12e535040c67133a9fa619c23a" ||
                digest == "d9df41a0314681cc6de5f85fe5f480839fbacc6b0a4d1380f79a1fb968beabda") {
                return "staticMotion";
            }
            if (digest == "729abce07492cae709e158919891f48ad7f7eee01c8d0adf720a2bf70c6f9701") {
                return "rigidDecal";
            }
            if (digest == "4ac72f2e503d5314cf40ead17f3d6ab3d6c06f2a65501eda03e4e3c02484de8c") {
                return "staticScrollDepth";
            }
            if (digest == "aacd430566139d2047f6d3ee4d59bbcf78b5c0fc3cbf286f369b66126cbfa19c" ||
                digest == "93aafda068132827527255b5aa606f016c13e2ff500b5ba61452384803505fa9") {
                return "staticLayered";
            }
            if (digest == "356db482f5d6db3747cd4b23be7be162babfccc1921c52cfb0f1d22c82bb60f5") {
                return "staticProjected";
            }
            if (digest == "9df63e655c253412d2291423ba0b6627480591346d96662f19f4f0beed6027d8") {
                return "staticMotion";
            }
            if (digest == "0cc7251bc557ab30d35c8acd72df1cc328b07683910599d5a0545fab0de05ae3") {
                return "rigidProjected";
            }
            // 27309814，四权重人物的表面、深度和历史均按同一完整流布局取索引 9 与 11。
            if (digest == "31642e5f176740199ef112811bd9d8fcffcafaf5726060d73f17b7691862a1c5") {
                return "skinSurfaceDepth";
            }
            if (digest == "e9e176c58d69e6b9bcb6398263ab2239e8b1e18eed0169535b67178c1d532bb6") {
                item.four_weights = true;
                return "skinSurfaceDepth";
            }
            if (digest == "1825ad595bae02d91bfac0a2922ef110e687135c22e5323b38a31f503c38a5b1") {
                return "skinMotion";
            }
            if (digest == "6a8d252fb023c3e827531afe140a194cae59e83f8018c4e32bd2d6433365953f") {
                return "skinEightMotion";
            }
            if (digest == "1ae5733055298273f4451a5922bad3e600e56b662cba9106b2f837dc2f34c042") {
                return "skinEightMotion";
            }
            if (digest == "469f545c1cb999baeb63bed1eb86d966b795e1bbd089c6103ac90ec7849f7588") {
                return "skinMotion";
            }
            if (digest == "d9fe6a6601e244507415d86de43c24ea84aa82221896f5cf666fa41e2a61891b") {
                return "skinDepth";
            }
            if (digest == "4e8ee9d56091b7d118d9df18bcb4c5012291c14c34f0b4f4df40728db841396e") {
                return "skinDepth";
            }
            if (digest == "8debf350b552cfa1c94fb008fb041b20f9c4087ccc5008e7134e70e1ec8e2229") {
                return "skinLens";
            }
            if (digest == "7421e525c4a3412df6f52b1c7977ff945651042e2dff64085c89e0373c456181") {
                return "skinLens";
            }
            if (digest == "a4eb8eb818c02355afad4e43db886525b3a07ef53809006ea148f8395501e125") {
                return "staticLens";
            }
            if (digest == "d9f0e6e9f728487b755818f931384f4b85be919d9190abdab783e0fa52f05680") {
                return "staticMotion";
            }
            if (digest == "e120527e01df76a467986d695fee2812185d48e32d7b16d215f73ea2f5f208d6") {
                return "staticDepth";
            }
            if (digest == "42fe95fe50d5dbc9eaedd4a21135e66aa2037a1f5e06f32815f0beb6e6ec4fb9") {
                return "skinLens";
            }
            if (digest == "6a1db05442e2cf193f6fb0e5abaf09567ab780d618c8afd6fafdd62c7492b12c") {
                return "skinMotion";
            }
            if (!item.view_one_conditions.empty() &&
                digest == "eb7c7e78a182d67785579b16ed6ebecbcc84ad35b4657ebe851b9e912cd8ca45" &&
                item.shader.stage_digests[1] == "90b357498283e1f1589c1f5ec285bd4897d797e9f1b6cb8d87b5af0b4aaac9a6") {
                return "rigidLashDepth";
            }
            if (digest == "d52b1eb21fd9a0f384e52123ee691441e6019730803daab4ee72f45283a3e647") {
                return "lashDepth";
            }
            if (digest == "1d6c086303506e7829766eca1a72a68e0235a5dafb8d6351635a8b7979e90bb5") {
                return "preSkinMotion";
            }
            if (digest == "3e04425dccc6121537231c05332b8869573e035f60030b16febc397291f8190c" ||
                digest == "631c3a2ae48fa1483e846a91e4fe58257a5dde410d883519d9b64c26262182af") {
                return "eyeDepth";
            }
            if (digest == "ff54386879acd69c8c73d0c6a6cc23dc78ee82c5e272f455f8a204f534631bf0" ||
                digest == "5971ecd269c5efdc57f78d9b6c40e9114ff7dd0c5771143feea76dc7c7e7e7a0") {
                return "eyeMotion";
            }
            if (digest == "89b43947a85e19f21d5081944b708f3d56c259968b9cb5274295912b1fe58b72" ||
                digest == "0bab26b559f28c975fb708cbbb3e53f84c3e77414a1a61d1d395acf603e5c7c1") {
                return "faceDepth";
            }
            if (digest == "c240be3e66c7a3416e725450d0fdbaea385d11f2f22b5e4774e71f9ef4b8d48b" ||
                digest == "67f8f815173bc788905c5a84439ac9de54c49e94115a51d46a59423867f89e3a") {
                return "faceMotion";
            }
            if (digest == "fffc13fa3f41d7063a6cded2bf43741562d1824494196a292c92723a4662b929") {
                return "staticMaskDepth";
            }
            if (digest == "81f0375d95c9a34296f284952dfd3dddde9f95adc04de024991b6cefbfd3b749") {
                return "staticDepth";
            }
            if (digest == "90d106815e15fb80280af239c13294f19ee82dcb6bb3971d1cb8638694289c4b") {
                return "partDepth";
            }
            if (digest == "4e135560a5a51976adaeed77006456790cb7967b9c0881f0e4bb6624baa8f423") {
                return "rigidLayered";
            }
            // 8bdc918f %73..87 和 c0b705af %103 起都按 12 字节步长读取 t1 的 Float3。
            if (digest == "0e01ec1d31034d329db9821b88ad8c6676e8d7ca91cef7e47220b0bdae2a394f") {
                return "rigidGlazed";
            }
            if (digest == "8bdc918fc6c8a63c3dc07d969c3e14e384129906429a34bbd84bb2fec34ec2f7") {
                return "rigidDetail";
            }
            if (digest == "c0b705af40e042adb79cdf7ef002a5b0e9d093f84d4d7f4234ec411be24ad577") {
                return "rigidMotion";
            }
            if (digest == "55f11d36be9a014421da50e5156c0f07f0e71e7739896c624c6b31dcee32b14b") {
                return "rigidTintLayer";
            }
            float_position = false;
            // 718d3653 %75..85 取 Half3，随后复用顶点字节偏移。其余输出与 89bef522 相同。
            if (digest == "b9f955602b9fdbada8c6f5193f1640fbe987c483dc024680edd22f97b9e32736") {
                return "rigidProjected";
            }
            if (digest == "8ebed71ab61d0a6c59c439151415c2cf0028594e77649128c4374b96239cbe01" ||
                digest == "870b957ea7bdd834b1fc19a6d36a562c88f79594b716eac3f43dd9e600bf4ec9") {
                return "matrixDepth";
            }
            if (digest == "3938f96f295111ab6575b7ac8c26deadcb47509d55009c5164d6cf056e5787d4") {
                return "rigidLeafShadow";
            }
            // 1b57caf3 %14..32 的两组 UV 在 t3 和 t4，%86..95 取 t2 部件号。
            if (digest == "1b57caf34482a620706ac4ac42ba3bd7d218c780a187f8c3c6153c3d28d42c5f") {
                return "matrixScrollDepth";
            }
            if (digest == "030fc0781c184bdc12f5e287862416d767166cae37d6247e9c472307c58ba1e0") {
                return "matrixMaskDepth";
            }
            if (digest == "ab8bee915bbc3f4e04e2bccf1b7283ef6376316fe0a7ffcbc94695169868cfbd") {
                return "rigidScrollDepth";
            }
            if (digest == "46c73cec84628f28d50603a5051f0b1ada14d1832e4adab6814d7a1b148665f3") {
                return "tintMaskDepth";
            }
            if (digest == "552f25c02f4dbccdc709f483b02370dbe1fb2be5a3ea916cc58eab3032461747") {
                return "matrixLayeredUV4";
            }
            if (digest == "8eaba1bbbb7521b4425921b07c4a555a7ba32943d36012d3eac8d96439e69654") {
                return "skinTint";
            }
            if (digest == "19b0bdc345e59e9cdbd7e1a9abfb41e16e185c64ce2800ae340c73309382248f") {
                return "skinLayered";
            }
            if (digest == "26fdcb7a96fad5b06d6c92136565c209ccd1670362856d6c4111d7a59bac6d2a") {
                return "skinLayeredUV4";
            }
            if (digest == "3ee624972f8014af087e33272af976344c612860ba4614e44e8409db3b141616") {
                return "matrixLeaf";
            }
            if (digest == "032f38b7e3cb626df5fdc2868f710114b13cba74c1309c7c4e2153a3f456732f") {
                return "matrixLeafDepth";
            }
            // 27309814，部件矩阵与 1c4a9394、342ff9ce 相同，唯一区别是部件流从 t10 移至 t8。
            if (digest == "9a4816445464b395dc3f0bf9e5afe211cb7ac97d38579796b18a82ea9b7667db") {
                return "matrixStem";
            }
            if (digest == "274174c599e44bf75bca6ace934e3f3b59a3325b84a4d867d8275206f6585f5e") {
                return "matrixPlantMotion";
            }
            if (digest == "342ff9ce2934497f19162469fc00108ef1526f28ae3e87ce649f2fe6d6215b09") {
                return "matrixMotion";
            }
            if (digest == "63bfb4ac60863ee10b8c6f0e0a3a2f09c1b4dcf5f68de118742d7e616814651f") {
                return "staticTintBands";
            }
            if (digest == "060e43214a47f889f92ec567262cd2b9067de4ee988ebfc1f2a064be28770261") {
                return "rigidTintBands";
            }
            if (digest == "2dd5b66e54c84bd8046a6c888003bfcec3e7de9fdd1f1d4e39a4ff50212b2c8a") {
                return "rigidTintLayer";
            }
            if (digest == "04f217fa6f60cf44414d9bd778c0d464437e37089a3810e6b8d7740fb2bc5145") {
                return "staticTintLayer";
            }
            // a933b172 %94..108 与 29aec586 共用 t2 部件和 t3/t4 UV，t1 步长为 12 字节。
            if (digest == "a933b172228600db1fed9f8d8f1465c1ab688898b998810f3965f1a7648360e9") {
                float_position = true;
                return "partScrollDepth";
            }
            if (digest == "29aec5868c64bed3f05f06ebe22e8163fb3fa4f59da7bc3830413fd4e3896385") {
                return "partScrollDepth";
            }
            if (digest == "ee44c4d3d5485572d3dc8c093c0eb81d0cea07a1449b9b92755ad48edbaaeaa0") {
                return "coatingMaskDepth";
            }
            if (digest == "71bb8464b1f8b6bb4ff672c9143d42cffdf61379423a62480f5ea8495f39f9d7" ||
                digest == "412d1e45fb29f1926ba3d276c54e6840adef1c265c2e0641189d62cc0695dc06" ||
                digest == "a4d6ca3a59eab709bfa85a863e1f2085ab1f96de2a98059e475ec6eb37ae5215") {
                return "staticDepth";
            }
            if (digest == "75938e9cf1fb28a524d417fa741bb8fcae8a82d528bd4d49d3b5e9c33eb66928") {
                return "shiftedScrollDepth";
            }
            if (digest == "808572d6b2e94741633dd19512434bd6c9ed0786897765f5414caa597b40ed42") {
                return "staticScrollDepth";
            }
            if (digest == "f64be2327a79db108a5267e574a058afba89ee65d7990cbeb2eb4af98d967ec4") {
                return "gateVertex";
            }
            if (digest == "08be72099b7961eef3a258baffe7cbc48a621d7e054fd6a9951c15e246a6071c") {
                return "streakVertex";
            }
            if (digest == "8038bd79a521b51c77b47e01d541418199b7f9e827fa0af62f72d08bccc2fb52") {
                return "staticGroundDecal";
            }
            if (digest == "0203ba072295472ff2796f12b9529c8f851ee6fa9a1a5674a8322d702dfc3a79") {
                return "staticDecal";
            }
            if (digest == "235e08ea21c14a3f2d6c180c18f6696e6f4eec069878d371ae350a1e0b057797") {
                return "rigidDecal";
            }
            if (digest == "fe63f5719611bdf0088d39c3b1846dd34102f1779df8626862c116abb77ceca1") {
                return "staticGroundBase";
            }
            if (digest == "11c016196a56c0eeca012a28af0e31f28e2e15a8c300dea462940336991a6261") {
                return "rigidGroundBase";
            }
            if (digest == "8fb252091d04cee83382e3f1c7d96103881466a56958c73999531b962a6ee9d2") {
                return "staticGroundLayer";
            }
            if (digest == "5eeee48259cb7240b6ceb528420a385ac62703b2ba8fb71e23d844e6e08720d0") {
                return "staticGroundDetail";
            }
            if (digest == "0aca20c1c3022ac3692926819e00ce9bceaffc562072261c518eeeb9c9959da3") {
                return "rigidGroundDetail";
            }
            if (digest == "1fb31a1ccb0c1e9241846a6e9bd40627a9e78ab7cc4f61b382f32740e63085c5") {
                return "rigidDetail";
            }
            if (digest == "2c84c45c0d0da26da97f05a71bfbf384b41e936aad05541ab7bc07a24f82e865") {
                return "staticDetailLayer";
            }
            if (digest == "3b90c9c26cc7e771dffa534d10925e7bccdec64eed4edac38fd7470aa53bd81a") {
                return "staticGroundUV2";
            }
            if (digest == "4f36681078b5d8a26907163526d71b9b5afb77ed2aa400256edf779198f759df") {
                return "staticDetail";
            }
            if (digest == "ea762d372e86f53913370af7c710d9c88b908fae153b159bec7d29e8fa2d0dbe") {
                return "staticProjected";
            }
            if (digest == "907abcbe60236d9767190794f25f2c1c969da6c966e3f95b133947d212d214d6") {
                return "skinLens";
            }
            if (digest == "02cbd58e28a78df6f9d108a7e75a0b49fb7437c5c46a098486f4ae08726be87f") {
                return "skinLens";
            }
            // 0d02e135 / 7c4809d5 的投影行来自 cb0，独立视图按相同位置和历史次序提供工作台矩阵。
            if (digest == "0d02e135e566c69923d299337da17dcdf9b4cad68e750fee2e8b6a69848947f6" ||
                digest == "a3a26e3dc76877d91f384cbef188964255a86a913be27e61a837fa13af453740") {
                return "skinDepth";
            }
            if (digest == "7c4809d55bfd5c29e886c6af80c0a1de45c5abd5b416184b9df74357a0b1f4e5") {
                return "skinMotion";
            }
            if (digest == "7e21354d3dd87e5bb38f7506165fe7f320c7afae271fabbc5b89d45b337a4e5d" ||
                digest == "96293088cacf2d428627ebdedecb5e91b57e874ed78dc0c0d3b528d01510e958") {
                return "skinDepth";
            }
            if (digest == "f9063641fcc95fa69529bdfb6afab17d76a91780a79559f76acca291cad6c125") {
                return "atlasSurface";
            }
            if (digest == "32c46db2e3e4c560279997de4cf6dd4ad3dd107d824f432e2f898e66ecf19654") {
                return "atlasDepth";
            }
            if (digest == "5ec9792016746c418161e602cfe307fab2305c09557aae02283fe7dc04ccf040") {
                return "partMaskDepthUV4";
            }
            if (digest == "898a714043fd3d26690952cb00bcf4f8b38677c0f23f9a3a0d0dd4550c2d4ecd") {
                return "rigidDamageLayer";
            }
            if (digest == "53e5da123ee8eb4f714d768083af5b5c29cf07f1b2b109b59735636eb938a405") {
                return "rigidPane";
            }
            // 3bcc0671 的三个 68 字节实例排列。非体积叶直接传递变换后的位置和种子。
            if (digest == "264bec6f2bdbc31c8e112134cb17a1c6506443db48d52b0c5db820dba67f1e47") {
                return "rigidLeaf";
            }
            if (digest == "78598acd4aa080b76d51f4d7cc67b1765d3a3e2d9d96cc0f29f2a203e4bd0d6f") {
                return "staticLeaf";
            }
            if (digest == "38ef2ec06ba902f34b293f5c7cd0caff93d85cda31572e8540b50e46ab58d55b") {
                return "staticLeafColor6";
            }
            if (digest == "42e0bbf768ffd6092e6a39a92686f073fa52674d9cbd22d48bf0520acaa190bb") {
                return "rigidLeaf";
            }
            if (digest == "e9771c2161a91fef31dc66c59cde69935ffd11800dc2e9c0e4eb1883deafd600" ||
                digest == "ad400187f00688c1d7bb7ae0be1a8791af53a338958c88e6ec20b00404487481") {
                return "staticLeaf";
            }
            if (digest == "58b7f4a3abc18ce57364e599adb7c1ac074771d10ab0001ccac64b304cee6b52" ||
                digest == "5451efc92ec8cfa3feda609efbc47249f5bfe27feecbb2334f864bca38f00829") {
                return "staticLeafDepth";
            }
            if (digest == "9f4bb1e7130761a51960c23678c4f69671592a6910c50e0d9bbcced6df7129b6") {
                return "rigidLeafMotion";
            }
            if (digest == "9c6bad24f6ded552606e791c2410c06445b786bd40221ddefe67da616663d601") {
                return "rigidLeafDepth";
            }
            if (digest == "aceba3244043870d7c7b7e029a0ed412b74ef388accb4fdde5bfa0baeeaf2997") {
                return "staticStem";
            }
            if (digest == "38be999a6fb07f44739f18de13b63999f4e861579c3f2c8fd6779129352d17fc") {
                return "staticMotion";
            }
            if (digest == "353ee738a78568164aec9de64fef7765121720230f801ed77c6dbe7310186118") {
                return "staticRgbLayers";
            }
            if (digest == "677f28cc5a723491a13cdab316b2c81c21802089f38aba85a7d94d8c68bf4312") {
                return "rigidLiquid";
            }
            if (digest == "6c9ec165a6e71e0d15d8026bcfecf94eed05fed9cd2dfd3d38630703260b1ca2" ||
                digest == "6b546c7bb3f11d1819a649e0b2bba1232620e4690a40e8d83ac87a1b4cfa0866") {
                return "staticTint";
            }
            if (digest == "ddf9242915ca1ea328962f96d53749fe1e51ef93d9fa6a9aed4a96f82fd83c6d") {
                return "groundStem";
            }
            if (digest == "ede343b5882134dc2eb1c69d3e5c07f3de4fa040751c7a451d21ac1d384f182d") {
                return "groundStemMotion";
            }
            if (digest == "3a71f9bbc52cda8de51867e130cee8f93ec104254d7a59a82c2eea9c6519e407") {
                return "groundStemDepth";
            }
            if (digest == "696e8532a93d322fdddde674b628f34e4f6c00826504b4a6f017182fd0da2377") {
                return "rigidStem";
            }
            if (digest == "49af215d2e05d305acbb6b83c70b973a16a525e2e068a0c3505ddf05c531e976") {
                return "staticBackdrop";
            }
            if (digest == "5c5efea7c1df3a895a972857d82dab0eab784ee6e1d827ac4f00d5c0c95e97a5") {
                return "matrixProjectedMaskArray";
            }
            // 两条 68 字节排列的 %67..79 都经 t10 低半字索引三行部件矩阵。
            if (digest == "2a0187f7f95aa576849742914bc730a9277788780db8f865f37579168dd7945e") {
                return "matrixProjectedMask";
            }
            if (digest == "195cf0ad793f3efba045770876822462151803a938f4826981d638e1e77aacb3") {
                return "matrixConstant";
            }
            if (digest == "f6ce35b1f98d4d545cef60bfab798321c0442da317faf20cbd559fe63f9f697f") {
                return "staticProjectedMask";
            }
            if (digest == "1eee475fb56de3af3f80294852f0cdc7876cb883d85ceed9389a8b1c7614de87") {
                return "matrixTintBands";
            }
            if (digest == "1b3f1e966b989d8136d2f17c61aa14cd38ed8eb18265e823afa86c6898c6e5c9") {
                return "matrixWeightedLayered";
            }
            if (digest == "1c4a939427ccbd204856889d2df70943db8f3bdd3bda0002b9a982dd8e2abc57") {
                return "matrixTint";
            }
            if (digest == "d213ae3c80e99dcdfe8405a724398f2f9429613930f81d7899c2d8df10ec3b85") {
                return "rigidTint";
            }
            if (digest == "912a1d541183a0bd45f8efafb44770130698cc81f5dda3a2bd89cc5f89f7a748") {
                return "staticLeafShadow";
            }
            if (digest == "483a19d9a5dd320f7dd12438a9d0eeab9ff4a685fea7273ede38d42e7b0d3dc5") {
                return "staticMaskDepth";
            }
            if (digest == "92e36296f416033fa71443d4e187a27cefe241a441a294f8d78956ae64ba60f4") {
                return "partMaskDepth";
            }
            if (digest == "bd07e6e9597d7ec4f60a2b80775c48e5e50d6a67e7276d42ea4709b4e2914b60") {
                return "staticWeightedUV4";
            }
            if (digest == "d355563d8f15e7e3b2b81fef7e7713e22bb85624e3e02ff3bd839ddd74f177ea") {
                return "rigidWeightedUV4";
            }
            if (digest == "9d106750d32061ac3782a3d5221f927992ee139e364e3aae9d6af34b3989e1e1") {
                return "rigidWeightedLayered";
            }
            if (digest == "ecbe1cc4ddecaf72cec6851774313788b3fb00e2e0d2dc6af0063c2aba3980f6") {
                return "weightedLayered";
            }
            // 四组 UV 的 Float3 排列从 t1 按 12 字节步长读取位置，切线流仍按 8 字节寻址。
            if (digest == "29c441b17a4f77e445c788e51bbf3fe58a90f48f6a247929536f0894123d96b8") {
                float_position = true;
                return "staticProjectedLayer";
            }
            if (digest == "3fe7874f75151b46006e1253db1c6fb42afef527b9c0d356fe86d4ef76e9c39c") {
                float_position = true;
                return "rigidProjectedLayer";
            }
            if (digest == "712faeb088d378d978ed77c391eef3d7581661e4c9b917eda382a3586eaf5075") {
                float_position = true;
                return "staticLayeredUV4";
            }
            if (digest == "10548a365e0ae2c4e155febe3dc5ed325d9515a905934c341a623e92c79a6aa4") {
                float_position = true;
                return "staticLayeredUV4";
            }
            if (digest == "faeac19d2b8dbe4f8a93aa81055da9384ebf64ab7931600e3ac7d0b53e05c219") {
                float_position = true;
                return "rigidLayeredUV4";
            }
            if (digest == "c8ddf81fb8d1e35fb9170c36b4c4d0c77394d9431e5bf6e15372d3236b43f3eb") {
                return "staticProjectedLayer";
            }
            if (digest == "ee6d1bcf8a17b7655ac0652ce502f3169d2f165e92b3c19fa2825444c9e24f6c") {
                float_position = true;
                return "rigidArrayProjected";
            }
            // 07125b3c 的 28 个输出与 803cfdba 共享部件矩阵和四组 UV，省去后者的颜色权重。
            if (digest == "07125b3ccdc0f19aaf525a9bba071de1ac4728c84a442ce9d1d01db10bb81c74") {
                return "matrixProjected";
            }
            // 803cfdba %86..87 用部件编号索引三行矩阵。170aa1fb %36 查可见性位图。
            if (digest == "803cfdba4d0a5a3905fefd658db0500c2fbf6eef1ca33b65c204395beb3295d9") {
                return "matrixProjected";
            }
            if (digest == "170aa1fb955e7ddfbfe84eaa71f6b862db88f46106f5173ddcedbf31e03602ef") {
                return "rigidCompactArray";
            }
            if (digest == "d9f10fb03471e4fe09cb0e30cbff2d0551d9501ce9f480f383f1f1b8d06089c1") {
                float_position = true;
                return "staticCompactArray";
            }
            if (digest == "834b9c5db97c7fa143ec0290bc8b2e988ddc1943c685b6db6e95b959117e04ee") {
                return "staticCompactArray";
            }
            if (digest == "1802d72b5a50976567cdf898ef260076ca50f092fa52c2c1dc22c7147879ae32") {
                return "rigidArrayProjected";
            }
            if (digest == "30055735a0b8e483f75bfbf4a7a78573a615c1c807f37e3aca590967d6edb04d") {
                return "staticArrayProjected";
            }
            if (digest == "e8a0f76a0ce8fd78e03294ad82cae0826769ab635d4b1673d4566010f8a9b038") {
                return "rigidProjectedLayer";
            }
            if (digest == direct_uv4_static_vertex ||
                digest == "e3137057b8e6517fda5cdba2d15212444674fa7f3ad0441076316001c7ea14cf") {
                return "staticLayeredUV4";
            }
            if (digest == direct_uv4_part_vertex ||
                digest == "dee6e00179fa1836d5e0351f46bb83433148e0d10de552f0cb42f7d70d5847b8") {
                return "rigidLayeredUV4";
            }
            if (digest == "c4139e7ca6a3a35fce4e32dc1a88a92e63b406ca8911022db9082d0f2c9e39c4") {
                return "staticLayered";
            }
            if (digest == "4e0385b4f64e307c79ef12aec10e3d6a004d41ce59afb1f4e8bda7139392ebb7") {
                return "staticGlazed";
            }
            if (digest == "8a8ab1dfc0cbda08d2558390d6fa1928e3277f8b7e1107e376467534b36e5361") {
                return "constantVertex";
            }
            if (digest == "1e1f037f535f595df9d2b5ae5f183f6977f36762147120c26ce9e70eeb072eba") {
                return "staticSplit";
            }
            if (digest == "31642cda24737e0fae6afa0c69341a6e7d0d8e02d3332ed73e4220df01367ea7" ||
                digest == "0b157fe4dd894cc0056835becd82a22e248866058d97fd436dc2c425c36873a3" ||
                digest == "f5bc734404d7ad2c8c6eae9336badced6b95bbfb95b982e726dd5560642e9bc4" ||
                digest == "b65405663f54a75aea6b70547f6a011de01cc517682666cdba87d1e0dc584a6d" ||
                digest == "8922df32a6d328216ffc4eac6d6a4d7641bcc53d28bd1e71b00f9a4f1434298e" ||
                digest == "c794777ce2dbd6f275814f11ed37bb99db2b4121347926ba7bbfcca59908bc51" ||
                digest == "daf88cd7565b35977bf698dda705cb19ae10e85b686bcfc17199b70a9d3b4749") {
                return "staticMotion";
            }
            if (digest == "7f993849ed6ff2df9f0dc77c45ecf3cb3463ecf28a992a6bc7759374ff82b571") {
                return "staticDepth";
            }
            if (digest == "a99dab50607aa98c32d893b82693278ce7b520e04701caaf0151057d9aadc55b") {
                return "matrixLayered";
            }
            if (digest == "9300e257e26d26c8d2e97a2de2381ed378781fea3f162909a108f20022557af1") {
                return "rigidLayered";
            }
            if (digest == "cceb6ccec8792439ce884de1591e1369d0b6db0f0e3916ec8e8030da59b0f31c") {
                return "partDepth";
            }
            if (digest == "5bb55462ec8d73751c1ef46825d7cf7befc06c7ddf128c287610505330196e13" ||
                digest == "13f25654c08b9eb0d0d5daa0952b0613cccece0d87a35a0931b98f8ea1152527") {
                return "partDepth";
            }
            if (digest == "31fabf347a10a6e3cf38bd1ca6db8a876af87d4b90da3f185da27b9f7d5c6dc1") {
                return "rigidDepth";
            }
            if (digest == "2a6a50f3d83085b3a41095de36b094209c8532eccdd289ca2b03667dd646ba0a") {
                return "gatedOpaque";
            }
            if (digest == "dad1456ea41729788127f06ce87a5eec18c6a7bda284beffb0a5242fcda3769b") {
                return "gatedMotion";
            }
            if (digest == "6c1843c1e435cf2d3fa7c2e40b4ef8ddded78b2111e06592a99b8777e2c1a414") {
                return "gatedDepth";
            }
            if (digest == "c14406ae75358b9d0933e02e492c6882241789dc65b9974308d05ed8276915ee") {
                return "rigidForwardOpaque";
            }
            if (digest == "19c5cfd3df3ae96a6d9b6f730d48b0339c9630812d0960f0c7a04f8f016daa6a") {
                return "rigidMotion";
            }
            return {};
        }

        // 104 字节实例、带绘制投影和普通 100 字节实例各自的扭曲像素程序。
        constexpr std::string_view dual_glass_ps = "9bcd98315005f4a18b48e38770d586ce663277da858c380366f45d4eeceff153";
        constexpr std::string_view projected_glass_ps =
            "dc39116fbd72aa90f9ee49c11e0f50f17cf1ca4ca35434ae4f05f3d560363f00";
        constexpr std::string_view compact_glass_ps =
            "b9a207c5d3e199ac76a14de94c4cb84827551c291dae5ff4f758f38ce6f2b55c";

        /// @brief 根据实际像素字节码及寄存器范围核对已移植的入口。不同变体的 set0 独立处理。
        std::string_view pixel_entry(const ShaderSelection &item, std::span<const BoundTexture> textures) {
            struct PixelProgram {
                std::string_view digest, entry;
                std::uint32_t cb1_size;
                /// @brief 按 t32 起始顺序记录原生只读资源类型，3 为二维，7 为二维数组。
                std::span<const std::uint8_t> texture_types;
            };
            static constexpr std::uint8_t coverage[]{3};
            static constexpr std::uint8_t eye_maps[]{3, 5, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t standard_face_maps[]{3, 0, 0, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t face_maps[]{3, 0, 0, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t marked_visor_maps[]{3, 7, 3};
            static constexpr std::uint8_t weapon_array_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 7, 3, 3, 3};
            static constexpr std::uint8_t eight_maps[]{3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t eleven_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t hair_texture[]{0, 3};
            static constexpr std::uint8_t two_textures[]{3, 3};
            static constexpr std::uint8_t cloth[]{3, 3, 3};
            static constexpr std::uint8_t backdrop_maps[]{3, 3, 7, 7};
            static constexpr std::uint8_t projected_mask_arrays[]{3, 7, 7, 3, 3, 3, 3};
            static constexpr std::uint8_t emissive_layered_maps[]{3, 3, 3, 3, 3, 7, 3};
            static constexpr std::uint8_t layered[]{3, 3, 3, 3, 7, 3};
            static constexpr std::uint8_t intact_layered_maps[]{3, 3, 3, 3, 3, 3, 7, 3};
            static constexpr std::uint8_t intact_uv4_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 3, 7, 3};
            static constexpr std::uint8_t emissive_uv4_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 7, 3};
            static constexpr std::uint8_t direct_uv4_maps[]{3, 3, 3, 3, 3, 7, 3};
            static constexpr std::uint8_t layered_uv4[]{3, 3, 3, 3, 3, 3, 3, 7, 3};
            static constexpr std::uint8_t coating[]{3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t paint[]{3, 3, 3, 3, 3};
            static constexpr std::uint8_t glass[]{3, 3, 3, 3};
            static constexpr std::uint8_t clear_field_maps[]{0, 0, 3, 3};
            static constexpr std::uint8_t vehicle_field_maps[]{0, 3, 0, 0, 3, 3};
            static constexpr std::uint8_t glass_maps[]{3, 3, 3, 0, 3, 3};
            static constexpr std::uint8_t vehicle_mask_maps[]{7, 3, 3, 3};
            static constexpr std::uint8_t blade_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t vehicle_maps_16[]{3, 3, 7, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t masked_character_maps[]{3, 0, 0, 3, 3, 7, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t response_maps[]{3, 3, 0, 0, 3, 3, 3, 3};
            static constexpr std::uint8_t patch_maps[]{3, 3, 3, 7, 3, 0, 0, 3, 3};
            static constexpr std::uint8_t patch_depth_maps[]{3, 7};
            static constexpr std::uint8_t character_mask_maps[]{7, 3};
            static constexpr std::uint8_t masked_character_coverage[]{7, 3, 3};
            static constexpr std::uint8_t character_maps[]{3, 3, 0, 0, 3, 3, 3, 3, 3, 7, 3};
            static constexpr std::uint8_t compact_array_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 7, 7};
            static constexpr std::uint8_t array_projected_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 7, 7};
            static constexpr std::uint8_t projected_layer_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t projected_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t panel_maps[]{3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t direct_fixture_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 7, 3};
            static constexpr std::uint8_t fixture_uv4_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 7, 3};
            static constexpr std::uint8_t fixture_maps[]{3, 3, 3, 3, 3, 3, 3, 7, 3};
            static constexpr std::uint8_t compact_blend_maps[]{3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t weighted_maps[]{3, 3, 3, 3, 3, 7, 7, 7, 3};
            static constexpr std::uint8_t coating_array[]{7, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t damage_layer_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t damage_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t ground_mask_maps[]{0, 3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t dual_mask_maps[]{0, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t dual_detail_maps[]{0, 3, 3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t tint_detail_maps[]{3, 3, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t detail_layer_maps[]{0, 3, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t masked_detail_maps[]{0, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t ground_dual_uv2_maps[]{0, 3, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t ground_pair_maps[]{0, 3, 3};
            static constexpr std::uint8_t detail_maps[]{0, 3, 3, 3, 3};
            static constexpr std::uint8_t billboard_leaf_maps[]{3, 3, 4};
            static constexpr std::uint8_t volume_leaf_maps[]{4, 3, 3};
            static constexpr std::uint8_t volume_stem_maps[]{4, 7, 3, 3};
            static constexpr std::uint8_t stem_maps[]{7, 3, 3};
            static constexpr std::uint8_t rgb_maps[]{7, 7, 3, 3, 3, 3, 3};
            static constexpr std::uint8_t weighted_uv4_maps[]{3, 3, 3, 3, 3, 7, 7, 3, 3, 3, 7, 3};
            static constexpr std::uint8_t mask_tint_maps[]{3, 3, 3, 3, 3, 3};
            static constexpr PixelProgram programs[]{
                {"b85fb808f21703ae1be60679a055067bc261ecb5137382079ed6e570f4aeab9a", "paletteGBuffer", 1360, cloth},
                {"5b114d7c515b8f49d5912c9c540b2358d6fc6d3fc1506cd47790e3b7a1e48e40", "heightBlackGBuffer", 16, {}},
                {"a749fa3ad4499e4627464ccbe0ca25de2a194c8907b32d2f6f653970d8bca94a",
                    "heightPairGBuffer",
                    16,
                    two_textures},
                {"f94de21d0a368e86309f4e4c16bce51df326d3dc1cb359af84a9accb0d9664e1", "constantGBuffer", 0, {}},
                {"85361483af1df625344d679a9ba6e19c49255e33021ba252b3d686aa657aa11a", "splitGBuffer", 0, {}},
                {"9f48d131ad752aed8ff9d2608d5fc35892e0928b606df3b47357eac0f7b65233", "radialDetailGBuffer", 128, glass},
                {"0fda575a54035e27b958801b82f4dfc5a8560869ea65722fcb7a39aa777aab93", "radialGBuffer", 224, panel_maps},
                {"2bb88c9363cbc19ad23888a7fd98f4890bad59dd7aec071804a4b2b8c9d9ccff", "heightCoverage", 16, {}},
                {"e71d8c7f68433d16702789389687955e380a0f812be1c5bac8add96f148ce527", "radialCoverage", 48, coverage},
                {"f0f5155a674060c1a462aa0489ab76ff3b7f4607cf0d77b6fb30e5640561aa2c", "radialShadow", 48, coverage},
                {"98e6ee52b67811669fa59d12ae1eed6b5ffd8c652dbf4fdde4fda51e9278df53", "groundBaseGBuffer", 32, {}},
                {"8860d6b5d20dda2326622d2a1e0490e0173ca22c9344ccc29d06147a1b4fc7a2", "groundLayerGBuffer", 128, cloth},
                {"3f29d47e5a94e81ee97a6e0c80b2e3e412dccc22b8162e31820c8acdbabba766", "compactMaskTint", 64, cloth},
                {"5d2da39151927a84f6a7389e32133bdb23f4c94aa7702e3ebe3656a7e30d574a",
                    "opaqueMaskTintGBuffer",
                    160,
                    mask_tint_maps},
                {"d6a46ebc218382068ebb4abfb3ebdd4634967fbdf815b4c1590b0de6ec3f48dd",
                    "maskTintGBuffer",
                    160,
                    mask_tint_maps},
                {"4e3aecf86003c526014d00b37f622997b1953883b0309196f98968608db0da17",
                    "weightedCategoryUV4",
                    704,
                    weighted_uv4_maps},
                {"37e98d7c2f617f8b1ad5b91c8a12864dbf4b01a72dc3e8b52e28504974d26417",
                    "weightedUV4",
                    688,
                    weighted_uv4_maps},
                {"122a9b59be8d2cec709d1d799dfbd0fbc853885400d722e066c9c35378d307af", "rgbLayersGBuffer", 240, rgb_maps},
                {"cb25380c075ba7d788ebe4d65f7930408c2af51881ab53be39bc772600cde73d",
                    "groundStemGBuffer",
                    64,
                    volume_stem_maps},
                {"c898bbac6bd947a224651d76b335acce144d43544223fc34527747e540bbc81f",
                    "volumeStemGBuffer",
                    48,
                    volume_stem_maps},
                {"9a29d471253ee891b08a9acc322ee92cf4f100800adb1068ed5fda45e394714c", "stemGBuffer", 48, stem_maps},
                {"1debed45d9bdc8e4b856d329973997d070e58f02df920ce1154160d7a7751863",
                    "billboardLeafGBuffer",
                    64,
                    billboard_leaf_maps},
                {"7df9fcc69db70f9e36bd9fbb6736f065ac0e3732aa01cc3fd70fc3526766b157",
                    "rigidLeafGBuffer",
                    80,
                    volume_leaf_maps},
                {"e5ad989fc0871b4cdfbe948b8e39cd885d2a19931f1c28839617423a56581cb4",
                    "volumeLeafGBuffer",
                    80,
                    volume_leaf_maps},
                {"e819a462c0c1055fd64585653bddeed3d6bdfdcffad2d9433e5fd133244da1a7",
                    "volumeLeafGBuffer",
                    80,
                    volume_leaf_maps},
                {"3bcc06712f54a095e35994ca1f979ad039f41517083a6b1b17ab78ba7e4335af",
                    "compactLeafGBuffer",
                    64,
                    two_textures},
                {"f06ebcf1c7ad1ad28a155ffab522622a24c3b9969b214a3e0f33ed1c41e023fd",
                    "swayLeafGBuffer",
                    80,
                    two_textures},
                {"b306fa10440aa4435da0b64f2f9387aa3fedcf97de06c42d192fb6dfeb7dfce6", "grassGBuffer", 96, two_textures},
                {"e38a4a2c94efa161a310f1d6f34e4c939e62890957d3f15c38d9659f7ff252d2", "swayAngleShadow", 16, coverage},
                {"222d34fec3f75f84a62b1195f30fd7aa50f0c4932ab63243036b4d136bb830fd", "swayLeafCoverage", 16, coverage},
                {"13bdc391b53d5cfdf3362b66a3a47dc72dbde70160976631a6146b5ddcafc304",
                    "matrixWindLeafGBuffer",
                    64,
                    two_textures},
                {"be8d2098318b325ef453af3c61680cfd6276595b3fa0ec6911b14ffd40e36ee4",
                    "matrixLeafGBuffer",
                    64,
                    two_textures},
                {"1d55ac13720b9b03648339ab6e24f356d6a2d45af24913ea4f8c2e19f61af62f", "leafGBuffer", 64, two_textures},
                {"e025f4be12c1c173390dc9c8302f998e0705a11eca808bb779614b147550c36f", "leafAngleShadow", 16, coverage},
                {"76fe9084165249edd7dd141237f6ccf61214715288ef57ac143382f94cb06efd",
                    "billboardLeafCoverage",
                    16,
                    coverage},
                {"b6f0701f2f1272738c37429ceda9fdb99b92ca07110d4ee2d3aba7b5586ac2a4", "leafCoverage", 16, coverage},
                {"9a6849cbd366b31656e8e9b555952cb2a6d7265ba212aa9762eb6782b32128f4", "leafShadowCoverage", 0, coverage},
                {"c5ac9c018d6629bb0f58c441f41ff85af3930f086d1a8260a73fef7247dabb44", "leafShadowCoverage", 0, coverage},
                {"add42f705da8f6f15398cacab9d5a414bb5f147793b6422b8b2727676317ea11",
                    "skinSelectorForward",
                    128,
                    coverage},
                {"af80ca5ea9e6119fb39aa3525f4c3198200a6572b1356dd21a1529da7199b13f",
                    "drawSelectorForward",
                    128,
                    coverage},
                {"46e8d43504fd28fd80754ef3c400a94ccee79eecdca3891efe7384bcf08a7a68", "selectorForward", 128, coverage},
                {"7eb3bd44fe9074b9ac40585be47f3ddb26bc328fc4a68caf17f06dc6088f27f5", "colorDecalGBuffer", 96, cloth},
                {"1115e8bbafc5f7715fb3676e1d96031a2bbbbe1f95994651d285b9123f435ac6", "exposureProduct", 16, {}},
                {"802c04dfe2d1f60e0759be8c390084eae14e2c636075961814056339ea3cb00c", "halfExposure", 0, {}},
                {"b26f8e2e0cb102536926665a160359c5c64c6ef9d0f092c5007c0bb6e699f2ea", "gateForward", 16, {}},
                {"15e29843a22afab7cdf49f247bdc6773d959480c17f4dd340279679e2ac07cc8", "streakForward", 16, coverage},
                {"07b02c0a777ac2762bf3816b2d7e8f10115da4184e932cec887b7459a2551c88",
                    "groundDecalGBuffer",
                    16,
                    coverage},
                {"4de4262b1f92977a9b4f15f68e3f653670587c4c67ca5e121b46b86b929b1757", "normalDecalGBuffer", 80, cloth},
                {"4269d27ecde6d80b2770126995f35aba02e4ad6446953a2f999cf05937e07ae2", "decalGBuffer", 144, glass},
                {"af47fe1425be4e172a81bd4a7b7c883e415b96c67dd8a569a816950505e1946c",
                    "groundLocalMaskGBuffer",
                    208,
                    ground_mask_maps},
                {"41b91bf6addfaff4aba79fe58a3f7fcc0affb143d75145cbd60e50f335c411b1",
                    "groundMaskGBuffer",
                    256,
                    ground_mask_maps},
                {"7e41889e2fb087e8668984935989f150061922d1f85314fc64bd4c4dc6747ecc",
                    "groundLocalGBuffer",
                    224,
                    detail_layer_maps},
                {"15a8b125c9f7664239dfbc2e0b358471d85cfc663d65d70d0829d471de89f972",
                    "groundDetailGBuffer",
                    256,
                    detail_layer_maps},
                {"cdf9d0fcdc08ad700835583e7743ab20dd71e5009d0780878268b6bc1e14d36f",
                    "terrainDetailGBuffer",
                    240,
                    detail_layer_maps},
                {"7bde9c602eb2c73b7af25c4d2f7e08ecd7f239eb75078e33a463f5a3238b1a25",
                    "maskedBlendGBuffer",
                    144,
                    projected_maps},
                {"566736aa1bab2ad0693f6c14f50708f5f0bee990c993eccbfee664b183187c84",
                    "groundDualMaskGBuffer",
                    272,
                    dual_mask_maps},
                {"51cf66c9f8017a4d66e5aa2e22e9e4f691947c2dffad71cb703ca4e28b7a533f",
                    "groundDualDetailGBuffer",
                    288,
                    dual_detail_maps},
                {"3f653adad0be171102f03c4445e4b2567f90d079a3f7454ef10b3ee5dbdc9139",
                    "dualDetailGBuffer",
                    240,
                    dual_detail_maps},
                {"3d2c0de48f713751beb308e0e2e0ecc800c7af70d076bc9850fd771a1f5628a4",
                    "tintDetailGBuffer",
                    176,
                    tint_detail_maps},
                {"81e6e192ac084becc908588ef7c17982acc396a54be443260bea05e11038005e",
                    "detailLayerGBuffer",
                    208,
                    detail_layer_maps},
                {"178095c95bc6225daac97837981b426e0f9d86ea98ccaf5103149f8d18445007",
                    "fixtureUV4Category1",
                    688,
                    fixture_uv4_maps},
                {"90649bf111a3a317ba5c81693ad5e678799d08fd31ace6c3fcdee47450465c94",
                    "vehicleTintGBuffer",
                    64,
                    two_textures},
                {"1c9fed004a969dce7b6bd951b418f2acdb80b7d050174b896971facd9d13bc8c", "windCableGBuffer", 16, {}},
                {"0c039d5123b0c4546c138f05f56e98b071e1c7808b343804734851ee92a2061c", "cableGBuffer", 32, two_textures},
                {"49de1970098fa7e7778d89af436b4159e449be54a73c7aec0aa1168b8e8b6376",
                    "groundColourMaskUV2",
                    160,
                    masked_detail_maps},
                {"1e2d57a9e8dd8cf872fba79d482fccf8211718b92fde4430124d92b522f8dc4e",
                    "groundMaskedDetailGBuffer",
                    128,
                    masked_detail_maps},
                {"91d5f4f53b231fcf3bfa376d6c8de7820f5a4f170219c2b8811fed2807ad7923",
                    "terrainUV2GBuffer",
                    144,
                    detail_maps},
                {"fd5d1ce50d45ca1fc59cb106609b63ba4e971ea28dcd2187cafab0d7ffc1b9d7",
                    "groundDualUV2GBuffer",
                    192,
                    ground_dual_uv2_maps},
                {"d7811eb30dc6655500fa7a2820207757097ba3a24bae0a803b0aac1db8355c1e",
                    "groundPairGBuffer",
                    80,
                    ground_pair_maps},
                {"b254fc18c3bb0a0cf6ec98a18cacc0848c65c7545e90dd4b242457ff8014d9c9",
                    "groundUV2GBuffer",
                    128,
                    detail_maps},
                {"c90e89704a2044fc4affc78eadcedae511d672c316429e069b48f4974c04c67a",
                    "groundColourUV2GBuffer",
                    160,
                    detail_maps},
                {"b4a4f9158dead97d6f03b2bd58fdbad43a5a50d3b3a5c683f59b2e6bc113bbc3", "detailGBuffer", 112, detail_maps},
                {"f55792a01b89334db6fa2d82d09aa37a23a9016059c433cfd9ecf98e0aa1051a",
                    "selectorLayerGBuffer",
                    176,
                    panel_maps},
                {"532b5057b9b205c11948d3bf2b063b5686a2d3fc6673e5941907dd59831a5bb0",
                    "rotorProjectedLayer",
                    1328,
                    damage_layer_maps},
                {"423abb5f7ab1c9ad629609acfc663bf0229857a7746963b4f79e19d7116728c5",
                    "intactLayerGBuffer",
                    1280,
                    damage_layer_maps},
                {"68f6b399d178a5c386f9736e3deee612d0c40ca4fa9f13cc1aae4c3d0db0a406",
                    "intactGBuffer",
                    1200,
                    damage_maps},
                {"875e90638372211a1a688aa10044d955d54bbc8c535f0b0fabcc5ab1cd918c82",
                    "coatingArrayGBuffer",
                    176,
                    coating_array},
                {"e352c635872470401f0067b711821860f2f0e09d6435c241466d843413e458e6",
                    "coatingArrayGBuffer",
                    176,
                    coating_array},
                {"a7a263a6608c28905ebde78055c59fe2cacd89fe70cf586363ddd9dbbf55c75c",
                    "coatingArrayGBuffer",
                    176,
                    coating_array},
                {"2bf1a23a3b985d63be76193d99e8b73ca36c63d5035cc651590942dc0294094b",
                    "debrisAtlasGBuffer",
                    112,
                    two_textures},
                {"89d6902d1dd7cc9ad8a3c7ba38bd90d4cbf4ac1f289c6c14a02bd5731ab8a1d0",
                    "debrisAtlasCoverage",
                    48,
                    two_textures},
                {"a14efbda45b2feb1a31dd06c6af22be903ccbddf7420094f23e2de33e45de018",
                    "debrisTintGBuffer",
                    96,
                    two_textures},
                {"d02c71e6257ed833f52dd6375f733b41d97b39f003100db6bbe2061480cd06de",
                    "debrisTintGBuffer",
                    96,
                    two_textures},
                {"f7091bffeecec2e3a4e59051bf67ac1b3132b89505c24771247afeab45c5e059",
                    "scaledTintGBuffer",
                    96,
                    two_textures},
                {"7de7993b1f645d6498e646c9809ac7c72905107b495670500c6a7e13d5bbb65e", "clusterShadow", 48, two_textures},
                {"352c3992f60d881b156e31c26062a7a1246ee1bb6dc0cde1bf59c50956e04f7a",
                    "debrisCoverage",
                    48,
                    two_textures},
                {"69d8f78b6c7fd213852ea528e3aa44b81e213d38dfd8f67d50dfa6802b52da9f",
                    "debrisCoverage",
                    32,
                    two_textures},
                {"e6eae5f4e8e66b5b50d367798b1e10f5a33f67b3e178daad592683ab7b59965d", "shellHeat", 16, two_textures},
                {"70c47c89141d8d25d92d8212b739ddbf5de07f6d56b024a0cc686e9ceec57551",
                    "scaledTintGBuffer",
                    64,
                    two_textures},
                {"1090a04e6c4715c519624456aac88f40a8dadc5d37f671ed74567e2f8c72bf53",
                    "biasedAlphaCoverage",
                    16,
                    coverage},
                {"67b20d2f9fac7078240138b957c4bec887a53af55eef66cf1af05e89c723a502",
                    "dualShadowScroll",
                    16,
                    two_textures},
                {"31876bb4d1dddf4da00408c70203c9c2a886533f992ab78ad6a9590cfbdba8bf",
                    "dualScrollCoverage",
                    16,
                    two_textures},
                {"4312679f7a2f455c54477f0bdfd7799ab2e507cf3c766b1fb8a298e952529f32",
                    "matrixFixtureUV4",
                    688,
                    fixture_uv4_maps},
                {"26dfce9513a789d0744c301676e38bbc3529dfd722e51d56bfe3e4158b1fe7c9",
                    "directFixtureGBuffer",
                    672,
                    direct_fixture_maps},
                {"9daa8920aab87c970cbdf0755afaafe97bee7dbab0d4f3892546686d0b59b0fa",
                    "fixtureUV4",
                    688,
                    fixture_uv4_maps},
                {"61f34c33b20ba3f151918a260941d1ee2939fbd6bed95b6e70b7a41c67f52903",
                    "matrixFixtureGBuffer",
                    592,
                    fixture_maps},
                {"41cb4a640eebe966b3cdea7af21d7438c577f0e56f412a8a70dd1b3a6d4677a6",
                    "fixtureCategory1",
                    592,
                    fixture_maps},
                {"dc21ef1b30927d9a6478ffddceff1e0e1339157195223adbe62c2c0d8ddc9455",
                    "fixtureGBuffer",
                    592,
                    fixture_maps},
                {"017a4f902935a6fa51a27697d61165fc638734ab6bfd384cb420004f1977991c",
                    "matrixWeightedMask",
                    608,
                    weighted_maps},
                {"0f7d4e8f662bf2b81112b26fe66d09ae64c3d068f8d74c1bebe16a4d52fbfc37",
                    "matrixWeighted",
                    592,
                    weighted_maps},
                {"376a470d49a133582af2f6a28bc04a4d8b5817c86fabedac16ef0e02692f9c02",
                    "weightedCategoryOne",
                    608,
                    weighted_maps},
                {"eab44eb60feb3b1c5b9e08d522d157def6fff07c083af402428a96fd6604fabf",
                    "weightedGBuffer",
                    592,
                    weighted_maps},
                {"7167507cee7935f87a34470b04ef2f86e089cfae94a0a25bc714ef51a546c33e", "panelGBuffer", 816, panel_maps},
                {"28eb318d4c9ae0ac11cb60199331dec6942afde10f486bb58b9dbd67f0525502",
                    "compactArrayGBuffer",
                    512,
                    compact_array_maps},
                {"f18766f139ebffb81996e804487c8093d793620b4ac0e6c5caf0c80b4c84db05",
                    "arrayProjectedGBuffer",
                    608,
                    array_projected_maps},
                {"11c153641b31cd537a5dfcb54de45ca759f81bc5ff7297ddea66f413413901e0",
                    "projectedLayerGBuffer",
                    448,
                    projected_layer_maps},
                {"c1a31ef9472361b55ba061a6c60b58967a8a29c5e1f3ba79f25f1984b1485262",
                    "projectedGBuffer",
                    352,
                    projected_maps},
                {"14be197e0444dde77e73d929671205b7ae25cb7eee7e45df29710a0a8150aab3", "armCoverage", 0, {}},
                {"4f57fcc718ce6bc7892150c0018c4749c4567ff6124bd23329dc37e034e0707a",
                    "responseCharacterGBuffer",
                    48,
                    response_maps},
                {"4dc0f302e4649b6165a2d1ba86ba947ca9a85157481e65593cabcfc75c7e4e1b",
                    "responseCharacterGBuffer",
                    48,
                    response_maps},
                {"6bfe80b1a926330800d5044310f9fc159249c884f8f4d53173eb01597a2dae94",
                    "responseCharacterGBuffer",
                    48,
                    response_maps},
                {"39b7bc464aee0f7fc8fe9b369f32ab672e7f5d203d1f9cf679145cbfdc737bf9", "armMaskCoverage", 0, coverage},
                {"682a772c3f6c86e09173196f116ff79b0aaf08d09fe6d6fef99fb48e62b6ba6c", "patchGBuffer", 64, patch_maps},
                {"1865863fd4429bc142b7fa9e50ebbf397506f77a2c4b32fcc8d713352c17a2d6", "patchGBuffer", 64, patch_maps},
                {"e3cb6c22074f1ef99a99b41e4a12ed77b063d7e1f320b168e3bfbd9025be11c5", "patchGBuffer", 64, patch_maps},
                {"efbd837a7b280269ad4af6510b807ac051aad2ade6d6097046f27af15f89cdc4", "signalGBuffer", 48, cloth},
                {"6834bd6b66e316f50e698d6278fdde6791a7134ec4b2ee4058a1523a2aa3d185", "weaponCoverage", 32, coverage},
                {"f7bff2c9fcfec9090200e96d9e20d5f60e23e0425419920232e4591ee193798f", "weaponCoverage", 16, coverage},
                {"db2036ca858ab100e182e35a979400239f93fe7f625d8a820335683c6c4d7b16",
                    "maskedGlassForward",
                    48,
                    coverage},
                {"4cbbfe6a4f1c44c9de8cafe22dd72ca19aa4eb05b02abc48246bc8fcd4374d7c", "weaponCoverage", 32, coverage},
                {"2b743a2c704088bbb7f6d84a252b75d5fdb5c8a832aa32620bbaa32ba8bcad7a", "weaponCoverage", 16, coverage},
                {"7e031977d80671a21b28b229c2f7ca46a518caa8f95cc9c41c7828b368e412f0", "weaponCoverage", 16, coverage},
                {"2405ecc43cbb3f38f76951ffd0eb2d3c278878edee72bf459cc6125aa66a8e6c", "weaponCoverage", 32, coverage},
                {"9595b67154c49b3fb52ff0a8b07764bbfd0688e02af0ee36a9054b5326c9c9e0", "weaponDither", 16, {}},
                {"aff12e0a71c4a5bc6f022909c5990e4b4570f698392d7d14330adb9ce74b603a", "weaponCoverage", 32, coverage},
                {"a04e1a2a65c85b31d93e3c0edc1b0a8ea972e9dc36f63ce7fc937e50815f95d6", "staticRadialForward", 128, cloth},
                {"eee9d6664669beeb2d52e792bd35314817801be3b3cb0a78173676c83c59e2dc", "radialForward", 128, cloth},
                {"359cf894ec545a3035f87ebd42a00c191cdc29cd40a4f8c319e10c9c9a9850b5", "mappedReticleGBuffer", 48, glass},
                {"1d67a58c62a9cad32c1917f213a3efd66114749426debc3c0238f8fdf402baab", "edgeReticleGBuffer", 80, cloth},
                {"8956a86fff3da2929e32e0e184f39ba09009330aaff1b05410cb03eb301bac5a", "reticleGBuffer", 80, cloth},
                {"aec1356a9583e16944cbc5bd5e3471f54b96afeeaa60e4a39feb4e42d1c7fd36", "scopeForward", 96, cloth},
                {"ca56e49e0d09d190b8c1030b4978b623c07639d3d2c69cebf9c36318fc57c28b", "signalGBuffer", 48, cloth},
                {"de077ff9b24e464f1867f327d992deddcb126b2022e7d69e1e4892aaddc8ecea",
                    "maskedGlassForward",
                    48,
                    coverage},
                {"142202a0b8b577433a3e5ee18e79366fa85fa41e61391be799cae928ea473a26",
                    "patchCoverage",
                    32,
                    patch_depth_maps},
                {"5e3e9ce2c57f07d56061cd29aaedef6dbce6db4be868f5bbb5594e09d0fd5768",
                    "patchCoverage",
                    32,
                    patch_depth_maps},
                {"56b31221ee9bb4eb162166a34b90e84aa08b120a882b66d3dfd6e7723879b530",
                    "patchCoverage",
                    32,
                    patch_depth_maps},
                {"fa5cca498055d6ddb7888777346e4dfd56f652213dbe25e621f58e13c923f9a4",
                    "characterMaskCoverage",
                    16,
                    character_mask_maps},
                {"e2f373e2dd97d26f232d2908f8aa1ac3db281b07006b72a688c1dd51469ba7ad",
                    "maskedCharacterGBuffer",
                    112,
                    masked_character_maps},
                {"59314a8a8c5269ed498eb6997fe788d5135e8fc6e70fc988c79ff4256cb6482d",
                    "maskedCharacterGBuffer",
                    112,
                    masked_character_maps},
                {"4064d696837c9cbccbf6336000c28a9c3c2cde238d858eee8c8395892ad7f7b1",
                    "maskedCharacterCoverage",
                    32,
                    masked_character_coverage},
                {"499f8a878b2e2e62846e470a925a7de8367ee1bfbf1d496b8152798db95a81a4",
                    "characterGBuffer",
                    96,
                    character_maps},
                {"0e46d2bc452a4db83dda13f0309a2c7942bae7f9ecf25e28eeb59e9f67f855b7",
                    "characterGBuffer",
                    96,
                    character_maps},
                {"572ca03fab7cff5aac25cabf5d3a4513dbfec20ea452498cb137d3c871c81ac5",
                    "windCharacterGBuffer",
                    96,
                    character_maps},
                {"31f47f4c1e718abf6e20b6ad2badb3d79918d3c3e44ea0a85a7a1cc40cf49db2",
                    "windCharacterGBuffer",
                    96,
                    character_maps},
                {"6b8a946b975e14c07ea4045df1e8e6cfd8a37508f6cc6394be3d15b0f47f124b",
                    "windCharacterGBuffer",
                    96,
                    character_maps},
                {"b4b40a0165a70e4e5972cfb0aab39e9f8f07168564ccef684e1c940f50c9b811",
                    "characterGBuffer",
                    96,
                    character_maps},
                {"8450a62c3ad94a504f18fb37cd8eaa73dc48faf6d7e506369771ca76bb46b194", "paneLayerSingle", 256, coating},
                {"a72b52c3387055d8c8c75e5c8fae47025419f9e3af0ef6663d1de30d26b8088d",
                    "glassLayerTwoSided",
                    336,
                    panel_maps},
                {"dbc83e34f44c68d9650fbcb01737ae3db7b51c49091184de4eb3d7befe51e1c9", "paneMaskSingle", 176, cloth},
                {"a74057747d1df581723aa453ec938fe3f60a38c01bf26485d2fb1b04e1630e71", "paneMaskForward", 176, cloth},
                {"14481bbf042402d50165bac29fe82f274be9fb0deb89dbc74f7bb01d449160cf", "paneLayerForward", 256, coating},
                {"43dc54fecab4061a7b49ab7659fd2b832844d06ccf0a86697ad31f15ad4e4807",
                    "damageLayerTwoSided",
                    176,
                    coating},
                {"5d5aaf239d95a8fe4daf3379f4553ab78be3ac14a4e63f61578fb008b29385cb", "damageLayerAlpha", 176, coating},
                {"d5b01900327b2bc782c41567d0a09811e589f0a894f22e5af77ee74c165d46b8",
                    "damageLayerForward",
                    176,
                    coating},
                {"5ad7060c13c17d245e35bd1185c46f5a556032a1cf8e15d50d5de80e910db7f5", "liquidForward", 96, two_textures},
                {"535b1256518472b75c38f22a8c706b0162d07f0c039d470e03d57d627a8f440d", "paneForward", 80, cloth},
                {"f1f43865741d2065b0579db83bff7ebfcdd9096cb853a27043f74e44757b75ad",
                    "glassLayerClear",
                    320,
                    panel_maps},
                {"6e7928626819af5bab93cf164b2fff3b99670aff7db2a58cb8a065d8504d36c4",
                    "glassLayerForward",
                    336,
                    panel_maps},
                {"b23efb257216f2040e0f25b32ee15c00c3efb315a1ee4a2e9f4272f4d84b3c2f", "clearGlass", 240, glass},
                {"d36df058fca5c7b3e1d544a25a24e2d00e2d5302f6cbe9b7f34c92d4f7d6bf61", "clearGlassTwoSided", 240, glass},
                {"ff4fe106e61bf342fc1e98db51dcf7e1fd05caf3c62108d1e0768c0104fd2f1b", "glassForward", 240, glass},
                {"adbd42ad4f386d1d87c49b1acab6b74c197d54c4fadc88b6adac67ea65de7df6",
                    "glassForwardTwoSided",
                    240,
                    glass},
                {"8df5b8eece9b30d33d589aa843311d40be7193ca4ffee38205b75551b5e44331",
                    "weaponArrayGBuffer",
                    288,
                    weapon_array_maps},
                {"9ff2b12a325f3e13cbac2c424233cb7986a2eb881b9a5a01228a8f5116c8c7d6",
                    "weaponArrayGBuffer",
                    288,
                    weapon_array_maps},
                {"61cf170ee081fdbcc8879492ada44502f7ef26bef0e82a59f1e83b0ec2e54bf6", "bladeGBuffer", 352, blade_maps},
                {"5a0bc13cde97033feef03e7be930138575c2319ba10656ebe911e309acf2641a",
                    "vehicleBody",
                    384,
                    vehicle_maps_16},
                {"3104888c5e0c97f4087a5ec177762060994fa09226f8d768ba02613b6e36eec3",
                    "vehicleBody",
                    384,
                    vehicle_maps_16},
                {"38f6307de040fe5c8f342b2d836acfd41dfd215276f5ab5e2e990985896ed1bd",
                    "vehicleCoverage",
                    64,
                    vehicle_mask_maps},
                {"6f6d1379b8df2386eb582e743db0c719c1cb81996e4c81cfd963791257c62a1b", "flightGBuffer", 16, blade_maps},
                {"4078357587df27f07036325a929251934ce6af5d309d71065948c6d0994aacde", "flightGBuffer", 16, blade_maps},
                {"1959f6b18eff1f9af7578c1c1001c3d222c186590d5e279cc3101e43414d7df0", "gaugeGBuffer", 16, paint},
                {"124eb099a0d1b40f4e693184ae9412c3f342b48fd3b1e930a68279a727554bbf", "gaugeGBuffer", 16, paint},
                {"07ace52801f4a8047846e9fa9ce6051540cc9fd6f91bc928d89ba4c4842599e8", "gaugeGBuffer", 16, paint},
                {"6860c8ccc5abee5f2525b5a07a03b0e9bb52ad966d7b998055e466aa50b8db4b", "heightLayerGBuffer", 112, cloth},
                {"cc2193018771e46277df29b7ba0cda79e3028941271fb0917bc61770659b9d3a", "hairGBuffer", 80, hair_texture},
                {"ad1c74f1c94316178cb1d6b445282b894930325cfdbb0c084a4f243c7baad2ae", "hairForward", 80, hair_texture},
                {"c4ed4424e884f1db39a24e6a7a0bdba9ac46bd8fdcff6371effe72b1e25e2791", "hairSimpleGBuffer", 64, coverage},
                {"51f9ef2dfa3aa8c809dde86b63e49022157ba876cf95f284949d245568324ef8", "lashGBuffer", 80, two_textures},
                {"46e0312ec18eb82f7ac78a82bfee709cbdbaefaca650a68d9b51051c211b13f4", "lashForward", 80, two_textures},
                {"90b357498283e1f1589c1f5ec285bd4897d797e9f1b6cb8d87b5af0b4aaac9a6", "lashCoverage", 16, coverage},
                {"438dc77226c4c65be9d0fd811a32cb0146004d6e7007b2fe6a784bd1cab97ba6", "meniscusBlur", 0, coverage},
                {"8db8c372bb86c80f3d127c34ae92bf4f0799e454674456e530c8040346d4e47d", "meniscusForward", 32, coverage},
                {"bf157622dba7137888551f9da1430867d085bcdc043f08d8bba4da78dcf9906d",
                    "markedVisorForward",
                    176,
                    marked_visor_maps},
                {"f1375e714a0a6883be5f8bfae74b9ef93a2c795f0691d7031a39490db689412c", "visorForward", 80, coverage},
                {"816631eb882295a156bcfd7018759a320240ed1f4d898283483cb075f70c7921", "canopyForward", 64, glass},
                {"00947d9c965d1ebb944b9e49ccf81905b745235f3cb1556c8ceddea3ff4ec3c5",
                    "vehicleGlassForward",
                    208,
                    glass_maps},
                {"435089ee2dce15bdc2af39f115855965fa89d75f8d5873e6f43e628c32618593",
                    "vehicleGlassForward",
                    208,
                    glass_maps},
                {"fb8c4b52f0555f0f9cad563b398cd3a5e8b0486f15fce55f84c50a54e994cbc5",
                    "clearGlassDistortion",
                    224,
                    clear_field_maps},
                {compact_glass_ps, "vehicleGlassDistortion", 208, vehicle_field_maps},
                {projected_glass_ps, "vehicleGlassDistortion", 208, vehicle_field_maps},
                {dual_glass_ps, "vehicleGlassDistortion", 208, vehicle_field_maps},
                {"4c4837b1b7052647276bf816d9b1b2b45fc0f3304bc2298680927b45b9757c4e",
                    "vehicleGlassForward",
                    208,
                    glass_maps},
                {"3b1d09a567bf17c0904e1393f23f7a4700a02d3c511fa665784c2334aad8f04e",
                    "vehicleCameraCoverage",
                    64,
                    vehicle_mask_maps},
                {"98368ef23d2dcfd0d96bae94a50bf0572a04234c5e9d6c05dfa2824280c463fe",
                    "skinVehicleCoverage",
                    64,
                    vehicle_mask_maps},
                {"5617d87275de5c30f9f8aaee145bac3efb26973ab361d4d25ea0a25b6e05e478",
                    "partVehicleCoverage",
                    64,
                    vehicle_mask_maps},
                {"c9f98e24dc0a5783074f14a7bf4e7badf8d8929e10584058861ccf25170a051c",
                    "singleVehicleShadow",
                    64,
                    vehicle_mask_maps},
                {"dabe23bbf4699893b01487914f76ba73f2d93404181d9d5bfa223947b294fa48",
                    "partVehicleShadow",
                    64,
                    vehicle_mask_maps},
                {"013202c3756282793d198742b727f326e0ced89505aa926b9064dad74f6c01b4",
                    "vehicleShadowCoverage",
                    64,
                    vehicle_mask_maps},
                {"60d7f3f207de8ba7c751523ac0a8e070408b2a032305f8893a0ab6ee49052150",
                    "vehicleBody",
                    384,
                    vehicle_maps_16},
                {"d0f31541b9b8626849e3ad96a5805d4104dce5ec918224b270e0a97d0f728dfc", "weaponGBuffer", 64, eleven_maps},
                {"4048a9d0302599907f81938fa5f1b1632b7eed573b005b0b22eb326905e46212", "weaponGBuffer", 64, eleven_maps},
                {"752ed032bf11d972dbd4d96144d22b443b810b57b1b0dd895a4e1d57e71d3014",
                    "localBlendGBuffer",
                    464,
                    eleven_maps},
                {"f01f741a8f3e3fe61637c08e2ab54fe2082beab51757f09b4bb495b70cb86873",
                    "groundBlendUV2GBuffer",
                    384,
                    eight_maps},
                {"3300a5967aa4e792d1aacfc78a7360e101e82c08f45d1214f5e1532e3e19ebaa",
                    "groundBlendGBuffer",
                    480,
                    eleven_maps},
                {"a68c7a700b321d60bdfc41e0ca5c32a5d694a96fdd736d0be800f5a98a606a43", "visorGBuffer", 64, two_textures},
                {"eaa6108f9becb01537fa1e4c49279e7a6e0d0b5363f30262d1b02d87a76af78a", "opticalGBuffer", 112, {}},
                {"77c2c59d6fd008f9da6a04cbfe19b40bc3b50db1990294bc3e2cdd2efbc25440", "opticalGBuffer", 112, {}},
                {"fa6bced440b8d78fd03646cd530452236d1c5bbdbeff1b11a152e54d16e110b0", "lensGBuffer", 16, two_textures},
                {"6871d218c3b6fac9529371d1db75f9d0b27341d20e414fb2cb42524226e0a484", "atlasGBuffer", 16, two_textures},
                {"3a5f93996581c764fda2cc5c51adbb40ad3454bbf8f3182fd4f376c2acaffda9", "atlasCoverage", 16, coverage},
                {"f8bd7230fad027462eda9bdc479a57cad6c6fdff198c404f99c24d5963d57279",
                    "fixedTintLayerGBuffer",
                    128,
                    paint},
                {"bdc5739da23586807aabaece38bc968c42bc7251123ea1ba1825f114f644d5be", "offsetLayerGBuffer", 272, paint},
                {"231dbb6e36dd4b9f8b9f8f189bf9d5134992bc0eee3ad40ab1b64f26c6a1e4df",
                    "matrixTintBands",
                    336,
                    two_textures},
                {"82b2124df5886d99a52fd6caf751dd0db04bb7f7f05fa9326a1d646ffbd827c0", "tintBandsGBuffer", 432, paint},
                {"0ca12f52543040ef14fe1609b3f3ed9d2fdfbbee7cb77c0b5327b570020e3a14", "tintBandsGBuffer", 432, paint},
                {"9575ac1b74830ed4390214c7a4fce1705e430a1d0c90aca787058f1a6b3d3ea5",
                    "fixedPackedLayerGBuffer",
                    112,
                    paint},
                {"b9939f20374cdb8d55b3dcc1bb7e983f0604073cf2b5365c57a365f925e79f6f", "packedLayerGBuffer", 112, paint},
                {"2ba7bd26a407ee46c31b397efbeeffffa3adfc83650e32a270265406b2bfd12c", "tintLayerGBuffer", 128, paint},
                {"5da752d43ad5e7e12546eedeca99f50203046d486af043ae13b92c6a9747c7eb",
                    "packedPairGBuffer",
                    0,
                    two_textures},
                {"3d3aafdaea7e188ee5ade06d68e954a1c1bb07e71b8695136cacd52c2790b878",
                    "fixedTintGBuffer",
                    32,
                    two_textures},
                {"40871f86457828544ea650a06bc6f1e82973df70a7fd497931b08cf41e747566", "tintGBuffer", 32, two_textures},
                {"73ed49d84fc3168268b6927f124522f36c42d842c010bb19d16c0a10275aea73",
                    "windIntactMask",
                    1248,
                    intact_uv4_maps},
                {"af30542a521772f73f2c69a2272514d23625d3a256bef1030c7c1a409d3b73a0",
                    "intactUV4Mask",
                    1232,
                    intact_uv4_maps},
                {"8b716e2ed7a02dce50556791b1cdc8b19696f3ada428d7ec53d943051c966a04", "facadeGBuffer", 32, cloth},
                {"6afe0b57baf3f063b334dbfc1b624135d9adbdfe56cd74eb7a74a38ec4f72041",
                    "backdropGBuffer",
                    208,
                    backdrop_maps},
                {"6b87d4cb0ab1e6d0f53cd29e7eb22828dd784122476d21b2d26d6219a291861d",
                    "projectedMaskArrayGBuffer",
                    240,
                    projected_mask_arrays},
                {"a0338e98b5ebd3d1945bc59d7b3060708869e461fbbaa675c4232614cca445c0", "projectedMaskGBuffer", 80, glass},
                {"5d2f8d7662b2e8cc851355cf6abc7abffdc7c27f403c1f5f9c44ce044f9b28bb",
                    "intactLayeredMask",
                    1152,
                    intact_layered_maps},
                {"8793d4f408d045c1a404f1ba671924971ce69d634afc421dac4bff3e2ffa72d2",
                    "matrixIntactLayered",
                    1136,
                    intact_layered_maps},
                {"199510d089dfaab038fc9c4c79827464b798b19685c5cf3701401e1cd87dd2d8",
                    "intactLayered",
                    1136,
                    intact_layered_maps},
                {"39bf1fcd7f19a56d6f913f5b74c3c6395ad475699280546b01395bf266bac949",
                    "intactUV4",
                    1232,
                    intact_uv4_maps},
                {"b01b78e81af0b1cf63e356951676702716af2052fb337ea5edf513cecc281689",
                    "emissiveUV4",
                    544,
                    emissive_uv4_maps},
                {"4e8d9c0a27574a9beb58a94cf52c56c00c3444e39d66b41e7397dd49d25727c5",
                    "matrixIntactUV4",
                    1232,
                    intact_uv4_maps},
                {"a61f7cd0110ba4c1e66603103747ab136df9bddb896e8070ed2e5a029f9e0950", "standardEyeGBuffer", 48, coating},
                {"3535d3f7ff7c461f036edd59dfbfc9ae5eacae0a0a28bf0fa88ca21686b2742e", "rigidEyeGBuffer", 48, eye_maps},
                {"891adcc7c7fc28a360033033a159d3fe69e25f26e5eb517aa4b27ae3d6ae0321", "eyeGBuffer", 48, eye_maps},
                {"88ac7ea8a438e4f150f0d3351456936f7d61a7952fa73e6fd3c3b400b4a931de", "facePartGBuffer", 48, cloth},
                {"3abdfdcc24edcb07f382827c1b5f47b6a9c99f2fe37796b3657cc54573de4de0",
                    "standardFaceGBuffer",
                    48,
                    standard_face_maps},
                {"1223dcc5b2c2c80eb2086c6bba1f2f545de1796ae9ca30aaf81fd048c09598ae", "faceGBuffer", 48, face_maps},
                {"990670226b3305635edd9282cc95080d4e2d010664aa5f8300fe48b1ff18f5ad", "windUV4Mask", 528, layered_uv4},
                // 2eb45724 与 c91f9016 的常量读取与染色分支一致，实例变换在 72 字节记录的 +4。
                {"2eb45724f97e4c31d4d3e20be0328c62bb3b2404c45e284e84d6fd69a6a8b195", "windUV4Tint", 528, layered_uv4},
                {"aebbda9d98012eac39c45a75b390eb620e013dc6df49e1136697009ef3fd62d7", "windUV4", 528, layered_uv4},
                {"9f4c67a4d2ae037de3cc5fe8e083f8701a690221910b43edba19f8ef61b41003", "skinLayered", 432, layered},
                {"f1cb5da3e62fa903500b5b088171b6b30de923b1df95d90066803e8ba4e30567", "skinLayeredMask", 432, layered},
                {"1fe36fdac96181afa6939bfbef8ed444ee774d7cc6064213c0c51658fbdc4006",
                    "skinLayeredGBuffer",
                    432,
                    layered},
                {"d0a790afa3b5eee17a1e6fbbf84fabb5e72be27464257cc0e2b61aea8b240aa6",
                    "skinCompactUV4",
                    512,
                    layered_uv4},
                {"6b1bc60342d651dd975843b8530dc4bfa847af5866c9b630b100a2bf26f5adc1", "skinUV4", 528, layered_uv4},
                {"cf7afe9d26d5f58fa0b74860b38170aedbdd214cb195751022f9ab2b5c3cecea", "matrixUV4Mask", 528, layered_uv4},
                {"ce64f3b76d1eba2daebde9d11ec698760906774779adf2ab2659ca19d6154746", "matrixUV4", 528, layered_uv4},
                {"10263fe8a6e41aa6bdc7f3d1ba4bd0d934e14b0df1644c2bed1bbeeb0a528016",
                    "rotorWeightedLayer",
                    640,
                    weighted_maps},
                {"78b8febedfdcbb4e29fe33633454ccd8e945be4875e43bbd20498889466c9ca6", "rotorCoverage", 64, two_textures},
                {"74320f3e0f04ba20a5118d092c695bf37aa34965a4769843c339829641a22cfe",
                    "compactBlendGBuffer",
                    48,
                    compact_blend_maps},
                {"322743ae07d84994ebb3186e8eac7b8b861e3c066d6b94c8d11b1d2892bc8efe",
                    "staticRotorUV4",
                    560,
                    layered_uv4},
                {"32ebc4e4c0d0ef0fd98f3a24708f797da2b1adf318a9f93b8f2c5b94df7f4003", "rotorUV4", 560, layered_uv4},
                {"8577ef727b222e9314d63f1059f6345f9965f1b83feda16015053158ba2fafe8",
                    "categoryOneUV4",
                    528,
                    layered_uv4},
                {"d790c19d17df935358c8be8bac7fe79b8568bccd024a56b9d400ed7c501959e3",
                    "categoryOneUV4Mask",
                    528,
                    layered_uv4},
                {"7a9611022cec5654e5354b8ba5c8f8aac8fdc7bf21a26cf1ee9315b2d2916363", "directUV4", 496, direct_uv4_maps},
                {"727f62ade0f88ae9e966182a87d49ded51d0c6b60eda1a3f451a04b1da47c401", "layeredUV4", 528, layered_uv4},
                {"c91f9016e051251881bc90bc0d5a3b3fc44137035731d39c5fa879ec2d871398",
                    "layeredUV4Mask",
                    528,
                    layered_uv4},
                {"d6137577c2bb01af618641b98474475a31025261292405d04a0fd5555289cbc7",
                    "layeredCategory1Mask",
                    432,
                    layered},
                {"a8fd928afb4b54b761f8457eb4527c9ccc122b662670a41a040bc15a5ac222be",
                    "skinEmissiveLayered",
                    448,
                    emissive_layered_maps},
                {"91e014a3f969ba6c7a1d575b05ce3ea9dfd4501fb57ccc1f4eb83c07cf23651b",
                    "emissiveLayered",
                    448,
                    emissive_layered_maps},
                {"10fc873dbcadbb7c369f63feac93dbed61baa758f12e947068132c3e1e0a5dc6", "windLayered", 432, layered},
                {"449ce29c0052ee5512fd764f2ad586ee40cdeeb769382b4f28049034392b0fe5",
                    "matrixEmissiveLayered",
                    448,
                    emissive_layered_maps},
                {"4893c6e0065689fd55d2e6bacf2f13d71aae76407e630af4685de7712091be27", "matrixLayered", 432, layered},
                {"9698b092cda68024a77db439bbffdab1efeec1e84d2b6f71e2adcd786e6d216e",
                    "matrixLayeredCategory1Mask",
                    432,
                    layered},
                {"78dac0f1dabc62cb5170ec7c38bf7d49aac41a460aa2b0cc33a04285508057d5", "matrixLayeredMask", 432, layered},
                {"7932fdf074f5e6cdcf12debb706e8f9c868e552e581e44e4dcf394bb85a23580", "layeredTintMask", 432, layered},
                {"e281bd04e7549eda521737af488a46a473366a4aba4f09eb8cffb10c205a4eed", "shadowScroll", 16, two_textures},
                {"198c982a558bb5449bc423f3433d03fd49a377ee2d8cfee2a40dcd5a4f822e63", "alphaShadow", 0, coverage},
                {"e22203d534e15fd3f9ce20763e8bebc8f2198dd9dccb6f81b716d46daf7c804b", "shadowCoverage", 0, coverage},
                {"5d6653a72350d645fd5d2ab23841dec3f14ac44da58f3e0e2dc95c1807523e91",
                    "scrollCoverage",
                    16,
                    two_textures},
                {"b8793385353b59da6431e7dd19e6e62eb7ef78979ff959cb3ddc10b10889d250", "alphaCoverage", 0, coverage},
                {"63edcd35469ed12e5235e4611e8d1fd5fcb1750898eec21c14416db52c849f79", "paintGBuffer", 80, paint},
                {"917eaa1901d0be4054907148d48c57dac6cdf6794b55b9f089324e8c7d488787", "poolDistortion", 0, two_textures},
                {"eeda54a0be51e1204423e8ab057d7360f12affb9e19abbbd4c62f21cb390eced", "poolPreForward", 0, cloth},
                {"1a0687d9679139e3becda2ef1a55c1024f9e2a550ecb5aaf53ddf95851f5ebb8", "radiantFlowForward", 32, cloth},
                {"5458d8a1863d682cc45de70d17e157da8889abae8c38a001f6183c8c9ddc3fd4", "channelFlowForward", 96, cloth},
                {"e9e31515203ab72abf9b4311ef9d73c2fda645996c25780727dcf5fede8d8e90",
                    "softFlowForward",
                    64,
                    two_textures},
                {"5650e4ba11f5337f90c2b4892e148adf5d5d1d25f674c653c9412699684b0bd1", "scrollMaskForward", 48, cloth},
                {"9a5ac351a206cdbab79be17f56146de6f507d469ac76593dd09f85335305cc4f", "poolForward", 32, two_textures},
                {"29db79d5b6040da351e9ded338c5c843688db2505c113d1de8dffefdf5881464", "rigidGlazedGBuffer", 80, cloth},
                {"52ec97ad985f4e25b9799c771cd9b4767cbe5171f92dbff7beff52299aac8475", "glazedGBuffer", 176, coating},
                {"35524dd213bb471df780d4b3ae08741f9602f10e6bb88aaf920d5512e936de8d", "timerGBuffer", 176, panel_maps},
                {"b221e2340cfef28753fc8cb7b8033c44fdde90295e8321b6ffc483dbec27bce5",
                    "compactDisplayGBuffer",
                    192,
                    cloth},
                {"77b1b25ce18bb7427bc2cdbef23f0050261691864a881961161680e043b77750", "displayGBuffer", 288, coating},
                {"883013a84a5b7f9d954fc123ca5fc443487f68b89e49947ee37513167b7a75cf", "coatingGBuffer", 80, coating},
                {"f37b827bf3152cb3a593ea058e2c95c20ae121f3e3da5d51b38be0aa4e382cfa", "maskCoverage", 0, coverage},
                {"19bb18cad250edcb1b302b8152fc6acc4a1158ea0db6511f217cf76cbb85f56f", "layeredCategory1", 432, layered},
                {"cf204c4db7288823e56cd85f665a4b39d46c2751566fb6e26a416a29253b81b9", "motionVectors", 0, {}},
                {"8dd0f6e8e1e8b47994698135894140870cf5922cd021316c4de3f7a67d3d5223", "depthCoverage", 16, coverage},
                {"593c53b759cceb142ac5a98cac07f84232d11003fe2e82a1e4f8a2368d0308fa", "clothGBuffer", 32, cloth},
                {"7b1ec9e5f0f9418e371379a9b66fd861fdcdff6ba5b8d0bcedfc03f7a8cdd6d7", "layeredGBuffer", 432, layered},
            };
            const auto program = std::ranges::find(programs, item.shader.stage_digests[1], &PixelProgram::digest);
            if (program == std::end(programs)) {
                return {};
            }
            const auto texture_count = program->texture_types.size();
            // 运动像素程序本身没有 cb1，径向变形和分组碎片的配对顶点程序另读 32 字节。
            const auto cb1_size = program->entry == "motionVectors" &&
                    (item.vertex_entry == "rotorMotion" || item.vertex_entry == "staticRotorMotion" ||
                        item.vertex_entry == "bladeMotion")
                ? 48u
                : item.vertex_entry == "grassShadow" && program->entry == "leafShadowCoverage" ? 16u
                : (item.vertex_entry == "gatedMotion" || item.vertex_entry == "groundStemMotion" ||
                      item.vertex_entry == "grassMotion" || item.vertex_entry == "swayLeafMotion") &&
                    program->entry == "motionVectors"
                ? 16u
                : (item.vertex_entry == "radialMotion" || item.vertex_entry == "clusterMotion") &&
                    program->entry == "motionVectors"
                ? 32u
                : program->cb1_size;
            bool constants = cb1_size == 0;
            std::uint32_t mask = 0;
            for (const auto &binding : item.material_bindings) {
                const auto &table = binding.table;
                if (table.space != 0) {
                    continue;
                }
                if (table.category == 2 && table.register_base == 1) {
                    if (constants || binding.constants.size() != cb1_size) {
                        return {};
                    }
                    constants = true;
                }
                if (table.category != 0) {
                    continue;
                }
                for (const auto &arg : binding.arguments) {
                    const auto slot = table.register_base + std::uint64_t{arg.destination};
                    if (slot < 32 || slot >= 32 + texture_count) {
                        continue;
                    }
                    const auto bit = 1u << (slot - 32);
                    if ((mask & bit) || arg.type != program->texture_types[slot - 32] || arg.value.empty() ||
                        !std::ranges::any_of(textures, [&](const BoundTexture &entry) {
                        return std::ranges::equal(entry.identity, arg.identity);
                    })) {
                        return {};
                    }
                    mask |= bit;
                }
            }
            // 例如人物排列在 t34、t35 留空，细节排列从 t33 开始。
            std::uint32_t expected = 0;
            for (std::size_t i = 0; i < texture_count; ++i) {
                if (program->texture_types[i]) {
                    expected |= 1u << i;
                }
            }
            if (!constants || mask != expected) {
                return {};
            }
            return program->entry;
        }

        /// @brief 将已核对的原生寄存器按原始位型交给图形程序，不对整数标志做浮点转换。
        std::vector<std::uint32_t> shader_words(View bytes) {
            std::vector<std::uint32_t> words;
            words.reserve(bytes.size() / 4);
            for (std::size_t offset = 0; offset < bytes.size(); offset += 4) {
                words.push_back(little<std::uint32_t>(bytes, offset));
            }
            return words;
        }

        struct SurfaceControl {
            std::string_view name;
            std::string_view identity;
            std::uint32_t offset;
            std::uint32_t components = 1;
            bool integer = false;
        };

        /// @brief 4c4837b1 与 9bcd9831 共用 t33、t36 的坐标倍率，分别位于 cb1+184、+192。
        constexpr SurfaceControl vehicle_glass_finish_scale{"finish_uv_scale", "03ead728229d962ac1b1a0140180fe95", 184};
        constexpr SurfaceControl vehicle_glass_grime_scale{"grime_uv_scale", "f122617f6cf6ad45c1b1a01401803887", 192};

        /// @brief 按 set0 身份、类型和偏移限定可编辑字段。跨深度阶段复用的参数须同时核验两份绑定。
        std::span<const SurfaceControl> surface_controls(const material::InstanceDesc &instance) {
            const auto &algorithm = instance.algorithm;
            if (algorithm == "bf.ground_stem") {
                static constexpr SurfaceControl controls[]{{"stem_tint", "0417b321e81cdabaf11af82501808335", 0, 3},
                    {"detail_weight", "5f6abae2a6b39a8dc1b1a01401807182", 44},
                    {"volume_weight", "7dc90ef4fa9d3927c1b1a0140180882b", 56},
                    {"volume_enabled", "406ff3bc9313ed234a4fc3a10180e151", 60, 1, true}};
                return controls;
            }
            if (algorithm == "bf.stem" || algorithm == "bf.volume_stem") {
                static constexpr SurfaceControl stem[]{{"stem_tint", "0417b321e81cdabaf11af82501808335", 0, 3},
                    {"detail_weight", "5f6abae2a6b39a8dc1b1a01401807182", 12},
                    {"volume_weight", "7dc90ef4fa9d3927c1b1a0140180882b", 40},
                    {"volume_enabled", "406ff3bc9313ed234a4fc3a10180e151", 44, 1, true}};
                return std::span{stem}.first(algorithm == "bf.stem" ? 2 : 4);
            }
            if (algorithm == "bf.billboard_leaf") {
                static constexpr SurfaceControl controls[]{{"leaf_tint_a", "92653b8b9eb7969af11af8250180b0f4", 0, 3},
                    {"leaf_tint_b", "10c4c8e853f8959af11af8250180b0f4", 16, 3},
                    {"volume_weight", "7dc90ef4fa9d3927c1b1a0140180882b", 52},
                    {"volume_enabled", "406ff3bc9313ed234a4fc3a10180e151", 56, 1, true}};
                return controls;
            }
            if (algorithm == "bf.ground_grass" || algorithm == "bf.leaf" || algorithm == "bf.sway_leaf" ||
                algorithm == "bf.sway_leaf_surface" || algorithm == "bf.volume_leaf") {
                static constexpr SurfaceControl leaf[]{{"leaf_tint_a", "92653b8b9eb7969af11af8250180b0f4", 0, 3},
                    {"leaf_tint_b", "10c4c8e853f8959af11af8250180b0f4", 16, 3},
                    {"volume_weight", "7dc90ef4fa9d3927c1b1a0140180882b", 64},
                    {"volume_enabled", "406ff3bc9313ed234a4fc3a10180e151", 68, 1, true}};
                return std::span{leaf}.first(algorithm == "bf.volume_leaf" ? 4 : 2);
            }
            static constexpr SurfaceControl glass[]{{"glass_color", "1b93316d76ba03c2f11af82501807500", 144, 3},
                {"grime_uv_scale", "f122617f6cf6ad45c1b1a01401803887", 236}};
            static constexpr SurfaceControl pane[]{{"glass_color", "092e2d056b1c48c3f11af8250180260c", 0, 3},
                {"opacity_scale", "a220fb80fb2e7934c1b1a0140180b60a", 64}};
            if (algorithm == "bf.pane_mask") {
                static constexpr SurfaceControl mask[]{{"overlay_color", "b907f0a4d3b24474f11af8250180b96b", 128, 3},
                    {"opacity_bias", "7324440d0f064c2ac1b1a0140180dc77", 152},
                    {"surface_scalar", "f9ef35e914b81ca0c1b1a01401802d75", 140}};
                return mask;
            }
            if (algorithm == "bf.pane_layer") {
                static constexpr SurfaceControl layer[]{{"overlay_color", "b907f0a4d3b24474f11af8250180b96b", 160, 3},
                    {"opacity_bias", "7324440d0f064c2ac1b1a0140180dc77", 184}};
                return layer;
            }
            if (algorithm == "bf.damage_layer" || algorithm == "bf.damage_layer_alpha") {
                static constexpr SurfaceControl damage[]{{"glass_color", "092e2d056b1c48c3f11af8250180260c", 32, 3},
                    {"opacity_scale", "a220fb80fb2e7934c1b1a0140180b60a", 156}};
                return damage;
            }
            if (algorithm == "bf.liquid_surface") {
                static constexpr SurfaceControl controls[]{
                    {"transmission_tint", "e9a045be7f00a235f11af8250180e6e8", 0, 3},
                    {"smoothness", "f9cfe489ff423cb2c1b1a01401803892", 12},
                    {"surface_color", "092e2d056b1c48c3f11af8250180260c", 16, 3},
                    {"normal_scale", "5139ea996fd10951c1b1a0140180a2e3", 28},
                    {"opacity_scale", "8879f00763432ca0c1b1a014018027b4", 80}};
                return controls;
            }
            if (algorithm == "bf.pane") {
                return pane;
            }
            if (algorithm == "bf.optical") {
                static constexpr SurfaceControl optics[]{
                    {"tint_a", "cb0c266ae09fe313f11af8250180aae6", 0, 3},
                    {"diameter_a", "31d037529be9d439c1b1a014018081fb", 12, 1},
                    {"tint_b", "d6a55af2b9567bc9f11af8250180c3ec", 16, 3},
                    {"diameter_b", "261f754da44239d9c1b1a0140180a548", 28, 1},
                    {"limit_a", "00962c0b914ff154f11af825018059fa", 32, 3},
                    {"limit_b", "b572aab53b596937f11af82501800349", 48, 3},
                    {"aperture_origin", "2ab896566bdd3309f11af825018033df", 64, 3},
                    {"offset_a", "47ce237ba20700a6f11af82501806060", 80, 3},
                    {"offset_b", "9cb9e728ad9ced2df11af8250180bd24", 96, 3},
                };
                return optics;
            }
            if (algorithm == "bf.opaque_visor") {
                static constexpr SurfaceControl controls[]{{"color_a", "067ca3364c607097f11af82501800b6e", 0, 3},
                    {"boundary_a", "5f3fcb6169aab32cc1b1a014018087e9", 12, 1},
                    {"color_b", "d174a5456ecdf4caf11af82501805b2a", 16, 3},
                    {"boundary_b", "baa5308e223fb02cc1b1a014018087e9", 28, 1},
                    {"grazing_color", "95e701ce69d51e5bf11af82501806389", 32, 3},
                    {"weight_b", "595f9e5e88937d22c1b1a0140180473a", 44, 1},
                    {"weight_a", "c1a9409de9507e22c1b1a0140180473a", 48, 1},
                    {"grime_uv_scale", "1080877ea219da93c1b1a014018076cc", 52, 1},
                    {"grime_strength", "f979228ad3671831c1b1a0140180bd40", 56, 1}};
                return controls;
            }
            if (algorithm == "bf.hair_simple" || algorithm == "bf.hair") {
                static constexpr SurfaceControl simple[]{{"base_tint", "6e1aae7c84d3c48ef11af8250180f09d", 0, 3},
                    {"tip_tint", "9e94bbdadb943e4ff11af8250180c017", 16, 3},
                    {"gloss", "3d7dd4489e3e8a31c1b1a0140180d6ea", 12},
                    {"primary_level", "0384f31c5a58139dc1b1a0140180cf0b", 28},
                    {"metal", "6d2c0f55fe96c466c1b1a0140180030c", 44}};
                static constexpr SurfaceControl extended[]{simple[0],
                    simple[1],
                    {"gloss", "3d7dd4489e3e8a31c1b1a0140180d6ea", 28},
                    {"primary_level", "0384f31c5a58139dc1b1a0140180cf0b", 44},
                    {"metal", "6d2c0f55fe96c466c1b1a0140180030c", 48},
                    {"anisotropy", "38c2682bea4f5987c1b1a01401803d0a", 12}};
                if (algorithm == "bf.hair_simple") {
                    return simple;
                }
                return extended;
            }
            if (algorithm == "bf.lashes" || algorithm == "bf.rigid_lashes") {
                static constexpr SurfaceControl controls[]{{"base_tint", "6e1aae7c84d3c48ef11af8250180f09d", 0, 3},
                    {"tip_tint", "9e94bbdadb943e4ff11af8250180c017", 16, 3},
                    {"gloss", "3d7dd4489e3e8a31c1b1a0140180d6ea", 28},
                    {"primary_level", "0384f31c5a58139dc1b1a0140180cf0b", 44},
                    {"metal", "6d2c0f55fe96c466c1b1a0140180030c", 48}};
                return controls;
            }
            if (algorithm == "bf.meniscus") {
                static constexpr SurfaceControl controls[]{{"film_tint", "912ed860f54febe7f11af82501805c8b", 0, 3},
                    {"film_gloss", "77d2987e54b351d2c1b1a014018018da", 12},
                    {"film_weight", "2e79cee13d8c2874c1b1a01401808338", 16}};
                return controls;
            }
            if (algorithm == "bf.scope_glass") {
                static constexpr SurfaceControl controls[]{
                    {"transmission_color", "b84186dd181b4ca1f11af82501807bd3", 16, 3},
                    {"mask_power", "63e2b614639b3cb5c1b1a0140180e083", 28, 1},
                    {"plane_offset", "32467e32d454c8a5f11af8250180ecd5", 32, 3},
                    {"plane_mix", "0015caf3a0e0e23ec1b1a014018092ed", 44, 1},
                    {"lens_center", "2ab896566bdd3309f11af825018033df", 48, 3},
                    {"lens_width", "ea60a9b3b6a90d2ec1b1a0140180f9ac", 60, 1},
                    {"mask_extent", "cd032358f31293434169ab390180c4a3", 64, 2},
                    {"outer_width", "bb110736896729a4c1b1a014018045ab", 72, 1},
                    {"edge_fade", "a90011aa21e9c03bc1b1a014018014ec", 76, 1},
                    {"edge_strength", "6c5f0faaa1548972c1b1a0140180a534", 80, 1},
                    {"rounded_mask", "514e842b160290144a4fc3a101804dac", 84, 1, true}};
                return controls;
            }
            if (algorithm == "bf.edge_reticle") {
                static constexpr SurfaceControl controls[]{{"mask_power", "63e2b614639b3cb5c1b1a0140180e083", 28, 1},
                    {"plane_offset", "32467e32d454c8a5f11af8250180ecd5", 16, 3},
                    {"plane_mix", "0015caf3a0e0e23ec1b1a014018092ed", 44, 1},
                    {"lens_center", "2ab896566bdd3309f11af825018033df", 32, 3},
                    {"lens_width", "ea60a9b3b6a90d2ec1b1a0140180f9ac", 56, 1},
                    {"mask_extent", "cd032358f31293434169ab390180c4a3", 48, 2},
                    {"outer_width", "bb110736896729a4c1b1a014018045ab", 60, 1},
                    {"edge_fade", "a90011aa21e9c03bc1b1a014018014ec", 64, 1},
                    {"edge_strength", "6c5f0faaa1548972c1b1a0140180a534", 68, 1},
                    {"rounded_mask", "514e842b160290144a4fc3a101804dac", 72, 1, true}};
                return controls;
            }
            if (algorithm == "bf.mapped_reticle") {
                static constexpr SurfaceControl controls[]{{"mask_power", "63e2b614639b3cb5c1b1a0140180e083", 28, 1},
                    {"plane_offset", "32467e32d454c8a5f11af8250180ecd5", 0, 3},
                    {"plane_mix", "0015caf3a0e0e23ec1b1a014018092ed", 12, 1},
                    {"lens_center", "2ab896566bdd3309f11af825018033df", 16, 3},
                    {"lens_width", "ea60a9b3b6a90d2ec1b1a0140180f9ac", 36, 1},
                    {"outer_width", "bb110736896729a4c1b1a014018045ab", 32, 1}};
                return controls;
            }
            if (algorithm == "bf.reticle") {
                static constexpr SurfaceControl controls[]{{"mask_power", "63e2b614639b3cb5c1b1a0140180e083", 44, 1},
                    {"plane_offset", "32467e32d454c8a5f11af8250180ecd5", 16, 3},
                    {"plane_mix", "0015caf3a0e0e23ec1b1a014018092ed", 28, 1},
                    {"lens_center", "2ab896566bdd3309f11af825018033df", 32, 3},
                    {"lens_width", "ea60a9b3b6a90d2ec1b1a0140180f9ac", 60, 1},
                    {"outer_width", "bb110736896729a4c1b1a014018045ab", 64, 1}};
                return controls;
            }
            if (algorithm == "bf.radial_glass") {
                static constexpr SurfaceControl controls[]{
                    {"transmission_color", "b84186dd181b4ca1f11af82501807bd3", 32, 3},
                    {"mask_power", "63e2b614639b3cb5c1b1a0140180e083", 60, 1},
                    {"plane_offset", "32467e32d454c8a5f11af8250180ecd5", 48, 3},
                    {"plane_mix", "0015caf3a0e0e23ec1b1a014018092ed", 44, 1},
                    {"lens_center", "2ab896566bdd3309f11af825018033df", 64, 3},
                    {"lens_width", "ea60a9b3b6a90d2ec1b1a0140180f9ac", 76, 1},
                    {"mask_extent", "cd032358f31293434169ab390180c4a3", 96, 2},
                    {"outer_width", "bb110736896729a4c1b1a014018045ab", 92, 1},
                    {"edge_fade", "a90011aa21e9c03bc1b1a014018014ec", 104, 1},
                    {"edge_strength", "6c5f0faaa1548972c1b1a0140180a534", 108, 1},
                    {"rounded_mask", "514e842b160290144a4fc3a101804dac", 112, 1, true}};
                return controls;
            }
            if (algorithm == "bf.masked_glass") {
                static constexpr SurfaceControl controls[]{
                    {"transmission_color", "e9a045be7f00a235f11af8250180e6e8", 0, 3},
                    {"base_opacity", "8879f00763432ca0c1b1a014018027b4", 12, 1},
                    {"mask_scale", "a25393345e97c4f24169ab3901800229", 16, 2},
                    {"uv_scale", "8480ea6275f4668a4169ab3901800051", 24, 2},
                    {"gloss", "f9cfe489ff423cb2c1b1a01401803892", 32, 1}};
                return controls;
            }
            if (algorithm == "bf.weapon_signal") {
                static constexpr SurfaceControl controls[]{{"low_color", "891aa4627f2179edf11af8250180d221", 0, 3},
                    {"illuminate", "cc5b0c34342e5c304a4fc3a101802af2", 12, 1, true},
                    {"mid_color", "497acbb2f17e52edf11af8250180d221", 16, 3},
                    {"vertex_intensity", "f674ec6dbb157ba44a4fc3a101803239", 28, 1, true},
                    {"high_color", "6066c711c6512e00f11af82501806b94", 32, 3}};
                return controls;
            }
            if (algorithm == "bf.marked_visor") {
                static constexpr SurfaceControl controls[]{{"region_ba", "e37fb70444c55e91a5e1f2de01809641", 0, 4},
                    {"region_rg", "592ffaf815d6005fa5e1f2de01803778", 16, 4},
                    {"marking_color", "b415720490520093f11af825018015a2", 32, 3},
                    {"boundary_a", "5f3fcb6169aab32cc1b1a014018087e9", 44, 1},
                    {"pattern_color", "ff1bc011eb5cdf35f11af8250180673b", 48, 3},
                    {"boundary_b", "baa5308e223fb02cc1b1a014018087e9", 60, 1},
                    {"color_a", "067ca3364c607097f11af82501800b6e", 64, 3},
                    {"weight_b", "595f9e5e88937d22c1b1a0140180473a", 76, 1},
                    {"color_b", "d174a5456ecdf4caf11af82501805b2a", 80, 3},
                    {"weight_a", "c1a9409de9507e22c1b1a0140180473a", 92, 1},
                    {"grazing_color", "95e701ce69d51e5bf11af82501806389", 96, 3},
                    {"transmission_mix", "c1d8f40f9e47dabdc1b1a0140180a76a", 108, 1},
                    {"transmission_color", "d0b2b873d793314cf11af8250180b233", 112, 3},
                    {"grime_uv_scale", "1080877ea219da93c1b1a014018076cc", 124, 1},
                    {"base_opacity", "4261e9f8a3604607c1b1a014018060f6", 128, 1},
                    {"grime_strength", "f979228ad3671831c1b1a0140180bd40", 132, 1},
                    {"pattern_enabled", "b8d9ac3a2efd18f34a4fc3a101802749", 136, 1, true},
                    {"rate_ba", "95c38d65b5bd75b3c1b1a0140180cc3a", 140, 1},
                    {"rate_rg", "9c99303831854e84c1b1a01401809928", 144, 1},
                    {"fade_start", "6dbb546aff3ea879c1b1a01401802a6e", 148, 1},
                    {"fade_end", "cb7b16d6cac17695c1b1a0140180f3da", 152, 1},
                    {"parallax", "fecdf16de6853a98c1b1a014018018e9", 156, 1},
                    {"shift_start", "4ef81270cccbc4f3c1b1a01401809a1e", 160, 1},
                    {"shift_end", "0299cf6b00299a4dc1b1a0140180c705", 164, 1}};
                return controls;
            }
            if (algorithm == "bf.visor") {
                static constexpr SurfaceControl controls[]{{"color_a", "067ca3364c607097f11af82501800b6e", 0, 3},
                    {"boundary_a", "5f3fcb6169aab32cc1b1a014018087e9", 12, 1},
                    {"color_b", "d174a5456ecdf4caf11af82501805b2a", 16, 3},
                    {"boundary_b", "baa5308e223fb02cc1b1a014018087e9", 28, 1},
                    {"grazing_color", "95e701ce69d51e5bf11af82501806389", 32, 3},
                    {"weight_b", "595f9e5e88937d22c1b1a0140180473a", 44, 1},
                    {"transmission_color", "d0b2b873d793314cf11af8250180b233", 48, 3},
                    {"weight_a", "c1a9409de9507e22c1b1a0140180473a", 60, 1},
                    {"transmission_mix", "c1d8f40f9e47dabdc1b1a0140180a76a", 64, 1},
                    {"grime_uv_scale", "1080877ea219da93c1b1a014018076cc", 68, 1},
                    {"base_opacity", "4261e9f8a3604607c1b1a014018060f6", 72, 1},
                    {"grime_strength", "f979228ad3671831c1b1a0140180bd40", 76, 1}};
                return controls;
            }
            if (algorithm == "bf.flight_gauges") {
                static constexpr SurfaceControl controls[]{
                    {"instrument_tint", "26b1b2351eaad36df11af82501801bf2", 0, 3}};
                return controls;
            }
            if (algorithm == "bf.canopy") {
                static constexpr SurfaceControl controls[]{{"grime_uv_scale", "f122617f6cf6ad45c1b1a01401803887", 44}};
                return controls;
            }
            if (algorithm == "bf.vehicle_glass") {
                static constexpr SurfaceControl vehicle_glass[]{
                    {"detail_uv_scale", "8480ea6275f4668a4169ab3901800051", 144, 2},
                    vehicle_glass_finish_scale,
                    vehicle_glass_grime_scale};
                return vehicle_glass;
            }
            if (algorithm == "bf.glass_layer_clear") {
                static constexpr SurfaceControl clear_glass[]{
                    {"glass_color", "1b93316d76ba03c2f11af82501807500", 176, 3},
                    {"grime_uv_scale", "f122617f6cf6ad45c1b1a01401803887", 316}};
                return clear_glass;
            }
            if (algorithm == "bf.glass_layer") {
                static constexpr SurfaceControl layered_glass[]{
                    {"glass_color", "1b93316d76ba03c2f11af82501807500", 176, 3},
                    {"grime_uv_scale", "f122617f6cf6ad45c1b1a01401803887", 328}};
                return layered_glass;
            }
            if (algorithm == "bf.clear_glass") {
                static constexpr SurfaceControl clear[]{{"glass_color", "1b93316d76ba03c2f11af82501807500", 144, 3},
                    {"grime_uv_scale", "f122617f6cf6ad45c1b1a01401803887", 224}};
                return clear;
            }
            if (algorithm == "bf.glass") {
                return glass;
            }
            static constexpr SurfaceControl character[]{{"detail_uv_scale", "26efb6152016c534c1b1a01401801a0f", 76}};
            if (algorithm == "bf.standard_eye") {
                static constexpr SurfaceControl controls[]{{"sclera_tint", "18e6bd380aefc23af11af8250180fef4", 0, 3},
                    {"cornea_gloss", "f9cfe489ff423cb2c1b1a01401803892", 12, 1},
                    {"sclera_exponent", "61e43a38ec608ec0c1b1a014018037c6", 16, 1},
                    {"iris_alpha_weight", "9acfe1ed941169d2c1b1a014018021f9", 20, 1},
                    {"parallax_scale", "935bda0517867342c1b1a0140180381a", 24, 1},
                    {"iris_response", "98cd9e406be39e34c1b1a01401806132", 28, 1},
                    {"sclera_response", "dc7353ade34455fbc1b1a01401809796", 32, 1},
                    {"pupil_size", "41d803436ffd4996c1b1a014018061b1", 36, 1}};
                return controls;
            }
            if (algorithm == "bf.eye" || algorithm == "bf.rigid_eye") {
                static constexpr SurfaceControl controls[]{{"sclera_tint", "18e6bd380aefc23af11af8250180fef4", 0, 3},
                    {"cornea_gloss", "f9cfe489ff423cb2c1b1a01401803892", 12, 1},
                    {"sclera_exponent", "61e43a38ec608ec0c1b1a014018037c6", 24, 1},
                    {"iris_alpha_weight", "9acfe1ed941169d2c1b1a014018021f9", 28, 1},
                    {"use_view_light", "3dcc17733a8296384a4fc3a10180120d", 32, 1, true},
                    {"light_offset", "4655bd25091b45b8c1b1a01401809a22", 36, 1},
                    {"iris_response", "98cd9e406be39e34c1b1a01401806132", 40, 1},
                    {"sclera_response", "dc7353ade34455fbc1b1a01401809796", 44, 1}};
                return controls;
            }
            if (algorithm == "bf.face_part" || algorithm == "bf.rigid_face_part") {
                static constexpr SurfaceControl controls[]{{"mask_tint", "78a927d3e6b0ee87f11af82501803819", 0, 3},
                    {"secondary_level", "b3b2c648c8f315e7c1b1a0140180ccbb", 12, 1},
                    {"base_tint", "f93dc90dc41399e4f11af8250180c841", 16, 3},
                    {"secondary_weight", "97b1c1b6be5b95d4c1b1a014018064bb", 28, 1},
                    {"secondary_gloss_bias", "e7770eedf19b7aa3c1b1a01401808090", 32, 1},
                    {"mask_tint_enabled", "9e113b830aa63c1b4a4fc3a10180690b", 36, 1, true}};
                return controls;
            }
            if (algorithm == "bf.standard_face" || algorithm == "bf.rigid_standard_face") {
                static constexpr SurfaceControl controls[]{{"secondary_level", "b3b2c648c8f315e7c1b1a0140180ccbb", 12},
                    {"primary_level", "0384f31c5a58139dc1b1a0140180cf0b", 28},
                    {"secondary_weight", "97b1c1b6be5b95d4c1b1a014018064bb", 16},
                    {"secondary_gloss_bias", "e7770eedf19b7aa3c1b1a01401808090", 36}};
                return controls;
            }
            if (algorithm == "bf.face" || algorithm == "bf.rigid_face") {
                static constexpr SurfaceControl controls[]{{"secondary_level", "b3b2c648c8f315e7c1b1a0140180ccbb", 24},
                    {"primary_level", "0384f31c5a58139dc1b1a0140180cf0b", 28},
                    {"secondary_weight", "97b1c1b6be5b95d4c1b1a014018064bb", 32},
                    {"secondary_gloss_bias", "e7770eedf19b7aa3c1b1a01401808090", 36}};
                return controls;
            }
            if (algorithm == "bf.patch") {
                // 深度区段共用的层索引、选择标志和缩放不在表面单独开放。
                static constexpr SurfaceControl controls[]{
                    {"layer_position_offset", "63ef559ac6c1da1ff11af825018047ba", 0, 3},
                    {"layer_anisotropy", "6b4911365922d9e6c1b1a0140180161d", 28},
                    {"layer_gloss", "7784c90c6ce80a91c1b1a0140180affd", 32},
                    {"layer_offset_enabled", "aec4c04bd66d8d324a4fc3a101805e88", 40, 1, true},
                    {"layers_enabled", "fbfa138d6ff5d4a44a4fc3a101804c5d", 44, 1, true}};
                return controls;
            }
            if (algorithm == "bf.response_character") {
                static constexpr SurfaceControl controls[]{
                    {"layer_position_offset", "63ef559ac6c1da1ff11af825018047ba", 0, 3},
                    {"response_override", "8e44007fac08dbf94a4fc3a1018065d6", 12, 1, true},
                    {"response_green", "65530d0cb3b1bcdcc1b1a01401801b59", 16, 1},
                    {"response_red", "a49849a4146af5c5c1b1a0140180ec6d", 20, 1},
                    {"tint_release", "59babfd57ff2956bc1b1a0140180ff94", 24, 1},
                    {"layer_offset_enabled", "aec4c04bd66d8d324a4fc3a101805e88", 28, 1, true},
                    {"layers_enabled", "fbfa138d6ff5d4a44a4fc3a101804c5d", 32, 1, true}};
                return controls;
            }
            if (algorithm == "bf.masked_character") {
                static constexpr SurfaceControl masked_character[]{
                    {"gradient_low", "ce04f1c8c72dc92df11af8250180f673", 0, 3},
                    {"noise_frequency", "d7e43e4bb95a1b1ec1b1a014018031ee", 12, 1},
                    {"gradient_mid", "b63b352565685d10f11af8250180f673", 16, 3},
                    {"noise_strength", "32849d3399a0da12c1b1a014018022bd", 28, 1},
                    {"gradient_high", "5606f2e6842693f0f11af8250180bdf2", 32, 3},
                    {"gradient_selector", "f231bea09860cc45321179340180e764", 44, 1, true},
                    {"layer_position_offset", "63ef559ac6c1da1ff11af825018047ba", 48, 3},
                    {"gradient_strength", "7d28c40c65e26543c1b1a0140180438d", 72, 1},
                    {"gradient_start", "e594f0223de7d020c1b1a0140180b102", 76, 1},
                    {"gradient_end", "781642b8114b8a6cc1b1a01401806670", 80, 1},
                    {"layer_offset_enabled", "aec4c04bd66d8d324a4fc3a101805e88", 84, 1, true},
                    {"layers_enabled", "fbfa138d6ff5d4a44a4fc3a101804c5d", 88, 1, true},

                    {"detail_uv_scale", "26efb6152016c534c1b1a01401801a0f", 96}};
                return masked_character;
            }
            if (algorithm == "bf.character" || algorithm == "bf.wind_character") {
                return character;
            }
            static constexpr SurfaceControl weapon[]{{"detail_uv_scale", "8480ea6275f4668a4169ab3901800051", 48, 2}};
            static constexpr SurfaceControl weapon_array[]{
                {"detail_uv_scale", "8480ea6275f4668a4169ab3901800051", 240, 2}};
            if (algorithm == "bf.blade") {
                static constexpr SurfaceControl controls[]{
                    {"detail_uv_scale", "8480ea6275f4668a4169ab3901800051", 260, 2}};
                return controls;
            }
            if (algorithm == "bf.vehicle_body") {
                static constexpr SurfaceControl controls[]{
                    {"detail_uv_scale", "8480ea6275f4668a4169ab3901800051", 292, 2}};
                return controls;
            }
            if (algorithm == "bf.weapon_array") {
                return weapon_array;
            }
            if (algorithm == "bf.weapon") {
                return weapon;
            }
            static constexpr SurfaceControl lens[]{{"mask_scale", "ce0e2efc50f0c0dcc1b1a014018072d3", 0}};
            if (algorithm == "bf.lens") {
                return lens;
            }
            if (algorithm == "bf.rgb_layers") {
                static constexpr SurfaceControl controls[]{{"tint_color", "0417b321e81cdabaf11af82501808335", 96, 3},
                    {"detail_color_weight", "d0e40d67c39712cac1b1a0140180bf55", 164},
                    {"detail_normal_weight", "3b7d10b759b65cc8c1b1a014018051b2", 176}};
                return controls;
            }
            if (algorithm == "bf.vehicle_tint") {
                static constexpr SurfaceControl controls[]{{"tint_color", "91306dd312d2fa12f11af825018005dd", 16, 3},
                    {"emission_scale", "443ce8cef8298cb8c1b1a01401807704", 52}};
                return controls;
            }
            if (algorithm == "bf.cable" || algorithm == "bf.wind_cable") {
                static constexpr SurfaceControl controls[]{{"tint_color", "092e2d056b1c48c3f11af8250180260c", 0, 3},
                    {"surface_scalar", "f9cfe489ff423cb2c1b1a01401803892", 12}};
                return controls;
            }
            if (algorithm == "bf.cluster") {
                static constexpr SurfaceControl controls[]{{"tint_color", "7515f633067c5fcdf11af8250180bead", 32, 3},
                    {"normal_scale", "a356cc22d32e3f2cc1b1a01401805f01", 44}};
                return controls;
            }
            if (algorithm == "bf.scaled_tint" || algorithm == "bf.shell" || algorithm == "bf.debris" ||
                algorithm == "bf.atlas_debris" || algorithm == "bf.debris_tint") {
                static constexpr SurfaceControl controls[]{{"tint_color", "7515f633067c5fcdf11af8250180bead", 16, 3},
                    {"normal_scale", "a356cc22d32e3f2cc1b1a01401805f01", 28}};
                return controls;
            }
            if (algorithm == "bf.offset_layer") {
                static constexpr SurfaceControl offset_layer[]{
                    {"base_color", "092e2d056b1c48c3f11af8250180260c", 160, 3},
                    {"uv_scale", "a25393345e97c4f24169ab3901800229", 184, 2},
                    {"texture_enabled", "5810bc0ae7f953094a4fc3a10180cd64", 192, 1, true},
                    {"layer_enabled", "406ff3bc9313ed234a4fc3a10180e151", 212, 1, true}};
                return offset_layer;
            }
            if (algorithm == "bf.matrix_tint_bands") {
                static constexpr SurfaceControl controls[]{{"tint_high", "203d63a21e640f00f11af82501803e53", 256, 3},
                    {"tint_middle", "bf0fda1025280c00f11af82501803e53", 272, 3},
                    {"tint_low", "17d2db4ed9c00d00f11af82501803e53", 288, 3},
                    {"tint_color", "0dddf51df5687210f11af82501806a68", 304, 3},
                    {"tint_bands_enabled", "6c4ef04a0ee203a54a4fc3a101808d41", 324, 1, true},
                    {"tint_by_selector", "c19d6930b22ab99b4a4fc3a10180d673", 328, 1, true}};
                return controls;
            }
            if (algorithm == "bf.tint_bands") {
                static constexpr SurfaceControl controls[]{{"tint_high", "203d63a21e640f00f11af82501803e53", 288, 3},
                    {"tint_middle", "bf0fda1025280c00f11af82501803e53", 304, 3},
                    {"tint_low", "17d2db4ed9c00d00f11af82501803e53", 320, 3},
                    {"tint_color", "0dddf51df5687210f11af82501806a68", 336, 3}};
                return controls;
            }
            if (algorithm == "bf.compact_tint" || algorithm == "bf.compact_ground_tint") {
                static constexpr SurfaceControl controls[]{{"tint_color", "9dd71a82623a4361f11af8250180ca9d", 0, 3},
                    {"tint_enabled", "5f48d9ea6c8d7fcf4a4fc3a10180c5d1", 32, 1, true}};
                return controls;
            }
            if (algorithm == "bf.tint_detail" || algorithm == "bf.ground_tint_detail") {
                static constexpr SurfaceControl controls[]{{"tint_color", "9dd71a82623a4361f11af8250180ca9d", 32, 3},
                    {"tint_enabled", "5f48d9ea6c8d7fcf4a4fc3a10180c5d1", 80, 1, true},
                    {"detail_weight", "5f6abae2a6b39a8dc1b1a01401807182", 60},
                    {"volume_normal_strength", "cb95e6b21899b7c6c1b1a0140180d0d8", 104},
                    {"volume_enabled", "406ff3bc9313ed234a4fc3a10180e151", 108, 1, true},
                    {"ground_color_weight", "844d0c4c4313ab66c1b1a0140180f618", 96}};
                return std::span(controls).first(
                    algorithm == "bf.ground_tint_detail" ? std::size(controls) : std::size(controls) - 1);
            }
            if (algorithm == "bf.mask_tint" || algorithm == "bf.ground_tint") {
                static constexpr SurfaceControl controls[]{{"tint_color", "9dd71a82623a4361f11af8250180ca9d", 32, 3},
                    {"tint_enabled", "5f48d9ea6c8d7fcf4a4fc3a10180c5d1", 64, 1, true}};
                return controls;
            }
            if (algorithm == "bf.fixed_packed_layer") {
                static constexpr SurfaceControl controls[]{{"layer_strength", "7dc90ef4fa9d3927c1b1a0140180882b", 60}};
                return controls;
            }
            if (algorithm == "bf.packed_layer") {
                static constexpr SurfaceControl controls[]{{"layer_strength", "7dc90ef4fa9d3927c1b1a0140180882b", 64}};
                return controls;
            }
            if (algorithm == "bf.tint_layer") {
                static constexpr SurfaceControl controls[]{{"tint_color", "0dddf51df5687210f11af82501806a68", 32, 3}};
                return controls;
            }
            static constexpr SurfaceControl tint[]{{"tint_color", "0dddf51df5687210f11af82501806a68", 0, 3}};
            if (algorithm == "bf.tint" || algorithm == "bf.atlas") {
                return tint;
            }
            if (algorithm == "bf.ground_decal") {
                static constexpr SurfaceControl decal[]{
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 0, 1, true}};
                return decal;
            }
            if (algorithm == "bf.normal_decal") {
                static constexpr SurfaceControl decal[]{{"overlay_opacity", "ee88d6615aa0ecf8c1b1a0140180c2e0", 60}};
                return decal;
            }
            if (algorithm == "bf.color_decal") {
                static constexpr SurfaceControl decal[]{{"overlay_opacity", "ee88d6615aa0ecf8c1b1a0140180c2e0", 76}};
                return decal;
            }
            if (algorithm == "bf.decal") {
                static constexpr SurfaceControl decal[]{{"overlay_opacity", "ee88d6615aa0ecf8c1b1a0140180c2e0", 108}};
                return decal;
            }
            if (algorithm == "bf.local_blend") {
                static constexpr SurfaceControl controls[]{
                    {"overlay_color", "2554f953669aa6f1f11af82501808d1b", 288, 3}};
                return controls;
            }
            if (algorithm == "bf.ground_blend_uv2") {
                static constexpr SurfaceControl controls[]{
                    {"ground_distance_up", "20680dbbde12e868c1b1a01401804bb2", 356},
                    {"ground_distance_side", "3815432083e0c447c1b1a01401808ee2", 360},
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 368, 1, true}};
                return controls;
            }
            if (algorithm == "bf.ground_blend") {
                static constexpr SurfaceControl controls[]{
                    {"ground_distance_up", "20680dbbde12e868c1b1a01401804bb2", 396},
                    {"ground_distance_side", "3815432083e0c447c1b1a01401808ee2", 400},
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 408, 1, true}};
                return controls;
            }
            if (algorithm == "bf.ground_base") {
                static constexpr SurfaceControl controls[]{
                    {"ground_distance_up", "20680dbbde12e868c1b1a01401804bb2", 4},
                    {"ground_distance_side", "3815432083e0c447c1b1a01401808ee2", 8},
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 16, 1, true}};
                return controls;
            }
            if (algorithm == "bf.ground_layer") {
                static constexpr SurfaceControl controls[]{
                    {"ground_distance_up", "20680dbbde12e868c1b1a01401804bb2", 36},
                    {"ground_distance_side", "3815432083e0c447c1b1a01401808ee2", 40},
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 48, 1, true}};
                return controls;
            }
            if (algorithm == "bf.ground_pair") {
                static constexpr SurfaceControl controls[]{
                    {"ground_distance_up", "20680dbbde12e868c1b1a01401804bb2", 52},
                    {"ground_distance_side", "3815432083e0c447c1b1a01401808ee2", 56},
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 64, 1, true}};
                return controls;
            }
            if (algorithm == "bf.ground_uv2" || algorithm == "bf.ground_colour_uv2") {
                static constexpr SurfaceControl color{"detail_color_weight", "3cd1b3be170a8dd7c1b1a01401800df2", 72};
                static constexpr SurfaceControl normal{"detail_normal_weight", "fc1fb331359e23b1c1b1a01401806405", 80};
                if (algorithm == "bf.ground_uv2") {
                    static constexpr SurfaceControl local[]{color,
                        normal,
                        {"ground_distance_up", "20680dbbde12e868c1b1a01401804bb2", 100},
                        {"ground_distance_side", "3815432083e0c447c1b1a01401808ee2", 104},
                        {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 112, 1, true}};
                    return local;
                }
                static constexpr SurfaceControl coloured[]{color,
                    normal,
                    {"terrain_color_weight", "61d24ca73849ea58c1b1a0140180a093", 112},
                    {"ground_distance_up", "20680dbbde12e868c1b1a01401804bb2", 136},
                    {"ground_distance_side", "3815432083e0c447c1b1a01401808ee2", 140},
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 148, 1, true}};
                return coloured;
            }
            if (algorithm == "bf.ground_colour_mask_uv2") {
                static constexpr SurfaceControl controls[]{
                    {"detail_color_weight", "3cd1b3be170a8dd7c1b1a01401800df2", 72},
                    {"detail_normal_weight", "fc1fb331359e23b1c1b1a01401806405", 80},
                    {"terrain_color_weight", "61d24ca73849ea58c1b1a0140180a093", 112},
                    {"mask_primary_uv", "1ebdf4d61eac3ff54a4fc3a101809044", 136, 1, true},
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 144, 1, true}};
                return controls;
            }
            if (algorithm == "bf.ground_masked_detail") {
                static constexpr SurfaceControl controls[]{
                    {"detail_color_weight", "3cd1b3be170a8dd7c1b1a01401800df2", 72},
                    {"detail_normal_weight", "fc1fb331359e23b1c1b1a01401806405", 80},
                    {"mask_primary_uv", "1ebdf4d61eac3ff54a4fc3a101809044", 100, 1, true},
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 108, 1, true}};
                return controls;
            }
            if (algorithm == "bf.ground_dual_uv2") {
                static constexpr SurfaceControl controls[]{
                    {"second_color_weight", "6bdff48318e6cfb3c1b1a0140180a39e", 68},
                    {"second_normal_weight", "72442e99ea0c0030c1b1a01401805f51", 72},
                    {"second_scalar_weight", "3ca321333691fb22c1b1a0140180457c", 76},
                    {"second_channel_weight", "9a758ea615c9e7b0c1b1a01401804ed8", 80},
                    {"first_color_weight", "ab3a3fccdd802acac1b1a01401805ae4", 84},
                    {"first_normal_weight", "84f60557b0116588c1b1a0140180ba32", 88},
                    {"first_scalar_weight", "be2c70af06b6fe52c1b1a0140180c925", 92},
                    {"first_channel_weight", "8149cb4f006fe2f3c1b1a0140180e8e0", 96},
                    {"terrain_color_weight", "61d24ca73849ea58c1b1a0140180a093", 140},
                    {"ground_distance_up", "20680dbbde12e868c1b1a01401804bb2", 164},
                    {"ground_distance_side", "3815432083e0c447c1b1a01401808ee2", 168},
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 176, 1, true}};
                return controls;
            }
            if (requires_ground_surface(algorithm) && algorithm != "bf.ground_dual_detail" &&
                algorithm != "bf.ground_dual_mask") {
                static constexpr SurfaceControl color{"detail_color_weight", "3cd1b3be170a8dd7c1b1a01401800df2", 104};
                static constexpr SurfaceControl normal{"detail_normal_weight", "fc1fb331359e23b1c1b1a01401806405", 112};
                static constexpr SurfaceControl terrain{
                    "terrain_color_weight", "61d24ca73849ea58c1b1a0140180a093", 144};
                static constexpr SurfaceControl mask[]{color,
                    normal,
                    terrain,
                    {"mask_primary_uv", "1ebdf4d61eac3ff54a4fc3a101809044", 168, 1, true},
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 176, 1, true}};
                static constexpr SurfaceControl distances[]{color,
                    normal,
                    terrain,
                    {"ground_distance_up", "20680dbbde12e868c1b1a01401804bb2", 168},
                    {"ground_distance_side", "3815432083e0c447c1b1a01401808ee2", 172},
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 180, 1, true}};
                if (algorithm == "bf.ground_local") {
                    static constexpr SurfaceControl local[]{color,
                        normal,
                        {"ground_distance_up", "20680dbbde12e868c1b1a01401804bb2", 132},
                        {"ground_distance_side", "3815432083e0c447c1b1a01401808ee2", 136},
                        {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 144, 1, true}};
                    return local;
                }
                if (algorithm == "bf.ground_local_mask") {
                    static constexpr SurfaceControl local_mask[]{color,
                        normal,
                        {"mask_primary_uv", "1ebdf4d61eac3ff54a4fc3a101809044", 132, 1, true},
                        {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 140, 1, true}};
                    return local_mask;
                }
                if (algorithm == "bf.ground_mask") {
                    return mask;
                }
                return distances;
            }
            if (algorithm == "bf.terrain_uv2") {
                static constexpr SurfaceControl controls[]{
                    {"detail_color_weight", "3cd1b3be170a8dd7c1b1a01401800df2", 72},
                    {"detail_normal_weight", "fc1fb331359e23b1c1b1a01401806405", 80},
                    {"terrain_color_weight", "61d24ca73849ea58c1b1a0140180a093", 112}};
                return controls;
            }
            if (algorithm == "bf.terrain_detail") {
                static constexpr SurfaceControl controls[]{
                    {"detail_color_weight", "3cd1b3be170a8dd7c1b1a01401800df2", 104},
                    {"detail_normal_weight", "fc1fb331359e23b1c1b1a01401806405", 112},
                    {"terrain_color_weight", "61d24ca73849ea58c1b1a0140180a093", 144}};
                return controls;
            }
            if (algorithm == "bf.compact_blend") {
                static constexpr SurfaceControl controls[]{{"detail_weight", "c9d5df4a5f2b3d88c1b1a014018051ae", 8},
                    {"modulation_weight", "407a73407a8383dac1b1a014018026c8", 28},
                    {"base_scale", "a801776d82b9c4b9c1b1a0140180b552", 36}};
                return controls;
            }
            if (algorithm == "bf.masked_blend") {
                static constexpr SurfaceControl controls[]{{"detail_weight", "c9d5df4a5f2b3d88c1b1a014018051ae", 100},
                    {"modulation_weight", "407a73407a8383dac1b1a014018026c8", 120},
                    {"base_scale", "a801776d82b9c4b9c1b1a0140180b552", 128}};
                return controls;
            }
            if (algorithm == "bf.dual_detail" || algorithm == "bf.ground_dual_detail" ||
                algorithm == "bf.ground_dual_mask") {
                static constexpr SurfaceControl controls[]{
                    {"second_color_weight", "6bdff48318e6cfb3c1b1a0140180a39e", 100},
                    {"second_normal_weight", "72442e99ea0c0030c1b1a01401805f51", 104},
                    {"second_scalar_weight", "3ca321333691fb22c1b1a0140180457c", 108},
                    {"second_channel_weight", "9a758ea615c9e7b0c1b1a01401804ed8", 112},
                    {"first_color_weight", "ab3a3fccdd802acac1b1a01401805ae4", 116},
                    {"first_normal_weight", "84f60557b0116588c1b1a0140180ba32", 120},
                    {"first_scalar_weight", "be2c70af06b6fe52c1b1a0140180c925", 124},
                    {"first_channel_weight", "8149cb4f006fe2f3c1b1a0140180e8e0", 128},
                    {"terrain_color_weight", "61d24ca73849ea58c1b1a0140180a093", 172},
                    {"ground_distance_up", "20680dbbde12e868c1b1a01401804bb2", 196},
                    {"ground_distance_side", "3815432083e0c447c1b1a01401808ee2", 200},
                    {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 208, 1, true}};
                if (algorithm == "bf.ground_dual_mask") {
                    static constexpr SurfaceControl mask[]{controls[0],
                        controls[1],
                        controls[2],
                        controls[3],
                        controls[4],
                        controls[5],
                        controls[6],
                        controls[7],
                        controls[8],
                        {"mask_primary_uv", "1ebdf4d61eac3ff54a4fc3a101809044", 196, 1, true},
                        {"use_ground_normal", "ca8d5170e72bd1d24a4fc3a101809e57", 204, 1, true}};
                    return mask;
                }
                return algorithm == "bf.dual_detail" ? std::span(controls).first(8)
                                                     : std::span<const SurfaceControl>(controls);
            }
            if (algorithm == "bf.radial_layer" || algorithm == "bf.detail_layer" || algorithm == "bf.local_detail") {
                static constexpr SurfaceControl controls[]{
                    {"detail_color_weight", "3cd1b3be170a8dd7c1b1a01401800df2", 104},
                    {"detail_normal_weight", "fc1fb331359e23b1c1b1a01401806405", 112}};
                return controls;
            }
            if (algorithm == "bf.detail" || algorithm == "bf.local_uv2" || algorithm == "bf.radial_detail") {
                static constexpr SurfaceControl detail[]{
                    {"detail_color_weight", "3cd1b3be170a8dd7c1b1a01401800df2", 72},
                    {"detail_normal_weight", "fc1fb331359e23b1c1b1a01401806405", 80}};
                return detail;
            }
            if (algorithm == "bf.selector_layer") {
                static constexpr SurfaceControl controls[]{{"mask_start", "198e6e6c097dc751c1b1a01401804798", 124},
                    {"overlay_scalar", "ddfb00d25d000b88c1b1a014018090fa", 140}};
                return controls;
            }
            if (algorithm == "bf.compact_array") {
                static constexpr SurfaceControl controls[]{{"overlay_opacity", "ee88d6615aa0ecf8c1b1a0140180c2e0", 304},
                    {"modulation_weight", "407a73407a8383dac1b1a014018026c8", 440},
                    {"array_threshold", "ca49b0610df32954c1b1a01401808cf5", 504}};
                return controls;
            }
            if (algorithm == "bf.array_projected") {
                static constexpr SurfaceControl controls[]{{"overlay_opacity", "ee88d6615aa0ecf8c1b1a0140180c2e0", 336},
                    {"modulation_weight", "407a73407a8383dac1b1a014018026c8", 472},
                    {"array_threshold", "ca49b0610df32954c1b1a01401808cf5", 596}};
                return controls;
            }
            if (algorithm == "bf.projected_layer") {
                static constexpr SurfaceControl controls[]{{"overlay_opacity", "ee88d6615aa0ecf8c1b1a0140180c2e0", 220},
                    {"modulation_weight", "407a73407a8383dac1b1a014018026c8", 324}};
                return controls;
            }
            if (algorithm == "bf.projected_palette") {
                static constexpr SurfaceControl controls[]{
                    {"projection_scale", "45245177013efc54c1b1a014018070f4", 1356},
                    {"use_instance_color", "4b356f725de5e9674a4fc3a101802017", 1352, 1, true}};
                return controls;
            }
            if (algorithm == "bf.radiant_flow") {
                static constexpr SurfaceControl controls[]{{"flow_scale", "2ce033bc136195ff4169ab390180d128", 0, 2},
                    {"cycle_rate", "75d19b6e029d37dcc1b1a01401801543", 8},
                    {"opacity_scale", "f6069700ee57d699c1b1a01401806c3b", 12},
                    {"radiance_scale", "836c6b40bc75f56cc1b1a01401803aa2", 16}};
                return controls;
            }
            if (algorithm == "bf.channel_flow") {
                static constexpr SurfaceControl controls[]{{"pattern_tint", "e690d907e89ee725f11af8250180c60d", 0, 3},
                    {"signal_power", "809096a69756c064c1b1a0140180b021", 12, 1},
                    {"radiance_scale", "f64b099e27617f80f11af825018021d0", 16, 3},
                    {"signal_channel", "0d97c9c29b1b36de1c3d4bbb0180a11b", 28, 1, true},
                    {"fade_v", "6ba884f2b37b0d9a4169ab390180c3c4", 32, 2},
                    {"fade_u", "90e6db47f4420c9a4169ab390180c3c4", 40, 2},
                    {"pattern_offset", "37eb871cf0b043784169ab3901803aee", 48, 2},
                    {"pattern_scale", "69d40fb0572642d24169ab3901805cd1", 56, 2},
                    {"flow_scale", "2ce033bc136195ff4169ab390180d128", 64, 2},
                    {"cycle_rate", "75d19b6e029d37dcc1b1a01401801543", 72, 1},
                    {"depth_gain", "1d3a706ada236a7bc1b1a01401803af6", 76, 1},
                    {"opacity_scale", "f6069700ee57d699c1b1a01401806c3b", 80, 1}};
                return controls;
            }
            if (algorithm == "bf.soft_flow") {
                static constexpr SurfaceControl controls[]{{"color_power", "5262a06b96d731a8f11af825018047e3", 0, 3},
                    {"depth_gain", "1d3a706ada236a7bc1b1a01401803af6", 12, 1},
                    {"radiance_scale", "f64b099e27617f80f11af825018021d0", 16, 3},
                    {"noise_rate", "7b2c391cfbcdc639c1b1a0140180d87c", 28, 1},
                    {"fade_u", "90e6db47f4420c9a4169ab390180c3c4", 32, 2},
                    {"fade_v", "6ba884f2b37b0d9a4169ab390180c3c4", 40, 2},
                    {"opacity_scale", "f6069700ee57d699c1b1a01401806c3b", 48, 1},
                    {"cycle_rate", "75d19b6e029d37dcc1b1a01401801543", 52, 1},
                    {"noise_gain", "1579992abccce6ddc1b1a0140180fb3d", 56, 1}};
                return controls;
            }
            if (algorithm == "bf.scroll_mask") {
                static constexpr SurfaceControl controls[]{{"scroll_rate", "89dec3c50ae55e424169ab390180e353", 0, 2},
                    {"signal_scale", "54bd7d93cd1810d94169ab390180d09e", 8, 2},
                    {"mask_warp", "6df63669f065861cc1b1a01401809f6c", 32, 1},
                    {"signal_warp", "e9b9e8d966408f51c1b1a014018086bb", 36, 1},
                    {"signal_power", "0eaf8d6bdfb5e632c1b1a0140180c293", 40, 1}};
                return controls;
            }
            if (algorithm == "bf.pool") {
                static constexpr SurfaceControl controls[]{{"alpha_limit", "0efdf7a2b6fe3d30c1b1a0140180c586", 12}};
                return controls;
            }
            if (algorithm == "bf.rigid_glazed") {
                static constexpr SurfaceControl controls[]{{"normal_scale", "5139ea996fd10951c1b1a0140180a2e3", 48},
                    {"mask_scale", "f34ebfcd487d6c93c1b1a0140180cd88", 68}};
                return controls;
            }
            if (algorithm == "bf.glazed") {
                static constexpr SurfaceControl controls[]{{"normal_scale", "5139ea996fd10951c1b1a0140180a2e3", 140},
                    {"mask_scale", "f34ebfcd487d6c93c1b1a0140180cd88", 160}};
                return controls;
            }
            if (algorithm == "bf.timer") {
                static constexpr SurfaceControl controls[]{{"grid_scale", "864f665c1287ebaec1b1a0140180b828", 96},
                    {"grid_intensity", "e9bb4476bf1f3b06c1b1a01401803a02", 100}};
                return controls;
            }
            if (algorithm == "bf.rotor_projected") {
                static constexpr SurfaceControl controls[]{
                    {"overlay_opacity", "ee88d6615aa0ecf8c1b1a0140180c2e0", 1024},
                    {"modulation_weight", "407a73407a8383dac1b1a014018026c8", 1136}};
                return controls;
            }
            if (algorithm == "bf.intact_projected_layer") {
                static constexpr SurfaceControl controls[]{{"overlay_opacity", "ee88d6615aa0ecf8c1b1a0140180c2e0", 976},
                    {"modulation_weight", "407a73407a8383dac1b1a014018026c8", 1100}};
                return controls;
            }
            if (algorithm == "bf.intact_projected") {
                static constexpr SurfaceControl intact[]{{"overlay_opacity", "ee88d6615aa0ecf8c1b1a0140180c2e0", 944},
                    {"modulation_weight", "407a73407a8383dac1b1a014018026c8", 1068}};
                return intact;
            }
            static constexpr SurfaceControl projected[]{{"overlay_opacity", "ee88d6615aa0ecf8c1b1a0140180c2e0", 188},
                {"modulation_weight", "407a73407a8383dac1b1a014018026c8", 292}};
            if (algorithm == "bf.projected") {
                return projected;
            }
            static constexpr SurfaceControl tint_mask[]{
                {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 380},
                {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 384}};
            static constexpr SurfaceControl layered[]{{"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 376},
                {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 380}};
            static constexpr SurfaceControl cloth[]{{"scalar_scale", "ee2a7b3df3774624c1b1a0140180d144", 8},
                {"ripple_strength", "ce28933cce977fc3c1b1a014018084ee", 12},
                {"phase_scale", "e37fbe38e05a5d6ec1b1a014018007ab", 16}};
            static constexpr SurfaceControl coating[]{{"normal_uv_scale", "2c593a24861c60ebc1b1a0140180049b", 60},
                {"mask_uv_scale", "02ab0ca3007fe28dc1b1a0140180d198", 64}};
            static constexpr SurfaceControl coating_array[]{
                {"detail_uv_scale", "7557ebe4e5f3a3134169ab390180c930", 116, 2},
                {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 128},
                {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 132},
                {"normal_uv_scale", "2c593a24861c60ebc1b1a0140180049b", 144},
                {"mask_uv_scale", "02ab0ca3007fe28dc1b1a0140180d198", 148}};
            if (algorithm == "bf.coating_array") {
                return coating_array;
            }
            static constexpr SurfaceControl panel[]{{"normal_uv_scale", "2c593a24861c60ebc1b1a0140180049b", 784},
                {"mask_uv_scale", "02ab0ca3007fe28dc1b1a0140180d198", 788}};
            if (algorithm == "bf.panel") {
                return panel;
            }
            // 63edcd35，+16/+20 经 t33.a 插值后写入 RT5 高八位，+32 单独控制 RT2.r。
            static constexpr SurfaceControl paint[]{{"paint_color", "91306dd312d2fa12f11af825018005dd", 0, 3},
                {"paint_smoothness", "da194d5bb7a244fcc1b1a01401803336", 16},
                {"tint_smoothness", "3e5df69499590897c1b1a01401800c39", 20},
                {"paint_normal_strength", "54dd5c8eb34e3fdac1b1a0140180b875", 24},
                {"paint_tint_uv2", "372f7dffede964064a4fc3a101805f4f", 28, 1, true},
                {"paint_layer_weight", "7d19b2c9486662cbc1b1a014018090cf", 32},
                {"paint_tint_disabled", "6258265fc444394c4a4fc3a10180bb9e", 36, 1, true},
                {"normal_uv_scale", "2c593a24861c60ebc1b1a0140180049b", 40},
                {"mask_uv_scale", "02ab0ca3007fe28dc1b1a0140180d198", 44},
                {"paint_normal_uv_scale", "fadbe13393824412c1b1a01401802832", 64}};
            if (algorithm == "bf.paint") {
                return paint;
            }
            if (algorithm == "bf.coating" || algorithm == "bf.masked_coating") {
                return coating;
            }
            if (algorithm == "bf.weighted_category_uv4") {
                static constexpr SurfaceControl controls[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 640},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 644},
                    {"array_threshold", "ca49b0610df32954c1b1a01401808cf5", 544}};
                return controls;
            }
            if (algorithm == "bf.weighted_uv4") {
                static constexpr SurfaceControl controls[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 636},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 640},
                    {"array_threshold", "ca49b0610df32954c1b1a01401808cf5", 536}};
                return controls;
            }
            if (algorithm == "bf.direct_fixture") {
                static constexpr SurfaceControl controls[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 612},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 616}};
                return controls;
            }
            if (algorithm == "bf.fixture_uv4" || algorithm == "bf.matrix_fixture_uv4") {
                static constexpr SurfaceControl controls[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 632},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 636}};
                return controls;
            }
            if (algorithm == "bf.height_layer") {
                static constexpr SurfaceControl controls[]{
                    {"layer_enabled", "406ff3bc9313ed234a4fc3a10180e151", 40, 1, true},
                    {"normal_scale", "cb95e6b21899b7c6c1b1a0140180d0d8", 36}};
                return controls;
            }
            if (algorithm == "bf.compact_display") {
                static constexpr SurfaceControl controls[]{{"atlas_rate", "7f65b99b05cff5e9c1b1a01401807d94", 80},
                    {"masked_rate", "8f675bc4a826f7e9c1b1a01401807d94", 84}};
                return controls;
            }
            if (algorithm == "bf.display") {
                static constexpr SurfaceControl controls[]{{"atlas_rate", "7f65b99b05cff5e9c1b1a01401807d94", 112},
                    {"masked_rate", "8f675bc4a826f7e9c1b1a01401807d94", 116}};
                return controls;
            }
            if (algorithm == "bf.fixture" || algorithm == "bf.matrix_fixture") {
                static constexpr SurfaceControl controls[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 540},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 544}};
                return controls;
            }
            // 017a4f90 在 +464 加入染色开关，分区混合参数移至 +504。
            if (algorithm == "bf.matrix_weighted_mask") {
                static constexpr SurfaceControl controls[]{{"tint_color", "0dddf51df5687210f11af82501806a68", 420, 3},
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 548},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 552},
                    {"array_threshold", "ca49b0610df32954c1b1a01401808cf5", 508},
                    {"region_vertex_weight", "d477721ef898816a4a4fc3a101809931", 512, 1, true},
                    {"tint_mask_enabled", "ab31582a443bba774a4fc3a10180f8a5", 464, 1, true}};
                return controls;
            }
            if (algorithm == "bf.matrix_weighted") {
                static constexpr SurfaceControl controls[]{{"tint_color", "0dddf51df5687210f11af82501806a68", 420, 3},
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 544},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 548},
                    {"array_threshold", "ca49b0610df32954c1b1a01401808cf5", 504},
                    {"region_vertex_weight", "d477721ef898816a4a4fc3a101809931", 508, 1, true}};
                return controls;
            }
            if (algorithm == "bf.weighted_layer") {
                static constexpr SurfaceControl weighted[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 544},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 548}};
                return weighted;
            }
            if (algorithm == "bf.weighted_category_one") {
                static constexpr SurfaceControl weighted[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 548},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 552}};
                return weighted;
            }
            if (algorithm == "bf.facade") {
                static constexpr SurfaceControl controls[]{{"window_response", "8d05995ba2ea7290c1b1a014018000d5", 0},
                    {"interior_scale", "5928fec0d12a4f94c1b1a0140180db0e", 20}};
                return controls;
            }
            if (algorithm == "bf.backdrop") {
                static constexpr SurfaceControl controls[]{
                    {"array_uv_scale", "a25393345e97c4f24169ab3901800229", 144, 2},
                    {"window_emission", "3a94e7c628f4631d4a4fc3a1018056bd", 176, 1, true},
                    {"array_mip_bias", "9d7279cbfdc40a90c1b1a01401803e3c", 192}};
                return controls;
            }
            if (algorithm == "bf.projected_mask_array") {
                static constexpr SurfaceControl controls[]{{"mask_color", "10c4c8e853f8959af11af8250180b0f4", 132, 3},
                    {"base_tint", "2a47af2feafe2a43f11af82501808a88", 148, 3},
                    {"array_tint", "33c0f149fb6ac83cf11af8250180ec64", 116, 3}};
                return controls;
            }
            if (algorithm == "bf.projected_mask") {
                static constexpr SurfaceControl controls[]{{"mask_color", "10c4c8e853f8959af11af8250180b0f4", 0, 3},
                    {"base_tint", "2a47af2feafe2a43f11af82501808a88", 16, 3}};
                return controls;
            }
            if (algorithm == "bf.intact_layered" || algorithm == "bf.matrix_intact_layered") {
                static constexpr SurfaceControl masked[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 1092},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 1096}};
                const auto entry = instance.params.find("layer_program");
                const auto *words =
                    entry == instance.params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&entry->second);
                if (!words || words->size() != 1) {
                    return {};
                }
                if (words->front() & 4u) {
                    return masked;
                }
                static constexpr SurfaceControl controls[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 1088},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 1092}};
                return controls;
            }
            if (algorithm == "bf.wind_intact_uv4" || algorithm == "bf.intact_uv4" ||
                algorithm == "bf.matrix_intact_uv4") {
                static constexpr SurfaceControl masked[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 1184},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 1188}};
                const auto entry = instance.params.find("layer_program");
                const auto *words =
                    entry == instance.params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&entry->second);
                if (!words || words->size() != 1) {
                    return {};
                }
                if (words->front() & 4u) {
                    return masked;
                }
                static constexpr SurfaceControl controls[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 1180},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 1184}};
                return controls;
            }
            if (algorithm == "bf.emissive_layered" || algorithm == "bf.matrix_emissive_layered" ||
                algorithm == "bf.skin_emissive_layered") {
                static constexpr SurfaceControl controls[]{
                    {"emission_primary_uv", "f365a3758100d8ae4a4fc3a101802a3a", 304, 1, true},
                    {"emission_color", "c24994cba82953caf11af8250180d4bc", 308, 3},
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 392},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 396}};
                return controls;
            }
            if (algorithm == "bf.emissive_uv4") {
                static constexpr SurfaceControl controls[]{
                    {"emission_primary_uv", "f365a3758100d8ae4a4fc3a101802a3a", 336, 1, true},
                    {"emission_color", "c24994cba82953caf11af8250180d4bc", 340, 3},
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 484},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 488}};
                return controls;
            }
            if (algorithm == "bf.rotor_weighted") {
                static constexpr SurfaceControl controls[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 584},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 588}};
                return controls;
            }
            if (algorithm == "bf.rotor_uv4") {
                static constexpr SurfaceControl controls[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 504},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 508}};
                return controls;
            }
            if (algorithm == "bf.skin_compact_uv4" || algorithm == "bf.skin_uv4") {
                // d0a790af 和 6b1bc603 的附加层字段相同，精简布局自法线倍率起提前一个字。
                const bool compact = algorithm == "bf.skin_compact_uv4";
                static constexpr SurfaceControl full[]{{"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 468},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 472},
                    {"surface_normal_scale", "cb95e6b21899b7c6c1b1a0140180d0d8", 380},
                    {"surface_layer_enabled", "406ff3bc9313ed234a4fc3a10180e151", 384, 1, true},
                    {"surface_layer_uv4", "f29d8c567bb015094a4fc3a10180bfc2", 388, 1, true}};
                static constexpr auto reduced = [] {
                    auto controls = std::to_array(full);
                    for (auto &control : controls) {
                        control.offset -= 4;
                    }
                    return controls;
                }();
                return compact ? std::span<const SurfaceControl>(reduced) : std::span<const SurfaceControl>(full);
            }
            if (algorithm == "bf.direct_uv4") {
                static constexpr SurfaceControl direct[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 436},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 440}};
                return direct;
            }
            if (algorithm == "bf.layered_uv4" || algorithm == "bf.rigid_scroll_uv4" || algorithm == "bf.matrix_uv4" ||
                algorithm == "bf.wind_uv4") {
                static constexpr SurfaceControl normal[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 468},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 472}};
                static constexpr SurfaceControl masked[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 472},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 476}};
                const auto it = instance.params.find("layer_program");
                const auto *words =
                    it == instance.params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&it->second);
                if (!words || words->size() != 1) {
                    return {};
                }
                if (words->front() & 4u) {
                    return masked;
                }
                return normal;
            }
            if (algorithm == "bf.skin_layered") {
                const auto entry = instance.params.find("layer_program");
                const auto *flags =
                    entry == instance.params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&entry->second);
                if (!flags || flags->size() != 1) {
                    return {};
                }
                if (flags->front() == 0u) {
                    return layered;
                }
                if (flags->front() == 4u) {
                    return tint_mask;
                }
                if (flags->front() != 8u) {
                    return {};
                }
                static constexpr SurfaceControl skin_layered[]{
                    {"detail_normal_scale", "22054f100fe716bdc1b1a014018016e1", 372},
                    {"detail_scalar_scale", "ae51f81092449fd2c1b1a0140180c9a7", 376}};
                return skin_layered;
            }
            if (algorithm == "bf.layered" || algorithm == "bf.wind_layered" || algorithm == "bf.matrix_layered") {
                const auto it = instance.params.find("layer_program");
                const auto *words =
                    it == instance.params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&it->second);
                if (words && words->size() == 1 && (words->front() & 4u)) {
                    return tint_mask;
                }
                return layered;
            }
            if (algorithm == "bf.cloth") {
                return cloth;
            }
            return {};
        }

        constexpr std::string_view vehicle_finish_field = "510f82c35e1ec71b4a4fc3a101808f27";
        constexpr std::string_view radial_field = "32223362c86d4e96c1b1a0140180012e";

        /// @brief 径向变形从 set2 的实例首字段取值。相机、运动和阴影均保留原始来源，供覆盖时复核。
        bool retain_radial_value(const ShaderSelection &item,
            material::InstanceDesc &instance,
            Bytes &payload,
            diagnostics::Failure &failure) {
            const auto &field = item.instance_fields.front();
            if (field.offset || field.value.size() != 4 || field.source != "depot" ||
                hex_bytes(field.identity) != radial_field) {
                return invalid_content(failure, "BF radial instance source does not match set2");
            }
            const auto value = std::bit_cast<float>(little<std::uint32_t>(field.value, 0));
            if (!std::isfinite(value)) {
                return invalid_content(failure, "BF radial instance value is not finite");
            }
            instance.params.emplace("radial_value", std::vector<float>{value});
            payload.append_range(field.identity);
            payload.append_range(field.value);
            return true;
        }

        constexpr std::string_view scope_switch = "38111d4c9a1658bb4a4fc3a1018011a6";
        constexpr std::string_view scope_zoom = "59e1c222a8497c0bc1b1a014010012dd";
        constexpr std::string_view scope_fovs = "7ecc5789d006d3ca4169ab390100d1ed";

        bool scope_projection(std::string_view algorithm) {
            return algorithm == "bf.reticle" || algorithm == "bf.edge_reticle" || algorithm == "bf.mapped_reticle" ||
                algorithm == "bf.radial_glass" || algorithm == "bf.scope_glass";
        }

        /// @brief 保留 set2 的原始宽度选择字和 set1 的动态绘制身份。独立网格不携带瞄具视图状态。
        bool retain_scope_projection(const ShaderSelection &surface,
            material::InstanceDesc &instance,
            Bytes &payload,
            diagnostics::Failure &failure) {
            const auto &fields = surface.instance_fields;
            if (fields.size() < 2) {
                return invalid_content(failure, "BF scope has no instance layout");
            }
            const auto &control = fields[fields.size() - 2];
            if (control.value.size() != 4 || hex_bytes(control.identity) != scope_switch) {
                return invalid_content(failure, "BF scope width selector does not match set2");
            }
            // eee9d666 使用 cb0[17].w、[18].xy，其余五个程序使用 [21].w、[22].xy。
            const bool compact = surface.pixel_entry == "radialForward";
            const auto index = compact ? 14u : 15u;
            const auto offset = compact ? 284u : 348u;
            for (const auto &binding : surface.shader.bindings) {
                if (binding.source || binding.category != 2 || binding.space || binding.register_base) {
                    continue;
                }
                if (binding.capacity != offset + 52 || binding.identities.size() != (index + 6) * 16 ||
                    binding.mappings.size() != (index + 6) * 8 ||
                    little<std::uint64_t>(binding.mappings, index * 8) != (0x000affff00000000ull | offset) ||
                    little<std::uint64_t>(binding.mappings, (index + 1) * 8) !=
                        (0x000affff00000000ull | (offset + 4)) ||
                    hex_bytes(binding.identities.subspan(index * 16, 16)) != scope_zoom ||
                    hex_bytes(binding.identities.subspan((index + 1) * 16, 16)) != scope_fovs) {
                    return invalid_content(failure, "BF scope LensZoom and FOVs do not match the selected draw layout");
                }
                payload.append_range(control.identity);
                payload.append_range(control.value);
                payload.append_range(binding.identities.subspan(index * 16, 32));
                instance.params.emplace("reticle_compensation", shader_words(control.value));
                instance.params.emplace("lens_zoom_fovs", std::vector<float>(3));
                return true;
            }
            return invalid_content(failure, "BF scope is missing its draw parameter table");
        }

        /// @brief 径向材质以实例身份和值开头。常量表保存表项数、原始身份与映射表，随后按表顺序保存原始值。
        bool retain_surface(const ShaderSelection &surface,
            material::InstanceDesc &instance,
            Bytes &payload,
            diagnostics::Failure &failure) {
            if (scope_projection(instance.algorithm) && !retain_scope_projection(surface, instance, payload, failure)) {
                return false;
            }
            if (instance.algorithm == "bf.selector_alpha") {
                // 该排列编辑的是 set2 实例输入。保存原始身份和各段来源值，不保存 GPU 地址。
                payload.assign(surface.vertex_entry == "skinSelector" ? 136 : 132, 0);
                std::ranges::copy(surface.instance_fields[1].identity, payload.begin());
                for (const auto &field : surface.instance_fields) {
                    if (field.source == "depot") {
                        std::ranges::copy(field.value, payload.begin() + 16 + field.offset);
                    }
                }
                return true;
            }
            if (instance.algorithm == "bf.vehicle_glass") {
                // 两种实例布局的前四项是同一组来源值，后续动态地址不参与材质覆盖。
                const auto &finish = surface.instance_fields[2];
                if (finish.offset != 16 || finish.value.size() != 4 ||
                    hex_bytes(finish.identity) != vehicle_finish_field) {
                    return invalid_content(failure, "BF glass finish does not match the native instance field");
                }
                payload.append_range(finish.identity);
                for (const auto &field : surface.instance_fields) {
                    if (field.source == "depot") {
                        payload.append_range(field.value);
                    }
                }
                instance.params.emplace("finish_enabled", shader_words(finish.value));
            }
            if ((instance.algorithm == "bf.radial_layer" || instance.algorithm == "bf.radial_detail") &&
                !retain_radial_value(surface, instance, payload, failure)) {
                return false;
            }
            for (const auto &binding : surface.material_bindings) {
                const auto &table = binding.table;
                if (table.category != 2 || table.space || table.register_base != 1) {
                    continue;
                }
                for (const auto &control : surface_controls(instance)) {
                    const auto arg =
                        std::ranges::find(binding.arguments, control.offset, &MaterialBinding::Argument::destination);
                    if (arg == binding.arguments.end() || arg->value.size() != control.components * 4 ||
                        hex_bytes(arg->identity) != control.identity) {
                        return unavailable_content(
                            failure, "BF surface control does not match its native parameter identity");
                    }
                    if (control.integer) {
                        instance.params.emplace(control.name, shader_words(arg->value));
                        continue;
                    }
                    std::vector<float> values;
                    for (std::size_t i = 0; i < control.components; ++i) {
                        const auto value = std::bit_cast<float>(little<std::uint32_t>(arg->value, i * 4));
                        if (!std::isfinite(value)) {
                            return invalid_content(failure, "BF surface control is not finite");
                        }
                        values.push_back(value);
                    }
                    instance.params.emplace(control.name, std::move(values));
                }
                const auto count =
                    std::bit_cast<std::array<std::uint8_t, 4>>(static_cast<std::uint32_t>(binding.arguments.size()));
                payload.append_range(count);
                payload.append_range(table.identities);
                payload.append_range(table.mappings);
                for (const auto &arg : binding.arguments) {
                    payload.append_range(arg.value);
                }
                return true;
            }
            return unavailable_content(failure, "BF surface has no retained constant binding");
        }

        const MaterialBinding *surface_constant_binding(const ShaderSelection &item) {
            for (const auto &binding : item.material_bindings) {
                if (binding.table.category == 2 && !binding.table.space && binding.table.register_base == 1) {
                    return &binding;
                }
            }
            return nullptr;
        }

        View surface_constants(const ShaderSelection &item) {
            const auto *binding = surface_constant_binding(item);
            return binding ? View(binding->constants) : View{};
        }

        /// @brief 两个阶段共用同一份重绑定的 cb1，原始值相同而身份不同的参数不能合并。
        bool vehicle_glass_scales(const ShaderSelection &stage) {
            const auto *binding = surface_constant_binding(stage);
            if (!binding) {
                return false;
            }
            for (const auto &control : {vehicle_glass_finish_scale, vehicle_glass_grime_scale}) {
                const auto arg =
                    std::ranges::find(binding->arguments, control.offset, &MaterialBinding::Argument::destination);
                if (arg == binding->arguments.end() || arg->type != 10 || arg->value.size() != 4 ||
                    hex_bytes(arg->identity) != control.identity) {
                    return false;
                }
            }
            return true;
        }

        /// @brief 省去已由场景绑定的变换地址与流表，以及已验证关闭的动态缩放开关。
        std::vector<std::uint32_t> lens_instance_words(const ShaderSelection &surface) {
            // 三种实例末尾均为变换地址、流表、视场角开关和准星阈值。只将阈值紧接在前部参数后。
            const auto end = surface.instance_fields.back().offset - 72u;
            std::vector<std::uint32_t> words(end == 32 ? 12 : 8);
            for (const auto &field : surface.instance_fields) {
                if (field.source == "depot" && field.offset != end + 68) {
                    std::ranges::copy(shader_words(field.value),
                        words.begin() + (field.offset == end + 72 ? end / 4 : field.offset / 4));
                }
            }
            return words;
        }

        /// @brief 按各自技术的资源表寻找实际图像索引，深度图与表面图只在来源相同时共享。
        std::optional<std::uint32_t> surface_image(
            const ShaderSelection &item, std::uint32_t slot, std::span<const BoundTexture> textures) {
            for (const auto &binding : item.material_bindings) {
                if (binding.table.category != 0 || binding.table.space) {
                    continue;
                }
                for (const auto &arg : binding.arguments) {
                    if (binding.table.register_base + std::uint64_t{arg.destination} != slot) {
                        continue;
                    }
                    for (const auto &texture : textures) {
                        if (std::ranges::equal(texture.identity, arg.identity)) {
                            return texture.image;
                        }
                    }
                }
            }
            return {};
        }

        /// @brief 核对本组图形入口实际使用的 K 字段和附件布局，不能只按入口名复用光栅状态。
        bool matches_raster(const ShaderSelection &item,
            std::uint8_t raster,
            std::string_view profile,
            std::uint8_t depth,
            std::uint64_t bias) {
            if (!item.shader.raster) {
                return false;
            }
            const auto &state = *item.shader.raster;
            const auto k = state.packed;
            const bool stencil = (depth & 4) != 0;
            if (hex_bytes(state.profiles) != profile || (little<std::uint64_t>(k, 0) & 0x00ffffffffffffffull) != bias ||
                (raster & 0xf3) != 0x10 || k[7] != raster || k[8] != depth || (k[15] & 0x60) || k[16] != 0xff ||
                (stencil && hex_bytes(k.subspan(9, 6)) != "08fe00320032")) {
                return false;
            }
            return !state.profiles[9] || hex_bytes(state.blend(0)) == "020001000f";
        }

        /// @brief 核对 spc_materialtype 的 14 行，供图集与按顶点选择的材质共用。
        View material_type_collection(const ShaderSelection &item) {
            const auto &collections = item.shader.collections;
            const auto found =
                std::ranges::find(collections, 0x497985c7a3180335ull, &ExpressionShader::Collection::key);
            if (found == collections.end() || found->table.space || found->table.register_base != 2 ||
                found->base.size() != 224) {
                return {};
            }
            return found->base;
        }

        /// @brief 仅当 OpaqueShadows 选择与相机深度相同的阶段、实际覆盖输入和已核验的独立光栅状态时复用绘制数据。
        bool paired_shadow(const ShaderSelection &depth,
            std::span<const ShaderSelection> selections,
            std::span<const BoundTexture> textures) {
            const auto shadow = std::ranges::find(selections, 0xff5aa8a0b550497full, &ShaderSelection::technique);
            const bool wind = depth.vertex_entry == "clothDepth";
            if (shadow == selections.end() || shadow->vertex_entry != depth.vertex_entry ||
                shadow->shader.stage_digests != depth.shader.stage_digests ||
                // 同一排列同时声明 37h、28h 两个深度格式，独立投影使用第一项 D16。
                !matches_raster(*shadow,
                    depth.shader.raster->packed[7],
                    "370000000000000000000100280000000000000000000100",
                    0x33,
                    0xfff6c0800000ull) ||
                !std::ranges::equal(shadow->shader.raster->samplers, depth.shader.raster->samplers)) {
                return false;
            }
            if (depth.pixel_entry == "skinVehicleCoverage") {
                if (!draw_projection(*shadow) ||
                    !std::ranges::equal(surface_constants(*shadow), surface_constants(depth)) ||
                    !std::ranges::equal(
                        depth.instance_fields, shadow->instance_fields, [](const auto &a, const auto &b) {
                    return a.offset == b.offset && a.width == b.width && a.source == b.source &&
                        std::ranges::equal(a.value, b.value);
                })) {
                    return false;
                }
                for (std::uint32_t slot = 32; slot <= 35; ++slot) {
                    if (surface_image(*shadow, slot, textures) != surface_image(depth, slot, textures)) {
                        return false;
                    }
                }
                return true;
            }
            if (depth.pixel_entry == "weaponDither") {
                return shadow->pixel_entry == depth.pixel_entry &&
                    std::ranges::equal(surface_constants(*shadow), surface_constants(depth));
            }
            if (depth.vertex_entry == "weaponMaskDepth" || depth.vertex_entry == "staticWeaponMaskDepth") {
                return shadow->pixel_entry == depth.pixel_entry &&
                    std::ranges::equal(shadow->instance_fields.front().value, depth.instance_fields.front().value) &&
                    std::ranges::equal(surface_constants(*shadow), surface_constants(depth)) &&
                    surface_image(*shadow, 32, textures) == surface_image(depth, 32, textures);
            }
            if (depth.vertex_entry == "armMaskDepth" || depth.vertex_entry == "armWindMaskDepth") {
                return shadow->pixel_entry == depth.pixel_entry &&
                    surface_image(*shadow, 32, textures) == surface_image(depth, 32, textures);
            }
            if (depth.vertex_entry == "rigidLashDepth" || depth.vertex_entry == "lashDepth" ||
                depth.vertex_entry == "cardDepth" || depth.vertex_entry == "cardEightDepth") {
                return shadow->pixel_entry == depth.pixel_entry &&
                    std::ranges::equal(surface_constants(*shadow), surface_constants(depth)) &&
                    surface_image(*shadow, 32, textures) == surface_image(depth, 32, textures);
            }
            if (depth.vertex_entry == "characterMaskDepth" || depth.vertex_entry == "patchDepth" ||
                depth.vertex_entry == "staticPatchDepth") {
                return shadow->pixel_entry == depth.pixel_entry &&
                    std::ranges::equal(surface_constants(*shadow), surface_constants(depth)) &&
                    surface_image(*shadow, 32, textures) == surface_image(depth, 32, textures) &&
                    surface_image(*shadow, 33, textures) == surface_image(depth, 33, textures);
            }
            if (depth.vertex_entry == "maskedCharacterDepth" || depth.vertex_entry == "characterSelectorDepth") {
                return shadow->pixel_entry == depth.pixel_entry &&
                    std::ranges::equal(surface_constants(*shadow), surface_constants(depth)) &&
                    surface_image(*shadow, 32, textures) == surface_image(depth, 32, textures) &&
                    surface_image(*shadow, 33, textures) == surface_image(depth, 33, textures) &&
                    surface_image(*shadow, 34, textures) == surface_image(depth, 34, textures);
            }
            if (depth.vertex_entry == "rotorDepth" || depth.vertex_entry == "staticRotorDepth") {
                return shadow->shader.stage_digests[1].empty() &&
                    std::ranges::equal(surface_constants(*shadow), surface_constants(depth));
            }
            if (depth.pixel_entry == "heightCoverage") {
                return shadow->pixel_entry == depth.pixel_entry &&
                    std::ranges::equal(shadow->instance_fields.front().value, depth.instance_fields.front().value) &&
                    std::ranges::equal(surface_constants(*shadow), surface_constants(depth));
            }
            if (depth.vertex_entry == "radialDepth") {
                return shadow->pixel_entry == depth.pixel_entry &&
                    std::ranges::equal(shadow->instance_fields.front().value, depth.instance_fields.front().value) &&
                    std::ranges::equal(surface_constants(*shadow), surface_constants(depth)) &&
                    surface_image(*shadow, 32, textures) == surface_image(depth, 32, textures);
            }
            if (depth.vertex_entry == "atlasDepth") {
                return shadow->pixel_entry == "atlasCoverage" &&
                    std::ranges::equal(material_type_collection(*shadow), material_type_collection(depth)) &&
                    std::ranges::equal(surface_constants(*shadow), surface_constants(depth)) &&
                    surface_image(*shadow, 32, textures) == surface_image(depth, 32, textures);
            }
            if (depth.vertex_entry == "windSingleMaskDepth" || depth.vertex_entry == "shiftedScrollDepth" ||
                depth.vertex_entry == "windPartMaskDepth" || depth.vertex_entry == "windLayerMaskDepth" ||
                depth.vertex_entry == "matrixWindLeafDepth" || depth.vertex_entry == "matrixLeafDepth" ||
                depth.vertex_entry == "staticLeafDepth" || depth.vertex_entry == "rigidScrollDepth" ||
                depth.vertex_entry == "tintMaskDepth" || depth.vertex_entry == "matrixMaskDepth" ||
                depth.vertex_entry == "staticMaskDepth" || depth.vertex_entry == "partMaskDepth" ||
                depth.vertex_entry == "staticScrollDepth" || depth.vertex_entry == "partScrollDepth" ||
                depth.vertex_entry == "matrixScrollDepth" || depth.vertex_entry == "rotorMaskDepth") {
                return shadow->pixel_entry == depth.pixel_entry &&
                    std::ranges::equal(surface_constants(*shadow), surface_constants(depth)) &&
                    surface_image(*shadow, 32, textures) == surface_image(depth, 32, textures) &&
                    ((depth.pixel_entry != "scrollCoverage" && depth.pixel_entry != "dualScrollCoverage" &&
                         depth.pixel_entry != "rotorCoverage") ||
                        surface_image(*shadow, 33, textures) == surface_image(depth, 33, textures));
            }
            if (!wind) {
                return shadow->material_bindings.empty();
            }
            return shadow->pixel_entry == "depthCoverage" &&
                std::ranges::equal(surface_constants(*shadow), surface_constants(depth)) &&
                surface_image(*shadow, 32, textures) == surface_image(depth, 32, textures);
        }

        /// @brief 以完整的 set2 来源重建 116 或 120 字节记录。动态地址、流表留给绘制阶段。
        bool selector_parameters(View source, std::span<const float> weights, material::InstanceDesc &result) {
            if ((source.size() != 116 && source.size() != 120) || weights.size() != 4 ||
                !std::ranges::all_of(weights, [](float value) {
                return std::isfinite(value);
            })) {
                return false;
            }
            auto words = shader_words(source);
            words.resize(32);
            for (std::size_t i = 0; i < 4; ++i) {
                words[1 + i] = std::bit_cast<std::uint32_t>(weights[i]);
            }
            result.params.insert_or_assign("instance_words", std::move(words));
            result.params.insert_or_assign("selector_weights", std::vector<float>(weights.begin(), weights.end()));
            return true;
        }

        // Steam 27309814，RVA 8f8e850 的 Transparent 与 93b7970 的 TransparentForeground 分别登记。
        // 普通透明的 483 个排列都声明四种目标格式。前景的 445 个排列只有前两种。
        constexpr std::uint64_t transparent_pre_technique = 0xce626aabcc399c02ull;
        constexpr std::uint64_t forward_opaque_technique = 0x034062c7b8ab49fbull;
        constexpr std::uint64_t transparent_technique = 0x0e0f76171ce3ac90ull;
        constexpr std::uint64_t transparent_foreground_technique = 0x7ecb5fed252a067aull;
        constexpr std::uint64_t transparent_depth_technique = 0x703f03b38eba23a3ull;
        constexpr std::string_view transparent_profiles =
            "140a00000000000000010100141a00000000000000010100141d00000000000000010100141800000000000000010100";

        /// @brief 单贴图透明特效的原始采样器。
        constexpr std::string_view effect_samplers = "c098f04100000000d002f041000000001202f04000000000d202f04100000000";

        constexpr std::uint64_t distortion_technique = 0x564449902d2a0d9bull;
        constexpr std::uint64_t distortion_d103_technique = 0xd1031e972fad3bf0ull;

        /// @brief 核对分层玻璃的两个偏移阶段。仅全分辨率阶段测试模板，两者均只读相机深度。
        bool layer_distortion_read_only(const ShaderSelection &item) {
            if (!item.shader.raster || item.vertex_entry != "staticGlassField" ||
                item.pixel_entry != "clearGlassDistortion") {
                return false;
            }
            const auto &state = *item.shader.raster;
            const auto packed = hex_bytes(state.packed.first(25));
            return state.depth_test && !state.depth_write && state.depth_compare == 6 &&
                hex_bytes(state.profiles) == transparent_profiles.substr(0, 48) &&
                ((item.technique == distortion_technique &&
                     packed == "000000000000001c3508fe0030003044ff000000030501050f") ||
                    (item.technique == distortion_d103_technique &&
                        packed == "000000000000001c31ffff0038003844ff000000030501050f"));
        }

        /// @brief 核对普通视图的透明区段。辅助整数目标与泪膜遮罩不属于相机预深度。
        bool transparent_camera_read_only(const ShaderSelection &surface, std::span<const ShaderSelection> selections) {
            const ShaderSelection *field = nullptr;
            const ShaderSelection *alternate = nullptr;
            for (const auto &item : selections) {
                if (surface.pixel_entry == "glassLayerClear" &&
                    (item.technique == distortion_technique || item.technique == distortion_d103_technique)) {
                    auto &selected = item.technique == distortion_technique ? field : alternate;
                    if (selected || !layer_distortion_read_only(item)) {
                        return false;
                    }
                    selected = &item;
                    continue;
                }
                if (item.technique == 0x463d736c881d78daull && surface.vertex_entry == "skinMeniscus" &&
                    item.vertex_entry == "meniscusBlurVertex" && item.pixel_entry == "meniscusBlur") {
                    continue;
                }
                if (!item.shader.raster) {
                    return false;
                }
                const auto &raster = *item.shader.raster;
                if (item.technique == 0x4c1b39b4b7f307c3ull &&
                    matches_raster(item, raster.packed[7], "143e00000000000000010100", 0x33, 0)) {
                    continue;
                }
                if ((item.technique != transparent_technique && item.technique != transparent_foreground_technique) ||
                    item.vertex_entry.empty() || item.vertex_entry != surface.vertex_entry ||
                    item.pixel_entry.empty() || item.pixel_entry != surface.pixel_entry || !raster.depth_test ||
                    raster.depth_write || raster.depth_compare != 6) {
                    return false;
                }
            }
            return surface.pixel_entry != "glassLayerClear" ||
                (field && alternate && field->shader.stage_digests == alternate->shader.stage_digests);
        }

        bool transparent_state(
            const ShaderSelection &surface, std::string_view samplers, bool two_sided, bool additive = false) {
            if (!surface.shader.raster) {
                return false;
            }
            const auto &state = *surface.shader.raster;
            const auto k = state.packed;
            return (k[7] & 0xf7) == (two_sided ? 0x10 : 0x14) &&
                (little<std::uint64_t>(k, 0) & 0x00ffffffffffffffull) == 0 &&
                hex_bytes(k.subspan(8, 17)) ==
                (additive ? "31ffff0038003844ff000000030101010f" : "31ffff0038003844ff000000030501050f") &&
                hex_bytes(state.profiles) == transparent_profiles && hex_bytes(state.samplers) == samplers;
        }

        std::optional<material::InstanceDesc> effect_instance(
            const ShaderSelection &surface, std::span<const BoundTexture> textures) {
            const bool streak = surface.pixel_entry == "streakForward";
            const bool radiant = surface.pixel_entry == "radiantFlowForward";
            const bool channel_flow = surface.pixel_entry == "channelFlowForward";
            const bool flow = channel_flow || surface.pixel_entry == "softFlowForward";
            const auto samplers = radiant
                ? "c098f04100000000d002f04100000000c298f04100000000d298f041000000001202f04000000000d202f04100000000db98f04100000000"
                : flow   ? "c098f04100000000d002f04100000000d298f041000000001202f04000000000d202f04100000000"
                : streak ? effect_samplers
                         : "d002f041000000001202f04000000000d202f04100000000";
            if (!transparent_state(surface, samplers, streak || flow || radiant, radiant)) {
                return {};
            }
            material::InstanceDesc result;
            result.algorithm = radiant ? "bf.radiant_flow"
                : channel_flow         ? "bf.channel_flow"
                : flow                 ? "bf.soft_flow"
                : streak               ? "bf.forward_streak"
                                       : "bf.forward_gate";
            for (std::uint32_t slot = 32; slot < (radiant || channel_flow ? 35u
                                                         : flow           ? 34u
                                                         : streak         ? 33u
                                                                          : 32u);
                ++slot) {
                const auto image = surface_image(surface, slot, textures);
                if (!image) {
                    return {};
                }
                result.textures.emplace(std::format("t{}", slot), material::TextureRef{*image});
            }
            if (radiant) {
                const auto &collections = surface.shader.collections;
                const auto effects =
                    std::ranges::find(collections, 0xfd81291dc4db2707ull, &ExpressionShader::Collection::key);
                if (effects == collections.end() || effects->table.space || effects->table.register_base != 2 ||
                    effects->base.size() != 64) {
                    return {};
                }
                result.params.emplace("collection_words", shader_words(effects->base));
                // t33 先按 s0 重复取蓝通道，再按 s6 白边取红绿通道。两个描述符引用同一张源图。
                result.textures.emplace("noise_border", result.textures.at("t33"));
            }
            result.state.two_sided = streak || flow || radiant;
            result.params.emplace("surface_words", shader_words(surface_constants(surface)));
            result.params.emplace("draw_flags",
                std::vector<std::uint32_t>{surface.shader.raster->packed[7] | (surface.mirrored ? 0x200u : 0u)});
            return result;
        }

        std::optional<material::InstanceDesc> selector_instance(
            const ShaderSelection &surface, std::span<const BoundTexture> textures) {
            const auto image = surface_image(surface, 32, textures);
            if (!image || !transparent_state(surface, effect_samplers, false)) {
                return {};
            }
            const auto k = surface.shader.raster->packed;
            material::InstanceDesc result;
            result.algorithm = "bf.selector_alpha";
            const bool skin = surface.vertex_entry == "skinSelector";
            const bool projected = draw_projection(surface);
            result.params.emplace("selector_layout",
                std::vector<std::uint32_t>{surface.vertex_entry == "matrixSelector" ? 4u
                        : surface.vertex_entry == "skinDrawSelector" || surface.vertex_entry == "skinCompactSelector"
                        ? 3u
                        : skin ? 1u
                        : surface.vertex_entry == "staticSelector" || surface.vertex_entry == "staticDrawSelector"
                        ? 2u
                        : 0u});
            result.textures.emplace("t32", material::TextureRef{*image});
            result.params.emplace("surface_words", shader_words(surface_constants(surface)));
            result.params.emplace("draw_flags",
                std::vector<std::uint32_t>{k[7] | (surface.mirrored ? 0x200u : 0u) |
                    (surface.float_position ? 0x1000u : 0u) | (projected ? 0x10000u : 0u)});
            Bytes data(skin ? 120 : 116);
            for (const auto &field : surface.instance_fields) {
                if (field.source == "depot") {
                    std::ranges::copy(field.value, data.begin() + field.offset);
                }
            }
            std::array<float, 4> weights;
            std::memcpy(weights.data(), data.data() + 4, sizeof(weights));
            if (!selector_parameters(data, weights, result)) {
                return {};
            }
            return result;
        }

        /// @brief 透明与全分辨率折射分别绑定 set0，实例尾字和两个跨技术常量必须同源。
        std::optional<material::InstanceDesc> water_screen_instance(
            const ShaderSelection &surface, std::span<const ShaderSelection> selections) {
            const auto warp = std::ranges::find(selections, distortion_technique, &ShaderSelection::technique);
            if (warp == selections.end() || warp->mirrored != surface.mirrored ||
                warp->vertex_entry != "waterDistortionVertex" ||
                warp->shader.stage_digests[1] != "8103da27a2a3da292b02af8fc1f0623effeff8325533889fc0153b4806fb5db0" ||
                little<std::uint64_t>(surface.shader.shared, 24) != 8092716525937362604ull ||
                little<std::uint64_t>(warp->shader.shared, 24) != 7242603606716923388ull ||
                !transparent_state(surface, "d002f041000000001202f04000000000d202f04100000000", false) ||
                !warp->shader.raster ||
                !std::ranges::equal(warp->instance_fields[1].value, surface.instance_fields[1].value)) {
                return {};
            }
            const auto &state = *warp->shader.raster;
            const auto k = state.packed;
            const auto tint = surface_constants(surface);
            const auto field = surface_constants(*warp);
            if (k[7] != surface.shader.raster->packed[7] || (little<std::uint64_t>(k, 0) & 0x00ffffffffffffffull) ||
                hex_bytes(k.subspan(8, 17)) != "3508fe0030003044ff000000030501050f" ||
                hex_bytes(state.profiles) != transparent_profiles.substr(0, 48) ||
                hex_bytes(state.samplers) != "1202f04000000000" || tint.size() != 32 || field.size() != 32 ||
                little<std::uint32_t>(tint, 12) != little<std::uint32_t>(field, 16) ||
                little<std::uint32_t>(tint, 16) != little<std::uint32_t>(field, 24)) {
                return {};
            }
            material::InstanceDesc result;
            result.algorithm = "bf.water_screen";
            result.params.emplace("surface_words", shader_words(tint));
            result.params.emplace("distortion_words", shader_words(field));
            result.params.emplace("screen_word", shader_words(surface.instance_fields[1].value));
            result.params.emplace("draw_flags", std::vector<std::uint32_t>{k[7] | (surface.mirrored ? 0x200u : 0u)});
            return result;
        }

        /// @brief TransparentDepthPre 使用独立的预深度和颜色排列。两者缺一时不能发布。
        std::optional<material::InstanceDesc> pool_pre_instance(const ShaderSelection &surface,
            std::span<const ShaderSelection> selections,
            std::span<const BoundTexture> textures) {
            const auto z = std::ranges::find(selections, 0xd2b343903ee8a68aull, &ShaderSelection::technique);
            if (!surface.shader.raster || z == selections.end() || z->vertex_entry != "staticDepth" ||
                !z->shader.stage_digests[1].empty() || !z->shader.raster || !z->shader.raster->samplers.empty() ||
                z->mirrored != surface.mirrored ||
                !matches_raster(
                    *z, surface.shader.raster->packed[7], "140000000000000000000100", 0x37, 0xfc18bf800000ull)) {
                return {};
            }
            const auto &state = *surface.shader.raster;
            const auto k = state.packed;
            if ((k[7] & 0xf7) != 0x14 || (little<std::uint64_t>(k, 0) & 0x00ffffffffffffffull) != 0 ||
                hex_bytes(k.subspan(8, 17)) != "31ffff0038003844ff000000030501050f" ||
                hex_bytes(state.profiles) != transparent_profiles.substr(0, 48) ||
                hex_bytes(state.samplers) !=
                    "c000f04100000000c098f04100000000d000f04100000000d002f0410000000012000040000000005200004100000000d200f041000000001202f04000000000d202f041000000005200005300000000") {
                return {};
            }
            material::InstanceDesc result;
            // 5644 完整分辨率。t32、t33 分别复用颜色阶段的法线与高度原图，不能按名字替换。
            const auto distortion = std::ranges::find(selections, distortion_technique, &ShaderSelection::technique);
            if (distortion == selections.end() || distortion->vertex_entry != "poolDistortionVertex" ||
                distortion->pixel_entry != "poolDistortion" || !distortion->shader.raster ||
                distortion->mirrored != surface.mirrored) {
                return {};
            }
            const auto &warp = *distortion->shader.raster;
            if (little<std::uint64_t>(warp.packed, 0) != little<std::uint64_t>(k, 0) ||
                hex_bytes(warp.packed.subspan(8, 17)) != "3508fe0030003044ff000000030501050f" ||
                hex_bytes(warp.profiles) != transparent_profiles.substr(0, 48) ||
                hex_bytes(warp.samplers) != "c098f04100000000" ||
                surface_image(*distortion, 32, textures) != surface_image(surface, 33, textures) ||
                surface_image(*distortion, 33, textures) != surface_image(surface, 34, textures)) {
                return {};
            }
            result.algorithm = "bf.pool_pre";
            result.state.depth_stencil = material::DepthStencilState{true, false, material::Compare::greater_equal, {}};
            result.params.emplace("draw_flags", std::vector<std::uint32_t>{k[7] | (surface.mirrored ? 0x200u : 0u)});
            for (std::uint32_t slot = 32; slot <= 34; ++slot) {
                const auto image = surface_image(surface, slot, textures);
                if (!image) {
                    return {};
                }
                result.textures.emplace(std::format("t{}", slot), material::TextureRef{*image});
            }
            return result;
        }

        /// @brief 核对普通透明或 TransparentDepth 的双源与预乘排列，排除前景通道。
        std::optional<material::InstanceDesc> glass_instance(const ShaderSelection &surface,
            std::span<const BoundTexture> textures,
            std::span<const ShaderSelection> selections) {
            if (!surface.shader.raster) {
                return {};
            }
            const auto &state = *surface.shader.raster;
            const auto k = state.packed;
            if (surface.pixel_entry == "liquidForward") {
                const auto words = surface_constants(surface);
                if ((k[7] & 0xf7) != 0x14 || (little<std::uint64_t>(k, 0) & 0x00ffffffffffffffull) ||
                    hex_bytes(k.subspan(8, 17)) != "31ffff0038003844ff000000030d01050f" ||
                    hex_bytes(state.profiles) != transparent_profiles ||
                    hex_bytes(state.samplers) !=
                        "0000f04000000000c000f04100000000c098f04100000000d000f04100000000d002f041000000005200004100000000d200f041000000001202f04000000000d202f041000000005200005300000000" ||
                    little<std::uint64_t>(surface.shader.shared, 24) != 5524917902232438581ull || words.size() != 96 ||
                    (little<std::uint32_t>(words, 56) &&
                        !(std::bit_cast<float>(little<std::uint32_t>(words, 76)) > 0))) {
                    return {};
                }
                material::InstanceDesc result;
                result.algorithm = "bf.liquid_surface";
                result.params.emplace("surface_words", shader_words(words));
                result.params.emplace(
                    "draw_flags", std::vector<std::uint32_t>{k[7] | (surface.mirrored ? 0x200u : 0u)});
                for (auto slot : {32u, 33u}) {
                    const auto image = surface_image(surface, slot, textures);
                    if (!image) {
                        return {};
                    }
                    result.textures.emplace(std::format("t{}", slot), material::TextureRef{*image});
                }
                return result;
            }
            if (surface.pixel_entry == "scrollMaskForward") {
                if (!transparent_state(surface,
                        "c000f04100000000c098f04100000000d000f04100000000d098f04100000000d002f041000000005200004100000000d200f041000000001202f04000000000d202f041000000005200005300000000",
                        false)) {
                    return {};
                }
                material::InstanceDesc result;
                result.algorithm = "bf.scroll_mask";
                result.params.emplace("surface_words", shader_words(surface_constants(surface)));
                result.params.emplace(
                    "draw_flags", std::vector<std::uint32_t>{k[7] | (surface.mirrored ? 0x200u : 0u)});
                for (std::uint32_t slot = 32; slot <= 34; ++slot) {
                    const auto image = surface_image(surface, slot, textures);
                    if (!image) {
                        return {};
                    }
                    result.textures.emplace(std::format("t{}", slot), material::TextureRef{*image});
                }
                return result;
            }
            if (surface.pixel_entry == "meniscusForward") {
                const auto image = surface_image(surface, 32, textures);
                if (!image || (k[7] & 0xf7) != 0x14 || (little<std::uint64_t>(k, 0) & 0x00ffffffffffffffull) != 0 ||
                    hex_bytes(k.subspan(8, 17)) != "31ffff0038003844ff000000030101010f" ||
                    hex_bytes(state.profiles) != transparent_profiles ||
                    hex_bytes(state.samplers) !=
                        "c000f04100000000c098f04100000000d000f0410000000012000040000000005200004100000000d202f041000000005200005300000000") {
                    return {};
                }
                material::InstanceDesc result;
                const auto blur = std::ranges::find(selections, 0x463d736c881d78daull, &ShaderSelection::technique);
                if (blur == selections.end() || blur->vertex_entry != "meniscusBlurVertex" ||
                    blur->pixel_entry != "meniscusBlur" || blur->mirrored != surface.mirrored ||
                    !matches_raster(*blur, k[7], "142200000000000000010100", 0x31, 0) ||
                    hex_bytes(blur->shader.raster->samplers) != "c098f04100000000" ||
                    surface_image(*blur, 32, textures) != image) {
                    return {};
                }
                result.algorithm = "bf.meniscus";
                result.params.emplace("blur_word", shader_words(blur->instance_fields.front().value));
                result.params.emplace("surface_words", shader_words(surface_constants(surface)));
                result.params.emplace("response_word", shader_words(surface.instance_fields.front().value));
                result.params.emplace(
                    "draw_flags", std::vector<std::uint32_t>{k[7] | 0x1000u | (surface.mirrored ? 0x200u : 0u)});
                result.textures.emplace("t32", material::TextureRef{*image});
                return result;
            }
            const bool masked_glass = surface.pixel_entry == "maskedGlassForward";
            if (masked_glass &&
                draw_projection(surface) !=
                    (surface.shader.stage_digests[1] ==
                        "db2036ca858ab100e182e35a979400239f93fe7f625d8a820335683c6c4d7b16")) {
                return {};
            }
            const bool static_radial = surface.pixel_entry == "staticRadialForward";
            const bool radial = static_radial || surface.pixel_entry == "radialForward";
            const bool scope = radial || surface.pixel_entry == "scopeForward";
            const bool marked = surface.pixel_entry == "markedVisorForward";
            const bool visor = scope || marked || masked_glass || surface.pixel_entry == "visorForward";
            const bool canopy = surface.pixel_entry == "canopyForward";
            const bool pool = surface.pixel_entry == "poolForward";
            const bool damage_alpha = surface.pixel_entry == "damageLayerAlpha";
            const bool damage_flip = damage_alpha || surface.pixel_entry == "damageLayerTwoSided";
            const bool damage_layer = damage_flip || surface.pixel_entry == "damageLayerForward";
            const bool pane = surface.pixel_entry == "paneForward";
            const bool pane_mask = surface.pixel_entry == "paneMaskForward" || surface.pixel_entry == "paneMaskSingle";
            const bool pane_layer =
                pane_mask || surface.pixel_entry == "paneLayerForward" || surface.pixel_entry == "paneLayerSingle";
            const bool clear_glass = surface.pixel_entry == "clearGlass" || surface.pixel_entry == "clearGlassTwoSided";
            const bool vehicle_glass = surface.pixel_entry == "vehicleGlassForward";
            const bool compact_field = surface.vertex_entry != "skinVehicleGlass";
            const bool layer_clear = surface.pixel_entry == "glassLayerClear";
            if (clear_glass || vehicle_glass || layer_clear) {
                const auto field = std::ranges::find(selections, distortion_technique, &ShaderSelection::technique);
                if (field == selections.end() || !field->shader.raster || field->mirrored != surface.mirrored) {
                    return {};
                }
                const auto &warp = *field->shader.raster;
                const auto words = surface_constants(surface);
                const auto other = surface_constants(*field);
                if (little<std::uint64_t>(warp.packed, 0) != little<std::uint64_t>(k, 0) ||
                    hex_bytes(warp.packed.subspan(8, 17)) != "3508fe0030003044ff000000030501050f" ||
                    hex_bytes(warp.profiles) != transparent_profiles.substr(0, 48) ||
                    hex_bytes(warp.samplers) != "c098f04100000000") {
                    return {};
                }
                if (layer_clear) {
                    // 6e514556 与 6bcfa68e 在实例 +40、+44 读取相同的两组 Half2。
                    // fb8c4b52 的 t34、t35 对应分层前向的 t37、t38，cb1 标量相差 100 字节。
                    if (surface.vertex_entry != "staticGlassLayer" || !layer_distortion_read_only(*field) ||
                        words.size() != 320 || other.size() != 224 ||
                        surface_image(*field, 34, textures) != surface_image(surface, 37, textures) ||
                        surface_image(*field, 35, textures) != surface_image(surface, 38, textures)) {
                        return {};
                    }
                    const auto &color_args = surface_constant_binding(surface)->arguments;
                    const auto &field_args = surface_constant_binding(*field)->arguments;
                    for (const auto offset : {176u, 208u, 216u}) {
                        const auto color_arg =
                            std::ranges::find(color_args, offset + 100, &MaterialBinding::Argument::destination);
                        const auto field_arg =
                            std::ranges::find(field_args, offset, &MaterialBinding::Argument::destination);
                        if (color_arg == color_args.end() || field_arg == field_args.end() || color_arg->type != 10 ||
                            field_arg->type != 10 || color_arg->value.size() != 4 || field_arg->value.size() != 4 ||
                            !std::ranges::equal(color_arg->identity, field_arg->identity) ||
                            little<std::uint32_t>(words, offset + 100) != little<std::uint32_t>(other, offset)) {
                            return {};
                        }
                    }
                } else if (vehicle_glass) {
                    // dc39116f 的 cb0 在矩阵前增加一行投影缩放，首实例和选择位相应顺移。
                    const bool projected = draw_projection(surface);
                    const auto expected_vertex = surface.vertex_entry == "matrixVehicleGlass" ? "matrixVehicleField"
                        : surface.vertex_entry == "staticVehicleGlass"                        ? "staticVehicleField"
                        : surface.vertex_entry == "rigidVehicleGlass"                         ? "rigidVehicleField"
                        : compact_field                                                       ? "compactGlassField"
                                                                                              : "vehicleGlassField";
                    if (field->vertex_entry != expected_vertex || surface.instance_fields.size() < 3 ||
                        field->instance_fields.size() < 3 || field->float_position != surface.float_position ||
                        field->pixel_entry != "vehicleGlassDistortion" ||
                        field->shader.stage_digests[1] !=
                            (projected              ? projected_glass_ps
                                    : compact_field ? compact_glass_ps
                                                    : dual_glass_ps) ||
                        little<std::uint64_t>(field->shader.shared, 32) !=
                            (projected ? 4088246511484088119ull : 873635316803841787ull) ||
                        little<std::uint64_t>(field->shader.shared, 24) != 3128390011224434732ull ||
                        little<std::uint64_t>(surface.shader.shared, 24) != 13347339649971167564ull ||
                        words.size() != 208 || other.size() != 208 || !vehicle_glass_scales(surface) ||
                        !vehicle_glass_scales(*field) ||
                        little<std::uint32_t>(words, 184) != little<std::uint32_t>(other, 184) ||
                        little<std::uint32_t>(words, 192) != little<std::uint32_t>(other, 192) ||
                        !std::ranges::equal(field->instance_fields[2].identity, surface.instance_fields[2].identity) ||
                        !std::ranges::equal(field->instance_fields[2].value, surface.instance_fields[2].value)) {
                        return {};
                    }
                    for (auto slot : {33u, 36u, 37u}) {
                        if (surface_image(*field, slot, textures) != surface_image(surface, slot, textures)) {
                            return {};
                        }
                    }
                } else {
                    // fb8c4b52 的常量区比前向表面少两个字。
                    if (field->vertex_entry !=
                            (surface.vertex_entry == "skinClearGlass"       ? "skinClearGlassField"
                                    : surface.vertex_entry == "staticGlass" ? "staticGlassField"
                                                                            : "rigidGlassField") ||
                        field->pixel_entry != "clearGlassDistortion" ||
                        little<std::uint64_t>(field->shader.shared, 24) != 5036758813363317787ull ||
                        little<std::uint64_t>(surface.shader.shared, 24) != 15301721304943648407ull ||
                        words.size() != 240 || other.size() != 224 ||
                        surface_image(*field, 34, textures) != surface_image(surface, 34, textures) ||
                        surface_image(*field, 35, textures) != surface_image(surface, 35, textures)) {
                        return {};
                    }
                    for (auto offset : {176u, 208u, 216u}) {
                        if (little<std::uint32_t>(words, offset + 8) != little<std::uint32_t>(other, offset)) {
                            return {};
                        }
                    }
                }
            }
            const bool flip = surface.pixel_entry == "clearGlassTwoSided" || damage_flip ||
                surface.pixel_entry == "paneMaskForward" || pane || surface.pixel_entry == "paneLayerForward" ||
                surface.pixel_entry == "glassLayerTwoSided" || surface.pixel_entry == "glassForwardTwoSided";
            const bool writes_depth = surface.technique == transparent_depth_technique;
            const auto expected_profiles = writes_depth ? transparent_profiles.substr(0, 48) : transparent_profiles;
            const auto expected_state = writes_depth ? "3708fe0032003244ff000000030d01050f"
                : pool || pane_layer || damage_alpha ? "31ffff0038003844ff000000030501050f"
                                                     : "31ffff0038003844ff000000030d01050f";
            if ((k[7] & 0xf3) != 0x10 || (state.cull == 0) != flip ||
                (little<std::uint64_t>(k, 0) & 0x00ffffffffffffffull) != 0 ||
                hex_bytes(k.subspan(8, 17)) != expected_state || hex_bytes(state.profiles) != expected_profiles ||
                hex_bytes(state.samplers) !=
                    (scope ? "c000f04100000000c098f04100000000d002f041000000005200004100000000d200f041000000001202f04000000000d202f04100000000d29af041000000005200005300000000"
                           : "c000f04100000000c098f04100000000d000f04100000000d002f041000000005200004100000000d200f041000000001202f04000000000d202f041000000005200005300000000")) {
                return {};
            }
            const auto &collections = surface.shader.collections;
            const auto global =
                std::ranges::find(collections, global_color_collection, &ExpressionShader::Collection::key);
            if (!pool && !visor &&
                (global == collections.end() || global->table.space || global->table.register_base != 2 ||
                    global->base.size() != 528)) {
                return {};
            }
            material::InstanceDesc result;
            const bool layered = surface.pixel_entry == "glassLayerForward" ||
                surface.pixel_entry == "glassLayerTwoSided" || surface.pixel_entry == "glassLayerClear";

            if (vehicle_glass &&
                draw_projection(surface) !=
                    (surface.shader.stage_digests[1] ==
                        "00947d9c965d1ebb944b9e49ccf81905b745235f3cb1556c8ceddea3ff4ec3c5")) {
                return {};
            }
            result.algorithm = pool                        ? "bf.pool"
                : radial                                   ? "bf.radial_glass"
                : scope                                    ? "bf.scope_glass"
                : marked                                   ? "bf.marked_visor"
                : masked_glass                             ? "bf.masked_glass"
                : visor                                    ? "bf.visor"
                : canopy                                   ? "bf.canopy"
                : vehicle_glass                            ? "bf.vehicle_glass"
                : pane_mask                                ? "bf.pane_mask"
                : pane_layer                               ? "bf.pane_layer"
                : surface.pixel_entry == "glassLayerClear" ? "bf.glass_layer_clear"
                : clear_glass                              ? "bf.clear_glass"
                : layered                                  ? "bf.glass_layer"
                : pane                                     ? "bf.pane"
                : damage_alpha                             ? "bf.damage_layer_alpha"
                : damage_layer                             ? "bf.damage_layer"
                                                           : "bf.glass";
            result.state.two_sided = flip;
            if (writes_depth) {
                // TransparentDepth 的 K[8..14] 同时约束管线状态和相机移动时的重排边界。
                constexpr material::StencilFace face{material::Compare::greater_equal,
                    material::StencilOp::keep,
                    material::StencilOp::keep,
                    material::StencilOp::replace};
                result.state.depth_stencil = material::DepthStencilState{
                    true, true, material::Compare::greater_equal, material::StencilState{k[9], k[10], face, face}};
            }
            result.params.emplace("surface_words", shader_words(surface_constants(surface)));
            if (pool) {
                result.params.emplace("fade_word", shader_words(surface.instance_fields[2].value));
            } else if (scope) {
                const auto reticle = surface_image(surface, 2, textures);
                if (!reticle) {
                    return {};
                }
                result.textures.emplace("t2", material::TextureRef{*reticle});
                result.params.emplace("instance_words", lens_instance_words(surface));
                if (radial) {
                    result.params.emplace("static_surface", std::vector<std::uint32_t>{unsigned(static_radial)});
                }
            } else if (masked_glass) {
                auto words = shader_words(surface.instance_fields.front().value);
                const auto color = shader_words(surface.instance_fields.back().value);
                words.insert(words.end(), color.begin(), color.end());
                result.params.emplace("instance_words", std::move(words));
            } else if (!visor) {
                result.params.emplace("collection_words", shader_words(global->base));
            }
            if (!visor && !pool && !pane && !canopy && !damage_layer) {
                if (vehicle_glass) {
                    result.params.emplace("glass_layout",
                        std::vector<std::uint32_t>{surface.vertex_entry == "matrixVehicleGlass" ? 3u
                                : surface.vertex_entry == "staticVehicleGlass"                  ? 4u
                                : surface.vertex_entry == "rigidVehicleGlass"                   ? 1u
                                : surface.vertex_entry == "skinCompactGlass"                    ? 2u
                                                                                                : 0u});
                } else {
                    result.params.emplace("static_surface",
                        std::vector<std::uint32_t>{surface.vertex_entry == "skinClearGlass" ? 2u
                                : (surface.vertex_entry == "matrixPaneMask" ||
                                      surface.vertex_entry == "matrixPaneLayer" ||
                                      surface.vertex_entry == "matrixGlassLayer" ||
                                      surface.vertex_entry == "matrixGlass")
                                ? 2u
                                : (surface.vertex_entry == "staticGlass" ||
                                      surface.vertex_entry == "staticGlassLayer" ||
                                      surface.vertex_entry == "staticPaneLayer" ||
                                      surface.vertex_entry == "staticPaneMask")
                                ? 1u
                                : 0u});
                }
                std::vector<std::uint32_t> words(pane_layer ? 4 : 8);
                for (const auto &field : surface.instance_fields) {
                    if (field.source == "depot") {
                        const auto rgb = shader_words(field.value);
                        std::ranges::copy(rgb, words.begin() + field.offset / 4);
                    }
                }
                result.params.emplace("instance_words", std::move(words));
            }
            result.params.emplace("draw_flags",
                std::vector<std::uint32_t>{k[7] | (surface.mirrored ? 0x200u : 0u) |
                    (surface.float_position ? 0x1000u : 0u) |
                    ((marked || surface.pixel_entry == "visorForward") && surface.four_weights ? 0x8000u : 0u) |
                    (static_radial || (scope && !radial) ||
                                ((masked_glass || marked || surface.pixel_entry == "visorForward" || canopy ||
                                     vehicle_glass) &&
                                    draw_projection(surface))
                            ? 0x10000u
                            : 0u)});
            for (std::uint32_t slot = 32; slot <= (scope || marked || pane_mask                         ? 34u
                                                          : visor                                       ? 32u
                                                          : pool                                        ? 33u
                                                          : pane_layer || damage_layer || vehicle_glass ? 37u
                                                          : layered                                     ? 38u
                                                          : pane                                        ? 34u
                                                                                                        : 35u);
                ++slot) {
                if (vehicle_glass && slot == 35) {
                    continue;
                }
                const auto image = surface_image(surface, slot, textures);
                if (!image) {
                    return {};
                }
                result.textures.emplace(std::format("t{}", slot), material::TextureRef{*image});
            }
            return result;
        }

        /// @brief 核对 38f6307d 在表面实例中的同源字段，以及独立 cb1 与四张贴图。
        bool vehicle_coverage(
            const ShaderSelection &depth, const ShaderSelection &surface, std::span<const BoundTexture> textures) {
            if (depth.vertex_entry != "vehicleMaskDepth" || depth.pixel_entry != "vehicleCoverage" ||
                !depth.shader.raster || hex_bytes(depth.shader.raster->samplers) != "c098f04100000000" ||
                surface_constants(depth).size() != 64) {
                return false;
            }
            constexpr std::array offsets{0u, 4u, 8u, 12u, 16u, 20u, 24u, 88u, 92u, 96u, 100u, 104u};
            constexpr std::array targets{20u, 52u, 336u, 376u, 384u, 408u, 412u, 476u, 480u, 484u, 488u, 564u};
            for (std::size_t i = 0; i < offsets.size(); ++i) {
                const auto field = std::ranges::find_if(depth.instance_fields, [&](const auto &v) {
                    return v.offset == offsets[i];
                });
                const auto original = std::ranges::find_if(surface.instance_fields, [&](const auto &v) {
                    return v.offset == targets[i];
                });
                if (field == depth.instance_fields.end() || original == surface.instance_fields.end() ||
                    !std::ranges::equal(field->identity, original->identity) || field->width != original->width ||
                    field->source != original->source || !std::ranges::equal(field->value, original->value)) {
                    return false;
                }
            }
            constexpr std::array slots{34u, 35u, 45u, 47u};
            for (std::uint32_t i = 0; i < slots.size(); ++i) {
                const auto image = surface_image(depth, 32 + i, textures);
                if (!image || image != surface_image(surface, slots[i], textures)) {
                    return false;
                }
            }
            return true;
        }

        /// @brief 2a6a50f3、dad1456e、6c1843c1 的位置开关来自同一个原生布尔字段。
        bool position_gate(const ShaderSelection &item) {
            if (item.material_bindings.size() != 1 || surface_constants(item).size() != 16) {
                return false;
            }
            const auto &args = item.material_bindings.front().arguments;
            return args.size() == 1 && args.front().destination == 0 && args.front().value.size() == 4 &&
                hex_bytes(args.front().identity) == "c2945646055d5c2f4a4fc3a101808c27";
        }

        /// @brief 为原生不透明表面组装常量、实际纹理和覆盖输入。
        std::optional<material::InstanceDesc> surface_instance(const ShaderSelection &surface,
            std::span<const ShaderSelection> selections,
            std::span<const BoundTexture> textures,
            BundleMaterials::CameraDepth &camera_depth) {
            if (surface.technique == forward_opaque_technique) {
                // 51c500b 注册 ForwardOpaque。相机深度和投影若存在，由独立区段提交。
                const auto motion = std::ranges::find(selections, 0x34707102c3ed4ba7ull, &ShaderSelection::technique);
                const bool gated = surface.vertex_entry == "gatedOpaque";
                if (selections.size() != 2 || motion == selections.end() || motion->pixel_entry != "motionVectors" ||
                    surface.float_position || motion->float_position || surface.mirrored != motion->mirrored ||
                    !surface.shader.raster || !surface.shader.raster->samplers.empty()) {
                    return {};
                }
                if (gated) {
                    if (surface.pixel_entry != "exposureProduct" || motion->vertex_entry != "gatedMotion" ||
                        !position_gate(surface) || !position_gate(*motion) ||
                        !std::ranges::equal(surface_constants(surface), surface_constants(*motion))) {
                        return {};
                    }
                } else if (surface.vertex_entry != "rigidForwardOpaque" || surface.pixel_entry != "halfExposure" ||
                    motion->vertex_entry != "rigidMotion" || !surface.shader.sets[0].empty() ||
                    !motion->shader.sets[0].empty()) {
                    return {};
                }
                const auto raster = surface.shader.raster->packed[7];
                if (!matches_raster(surface, raster, "140a00000000000000010100141a00000000000000010100", 0x37, 0) ||
                    !matches_raster(*motion, raster, "142200000000000000010100", 0x11, 0) ||
                    !motion->shader.raster->samplers.empty()) {
                    return {};
                }
                material::InstanceDesc result;
                result.algorithm = gated ? "bf.gated_opaque" : "bf.forward_opaque";
                if (gated) {
                    result.params.emplace("gate_words", shader_words(surface_constants(surface)));
                }
                result.state.two_sided = surface.shader.raster->cull == 0;
                result.params.emplace("draw_flags",
                    std::vector<std::uint32_t>{raster | (gated ? 0x100u : 0u) | (surface.mirrored ? 0x200u : 0u)});
                return result;
            }
            const bool cluster = surface.vertex_entry == "clusterSurface";
            const bool atlas_debris = surface.vertex_entry == "debrisAtlasSurface";
            const bool debris_tint = surface.vertex_entry == "debrisTint";
            if (atlas_debris || surface.vertex_entry == "debrisSurface" || debris_tint || cluster) {
                const auto depth = std::ranges::find(selections, 0x602e16aa6ff86201ull, &ShaderSelection::technique);
                const auto shadow = std::ranges::find(selections, 0xff5aa8a0b550497full, &ShaderSelection::technique);
                const auto motion = std::ranges::find(selections, 0x34707102c3ed4ba7ull, &ShaderSelection::technique);
                const auto normal = surface_image(surface, 32, textures);
                const auto color = surface_image(surface, 33, textures);
                const bool two_sided = atlas_debris ||
                    (debris_tint &&
                        surface.shader.stage_digests[1] ==
                            "a14efbda45b2feb1a31dd06c6af22be903ccbddf7420094f23e2de33e45de018");
                const std::uint8_t raster = two_sided ? 0x18 : 0x1c;
                // 弹壳的相机与阴影在双流分段。普通视图不启用 ThermalEffect 的整数附件。
                const auto thermal = std::ranges::find(selections, 0x4c1b39b4b7f307c3ull, &ShaderSelection::technique);
                const bool shell = surface.vertex_entry == "debrisSurface" && selections.size() == 3 &&
                    thermal != selections.end() && thermal->vertex_entry == "shellThermal" &&
                    thermal->pixel_entry == "shellHeat" && surface_constants(*thermal).size() == 16 &&
                    matches_raster(*thermal, 0x1c, "143e00000000000000010100", 0x33, 0) &&
                    hex_bytes(thermal->shader.raster->samplers) == "c098f04100000000" &&
                    surface_image(*thermal, 32, textures) == normal && surface_image(*thermal, 33, textures) == color;
                const bool separate_depth =
                    shell || ((atlas_debris || cluster || debris_tint) && selections.size() == 2);
                if (cluster) {
                    if (!separate_depth || motion == selections.end()) {
                        return {};
                    }
                    const auto vertices = surface_constants(*motion);
                    const auto constants = surface_constants(surface);
                    if (vertices.size() != 32 || constants.size() != 96 ||
                        !std::ranges::equal(vertices.first(16), constants.first(16)) ||
                        !std::ranges::equal(vertices.subspan(16, 4), constants.subspan(76, 4))) {
                        return {};
                    }
                }
                if (atlas_debris && selections.size() != 2) {
                    return {};
                }
                if ((!separate_depth && selections.size() != 4) || surface.technique != 0x9aa440ed54361fc0ull ||
                    surface.pixel_entry !=
                        (atlas_debris         ? "debrisAtlasGBuffer"
                                : debris_tint ? "debrisTintGBuffer"
                                              : "scaledTintGBuffer") ||
                    !normal || !color || motion == selections.end() ||
                    motion->vertex_entry != (cluster ? "clusterMotion" : "debrisMotion") ||
                    motion->pixel_entry != "motionVectors" ||
                    !matches_raster(surface, raster, "14181d1c0a0c000000050100", 0x17, 0) ||
                    !matches_raster(*motion, raster, "142200000000000000010100", 0x11, 0) ||
                    hex_bytes(surface.shader.raster->samplers) != "c098f04100000000" ||
                    surface_constants(surface).size() !=
                        (atlas_debris                    ? 112
                                : debris_tint || cluster ? 96
                                                         : 64)) {
                    return {};
                }
                if (!separate_depth) {
                    if (depth == selections.end() || shadow == selections.end() ||
                        surface_constants(*depth).size() != 32 ||
                        !matches_raster(*depth, raster, "140000000000000000000100", 0x37, 0) ||
                        !matches_raster(*shadow,
                            raster,
                            "370000000000000000000100280000000000000000000100",
                            0x33,
                            0xfff6c0800000ull) ||
                        !depth->shader.raster || !shadow->shader.raster) {
                        return {};
                    }
                    for (const auto *pass : {&*depth, &*shadow}) {
                        if (pass->vertex_entry != "debrisDepth" || pass->pixel_entry != "debrisCoverage" ||
                            surface_image(*pass, 32, textures) != normal ||
                            surface_image(*pass, 33, textures) != color ||
                            !std::ranges::equal(pass->shader.raster->samplers, surface.shader.raster->samplers) ||
                            !std::ranges::equal(surface_constants(*pass), surface_constants(*depth))) {
                            return {};
                        }
                    }
                }
                material::InstanceDesc result;
                result.algorithm = atlas_debris ? "bf.atlas_debris"
                    : shell                     ? "bf.shell"
                    : cluster                   ? "bf.cluster"
                    : debris_tint               ? "bf.debris_tint"
                                                : "bf.debris";
                result.state.two_sided = two_sided;
                result.params.emplace(
                    "draw_flags", std::vector<std::uint32_t>{raster | (separate_depth ? 0x2100u : 0x2000u)});
                result.params.emplace("surface_words", shader_words(surface_constants(surface)));
                if (shell) {
                    result.params.emplace("thermal_words", shader_words(surface_constants(*thermal)));
                } else if (!separate_depth) {
                    result.params.emplace("coverage_words", shader_words(surface_constants(*depth)));
                }
                result.textures.emplace("t32", material::TextureRef{*normal});
                result.textures.emplace("t33", material::TextureRef{*color});
                return result;
            }
            if (surface.pixel_entry == "paletteGBuffer") {
                if (!surface.shader.raster || surface.technique != 0x9aa440ed54361fc0ull) {
                    return {};
                }
                const auto motion = std::ranges::find(selections, 0x34707102c3ed4ba7ull, &ShaderSelection::technique);
                const auto palette = material_type_collection(surface);
                const auto image = surface_image(surface, 34, textures);
                const auto raster = surface.shader.raster->packed[7];
                if (motion == selections.end() || motion->vertex_entry != "staticMotion" ||
                    motion->pixel_entry != "motionVectors" || motion->float_position != surface.float_position ||
                    motion->mirrored != surface.mirrored || !motion->shader.sets[0].empty() ||
                    !matches_raster(*motion, raster, "142200000000000000010100", 0x11, 0) ||
                    !matches_raster(surface, raster, "14181d1c0a0c000000050100", 0x37, 0) ||
                    !motion->shader.raster->samplers.empty() ||
                    hex_bytes(surface.shader.raster->samplers) != "c000f04100000000c098f04100000000d202f04100000000" ||
                    little<std::uint64_t>(surface.shader.shared, 24) != 11433963701239694390ull || !image ||
                    palette.empty() || surface_constants(surface).size() != 1360) {
                    return {};
                }
                material::InstanceDesc result;
                result.algorithm = "bf.projected_palette";
                result.state.two_sided = surface.shader.raster->cull == 0;
                result.params.emplace("draw_flags",
                    std::vector<std::uint32_t>{
                        raster | 0x100u | (surface.float_position ? 0x1000u : 0u) | (surface.mirrored ? 0x200u : 0u)});
                result.params.emplace("surface_words", shader_words(surface_constants(surface)));
                result.params.emplace("collection_words", shader_words(palette));
                auto color = shader_words(surface.instance_fields[2].value);
                color.resize(4);
                result.params.emplace("instance_words", std::move(color));
                result.textures.emplace("t34", material::TextureRef{*image});
                return result;
            }
            const bool rigid_standard = surface.vertex_entry == "rigidStandardFaceVertex";
            const bool standard_face = rigid_standard || surface.vertex_entry == "standardFaceVertex";
            const bool rigid_face = rigid_standard || surface.vertex_entry == "rigidFaceVertex";
            const bool face = rigid_face || standard_face || surface.vertex_entry == "faceVertex";
            const bool wind = surface.vertex_entry == "clothVertex";
            const bool panel = surface.pixel_entry == "panelGBuffer";
            const bool paint = surface.pixel_entry == "paintGBuffer";
            const bool coating_array = surface.pixel_entry == "coatingArrayGBuffer";
            const bool skin_array = surface.vertex_entry == "skinCoatingArray";
            if (skin_array !=
                (surface.shader.stage_digests[1] ==
                    "875e90638372211a1a688aa10044d955d54bbc8c535f0b0fabcc5ab1cd918c82")) {
                return {};
            }
            const bool coating = coating_array || surface.pixel_entry == "coatingGBuffer";
            const bool atlas = surface.pixel_entry == "atlasGBuffer";
            const bool rotor_projected = surface.pixel_entry == "rotorProjectedLayer";
            const bool intact_layer = rotor_projected || surface.pixel_entry == "intactLayerGBuffer";
            const bool intact = intact_layer || surface.pixel_entry == "intactGBuffer";
            const bool projected_layer = surface.pixel_entry == "projectedLayerGBuffer";
            const bool selector_layer = surface.pixel_entry == "selectorLayerGBuffer";
            const bool compact_array = surface.pixel_entry == "compactArrayGBuffer";
            const bool array_projected = compact_array || surface.pixel_entry == "arrayProjectedGBuffer";
            const bool projected = array_projected || selector_layer || intact || projected_layer ||
                surface.pixel_entry == "projectedGBuffer";
            const bool matrix_fixture = surface.pixel_entry == "matrixFixtureUV4";
            const bool fixture_category_one = surface.pixel_entry == "fixtureUV4Category1";
            const bool direct_fixture = surface.pixel_entry == "directFixtureGBuffer";
            const bool fixture_uv4 =
                direct_fixture || matrix_fixture || fixture_category_one || surface.pixel_entry == "fixtureUV4";
            const bool fixture_matrix = surface.pixel_entry == "matrixFixtureGBuffer";
            const bool fixture_category = surface.pixel_entry == "fixtureCategory1";
            const bool regular_fixture = fixture_category || surface.pixel_entry == "fixtureGBuffer";
            const bool fixture = fixture_uv4 || fixture_matrix || regular_fixture;
            const bool height_layer = surface.pixel_entry == "heightLayerGBuffer";
            const bool timer = surface.pixel_entry == "timerGBuffer";
            const bool compact_display = surface.pixel_entry == "compactDisplayGBuffer";
            const bool display = compact_display || surface.pixel_entry == "displayGBuffer";
            if (display &&
                compact_display !=
                    (surface.shader.stage_digests[0] ==
                            "6174b7c2a78f8801c117ea64babe7461bb635400356c51128ac877e24dab3eaa" ||
                        surface.shader.stage_digests[0] ==
                            "e217d203b021b36c969795859995f92a0ee5d057be9ec26c090bc84387f9a547")) {
                return {};
            }
            const bool static_display = surface.vertex_entry == "staticDisplay";
            if (display != (static_display || surface.vertex_entry == "displayVertex") ||
                fixture_matrix != (surface.vertex_entry == "matrixFixture") ||
                regular_fixture !=
                    (surface.vertex_entry == "fixtureVertex" || surface.vertex_entry == "staticFixture") ||
                direct_fixture != (surface.vertex_entry == "directFixtureUV4") ||
                matrix_fixture != (surface.vertex_entry == "matrixFixtureUV4") ||
                (fixture_category_one && surface.vertex_entry != "rigidFixtureUV4") ||
                (fixture_category_one || surface.pixel_entry == "fixtureUV4") !=
                    (surface.vertex_entry == "staticFixtureUV4" || surface.vertex_entry == "rigidFixtureUV4")) {
                return {};
            }
            const bool weighted_category = surface.pixel_entry == "weightedCategoryOne";
            const bool matrix_weighted_mask = surface.pixel_entry == "matrixWeightedMask";
            const bool matrix_weighted = matrix_weighted_mask || surface.pixel_entry == "matrixWeighted";
            if (matrix_weighted != (surface.vertex_entry == "matrixWeightedLayered")) {
                return {};
            }
            const bool weighted = matrix_weighted || weighted_category || surface.pixel_entry == "weightedGBuffer";
            const bool facade = surface.pixel_entry == "facadeGBuffer";
            const bool backdrop = surface.pixel_entry == "backdropGBuffer";
            const bool projected_mask_array = surface.pixel_entry == "projectedMaskArrayGBuffer";
            const bool projected_mask = surface.pixel_entry == "projectedMaskGBuffer";
            const bool wind_layers = surface.pixel_entry == "windLayered";
            const bool matrix_emissive = surface.pixel_entry == "matrixEmissiveLayered";
            if (matrix_emissive && surface.vertex_entry != "matrixLayered") {
                return {};
            }
            const bool matrix_category_mask = surface.pixel_entry == "matrixLayeredCategory1Mask";
            const bool matrix_layers = matrix_category_mask || matrix_emissive ||
                surface.pixel_entry == "matrixLayered" || surface.pixel_entry == "matrixLayeredMask";
            const bool matrix_layered = surface.pixel_entry == "matrixIntactLayered";
            if (matrix_layered != (surface.vertex_entry == "matrixIntactLayered")) {
                return {};
            }
            const bool intact_layered =
                matrix_layered || surface.pixel_entry == "intactLayered" || surface.pixel_entry == "intactLayeredMask";
            const bool matrix_intact = surface.pixel_entry == "matrixIntactUV4";
            const bool wind_part_layered = surface.vertex_entry == "windPartLayeredUV4";
            const bool wind_part = surface.pixel_entry == "windIntactMask";
            const bool intact_uv4 = wind_part || matrix_intact || surface.pixel_entry == "intactUV4" ||
                surface.pixel_entry == "intactUV4Mask";
            const bool skin_emissive = surface.pixel_entry == "skinEmissiveLayered";
            const bool emissive_layered = skin_emissive || matrix_emissive || surface.pixel_entry == "emissiveLayered";
            if (emissive_layered && !matrix_emissive && !skin_emissive && surface.vertex_entry != "rigidLayered" &&
                surface.vertex_entry != "staticLayered") {
                return {};
            }
            const bool emissive_uv4 = surface.pixel_entry == "emissiveUV4";
            const bool weighted_category_uv4 = surface.pixel_entry == "weightedCategoryUV4";
            const bool weighted_uv4 = weighted_category_uv4 || surface.pixel_entry == "weightedUV4";
            const bool matrix_uv4 = matrix_fixture || matrix_intact || surface.pixel_entry == "matrixUV4" ||
                surface.pixel_entry == "matrixUV4Mask";
            const bool rotor_weighted = surface.pixel_entry == "rotorWeightedLayer";
            const bool static_rotor = surface.pixel_entry == "staticRotorUV4";
            const bool rotor = static_rotor || surface.pixel_entry == "rotorUV4";
            if (static_rotor != (surface.vertex_entry == "staticRotorSurface") ||
                (surface.pixel_entry == "rotorUV4") != (surface.vertex_entry == "rotorSurface") ||
                rotor_weighted != (surface.vertex_entry == "rotorWeighted")) {
                return {};
            }
            const bool wind_mask = wind_part || surface.pixel_entry == "windUV4Mask";
            const bool wind_tint = surface.pixel_entry == "windUV4Tint";
            const bool wind_uv4 = wind_mask || wind_tint || surface.pixel_entry == "windUV4";
            const bool compact_skin_layered = surface.pixel_entry == "skinLayeredGBuffer";
            const bool skin_layered = skin_emissive || compact_skin_layered || surface.pixel_entry == "skinLayered" ||
                surface.pixel_entry == "skinLayeredMask";
            if (skin_layered != (surface.vertex_entry == "skinLayered")) {
                return {};
            }
            const bool compact_skin_uv4 = surface.pixel_entry == "skinCompactUV4";
            const bool skin_uv4 = compact_skin_uv4 || surface.pixel_entry == "skinUV4";
            if (skin_uv4 != (surface.vertex_entry == "skinLayeredUV4")) {
                return {};
            }
            const bool category_uv4 =
                surface.pixel_entry == "categoryOneUV4" || surface.pixel_entry == "categoryOneUV4Mask";
            const bool direct_uv4 = surface.pixel_entry == "directUV4";
            if (direct_uv4 !=
                (surface.shader.stage_digests[0] == direct_uv4_static_vertex ||
                    surface.shader.stage_digests[0] == direct_uv4_part_vertex)) {
                return {};
            }
            const bool uv4 = direct_uv4 || wind_uv4 || category_uv4 || skin_uv4 || rotor || fixture_uv4 || matrix_uv4 ||
                emissive_uv4 || weighted_uv4 || surface.pixel_entry == "layeredUV4" ||
                surface.pixel_entry == "layeredUV4Mask";
            const bool terrain_uv2 = surface.pixel_entry == "terrainUV2GBuffer";
            const bool terrain_detail = surface.pixel_entry == "terrainDetailGBuffer";
            const bool radial_detail = surface.pixel_entry == "radialDetailGBuffer";
            const bool radial_layer = radial_detail || surface.pixel_entry == "radialGBuffer";
            const bool ground_local = surface.pixel_entry == "groundLocalGBuffer";
            const bool ground_detail = surface.pixel_entry == "groundDetailGBuffer";
            const bool local_blend = surface.pixel_entry == "localBlendGBuffer";
            const bool blend_uv2 = surface.pixel_entry == "groundBlendUV2GBuffer";
            const bool ground_blend = blend_uv2 || local_blend || surface.pixel_entry == "groundBlendGBuffer";
            const bool ground_base = surface.pixel_entry == "groundBaseGBuffer";
            const bool ground_layer = surface.pixel_entry == "groundLayerGBuffer";
            const bool ground_local_mask = surface.pixel_entry == "groundLocalMaskGBuffer";
            const bool ground_mask = ground_local_mask || surface.pixel_entry == "groundMaskGBuffer";
            const bool compact_blend = surface.pixel_entry == "compactBlendGBuffer";
            if (surface.vertex_entry == "rigidDetail" &&
                compact_blend !=
                    (surface.shader.stage_digests[0] ==
                        "8bdc918fc6c8a63c3dc07d969c3e14e384129906429a34bbd84bb2fec34ec2f7")) {
                return {};
            }
            if (compact_blend && surface.vertex_entry != "staticDetail" && surface.vertex_entry != "rigidDetail") {
                return {};
            }
            const bool masked_blend = surface.pixel_entry == "maskedBlendGBuffer";
            const bool ground_dual_mask = surface.pixel_entry == "groundDualMaskGBuffer";
            const bool ground_dual = ground_dual_mask || surface.pixel_entry == "groundDualDetailGBuffer";
            const bool dual_detail = ground_dual || surface.pixel_entry == "dualDetailGBuffer";
            const bool tint_detail = surface.pixel_entry == "tintDetailGBuffer";
            const bool detail_layer = tint_detail || masked_blend || dual_detail || ground_local || ground_mask ||
                ground_detail || terrain_detail || surface.pixel_entry == "detailLayerGBuffer";
            const bool ground_pair = surface.pixel_entry == "groundPairGBuffer";
            const bool ground_uv2 = ground_pair || surface.pixel_entry == "groundUV2GBuffer";
            const bool ground_dual_uv2 = surface.pixel_entry == "groundDualUV2GBuffer";
            const bool ground_colour_uv2 = ground_dual_uv2 || surface.pixel_entry == "groundColourUV2GBuffer";
            const bool colour_mask_uv2 = surface.pixel_entry == "groundColourMaskUV2";
            const bool ground_masked_detail = colour_mask_uv2 || surface.pixel_entry == "groundMaskedDetailGBuffer";
            const bool detail = compact_blend || terrain_uv2 || ground_uv2 || ground_colour_uv2 ||
                ground_masked_detail || detail_layer || surface.pixel_entry == "detailGBuffer";
            const bool grass = surface.vertex_entry == "groundGrass";
            const bool sway_leaf = surface.vertex_entry == "swayLeaf";
            const bool colour6 = surface.vertex_entry == "staticLeafColor6";
            const bool static_leaf = colour6 || surface.vertex_entry == "staticLeaf";
            const bool rigid_leaf = surface.vertex_entry == "rigidLeaf";
            const bool part_plant = surface.vertex_entry == "partStem" || surface.vertex_entry == "partLeaf";
            const bool billboard_leaf = surface.pixel_entry == "billboardLeafGBuffer";
            const bool volume_leaf = billboard_leaf || surface.pixel_entry == "rigidLeafGBuffer" ||
                surface.pixel_entry == "volumeLeafGBuffer";
            const bool matrix_wind_plant =
                surface.vertex_entry == "matrixWindLeaf" || surface.vertex_entry == "matrixWindStem";
            const bool matrix_plant = surface.vertex_entry == "matrixStem" || surface.vertex_entry == "matrixLeaf";
            const bool leaf = grass || sway_leaf || volume_leaf || surface.pixel_entry == "matrixWindLeafGBuffer" ||
                surface.pixel_entry == "matrixLeafGBuffer" || surface.pixel_entry == "leafGBuffer" ||
                surface.pixel_entry == "compactLeafGBuffer";
            const bool ground_stem = surface.pixel_entry == "groundStemGBuffer";
            const bool volume_stem = ground_stem || surface.pixel_entry == "volumeStemGBuffer";
            const bool plant = volume_stem || leaf || surface.pixel_entry == "stemGBuffer";
            const bool rgb_layers = surface.pixel_entry == "rgbLayersGBuffer";
            const bool vehicle = surface.pixel_entry == "vehicleTintGBuffer";
            const bool wind_cable = surface.pixel_entry == "windCableGBuffer";
            const bool part_cable = wind_cable && surface.vertex_entry == "partCable";
            const bool static_cable = wind_cable && surface.vertex_entry == "staticCable72";
            const bool cable = surface.pixel_entry == "cableGBuffer";
            const bool edge_compact = surface.vertex_entry == "edgeCompactBands";
            const bool edge = edge_compact || surface.vertex_entry == "edgeTintBands";
            const bool height_black = surface.pixel_entry == "heightBlackGBuffer";
            const bool height_pair = surface.pixel_entry == "heightPairGBuffer";
            const bool constant_surface = surface.pixel_entry == "constantGBuffer";
            const bool slot_independent = constant_surface || surface.pixel_entry == "splitGBuffer";
            const bool rigid_glazed = surface.pixel_entry == "rigidGlazedGBuffer";
            const bool glazed = surface.pixel_entry == "glazedGBuffer";
            const bool separate = glazed || height_black || slot_independent || height_layer || static_display ||
                edge || surface.vertex_entry == "staticFixture" || ground_blend || cable ||
                surface.vertex_entry == "staticFixtureUV4" || ground_layer ||
                surface.vertex_entry == "staticGroundBase" || rgb_layers || plant ||
                (detail && surface.vertex_entry != "rigidDetail" && surface.vertex_entry != "rigidGroundDetail") ||
                surface.vertex_entry == "staticIntactUV4" || surface.vertex_entry == "staticWeightedUV4" ||
                surface.vertex_entry == "staticLayeredUV4" || surface.vertex_entry == "staticIntactProjected" ||
                surface.vertex_entry == "staticIntactProjectedLayer" || surface.vertex_entry == "staticCompactArray" ||
                surface.vertex_entry == "staticArrayProjected" || surface.vertex_entry == "staticProjectedLayer" ||
                surface.vertex_entry == "staticTint" || surface.vertex_entry == "staticTintBands" ||
                surface.vertex_entry == "staticTintLayer" || surface.vertex_entry == "weightedLayered" || atlas ||
                backdrop || projected_mask || surface.vertex_entry == "staticIntactLayered" ||
                surface.vertex_entry == "staticProjected" || surface.vertex_entry == "staticLayered" ||
                surface.vertex_entry == "staticCoating" || surface.vertex_entry == "staticPanel" ||
                surface.vertex_entry == "staticCoatingArray" || surface.vertex_entry == "staticPaint";
            const bool wind_character = surface.pixel_entry == "windCharacterGBuffer";
            const bool masked_character = surface.pixel_entry == "maskedCharacterGBuffer";
            const bool response_character = surface.pixel_entry == "responseCharacterGBuffer";
            const bool patch = surface.pixel_entry == "patchGBuffer";
            const bool character = patch || response_character || masked_character || wind_character ||
                surface.pixel_entry == "characterGBuffer";
            const bool opaque_visor = surface.pixel_entry == "visorGBuffer";
            const bool static_character =
                surface.vertex_entry == "staticCharacter" || surface.vertex_entry == "staticPatch";
            const bool skin_surface = (character && !static_character) || opaque_visor;
            const bool four_weights = ((character || rigid_standard) && surface.four_weights) ||
                (opaque_visor && surface.vertex_entry == "skinLens");
            const bool body = surface.pixel_entry == "vehicleBody";
            const bool matrix_vehicle = surface.vertex_entry == "matrixVehicle";
            const bool matrix_bands = edge_compact || surface.vertex_entry == "matrixTintBands";
            const bool matrix_prop = matrix_weighted || (matrix_bands && !edge_compact) ||
                surface.vertex_entry == "matrixProjected" || surface.vertex_entry == "matrixTint" ||
                surface.vertex_entry == "matrixPaint" || surface.vertex_entry == "matrixCoating" ||
                surface.vertex_entry == "matrixPanel" || surface.vertex_entry == "matrixCoatingArray" ||
                projected_mask_array || surface.vertex_entry == "matrixProjectedMask" ||
                surface.vertex_entry == "matrixConstant";
            const bool static_vehicle = surface.vertex_entry == "staticVehicle";
            const bool rigid_vehicle = surface.vertex_entry == "rigidVehicle";
            const bool eight_vehicle = surface.vertex_entry == "skinEightVehicle";
            const bool compact_body = eight_vehicle || static_vehicle || rigid_vehicle || matrix_vehicle ||
                surface.vertex_entry == "skinCompactVehicle";
            if (body != (compact_body || surface.vertex_entry == "skinVehicle") ||
                (body &&
                    compact_body !=
                        (surface.shader.stage_digests[1] ==
                            (draw_projection(surface)
                                    ? "5a0bc13cde97033feef03e7be930138575c2319ba10656ebe911e309acf2641a"
                                    : "3104888c5e0c97f4087a5ec177762060994fa09226f8d768ba02613b6e36eec3")))) {
                return {};
            }
            const bool static_weapon =
                surface.vertex_entry == "staticWeapon" || surface.vertex_entry == "staticWeaponArray";
            const bool array_weapon = surface.pixel_entry == "weaponArrayGBuffer";
            const bool weapon = array_weapon || surface.pixel_entry == "weaponGBuffer";
            const bool signal = surface.pixel_entry == "signalGBuffer";
            const bool flight = surface.pixel_entry == "flightGBuffer";
            const bool gauges = flight || surface.pixel_entry == "gaugeGBuffer";
            if (gauges != (surface.vertex_entry == (flight ? "flightGauges" : "skinGauges")) ||
                (flight &&
                    (draw_projection(surface) !=
                        (surface.shader.stage_digests[1] ==
                            "4078357587df27f07036325a929251934ce6af5d309d71065948c6d0994aacde")))) {
                return {};
            }
            const bool compact_gauge = gauges && !flight &&
                surface.shader.stage_digests[1] != "1959f6b18eff1f9af7578c1c1001c3d222c186590d5e279cc3101e43414d7df0";
            if (gauges && !flight &&
                (compact_gauge != (surface.instance_fields.size() == 7) ||
                    draw_projection(surface) !=
                        (surface.shader.stage_digests[1] ==
                            "124eb099a0d1b40f4e693184ae9412c3f342b48fd3b1e930a68279a727554bbf"))) {
                return {};
            }
            const bool edge_reticle = surface.pixel_entry == "edgeReticleGBuffer";
            const bool mapped_reticle = surface.pixel_entry == "mappedReticleGBuffer";
            const bool reticle = edge_reticle || mapped_reticle || surface.pixel_entry == "reticleGBuffer";
            if (edge_reticle != (surface.vertex_entry == "skinEdgeReticle") ||
                mapped_reticle != (surface.vertex_entry == "skinMappedReticle") ||
                (surface.pixel_entry == "reticleGBuffer") != (surface.vertex_entry == "skinReticle")) {
                return {};
            }
            const bool optical = surface.pixel_entry == "opticalGBuffer";
            const bool lens = optical || reticle || opaque_visor || surface.pixel_entry == "lensGBuffer";
            const bool packed_pair = surface.pixel_entry == "packedPairGBuffer";
            const bool scaled = surface.pixel_entry == "scaledTintGBuffer";
            const bool paired_maps = height_pair || scaled || packed_pair;
            const bool compact_tint = surface.pixel_entry == "compactMaskTint";
            const bool opaque_mask_tint = surface.pixel_entry == "opaqueMaskTintGBuffer";
            const bool mask_tint = compact_tint || opaque_mask_tint || surface.pixel_entry == "maskTintGBuffer";
            const bool rigid_scroll = surface.vertex_entry == "rigidLayeredUV4" &&
                surface.pixel_entry == "layeredUV4Mask" && std::ranges::any_of(selections, [](const auto &item) {
                return item.technique == 0x602e16aa6ff86201ull && item.vertex_entry == "rigidScrollDepth";
            });
            const bool fixed_normal = surface.pixel_entry == "fixedTintLayerGBuffer";
            const bool tint_layer = fixed_normal || surface.pixel_entry == "tintLayerGBuffer";
            const bool offset_layer = surface.pixel_entry == "offsetLayerGBuffer";
            const bool bands = matrix_bands || offset_layer || surface.pixel_entry == "tintBandsGBuffer";
            const bool fixed_packed = surface.pixel_entry == "fixedPackedLayerGBuffer";
            const bool skin_tint = fixed_packed && surface.vertex_entry == "skinTint";
            const bool packed_layer = fixed_packed || surface.pixel_entry == "packedLayerGBuffer";
            const bool fixed_tint = surface.pixel_entry == "fixedTintGBuffer";
            const bool plain_tint = fixed_tint || surface.pixel_entry == "tintGBuffer";
            const bool tint = packed_layer || bands || tint_layer || plain_tint;
            const bool category_mask = weighted_category_uv4 || matrix_category_mask || weighted_category ||
                rotor_weighted || surface.pixel_entry == "layeredCategory1Mask";
            const bool tint_mask = matrix_weighted_mask || surface.pixel_entry == "skinLayeredMask" ||
                surface.pixel_entry == "matrixLayeredMask" || category_mask || wind_mask || wind_tint ||
                surface.pixel_entry == "categoryOneUV4Mask" || surface.pixel_entry == "intactLayeredMask" ||
                surface.pixel_entry == "intactUV4Mask" || surface.pixel_entry == "layeredTintMask" ||
                surface.pixel_entry == "matrixUV4Mask" || surface.pixel_entry == "layeredUV4Mask";
            const bool category_one = category_mask || wind_mask || category_uv4 || fixture_category ||
                fixture_category_one || surface.pixel_entry == "layeredCategory1";
            const bool rigid_lash = surface.vertex_entry == "rigidLashVertex";
            const bool masked_body = body && surface.shader.raster && surface.shader.raster->packed[8] == 0x17;
            const bool masked_coating = surface.vertex_entry == "staticCoating" &&
                surface.pixel_entry == "coatingGBuffer" && std::ranges::any_of(selections, [](const auto &item) {
                return item.technique == 0x602e16aa6ff86201ull && item.vertex_entry == "coatingMaskDepth";
            });
            const auto depth = std::ranges::find(selections,
                masked_coating || grass || sway_leaf || wind || masked_body || masked_character || rigid_scroll ||
                        fixed_normal || rigid_lash || surface.vertex_entry == "lashVertex"
                    ? 0x602e16aa6ff86201ull
                    : 0x2a1db9163b2990d9ull,
                &ShaderSelection::technique);
            const auto motion = std::ranges::find(selections, 0x34707102c3ed4ba7ull, &ShaderSelection::technique);
            if (!surface.shader.raster) {
                return {};
            }
            const auto raster = surface.shader.raster->packed[7];
            // 27309814，睫毛在等深表面与严格近于深度的透明边缘间共用颜色及方向输入。
            const bool card = surface.vertex_entry == "cardVertex";
            const bool hair = card && surface.pixel_entry == "hairGBuffer";
            const bool simple_hair = card && surface.pixel_entry == "hairSimpleGBuffer";
            if (rigid_lash || surface.vertex_entry == "lashVertex" ||
                (card && (surface.pixel_entry == "lashGBuffer" || hair || simple_hair))) {
                const auto fringe = std::ranges::find(selections, transparent_technique, &ShaderSelection::technique);
                const auto direction = surface_image(surface, 32, textures);
                const auto mask = surface_image(surface, simple_hair ? 32 : 33, textures);
                const bool forward = fringe != selections.end();
                if (!mask || motion == selections.end() || (raster & 0xf7) != 0x10 ||
                    motion->float_position != surface.float_position ||
                    motion->vertex_entry !=
                        (rigid_lash                     ? "preSkinMotion"
                                : surface.card_float_uv ? (surface.four_weights ? "eyeMotion" : "faceMotion")
                                : card                  ? (surface.four_weights ? "skinMotion" : "skinEightMotion")
                                                        : "eyeMotion") ||
                    motion->pixel_entry != "motionVectors" ||
                    !matches_raster(surface,
                        raster,
                        simple_hair ? "14181d1c0a0c000000050100" : "14181d1c0a0c0c0000060100",
                        simple_hair ? 0x37 : 0x17,
                        0) ||
                    !matches_raster(*motion, raster, "142200000000000000010100", 0x11, 0) ||
                    hex_bytes(surface.shader.raster->samplers) != "c098f04100000000" ||
                    (!hair && !simple_hair && !direction) || (simple_hair && forward) ||
                    (!hair && !simple_hair && !forward)) {
                    return {};
                }
                // 发片的深度与阴影是独立分段，使用各自的键、顶点流和参数集合。
                if (card) {
                    if (selections.size() != (forward ? 3u : 2u) || depth != selections.end()) {
                        return {};
                    }
                } else if (depth == selections.end() ||
                    depth->vertex_entry != (rigid_lash ? "rigidLashDepth" : "lashDepth") ||
                    depth->pixel_entry != "lashCoverage" ||
                    !matches_raster(*depth, raster, "140000000000000000000100", 0x37, 0) ||
                    !paired_shadow(*depth, selections, textures) ||
                    hex_bytes(depth->shader.raster->samplers) != "c098f04100000000" ||
                    surface_image(*depth, 32, textures) != mask || surface_constants(*depth).size() != 16) {
                    return {};
                }
                View words;
                if (forward) {
                    if (fringe->vertex_entry !=
                            (rigid_lash    ? "rigidLashForwardVertex"
                                    : card ? "cardForwardVertex"
                                           : "lashForwardVertex") ||
                        fringe->four_weights != surface.four_weights ||
                        fringe->float_position != surface.float_position ||
                        fringe->card_float_uv != surface.card_float_uv ||
                        fringe->pixel_entry != (hair ? "hairForward" : "lashForward") || !fringe->shader.raster ||
                        fringe->mirrored != surface.mirrored || surface_image(*fringe, 32, textures) != direction ||
                        surface_image(*fringe, 33, textures) != mask) {
                        return {};
                    }
                    const auto &state = *fringe->shader.raster;
                    words = surface_constants(*fringe);
                    if (little<std::uint64_t>(state.packed, 0) != (std::uint64_t{raster} << 56) ||
                        hex_bytes(state.packed.subspan(8, 17)) != "21ffff0038003844ff000000030501050f" ||
                        hex_bytes(state.profiles) != transparent_profiles ||
                        hex_bytes(state.samplers) !=
                            "c000f04100000000c098f04100000000d000f04100000000d002f041000000005200004100000000d200f041000000001202f04000000000d202f041000000005200005300000000" ||
                        words.size() != 80 || surface_constants(surface).size() != 80 ||
                        !std::ranges::equal(words.first(76), surface_constants(surface).first(76)) ||
                        (!card && !std::ranges::equal(words.last(4), surface_constants(*depth).first(4)))) {
                        return {};
                    }
                }
                material::InstanceDesc result;
                result.algorithm = rigid_lash ? "bf.rigid_lashes"
                    : simple_hair             ? "bf.hair_simple"
                    : hair                    ? "bf.hair"
                                              : "bf.lashes";
                result.state.two_sided = true;
                result.params.emplace("draw_flags",
                    std::vector<std::uint32_t>{raster | (card ? 0x100u : 0u) | (surface.float_position ? 0x1000u : 0u) |
                        (surface.card_float_uv ? 0x4000u : 0u) | (simple_hair ? 0u : 0x2000u) |
                        (surface.four_weights ? 0x8000u : 0u) | (surface.mirrored ? 0x200u : 0u)});
                result.params.emplace("surface_words", shader_words(surface_constants(surface)));
                result.params.emplace("lod_word", shader_words(surface.instance_fields.front().value));
                if (hair) {
                    result.params.emplace("transparent_edges", std::vector<std::uint32_t>{forward ? 1u : 0u});
                }
                if (!simple_hair) {
                    result.params.emplace(
                        "coverage_word", forward ? shader_words(words.last(4)) : std::vector<std::uint32_t>{0});
                    if (!hair) {
                        result.textures.emplace("t32", material::TextureRef{*direction});
                    }
                }
                result.textures.emplace(simple_hair ? "t32" : "t33", material::TextureRef{*mask});
                return result;
            }
            const bool standard_eye = surface.vertex_entry == "standardEyeVertex";
            const bool rigid_eye = surface.vertex_entry == "rigidEyeVertex";
            const bool eye = rigid_eye || standard_eye || surface.vertex_entry == "eyeVertex";
            const bool rigid_part = surface.vertex_entry == "rigidFacePartVertex";
            if (rigid_part || eye || surface.vertex_entry == "facePartVertex") {
                if (depth == selections.end() || motion == selections.end() ||
                    depth->vertex_entry !=
                        (rigid_eye || rigid_part ? "preSkinDepth"
                                : eye            ? "eyeDepth"
                                                 : "faceDepth") ||
                    motion->vertex_entry !=
                        (rigid_eye || rigid_part ? "preSkinMotion"
                                : eye            ? "eyeMotion"
                                                 : "faceMotion") ||
                    !depth->shader.stage_digests[1].empty() || motion->pixel_entry != "motionVectors" ||
                    !matches_raster(surface, raster, "14181d1c0a0c0c0000060100", 0x37, 0) ||
                    !matches_raster(*depth, raster, "140000000000000000000100", 0x37, 0xfc18bf800000ull) ||
                    !matches_raster(*motion, raster, "142200000000000000010100", 0x11, 0) ||
                    !paired_shadow(*depth, selections, textures) ||
                    hex_bytes(surface.shader.raster->samplers) != "c098f04100000000") {
                    return {};
                }
                material::InstanceDesc result;
                result.algorithm = rigid_part ? "bf.rigid_face_part"
                    : rigid_eye               ? "bf.rigid_eye"
                    : standard_eye            ? "bf.standard_eye"
                    : eye                     ? "bf.eye"
                                              : "bf.face_part";
                result.state.two_sided = surface.shader.raster->cull == 0;
                result.params.emplace(
                    "draw_flags", std::vector<std::uint32_t>{raster | 0x1000u | (surface.mirrored ? 0x200u : 0u)});
                result.params.emplace("surface_words", shader_words(surface_constants(surface)));
                std::vector<std::uint32_t> words(standard_eye ? 24u : eye ? 40u : 20u);
                for (const auto &field : surface.instance_fields) {
                    if (field.source == "depot" || field.source == "lod_index") {
                        for (std::size_t i = 0; i < field.width; i += 4) {
                            words[(field.offset + i) / 4] = little<std::uint32_t>(field.value, i);
                        }
                    }
                }
                result.params.emplace("instance_words", std::move(words));
                for (std::uint32_t slot = 32; slot < (standard_eye ? 38u : eye ? 41u : 35u); ++slot) {
                    const auto image = surface_image(surface, slot, textures);
                    if (!image) {
                        return {};
                    }
                    result.textures.emplace(std::format("t{}", slot), material::TextureRef{*image});
                }
                return result;
            }
            if (surface.vertex_entry == "skinBlade" && surface.pixel_entry == "bladeGBuffer") {
                if (depth == selections.end() || motion == selections.end() || depth->vertex_entry != "bladeDepth" ||
                    !depth->shader.stage_digests[1].empty() || motion->vertex_entry != "bladeMotion" ||
                    motion->pixel_entry != "motionVectors" ||
                    !matches_raster(surface, raster, "14181d1c0a0c000000050100", 0x37, 0) ||
                    !matches_raster(*depth, raster, "140000000000000000000100", 0x37, 0xfc18bf800000ull) ||
                    !matches_raster(*motion, raster, "142200000000000000010100", 0x11, 0) ||
                    hex_bytes(surface.shader.raster->samplers) != "c098f04100000000" ||
                    std::ranges::find(selections, 0xff5aa8a0b550497full, &ShaderSelection::technique) !=
                        selections.end()) {
                    return {};
                }
                const auto constants = surface_constants(surface);
                const auto compact = surface_constants(*depth);
                if (constants.size() != 352 || compact.size() != 48 ||
                    !std::ranges::equal(compact, surface_constants(*motion)) ||
                    !std::ranges::equal(compact.first(16), constants.subspan(244, 16)) ||
                    !std::ranges::equal(compact.subspan(16, 28), constants.subspan(268, 28))) {
                    return {};
                }
                // 6bebb7f4 与 0a8565d9 的当前帧弯曲、旋转来自同一对 Depot 字段。
                for (auto offset : {116u, 396u}) {
                    const auto original = std::ranges::find_if(surface.instance_fields, [&](const auto &v) {
                        return v.offset == offset;
                    });
                    if (original == surface.instance_fields.end()) {
                        return {};
                    }
                    for (const auto *input : {&depth->instance_fields[offset == 116 ? 0 : 4],
                             &motion->instance_fields[offset == 116 ? 0 : 5]}) {
                        if (!std::ranges::equal(input->identity, original->identity) ||
                            !std::ranges::equal(input->value, original->value)) {
                            return {};
                        }
                    }
                }
                const auto &collections = surface.shader.collections;
                const auto global =
                    std::ranges::find(collections, global_color_collection, &ExpressionShader::Collection::key);
                if (global == collections.end() || global->table.space || global->table.register_base != 2 ||
                    global->base.size() != 528) {
                    return {};
                }
                material::InstanceDesc result;
                result.algorithm = "bf.blade";
                result.state.two_sided = surface.shader.raster->cull == 0;
                result.params.emplace(
                    "draw_flags", std::vector<std::uint32_t>{raster | 0x400u | (surface.mirrored ? 0x200u : 0u)});
                result.params.emplace("surface_words", shader_words(constants));
                result.params.emplace("collection_words", shader_words(global->base));
                std::vector<std::uint32_t> words(136);
                for (const auto &field : surface.instance_fields) {
                    if (field.source == "depot") {
                        std::ranges::copy(shader_words(field.value), words.begin() + field.offset / 4);
                    }
                }
                result.params.emplace("blade_words", std::move(words));
                result.params.emplace("motion_words",
                    std::vector<std::uint32_t>{little<std::uint32_t>(motion->instance_fields[6].value, 0),
                        little<std::uint32_t>(motion->instance_fields[1].value, 0),
                        0,
                        0});
                for (auto slot : {1u, 32u, 33u, 34u, 35u, 36u, 37u, 38u, 39u, 40u}) {
                    const auto image = surface_image(surface, slot, textures);
                    if (!image) {
                        return {};
                    }
                    result.textures.emplace(std::format("t{}", slot), material::TextureRef{*image});
                }
                // 6bebb7f4 的当前帧形变已与表面和运动核对，深度绘制复用同一 skinBlade 位置。
                camera_depth = BundleMaterials::CameraDepth::paired;
                return result;
            }
            const bool normal_decal = surface.pixel_entry == "normalDecalGBuffer";
            const bool color_decal = surface.pixel_entry == "colorDecalGBuffer";
            const bool ground_decal = surface.pixel_entry == "groundDecalGBuffer";
            if (normal_decal || ground_decal || color_decal || surface.pixel_entry == "decalGBuffer") {
                // 22e9bcaf：7eb3bd44 只写 B、RGB、G，4269d27e 写 RGB、RGB、GB。
                const auto &state = *surface.shader.raster;
                if ((raster & 0xf7) != 0x14 || hex_bytes(state.packed.first(7)) != "cdcccc3dc80000" ||
                    hex_bytes(state.packed.subspan(8, 12)) != "3508000032003244ff000000" ||
                    hex_bytes(state.profiles) != "14181d1c0000000000030100" ||
                    hex_bytes(state.blend(0)) != (color_decal ? "0305010504" : "0305010507") ||
                    hex_bytes(state.blend(1)) != (normal_decal ? "0205010500" : "0305010507") ||
                    hex_bytes(state.blend(2)) !=
                        (normal_decal         ? "0205010500"
                                : color_decal ? "0305010502"
                                              : "0305010506") ||
                    hex_bytes(state.samplers) !=
                        (ground_decal ? "0000f04000000000c098f04100000000d29af04100000000" : "c098f04100000000")) {
                    return {};
                }
                material::InstanceDesc result;
                result.algorithm = normal_decal ? "bf.normal_decal"
                    : ground_decal              ? "bf.ground_decal"
                    : color_decal               ? "bf.color_decal"
                                                : "bf.decal";
                if (!ground_decal) {
                    result.params.emplace("static_surface",
                        std::vector<std::uint32_t>{surface.vertex_entry == "skinDecal" ? 2u
                                : surface.vertex_entry == "staticDecal"                ? 1u
                                                                                       : 0u});
                }
                result.params.emplace("surface_words", shader_words(surface_constants(surface)));
                result.params.emplace("draw_flags",
                    std::vector<std::uint32_t>{
                        raster | 0x100u | (surface.mirrored ? 0x200u : 0u) | (surface.float_position ? 0x1000u : 0u)});
                for (std::uint32_t slot = 32; slot <= (ground_decal                         ? 32u
                                                              : color_decal || normal_decal ? 34u
                                                                                            : 35u);
                    ++slot) {
                    const auto image = surface_image(surface, slot, textures);
                    if (!image) {
                        return {};
                    }
                    result.textures.emplace(std::format("t{}", slot), material::TextureRef{*image});
                }
                // 22e9 只读取已有深度。类别 3 不足以证明还有一个写深度的程序。
                if (selections.size() == 1 && surface.technique == 0x22e9bcaf4a01760bull && state.depth_test &&
                    !state.depth_write && state.depth_compare == 6) {
                    camera_depth = BundleMaterials::CameraDepth::decal_only;
                }
                return result;
            }
            const bool projected_view = draw_projection(surface);
            if (response_character &&
                (projected_view !=
                        (surface.shader.stage_digests[1] ==
                            "6bfe80b1a926330800d5044310f9fc159249c884f8f4d53173eb01597a2dae94") ||
                    surface.vertex_entry != "skinResponseCharacter" || depth != selections.end())) {
                return {};
            }
            if ((weapon && !array_weapon &&
                    projected_view !=
                        (surface.shader.stage_digests[1] ==
                            "d0f31541b9b8626849e3ad96a5805d4104dce5ec918224b270e0a97d0f728dfc")) ||
                (signal &&
                    projected_view !=
                        (surface.shader.stage_digests[1] ==
                            "efbd837a7b280269ad4af6510b807ac051aad2ade6d6097046f27af15f89cdc4")) ||
                (array_weapon &&
                    projected_view !=
                        (surface.shader.stage_digests[1] ==
                            "8df5b8eece9b30d33d589aa843311d40be7193ca4ffee38205b75551b5e44331"))) {
                return {};
            }
            const bool static_lens = surface.vertex_entry == "staticLens" && surface.pixel_entry == "lensGBuffer";
            const bool projected_lens = surface.vertex_entry == "skinLens" && surface.pixel_entry == "lensGBuffer" &&
                (surface.shader.stage_digests[0] ==
                        "42fe95fe50d5dbc9eaedd4a21135e66aa2037a1f5e06f32815f0beb6e6ec4fb9" ||
                    surface.shader.stage_digests[0] ==
                        "907abcbe60236d9767190794f25f2c1c969da6c966e3f95b133947d212d214d6");
            if (projected_view && !patch && !compact_body && !response_character && !weapon && !signal && !optical &&
                !static_lens && !projected_lens && !gauges && !reticle &&
                (surface.vertex_entry != (wind_character ? "skinWindCharacter" : "skinCharacter") ||
                    surface.shader.stage_digests[1] !=
                        (wind_character ? "572ca03fab7cff5aac25cabf5d3a4513dbfec20ea452498cb137d3c871c81ac5"
                                        : "499f8a878b2e2e62846e470a925a7de8367ee1bfbf1d496b8152798db95a81a4"))) {
                return {};
            }
            const bool equal_depth = surface.shader.raster->packed[8] == 0x17;
            // 8e2c1884 和 3e7779d3 可配独立遮罩深度，表面比较由所选排列决定。
            if (optical && (!equal_depth || depth != selections.end())) {
                return {};
            }
            const bool separate_equal =
                (projected_view || weapon || optical) && depth == selections.end() && equal_depth;
            if ((!coating && !bands && !separate_equal &&
                    (direct_uv4 || patch || masked_body || masked_character || vehicle || radial_layer || wind ||
                        leaf || tint_mask || (tint && !fixed_packed) || opaque_mask_tint || height_pair || atlas) !=
                        equal_depth) ||
                (motion == selections.end() || motion->float_position != surface.float_position ||
                    projected_view != draw_projection(*motion) ||
                    (wind_character && motion->four_weights != four_weights)) ||
                !matches_raster(surface,
                    raster,
                    (paint || face || patch) ? "14181d1c0a0c0c0000060100" : "14181d1c0a0c000000050100",
                    equal_depth ? 0x17 : 0x37,
                    0) ||
                (!matches_raster(*motion, raster, "142200000000000000010100", 0x11, 0) ||
                    motion->vertex_entry !=
                        (rigid_face    ? "preSkinMotion"
                                : face ? "faceMotion"
                                : edge ? "edgeMotion"
                                : matrix_uv4 || fixture_matrix || matrix_layered || matrix_layers || matrix_vehicle ||
                                    matrix_prop
                                ? "matrixMotion"
                                : static_rotor                               ? "staticRotorMotion"
                                : rotor || rotor_projected || rotor_weighted ? "rotorMotion"
                                : radial_layer                               ? "radialMotion"
                                : wind_character                             ? "skinWindMotion"
                                : four_weights                               ? "skinMotion"
                                : skin_surface || eight_vehicle              ? "skinEightMotion"
                                : static_character || static_lens || static_weapon || static_leaf || static_vehicle
                                ? "staticMotion"
                                : rigid_vehicle ? "rigidMotion"
                                : skin_array || skin_layered || skin_uv4 || skin_tint || body || signal || gauges ||
                                    lens || weapon
                                ? "skinMotion"
                                : matrix_wind_plant                                 ? "matrixWindPlantMotion"
                                : matrix_plant                                      ? "matrixPlantMotion"
                                : ground_stem                                       ? "groundStemMotion"
                                : rigid_leaf || surface.vertex_entry == "rigidStem" ? "rigidLeafMotion"
                                : grass                                             ? "grassMotion"
                                : sway_leaf                                         ? "swayLeafMotion"
                                : surface.vertex_entry == "windLeaf"                ? "windLeafMotion"
                                : surface.vertex_entry == "fixedLeaf"               ? "fixedLeafMotion"
                                : part_plant                                        ? "partPlantMotion"
                                : plant && surface.vertex_entry != "staticStem"     ? "plantMotion"
                                : wind                                              ? "clothMotion"
                                : wind_part || wind_part_layered                    ? "windPartMotion"
                                : wind_uv4 || wind_layers                           ? "windLayerMotion"
                                : part_cable                                        ? "partCableMotion"
                                : static_cable                                      ? "staticCable72Motion"
                                : wind_cable                                        ? "windCableMotion"
                                : separate                                          ? "staticMotion"
                                                                                    : "rigidMotion") ||
                    motion->pixel_entry != "motionVectors")) {
                return {};
            }
            const bool independent = depth == selections.end();
            // c4139e7c 的位置流也由同一区段的 71bb8464 预深度和阴影排列读取。
            const bool static_layered_depth =
                surface.vertex_entry == "staticLayered" && surface.pixel_entry == "layeredGBuffer";
            if (sway_leaf) {
                // 运动的 +0 对应表面 +12。同区段深度也要核对选择字段，独立深度持有自己的 cb1。
                const auto words = surface_constants(surface);
                const auto history = surface_constants(*motion);
                if (words.size() != 80 || history.size() != 16 ||
                    little<std::uint32_t>(words, 12) != little<std::uint32_t>(history, 0) ||
                    std::ranges::find(selections, 0xff5aa8a0b550497full, &ShaderSelection::technique) !=
                        selections.end()) {
                    return {};
                }
                if (!independent) {
                    const auto mask = surface_constants(*depth);
                    if (depth->vertex_entry != "swayLeafDepth" || depth->pixel_entry != "swayLeafCoverage" ||
                        !matches_raster(*depth, raster, "140000000000000000000100", 0x37, 0) ||
                        hex_bytes(depth->shader.raster->samplers) != "c000f04100000000" || mask.size() != 16 ||
                        little<std::uint32_t>(words, 12) != little<std::uint32_t>(mask, 0)) {
                        return {};
                    }
                }
            } else if (independent) {
                if (face || wind || wind_cable ||
                    (masked_body && !rigid_vehicle && !projected_view && surface.vertex_entry != "skinVehicle") ||
                    std::ranges::find(selections, 0xff5aa8a0b550497full, &ShaderSelection::technique) !=
                        selections.end()) {
                    return {};
                }
            } else if (rigid_scroll) {
                // 31876bb4 的速度、开关和 t33 来自表面相同字段，t32 和 UV 选择由深度独立持有。
                const auto mask = surface_constants(*depth);
                const auto words = surface_constants(surface);
                if (selections.size() != 4 || depth->vertex_entry != "rigidScrollDepth" ||
                    depth->pixel_entry != "dualScrollCoverage" || depth->float_position != surface.float_position ||
                    !matches_raster(*depth, raster, "140000000000000000000100", 0x37, 0) ||
                    hex_bytes(depth->shader.raster->samplers) != "c098f04100000000" || mask.size() != 16 ||
                    words.size() != 528 || !std::ranges::equal(mask.first(8), words.subspan(356, 8)) ||
                    !std::ranges::equal(mask.subspan(8, 4), words.subspan(376, 4)) ||
                    surface_image(*depth, 33, textures) != surface_image(surface, 34, textures) ||
                    !paired_shadow(*depth, selections, textures)) {
                    return {};
                }
            } else if (masked_coating) {
                // ee44c4d3 从 68 字节记录的 +16 读取 t4；f37b827b 的 t32 独立于表面六张图。
                if (!equal_depth || surface.float_position || depth->float_position ||
                    depth->vertex_entry != "coatingMaskDepth" || depth->pixel_entry != "maskCoverage" ||
                    !matches_raster(*depth, raster, "140000000000000000000100", 0x37, 0) ||
                    hex_bytes(depth->shader.raster->samplers) != "c098f04100000000" ||
                    std::ranges::find(selections, 0xff5aa8a0b550497full, &ShaderSelection::technique) !=
                        selections.end()) {
                    return {};
                }
            } else if (paint && surface.vertex_entry == "staticPaint") {
                // 721c77ae 与 71bb8464 共用静态位置。2a1d 只有相机深度，ef98 的双颜色输出不是阴影。
                if (depth->vertex_entry != "staticDepth" || !depth->pixel_entry.empty() ||
                    !depth->material_bindings.empty() || depth->float_position != surface.float_position ||
                    !matches_raster(*depth, raster, "140000000000000000000100", 0x37, 0xfc18bf800000ull) ||
                    std::ranges::find(selections, 0xff5aa8a0b550497full, &ShaderSelection::technique) !=
                        selections.end()) {
                    return {};
                }
            } else if (fixed_normal) {
                // 46c73cec / b8793385 与表面共用 t4、t10，深度 t32 对应表面法线贴图的 alpha。
                if (surface.vertex_entry != "rigidTintLayer" || depth->vertex_entry != "tintMaskDepth" ||
                    depth->pixel_entry != "alphaCoverage" || depth->float_position != surface.float_position ||
                    !matches_raster(*depth, raster, "140000000000000000000100", 0x37, 0) ||
                    hex_bytes(depth->shader.raster->samplers) != "c098f04100000000" ||
                    !surface_image(*depth, 32, textures) ||
                    surface_image(*depth, 32, textures) != surface_image(surface, 32, textures) ||
                    !paired_shadow(*depth, selections, textures)) {
                    return {};
                }
            } else if (static_vehicle || rigid_vehicle || vehicle || wind_uv4 || wind_layers || matrix_layers ||
                skin_layered || skin_uv4 || matrix_uv4 || fixture_matrix || matrix_layered || matrix_vehicle || tint ||
                paint || panel || coating || (separate && !uv4 && !cable && !static_layered_depth) ||
                depth->float_position != surface.float_position ||
                !matches_raster(*depth,
                    raster,
                    "140000000000000000000100",
                    0x37,
                    wind || masked_body || masked_character ? 0 : 0xfc18bf800000ull) ||
                depth->vertex_entry !=
                    (rigid_face                            ? "preSkinDepth"
                            : face                         ? "faceDepth"
                            : masked_character             ? "maskedCharacterDepth"
                            : skin_surface                 ? "skinSurfaceDepth"
                            : masked_body                  ? "vehicleMaskDepth"
                            : body                         ? "vehicleDepth"
                            : wind                         ? "clothDepth"
                            : part_cable                   ? "partCableDepth"
                            : static_cable                 ? "staticCable72Depth"
                            : wind_cable                   ? "windCableDepth"
                            : separate || static_character ? "staticDepth"
                                                           : "rigidDepth") ||
                (body ? ((masked_body ? !vehicle_coverage(*depth, surface, textures)
                                      : !depth->material_bindings.empty()) ||
                            std::ranges::find(selections, 0xff5aa8a0b550497full, &ShaderSelection::technique) !=
                                selections.end())
                      : !paired_shadow(*depth, selections, textures)) ||
                (masked_character &&
                    (depth->pixel_entry != "maskedCharacterCoverage" ||
                        !std::ranges::equal(
                            surface_constants(*depth).first(8), surface_constants(surface).subspan(60, 8)) ||
                        !std::ranges::equal(
                            surface_constants(*depth).subspan(16, 4), surface_constants(surface).subspan(96, 4)) ||
                        surface_image(*depth, 32, textures) != surface_image(surface, 37, textures) ||
                        surface_image(*depth, 33, textures) != surface_image(surface, 38, textures) ||
                        surface_image(*depth, 34, textures) != surface_image(surface, 42, textures))) ||
                (!masked_body && !masked_character &&
                    (wind ? depth->pixel_entry != "depthCoverage" : !depth->shader.stage_digests[1].empty()))) {
                return {};
            }
            // 仅在对应分支核对过选叶、位置流、光栅状态和实际覆盖输入后，才承认同区段相机深度。
            // 72 字节电缆的部件位图来自 t8，普通四组 UV 的部件位图来自 t10。
            const bool rigid_uv4_depth = !surface.float_position &&
                ((surface.vertex_entry == "rigidIntactUV4" && surface.pixel_entry == "intactUV4") ||
                    (surface.vertex_entry == "rigidLayeredUV4" && surface.pixel_entry == "layeredUV4"));
            if (!independent &&
                ((body && surface.vertex_entry == "skinVehicle") || part_cable || static_cable || rigid_uv4_depth ||
                    rigid_scroll || fixed_normal || masked_coating ||
                    (paint && surface.vertex_entry == "staticPaint"))) {
                camera_depth = BundleMaterials::CameraDepth::paired;
            }
            const auto samplers = surface.shader.raster->samplers;
            if (ground_stem) {
                // ddf92429 与 ede343b5 使用同一组贴地参数，运动排列将其连续打包。
                const auto words = surface_constants(surface);
                const auto history = surface_constants(*motion);
                if (!independent || hex_bytes(samplers) != "0000f04000000000c098f04100000000" ||
                    hex_bytes(motion->shader.raster->samplers) != "0000f04000000000" || words.size() != 64 ||
                    history.size() != 16 || !std::ranges::equal(words.subspan(12, 4), history.first(4)) ||
                    !std::ranges::equal(words.subspan(32, 12), history.subspan(4))) {
                    return {};
                }
            } else if (wind_cable || height_black || slot_independent) {
                if (!samplers.empty()) {
                    return {};
                }
            } else if (face) {
                if (hex_bytes(samplers) != (standard_face ? "c098f04100000000" : "0000f04000000000c098f04100000000")) {
                    return {};
                }
            } else if (body) {
                if (hex_bytes(samplers) != "c098f04100000000c298f04100000000") {
                    return {};
                }
            } else if (timer || patch) {
                if (!independent || hex_bytes(samplers) != "c098f04100000000d298f04100000000") {
                    return {};
                }
            } else if (rigid_glazed || glazed || display || height_layer) {
                if (hex_bytes(samplers) != "c098f04100000000") {
                    return {};
                }
            } else if (local_blend) {
                if (hex_bytes(samplers) != "c000f04100000000c098f04100000000d202f04100000000") {
                    return {};
                }
            } else if (ground_blend) {
                if (hex_bytes(samplers) !=
                    "0000f04000000000c000f04100000000c098f04100000000d202f04100000000d29af04100000000") {
                    return {};
                }
            } else if (facade) {
                const auto surface_data = surface_constants(surface);
                if (!independent || hex_bytes(samplers) != "c098f04100000000" || surface_data.size() != 32) {
                    return {};
                }
                // 8b716e2e %85..166。布局 5 至 7 的分区全零，不发布无效的求交结果。
                if (little<std::uint32_t>(surface_data, 12)) {
                    const auto layout_index = little<std::uint32_t>(surface_data, 16);
                    if ((layout_index >= 5 && layout_index <= 7) || layout_index > 12) {
                        return {};
                    }
                }
            } else if (backdrop) {
                if (!independent || hex_bytes(samplers) != "c090f04100000000c098f04100000000d098f04100000000") {
                    return {};
                }
            } else if (projected_mask || projected_mask_array) {
                if (hex_bytes(samplers) != "c000f04100000000c098f04100000000") {
                    return {};
                }
            } else if (intact_uv4 || intact_layered) {
                if (samplers.size() != 32 || little<std::uint64_t>(samplers, 0) != 0x41f000c0u ||
                    little<std::uint64_t>(samplers, 8) != 0x41f098c0u ||
                    little<std::uint64_t>(samplers, 16) != 0x41f098d2u ||
                    little<std::uint64_t>(samplers, 24) != 0x41f002d2u) {
                    return {};
                }
            } else if (array_projected) {
                if (samplers.size() != 24 || little<std::uint64_t>(samplers, 0) != 0x41f000c0u ||
                    little<std::uint64_t>(samplers, 8) != 0x41f090c0u ||
                    little<std::uint64_t>(samplers, 16) != 0x41f098c0u) {
                    return {};
                }
            } else if (selector_layer) {
                if (samplers.size() != 16 || little<std::uint64_t>(samplers, 0) != 0x41f000c0u ||
                    little<std::uint64_t>(samplers, 8) != 0x41f098c0u) {
                    return {};
                }
            } else if (intact && !rotor_projected) {
                if (samplers.size() != 32 || little<std::uint64_t>(samplers, 0) != 0x41f000c0u ||
                    little<std::uint64_t>(samplers, 8) != 0x41f090c0u ||
                    little<std::uint64_t>(samplers, 16) != 0x41f098c0u ||
                    little<std::uint64_t>(samplers, 24) != 0x41f002d2u) {
                    return {};
                }
            } else if (rotor || rotor_projected || rotor_weighted) {
                // 8b88bd6d 将旋转字段后移 672 字节，通道与速率相距 16 字节。
                // 6cfc7d0c 与 6a322983 的轴和中心排列相反，时间来源和速度必须一致。
                const auto words = surface_constants(surface);
                const auto history = surface_constants(*motion);
                if (!independent ||
                    words.size() !=
                        (rotor_projected         ? 1328u
                                : rotor_weighted ? 640u
                                                 : 560u) ||
                    history.size() != 48 ||
                    hex_bytes(samplers) !=
                        (rotor_weighted           ? "c000f04100000000c098f04100000000d298f04100000000"
                                : rotor_projected ? "c000f04100000000c090f04100000000c098f04100000000d202f04100000000"
                                                  : "c098f04100000000d298f04100000000")) {
                    return {};
                }
                const auto rotation = words.subspan(rotor_projected ? 672 : rotor_weighted ? 96 : 0);
                if (little<std::uint32_t>(rotation, 288) ||
                    !std::ranges::equal(rotation.subspan(292, 12), history.first(12)) ||
                    !std::ranges::equal(rotation.subspan(288, 4), history.subspan(12, 4)) ||
                    !std::ranges::equal(rotation.subspan(276, 12), history.subspan(16, 12)) ||
                    !std::ranges::equal(rotation.subspan(304, 4), history.subspan(28, 4)) ||
                    !std::ranges::equal(rotation.subspan(320, 4), history.subspan(32, 4))) {
                    return {};
                }
            } else if (radial_layer) {
                const auto words = surface_constants(surface);
                const auto history = surface_constants(*motion);
                // 9f48d131 不含两行表面覆盖参数。两种布局按各自的变形中心起点逐字核对历史。
                const std::size_t center = radial_detail ? 16 : 48;
                if (!independent || surface.vertex_entry != (radial_detail ? "radialDetail" : "radialSurface") ||
                    words.size() != (radial_detail ? 128u : 224u) || history.size() != 32 ||
                    little<std::uint32_t>(words, center + 44) != 0 || samplers.size() != 8 ||
                    little<std::uint64_t>(samplers, 0) != 0x41f098c0u ||
                    !std::ranges::equal(surface.instance_fields.front().value, motion->instance_fields.front().value) ||
                    !std::ranges::equal(history.first(16), words.subspan(center, 16)) ||
                    !std::ranges::equal(history.subspan(16, 4), words.subspan(center + 28, 4)) ||
                    !std::ranges::equal(history.subspan(20), words.subspan(center + 40, 12))) {
                    return {};
                }
            } else if (grass) {
                const auto words = surface_constants(surface);
                const auto history = surface_constants(*motion);
                if (!independent || words.size() != 96 || history.size() != 16 ||
                    little<std::uint32_t>(words, 12) != little<std::uint32_t>(history, 0) ||
                    hex_bytes(samplers) != "0000f04000000000c098f04100000000d29af04100000000") {
                    return {};
                }
            } else if (ground_base) {
                if (samplers.size() != 16 || little<std::uint64_t>(samplers, 0) != 0x40f00000u ||
                    little<std::uint64_t>(samplers, 8) != 0x41f09ad2u) {
                    return {};
                }
            } else if (tint_detail || mask_tint || ground_layer || (ground_masked_detail && !colour_mask_uv2) ||
                ground_uv2 || ground_local || ground_local_mask) {
                if (surface_constants(surface).size() !=
                        (tint_detail                ? 176u
                                : ground_pair       ? 80u
                                : ground_local_mask ? 208u
                                : ground_local      ? 224u
                                : compact_tint      ? 64u
                                : mask_tint         ? 160u
                                                    : 128u) ||
                    samplers.size() != 24 || little<std::uint64_t>(samplers, 0) != 0x40f00000u ||
                    little<std::uint64_t>(samplers, 8) != 0x41f098c0u ||
                    little<std::uint64_t>(samplers, 16) != 0x41f09ad2u) {
                    return {};
                }
            } else if (ground_detail || ground_mask || ground_dual || ground_colour_uv2 || colour_mask_uv2) {
                if (surface_constants(surface).size() !=
                        (ground_dual_uv2                               ? 192u
                                : ground_dual_mask                     ? 272u
                                : ground_dual                          ? 288u
                                : ground_colour_uv2 || colour_mask_uv2 ? 160u
                                                                       : 256u) ||
                    samplers.size() != 32 || little<std::uint64_t>(samplers, 0) != 0x40f00000u ||
                    little<std::uint64_t>(samplers, 8) != 0x41f098c0u ||
                    little<std::uint64_t>(samplers, 16) != 0x41f00252u ||
                    little<std::uint64_t>(samplers, 24) != 0x41f09ad2u) {
                    return {};
                }
            } else if (terrain_detail || terrain_uv2) {
                if (samplers.size() != 24 || little<std::uint64_t>(samplers, 0) != 0x40f00000u ||
                    little<std::uint64_t>(samplers, 8) != 0x41f098c0u ||
                    little<std::uint64_t>(samplers, 16) != 0x41f00252u) {
                    return {};
                }
            } else if (reticle) {
                if (hex_bytes(samplers) != "c098f04100000000d202f04100000000d29af04100000000") {
                    return {};
                }
            } else if (direct_fixture) {
                if (hex_bytes(samplers) != "c000f04100000000c098f04100000000") {
                    return {};
                }
            } else if (weighted_uv4 || weighted || fixture) {
                if (samplers.size() != 24 || little<std::uint64_t>(samplers, 0) != 0x41f000c0u ||
                    little<std::uint64_t>(samplers, 8) != 0x41f098c0u ||
                    little<std::uint64_t>(samplers, 16) != 0x41f098d2u) {
                    return {};
                }
            } else if (optical) {
                if (!samplers.empty()) {
                    return {};
                }
            } else if (flight) {
                if (hex_bytes(samplers) != "c098f04100000000d298f04100000000") {
                    return {};
                }
            } else if (samplers.size() !=
                    (direct_uv4 || vehicle || cable || plant || coating || detail || rgb_layers || paired_maps ||
                                tint || atlas || character || signal || gauges || lens || weapon
                            ? 8u
                            : 16u) ||
                little<std::uint64_t>(samplers, 0) != (wind || projected ? 0x41f090c0u : 0x41f098c0u) ||
                (!direct_uv4 && !vehicle && !cable && !plant && !coating && !detail && !rgb_layers && !paired_maps &&
                    !tint && !atlas && !signal && !gauges && !lens && !weapon && !character &&
                    little<std::uint64_t>(samplers, 8) !=
                        (wind || projected       ? 0x41f098c0u
                                : paint || panel ? 0x41f09ad2u
                                                 : 0x41f098d2u))) {
                return {};
            }
            material::InstanceDesc result;
            const bool single = character && std::ranges::none_of(surface.instance_fields, [](const auto &field) {
                return field.source == "render_bones_address";
            });
            if (skin_surface && !independent &&
                (depth->four_weights != four_weights ||
                    (wind_character != std::ranges::any_of(depth->instance_fields, [](const auto &field) {
                return field.source == "wind_index";
            })))) {
                return {};
            }
            if (character && single != std::ranges::none_of(motion->instance_fields, [](const auto &field) {
                return field.source == "render_bones_address";
            })) {
                return {};
            }
            // 低字节保留原始 K[7]。第 8 位表示需要独立深度区段，第 9 位表示已选镜像排列，第 10、11 位分别表示仅相机深度、仅投影，第 12 位为 Float3 位置，第 13 位为表面深度相等比较，第 14 位表示单骨骼表，第 15 位表示人物或面罩只读取第一组权重，第 16 位表示 cb0 含投影。
            result.params.emplace("draw_flags",
                std::vector<std::uint32_t>{raster |
                    (independent                                           ? 0x100u
                            : body || sway_leaf || paint || masked_coating ? 0x400u
                                                                           : 0u) |
                    (surface.mirrored ? 0x200u : 0u) | (surface.float_position ? 0x1000u : 0u) |
                    (equal_depth ? 0x2000u : 0u) | (single ? 0x4000u : 0u) | (four_weights ? 0x8000u : 0u) |
                    (projected_view ? 0x10000u : 0u)});
            result.state.two_sided = surface.shader.raster->cull == 0;
            if (constant_surface || height_black) {
                result.params.emplace("layer_program", std::vector<std::uint32_t>{matrix_prop ? 16u : 0u});
            }
            if (slot_independent) {
                if (!independent || selections.size() != 2 || !std::ranges::all_of(selections, [](const auto &item) {
                    return item.shader.sets[0].empty() && item.material_bindings.empty();
                })) {
                    return {};
                }
                result.algorithm = constant_surface ? "bf.constant_surface" : "bf.uv_split";
                return result;
            }
            result.algorithm = rigid_glazed ? "bf.rigid_glazed"
                : glazed                    ? "bf.glazed"
                : timer                     ? "bf.timer"
                : rigid_standard            ? "bf.rigid_standard_face"
                : standard_face             ? "bf.standard_face"
                : rigid_face                ? "bf.rigid_face"
                : face                      ? "bf.face"
                : radial_detail             ? "bf.radial_detail"
                : radial_layer              ? "bf.radial_layer"
                : local_blend               ? "bf.local_blend"
                : blend_uv2                 ? "bf.ground_blend_uv2"
                : ground_blend              ? "bf.ground_blend"
                : ground_base               ? "bf.ground_base"
                : ground_layer              ? "bf.ground_layer"
                : compact_tint              ? "bf.compact_tint"
                : mask_tint                 ? "bf.mask_tint"
                : rgb_layers                ? "bf.rgb_layers"
                : body                      ? "bf.vehicle_body"
                : vehicle                   ? "bf.vehicle_tint"
                : wind_cable                ? "bf.wind_cable"
                : cable                     ? "bf.cable"
                : height_black              ? "bf.height_black"
                : height_pair               ? "bf.height_pair"
                : packed_pair               ? "bf.packed_pair"
                : scaled                    ? "bf.scaled_tint"
                : wind_part                 ? "bf.wind_intact_uv4"
                : matrix_intact             ? "bf.matrix_intact_uv4"
                : facade                    ? "bf.facade"
                : backdrop                  ? "bf.backdrop"
                : projected_mask_array      ? "bf.projected_mask_array"
                : projected_mask            ? "bf.projected_mask"
                : wind_layers               ? "bf.wind_layered"
                : matrix_emissive           ? "bf.matrix_emissive_layered"
                : matrix_layers             ? "bf.matrix_layered"
                : matrix_layered            ? "bf.matrix_intact_layered"
                : intact_layered            ? "bf.intact_layered"
                : intact_uv4                ? "bf.intact_uv4"
                : height_layer              ? "bf.height_layer"
                : compact_display           ? "bf.compact_display"
                : display                   ? "bf.display"
                : fixture_matrix            ? "bf.matrix_fixture"
                : matrix_fixture            ? "bf.matrix_fixture_uv4"
                : wind_uv4                  ? "bf.wind_uv4"
                : skin_emissive             ? "bf.skin_emissive_layered"
                : skin_layered              ? "bf.skin_layered"
                : compact_skin_uv4          ? "bf.skin_compact_uv4"
                : skin_uv4                  ? "bf.skin_uv4"
                : matrix_uv4                ? "bf.matrix_uv4"
                : emissive_layered          ? "bf.emissive_layered"
                : emissive_uv4              ? "bf.emissive_uv4"
                : direct_fixture            ? "bf.direct_fixture"
                : fixture_uv4               ? "bf.fixture_uv4"
                : weighted_category_uv4     ? "bf.weighted_category_uv4"
                : weighted_uv4              ? "bf.weighted_uv4"
                : rotor_weighted            ? "bf.rotor_weighted"
                : rotor_projected           ? "bf.rotor_projected"
                : rotor                     ? "bf.rotor_uv4"
                : direct_uv4                ? "bf.direct_uv4"
                : rigid_scroll              ? "bf.rigid_scroll_uv4"
                : uv4                       ? "bf.layered_uv4"
                : fixture                   ? "bf.fixture"
                : matrix_weighted_mask      ? "bf.matrix_weighted_mask"
                : matrix_weighted           ? "bf.matrix_weighted"
                : weighted_category         ? "bf.weighted_category_one"
                : weighted                  ? "bf.weighted_layer"
                : coating_array             ? "bf.coating_array"
                : panel                     ? "bf.panel"
                : ground_stem               ? "bf.ground_stem"
                : volume_stem               ? "bf.volume_stem"
                : grass                     ? "bf.ground_grass"
                : sway_leaf                 ? (independent ? "bf.sway_leaf_surface" : "bf.sway_leaf")
                : billboard_leaf            ? "bf.billboard_leaf"
                : volume_leaf               ? "bf.volume_leaf"
                : plant                     ? (leaf ? "bf.leaf" : "bf.stem")
                : ground_local              ? "bf.ground_local"
                : ground_pair               ? "bf.ground_pair"
                : ground_uv2                ? "bf.ground_uv2"
                : ground_dual_uv2           ? "bf.ground_dual_uv2"
                : ground_colour_uv2         ? "bf.ground_colour_uv2"
                : colour_mask_uv2           ? "bf.ground_colour_mask_uv2"
                : ground_masked_detail      ? "bf.ground_masked_detail"
                : ground_local_mask         ? "bf.ground_local_mask"
                : ground_mask               ? "bf.ground_mask"
                : ground_detail             ? "bf.ground_detail"
                : terrain_uv2               ? "bf.terrain_uv2"
                : terrain_detail            ? "bf.terrain_detail"
                : compact_blend             ? "bf.compact_blend"
                : masked_blend              ? "bf.masked_blend"
                : ground_dual_mask          ? "bf.ground_dual_mask"
                : ground_dual               ? "bf.ground_dual_detail"
                : dual_detail               ? "bf.dual_detail"
                : tint_detail               ? "bf.tint_detail"
                : detail_layer              ? "bf.detail_layer"
                : detail                    ? "bf.detail"
                : selector_layer            ? "bf.selector_layer"
                : compact_array             ? "bf.compact_array"
                : array_projected           ? "bf.array_projected"
                : projected_layer           ? "bf.projected_layer"
                : intact_layer              ? "bf.intact_projected_layer"
                : intact                    ? "bf.intact_projected"
                : projected                 ? "bf.projected"
                : response_character        ? "bf.response_character"
                : patch                     ? "bf.patch"
                : masked_character          ? "bf.masked_character"
                : wind_character            ? "bf.wind_character"
                : character                 ? "bf.character"
                : array_weapon              ? "bf.weapon_array"
                : weapon                    ? "bf.weapon"
                : signal                    ? "bf.weapon_signal"
                : flight                    ? "bf.flight_gauges"
                : gauges                    ? "bf.gauges"
                : optical                   ? "bf.optical"
                : opaque_visor              ? "bf.opaque_visor"
                : lens                      ? (edge_reticle            ? "bf.edge_reticle"
                                                      : mapped_reticle ? "bf.mapped_reticle"
                                                      : reticle        ? "bf.reticle"
                                                                       : "bf.lens")
                : atlas                     ? "bf.atlas"
                : fixed_packed              ? "bf.fixed_packed_layer"
                : packed_layer              ? "bf.packed_layer"
                : offset_layer              ? "bf.offset_layer"
                : matrix_bands              ? "bf.matrix_tint_bands"
                : bands                     ? "bf.tint_bands"
                : tint_layer                ? "bf.tint_layer"
                : tint                      ? "bf.tint"
                : wind                      ? "bf.cloth"
                : paint                     ? "bf.paint"
                : masked_coating            ? "bf.masked_coating"
                : coating                   ? "bf.coating"
                                            : "bf.layered";
            if (!packed_pair) {
                auto words = shader_words(surface_constants(surface));
                if (intact_layered) {
                    // 71 行与 72 行布局只在尾部补齐上传容量。
                    words.resize(72 * 4);
                }
                result.params.emplace("surface_words", std::move(words));
            }
            if (wind_cable) {
                result.params.emplace("cable_layout",
                    std::vector<std::uint32_t>{part_cable ? 1u
                            : static_cable                ? 2u
                                                          : 0u});
                return result;
            }
            if (fixture) {
                const auto &fields = surface.instance_fields;
                auto fixture_words = shader_words(fields[2].value);
                const auto rgb = shader_words(fields[8].value);
                fixture_words.insert(fixture_words.end(), rgb.begin(), rgb.end());
                fixture_words.push_back(little<std::uint32_t>(fields[5].value, 0) ? 2u
                        : little<std::uint32_t>(fields[9].value, 0)               ? 1u
                                                                                  : 0u);
                result.params.emplace("fixture_source", std::move(fixture_words));
            }
            if (tint_detail) {
                // 3d2c0de4 %474..514。两个开关均关闭时，虚拟页颜色和标量不参与输出。
                const auto words = surface_constants(surface);
                if (little<std::uint32_t>(words, 84) || little<std::uint32_t>(words, 92)) {
                    result.algorithm = "bf.ground_tint_detail";
                }
            }
            if (mask_tint) {
                const auto words = surface_constants(surface);
                const auto offset = compact_tint ? 36u : 68u;
                if (little<std::uint32_t>(words, offset) || little<std::uint32_t>(words, offset + 8)) {
                    result.algorithm = compact_tint ? "bf.compact_ground_tint" : "bf.ground_tint";
                }
            }
            if (terrain_detail || terrain_uv2) {
                const auto words = surface_constants(surface);
                if (words.size() != (terrain_uv2 ? 144u : 240u)) {
                    return {};
                }
                const auto offset = terrain_uv2 ? 104u : 136u;
                const auto mode = little<std::uint32_t>(words, offset);
                // cdf9d0fc %205..321、91d5f4f5 %173..313。只有两条混色路径的结果依赖颜色页。
                if (little<std::uint32_t>(words, offset + 4) != 0 || (mode != 1 && mode != 2) ||
                    (mode == 2 && std::bit_cast<float>(little<std::uint32_t>(words, offset + 8)) == 0.0f)) {
                    result.algorithm = terrain_uv2 ? "bf.local_uv2" : "bf.local_detail";
                }
            }
            for (std::uint32_t slot = (detail && !tint_detail && !masked_blend && !compact_blend) || ground_blend ? 33
                                                                                                                  : 32;
                slot < (height_black || optical || ground_base                                                  ? 32u
                               : standard_face                                                                  ? 40u
                               : face                                                                           ? 49u
                               : radial_detail                                                                  ? 36u
                               : radial_layer                                                                   ? 39u
                               : compact_tint || rigid_glazed || ground_pair || ground_layer || compact_display ? 35u
                               : direct_fixture                                                                 ? 42u
                               : fixture_uv4 || weighted_uv4                                                    ? 44u
                               : intact_layered || blend_uv2                                                    ? 40u
                               : intact_uv4 || ground_blend                                                     ? 43u
                               : ground_dual_uv2 || emissive_layered || projected_mask_array || compact_blend   ? 39u
                               : ground_dual_mask                                                               ? 43u
                               : emissive_uv4 || dual_detail || masked_blend                                    ? 42u
                               : direct_uv4                                                                     ? 39u
                               : fixture || weighted || rotor_weighted || uv4                                   ? 41u
                               : (timer || rgb_layers || panel || selector_layer)                               ? 39u
                               : compact_array                                                                  ? 45u
                               : array_projected || body                                                        ? 48u
                               : (projected_layer || intact_layer)                                              ? 45u
                               : projected                                                                      ? 42u
                               : array_weapon                                                                   ? 44u
                               : response_character                                                             ? 40u
                               : patch                                                                          ? 41u
                               : masked_character                                                               ? 44u
                               : weapon || character                                                            ? 43u
                               : packed_layer || tint_layer || (bands && !matrix_bands)                         ? 37u
                               : mapped_reticle                                                                 ? 36u
                               : volume_leaf || facade || reticle                                               ? 35u
                               : vehicle || cable || leaf || atlas || paired_maps || tint || lens               ? 34u
                               : volume_stem || backdrop || projected_mask                                      ? 36u
                               : signal || plant || wind || height_layer                                        ? 35u
                               : tint_detail || ground_mask || flight                                           ? 41u
                               : detail_layer                                                                   ? 40u
                               : gauges || paint || (detail && !ground_masked_detail)                           ? 37u
                                                                                                                : 38u);
                ++slot) {
                if ((face && (slot == 33 || slot == 34)) || (patch && (slot == 37 || slot == 38)) ||
                    (character && !patch && (slot == 34 || slot == (masked_character ? 33u : 35u))) ||
                    ((intact_uv4 || intact_layered) && (slot == 36 || slot == 37))) {
                    continue;
                }
                const auto image = surface_image(surface, slot, textures);
                if (!image) {
                    return {};
                }
                result.textures.emplace(std::format("t{}", slot), material::TextureRef{*image});
            }
            if (rigid_scroll || masked_coating) {
                const auto image = surface_image(*depth, 32, textures);
                if (!image) {
                    return {};
                }
                result.textures.emplace("coverage", material::TextureRef{*image});
                if (rigid_scroll) {
                    result.params.emplace("coverage_words", shader_words(surface_constants(*depth)));
                }
            }
            if (sway_leaf && !independent) {
                const auto mask_image = surface_image(*depth, 32, textures);
                if (!mask_image) {
                    return {};
                }
                result.textures.emplace("coverage", material::TextureRef{*mask_image});
                result.params.emplace("coverage_words", shader_words(surface_constants(*depth)));
            }
            if (display) {
                result.params.emplace("static_surface", std::vector<std::uint32_t>{unsigned(static_display)});
                // b221e234 与 77b1b25c 共用图集选择，cb1 的参数块起点相差两行。
                const auto image = surface_image(surface, 1, textures);
                const auto words = surface_constants(surface);
                const unsigned control = compact_display ? 160 : 192;
                if (!image || words.size() != (compact_display ? 192 : 288) ||
                    little<std::int32_t>(words, control + 8) <= 0 || little<std::int32_t>(words, control + 12) <= 0) {
                    return {};
                }
                // 只接受关闭平移、分区、干扰、实例相位和高度修正的排列。
                for (auto offset : {56, 60, 64, 68, 128, 148, 180, 208}) {
                    if (little<std::uint32_t>(words, offset - (compact_display ? 32 : 0))) {
                        return {};
                    }
                }
                if ((!compact_display && little<std::uint32_t>(words, 224)) ||
                    little<std::uint32_t>(words, compact_display ? 188 : 280)) {
                    return {};
                }
                result.textures.emplace("t1", material::TextureRef{*image});
                std::vector<std::uint32_t> source(8);
                if (little<std::uint32_t>(words, control)) {
                    const auto &fields = surface.instance_fields;
                    if (fields[2].offset != 8 || !fixture_parameter(fields[2].source) || fields[2].value.size() != 16) {
                        return {};
                    }
                    source = shader_words(fields[2].value);
                    const auto rgb = shader_words(fields[7].value);
                    source.insert(source.end(), rgb.begin(), rgb.end());
                    source.push_back(little<std::uint32_t>(fields[8].value, 0));
                }
                result.params.emplace("fixture_source", std::move(source));
                return result;
            }
            if (cable || scaled || packed_pair || rgb_layers) {
                return result;
            }
            if (backdrop || vehicle || leaf || emissive_uv4 || emissive_layered) {
                const auto lighting = std::ranges::find(
                    surface.shader.collections, 0x2d37208ddba388e2ull, &ExpressionShader::Collection::key);
                if (lighting == surface.shader.collections.end() || lighting->table.register_base != 2 ||
                    lighting->table.space || lighting->base.size() != 80) {
                    return {};
                }
                result.params.emplace("lighting_words", shader_words(lighting->base));
            }
            if (backdrop) {
                return result;
            }
            if (wind) {
                const auto coverage = surface_constants(*depth);
                if (coverage.size() != 16 || surface_image(*depth, 32, textures) != result.textures.at("t33").image ||
                    !std::ranges::equal(depth->shader.raster->samplers, samplers.first(8))) {
                    return {};
                }
                result.params.emplace("coverage_words", shader_words(coverage));
            } else if (signal || gauges || lens) {
                if (surface.pixel_entry == "lensGBuffer") {
                    result.params.emplace("static_surface", std::vector<std::uint32_t>{unsigned(static_lens)});
                }
                if (reticle) {
                    const auto image = surface_image(surface, 1, textures);
                    if (!image) {
                        return {};
                    }
                    result.textures.emplace("t1", material::TextureRef{*image});
                    result.params.emplace("instance_words", lens_instance_words(surface));
                }
                if (signal) {
                    result.params.emplace("response_word", shader_words(surface.instance_fields.front().value));
                }
                if (gauges) {
                    // 6f6d1379 和带投影矩阵的 40783575 读取实例开头四个字。1959f6b1 跳过辅助骨骼地址，最后一项在流表后。
                    std::vector<std::uint32_t> words;
                    // 07ace528、124eb099 的 %50、%186 分别改读 +80、+8。
                    const auto offsets = flight ? std::array{0u, 4u, 8u, 12u}
                        : compact_gauge         ? std::array{0u, 4u, 8u, 80u}
                                                : std::array{0u, 4u, 12u, 84u};
                    for (const auto offset : offsets) {
                        const auto it = std::ranges::find_if(surface.instance_fields, [&](const auto &v) {
                            return v.offset == offset;
                        });
                        if (it == surface.instance_fields.end() || it->value.size() != 4) {
                            return {};
                        }
                        words.push_back(little<std::uint32_t>(it->value, 0));
                    }
                    result.params.emplace("gauge_words", std::move(words));
                }
                if (!independent && !opaque_visor) {
                    return {};
                }
            } else if (atlas) {
                const auto collection = material_type_collection(surface);
                if (collection.empty()) {
                    return {};
                }
                result.params.emplace("collection_words", shader_words(collection));
            } else {
                if (patch || surface.pixel_entry == "characterGBuffer") {
                    result.params.emplace("static_surface", std::vector<std::uint32_t>{unsigned(static_character)});
                }
                if (weapon || (character && !response_character) || body) {
                    if (body || weapon) {
                        result.params.emplace("static_surface",
                            std::vector<std::uint32_t>{eight_vehicle  ? 3u
                                    : static_vehicle                  ? 4u
                                    : rigid_vehicle                   ? 2u
                                    : matrix_vehicle || static_weapon ? 1u
                                                                      : 0u});
                    }
                    if (!independent && !body && !character) {
                        return {};
                    }
                    for (std::uint32_t slot = wind_character ? 2 : 1; slot <= (body ? 4u
                                                                                      : wind_character ? 2u
                                                                                      : character      ? 1u
                                                                                                       : 5u);
                        ++slot) {
                        const auto image = surface_image(surface, slot, textures);
                        if (!image) {
                            return {};
                        }
                        result.textures.emplace(std::format("t{}", slot), material::TextureRef{*image});
                    }
                } else if (plant) {
                    result.params.emplace("plant_layout",
                        std::vector<std::uint32_t>{matrix_wind_plant                ? 10u
                                : matrix_plant                                      ? 9u
                                : surface.vertex_entry == "stemVertex"              ? 3u
                                : surface.vertex_entry == "windLeaf"                ? 11u
                                : surface.vertex_entry == "fixedLeaf"               ? 6u
                                : colour6                                           ? 5u
                                : static_leaf                                       ? 4u
                                : rigid_leaf || surface.vertex_entry == "rigidStem" ? 2u
                                : part_plant                                        ? 1u
                                                                                    : 0u});
                } else if (tint) {
                    if (tint_layer || plain_tint) {
                        result.params.emplace(
                            "fixed_normal", std::vector<std::uint32_t>{fixed_normal || fixed_tint ? 1u : 0u});
                    }
                    result.params.emplace("static_surface",
                        std::vector<std::uint32_t>{skin_tint ? 3u
                                : matrix_prop                ? 2u
                                : separate                   ? 1u
                                                             : 0u});
                } else if (timer) {
                    std::vector<std::uint32_t> values;
                    for (const auto i : {0, 1, 4, 5}) {
                        values.push_back(little<std::uint32_t>(surface.instance_fields[i].value, 0));
                    }
                    result.params.emplace("timer_words", std::move(values));
                } else if (!glazed && !rigid_glazed && !face && !vehicle && !height_layer && !height_black &&
                    !height_pair && !response_character && !facade) {
                    result.params.emplace("layer_program",
                        std::vector<std::uint32_t>{(matrix_prop                                 ? 16u
                                                           : skin_array || compact_skin_layered ? 8u
                                                           : separate || static_rotor           ? 1u
                                                                                                : 0u) |
                            (category_one ? 2u : 0u) | (tint_mask ? 4u : 0u) | (opaque_mask_tint ? 32u : 0u) |
                            (wind_part_layered ? 64u : 0u)});
                }
                const auto &collections = surface.shader.collections;
                const auto global =
                    std::ranges::find(collections, global_color_collection, &ExpressionShader::Collection::key);
                if (character) {
                    const auto base =
                        std::ranges::find(collections, 0xd2a095efabc305b2ull, &ExpressionShader::Collection::key);
                    if (base == collections.end() || base->table.space || base->table.register_base != 2 ||
                        base->base.size() != 64) {
                        return {};
                    }
                    result.params.emplace("character_words", shader_words(base->base));
                }
                if (global == collections.end() || global->table.space ||
                    global->table.register_base !=
                        (body || vehicle || character || leaf || emissive_uv4 || emissive_layered ? 3 : 2) ||
                    global->base.size() != 528) {
                    return {};
                }
                result.params.emplace("collection_words", shader_words(global->base));
                if (body || vehicle || face || coating || paint || panel || weapon || character) {
                    std::vector<std::uint32_t> words(body     ? 168
                            : vehicle                         ? 4
                            : standard_face                   ? 40
                            : face                            ? 100
                            : response_character              ? 48
                            : patch                           ? 60
                            : masked_character                ? 56
                            : wind_character                  ? 68
                            : character                       ? 64
                            : array_weapon                    ? 164
                            : weapon                          ? 148
                            : paint || panel || coating_array ? 24
                                                              : 28);
                    for (const auto &field : surface.instance_fields) {
                        if (field.source == "depot" || field.source == "character_surface_scalars") {
                            for (std::size_t i = 0; i < field.width; i += 4) {
                                // 3104888c 无辅助骨骼地址。上传副本在 +384 插入空字，后续读取与 60d7f3f2 同址。
                                words[field.offset / 4 + i / 4 + unsigned(compact_body && field.offset >= 384)] =
                                    little<std::uint32_t>(field.value, i);
                            }
                        }
                    }
                    if (masked_character) {
                        // 独立区段持有自己的 cb1，表面不执行内联深度入口。
                        result.params.emplace("mask_words",
                            independent ? std::vector<std::uint32_t>(8) : shader_words(surface_constants(*depth)));
                    }
                    if (body) {
                        result.params.emplace("mask_words",
                            masked_body && !independent ? shader_words(surface_constants(*depth))
                                                        : std::vector<std::uint32_t>(16));
                        // 60d7f3f2，初始无损状态。动态损伤发光与投影图案需独立来源。
                        const auto cb = surface_constants(surface);
                        if (words[52 / 4] || words[568 / 4] || words[260 / 4] || little<std::uint32_t>(cb, 344)) {
                            return {};
                        }
                    }
                    result.params.emplace("instance_words", std::move(words));
                }
            }
            return result;
        }

        /// @brief 保留每项直接映射的原始身份、目的和来源状态，空纹理引用与缺失输入分开。
        void describe_bindings(std::string &text,
            const ShaderSelection &item,
            std::span<const BoundTexture> textures,
            const asset::AppearanceData &appearance) {
            if (!item.vertex_entry.empty()) {
                text += std::format(R"(,"vertex_entry":"{}")", item.vertex_entry);
            }
            if (!item.pixel_entry.empty()) {
                text += std::format(R"(,"pixel_entry":"{}")", item.pixel_entry);
            }
            text += R"(,"collections":[)";
            for (std::size_t n = 0; n < item.shader.collections.size(); ++n) {
                if (n) {
                    text += ',';
                }
                const auto &collection = item.shader.collections[n];
                text += std::format(R"({{"key":"{:016x}","space":{},"register":{},"range":{})",
                    collection.key,
                    collection.table.space,
                    collection.table.register_base,
                    collection.table.range);
                if (!collection.base.empty()) {
                    text += std::format(R"(,"base_bytes":"{}")", hex_bytes(collection.base));
                }
                text += '}';
            }
            text += R"(],"constant_buffers":[)";
            bool first_buffer = true;
            for (const auto &binding : item.material_bindings) {
                if (binding.constants.empty()) {
                    continue;
                }
                if (!first_buffer) {
                    text += ',';
                }
                first_buffer = false;
                text += std::format(R"({{"space":{},"register":{},"bytes":"{}"}})",
                    binding.table.space,
                    binding.table.register_base,
                    hex_bytes(binding.constants));
            }
            text += ']';
            const auto describe_inputs = [&](std::uint8_t source, std::string_view name) {
                text += std::format(R"(,"{}":[)", name);
                bool first = true;
                for (const auto &binding : item.material_bindings) {
                    const auto &table = binding.table;
                    if (table.source != source) {
                        continue;
                    }
                    for (const auto &arg : binding.arguments) {
                        if (!first) {
                            text += ',';
                        }
                        first = false;
                        const auto destination = table.category == 2
                            ? std::format("cb{}+{}", table.register_base, arg.destination)
                            : std::format("t{}", table.register_base + arg.destination);
                        text += std::format(R"({{"id":"{}","destination":"{}","space":{},"type":{},"aux":{})",
                            hex_bytes(arg.identity),
                            destination,
                            table.space,
                            arg.type,
                            arg.auxiliary);
                        if (!arg.present) {
                            text += R"(,"status":"missing")";
                        } else if (table.category == 2) {
                            text += std::format(R"(,"bytes":"{}")", hex_bytes(arg.value));
                        } else if (arg.value.empty()) {
                            text += R"(,"status":"null")";
                        } else {
                            text += std::format(R"(,"file_then_instance":"{}{}")",
                                hex_bytes(arg.value.last(16)),
                                hex_bytes(arg.value.first(16)));
                            const auto found = std::ranges::find_if(textures, [&](const BoundTexture &entry) {
                                return std::ranges::equal(entry.identity, arg.identity);
                            });
                            if (found != textures.end()) {
                                text += std::format(R"(,"field":{},"asset":"{}")",
                                    found->ordinal,
                                    appearance.images[found->image].source_asset_id);
                            }
                        }
                        text += '}';
                    }
                }
                text += ']';
            };
            describe_inputs(2, "set0");
            if (std::ranges::any_of(item.material_bindings, [](const auto &binding) {
                return binding.table.source == 0;
            })) {
                describe_inputs(0, "set1_images");
            }
        }

        /// @brief 展示全部可用格式，按实际颜色目标数展开混合，双源像素输出不会多占一个附件。
        void describe_raster(std::string &text, const ShaderRasterState &state) {
            text += std::format(R"(,"samplers_le":"{}")", hex_bytes(state.samplers));
            text += std::format(
                R"(,"raster":{{"packed":"{}","cull":{},"front_ccw":{},"depth_clip":{},"depth_test":{},"depth_write":{},"depth_compare":{},"stencil_test":{},"alpha_to_coverage":{},"independent_blend":{},"profiles":[)",
                hex_bytes(state.packed),
                state.cull,
                state.front_ccw,
                state.depth_clip,
                state.depth_test,
                state.depth_write,
                state.depth_compare,
                state.stencil_test,
                state.alpha_to_coverage,
                state.independent_blend);
            for (std::size_t at = 0; at < state.profiles.size(); at += 12) {
                if (at != 0) {
                    text += ',';
                }
                const auto profile = state.profiles.subspan(at, 12);
                text += std::format(R"({{"formats":"{}","blend":[)", hex_bytes(profile));
                for (std::size_t target = 0; target < profile[9]; ++target) {
                    if (target != 0) {
                        text += ',';
                    }
                    text += std::format(R"("{}")", hex_bytes(state.blend(target)));
                }
                text += "]}";
            }
            text += "]}";
        }

        bool branch_surface(std::string_view entry) {
            return entry == "partLeaf" || entry == "partStem" || entry == "matrixWindLeaf" || entry == "matrixWindStem";
        }

        /// @brief 以完整编译键和原生记录号报告选择。缺少视图输入的分支保留槽身份，不能推成叶零。
        std::string shader_inspection(std::uint64_t key,
            const ShaderSelection *surface,
            std::span<const ShaderSelection> selections,
            std::span<const BoundTexture> textures,
            const asset::AppearanceData &appearance,
            const DisplayTarget &target = {},
            const std::optional<WindBranchSource> &branches = {}) {
            auto text = std::format(R"({{"compiled_key":"{:016x}","techniques":[)", key);
            bool first = true;
            for (const auto &item : selections) {
                if (!first) {
                    text += ',';
                }
                first = false;
                text += std::format(R"({{"technique":"{:016x}","record":{},"kind":"{}")",
                    item.technique,
                    item.record,
                    item.compute ? "compute" : "raster");
                if (branches &&
                    (branch_surface(item.vertex_entry) || item.vertex_entry == "partPlantMotion" ||
                        item.vertex_entry == "partLeafDepth" || item.vertex_entry == "partLeafShadow" ||
                        item.vertex_entry == "partStemDepth" || item.vertex_entry == "matrixWindPlantMotion" ||
                        item.vertex_entry == "matrixWindLeafDepth" || item.vertex_entry == "matrixWindStemDepth")) {
                    const auto &source = *branches;
                    const auto &wind = source.wind;
                    text += std::format(
                        R"(,"wind_branches":{{"asset":"{}","component":{},"offset":{},"rows":{},"field_120":"{}","upload_bytes":{},"upload_sha256":"{}","mesh_wind":{{"position":"{}","previous_w":{},"current_w":"{:08x}","first":"{}","second":"{}"}},"indexed_vertices":{},"max_index":{},"outside":{}}})",
                        source.asset,
                        source.component,
                        source.offset,
                        source.rows,
                        source.field_120,
                        source.rows * 8,
                        source.upload_sha256,
                        hex_bytes(std::bit_cast<std::array<std::uint8_t, 12>>(wind.position)),
                        wind.previous_w,
                        wind.current_w,
                        hex_bytes(std::bit_cast<std::array<std::uint8_t, 16>>(wind.first)),
                        hex_bytes(std::bit_cast<std::array<std::uint8_t, 16>>(wind.second)),
                        source.indexed_vertices,
                        source.max_index,
                        source.outside);
                }
                if (&item == surface) {
                    text += R"(,"surface_candidate":true)";
                }
                if (!item.transform_condition.empty()) {
                    text += std::format(R"(,"mesh_condition":"{}","mirrored_transform":{})",
                        hex_bytes(item.transform_condition),
                        item.mirrored);
                }
                if (item.primary_gi) {
                    text += std::format(
                        R"(,"primary_gi":{},"primary_gi_source":"view_without_lightmaps")", *item.primary_gi);
                }
                const auto write_identities = [&](std::string_view key, const std::vector<View> &identities) {
                    if (identities.empty()) {
                        return;
                    }
                    text += std::format(R"(,"{}":[)", key);
                    for (std::size_t n = 0; n < identities.size(); ++n) {
                        if (n != 0) {
                            text += ',';
                        }
                        text += std::format(R"("{}")", hex_bytes(identities[n]));
                    }
                    text += ']';
                };
                write_identities("collection_defaults", item.collection_defaults);
                write_identities("view_zero_conditions", item.view_zero_conditions);
                if (!item.view_one_conditions.empty()) {
                    write_identities("view_one_conditions", item.view_one_conditions);
                }
                if (item.bones_per_vertex) {
                    text += std::format(
                        R"(,"bones_per_vertex":{},"bones_per_vertex_source":"mesh_section")", *item.bones_per_vertex);
                }
                if (!item.leaf) {
                    text += std::format(R"(,"condition":"{}","status":"{}")",
                        hex_bytes(item.unresolved_identity),
                        item.unmatched_value ? "no_edge" : "missing_value");
                    if (item.unmatched_value) {
                        text += std::format(R"(,"comparison":"{:016x}")", *item.unmatched_value);
                    }
                } else {
                    describe_bindings(text, item, textures, appearance);
                    if (target.selection == &item) {
                        text += std::format(
                            R"(,"runtime_target":{{"destination":"t1","asset":"{}","width":{},"height":{}}})",
                            target.depot.asset,
                            target.depot.width,
                            target.depot.height);
                        if (target.connection) {
                            const auto &route = *target.connection;
                            text += std::format(
                                R"(,"placement_target":{{"destination":"t1","producer":"{}","asset":"{}","width":{},"height":{}}})",
                                route.producer_asset,
                                route.target.asset,
                                route.target.width,
                                route.target.height);
                            if (!route.layers.empty()) {
                                text += R"(,"producer_layers":[)";
                                for (const auto &layer : route.layers) {
                                    if (&layer != &route.layers.front()) {
                                        text += ',';
                                    }
                                    text += std::format(R"({{"object":{},"field_308":"{:08x}","input_keys":[)",
                                        layer.object,
                                        layer.field_308);
                                    for (std::size_t i = 0; i < layer.input_keys.size(); ++i) {
                                        if (i) {
                                            text += ',';
                                        }
                                        text += std::format(R"("{:08x}")", layer.input_keys[i]);
                                    }
                                    text += ']';
                                    if (layer.image) {
                                        text += std::format(R"(,"image":{{"asset":"{}","width":{},"height":{}}})",
                                            layer.image->asset,
                                            layer.image->width,
                                            layer.image->height);
                                    }
                                    text += '}';
                                }
                                text += ']';
                            }
                            if (route.movie) {
                                const auto &movie = *route.movie;
                                text += std::format(
                                    R"(,"producer_movie":{{"asset":"{}","chunk":"{}","width":{},"height":{},"frames":{},"keyframes":{},"duration_seconds":{}}})",
                                    movie.asset,
                                    movie.chunk,
                                    movie.width,
                                    movie.height,
                                    movie.frames,
                                    movie.keyframes,
                                    movie.duration);
                            }
                        }
                    }
                    if (!item.instance_fields.empty()) {
                        text += R"(,"set2":[)";
                        for (const auto &field : item.instance_fields) {
                            if (field.offset) {
                                text += ',';
                            }
                            text += std::format(R"({{"id":"{}","offset":{},"width":{},"source":"{}")",
                                hex_bytes(field.identity),
                                field.offset,
                                field.width,
                                field.source);
                            if (!field.value.empty()) {
                                text += std::format(R"(,"bytes":"{}")", hex_bytes(field.value));
                            }
                            text += '}';
                        }
                        text += ']';
                    }
                    const auto &shader = item.shader;
                    text += std::format(R"(,"{}_sha256":"{}")", item.compute ? "cs" : "vs", shader.stage_digests[0]);
                    if (!shader.stages[1].empty()) {
                        text += std::format(R"(,"ps_sha256":"{}")", shader.stage_digests[1]);
                    }
                    if (shader.raster) {
                        describe_raster(text, *shader.raster);
                    }
                    text += std::format(
                        R"(,"leaf":{},"permutation":"{}","shared":"{}","signature":"{}","sets":["{}","{}","{}"],"root":"{}")",
                        *item.leaf,
                        item.permutation,
                        little<std::uint64_t>(shader.permutation, 0),
                        little<std::uint64_t>(shader.shared, 8),
                        little<std::uint64_t>(shader.shared, 24),
                        little<std::uint64_t>(shader.shared, 32),
                        little<std::uint64_t>(shader.shared, 40),
                        little<std::uint64_t>(shader.shared, 56));
                    const std::size_t offset = item.compute ? 16 : 32;
                    text += std::format(R"(,"{}_guid_le":"{}")",
                        item.compute ? "cs" : "vs",
                        hex_bytes(shader.permutation.subspan(offset, 16)));
                    if (!shader.stages[1].empty()) {
                        text += std::format(R"(,"ps_guid_le":"{}")", hex_bytes(shader.permutation.subspan(48, 16)));
                    }
                }
                text += '}';
            }
            text += "]}";
            return text;
        }
    }

    std::string terrain_shader_inspection(std::uint64_t key,
        const ShaderSelection *surface,
        std::span<const ShaderSelection> selections,
        const asset::AppearanceData &appearance) {
        return shader_inspection(key, surface, selections, {}, appearance);
    }

    bool rebind_surface(const asset::ProviderPayload &payload,
        const material::InstanceDesc &original,
        const material::InstanceDesc &requested,
        material::InstanceDesc &output,
        diagnostics::Failure &failure) {
        const auto controls = surface_controls(original);
        View data = payload.bytes;
        if (original.algorithm == "bf.selector_alpha") {
            const auto input = requested.params.find("selector_weights");
            const auto *weights =
                input == requested.params.end() ? nullptr : std::get_if<std::vector<float>>(&input->second);
            if (payload.provider_id != "native" || payload.format != "frostbite.compiled-material" ||
                payload.version != 2 ||
                data.size() !=
                    (std::get<std::vector<std::uint32_t>>(original.params.at("selector_layout")).front() == 1 ? 136
                                                                                                              : 132) ||
                hex_bytes(data.first(16)) != "730814e98506c18aa5e1f2de0180070e" || !weights) {
                return invalid_content(failure, "Invalid BF selector instance source");
            }
            auto result = original;
            result.params.insert_or_assign(input->first, input->second);
            if (result.params != requested.params || !selector_parameters(data.subspan(16), *weights, result)) {
                return invalid_content(failure, "Invalid BF selector instance override");
            }
            output = std::move(result);
            return true;
        }
        auto result = original;
        if (scope_projection(original.algorithm)) {
            const auto input = requested.params.find("lens_zoom_fovs");
            const auto *state =
                input == requested.params.end() ? nullptr : std::get_if<std::vector<float>>(&input->second);
            const auto selector = original.params.find("reticle_compensation");
            const auto *flag = selector == original.params.end()
                ? nullptr
                : std::get_if<std::vector<std::uint32_t>>(&selector->second);
            if (data.size() < 52 || !flag || flag->size() != 1 || !state || state->size() != 3 ||
                hex_bytes(data.first(16)) != scope_switch || little<std::uint32_t>(data, 16) != flag->front() ||
                hex_bytes(data.subspan(20, 16)) != scope_zoom || hex_bytes(data.subspan(36, 16)) != scope_fovs) {
                return invalid_content(
                    failure, "BF scope override requires its retained set2 selector and set1 LensZoom and FOVs");
            }
            const bool finite = std::ranges::all_of(*state, [](float value) {
                return std::isfinite(value);
            });
            if (!finite ||
                (flag->front() &&
                    ((*state)[0] <= 0 || (*state)[1] <= 0 || (*state)[2] <= 0 ||
                        (*state)[1] >= std::numbers::pi_v<float> || (*state)[2] >= std::numbers::pi_v<float>))) {
                return invalid_content(failure,
                    "BF lens_zoom_fovs requires positive LensZoom and two FOVs in radians between zero and pi");
            }
            result.params.insert_or_assign(input->first, input->second);
            data = data.subspan(52);
        }
        if (original.algorithm == "bf.vehicle_glass") {
            const auto input = requested.params.find("finish_enabled");
            const auto *value =
                input == requested.params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&input->second);
            if (!value || value->size() != 1 || data.size() < 48 || hex_bytes(data.first(16)) != vehicle_finish_field) {
                return invalid_content(failure, "BF glass requires the retained finish identity and instance values");
            }
            result.params.insert_or_assign(input->first, input->second);
            data = data.subspan(48);
        }
        if (original.algorithm == "bf.radial_depth" || original.algorithm == "bf.radial_detail" ||
            original.algorithm == "bf.radial_layer") {
            const auto scalar = [](const material::InstanceDesc &instance) -> const float * {
                const auto it = instance.params.find("radial_value");
                const auto *values =
                    it == instance.params.end() ? nullptr : std::get_if<std::vector<float>>(&it->second);
                return values && values->size() == 1 ? values->data() : nullptr;
            };
            const auto *prior = scalar(original);
            const auto *value = scalar(requested);
            if (payload.provider_id != "native" || payload.format != "frostbite.compiled-material" ||
                payload.version != 2 || data.size() < 20 || hex_bytes(data.first(16)) != radial_field || !prior ||
                !value || !std::isfinite(*value) ||
                little<std::uint32_t>(data, 16) != std::bit_cast<std::uint32_t>(*prior)) {
                return invalid_content(failure, "BF radial override requires the retained set2 scalar");
            }
            result.params.at("radial_value") = std::vector<float>{*value};
            data = data.subspan(20);
            if (original.algorithm == "bf.radial_depth") {
                if (!data.empty() || requested.params != result.params) {
                    return invalid_content(failure, "Invalid BF radial depth override");
                }
                output = std::move(result);
                return true;
            }
        }
        if (controls.empty() || payload.provider_id != "native" || payload.format != "frostbite.compiled-material" ||
            payload.version != 2 || data.size() < 4 || requested.params.size() != original.params.size()) {
            return unavailable_content(failure, "BF surface has no retained native binding table");
        }
        const auto count = little<std::uint32_t>(data, 0);
        ExpressionShader shader;
        auto &table = shader.bindings.emplace_back();
        table.source = 2;
        table.category = 2;
        table.register_base = 1;
        // 由提供方已准备的原始 cb1 确定字节跨度，不能用请求中的参数长度重建。
        const auto constants = original.params.find("surface_words");
        const auto *original_words =
            constants == original.params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&constants->second);
        if (!original_words || original_words->empty() || original_words->size() > 65536 / sizeof(std::uint32_t) ||
            original_words->size() % 4 != 0) {
            return invalid_content(failure, "BF original surface constant buffer has an invalid size");
        }
        table.capacity = static_cast<std::uint32_t>(original_words->size() * sizeof(std::uint32_t));
        if (!count || count > table.capacity / 4 || !contains(data, 4, count * 24ull)) {
            return invalid_content(failure, "BF retained surface table is truncated");
        }
        table.identities = data.subspan(4, count * 16);
        table.mappings = data.subspan(4 + count * 16, count * 8);
        auto values = data.subspan(4 + count * 24);
        std::vector<DepotParameter> fields;
        for (std::size_t i = 0; i < count; ++i) {
            const auto start = little<std::uint32_t>(table.mappings, i * 8);
            const auto end = i + 1 < count ? little<std::uint32_t>(table.mappings, i * 8 + 8) : table.capacity;
            const auto padding = table.mappings[i * 8 + 7];
            if (end > table.capacity || end <= start || end - start <= padding ||
                end - start - padding > values.size()) {
                return invalid_content(failure, "BF retained parameter span is invalid");
            }
            const auto size = end - start - padding;
            fields.push_back({table.identities.subspan(i * 16, 16), {}, values.first(size)});
            values = values.subspan(size);
        }
        if (!values.empty()) {
            return invalid_content(failure, "BF retained surface has trailing parameter bytes");
        }
        std::vector<Bytes> replacements(controls.size());
        for (std::size_t i = 0; i < controls.size(); ++i) {
            const auto &control = controls[i];
            const auto input = requested.params.find(control.name);
            if (input == requested.params.end()) {
                return invalid_content(failure, "BF override is missing a retained parameter");
            }
            const auto field = std::ranges::find_if(fields, [&](const DepotParameter &item) {
                return hex_bytes(item.header) == control.identity;
            });
            if (field == fields.end() || field->value.size() != control.components * 4 ||
                little<std::uint32_t>(table.mappings, (field - fields.begin()) * 8) != control.offset) {
                return invalid_content(failure, "BF override does not target the retained field");
            }
            if (control.integer) {
                const auto *words = std::get_if<std::vector<std::uint32_t>>(&input->second);
                if (!words || words->size() != control.components) {
                    return invalid_content(
                        failure, "BF override requires unsigned integers matching the native field width");
                }
                for (auto word : *words) {
                    replacements[i].append_range(std::bit_cast<std::array<std::uint8_t, 4>>(word));
                }
            } else {
                const auto *scalar = std::get_if<std::vector<float>>(&input->second);
                if (!scalar || scalar->size() != control.components || !std::ranges::all_of(*scalar, [](float v) {
                    return std::isfinite(v);
                })) {
                    return invalid_content(
                        failure, "BF override requires finite values matching the native field width");
                }
                if ((control.name == "ground_distance_up" || control.name == "ground_distance_side") &&
                    scalar->front() == 0) {
                    return invalid_content(failure, "BF ground blend distance cannot be zero");
                }
                for (float value : *scalar) {
                    replacements[i].append_range(std::bit_cast<std::array<std::uint8_t, 4>>(value));
                }
            }
            field->value = replacements[i];
            result.params.insert_or_assign(input->first, input->second);
        }
        if (requested.params != result.params) {
            return unavailable_content(failure, "BF override attempted to change a non-editable input");
        }
        std::vector<MaterialBinding> bound;
        if (!bind_material_parameters(shader, fields, bound, failure)) {
            return false;
        }
        if (bound.size() != 1 || bound.front().constants.size() != table.capacity) {
            return invalid_content(failure, "BF override did not resolve the entire source constant buffer");
        }
        if (original.algorithm == "bf.vehicle_glass") {
            auto words = shader_words(View(payload.bytes).subspan(16, 32));
            words[4] = std::get<std::vector<std::uint32_t>>(result.params.at("finish_enabled")).front();
            result.params["instance_words"] = std::move(words);
        }
        if (original.algorithm == "bf.masked_character") {
            const auto &rebound = bound.front().constants;
            // 4064d696 的 +16 与 59314a8a 的 +96 是同一原生参数。覆盖后同步保留深度记录。
            const auto binding = result.params.find("mask_words");
            auto *mask =
                binding != result.params.end() ? std::get_if<std::vector<std::uint32_t>>(&binding->second) : nullptr;
            if (!mask || mask->size() != 8 || rebound.size() != 112) {
                return invalid_content(failure, "BF masked character requires both native binding records");
            }
            (*mask)[4] = little<std::uint32_t>(rebound, 96);
            if (std::bit_cast<float>(little<std::uint32_t>(rebound, 76)) ==
                    std::bit_cast<float>(little<std::uint32_t>(rebound, 80)) &&
                (requested.params.at("gradient_start") != original.params.at("gradient_start") ||
                    requested.params.at("gradient_end") != original.params.at("gradient_end"))) {
                return invalid_content(failure, "BF character gradient endpoints must differ");
            }
        }
        result.params["surface_words"] = shader_words(bound.front().constants);
        output = std::move(result);
        return true;
    }

    bool BundleMaterials::standalone(const asset::AssetRef &depot,
        std::uint64_t key,
        std::span<const DepotParameter> fields,
        asset::AppearanceData &appearance,
        asset::MaterialData &prepared,
        diagnostics::Failure &failure) {
        ProgramPreparation program;
        if (!prepare_program(depot, key, fields, appearance, SectionUsage::surface, {}, program, failure)) {
            return false;
        }
        if (program.material.adaptation) {
            prepared = std::move(program.material);
        }
        return true;
    }

    /** @brief 按编译键、原程序与真实参数准备场景区段和独立材质共用的输入。 */
    bool BundleMaterials::prepare_program(const asset::AssetRef &depot,
        std::uint64_t key,
        std::span<const DepotParameter> fields,
        asset::AppearanceData &appearance,
        SectionUsage usage,
        const MeshSectionSource &section,
        ProgramPreparation &output,
        diagnostics::Failure &failure) {
        std::vector<ShaderSelection> selections;
        if (!content.select_shaders(
                shader_scope, key, fields, section.conditions, selections, output.key_absent, failure)) {
            return false;
        }
        // 3037 和 6238 的计算蒙皮仅适用于相应的浮点流、关节槽及已核验的技术组合。
        const auto width = section.conditions.face_weights;
        if (usage == SectionUsage::surface && width && std::ranges::any_of(selections, [width](const auto &choice) {
            const auto &stages = choice.shader.stage_digests;
            return (width == 1 && stages[0] == "1479d58c780401d56fa4ea8da323d1e190ed43a315e02c1bfc07eb01d01e6d90" &&
                       stages[1] == "51f9ef2dfa3aa8c809dde86b63e49022157ba876cf95f284949d245568324ef8") ||
                (width == 1 && stages[0] == "5ce62fc73b08bbaea712fd03c175c144a3a5bd357c5bbaf7013f05da54028dfb" &&
                    stages[1] == "891adcc7c7fc28a360033033a159d3fe69e25f26e5eb517aa4b27ae3d6ae0321") ||
                (width == 6 && stages[0] == "530a854ad52392438a96e6b7e3491ee207a4223229372beeee2d29b004b0fcdf" &&
                    stages[1] == "88ac7ea8a438e4f150f0d3351456936f7d61a7952fa73e6fd3c3b400b4a931de") ||
                (width == 4 && stages[0] == "71fb9df00fafcb52abcef0f606010c0e6e3be36e3e1041380f379aca364b5f53" &&
                    stages[1] == "3abdfdcc24edcb07f382827c1b5f47b6a9c99f2fe37796b3657cc54573de4de0") ||
                (width == 8 && stages[0] == "36638354ab29c741ca6a9716dfe0bb015f0e74261161ef63514f8d64973cbfbd" &&
                    stages[1] == "3abdfdcc24edcb07f382827c1b5f47b6a9c99f2fe37796b3657cc54573de4de0") ||
                (width == 8 && stages[0] == "7688118e8b1fe463b9b3ea66712deca6b0e382c83049d67cd83295c948fd987f" &&
                    stages[1] == "1223dcc5b2c2c80eb2086c6bba1f2f545de1796ae9ca30aaf81fd048c09598ae");
        })) {
            auto conditions = section.conditions;
            conditions.predeformed = true;
            if (!content.select_shaders(
                    shader_scope, key, fields, conditions, selections, output.key_absent, failure)) {
                return false;
            }
        }
        auto &prepared = output.material;
        ShaderSelection *surface = nullptr;
        bool paired_transparency = false;
        DisplayTarget target;
        for (auto &item : selections) {
            if (usage == SectionUsage::surface && !display_target(content, depot, item, target, failure)) {
                return false;
            }
            instance_inputs(item, fields, section.fixture_emission, section.conditions);
            item.vertex_entry = section.emitter_compiled_key ? emitter_vertex_entry(item)
                : section.conditions.scatter_transform       ? scatter_vertex_entry(item)
                                                             : vertex_entry(item);
            if (item.vertex_entry == "rigidStandardFaceVertex") {
                item.four_weights = width == 4;
            }
            if (item.technique == transparent_technique &&
                (item.vertex_entry == "rigidLashForwardVertex" || item.vertex_entry == "lashForwardVertex" ||
                    item.vertex_entry == "cardForwardVertex")) {
                continue;
            }
            if (usage == SectionUsage::surface &&
                (item.technique == forward_opaque_technique || item.technique == 0x9aa440ed54361fc0ull ||
                    item.technique == 0x358a9d1d94f2824dull || item.technique == 0x22e9bcaf4a01760bull ||
                    item.technique == transparent_technique || item.technique == transparent_depth_technique ||
                    item.technique == transparent_pre_technique) &&
                !item.vertex_entry.empty()) {
                if (!surface) {
                    surface = &item;
                    continue;
                }
                // 普通视图只执行一次。只有技术成对且两个阶段和三组绑定布局相同才可消除歧义。
                const bool pair =
                    (surface->technique == transparent_technique && item.technique == transparent_depth_technique) ||
                    (surface->technique == transparent_depth_technique && item.technique == transparent_technique);
                if (paired_transparency || !pair || surface->shader.stage_digests != item.shader.stage_digests ||
                    !std::ranges::equal(surface->shader.shared.subspan(24, 24), item.shader.shared.subspan(24, 24))) {
                    return unavailable_content(failure, "BF has multiple active surface programs");
                }
                paired_transparency = true;
                if (item.technique == transparent_technique) {
                    surface = &item;
                }
            }
        }
        if (surface && !character_scalars.empty()) {
            for (auto &field : surface->instance_fields) {
                if (field.source != "depot" || field.width != 4) {
                    continue;
                }
                const auto it = character_scalars.find(hex_bytes(field.identity));
                if (it != character_scalars.end()) {
                    field.value = it->second.bytes;
                    field.source = "character_surface_scalars";
                }
            }
        }
        std::vector<BoundTexture> textures;
        std::vector<View> references;
        for (std::size_t ordinal = 0; ordinal < fields.size(); ++ordinal) {
            if (target.selection && fields[ordinal].value.data() == target.reference.data()) {
                continue;
            }
            const auto &field = fields[ordinal];
            if (field.type() != depot_texture_parameter || field.value.empty()) {
                continue;
            }
            const bool used = std::ranges::any_of(selections, [&](const ShaderSelection &selection) {
                return std::ranges::any_of(selection.material_bindings, [&](const MaterialBinding &binding) {
                    return binding.table.category == 0 && std::ranges::any_of(binding.arguments, [&](const auto &arg) {
                        return arg.value.data() == field.value.data();
                    });
                });
            });
            if (used) {
                references.push_back(field.value);
                textures.push_back({static_cast<std::uint32_t>(ordinal), field.header, 0});
            }
        }
        std::vector<std::uint32_t> indices(references.size());
        if (!images(depot, references, appearance, indices, failure, true)) {
            return false;
        }
        for (std::size_t n = 0; n < textures.size(); ++n) {
            textures[n].image = indices[n];
            prepared.texture_slots.push_back({textures[n].ordinal, indices[n], {}});
        }
        for (auto &item : selections) {
            item.pixel_entry = pixel_entry(item, textures);
            // 160dea01 同时用于卡片与滚动遮罩。后者仅核实四权重、Half4 位置和单组 Half2。
            if (item.vertex_entry == "cardDepth" && !item.float_position && !item.card_float_uv &&
                (item.pixel_entry == "scrollCoverage" || item.pixel_entry == "shadowScroll")) {
                item.vertex_entry = "skinScrollDepth";
            }
            const bool transparent = &item == surface && item.technique == transparent_technique;
            if (&item == surface && item.technique == forward_opaque_technique &&
                item.vertex_entry == "rigidForwardOpaque" && item.pixel_entry == "halfExposure") {
                output.mesh_program = MeshProgram::forward_opaque;
            } else if (&item == surface && item.technique == forward_opaque_technique &&
                item.vertex_entry == "gatedOpaque" && item.pixel_entry == "exposureProduct") {
                output.mesh_program = MeshProgram::gated_opaque;
            } else if (transparent && item.vertex_entry == "waterScreenVertex" &&
                item.shader.stage_digests[1] == "6ab3f463975a83d2a7e4333683b05ba39966c4b2d23288f61649af93620de979") {
                output.mesh_program = MeshProgram::water_screen;
            } else if (transparent && item.vertex_entry == "skinClearGlass" &&
                (item.pixel_entry == "clearGlass" || item.pixel_entry == "clearGlassTwoSided")) {
                output.mesh_program = MeshProgram::skin_glass;
            } else if (transparent && item.vertex_entry == "matrixGlass" &&
                (item.pixel_entry == "glassForward" || item.pixel_entry == "glassForwardTwoSided")) {
                output.mesh_program = MeshProgram::rigid_glass;
            } else if (transparent && (item.vertex_entry == "rigidGlass" || item.vertex_entry == "staticGlass") &&
                (item.pixel_entry == "glassForward" || item.pixel_entry == "glassForwardTwoSided" ||
                    item.pixel_entry == "clearGlass" || item.pixel_entry == "clearGlassTwoSided")) {
                output.mesh_program =
                    item.vertex_entry == "rigidGlass" ? MeshProgram::rigid_glass : MeshProgram::static_glass;
            } else if (&item == surface &&
                (item.technique == transparent_technique || item.technique == transparent_depth_technique) &&
                item.vertex_entry == "staticRadialGlass" && item.pixel_entry == "staticRadialForward") {
                output.mesh_program = MeshProgram::static_radial_glass;
            } else if (&item == surface &&
                (item.technique == transparent_technique || item.technique == transparent_depth_technique) &&
                ((item.vertex_entry == "skinRadialGlass" && item.pixel_entry == "radialForward") ||
                    (item.vertex_entry == "skinScopeGlass" && item.pixel_entry == "scopeForward") ||
                    (item.vertex_entry == "skinMarkedVisor" && item.pixel_entry == "markedVisorForward") ||
                    (item.vertex_entry == "skinVisor" && item.pixel_entry == "visorForward") ||
                    (item.vertex_entry == "skinMaskedGlass" && item.pixel_entry == "maskedGlassForward"))) {
                output.mesh_program = MeshProgram::skin_visor;
            } else if (&item == surface && item.vertex_entry == "cardVertex" &&
                ((item.technique == 0x358a9d1d94f2824dull && item.pixel_entry == "hairGBuffer") ||
                    (item.technique == 0x9aa440ed54361fc0ull && item.pixel_entry == "hairSimpleGBuffer"))) {
                output.mesh_program = MeshProgram::skin_fiber;
            } else if (&item == surface && item.technique == 0x358a9d1d94f2824dull &&
                (item.vertex_entry == "rigidLashVertex" || item.vertex_entry == "lashVertex" ||
                    item.vertex_entry == "cardVertex") &&
                item.pixel_entry == "lashGBuffer") {
                output.mesh_program = MeshProgram::skin_fiber;
            } else if (transparent && item.vertex_entry == "skinMeniscus" && item.pixel_entry == "meniscusForward") {
                output.mesh_program = MeshProgram::skin_meniscus;
            } else if (transparent && item.vertex_entry == "skinCanopy" && item.pixel_entry == "canopyForward") {
                output.mesh_program = MeshProgram::skin_canopy;
            } else if (&item == surface &&
                (item.technique == transparent_technique || item.technique == transparent_depth_technique) &&
                (item.vertex_entry == "skinVehicleGlass" || item.vertex_entry == "skinCompactGlass" ||
                    item.vertex_entry == "rigidVehicleGlass" || item.vertex_entry == "staticVehicleGlass" ||
                    item.vertex_entry == "matrixVehicleGlass") &&
                item.pixel_entry == "vehicleGlassForward") {
                output.mesh_program = item.vertex_entry == "staticVehicleGlass" ? MeshProgram::static_glass
                    : item.vertex_entry == "rigidVehicleGlass" || item.vertex_entry == "matrixVehicleGlass"
                    ? MeshProgram::rigid_glass
                    : MeshProgram::skin_glass;
            } else if (transparent &&
                (item.vertex_entry == "rigidGlassLayer" || item.vertex_entry == "staticGlassLayer" ||
                    item.vertex_entry == "matrixGlassLayer") &&
                (item.pixel_entry == "glassLayerForward" || item.pixel_entry == "glassLayerTwoSided" ||
                    item.pixel_entry == "glassLayerClear")) {
                output.mesh_program =
                    item.vertex_entry == "staticGlassLayer" ? MeshProgram::static_glass : MeshProgram::rigid_glass;
            } else if (transparent &&
                (item.vertex_entry == "matrixPaneMask" || item.vertex_entry == "staticPaneMask" ||
                    item.vertex_entry == "rigidPaneMask") &&
                (item.pixel_entry == "paneMaskSingle" || item.pixel_entry == "paneMaskForward")) {
                output.mesh_program =
                    item.vertex_entry == "staticPaneMask" ? MeshProgram::static_glass : MeshProgram::rigid_glass;
            } else if (transparent &&
                (item.vertex_entry == "matrixPaneLayer" || item.vertex_entry == "staticPaneLayer" ||
                    item.vertex_entry == "rigidPaneLayer") &&
                (item.pixel_entry == "paneLayerForward" || item.pixel_entry == "paneLayerSingle")) {
                output.mesh_program =
                    item.vertex_entry == "staticPaneLayer" ? MeshProgram::static_glass : MeshProgram::rigid_glass;
            } else if (&item == surface && item.technique == transparent_depth_technique &&
                item.vertex_entry == "rigidDamageLayer" && item.pixel_entry == "damageLayerForward") {
                output.mesh_program = MeshProgram::pane;
            } else if (transparent &&
                ((item.vertex_entry == "rigidLiquid" && item.pixel_entry == "liquidForward") ||
                    (item.vertex_entry == "rigidPane" && item.pixel_entry == "paneForward") ||
                    (item.vertex_entry == "rigidDamageLayer" &&
                        (item.pixel_entry == "damageLayerForward" || item.pixel_entry == "damageLayerTwoSided" ||
                            item.pixel_entry == "damageLayerAlpha")))) {
                output.mesh_program = MeshProgram::pane;
            } else if (&item == surface && item.technique == transparent_pre_technique &&
                item.vertex_entry == "poolVertex" && item.pixel_entry == "poolPreForward") {
                output.mesh_program = MeshProgram::pool;
            } else if (transparent && item.vertex_entry == "scrollMaskVertex" &&
                item.pixel_entry == "scrollMaskForward") {
                output.mesh_program = MeshProgram::scroll_mask;
            } else if (transparent && item.vertex_entry == "poolVertex" && item.pixel_entry == "poolForward") {
                output.mesh_program = MeshProgram::pool;
            } else if (transparent &&
                ((item.vertex_entry == "gateVertex" && item.pixel_entry == "gateForward") ||
                    (item.vertex_entry == "softFlowVertex" &&
                        (item.pixel_entry == "softFlowForward" || item.pixel_entry == "channelFlowForward" ||
                            item.pixel_entry == "radiantFlowForward")) ||
                    (item.vertex_entry == "streakVertex" && item.pixel_entry == "streakForward"))) {
                output.mesh_program = MeshProgram::forward_effect;
            } else if (transparent &&
                (((item.vertex_entry == "selectorAlpha" || item.vertex_entry == "staticSelector" ||
                      item.vertex_entry == "skinCompactSelector" || item.vertex_entry == "matrixSelector") &&
                     item.pixel_entry == "selectorForward") ||
                    ((item.vertex_entry == "skinDrawSelector" || item.vertex_entry == "staticDrawSelector") &&
                        item.pixel_entry == "drawSelectorForward") ||
                    (item.vertex_entry == "skinSelector" && item.pixel_entry == "skinSelectorForward"))) {
                output.mesh_program = MeshProgram::selector_alpha;
            } else if (&item == surface && item.technique == 0x358a9d1d94f2824dull &&
                (((item.vertex_entry == "standardFaceVertex" || item.vertex_entry == "rigidStandardFaceVertex") &&
                     item.pixel_entry == "standardFaceGBuffer") ||
                    ((item.vertex_entry == "faceVertex" || item.vertex_entry == "rigidFaceVertex") &&
                        item.pixel_entry == "faceGBuffer") ||
                    (item.vertex_entry == "standardEyeVertex" && item.pixel_entry == "standardEyeGBuffer") ||
                    (item.vertex_entry == "eyeVertex" && item.pixel_entry == "eyeGBuffer") ||
                    (item.vertex_entry == "rigidEyeVertex" && item.pixel_entry == "rigidEyeGBuffer") ||
                    ((item.vertex_entry == "facePartVertex" || item.vertex_entry == "rigidFacePartVertex") &&
                        item.pixel_entry == "facePartGBuffer"))) {
                output.mesh_program = MeshProgram::skin_face;
            } else if (&item == surface && item.technique == 0x358a9d1d94f2824dull &&
                item.pixel_entry == "paintGBuffer" &&
                (item.vertex_entry == "matrixPaint" || item.vertex_entry == "rigidPaint" ||
                    item.vertex_entry == "staticPaint")) {
                output.mesh_program =
                    item.vertex_entry == "staticPaint" ? MeshProgram::static_paint : MeshProgram::rigid_paint;
            } else if (&item == surface && item.technique == 0x22e9bcaf4a01760bull &&
                item.vertex_entry == "staticGroundDecal" && item.pixel_entry == "groundDecalGBuffer") {
                output.mesh_program = MeshProgram::static_decal;
            } else if (&item == surface && item.technique == 0x22e9bcaf4a01760bull &&
                ((item.vertex_entry == "skinDecal" && item.pixel_entry == "decalGBuffer") ||
                    item.vertex_entry == "rigidDecal" || item.vertex_entry == "staticDecal") &&
                (item.pixel_entry == "normalDecalGBuffer" || item.pixel_entry == "decalGBuffer" ||
                    item.pixel_entry == "colorDecalGBuffer")) {
                output.mesh_program = item.vertex_entry == "skinDecal" ? MeshProgram::skin_decal
                    : item.vertex_entry == "staticDecal"               ? MeshProgram::static_decal
                                                                       : MeshProgram::rigid_decal;
            } else if (&item == surface && item.technique == 0x358a9d1d94f2824dull &&
                (item.vertex_entry == "skinPatch" || item.vertex_entry == "staticPatch") &&
                item.pixel_entry == "patchGBuffer") {
                output.mesh_program =
                    item.vertex_entry == "staticPatch" ? MeshProgram::static_character : MeshProgram::skin_character;
            } else if (item.technique != 0x9aa440ed54361fc0ull) {
                continue;
            } else if (&item == surface && item.vertex_entry == "staticBackdrop" &&
                item.pixel_entry == "backdropGBuffer") {
                output.mesh_program = MeshProgram::static_backdrop;
            } else if (&item == surface && item.vertex_entry == "matrixProjectedMaskArray" &&
                item.pixel_entry == "projectedMaskArrayGBuffer") {
                output.mesh_program = MeshProgram::rigid_layered;
            } else if (&item == surface &&
                (item.vertex_entry == "staticProjectedMask" || item.vertex_entry == "matrixProjectedMask") &&
                item.pixel_entry == "projectedMaskGBuffer") {
                output.mesh_program = item.vertex_entry == "matrixProjectedMask" ? MeshProgram::rigid_layered
                                                                                 : MeshProgram::static_layered;
            } else if (&item == surface && item.vertex_entry == "matrixLayered" &&
                (item.pixel_entry == "matrixLayeredCategory1Mask" || item.pixel_entry == "matrixEmissiveLayered" ||
                    item.pixel_entry == "matrixLayered" || item.pixel_entry == "matrixLayeredMask")) {
                output.mesh_program = MeshProgram::rigid_layered;
            } else if (&item == surface && item.vertex_entry == "windLayered" && item.pixel_entry == "windLayered") {
                output.mesh_program = MeshProgram::wind_uv4;
            } else if (&item == surface && item.pixel_entry == "matrixIntactLayered" &&
                item.vertex_entry == "matrixIntactLayered") {
                output.mesh_program = MeshProgram::rigid_layered;
            } else if (&item == surface &&
                (item.pixel_entry == "intactLayered" || item.pixel_entry == "intactLayeredMask") &&
                (item.vertex_entry == "staticIntactLayered" || item.vertex_entry == "rigidIntactLayered")) {
                const bool separate = item.vertex_entry == "staticIntactLayered";
                output.mesh_program = item.pixel_entry == "intactLayeredMask"
                    ? (separate ? MeshProgram::static_layered_mask : MeshProgram::rigid_layered_mask)
                    : (separate ? MeshProgram::static_layered : MeshProgram::rigid_layered);
            } else if (&item == surface && (item.pixel_entry == "intactUV4" || item.pixel_entry == "intactUV4Mask") &&
                (item.vertex_entry == "staticIntactUV4" || item.vertex_entry == "rigidIntactUV4")) {
                output.mesh_program = item.vertex_entry == "staticIntactUV4" ? MeshProgram::static_projected
                                                                             : MeshProgram::rigid_projected;
            } else if (&item == surface && item.vertex_entry == "windPartUV4" && item.pixel_entry == "windIntactMask") {
                output.mesh_program = MeshProgram::wind_uv4;
            } else if (&item == surface && item.vertex_entry == "windPartLayeredUV4" && item.pixel_entry == "windUV4") {
                output.mesh_program = MeshProgram::wind_uv4;
            } else if (&item == surface && item.vertex_entry == "windLayeredUV4" &&
                (item.pixel_entry == "windUV4" || item.pixel_entry == "windUV4Tint" ||
                    item.pixel_entry == "windUV4Mask")) {
                output.mesh_program = MeshProgram::wind_uv4;
            } else if (&item == surface && item.technique == 0x9aa440ed54361fc0ull && item.vertex_entry == "skinTint" &&
                item.pixel_entry == "fixedPackedLayerGBuffer") {
                output.mesh_program = MeshProgram::skin_tint;
            } else if (&item == surface && item.vertex_entry == "skinLayered" &&
                (item.pixel_entry == "skinEmissiveLayered" || item.pixel_entry == "skinLayeredGBuffer" ||
                    item.pixel_entry == "skinLayered" || item.pixel_entry == "skinLayeredMask")) {
                output.mesh_program = MeshProgram::skin_layered;
            } else if (&item == surface && item.vertex_entry == "skinLayeredUV4" &&
                (item.pixel_entry == "skinUV4" || item.pixel_entry == "skinCompactUV4")) {
                output.mesh_program = MeshProgram::skin_uv4;
            } else if (&item == surface &&
                (item.pixel_entry == "weightedUV4" ||
                    (item.pixel_entry == "weightedCategoryUV4" && item.vertex_entry == "rigidWeightedUV4")) &&
                (item.vertex_entry == "staticWeightedUV4" || item.vertex_entry == "rigidWeightedUV4")) {
                output.mesh_program = item.vertex_entry == "staticWeightedUV4" ? MeshProgram::static_projected
                                                                               : MeshProgram::rigid_projected;
            } else if (&item == surface &&
                ((item.vertex_entry == "matrixFixtureUV4" && item.pixel_entry == "matrixFixtureUV4") ||
                    (item.vertex_entry == "matrixIntactUV4" && item.pixel_entry == "matrixIntactUV4") ||
                    (item.vertex_entry == "matrixLayeredUV4" &&
                        (item.pixel_entry == "matrixUV4" || item.pixel_entry == "matrixUV4Mask")))) {
                output.mesh_program = MeshProgram::rigid_projected;
            } else if (&item == surface &&
                (item.pixel_entry == "directUV4" || item.pixel_entry == "emissiveUV4" ||
                    item.pixel_entry == "layeredUV4" || item.pixel_entry == "layeredUV4Mask" ||
                    item.pixel_entry == "categoryOneUV4" || item.pixel_entry == "categoryOneUV4Mask") &&
                (item.vertex_entry == "staticLayeredUV4" || item.vertex_entry == "rigidLayeredUV4")) {
                output.mesh_program = item.vertex_entry == "staticLayeredUV4" ? MeshProgram::static_projected
                                                                              : MeshProgram::rigid_projected;
            } else if (&item == surface && item.pixel_entry == "directFixtureGBuffer" &&
                item.vertex_entry == "directFixtureUV4") {
                output.mesh_program = MeshProgram::rigid_projected;
            } else if (&item == surface &&
                (item.pixel_entry == "fixtureUV4Category1" || item.pixel_entry == "fixtureUV4") &&
                (item.vertex_entry == "staticFixtureUV4" || item.vertex_entry == "rigidFixtureUV4")) {
                output.mesh_program = item.vertex_entry == "staticFixtureUV4" ? MeshProgram::static_projected
                                                                              : MeshProgram::rigid_projected;
            } else if (&item == surface && item.vertex_entry == "staticRotorSurface" &&
                item.pixel_entry == "staticRotorUV4") {
                output.mesh_program = MeshProgram::static_projected;
            } else if (&item == surface &&
                ((item.vertex_entry == "rotorWeighted" && item.pixel_entry == "rotorWeightedLayer") ||
                    (item.vertex_entry == "rotorSurface" && item.pixel_entry == "rotorUV4") ||
                    (item.vertex_entry == "rotorProjected" && item.pixel_entry == "rotorProjectedLayer"))) {
                output.mesh_program = MeshProgram::rigid_projected;
            } else if (&item == surface && item.vertex_entry == "timerVertex" && item.pixel_entry == "timerGBuffer") {
                output.mesh_program = MeshProgram::rigid_projected;
            } else if (&item == surface &&
                (item.vertex_entry == "displayVertex" || item.vertex_entry == "staticDisplay") &&
                (item.pixel_entry == "displayGBuffer" || item.pixel_entry == "compactDisplayGBuffer")) {
                output.mesh_program =
                    item.vertex_entry == "staticDisplay" ? MeshProgram::static_projected : MeshProgram::rigid_projected;
            } else if (&item == surface && item.vertex_entry == "staticHeightLayer" &&
                item.pixel_entry == "heightLayerGBuffer") {
                output.mesh_program = MeshProgram::static_height_layer;
            } else if (&item == surface &&
                ((item.vertex_entry == "matrixFixture" && item.pixel_entry == "matrixFixtureGBuffer") ||
                    ((item.vertex_entry == "fixtureVertex" || item.vertex_entry == "staticFixture") &&
                        (item.pixel_entry == "fixtureGBuffer" || item.pixel_entry == "fixtureCategory1")))) {
                output.mesh_program = item.vertex_entry == "staticFixture" ? MeshProgram::weighted_layered
                                                                           : MeshProgram::rigid_weighted_layered;
            } else if (&item == surface && item.vertex_entry == "matrixWeightedLayered" &&
                (item.pixel_entry == "matrixWeighted" || item.pixel_entry == "matrixWeightedMask")) {
                output.mesh_program = MeshProgram::rigid_weighted_layered;
            } else if (&item == surface &&
                (item.vertex_entry == "weightedLayered" || item.vertex_entry == "rigidWeightedLayered") &&
                (item.pixel_entry == "weightedGBuffer" ||
                    (item.pixel_entry == "weightedCategoryOne" && item.vertex_entry == "rigidWeightedLayered"))) {
                output.mesh_program = item.vertex_entry == "weightedLayered" ? MeshProgram::weighted_layered
                                                                             : MeshProgram::rigid_weighted_layered;
            } else if (&item == surface && item.vertex_entry == "skinCoatingArray" &&
                item.pixel_entry == "coatingArrayGBuffer") {
                output.mesh_program = MeshProgram::skin_coating_array;
            } else if (&item == surface && item.pixel_entry == "coatingArrayGBuffer" &&
                (item.vertex_entry == "matrixCoatingArray" || item.vertex_entry == "rigidCoatingArray" ||
                    item.vertex_entry == "staticCoatingArray")) {
                output.mesh_program = item.vertex_entry == "staticCoatingArray" ? MeshProgram::static_coating_array
                                                                                : MeshProgram::rigid_coating_array;
            } else if (&item == surface && item.pixel_entry == "panelGBuffer" &&
                (item.vertex_entry == "staticPanel" || item.vertex_entry == "rigidPanel" ||
                    item.vertex_entry == "matrixPanel")) {
                output.mesh_program =
                    item.vertex_entry == "staticPanel" ? MeshProgram::static_panel : MeshProgram::rigid_panel;
            } else if (&item == surface &&
                ((item.pixel_entry == "groundBaseGBuffer" && item.vertex_entry == "rigidGroundBase") ||
                    (item.pixel_entry == "groundDetailGBuffer" && item.vertex_entry == "rigidGroundDetail") ||
                    (item.pixel_entry == "radialGBuffer" && item.vertex_entry == "radialSurface") ||
                    (item.pixel_entry == "radialDetailGBuffer" && item.vertex_entry == "radialDetail") ||
                    ((item.pixel_entry == "compactBlendGBuffer" || item.pixel_entry == "dualDetailGBuffer" ||
                         item.pixel_entry == "detailLayerGBuffer") &&
                        item.vertex_entry == "rigidDetail"))) {
                output.mesh_program = MeshProgram::rigid_detail;
            } else if (&item == surface &&
                (((item.pixel_entry == "localBlendGBuffer" || item.pixel_entry == "groundBlendGBuffer") &&
                     item.vertex_entry == "staticGroundBlend") ||
                    (item.pixel_entry == "groundBlendUV2GBuffer" && item.vertex_entry == "staticGroundBlendUV2") ||
                    (item.pixel_entry == "groundBaseGBuffer" && item.vertex_entry == "staticGroundBase") ||
                    (item.pixel_entry == "groundLayerGBuffer" && item.vertex_entry == "staticGroundLayer") ||
                    ((item.pixel_entry == "groundDualDetailGBuffer" || item.pixel_entry == "groundLocalGBuffer" ||
                         item.pixel_entry == "groundDetailGBuffer") &&
                        item.vertex_entry == "staticGroundDetail") ||
                    (item.pixel_entry == "cableGBuffer" && item.vertex_entry == "staticCable") ||
                    ((item.pixel_entry == "groundDualUV2GBuffer" || item.pixel_entry == "groundPairGBuffer" ||
                         item.pixel_entry == "groundUV2GBuffer" || item.pixel_entry == "groundColourUV2GBuffer") &&
                        item.vertex_entry == "staticGroundUV2") ||
                    ((item.pixel_entry == "compactBlendGBuffer" || item.pixel_entry == "detailGBuffer" ||
                         item.pixel_entry == "terrainUV2GBuffer" || item.pixel_entry == "groundColourMaskUV2" ||
                         item.pixel_entry == "groundMaskedDetailGBuffer") &&
                        item.vertex_entry == "staticDetail") ||
                    ((item.pixel_entry == "maskedBlendGBuffer" || item.pixel_entry == "dualDetailGBuffer" ||
                         item.pixel_entry == "tintDetailGBuffer" || item.pixel_entry == "detailLayerGBuffer" ||
                         item.pixel_entry == "terrainDetailGBuffer" || item.pixel_entry == "groundLocalMaskGBuffer" ||
                         item.pixel_entry == "groundMaskGBuffer" || item.pixel_entry == "groundDualMaskGBuffer") &&
                        item.vertex_entry == "staticDetailLayer"))) {
                output.mesh_program = MeshProgram::static_detail;
            } else if (&item == surface &&
                ((item.pixel_entry == "intactGBuffer" && item.vertex_entry == "intactProjected") ||
                    (item.pixel_entry == "intactLayerGBuffer" && item.vertex_entry == "intactProjectedLayer"))) {
                output.mesh_program = MeshProgram::rigid_projected;
            } else if (&item == surface &&
                ((item.pixel_entry == "intactLayerGBuffer" && item.vertex_entry == "staticIntactProjectedLayer") ||
                    (item.pixel_entry == "intactGBuffer" && item.vertex_entry == "staticIntactProjected"))) {
                output.mesh_program = MeshProgram::static_projected;
            } else if (&item == surface && item.pixel_entry == "compactArrayGBuffer" &&
                (item.vertex_entry == "matrixProjected" || item.vertex_entry == "staticCompactArray" ||
                    item.vertex_entry == "rigidCompactArray")) {
                output.mesh_program = item.vertex_entry == "staticCompactArray" ? MeshProgram::static_projected
                                                                                : MeshProgram::rigid_projected;
            } else if (&item == surface && item.pixel_entry == "arrayProjectedGBuffer" &&
                (item.vertex_entry == "staticArrayProjected" || item.vertex_entry == "rigidArrayProjected")) {
                output.mesh_program = item.vertex_entry == "staticArrayProjected" ? MeshProgram::static_projected
                                                                                  : MeshProgram::rigid_projected;
            } else if (&item == surface &&
                (item.pixel_entry == "selectorLayerGBuffer" || item.pixel_entry == "projectedLayerGBuffer") &&
                (item.vertex_entry == "staticProjectedLayer" || item.vertex_entry == "rigidProjectedLayer")) {
                output.mesh_program = item.vertex_entry == "staticProjectedLayer" ? MeshProgram::static_projected
                                                                                  : MeshProgram::rigid_projected;
            } else if (&item == surface && item.pixel_entry == "projectedGBuffer" &&
                (item.vertex_entry == "matrixProjected" || item.vertex_entry == "rigidProjected" ||
                    item.vertex_entry == "staticProjected")) {
                output.mesh_program = item.vertex_entry == "staticProjected" ? MeshProgram::static_projected
                                                                             : MeshProgram::rigid_projected;
            } else if (&item == surface && item.pixel_entry == "coatingGBuffer" &&
                (item.vertex_entry == "matrixCoating" || item.vertex_entry == "rigidCoating" ||
                    item.vertex_entry == "staticCoating")) {
                output.mesh_program =
                    item.vertex_entry == "staticCoating" ? MeshProgram::static_coating : MeshProgram::rigid_coating;
            } else if (&item == surface && item.vertex_entry == "rigidLayered" &&
                (item.pixel_entry == "layeredTintMask" || item.pixel_entry == "layeredCategory1Mask")) {
                output.mesh_program = MeshProgram::rigid_layered_mask;
            } else if (&item == surface && item.vertex_entry == "rigidLayered" &&
                (item.pixel_entry == "layeredGBuffer" || item.pixel_entry == "emissiveLayered")) {
                output.mesh_program = MeshProgram::rigid_layered;
            } else if (&item == surface && item.vertex_entry == "rigidLayered" &&
                item.pixel_entry == "layeredCategory1") {
                output.mesh_program = MeshProgram::rigid_layered_1;
            } else if (&item == surface && item.vertex_entry == "staticLayered" &&
                (item.pixel_entry == "layeredTintMask" || item.pixel_entry == "layeredCategory1Mask")) {
                output.mesh_program = MeshProgram::static_layered_mask;
            } else if (&item == surface && item.vertex_entry == "staticLayered" &&
                (item.pixel_entry == "layeredGBuffer" || item.pixel_entry == "emissiveLayered")) {
                output.mesh_program = MeshProgram::static_layered;
            } else if (&item == surface && item.vertex_entry == "staticLayered" &&
                item.pixel_entry == "layeredCategory1") {
                output.mesh_program = MeshProgram::static_layered_1;
            } else if (&item == surface &&
                ((item.vertex_entry == "staticGlazed" && item.pixel_entry == "glazedGBuffer") ||
                    (item.vertex_entry == "rigidGlazed" && item.pixel_entry == "rigidGlazedGBuffer"))) {
                output.mesh_program = MeshProgram::glazed;
            } else if (&item == surface && item.vertex_entry == "paletteVertex" &&
                item.pixel_entry == "paletteGBuffer") {
                output.mesh_program = MeshProgram::projected_palette;
            } else if (&item == surface &&
                (item.vertex_entry == "constantVertex" || item.vertex_entry == "matrixConstant") &&
                (item.pixel_entry == "constantGBuffer" || item.pixel_entry == "heightBlackGBuffer")) {
                output.mesh_program = MeshProgram::constant_surface;
            } else if (&item == surface && item.vertex_entry == "staticSplit" && item.pixel_entry == "splitGBuffer") {
                output.mesh_program = MeshProgram::uv_split;
            } else if (&item == surface && item.vertex_entry == "atlasSurface" && item.pixel_entry == "atlasGBuffer") {
                output.mesh_program = MeshProgram::atlas;
            } else if (&item == surface && item.vertex_entry == "skinBlade" && item.pixel_entry == "bladeGBuffer") {
                output.mesh_program = MeshProgram::skin_blade;
            } else if (&item == surface &&
                (item.vertex_entry == "skinVehicle" || item.vertex_entry == "skinCompactVehicle" ||
                    item.vertex_entry == "skinEightVehicle") &&
                item.pixel_entry == "vehicleBody") {
                output.mesh_program = MeshProgram::skin_vehicle;
            } else if (&item == surface && item.vertex_entry == "staticVehicle" && item.pixel_entry == "vehicleBody") {
                output.mesh_program = MeshProgram::static_projected;
            } else if (&item == surface &&
                (item.vertex_entry == "matrixVehicle" || item.vertex_entry == "rigidVehicle") &&
                item.pixel_entry == "vehicleBody") {
                output.mesh_program = MeshProgram::rigid_projected;
            } else if (&item == surface &&
                ((item.vertex_entry == "staticWeapon" && item.pixel_entry == "weaponGBuffer") ||
                    (item.vertex_entry == "staticWeaponArray" && item.pixel_entry == "weaponArrayGBuffer"))) {
                output.mesh_program = MeshProgram::static_weapon;
            } else if (&item == surface &&
                ((item.vertex_entry == "skinSignal" && item.pixel_entry == "signalGBuffer") ||
                    (item.vertex_entry == "skinWeapon" && item.pixel_entry == "weaponGBuffer") ||
                    (item.vertex_entry == "skinWeaponArray" && item.pixel_entry == "weaponArrayGBuffer"))) {
                output.mesh_program = MeshProgram::skin_weapon;
            } else if (&item == surface &&
                ((item.vertex_entry == "skinResponseCharacter" && item.pixel_entry == "responseCharacterGBuffer") ||
                    (item.vertex_entry == "skinMaskedCharacter" && item.pixel_entry == "maskedCharacterGBuffer") ||
                    (item.vertex_entry == "skinCharacter" && item.pixel_entry == "characterGBuffer") ||
                    (item.vertex_entry == "skinWindCharacter" && item.pixel_entry == "windCharacterGBuffer"))) {
                output.mesh_program = MeshProgram::skin_character;
            } else if (&item == surface && item.vertex_entry == "staticCharacter" &&
                item.pixel_entry == "characterGBuffer") {
                output.mesh_program = MeshProgram::static_character;
            } else if (&item == surface && item.vertex_entry == "staticLens" && item.pixel_entry == "lensGBuffer") {
                output.mesh_program = MeshProgram::static_lens;
            } else if (&item == surface &&
                ((item.vertex_entry == "skinEdgeReticle" && item.pixel_entry == "edgeReticleGBuffer") ||
                    (item.vertex_entry == "skinMappedReticle" && item.pixel_entry == "mappedReticleGBuffer") ||
                    (item.vertex_entry == "skinReticle" && item.pixel_entry == "reticleGBuffer") ||
                    (item.vertex_entry == "skinLens" &&
                        (item.pixel_entry == "lensGBuffer" || item.pixel_entry == "visorGBuffer" ||
                            item.pixel_entry == "opticalGBuffer")) ||
                    (item.vertex_entry == "skinEightLens" && item.pixel_entry == "visorGBuffer"))) {
                output.mesh_program = MeshProgram::skin_lens;
            } else if (&item == surface &&
                ((item.vertex_entry == "skinGauges" && item.pixel_entry == "gaugeGBuffer") ||
                    (item.vertex_entry == "flightGauges" && item.pixel_entry == "flightGBuffer"))) {
                output.mesh_program = MeshProgram::skin_gauges;
            } else if (&item == surface &&
                ((section.emitter_compiled_key && item.vertex_entry == "debrisAtlasSurface" &&
                     item.pixel_entry == "debrisAtlasGBuffer") ||
                    (section.emitter_compiled_key && item.vertex_entry == "debrisTint" &&
                        item.pixel_entry == "debrisTintGBuffer") ||
                    (section.emitter_compiled_key &&
                        (item.vertex_entry == "debrisSurface" || item.vertex_entry == "clusterSurface") &&
                        item.pixel_entry == "scaledTintGBuffer") ||
                    (item.vertex_entry == "staticRgbLayers" && item.pixel_entry == "rgbLayersGBuffer") ||
                    (item.vertex_entry == "staticStem" &&
                        (item.pixel_entry == "volumeStemGBuffer" || item.pixel_entry == "stemGBuffer")) ||
                    (item.vertex_entry == "staticTint" &&
                        (item.pixel_entry == "facadeGBuffer" || item.pixel_entry == "tintGBuffer" ||
                            item.pixel_entry == "fixedTintGBuffer" || item.pixel_entry == "compactMaskTint" ||
                            item.pixel_entry == "scaledTintGBuffer" || item.pixel_entry == "packedPairGBuffer")) ||
                    (item.vertex_entry == "edgeCompactBands" && item.pixel_entry == "matrixTintBands") ||
                    (item.vertex_entry == "staticTintBands" && item.pixel_entry == "offsetLayerGBuffer") ||
                    ((item.vertex_entry == "staticTintBands" || item.vertex_entry == "edgeTintBands") &&
                        item.pixel_entry == "tintBandsGBuffer") ||
                    (item.vertex_entry == "staticTintLayer" &&
                        (item.pixel_entry == "packedLayerGBuffer" || item.pixel_entry == "maskTintGBuffer" ||
                            item.pixel_entry == "opaqueMaskTintGBuffer" || item.pixel_entry == "tintLayerGBuffer" ||
                            item.pixel_entry == "fixedTintLayerGBuffer")))) {
                output.mesh_program = MeshProgram::static_tint;
            } else if (&item == surface &&
                ((item.vertex_entry == "vehicleTint" && item.pixel_entry == "vehicleTintGBuffer") ||
                    (item.vertex_entry == "matrixTintBands" && item.pixel_entry == "matrixTintBands") ||
                    (item.vertex_entry == "matrixTint" && item.pixel_entry == "tintGBuffer") ||
                    (item.vertex_entry == "rigidTint" &&
                        (item.pixel_entry == "heightPairGBuffer" || item.pixel_entry == "tintGBuffer" ||
                            item.pixel_entry == "fixedTintGBuffer")) ||
                    (item.vertex_entry == "rigidTintBands" &&
                        (item.pixel_entry == "tintBandsGBuffer" || item.pixel_entry == "offsetLayerGBuffer")) ||
                    (item.vertex_entry == "rigidTintLayer" &&
                        (item.pixel_entry == "fixedPackedLayerGBuffer" || item.pixel_entry == "packedLayerGBuffer" ||
                            item.pixel_entry == "tintLayerGBuffer" || item.pixel_entry == "fixedTintLayerGBuffer")))) {
                output.mesh_program = MeshProgram::rigid_tint;
            } else if (&item == surface &&
                ((item.vertex_entry == "groundStem" && item.pixel_entry == "groundStemGBuffer") ||
                    ((item.vertex_entry == "stemVertex" || item.vertex_entry == "partStem" ||
                         item.vertex_entry == "rigidStem" || item.vertex_entry == "matrixStem" ||
                         item.vertex_entry == "matrixWindStem") &&
                        item.pixel_entry == "stemGBuffer") ||
                    ((item.vertex_entry == "partStem" || item.vertex_entry == "stemVertex" ||
                         item.vertex_entry == "rigidStem") &&
                        item.pixel_entry == "volumeStemGBuffer"))) {
                output.mesh_program = MeshProgram::stem;
            } else if (&item == surface &&
                ((item.vertex_entry == "matrixWindLeaf" && item.pixel_entry == "matrixWindLeafGBuffer") ||
                    (item.vertex_entry == "matrixLeaf" && item.pixel_entry == "matrixLeafGBuffer") ||
                    (item.vertex_entry == "groundGrass" && item.pixel_entry == "grassGBuffer") ||
                    (item.vertex_entry == "swayLeaf" && item.pixel_entry == "swayLeafGBuffer") ||
                    ((item.vertex_entry == "leafVertex" || item.vertex_entry == "fixedLeaf" ||
                         item.vertex_entry == "partLeaf") &&
                        item.pixel_entry == "leafGBuffer") ||
                    ((item.vertex_entry == "staticLeaf" || item.vertex_entry == "staticLeafColor6" ||
                         item.vertex_entry == "rigidLeaf") &&
                        item.pixel_entry == "compactLeafGBuffer") ||
                    ((item.vertex_entry == "windLeaf" || item.vertex_entry == "volumeLeafVertex" ||
                         item.vertex_entry == "partLeaf") &&
                        item.pixel_entry == "volumeLeafGBuffer") ||
                    ((item.vertex_entry == "rigidLeaf" || item.vertex_entry == "staticLeaf") &&
                        item.pixel_entry == "rigidLeafGBuffer") ||
                    (item.vertex_entry == "staticLeaf" && item.pixel_entry == "billboardLeafGBuffer"))) {
                output.mesh_program = MeshProgram::leaf;
            } else if (&item == surface &&
                (item.vertex_entry == "windCable" || item.vertex_entry == "partCable" ||
                    item.vertex_entry == "staticCable72") &&
                item.pixel_entry == "windCableGBuffer") {
                output.mesh_program = MeshProgram::wind_cable;
            } else if (&item == surface && item.vertex_entry == "clothVertex" && item.pixel_entry == "clothGBuffer") {
                output.mesh_program = MeshProgram::wind_cloth;
            }
        }
        target.connection = section.display_connection.get();
        prepared.inspection_json =
            shader_inspection(key, surface, selections, textures, appearance, target, section.wind_branches);
        prepared.logical_key = resource_key(key);
        const auto report_initial_edge = [](const ShaderSelection &shader, asset::MaterialResolution &resolution) {
            if (!shader.instance_fields.empty() && shader.instance_fields.front().source == "edge_initial_matrix") {
                resolution.support.issues.push_back({material::IssueSeverity::warning,
                    "execution",
                    "bf_edge_initial_matrix",
                    "native_draw",
                    "Edge uses its original initial instance matrix. Runtime per-edge updates are unavailable."});
            }
        };
        // 142202a0 取 NX 的 Alpha。682a772c 的颜色和法线槽均按 set1 身份核对。
        const auto bind_patches =
            [&](const ShaderSelection &program, material::InstanceDesc &instance, bool surface_pass) {
            const auto resources = std::ranges::find_if(program.shader.bindings, [](const ShaderBinding &table) {
                return table.source == 0 && table.category == 0 && !table.register_base && !table.space;
            });
            const auto slots = surface_pass ? 11u : 6u;
            if (resources == program.shader.bindings.end() || resources->identities.size() != slots * 16 ||
                resources->mappings.size() != slots * 8) {
                return unavailable_content(failure, "BF patch program has no verified texture table");
            }
            std::uint32_t enabled = 0;
            std::string overrides;
            constexpr std::array<std::uint32_t, 4> offsets{4, 0, 12, 8};
            constexpr std::array<std::uint32_t, 4> normal_slots{8, 4, 3, 2};
            constexpr std::array<std::uint32_t, 4> color_slots{9, 7, 6, 5};
            for (std::size_t i = 0; i < patches.size(); ++i) {
                const auto &binding = character_patch_bindings[i];
                const auto offset = offsets[i] + (surface_pass ? 68u : 0u);
                const auto flag =
                    std::ranges::find(program.instance_fields, offset, &ShaderSelection::InstanceField::offset);
                if (flag == program.instance_fields.end() || flag->value.size() != 4 ||
                    hex_bytes(flag->identity) != binding.enabled) {
                    return unavailable_content(failure, "BF patch enable field differs from the selected layout");
                }
                const auto normal = surface_pass ? normal_slots[i] : 4u - static_cast<unsigned>(i);
                const auto matches = [&](std::uint32_t slot, std::string_view key) {
                    return hex_bytes(resources->identities.subspan(slot * 16, 16)) == key &&
                        little<std::uint64_t>(resources->mappings, slot * 8) == (0x0003ffff00000000ull | slot);
                };
                if (!matches(normal, binding.normal) || (surface_pass && !matches(color_slots[i], binding.color))) {
                    return unavailable_content(failure, "BF patch texture differs from its native register");
                }
                if (!patches[i]) {
                    if (little<std::uint32_t>(flag->value, 0)) {
                        return unavailable_content(failure, "BF patch enabled without its original texture bundle");
                    }
                    continue;
                }
                const auto &patch = *patches[i];
                std::array<View, 2> references{patch.textures[1], patch.textures[0]};
                std::array<std::uint32_t, 2> indices{};
                const auto count = surface_pass ? 2u : 1u;
                if (!images(patch.source,
                        std::span(references).first(count),
                        appearance,
                        std::span(indices).first(count),
                        failure,
                        true)) {
                    return false;
                }
                instance.textures.emplace(std::format("t{}", normal), material::TextureRef{indices[0]});
                if (surface_pass) {
                    instance.textures.emplace(std::format("t{}", color_slots[i]), material::TextureRef{indices[1]});
                }
                if (!overrides.empty()) {
                    overrides += ',';
                }
                overrides += std::format(
                    R"({{"selector":{},"bundle":"{}","enable_id":"{}","set2_offset":{},"normal_id":"{}","normal_slot":{},"normal_asset":"{}")",
                    i,
                    patch.source.asset_id,
                    binding.enabled,
                    offset,
                    binding.normal,
                    normal,
                    appearance.images[indices[0]].source_asset_id);
                if (surface_pass) {
                    overrides += std::format(R"(,"color_id":"{}","color_slot":{},"color_asset":"{}")",
                        binding.color,
                        color_slots[i],
                        appearance.images[indices[1]].source_asset_id);
                }
                overrides += '}';
                enabled |= 1u << i;
            }
            // 保留 shader_inspection 的原始 Depot 值，附加实际绑定的覆盖来源。
            prepared.inspection_json.pop_back();
            prepared.inspection_json +=
                std::format(R"(,"patch_flags":{},"patch_overrides":[{}]}})", enabled, overrides);
            instance.params.emplace("patch_flags", std::vector<std::uint32_t>{enabled});
            return true;
        };
        prepared.payload = {"native", "frostbite.compiled-material", 2, {}};
        if (usage == SectionUsage::depth || usage == SectionUsage::depth_shadow || usage == SectionUsage::shadow) {
            const bool shadow_only = usage == SectionUsage::shadow;
            const auto shadow = std::ranges::find(selections, 0xff5aa8a0b550497full, &ShaderSelection::technique);
            const auto opaque = std::ranges::find(selections, 0x2a1db9163b2990d9ull, &ShaderSelection::technique);
            const auto camera_mask = std::ranges::find(selections, 0x602e16aa6ff86201ull, &ShaderSelection::technique);
            const auto mask = shadow_only ? shadow : camera_mask;
            const bool masked = mask != selections.end() && (!shadow_only || !mask->shader.stage_digests[1].empty());
            const auto depth = shadow_only ? shadow : masked ? mask : opaque;
            const bool wind_depth = !masked && depth != selections.end() && depth->vertex_entry == "skinWindDepth";
            const bool eight = (wind_depth && (!depth->four_weights || draw_projection(*depth))) ||
                (!masked && depth != selections.end() && depth->vertex_entry == "skinEightDepth");
            const bool skin =
                wind_depth || eight || (!masked && depth != selections.end() && depth->vertex_entry == "skinDepth");
            const bool uv4 = masked && mask->vertex_entry == "partMaskDepthUV4";
            const bool radial = masked && mask->vertex_entry == "radialDepth" &&
                mask->pixel_entry == (shadow_only ? "radialShadow" : "radialCoverage") &&
                little<std::uint32_t>(surface_constants(*mask), 20) == 0;
            const bool matrix_depth = !masked && depth != selections.end() && depth->vertex_entry == "matrixDepth";
            const auto entry = depth != selections.end() ? depth->vertex_entry : std::string_view{};
            const bool gated_depth = !masked && entry == "gatedDepth";
            const bool ground_stem_depth = !masked && entry == "groundStemDepth";
            const bool height_mask = masked && (entry == "heightDepth" || entry == "partHeightDepth") &&
                mask->pixel_entry == "heightCoverage";
            const bool static_rotor = !masked && entry == "staticRotorDepth";
            const bool rotor = static_rotor || (!masked && entry == "rotorDepth");
            const bool matrix_scroll = masked && mask->vertex_entry == "matrixScrollDepth";
            const bool matrix_mask = matrix_scroll || (masked && mask->vertex_entry == "matrixMaskDepth");
            const bool rotor_mask = masked && mask->vertex_entry == "rotorMaskDepth" &&
                mask->pixel_entry == "rotorCoverage" && little<std::uint32_t>(surface_constants(*mask), 40) == 0;
            const bool wind_part_depth = !masked && entry == "windPartDepth";
            const bool parts = wind_part_depth || rotor_mask || matrix_mask || rotor || matrix_depth || radial || uv4 ||
                (masked && mask->vertex_entry == "partScrollDepth") ||
                (depth != selections.end() && depth->vertex_entry == (masked ? "partMaskDepth" : "partDepth"));
            const bool camera_only = usage == SectionUsage::depth;
            const auto coverage = masked ? surface_image(*mask, 32, textures) : std::nullopt;
            const bool part_plant_depth =
                entry == "partStemDepth" || entry == "partLeafDepth" || entry == "partLeafShadow";
            const bool stem =
                !masked && (entry == "stemDepth" || entry == "partStemDepth" || entry == "matrixWindStemDepth");
            // d0ca4483 %185..196、86339b00 %171..179。只支持 MeshWindClear 后的零转角。
            const bool grass = masked &&
                ((camera_only && entry == "grassDepth" && mask->pixel_entry == "swayLeafCoverage") ||
                    (shadow_only && entry == "grassShadow" && mask->pixel_entry == "leafShadowCoverage"));
            const bool sway_mask = masked && entry == "swayMaskDepth";
            const bool angle_shadow = shadow_only && masked &&
                (((entry == "leafDepth" || entry == "fixedLeafDepth") && mask->pixel_entry == "leafAngleShadow") ||
                    (sway_mask && mask->pixel_entry == "swayAngleShadow"));
            // 76fe9084 %36..49 仅在 cb1+0 非零时依赖 cb0+0 的运行值。
            const bool billboard_leaf = masked && entry == "staticLeafDepth" &&
                mask->pixel_entry == "billboardLeafCoverage" && surface_constants(*mask).size() == 16 &&
                little<std::uint32_t>(surface_constants(*mask), 0) == 0;
            const bool static_leaf =
                billboard_leaf || (masked && entry == "staticLeafDepth" && mask->pixel_entry == "leafCoverage");
            const bool matrix_leaf = masked && (entry == "matrixLeafDepth" || entry == "matrixWindLeafDepth") &&
                mask->pixel_entry == "leafCoverage";
            const bool leaf = grass || static_leaf || matrix_leaf || angle_shadow ||
                (camera_only && sway_mask && mask->pixel_entry == "swayLeafCoverage") ||
                (masked &&
                    ((camera_only &&
                         (entry == "leafDepth" || entry == "fixedLeafDepth" || entry == "windLeafDepth" ||
                             entry == "partLeafDepth" || entry == "rigidLeafDepth") &&
                         mask->pixel_entry == "leafCoverage") ||
                        (shadow_only &&
                            (entry == "leafShadow" || entry == "partLeafShadow" || entry == "rigidLeafShadow" ||
                                entry == "staticLeafShadow") &&
                            mask->pixel_entry == "leafShadowCoverage")));
            const bool atlas = masked && mask->vertex_entry == "atlasDepth";
            const bool wind_part_mask = masked && mask->vertex_entry == "windPartMaskDepth";
            const bool wind_mask = wind_part_mask || (masked && mask->vertex_entry == "windLayerMaskDepth");
            const bool wind_depth_layer = !masked && entry == "windLayerDepth";
            const bool single_wind =
                masked && entry == "windSingleMaskDepth" && mask->pixel_entry == "scrollCoverage" && !shadow_only;
            const bool shifted_scroll = masked && entry == "shiftedScrollDepth" && !shadow_only;
            const bool dual_scroll = masked &&
                (matrix_scroll || wind_mask || shifted_scroll || mask->vertex_entry == "staticScrollDepth" ||
                    mask->vertex_entry == "partScrollDepth") &&
                ((!shadow_only && mask->pixel_entry == "dualScrollCoverage") ||
                    (shadow_only && mask->pixel_entry == "dualShadowScroll"));
            const bool biased_alpha = (camera_only || shadow_only) && masked && mask->vertex_entry == "partMaskDepth" &&
                mask->pixel_entry == "biasedAlphaCoverage";
            const bool scroll = rotor_mask || dual_scroll ||
                (masked && mask->pixel_entry == (shadow_only ? "shadowScroll" : "scrollCoverage"));
            const bool skin_scroll = scroll && entry == "skinScrollDepth" && (camera_only || shadow_only);
            const bool single_vehicle_shadow = shadow_only && masked &&
                mask->vertex_entry == "partVehicleSingleShadow" && mask->pixel_entry == "singleVehicleShadow";
            const bool vehicle_camera = camera_only && masked && entry == "skinVehicleDepth" &&
                mask->pixel_entry == "vehicleCameraCoverage" && !draw_projection(*mask);
            const bool skin_vehicle_depth = vehicle_camera ||
                (masked && !shadow_only && !camera_only && entry == "skinVehicleDepth" &&
                    mask->pixel_entry == "skinVehicleCoverage");
            const bool part_vehicle = skin_vehicle_depth || single_vehicle_shadow ||
                (masked && mask->vertex_entry == "partVehicleDepth" &&
                    ((camera_only && mask->pixel_entry == "partVehicleCoverage") ||
                        (shadow_only && mask->pixel_entry == "partVehicleShadow")));
            const bool vehicle_shadow = shadow_only && masked && mask->vertex_entry == "vehicleShadow" &&
                mask->pixel_entry == "vehicleShadowCoverage";
            const bool alpha = masked && mask->pixel_entry == (shadow_only ? "alphaShadow" : "alphaCoverage");
            const bool card_depth =
                masked && (entry == "cardDepth" || entry == "cardEightDepth") && mask->pixel_entry == "lashCoverage";
            const bool dither_depth =
                masked && entry == "skinDepth" && mask->pixel_entry == "weaponDither" && draw_projection(*mask);
            const bool arm_depth = masked && (entry == "skinEightDepth" || entry == "skinDepth") &&
                mask->pixel_entry == "armCoverage" &&
                (draw_projection(*mask) ||
                    mask->shader.stage_digests[0] ==
                        "69ba67a214edfc3c1d1ef97c9a57f9787b5a7a1e128a85f1d0c1d37b8d6aef1f");
            const bool static_weapon_mask = masked && entry == "staticWeaponMaskDepth";
            const bool weapon_mask =
                masked && (entry == "weaponMaskDepth" || static_weapon_mask) && mask->pixel_entry == "weaponCoverage";
            const bool single_weapon_uv = weapon_mask &&
                (depth->shader.stage_digests[0] == "feb315cce607e7d2ba1cce5367384ae24d5cd41a71d971df18cef75e6b780f55" ||
                    depth->shader.stage_digests[0] ==
                        "f083bca7366cf983f18d882bab0e71f4fcb633708c21d961e2620fe40ddb60fe" ||
                    depth->shader.stage_digests[0] ==
                        "91c23a6debdd6813beed05d99232bd5d0d06c51b18d798fb9296b598f1a9a134");
            const bool unbiased_weapon = weapon_mask &&
                (depth->shader.stage_digests[1] == "7e031977d80671a21b28b229c2f7ca46a518caa8f95cc9c41c7828b368e412f0" ||
                    depth->shader.stage_digests[1] ==
                        "2405ecc43cbb3f38f76951ffd0eb2d3c278878edee72bf459cc6125aa66a8e6c");
            const bool arm_wind_mask = masked && entry == "armWindMaskDepth";
            const bool arm_mask =
                masked && (entry == "armMaskDepth" || arm_wind_mask) && mask->pixel_entry == "armMaskCoverage";
            const bool selector_depth =
                masked && entry == "characterSelectorDepth" && mask->pixel_entry == "maskedCharacterCoverage";
            const bool static_patch_depth = entry == "staticPatchDepth";
            const bool patch_depth =
                masked && (entry == "patchDepth" || static_patch_depth) && mask->pixel_entry == "patchCoverage";
            const bool character_mask = patch_depth || selector_depth ||
                (masked && entry == "characterMaskDepth" && mask->pixel_entry == "characterMaskCoverage");
            const bool atlas_mask = entry == "debrisAtlasMask";
            const bool cluster_mask = entry == "clusterMask";
            const bool debris_mask =
                masked && section.emitter_compiled_key && (atlas_mask || entry == "debrisMask" || cluster_mask);
            const auto secondary =
                scroll || character_mask || debris_mask ? surface_image(*mask, 33, textures) : std::nullopt;
            const auto alternate = selector_depth ? surface_image(*mask, 34, textures) : std::nullopt;
            const auto character_inputs = [&]() {
                return coverage && secondary && (!selector_depth || alternate) &&
                    hex_bytes(mask->shader.raster->samplers) ==
                    (patch_depth ? "c098f04100000000d298f04100000000" : "c098f04100000000");
            };
            const auto vehicle_inputs = [&]() {
                return coverage && surface_image(*mask, 33, textures) && surface_image(*mask, 34, textures) &&
                    surface_image(*mask, 35, textures) &&
                    hex_bytes(mask->shader.raster->samplers) == "c098f04100000000";
            };
            const auto valid = [&]() {
                if (gated_depth) {
                    return selections.size() == 2 && shadow != selections.end() &&
                        depth->technique == 0x2a1db9163b2990d9ull && depth->shader.stage_digests[1].empty() &&
                        position_gate(*depth) && position_gate(*shadow) &&
                        std::ranges::equal(surface_constants(*depth), surface_constants(*shadow)) &&
                        depth->shader.raster && depth->shader.raster->samplers.empty() &&
                        matches_raster(*depth,
                            depth->shader.raster->packed[7],
                            "140000000000000000000100",
                            0x37,
                            0xfc18bf800000ull) &&
                        shadow->vertex_entry == entry && depth->shader.stage_digests == shadow->shader.stage_digests &&
                        matches_raster(*shadow,
                            depth->shader.raster->packed[7],
                            "370000000000000000000100280000000000000000000100",
                            0x33,
                            0xfff6c0800000ull) &&
                        shadow->shader.raster->samplers.empty();
                }
                if (ground_stem_depth) {
                    if (selections.size() != 1 || !depth->shader.raster || !depth->shader.stage_digests[1].empty() ||
                        surface_constants(*depth).size() != 16 ||
                        hex_bytes(depth->shader.raster->samplers) != "0000f04000000000") {
                        return false;
                    }
                    return shadow_only
                        ? matches_raster(
                              *depth, 0x1c, "370000000000000000000100280000000000000000000100", 0x33, 0xfff6c0800000ull)
                        : camera_only &&
                            matches_raster(*depth, 0x1c, "140000000000000000000100", 0x37, 0xfc18bf800000ull);
                }
                if (height_mask) {
                    if (!depth->shader.raster || !depth->shader.raster->samplers.empty() ||
                        surface_constants(*depth).size() != 16 || opaque != selections.end() ||
                        !std::isfinite(
                            std::bit_cast<float>(little<std::uint32_t>(depth->instance_fields.front().value, 0)))) {
                        return false;
                    }
                    if (shadow_only) {
                        return selections.size() == 1 &&
                            matches_raster(*depth,
                                0x1c,
                                "370000000000000000000100280000000000000000000100",
                                0x33,
                                0xfff6c0800000ull);
                    }
                    return matches_raster(*depth, 0x1c, "140000000000000000000100", 0x37, 0) &&
                        (camera_only ? selections.size() == 1
                                     : selections.size() == 2 && paired_shadow(*depth, selections, textures));
                }
                if (debris_mask) {
                    if (cluster_mask && (camera_only || shadow_only)) {
                        if (selections.size() != 1 || !coverage || !secondary || !depth->shader.raster ||
                            surface_constants(*depth).size() != 48 ||
                            hex_bytes(depth->shader.raster->samplers) != "c098f04100000000") {
                            return false;
                        }
                        return shadow_only ? depth->pixel_entry == "clusterShadow" &&
                                matches_raster(*depth,
                                    0x1c,
                                    "370000000000000000000100280000000000000000000100",
                                    0x33,
                                    0xfff6c0800000ull)
                                           : depth->pixel_entry == "debrisCoverage" &&
                                matches_raster(*depth, 0x1c, "140000000000000000000100", 0x37, 0);
                    }
                    const std::uint8_t debris_raster = atlas_mask ? 0x18 : 0x1c;
                    if (usage != SectionUsage::depth_shadow || selections.size() != 2 || shadow == selections.end() ||
                        !coverage || !secondary ||
                        surface_constants(*depth).size() != (atlas_mask || cluster_mask ? 48u : 32u) ||
                        !matches_raster(*depth, debris_raster, "140000000000000000000100", 0x37, 0) ||
                        !matches_raster(*shadow,
                            debris_raster,
                            "370000000000000000000100280000000000000000000100",
                            0x33,
                            0xfff6c0800000ull)) {
                        return false;
                    }
                    for (const auto *pass : {&*depth, &*shadow}) {
                        if (pass->vertex_entry != entry ||
                            pass->pixel_entry != (atlas_mask ? "debrisAtlasCoverage" : "debrisCoverage") ||
                            !pass->shader.raster || hex_bytes(pass->shader.raster->samplers) != "c098f04100000000" ||
                            surface_image(*pass, 32, textures) != coverage ||
                            surface_image(*pass, 33, textures) != secondary ||
                            !std::ranges::equal(surface_constants(*pass), surface_constants(*depth))) {
                            return false;
                        }
                    }
                    return true;
                }
                if (weapon_mask &&
                    (single_weapon_uv !=
                            (depth->shader.stage_digests[1] !=
                                "aff12e0a71c4a5bc6f022909c5990e4b4570f698392d7d14330adb9ce74b603a") ||
                        !depth->shader.raster ||
                        draw_projection(*depth) !=
                            (depth->shader.stage_digests[1] ==
                                    "aff12e0a71c4a5bc6f022909c5990e4b4570f698392d7d14330adb9ce74b603a" ||
                                depth->shader.stage_digests[1] ==
                                    "f7bff2c9fcfec9090200e96d9e20d5f60e23e0425419920232e4591ee193798f" ||
                                depth->shader.stage_digests[1] ==
                                    "6834bd6b66e316f50e698d6278fdde6791a7134ec4b2ee4058a1523a2aa3d185"))) {
                    return false;
                }
                if (rotor) {
                    const auto words = surface_constants(*depth);
                    if (words.size() != 48 || little<std::uint32_t>(words, 12) || !depth->shader.raster ||
                        !depth->shader.raster->samplers.empty() || depth->material_bindings.size() != 1) {
                        return false;
                    }
                }
                if (shadow_only) {
                    if (camera_mask != selections.end() || opaque != selections.end() || shadow == selections.end() ||
                        !shadow->shader.raster ||
                        !matches_raster(*shadow,
                            shadow->shader.raster->packed[7],
                            "370000000000000000000100280000000000000000000100",
                            0x33,
                            0xfff6c0800000ull)) {
                        return false;
                    }
                    if (!masked) {
                        return (stem || skin || parts || shadow->vertex_entry == "staticDepth") &&
                            (rotor || shadow->material_bindings.empty());
                    }
                    const auto samplers = shadow->shader.raster->samplers;
                    if (weapon_mask) {
                        return coverage && hex_bytes(samplers) == "c098f041000000001202f04000000000";
                    }
                    if (character_mask) {
                        return character_inputs();
                    }
                    if (vehicle_shadow || part_vehicle) {
                        return vehicle_inputs();
                    }
                    if (leaf) {
                        return coverage && samplers.size() == 8 &&
                            little<std::uint64_t>(samplers, 0) == (angle_shadow ? 0x41f000c0u : 0x41f200c0u);
                    }
                    return (radial || skin_scroll || dual_scroll ||
                               (matrix_mask && (scroll || alpha || shadow->pixel_entry == "shadowCoverage")) ||
                               shadow->vertex_entry == "staticMaskDepth" || shadow->vertex_entry == "partMaskDepth") &&
                        coverage &&
                        (scroll ? secondary.has_value()
                                : radial || alpha || biased_alpha || shadow->pixel_entry == "shadowCoverage") &&
                        samplers.size() == 8 &&
                        (little<std::uint64_t>(samplers, 0) ==
                                (scroll || biased_alpha || radial || alpha ? 0x41f098c0u : 0x41f000c0u) ||
                            (shadow->vertex_entry == "partMaskDepth" && shadow->pixel_entry == "shadowCoverage" &&
                                little<std::uint64_t>(samplers, 0) == 0x41f098c0u));
                }
                if (camera_only != (shadow == selections.end()) || depth == selections.end() || !depth->shader.raster ||
                    (!wind_depth_layer && !leaf && !stem && !skin && !parts && !part_vehicle && !character_mask &&
                        !weapon_mask && !arm_mask && !arm_depth && !dither_depth && !card_depth && !atlas &&
                        !skin_scroll && !single_wind && !dual_scroll &&
                        depth->vertex_entry != (masked ? "staticMaskDepth" : "staticDepth")) ||
                    !matches_raster(*depth,
                        depth->shader.raster->packed[7],
                        "140000000000000000000100",
                        0x37,
                        masked ? 0 : 0xfc18bf800000ull)) {
                    return false;
                }
                if (masked) {
                    const auto samplers = depth->shader.raster->samplers;
                    if (card_depth) {
                        return opaque == selections.end() && coverage && !camera_only &&
                            hex_bytes(samplers) == "c098f04100000000" && paired_shadow(*depth, selections, textures);
                    }
                    if (arm_depth || dither_depth) {
                        return opaque == selections.end() && (dither_depth || mask->material_bindings.empty()) &&
                            hex_bytes(samplers) == "1202f04000000000" &&
                            (camera_only || paired_shadow(*depth, selections, textures));
                    }
                    if (arm_mask || weapon_mask) {
                        return opaque == selections.end() && coverage &&
                            hex_bytes(depth->shader.raster->samplers) == "c098f041000000001202f04000000000" &&
                            (camera_only || paired_shadow(*depth, selections, textures));
                    }
                    if (character_mask) {
                        return opaque == selections.end() && character_inputs() &&
                            (camera_only || paired_shadow(*depth, selections, textures));
                    }
                    if (part_vehicle) {
                        return opaque == selections.end() && vehicle_inputs() &&
                            (!skin_vehicle_depth || vehicle_camera || paired_shadow(*depth, selections, textures));
                    }
                    if (leaf) {
                        return (camera_only ||
                                   ((static_leaf || matrix_leaf) && paired_shadow(*depth, selections, textures))) &&
                            coverage && opaque == selections.end() && samplers.size() == 8 &&
                            little<std::uint64_t>(samplers, 0) == 0x41f000c0u;
                    }
                    return (matrix_scroll ? dual_scroll
                                          : !matrix_mask || alpha || mask->pixel_entry == "maskCoverage" ||
                                       mask->pixel_entry == "scrollCoverage") &&
                        (!uv4 || (camera_only && depth->pixel_entry == "maskCoverage")) && opaque == selections.end() &&
                        coverage &&
                        (atlas ? depth->pixel_entry == "atlasCoverage" && !material_type_collection(*depth).empty()
                               : radial || depth->pixel_entry == "maskCoverage" || biased_alpha || alpha ||
                                    (scroll && secondary)) &&
                        samplers.size() == 8 &&
                        (little<std::uint64_t>(samplers, 0) == 0x41f098c0u ||
                            (depth->pixel_entry == "maskCoverage" &&
                                little<std::uint64_t>(samplers, 0) == 0x41f000c0u)) &&
                        (camera_only || paired_shadow(*depth, selections, textures));
                }
                return depth->shader.stage_digests[1].empty() && (rotor || depth->material_bindings.empty()) &&
                    (camera_only || paired_shadow(*depth, selections, textures));
            };
            if (valid()) {
                asset::MaterialResolution resolution;
                auto &instance = resolution.instance.emplace();
                if (gated_depth) {
                    output.mesh_program = MeshProgram::static_depth;
                    instance.algorithm = "bf.gated_depth";
                    instance.params.emplace("gate_words", shader_words(surface_constants(*depth)));
                } else if (ground_stem_depth) {
                    output.mesh_program = MeshProgram::part_depth;
                    instance.algorithm = "bf.ground_stem_depth";
                    instance.params.emplace("coverage_words", shader_words(surface_constants(*depth)));
                } else if (height_mask) {
                    const bool part_height = entry == "partHeightDepth";
                    output.mesh_program = part_height ? MeshProgram::part_depth : MeshProgram::static_depth;
                    instance.algorithm = "bf.height_depth";
                    instance.params.emplace("part_height", std::vector<std::uint32_t>{part_height ? 1u : 0u});
                    instance.params.emplace("coverage_words", shader_words(surface_constants(*depth)));
                    instance.params.emplace("height_threshold",
                        std::vector<float>{
                            std::bit_cast<float>(little<std::uint32_t>(depth->instance_fields.front().value, 0))});
                } else if (debris_mask) {
                    output.mesh_program = MeshProgram::static_mask_depth;
                    instance.algorithm = atlas_mask ? "bf.atlas_debris_depth"
                        : cluster_mask              ? "bf.cluster_depth"
                                                    : "bf.debris_depth";
                    instance.params.emplace("coverage_words", shader_words(surface_constants(*depth)));
                    instance.textures.emplace("t32", material::TextureRef{*coverage});
                    instance.textures.emplace("t33", material::TextureRef{*secondary});
                } else if (dither_depth) {
                    output.mesh_program = MeshProgram::skin_depth;
                    instance.algorithm = "bf.weapon_dither";
                    instance.params.emplace("mask_words", shader_words(surface_constants(*depth)));
                } else if (arm_depth) {
                    output.mesh_program =
                        entry == "skinEightDepth" ? MeshProgram::skin_eight_depth : MeshProgram::skin_depth;
                    instance.algorithm = entry == "skinEightDepth" ? "bf.arm_eight_depth" : "bf.arm_depth";
                } else if (masked) {
                    output.mesh_program = parts ? MeshProgram::part_mask_depth : MeshProgram::static_mask_depth;
                    instance.algorithm = matrix_mask ? "bf.matrix_" : parts ? "bf.part_" : "bf.static_";
                    instance.algorithm += scroll ? "scroll_depth" : alpha ? "alpha_depth" : "mask_depth";
                    if (card_depth) {
                        const bool dual = entry == "cardEightDepth";
                        output.mesh_program = dual ? MeshProgram::skin_eight_depth : MeshProgram::skin_depth;
                        instance.algorithm = "bf.card_depth";
                        instance.params.emplace("mask_words", shader_words(surface_constants(*mask)));
                        instance.params.emplace("dual_weights", std::vector<std::uint32_t>{dual ? 1u : 0u});
                    } else if (weapon_mask) {
                        output.mesh_program = static_weapon_mask ? MeshProgram::static_depth : MeshProgram::skin_depth;
                        instance.algorithm = "bf.weapon_mask_depth";
                        auto words = shader_words(surface_constants(*depth));
                        const auto layout = static_weapon_mask ? (single_weapon_uv ? 4u : 3u)
                            : words.size() == 4                ? 2u
                            : single_weapon_uv                 ? 1u
                                                               : 0u;
                        words.resize(8);
                        instance.params.emplace("mask_words", std::move(words));
                        instance.params.emplace("mask_layout", std::vector<std::uint32_t>{layout});
                        instance.params.emplace("unbiased", std::vector<std::uint32_t>{unbiased_weapon ? 1u : 0u});
                        instance.params.emplace("scope_word", shader_words(depth->instance_fields.front().value));
                    } else if (arm_mask) {
                        output.mesh_program = MeshProgram::skin_eight_depth;
                        instance.algorithm = arm_wind_mask ? "bf.arm_wind_mask_depth" : "bf.arm_mask_depth";
                    } else if (character_mask) {
                        const bool compact = entry == "characterMaskDepth" || patch_depth
                            ? mask->compact_mask
                            : mask->four_weights && !mask->float_position;
                        output.mesh_program = static_patch_depth ? MeshProgram::static_depth
                            : compact                            ? MeshProgram::skin_depth
                                                                 : MeshProgram::skin_eight_depth;
                        if (patch_depth) {
                            instance.params.emplace(
                                "static_surface", std::vector<std::uint32_t>{unsigned(static_patch_depth)});
                        }
                        instance.algorithm = patch_depth ? "bf.patch_depth"
                            : selector_depth             ? "bf.character_selector_depth"
                                                         : "bf.character_mask_depth";
                        if (patch_depth && !bind_patches(*mask, instance, false)) {
                            return false;
                        }
                        if (selector_depth) {
                            instance.textures.emplace("t34", material::TextureRef{*alternate});
                        }
                        instance.params.emplace("mask_words", shader_words(surface_constants(*mask)));
                        instance.textures.emplace("t33", material::TextureRef{*secondary});
                    } else if (vehicle_shadow || part_vehicle) {
                        output.mesh_program =
                            part_vehicle ? MeshProgram::part_vehicle_depth : MeshProgram::vehicle_shadow;
                        instance.algorithm = part_vehicle ? "bf.part_vehicle_depth" : "bf.vehicle_shadow";
                        if (part_vehicle) {
                            instance.params.emplace("depth_layout",
                                std::vector<std::uint32_t>{skin_vehicle_depth ? 2u
                                        : single_vehicle_shadow               ? 1u
                                                                              : 0u});
                        }
                        instance.params.emplace("mask_words", shader_words(surface_constants(*mask)));
                        std::vector<std::uint32_t> damage(12);
                        for (const auto &field : mask->instance_fields) {
                            if (field.source == "depot") {
                                damage[(field.offset < 16
                                               ? field.offset
                                               : field.offset - (part_vehicle && !vehicle_camera ? 68 : 72)) /
                                    4] = little<std::uint32_t>(field.value, 0);
                            }
                        }
                        instance.params.emplace("damage_words", std::move(damage));
                        for (std::uint32_t slot = 33; slot <= 35; ++slot) {
                            instance.textures.emplace(
                                std::format("t{}", slot), material::TextureRef{*surface_image(*mask, slot, textures)});
                        }
                    } else if (radial) {
                        instance.algorithm = "bf.radial_depth";
                        instance.params.emplace("coverage_words", shader_words(surface_constants(*depth)));
                        if (!retain_radial_value(*depth, instance, prepared.payload.bytes, failure)) {
                            return false;
                        }
                    } else if (leaf) {
                        const bool simple_shadow = shadow_only && !angle_shadow;
                        output.mesh_program = simple_shadow ? MeshProgram::leaf_shadow : MeshProgram::leaf_depth;
                        instance.algorithm = billboard_leaf ? "bf.billboard_leaf_depth"
                            : simple_shadow                 ? "bf.leaf_shadow"
                                                            : "bf.leaf_depth";
                        if (!simple_shadow) {
                            instance.params.emplace("coverage_words", shader_words(surface_constants(*depth)));
                        }
                    } else if (uv4) {
                        output.mesh_program = MeshProgram::part_mask_depth_uv4;
                        instance.algorithm = "bf.part_mask_depth_uv4";
                    } else if (atlas) {
                        output.mesh_program = MeshProgram::atlas_depth;
                        instance.algorithm = "bf.atlas_depth";
                        instance.params.emplace("coverage_words", shader_words(surface_constants(*depth)));
                        instance.params.emplace("collection_words", shader_words(material_type_collection(*depth)));
                    } else if (biased_alpha) {
                        instance.algorithm = "bf.part_biased_alpha_depth";
                        instance.params.emplace("coverage_words", shader_words(surface_constants(*depth)));
                    } else if (scroll) {
                        if (skin_scroll) {
                            instance.algorithm = "bf.skin_scroll_depth";
                            output.mesh_program = MeshProgram::skin_depth;
                        } else if (rotor_mask) {
                            instance.algorithm = "bf.rotor_mask_depth";
                            output.mesh_program = MeshProgram::part_mask_depth_uv4;
                        } else if (single_wind) {
                            output.mesh_program = MeshProgram::wind_layer_mask_depth;
                            instance.algorithm = "bf.wind_single_mask_depth";
                        } else if (shifted_scroll) {
                            instance.algorithm = "bf.shifted_scroll_depth";
                        } else if (wind_mask) {
                            instance.algorithm =
                                wind_part_mask ? "bf.wind_part_mask_depth" : "bf.wind_layer_mask_depth";
                            output.mesh_program = MeshProgram::wind_layer_mask_depth;
                        } else if (dual_scroll) {
                            instance.algorithm = matrix_scroll ? "bf.matrix_dual_scroll_depth"
                                : parts                        ? "bf.part_dual_scroll_depth"
                                                               : "bf.static_dual_scroll_depth";
                        }
                        instance.params.emplace("coverage_words", shader_words(surface_constants(*depth)));
                        instance.textures.emplace("t33", material::TextureRef{*secondary});
                    }
                    instance.textures.emplace("t32", material::TextureRef{*coverage});
                } else if (stem) {
                    output.mesh_program = MeshProgram::stem_depth;
                    instance.algorithm = "bf.stem_depth";
                } else if (skin) {
                    output.mesh_program = eight ? MeshProgram::skin_eight_depth : MeshProgram::skin_depth;
                    instance.algorithm = wind_depth ? "bf.skin_wind_depth"
                        : eight                     ? "bf.skin_eight_depth"
                                                    : "bf.skin_depth";
                } else {
                    output.mesh_program = parts && !static_rotor ? MeshProgram::part_depth : MeshProgram::static_depth;
                    instance.algorithm = wind_part_depth ? "bf.wind_part_depth"
                        : wind_depth_layer               ? "bf.wind_layer_depth"
                        : rotor                          ? "bf.rotor_depth"
                        : matrix_depth                   ? "bf.matrix_depth"
                        : parts                          ? "bf.part_depth"
                                                         : "bf.static_depth";
                }
                if (rotor) {
                    instance.params.emplace("rotation_words", shader_words(surface_constants(*depth)));
                    instance.params.emplace("static_rotor", std::vector<std::uint32_t>{static_rotor ? 1u : 0u});
                }
                instance.state.two_sided = depth->shader.raster->cull == 0;
                if (stem || leaf) {
                    instance.params.emplace("plant_layout",
                        std::vector<std::uint32_t>{entry == "matrixWindLeafDepth" || entry == "matrixWindStemDepth"
                                ? 10u
                                : matrix_leaf                                             ? 9u
                                : grass                                                   ? 8u
                                : sway_mask                                               ? 7u
                                : entry == "windLeafDepth"                                ? 11u
                                : entry == "fixedLeafDepth"                               ? 6u
                                : static_leaf || entry == "staticLeafShadow"              ? 4u
                                : entry == "rigidLeafDepth" || entry == "rigidLeafShadow" ? 2u
                                : part_plant_depth                                        ? 1u
                                                                                          : 0u});
                }
                instance.params.emplace("draw_flags",
                    std::vector<std::uint32_t>{(std::uint32_t{depth->shader.raster->stencil_reference} << 24) |
                        depth->shader.raster->packed[7] | (depth->mirrored ? 0x200u : 0u) |
                        ((depth->card_float_uv || depth->compact_mask) ? 0x4000u : 0u) |
                        (depth->float_position ? 0x1000u : 0u) | (depth->four_weights ? 0x8000u : 0u) |
                        (draw_projection(*depth) ? 0x10000u : 0u) |
                        (camera_only          ? 0x400u
                                : shadow_only ? 0x800u
                                              : 0u)});
                instance.label = prepared.logical_key;
                resolution.source_preparation = asset::MaterialSourcePreparation::ready;
                resolution.support = {true, material::SupportLevel::partial_previewable, {}};
                resolution.support.issues.push_back({material::IssueSeverity::warning,
                    "execution",
                    "bf_shadow_view",
                    "native_draw",
                    shadow_only ? "This section only casts shadows in the preview projection."
                        : camera_only
                        ? "Camera depth uses zero stencil reference. This section declares no OpaqueShadows technique."
                        : "Camera depth uses zero stencil reference. Shadows use a single preview projection."});
                if ((part_plant_depth || entry == "matrixWindLeafDepth" || entry == "matrixWindStemDepth") &&
                    section.wind_branches && section.wind_branches->outside) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_wind_index_outside",
                        "wind",
                        std::format(
                            "{} vertices exceed the {}-row local wind table. Branch rotation is unavailable for this depth section.",
                            section.wind_branches->outside,
                            section.wind_branches->rows)});
                }
                if (grass) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_wind_unavailable",
                        "wind",
                        "Grass coverage uses the cleared wind field. Dynamic bend and pivot lookup are unavailable."});
                }
                if (arm_mask || arm_depth || weapon_mask || dither_depth) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_scope_punch_hole",
                        "native_draw",
                        "Depth coverage uses the native unscoped input. Scope lens masks and gameplay FOV are unavailable."});
                }
                report_initial_edge(*depth, resolution);
                if (ground_stem_depth && !defer_terrain_pages) {
                    resolution.source_preparation = asset::MaterialSourcePreparation::unavailable;
                    resolution.support.level = material::SupportLevel::partial_blocked;
                    resolution.diagnostic = asset::DataDiagnostic{
                        "bf_ground_height_required", "BF stem depth requires primary height pages"};
                }
                prepared.adaptation = asset::MaterialAdaptation{0, {std::move(resolution)}};
                return true;
            }
        }
        if (surface && output.mesh_program != MeshProgram::none) {
            const bool forward_opaque =
                output.mesh_program == MeshProgram::forward_opaque || output.mesh_program == MeshProgram::gated_opaque;
            const bool effect = output.mesh_program == MeshProgram::forward_effect;
            const bool selector_alpha = output.mesh_program == MeshProgram::selector_alpha;
            const bool meniscus = output.mesh_program == MeshProgram::skin_meniscus;
            const bool glass = meniscus || output.mesh_program == MeshProgram::static_radial_glass ||
                output.mesh_program == MeshProgram::skin_visor || output.mesh_program == MeshProgram::skin_canopy ||
                output.mesh_program == MeshProgram::skin_glass || output.mesh_program == MeshProgram::rigid_glass ||
                output.mesh_program == MeshProgram::scroll_mask || output.mesh_program == MeshProgram::static_glass ||
                output.mesh_program == MeshProgram::pool || output.mesh_program == MeshProgram::pane;
            const bool pool_pre = surface->technique == transparent_pre_technique;
            const bool water_screen = output.mesh_program == MeshProgram::water_screen;
            if (auto instance = water_screen ? water_screen_instance(*surface, selections)
                    : pool_pre               ? pool_pre_instance(*surface, selections, textures)
                    : effect                 ? effect_instance(*surface, textures)
                    : selector_alpha         ? selector_instance(*surface, textures)
                    : glass                  ? glass_instance(*surface, textures, selections)
                                             : surface_instance(*surface, selections, textures, output.camera_depth)) {
                asset::MaterialResolution resolution;
                if (instance->algorithm == "bf.patch" && !bind_patches(*surface, *instance, true)) {
                    return false;
                }
                const bool height = requires_ground_height_only(instance->algorithm);
                const bool ground = requires_ground_surface(instance->algorithm);
                // 4ce80ebc 的 set0 只有两张图，没有可重绑定的 cb1。
                if (!water_screen && !pool_pre && output.mesh_program != MeshProgram::uv_split &&
                    instance->algorithm != "bf.gated_opaque" && instance->algorithm != "bf.forward_opaque" &&
                    instance->algorithm != "bf.constant_surface" && instance->algorithm != "bf.packed_pair" &&
                    !retain_surface(*surface, *instance, prepared.payload.bytes, failure)) {
                    return false;
                }
                // 面部程序已由 surface_instance 核对深度叶及其光栅状态。发片使用独立区段。
                // 泪膜的 CustomBlurRaster 只写模糊遮罩，不能当作相机深度叶。
                if (output.mesh_program == MeshProgram::skin_face ||
                    (output.mesh_program == MeshProgram::skin_fiber && surface->pixel_entry == "lashGBuffer")) {
                    output.camera_depth = CameraDepth::paired;
                } else if (surface->technique == transparent_technique &&
                    transparent_camera_read_only(*surface, selections)) {
                    output.camera_depth = CameraDepth::transparent_only;
                }
                if (!character_scalars.empty() && instance->params.contains("instance_words")) {
                    for (const auto &field : surface->instance_fields) {
                        if (field.source == "character_surface_scalars") {
                            character_scalars.at(hex_bytes(field.identity)).bound = true;
                        }
                    }
                }
                // draw_flags 高字节仅携带当前排列的模板值，独立深度区段使用自己的排列。
                if (surface->shader.raster && surface->shader.raster->stencil_reference) {
                    auto &flags = std::get<std::vector<std::uint32_t>>(instance->params.at("draw_flags")).front();
                    flags |= std::uint32_t{surface->shader.raster->stencil_reference} << 24;
                }
                instance->label = prepared.logical_key;
                resolution.instance = std::move(instance);
                resolution.source_preparation = asset::MaterialSourcePreparation::ready;
                resolution.support = {true, material::SupportLevel::partial_previewable, {}};
                resolution.support.issues.push_back({material::IssueSeverity::warning,
                    "execution",
                    forward_opaque       ? "bf_forward_exposure"
                        : water_screen   ? "bf_water_screen_view"
                        : effect         ? "bf_effect_view"
                        : selector_alpha ? "bf_selector_view"
                        : glass          ? "bf_direct_only"
                                         : "bf_tile_lighting_partial",
                    "native_draw",
                    forward_opaque
                        ? "Ordinary view HDR exposure uses the initial scene exposure. Special view overrides and adaptation are unavailable."
                        : water_screen
                        ? "Waterline uses ocean depth tested against the opaque view and packed normal votes without view history. Missing samples or signed interpolation overflow exclude the affected waterline segment from both screen passes. Opaque depth and depot weight drive shading with unit visibility and exposure. No foreground, atmosphere or runtime overrides."
                        : effect ? surface->pixel_entry == "radiantFlowForward"
                            ? "Additive radiance uses the effects collection, scene exposure and preview clock. Unit distance visibility. No fog or foreground."
                            : surface->vertex_entry == "softFlowVertex"
                            ? "Soft flow reads opaque depth, scene exposure and preview time. Unit distance visibility. No fog, participating media or foreground."
                            : "Clear view with unit exposure and distance visibility. Participating media, sky fog and foreground are disabled. RenderTime.x uses the preview clock."
                        : selector_alpha
                        ? "Uses source selector weights, unit distance visibility and no atmospheric scattering or foreground pass."
                        : meniscus
                        ? "Additive eye film uses direct diffuse sunlight and unshadowed local lighting at unit exposure."
                        : glass
                        ? "Forward glass supports single-layer directional shadows and unshadowed map point, spot and rectangular lights at unit exposure, without probes or fog."
                        : output.mesh_program == MeshProgram::skin_fiber
                        ? "Fiber surfaces use the selected depth and edge techniques with a single directional shadow projection."
                        : output.mesh_program == MeshProgram::skin_face
                        ? "Single directional shadow projection, static environment transmission and split diffuse scattering. No world GI or probes."
                        : "Single directional shadow projection, unshadowed punctual and rectangular map lights, and material RT3 before probes. Unit screen visibility and scales. Transmission requires a visual environment. Shadow quality 0, without high quality thickness filtering or profile depth bias. No world GI."});
                resolution.support.issues.push_back({material::IssueSeverity::warning,
                    "execution",
                    "bf_scene_inputs",
                    "raster",
                    "Standalone view uses zero stencil reference and mip bias"});
                if (ground) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "algorithm",
                        "bf_ground_resident_pages",
                        "native_draw",
                        "Fixed ground pages use static initial displacement settings. Fragments requiring incomplete bilinear footprints are excluded."});
                }
                if (paired_transparency) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_transparent_view_selection",
                        "native_draw",
                        "Both Transparent and TransparentDepth use the same stages and layouts. Ordinary preview selects Transparent. Runtime depth activation is unknown."});
                }
                if (meniscus) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_meniscus_inputs",
                        "native_draw",
                        "Transparent and custom blur with preview depth and FOV. No foreground, probes or transmission profile."});
                } else if (glass) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_glass_inputs",
                        "native_draw",
                        (resolution.instance->algorithm == "bf.clear_glass" ||
                            surface->pixel_entry == "vehicleGlassForward")
                            ? "Full-resolution distortion with unit visibility and direct lighting. Alternate resolution, fog and probes are unavailable."
                            : pool_pre
                            ? "Full-resolution distortion at the default scale, transparent pre-depth and direct lighting. Single-pass Gaussian pyramid and unit distance visibility. No atmospheric scattering or probes."
                            : surface->pixel_entry == "scrollMaskForward"
                            ? "Scrolling masks use the preview clock, direct lighting, scene exposure and unit distance visibility. No foreground, atmosphere or probes."
                            : surface->pixel_entry == "poolForward"
                            ? "Direct lighting at unit exposure and distance visibility. Distortion, foreground, atmosphere and probes are not executed."
                            : (surface->pixel_entry == "paneMaskSingle" || surface->pixel_entry == "paneMaskForward" ||
                                  surface->pixel_entry == "paneLayerForward" ||
                                  surface->pixel_entry == "paneLayerSingle" ||
                                  surface->pixel_entry == "damageLayerAlpha")
                            ? "Premultiplied transparency with direct lighting, single-layer sun shadows and unit distance visibility. No local shadows, GI, fog, thermal or foreground pass."
                            : "Transparent uses direct lighting, single-layer sun shadows and dual-source transmission. No cascades, local shadows, fog, GI, probes, scene overrides, thermal or foreground pass."});
                }
                if (surface->pixel_entry == "paletteGBuffer") {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_intact_palette",
                        "native_draw",
                        "Intact view uses nonzero instance +156 for source colors and zero +228 for damage. Runtime stripe, damage volume and RenderLayersDispatch are not executed."});
                }
                if (surface->pixel_entry == "matrixIntactLayered" || surface->pixel_entry == "intactLayered" ||
                    surface->pixel_entry == "intactLayeredMask" || surface->pixel_entry == "windIntactMask" ||
                    surface->pixel_entry == "matrixIntactUV4" || surface->pixel_entry == "intactUV4" ||
                    surface->pixel_entry == "intactUV4Mask") {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_intact_color_view",
                        "native_draw",
                        surface->pixel_entry == "windIntactMask"
                            ? "Intact preview uses material color at +68 and disables damage at +140. Runtime values are unknown."
                            : "Standalone intact view selects nonzero instance +64 for material color and zero +136 for damage. Runtime values and screen stripe selection are unknown."});
                }
                if (output.mesh_program == MeshProgram::glazed &&
                    std::ranges::find(selections, 0x4c1b39b4b7f307c3ull, &ShaderSelection::technique) !=
                        selections.end()) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_auxiliary_uint_unavailable",
                        "native_draw",
                        "Auxiliary integer target 4c1b39b4b7f307c3 requires a separate view input and is not executed."});
                }
                report_initial_edge(*surface, resolution);
                if (surface->pixel_entry == "groundBlendUV2GBuffer" || surface->pixel_entry == "localBlendGBuffer" ||
                    surface->pixel_entry == "groundBlendGBuffer" || surface->pixel_entry == "intactGBuffer" ||
                    surface->pixel_entry == "intactLayerGBuffer" || surface->pixel_entry == "rotorProjectedLayer") {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_destruction_disabled",
                        "native_draw",
                        "Intact state only. No runtime distance field or damage atlas is bound."});
                }
                if (output.mesh_program == MeshProgram::skin_fiber && surface->pixel_entry != "hairSimpleGBuffer") {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_fiber_inputs",
                        "native_draw",
                        "Fiber surfaces use sun and unshadowed punctual lighting. Area lights, probes, fog and runtime distance fade are unavailable."});
                }
                if (output.mesh_program == MeshProgram::skin_face &&
                    (surface->vertex_entry == "rigidFaceVertex" || surface->vertex_entry == "faceVertex" ||
                        surface->vertex_entry == "rigidStandardFaceVertex" ||
                        surface->vertex_entry == "standardFaceVertex")) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_face_inputs",
                        "native_draw",
                        "Face uses original depot coefficients without live expression or weather updates. Screen-space scattering requires a visual environment and perspective projection. Local skin lights are unshadowed."});
                }
                if (scope_projection(resolution.instance->algorithm) &&
                    std::get<std::vector<std::uint32_t>>(resolution.instance->params.at("reticle_compensation"))
                        .front()) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_scope_projection",
                        "lens_zoom_fovs",
                        "The native reticle width depends on LensZoom and both scope FOVs. Provide lens_zoom_fovs with both angles in radians."});
                }
                if (surface->pixel_entry == "staticRadialForward" || surface->pixel_entry == "scopeForward" ||
                    surface->pixel_entry == "radialForward") {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_scope_view",
                        "native_draw",
                        "Lens projection uses the preview camera and unscoped depth. Gameplay scope state is not inferred from the preview camera."});
                }
                if (draw_projection(*surface)) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_draw_projection",
                        "native_draw",
                        "Draw projection uses the preview camera and its submitted history. Gameplay camera overrides are unavailable."});
                }
                if (surface->pixel_entry == "responseCharacterGBuffer") {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_character_response_view",
                        "native_draw",
                        "Response uses static environment profiles and preview projection without live quality changes."});
                }
                if (output.mesh_program == MeshProgram::skin_character ||
                    output.mesh_program == MeshProgram::static_character) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_character_inputs",
                        "native_draw",
                        "Character uses still air, source collection defaults, preview light direction and unit radiance scales without gameplay overrides."});
                }
                if (output.mesh_program == MeshProgram::skin_weapon ||
                    output.mesh_program == MeshProgram::static_weapon) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_weapon_inputs",
                        "native_draw",
                        "Weapon uses original Depot draw and instance fields, unit exposure and radiance scales, without gameplay overrides."});
                }
                if (output.mesh_program == MeshProgram::skin_blade || output.mesh_program == MeshProgram::skin_gauges ||
                    surface->pixel_entry == "vehicleBody") {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_vehicle_inputs",
                        "native_draw",
                        "Vehicle uses depot values without live telemetry, projected emblems or runtime damage."});
                }
                if ((output.mesh_program == MeshProgram::static_lens ||
                        output.mesh_program == MeshProgram::skin_lens) &&
                    surface->pixel_entry == "lensGBuffer") {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_lens_view",
                        "native_draw",
                        "Lens sample axes use the preview camera basis. World camera inputs are not available."});
                }
                if (output.mesh_program == MeshProgram::skin_coating_array ||
                    output.mesh_program == MeshProgram::static_coating_array ||
                    output.mesh_program == MeshProgram::rigid_coating_array ||
                    output.mesh_program == MeshProgram::rigid_panel ||
                    output.mesh_program == MeshProgram::static_panel ||
                    output.mesh_program == MeshProgram::rigid_paint ||
                    output.mesh_program == MeshProgram::static_paint) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_paint_inputs",
                        "native_draw",
                        "Preview uses depot instance values without scene overrides or secondary techniques."});
                }
                if (output.mesh_program == MeshProgram::rigid_coating ||
                    output.mesh_program == MeshProgram::static_coating) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_coating_inputs",
                        "native_draw",
                        "Preview uses depot instance values, a frozen pulse phase and unit radiance scale. Scene overrides are not applied."});
                }
                if (output.mesh_program == MeshProgram::leaf) {
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        "bf_leaf_lighting",
                        "native_draw",
                        "Leaf radiance uses the original lighting collection and preview sun illuminance, without scene collection overrides."});
                }
                // fa880689 %185..187。全零区段不引用任何风场槽。
                const bool branch_program = branch_surface(surface->vertex_entry);
                const bool bypass_wind =
                    branch_program && section.wind_branches && !section.wind_branches->indexed_vertices;
                if (!bypass_wind &&
                    ((output.mesh_program == MeshProgram::stem && surface->vertex_entry != "rigidStem" &&
                         surface->vertex_entry != "groundStem" && surface->vertex_entry != "matrixStem") ||
                        (output.mesh_program == MeshProgram::leaf && surface->vertex_entry != "rigidLeaf" &&
                            surface->vertex_entry != "matrixLeaf" && surface->vertex_entry != "staticLeaf" &&
                            surface->vertex_entry != "fixedLeaf" && surface->vertex_entry != "staticLeafColor6") ||
                        output.mesh_program == MeshProgram::wind_uv4 ||
                        output.mesh_program == MeshProgram::wind_cloth ||
                        (output.mesh_program == MeshProgram::wind_cable && surface->vertex_entry == "windCable"))) {
                    const auto &environment = appearance.shading_environment;
                    const bool outside = branch_program && section.wind_branches && section.wind_branches->outside;
                    const bool integrated = branch_program && section.wind_branches && !outside && environment &&
                        environment->format == "frostbite.visual_environment" && environment->version == 3 &&
                        environment->bytes.size() == 156 * sizeof(float) &&
                        little<std::uint32_t>(environment->bytes, 130 * sizeof(float)) == 0x3ff;
                    resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "execution",
                        outside          ? "bf_wind_index_outside"
                            : integrated ? "bf_wind_global_only"
                                         : "bf_wind_unavailable",
                        "wind",
                        outside
                            ? std::format(
                                  "{} vertices exceed the {}-row local wind table. Branch rotation is unavailable for this surface.",
                                  section.wind_branches->outside,
                                  section.wind_branches->rows)
                            : integrated
                            ? "MeshWind uses the selected global wind profile without local fields or weather blending"
                            : "Standalone view uses calm wind"});
                }
                // 保留已核验的原生输入和网格流，组合世界提供页表之前禁止执行。
                if ((height || ground || requires_terrain_colour(resolution.instance->algorithm)) &&
                    !defer_terrain_pages) {
                    resolution.source_preparation = asset::MaterialSourcePreparation::unavailable;
                    resolution.support.level = material::SupportLevel::partial_blocked;
                    resolution.diagnostic = asset::DataDiagnostic{height ? "bf_ground_height_required"
                            : ground                                     ? "bf_ground_required"
                                                                         : "bf_terrain_colour_required",
                        height       ? "BF material requires primary height pages"
                            : ground ? "BF material requires composed world surface pages and its native blend inputs"
                                     : "BF material requires a world ColorMap indirection and atlas"};
                }
                prepared.adaptation = asset::MaterialAdaptation{0, {std::move(resolution)}};
                return true;
            }
        }
        asset::MaterialResolution unresolved;
        unresolved.source_preparation = asset::MaterialSourcePreparation::unavailable;
        const bool partial = std::ranges::any_of(selections, [](const ShaderSelection &item) {
            return (item.technique == 0x22e9bcaf4a01760bull || item.technique == 0x358a9d1d94f2824dull ||
                       item.technique == forward_opaque_technique || item.technique == 0x9aa440ed54361fc0ull) &&
                !item.pixel_entry.empty();
        });
        unresolved.support = {
            true, partial ? material::SupportLevel::partial_blocked : material::SupportLevel::unresolved, {}};
        if (usage != SectionUsage::surface) {
            const bool selected = std::ranges::any_of(selections, [](const ShaderSelection &item) {
                return item.leaf.has_value();
            });
            unresolved.support.level =
                selected ? material::SupportLevel::partial_blocked : material::SupportLevel::unresolved;
            unresolved.diagnostic = asset::DataDiagnostic{usage == SectionUsage::auxiliary ? "bf_auxiliary_unresolved"
                    : usage == SectionUsage::shadow                                        ? "bf_shadow_unresolved"
                                                                                           : "bf_depth_unresolved",
                std::format("BF {} section {:016x} has {}",
                    usage == SectionUsage::auxiliary    ? "auxiliary"
                        : usage == SectionUsage::shadow ? "shadow"
                                                        : "depth",
                    key,
                    selected ? "no executable native draw" : "no selected shader leaf")};
        } else if (target.selection) {
            const auto &descriptor = target.connection ? target.connection->target : target.depot;
            unresolved.diagnostic = asset::DataDiagnostic{"bf_runtime_target_required",
                std::format(
                    "BF surface {:016x} record {} requires runtime pixels for set1 t1 ({} {}x{}, asset {}). The screen shader is unresolved.",
                    key,
                    target.selection->record,
                    target.connection ? "placement" : "depot",
                    descriptor.width,
                    descriptor.height,
                    descriptor.asset)};
        } else if (const auto particle = std::ranges::find_if(selections,
                       [](const ShaderSelection &item) {
            // 27309814 的粒子表面及体积贴花都绑定粒子数据和属性表。两种贴花技术
            // 仍独立选叶，不能由共享的 set1/set2 推导顶点解码或混合方式。
            const auto &shader = item.shader;
            const bool particle_surface = item.technique == 0x9aa440ed54361fc0ull;
            const bool volume = item.technique == 0x43afd4c16b9b902dull || item.technique == 0x22e9bcaf4a01760bull;
            if (!item.leaf || item.compute || shader.shared.size() < 48) {
                return false;
            }
            const auto draw = little<std::uint64_t>(shader.shared, 32);
            const auto instance = little<std::uint64_t>(shader.shared, 40);
            // c7bebcd0 / ee6f1faf 由 b0[1] 定位发射器，不读取独立网格的 TEXCOORD15。
            return ((particle_surface || volume) && draw == 4306760266667086581ull &&
                       instance == 7868310039692252687ull) ||
                ((particle_surface || volume) && draw == 12727719123297204080ull && instance == 0);
        });
            particle != selections.end()) {
            unresolved.diagnostic = asset::DataDiagnostic{"bf_particle_state_required",
                std::format(
                    "BF particle mesh {:016x} record {} leaf {} requires emitter GraphSettings, ParticleBuffer (t0), PropertiesBuffer (t1) and, when sorted, SortedIndexBuffer (t2).",
                    key,
                    particle->record,
                    *particle->leaf)};
        } else if (partial) {
            const auto display = std::ranges::find_if(selections, [](const ShaderSelection &item) {
                return item.pixel_entry == "displayGBuffer" || item.pixel_entry == "compactDisplayGBuffer";
            });
            if (display != selections.end()) {
                const auto words = surface_constants(*display);
                const bool compact = display->pixel_entry == "compactDisplayGBuffer";
                const unsigned control = compact ? 160 : 192;
                if (words.size() == (compact ? 192 : 288)) {
                    const auto rows = little<std::int32_t>(words, control + 8);
                    const auto columns = little<std::int32_t>(words, control + 12);
                    if (rows <= 0 || columns <= 0) {
                        unresolved.diagnostic = asset::DataDiagnostic{"bf_atlas_dimensions_invalid",
                            std::format(
                                "BF display {:016x} has invalid native atlas dimensions {} x {} (columns cb1+{}, rows cb1+{})",
                                key,
                                columns,
                                rows,
                                control + 12,
                                control + 8)};
                    } else if (little<std::uint32_t>(words, control) &&
                        (display->instance_fields.size() < 3 ||
                            !fixture_parameter(display->instance_fields[2].source))) {
                        unresolved.diagnostic = asset::DataDiagnostic{"bf_fixture_source_required",
                            std::format(
                                "BF display {:016x} requires placement ColorIntensity at set2 +8 (enabled by cb1+{})",
                                key,
                                control)};
                    }
                }
            }
            if (!unresolved.diagnostic && std::ranges::any_of(selections, [](const ShaderSelection &item) {
                return (item.pixel_entry == "fixtureGBuffer" || item.pixel_entry == "fixtureCategory1" ||
                           item.pixel_entry == "matrixFixtureGBuffer") &&
                    item.instance_fields.size() > 2 && item.instance_fields[2].offset == 8 &&
                    item.instance_fields[2].source == "missing";
            })) {
                unresolved.diagnostic = asset::DataDiagnostic{"bf_fixture_source_required",
                    std::format("BF fixture {:016x} requires placement ColorIntensity at set2 +8", key)};
            }
            if (!unresolved.diagnostic) {
                unresolved.diagnostic = asset::DataDiagnostic{"bf_program_incomplete",
                    std::format("BF pixel inputs resolved but the draw program is incomplete for key {:016x}", key)};
            }
        } else {
            unresolved.diagnostic = asset::DataDiagnostic{"bf_algorithm_unresolved",
                std::format("Frostbite section has no native surface algorithm for key {:016x}", key)};
        }
        prepared.adaptation = asset::MaterialAdaptation{0, {std::move(unresolved)}};
        return true;
    }

    bool record_section_material_failure(const asset::MeshData &mesh,
        std::string_view mesh_name,
        std::uint64_t base_key,
        std::optional<std::uint64_t> selected_key,
        asset::AppearanceData &appearance,
        diagnostics::Failure issue,
        diagnostics::Failure &failure) {
        if (issue.code != "bf_transparent_depth_absent" && issue.code != "unsupported_content" &&
            issue.code != "missing_dependency" && issue.code != "ambiguous_dependency") {
            failure = std::move(issue);
            return false;
        }
        auto context = std::format(" [mesh {} section {} base key {:016x}", mesh_name, mesh.surface_index, base_key);
        if (selected_key) {
            context += std::format(", selected key {:016x}", *selected_key);
        }
        context += ']';
        appearance.model_slots.push_back({mesh.material_slot,
            {},
            asset::DataDiagnostic{std::move(issue.code), issue.message + localization::Text(std::move(context))},
            {}});
        return true;
    }

    bool BundleMaterials::add_character_scalar(std::string_view identity, float value, diagnostics::Failure &failure) {
        // 27309814 actor_soldier_npc 组件 +40 的记录与 presex_soldier_weathering 输出身份交集，仅标量。
        // presex_soldier_shader_sovis 与 spc_soldier_sovis 共同声明的 EmissiveIntensity。
        static constexpr std::string_view fields[]{"82780529099dbd2ec1b1a0140180aced",
            "7175e837f2133999c1b1a0140180b49d",
            "526190ed7db012b2c1b1a0140180512c",
            "e3f93ada058d6a48c1b1a01401802854",
            "244ec1e717448158c1b1a01401809a46",
            "3f389b6d01f42cfac1b1a0140180b09d",
            "d011bd2fe9b49bc3c1b1a0140180b69d",
            "1e7b0f4d98403d4cc1b1a0140180b0e4",
            "91b6fd301c1a1647c1b1a01401803720",
            "561bf3fcc071ee1ac1b1a0140180127a",
            "8fe92614d52305cdc1b1a0140180711a",
            "5cb80e2d2fe528adc1b1a0140180ace4",
            "98927be9b09b9f55c1b1a0140180aee4",
            "9df03affc78b88aac1b1a01401804503",
            "2824bbaa0e31bb07c1b1a0140180db6b",
            "afc187fb2ebd2ad5c1b1a01401804703"};
        if (!std::ranges::contains(fields, identity) || !std::isfinite(value)) {
            return invalid_content(failure, "Unverified BF soldier surface scalar");
        }
        if (!character_scalars
                .try_emplace(std::string(identity), CharacterScalar{std::bit_cast<std::array<std::uint8_t, 4>>(value)})
                .second) {
            return invalid_content(failure, "Repeated BF soldier surface scalar");
        }
        return true;
    }

    bool BundleMaterials::validate_character_scalars(diagnostics::Failure &failure) const {
        for (const auto &[identity, input] : character_scalars) {
            if (!input.bound) {
                return unavailable_content(
                    failure, std::format("No prepared BF character surface binds surface field {}", identity));
            }
        }
        return true;
    }

    bool BundleMaterials::add_character_patch(Body source, diagnostics::Failure &failure) {
        Ebx ebx;
        if (!ebx.parse(source.bytes, failure)) {
            return false;
        }
        if (ebx.objects.empty() || ebx.type(ebx.object(0)) != "ce02ce54721d0cac107ee516dbe1e749" ||
            ebx.signature(ebx.object(0)) != "79e3c67e") {
            return unavailable_content(failure, "Frostbite patch bundle has an unverified root layout");
        }
        std::size_t container;
        if (!ebx.internal(ebx.object(0) + 32, container, failure)) {
            return false;
        }
        if (ebx.type(container) != "f0e74e9e74d275c476f65cee1c2e547d" || ebx.signature(container) != "7301b133") {
            return unavailable_content(failure, "Frostbite patch bundle has an unverified container layout");
        }
        View members;
        if (!ebx.array(container + 104, 8, members, failure)) {
            return false;
        }
        if (members.size() != 8) {
            return unavailable_content(failure, "Frostbite patch bundle must declare one material override group");
        }
        std::size_t group;
        if (!ebx.internal(members.data() - ebx.bytes.data(), group, failure)) {
            return false;
        }
        if (ebx.type(group) != "8272b7e258d1aaf635095b3c0c183d47" || ebx.signature(group) != "5ec91bdf") {
            return unavailable_content(failure, "Frostbite patch bundle has an unverified material override group");
        }
        View records;
        if (!ebx.array(group + 24, 8, records, failure)) {
            return false;
        }
        if (records.size() != 24) {
            return unavailable_content(failure, "Frostbite patch group must declare an enable field and two textures");
        }
        std::map<std::string, View, std::less<>> fields;
        std::string enabled;
        const auto data = ebx.bytes.first(ebx.data_end);
        for (std::size_t offset = 0; offset < records.size(); offset += 8) {
            std::size_t record;
            if (!ebx.internal(records.data() - ebx.bytes.data() + offset, record, failure)) {
                return false;
            }
            if (ebx.type(record) != "88f6e246dc6343da17aa167dada0e9ea" || ebx.signature(record) != "cc563b4d" ||
                !contains(data, record, 56) || !ebx.registered(ebx.type_offsets, record + 24)) {
                return unavailable_content(failure, "Frostbite patch override has an unverified value layout");
            }
            const auto type = little<std::uint32_t>(data, record + 24);
            const auto relative = std::bit_cast<std::int32_t>(little<std::uint32_t>(data, record + 32));
            const auto target = static_cast<std::int64_t>(record + 32) + relative;
            constexpr std::uint32_t boolean = 0x80000140, texture = 0x12;
            if (type != boolean && type != texture) {
                return unavailable_content(failure, "Frostbite patch group has an unverified override type");
            }
            const auto wire_type = type == boolean ? 320u : 96u;
            bool boxed = false;
            for (std::size_t at = 0; at < ebx.boxes.size(); at += 16) {
                if (32ll + little<std::uint32_t>(ebx.boxes, at) == target &&
                    little<std::uint32_t>(ebx.boxes, at + 4) == 1 &&
                    little<std::uint32_t>(ebx.boxes, at + 8) == 0x1a2be97e &&
                    little<std::uint16_t>(ebx.boxes, at + 12) == wire_type &&
                    little<std::uint16_t>(ebx.boxes, at + 14) == 0xffff) {
                    boxed = true;
                    break;
                }
            }
            if (target < 32 || !contains(data, target, 8) || !boxed) {
                return invalid_content(failure, "Frostbite patch override has no matching EBXX value");
            }
            auto header = hex_bytes(data.subspan(record + 40, 16));
            if (type == boolean && enabled.empty() && data[target] == 1) {
                enabled = std::move(header);
            } else if (type == texture) {
                View identity;
                if (!ebx.external(static_cast<std::size_t>(target), identity, failure)) {
                    return false;
                }
                if (!fields.emplace(std::move(header), identity).second) {
                    return invalid_content(failure, "Frostbite patch group repeats a texture override");
                }
            } else {
                return unavailable_content(failure, "Frostbite patch group has an unverified override value");
            }
        }
        const auto binding = std::ranges::find(character_patch_bindings, enabled, &CharacterPatchBinding::enabled);
        if (binding == std::end(character_patch_bindings) || !fields.contains(binding->color) ||
            !fields.contains(binding->normal)) {
            return unavailable_content(failure, "Frostbite patch parameters do not match a known original category");
        }
        auto &patch = patches[binding - std::begin(character_patch_bindings)];
        if (patch) {
            failure = {"scene_variant_unavailable", "Only one original patch bundle may select each patch category"};
            return false;
        }
        patch.emplace();
        patch->source = std::move(source.ref);
        const std::array images{fields.find(binding->color)->second, fields.find(binding->normal)->second};
        for (std::size_t n = 0; n < images.size(); ++n) {
            // EFIX 保存文件 GUID 在前，材质图像合同保存导出 GUID 在前。
            std::ranges::copy(images[n].last(16), patch->textures[n].begin());
            std::ranges::copy(images[n].first(16), patch->textures[n].begin() + 16);
        }
        return true;
    }

    bool BundleMaterials::lightmap_programs(const std::set<std::uint32_t> &meshes,
        asset::AppearanceData &appearance,
        asset::SceneGeometry &scene,
        std::set<std::uint32_t> &supported,
        diagnostics::Failure &failure) {
        // 同一材质缓存项可用于不同的物理顶点声明。按材质选叶，按实际区段核对流。
        std::map<std::uint32_t, std::vector<const asset::MaterialVertexPreparation *>> sections;
        for (const auto &binding : appearance.model_slots) {
            if (!binding.material) {
                continue;
            }
            for (const auto &vertex : binding.vertex_candidates) {
                if (meshes.contains(vertex.mesh_index)) {
                    sections[*binding.material].push_back(&vertex);
                }
            }
        }
        struct Program {
            std::size_t uses = 0, streams = 0, prepared = 0;
            std::uint64_t key = 0, permutation = 0;
            std::uint32_t record = 0, leaf = 0;
        };
        std::map<std::array<std::string, 2>, Program> programs;
        std::size_t inspected = 0, unresolved = 0, other_techniques = 0;
        for (const auto &[identity, bundle] : bundles) {
            for (const auto &[cache, material] : bundle.materials) {
                const auto &[key, emitter, usage, original, emission, display_connection, wind_branches] = cache;
                const auto found = sections.find(material.index);
                if (usage != SectionUsage::surface || found == sections.end()) {
                    continue;
                }
                ++inspected;
                std::vector<DepotParameter> fields;
                if (bundle.entries.contains(key)) {
                    const Source *compiled;
                    if (!resolve(bundle, key, compiled, failure) ||
                        !depot_parameters(compiled->parameters, fields, failure)) {
                        return false;
                    }
                }
                auto conditions = original;
                // 8198260..819829a、50cfb7e..50cfbf0。按构造设置和初始描述符评估候选。
                conditions.primary_gi = 3;
                std::vector<ShaderSelection> selections;
                bool absent = false;
                diagnostics::Failure issue;
                if (!content.select_shaders(shader_scope, key, fields, conditions, selections, absent, issue)) {
                    if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                        issue.code != "ambiguous_dependency") {
                        failure = std::move(issue);
                        return false;
                    }
                    scene.diagnostics.push_back({issue.code,
                        localization::Text(std::format("PrimaryGi=3 candidate for compiled key {}: ", key)) +
                            issue.message});
                    ++unresolved;
                    continue;
                }
                if (!absent && !selections.empty() && std::ranges::none_of(selections, [](const ShaderSelection &item) {
                    return item.technique == 0x9aa440ed54361fc0ull;
                })) {
                    ++other_techniques;
                    scene.diagnostics.push_back({"bf_lightmap_other_techniques",
                        std::format(
                            "Compiled key {} material {} has only other techniques. Single-direction weighted G-Buffer selection does not apply.",
                            key,
                            material.index)});
                    continue;
                }
                bool matched = false;
                std::string leaves;
                std::string_view reason = "no_shader_selection";
                for (const auto &item : selections) {
                    if (item.technique != 0x9aa440ed54361fc0ull) {
                        continue;
                    }
                    if (item.primary_gi != 3 || !item.leaf) {
                        reason = !item.primary_gi  ? "primary_gi_not_visited"
                            : item.unmatched_value ? "no_edge"
                                                   : "missing_value";
                        continue;
                    }
                    matched = true;
                    const auto &stages = item.shader.stage_digests;
                    if (!leaves.empty()) {
                        leaves += ',';
                    }
                    leaves +=
                        std::format(R"({{"record":{},"leaf":{},"permutation":"{}","vs_sha256":"{}","ps_sha256":"{}"}})",
                            item.record,
                            *item.leaf,
                            item.permutation,
                            stages[0],
                            stages[1]);
                    auto &program =
                        programs.try_emplace(stages, Program{0, 0, 0, key, item.permutation, item.record, *item.leaf})
                            .first->second;
                    program.uses += found->second.size();
                    // 27309814。静态光照接收和部件可见性是两个独立条件。软件槽 13 的物理步长为 12，
                    // 位置流的字节数和部件位图仍由对应顶点程序决定。
                    struct LightmapProgram {
                        std::string_view pixel, algorithm, fixed_vertex, parts_vertex;
                        std::uint64_t set0, set1, set2;
                        std::string_view samplers, fixed_variant, parts_variant, float_parts_vertex;
                    };
                    static constexpr LightmapProgram layouts[]{
                        {"9d09674a2706e841ff7305792679c022bf0091fe6bd239a3006087d03620dfac",
                            "bf.projected_layer",
                            "a2667154ed2083e3d93cda49152edcede4892ea04a11ab7d1605df4ea5997b55",
                            "d36bcc37b29eb61e007f03aaa57e858c4235e16203334b1cbaae531f50144ec1",
                            11376578358852154039ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "c090f04100000000c098f04100000000d202f04100000000",
                            "static_projected",
                            "",
                            ""},
                        {"b2bc4c189fea3946972975575ea228697a28be381388cf43f16a4672d1035a45",
                            "bf.intact_projected_layer",
                            "7d0a9aef1c9018bb8689a3a3dc78ec5eaa1a9cb179e47bab96559a43c07789a9",
                            "8d0eb4f6b93cee06478ef842a139d810f42c5fbaedfa43fb01f98f7cf3590a8f",
                            381484973346971662ull,
                            1249576811094321778ull,
                            6615460282441518247ull,
                            "c000f04100000000c090f04100000000c098f04100000000d202f04100000000",
                            "static_projected",
                            "",
                            "bff62525dc1223c240878441a4167cf734abb69d2760352e06ae040c239ec11d"},
                        {"40790ed93b4782923402662db6b428493362b4df64ab6e9f775ed5790621d46d",
                            "bf.layered_uv4",
                            "d7e596d4d4f7b4edeee25fc38fb897a6244629d7d5d1698ff883dafe3f0b2e6f",
                            "36ea0faf0aebb62cced114a2c75b42ca187a04a966ffa9978eb4362bb0bc952b",
                            16066739610448982045ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "c098f04100000000d298f04100000000d202f04100000000",
                            "static_uv4",
                            "",
                            ""},
                        {"4edbef2afd90045e04884902a2df0f0f1a5558c808f86fc3add7ffa70bdc0648",
                            "bf.layered_uv4",
                            "d7e596d4d4f7b4edeee25fc38fb897a6244629d7d5d1698ff883dafe3f0b2e6f",
                            "36ea0faf0aebb62cced114a2c75b42ca187a04a966ffa9978eb4362bb0bc952b",
                            6545283765163170042ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "c098f04100000000d298f04100000000d202f04100000000",
                            "static_uv4_mask",
                            "rigid_uv4_mask",
                            ""},
                        {"988e8fcaae3062a8467e7bc1ab47c2a48edb59d6d2e282607bcc94d57e7ed6fb",
                            "bf.intact_uv4",
                            "1e71b8f6988e991808213a545121f3e22975dc8616b79705cc8cf7b8c2d6cca0",
                            "949d7d701aded52c068569eb61848bf1d0ca116565d6e2e56e75fbd2461c76d8",
                            13152620173523788502ull,
                            1249576811094321778ull,
                            6311157918212349282ull,
                            "c000f04100000000c098f04100000000d298f04100000000d202f04100000000",
                            "static_uv4",
                            "",
                            ""},
                        {"251c3c9427dfdd565769fefc71f257277c5bf0d99c5e950f2c3107aece2b5630",
                            "bf.intact_uv4",
                            "1e71b8f6988e991808213a545121f3e22975dc8616b79705cc8cf7b8c2d6cca0",
                            "949d7d701aded52c068569eb61848bf1d0ca116565d6e2e56e75fbd2461c76d8",
                            7779172212153293166ull,
                            1249576811094321778ull,
                            6311157918212349282ull,
                            "c000f04100000000c098f04100000000d298f04100000000d202f04100000000",
                            "static_uv4_mask",
                            "rigid_uv4_mask",
                            ""},
                        {"12723549ee7c77b498f588a5348e587910245299a681228f7bcbee30d1c1b6ad",
                            "bf.coating",
                            "",
                            "773e0fc1ee2a9a067ac2091ea2ebd6d0c4be23a5836d3c7e57a8640ea2c6a0f1",
                            14986290363929252004ull,
                            17196064905627430236ull,
                            621781809334520020ull,
                            "c098f04100000000d202f04100000000",
                            "",
                            "",
                            ""},
                        {"4c2e7df405289b21038d5d6a6942c23a83720155043812859cf3d12d01cf1c67",
                            "bf.array_projected",
                            "4e49bcb22e7744a0d1bae52b13caf31ed9a647c307c207d544affd0f0ad00430",
                            "",
                            11279102019010895493ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "c000f04100000000c090f04100000000c098f04100000000d202f04100000000",
                            "static_projected",
                            "",
                            ""},
                        {"dfebd1a2320f1b42e9c759b595d9cb9d9743cf5ff31b9f8bc2dd0cfee30a499f",
                            "bf.weighted_uv4",
                            "",
                            "d4ac029f1c01165e50ba8972404febe367fc0bf339be43041dfa598f52fd7190",
                            14236501501947150445ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "c000f04100000000c098f04100000000d298f04100000000d202f04100000000",
                            "",
                            "",
                            ""},
                        {"004ef73649b3b24ff6e30de1d6cae95a7d0ece720319aa4ce8b4d5437ebc70e0",
                            "bf.tint_layer",
                            "",
                            "9d1afe552a2d09a23de3eae119fe0c54fdf021540aaeab5a0a61ce6c0014c5c4",
                            10134153318956745403ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "c098f04100000000d202f04100000000",
                            "",
                            "",
                            ""},
                        {"a4faf06de1ed8415ae168f6fc4b74e0c1a2882b9b705ab2f371fac042fcdece4",
                            "bf.ground_detail",
                            "c04ebd8f2ab94c8d265ba30c78b54db2a8ca5496cbae929c45244223dab4be78",
                            "",
                            3878948412860188556ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "0000f04000000000c098f041000000005202f04100000000d202f04100000000d29af04100000000",
                            "",
                            "",
                            ""},
                        {"5dcde1ab158733b485429601c4a4263dd488f87affb807c34321642ff2e57f3e",
                            "bf.ground_local",
                            "c04ebd8f2ab94c8d265ba30c78b54db2a8ca5496cbae929c45244223dab4be78",
                            "",
                            4419456462037652372ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "0000f04000000000c098f04100000000d202f04100000000d29af04100000000",
                            "",
                            "",
                            ""},
                        {"818dedb10a6f7e0598c6879b29edc9754fc853de837f2b9d77ccd1c67abdd468",
                            "bf.ground_mask",
                            "747156a4ba1d01b2a1cda724782f83cae94f072e7c11bf2b96e4656524b135b5",
                            "",
                            10651517244349880047ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "0000f04000000000c098f041000000005202f04100000000d202f04100000000d29af04100000000",
                            "",
                            "",
                            ""},
                        {"78b9597f951014bd7c35aad0071096bcb5d0e0df805f56854409a5f5d48f1290",
                            "bf.compact_blend",
                            "e544e11c9e5b2ff3fbb8faaa8900bd695fd4bd1512dd39e0351d1ec6aa4b0875",
                            "dd4b4db5a0b89cc9ee77ee89c5d624d0d5ce7c07b30e15f813ac029236333fea",
                            1155049650527928790ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "c098f04100000000d202f04100000000",
                            "",
                            "rigid_detail",
                            ""},
                        {"a75016eac925cb249e58b9dd5d354f782be442e2cfe1793daf777af59962cdfd",
                            "bf.masked_blend",
                            "747156a4ba1d01b2a1cda724782f83cae94f072e7c11bf2b96e4656524b135b5",
                            "",
                            11172498197779495724ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "c098f04100000000d202f04100000000",
                            "",
                            "",
                            ""},
                        {"b34d88b74903dd121f4d7634247cdc30bf72b95d087f6445fd578dca2b4ba1d7",
                            "bf.dual_detail",
                            "747156a4ba1d01b2a1cda724782f83cae94f072e7c11bf2b96e4656524b135b5",
                            "",
                            6405522908980022547ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "c098f04100000000d202f04100000000",
                            "",
                            "",
                            ""},
                        {"1ca82960fe83a2bb85a8ce3c7a14e4507a89cea0fea3bc1a2800429c06b7f76c",
                            "bf.terrain_detail",
                            "747156a4ba1d01b2a1cda724782f83cae94f072e7c11bf2b96e4656524b135b5",
                            "",
                            14373235974943648822ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "0000f04000000000c098f041000000005202f04100000000d202f04100000000",
                            "",
                            "",
                            ""},
                        {"1fa61d968b5049932f9f24a85b756b23b41acd368b92f9e79ee75bf201f62ca4",
                            "bf.detail_layer",
                            "747156a4ba1d01b2a1cda724782f83cae94f072e7c11bf2b96e4656524b135b5",
                            "",
                            15262367709128800555ull,
                            17196064905627430236ull,
                            5882165977357739701ull,
                            "c098f04100000000d202f04100000000",
                            "",
                            "",
                            ""},
                        {"ceead396b1cfe59f1c026a897408078ace863d4612d744556d434a115f67ee45",
                            "bf.fixture_uv4",
                            "2117db7bcb80c0dc1051c05e7003f61001619fc5c07eed26a582ba0a3739c2ea",
                            "",
                            9898519002816952343ull,
                            17196064905627430236ull,
                            9479812142296386028ull,
                            "c000f04100000000c098f04100000000d298f04100000000d202f04100000000",
                            "static_uv4",
                            "",
                            ""},
                        {"514fb7253b8e24c945ce58708623f99f24ebe1f1fd29ef800476a84942e53956",
                            "bf.vehicle_body",
                            "",
                            "0930355497a6b537c9bde944e708fa79afdc8f2b8207e0cf10156ccf8ab6a466",
                            7990443446741530549ull,
                            10691688376231014198ull,
                            1804078881888883311ull,
                            "c098f04100000000c298f04100000000d202f04100000000",
                            "",
                            "rigid_vehicle",
                            ""},
                    };
                    const auto match = std::ranges::find(layouts, stages[1], &LightmapProgram::pixel);
                    if (match == std::end(layouts) || stages[0].empty()) {
                        continue;
                    }
                    const bool fixed = stages[0] == match->fixed_vertex;
                    const bool wide = !match->float_parts_vertex.empty() && stages[0] == match->float_parts_vertex;
                    if (!fixed && !wide && stages[0] != match->parts_vertex) {
                        continue;
                    }
                    const auto shared = item.shader.shared;
                    const bool layout = item.shader.raster && shared.size() >= 48 &&
                        little<std::uint64_t>(shared, 0) == 8213971517ull &&
                        little<std::uint64_t>(shared, 24) == match->set0 &&
                        little<std::uint64_t>(shared, 32) == match->set1 &&
                        little<std::uint64_t>(shared, 40) == match->set2 &&
                        hex_bytes(item.shader.raster->samplers) == match->samplers;
                    const auto algorithm = match->algorithm;
                    const auto variant = fixed ? match->fixed_variant : match->parts_variant;
                    for (const auto *vertex : found->second) {
                        if (!vertex->inputs) {
                            continue;
                        }
                        const View data = vertex->inputs->source_buffer;
                        const auto count = scene.meshes[vertex->mesh_index].positions.size();
                        if (data.size() < 64) {
                            continue;
                        }
                        const auto offset = little<std::uint32_t>(data, 52);
                        if (offset < 64 || !contains(data, offset, count * 12)) {
                            continue;
                        }
                        ++program.streams;
                        // 同一颜色细节程序在混合不读取颜色页时只绑定局部纹理，接收光照图的指令不变。
                        const bool local_detail =
                            algorithm == "bf.terrain_detail" && vertex->algorithm == "bf.local_detail";
                        if (!layout || !vertex->selected || vertex->variant != variant || vertex->diagnostic ||
                            (!local_detail && vertex->algorithm != algorithm)) {
                            continue;
                        }
                        const auto &instance =
                            *appearance.materials.at(material.index).adaptation->candidates.front().instance;
                        const auto flags =
                            std::get<std::vector<std::uint32_t>>(instance.params.at("draw_flags")).front();
                        if (((flags & 0x1000u) != 0) == wide && supported.insert(vertex->mesh_index).second) {
                            ++program.prepared;
                        }
                    }
                }
                if (!matched) {
                    ++unresolved;
                    scene.diagnostics.push_back({"bf_lightmap_unresolved",
                        std::format("Compiled key {} material {} has no single-direction candidate: {}.",
                            key,
                            material.index,
                            reason)});
                    continue;
                }
                // 同一材质可供未映射的实例使用。并列保留原叶和接收叶，区段下标只表示输入核验成功。
                std::string indices;
                for (const auto *vertex : found->second) {
                    if (supported.contains(vertex->mesh_index)) {
                        if (!indices.empty()) {
                            indices += ',';
                        }
                        indices += std::to_string(vertex->mesh_index);
                    }
                }
                auto &inspection = appearance.materials.at(material.index).inspection_json;
                inspection.pop_back();
                inspection += std::format(
                    R"(,"single_direction":{{"primary_gi":3,"technique":"9aa440ed54361fc0","leaves":[{}],"matched_meshes":[{}]}}}})",
                    leaves,
                    indices);
            }
        }
        scene.diagnostics.push_back({"bf_lightmap_candidates",
            std::format(
                "Initial single-direction lightmap view without overrides: {} prepared surface cache entries with section bindings, {} with only other techniques, {} unresolved weighted G-Buffer candidates, {} distinct stage pairs. Excludes runtime readiness and execution.",
                inspected,
                other_techniques,
                unresolved,
                programs.size())});
        for (const auto &[stages, program] : programs) {
            scene.diagnostics.push_back({"bf_lightmap_program",
                std::format(
                    "PrimaryGi=3 candidate VS {} PS {}: {} section bindings, {} with verified slot 13 lightmap stream, {} with matched surface inputs. Example compiled key {}, record {}, leaf {}, permutation {}.",
                    stages[0],
                    stages[1],
                    program.uses,
                    program.streams,
                    program.prepared,
                    program.key,
                    program.record,
                    program.leaf,
                    program.permutation)});
        }
        return true;
    }

    bool BundleMaterials::bind(const asset::AssetRef &root,
        const asset::AssetRef &owner,
        std::uint64_t key,
        const MeshSectionSource &section,
        std::uint32_t mesh_index,
        asset::MeshData &mesh,
        asset::AppearanceData &appearance,
        diagnostics::Failure &failure,
        TrackMaterialPhase *,
        bool require_slot_independent,
        CameraDepth *camera_depth) {
        Bundle *source;
        if (!bundle(root, source, failure)) {
            return false;
        }
        if (!source->entries.contains(key) && !bundle(owner, source, failure)) {
            return false;
        }
        const Source *compiled = nullptr;
        if (section.emitter_compiled_key && !source->entries.contains(key)) {
            std::vector<ShaderSelection> selections;
            std::optional<std::size_t> fields;
            bool absent = false;
            if (!emitter_programs(owner, key, section.conditions, selections, fields, absent, failure)) {
                return false;
            }
        } else if (source->entries.contains(key) && !resolve(*source, key, compiled, failure)) {
            return false;
        }

        const auto usage = section.surface ? SectionUsage::surface
            : section.depth                ? (section.shadow ? SectionUsage::depth_shadow : SectionUsage::depth)
            : section.shadow               ? SectionUsage::shadow
                                           : SectionUsage::auxiliary;
        const auto cache_key = std::tuple{key,
            section.emitter_compiled_key.has_value(),
            usage,
            section.conditions,
            section.fixture_emission,
            section.display_connection,
            section.wind_branches};
        const auto accepts_slot = [&](MeshProgram program, const asset::MaterialData &data) {
            if (!require_slot_independent || program == MeshProgram::forward_opaque ||
                program == MeshProgram::constant_surface || program == MeshProgram::uv_split) {
                return true;
            }
            // 独立深度和阴影区段的无像素程序只读实例变换和顶点位置。
            if (program == MeshProgram::static_depth && data.adaptation && !data.adaptation->candidates.empty() &&
                data.adaptation->candidates.front().instance &&
                data.adaptation->candidates.front().instance->algorithm == "bf.static_depth") {
                return true;
            }
            return unavailable_content(
                failure, "BF non-additive placement requires a verified program without material slot inputs");
        };
        auto material = source->materials.find(cache_key);
        if (material == source->materials.end()) {
            // 无 set0 的表面可只由 ShaderState 与实例流完整定义。缺少原始组时仍须核对完整的程序对。
            const auto &depot = compiled ? source->bodies[compiled->body].ref : owner;
            std::vector<DepotParameter> fields;
            if (compiled && !depot_parameters(compiled->parameters, fields, failure)) {
                return false;
            }
            ProgramPreparation program;
            if (!prepare_program(depot, key, fields, appearance, usage, section, program, failure)) {
                if (program.key_absent && usage == SectionUsage::depth && section.transparent_peer) {
                    failure.code = "bf_transparent_depth_absent";
                }
                return false;
            }
            if (section.surface && !compiled &&
                (!program.material.adaptation || program.material.adaptation->candidates.empty() ||
                    (program.material.adaptation->candidates.front().instance &&
                        program.mesh_program != MeshProgram::uv_split &&
                        program.mesh_program != MeshProgram::forward_opaque &&
                        program.mesh_program != MeshProgram::constant_surface))) {
                return unavailable_content(failure, "Frostbite compiled material key has no original group payload");
            }
            if (!accepts_slot(program.mesh_program, program.material)) {
                return false;
            }
            auto &prepared = program.material;
            const auto index = static_cast<std::uint32_t>(appearance.materials.size());
            material = source->materials
                           .emplace(cache_key, PreparedMaterial{index, program.mesh_program, program.camera_depth})
                           .first;
            appearance.materials.push_back(std::move(prepared));
        } else if (!accepts_slot(material->second.mesh_program, appearance.materials.at(material->second.index))) {
            return false;
        }
        asset::MaterialVertexPreparation vertex;
        vertex.mesh_index = mesh_index;
        const auto &prepared = material->second;
        const auto &surface_resolution = appearance.materials.at(prepared.index).adaptation->candidates.front();
        asset::ModelMaterialBinding binding{mesh.material_slot, prepared.index, surface_resolution.diagnostic, {}};
        if (camera_depth) {
            *camera_depth = CameraDepth::unverified;
        }
        if (prepared.mesh_program != MeshProgram::none && surface_resolution.instance) {
            const auto &instance = *surface_resolution.instance;
            vertex.algorithm = instance.algorithm;
            vertex.selected = true;
            const auto has_stream = [&](std::size_t index) {
                return section.stream_inputs &&
                    little<std::uint32_t>(section.stream_inputs->source_buffer, 4 * index) != 0;
            };
            const bool weapon_mask = instance.algorithm == "bf.weapon_mask_depth";
            const auto mask_layout =
                weapon_mask ? std::get<std::vector<std::uint32_t>>(instance.params.at("mask_layout")).front() : 0u;
            const bool static_patch =
                prepared.mesh_program == MeshProgram::static_depth && instance.algorithm == "bf.patch_depth";
            if (instance.algorithm == "bf.height_depth" && prepared.mesh_program == MeshProgram::part_depth) {
                vertex.variant = "part_height";
            } else if (static_patch) {
                vertex.variant = "static_patch_depth";
            } else if (mask_layout == 4) {
                vertex.variant = "static_weapon_mask_single";
            } else if (mask_layout == 3) {
                vertex.variant = "static_weapon_mask";
            }
            const auto plant_layout = instance.params.find("plant_layout");
            const auto plant_mode = plant_layout == instance.params.end()
                ? 0u
                : std::get<std::vector<std::uint32_t>>(plant_layout->second).front();
            if (plant_mode) {
                vertex.variant = plant_mode == 11 ? "plant_wind_leaf"
                    : plant_mode == 10            ? "plant_matrix_wind"
                    : plant_mode == 9             ? "plant_matrix"
                    : plant_mode == 8             ? "grass_clear"
                    : plant_mode == 7             ? "plant_sway_mask"
                    : plant_mode == 6             ? "plant_fixed"
                    : plant_mode == 5             ? "plant_static_color6"
                    : plant_mode == 4             ? "plant_static"
                    : plant_mode == 1             ? "plant_parts"
                    : plant_mode == 3             ? "plant_wind"
                                                  : "plant_rigid";
            }
            const auto cable_layout = prepared.mesh_program == MeshProgram::wind_cable
                ? std::get<std::vector<std::uint32_t>>(instance.params.at("cable_layout")).front()
                : 0u;
            if (cable_layout) {
                vertex.variant = cable_layout == 1 ? "cable_parts" : "cable_static";
            }
            const bool atlas_depth = prepared.mesh_program == MeshProgram::atlas_depth;
            const auto flags = std::get<std::vector<std::uint32_t>>(instance.params.at("draw_flags")).front();
            const bool depth =
                (prepared.mesh_program == MeshProgram::leaf_depth && (plant_mode == 4 || plant_mode == 6) &&
                    section.software_static_leaf_depth && has_stream(1) && has_stream(2)) ||
                (prepared.mesh_program == MeshProgram::stem_depth && section.software_plant_depth && has_stream(1)) ||
                (prepared.mesh_program == MeshProgram::leaf_depth && section.software_plant_depth && has_stream(1) &&
                    has_stream(2) && has_stream(3)) ||
                (prepared.mesh_program == MeshProgram::leaf_shadow && has_stream(1) &&
                    (plant_mode == 4 ? section.software_depth_uv : section.software_plant_depth && has_stream(2))) ||
                (prepared.mesh_program == MeshProgram::static_depth &&
                    (instance.algorithm != "bf.rotor_depth" ||
                        (section.software_static_rotor_depth && has_stream(1))) &&
                    (!static_patch ||
                        (section.software_patch_depth && has_stream(1) && has_stream(2) && has_stream(3))) &&
                    (!weapon_mask ||
                        (mask_layout == 4 ? section.software_skin_shadow_uv && has_stream(3)
                                          : section.software_character_mask_uv && has_stream(3) && has_stream(4))) &&
                    (instance.algorithm != "bf.wind_layer_depth" ||
                        (has_stream(1) && section.software_wind_layer_depth))) ||
                (prepared.mesh_program == MeshProgram::wind_layer_mask_depth &&
                    instance.algorithm == "bf.wind_single_mask_depth" && section.software_wind_layer_depth &&
                    section.software_shifted_uv && has_stream(1) && has_stream(2)) ||
                (prepared.mesh_program == MeshProgram::wind_layer_mask_depth &&
                    instance.algorithm == "bf.wind_layer_mask_depth" && section.software_wind_layer_mask_depth &&
                    has_stream(1) && has_stream(2) && has_stream(3)) ||
                (prepared.mesh_program == MeshProgram::skin_eight_depth && section.software_eight_depth &&
                    (instance.algorithm != "bf.arm_wind_mask_depth" ||
                        (section.software_arm_wind_mask_uv && has_stream(5) && has_stream(6) && has_stream(7))) &&
                    (instance.algorithm != "bf.arm_mask_depth" || (section.software_arm_mask_uv && has_stream(5))) &&
                    (instance.algorithm != "bf.card_depth" ||
                        (has_stream(5) &&
                            ((flags & 0x4000u) ? section.software_card_float_uv : section.software_arm_mask_uv))) &&
                    (instance.algorithm != "bf.patch_depth" ||
                        (section.software_patch_depth && has_stream(5) && has_stream(6) && has_stream(7))) &&
                    (instance.algorithm != "bf.character_selector_depth" ||
                        (section.software_character_selector_uv && has_stream(5) && has_stream(6) && has_stream(7))) &&
                    (instance.algorithm != "bf.character_mask_depth" ||
                        (section.software_character_mask_uv && has_stream(5) && has_stream(6))) &&
                    (!(flags & 0x8000u) || section.software_padded_depth) &&
                    (instance.algorithm != "bf.skin_wind_depth" || (has_stream(5) && has_stream(6))) && has_stream(1) &&
                    has_stream(2) && has_stream(3) && has_stream(4)) ||
                (prepared.mesh_program == MeshProgram::part_vehicle_depth && section.software_skin_depth &&
                    section.software_patch_depth &&
                    std::get<std::vector<std::uint32_t>>(instance.params.at("depth_layout")).front() == 2 &&
                    has_stream(1) && has_stream(2) && has_stream(3) && has_stream(4) && has_stream(5)) ||
                (prepared.mesh_program == MeshProgram::vehicle_shadow && section.software_skin_shadow_uv &&
                    has_stream(1) && has_stream(2) && has_stream(3)) ||
                (prepared.mesh_program == MeshProgram::skin_depth && has_stream(1) && has_stream(2) &&
                    section.software_skin_depth &&
                    (!weapon_mask ||
                        (has_stream(3) &&
                            (mask_layout ? section.software_skin_shadow_uv
                                         : section.software_character_mask_uv && has_stream(4)))) &&
                    (instance.algorithm != "bf.skin_scroll_depth" ||
                        (section.software_skin_shadow_uv && has_stream(3))) &&
                    (instance.algorithm != "bf.card_depth" ||
                        (has_stream(3) &&
                            ((flags & 0x4000u) ? section.software_card_float_uv : section.software_skin_shadow_uv))) &&
                    (instance.algorithm != "bf.patch_depth" ||
                        (section.software_patch_depth && has_stream(3) && has_stream(4) && has_stream(5))) &&
                    (instance.algorithm != "bf.character_selector_depth" ||
                        (section.software_character_selector_uv && has_stream(3) && has_stream(4) && has_stream(5))) &&
                    (instance.algorithm != "bf.character_mask_depth" ||
                        (section.software_character_mask_uv && has_stream(3) && has_stream(4))) &&
                    (instance.algorithm != "bf.skin_wind_depth" ||
                        (section.software_skin_wind_depth && has_stream(3) && has_stream(4)))) ||
                (atlas_depth && section.software_atlas_depth && has_stream(1) && has_stream(2) && has_stream(3)) ||
                (prepared.mesh_program == MeshProgram::static_mask_depth &&
                    instance.algorithm == "bf.shifted_scroll_depth" && section.software_shifted_dual_uv &&
                    has_stream(2) && has_stream(3)) ||
                (prepared.mesh_program == MeshProgram::static_mask_depth &&
                    instance.algorithm != "bf.shifted_scroll_depth" && section.software_depth_uv && has_stream(1) &&
                    (instance.algorithm != "bf.static_dual_scroll_depth" ||
                        (section.software_dual_depth_uv && has_stream(2))));
            const bool wind = prepared.mesh_program == MeshProgram::wind_cloth;
            const bool static_array = prepared.mesh_program == MeshProgram::static_coating_array;
            if (prepared.mesh_program == MeshProgram::skin_coating_array) {
                vertex.variant = "skin_coating_array";
            }
            if (static_array) {
                vertex.variant = "static_coating_array";
            }
            if (prepared.mesh_program == MeshProgram::skin_decal) {
                vertex.variant = "skin_decal";
            }
            if (prepared.mesh_program == MeshProgram::static_decal && instance.algorithm != "bf.ground_decal") {
                vertex.variant = "static_decal";
            }
            const bool static_panel = prepared.mesh_program == MeshProgram::static_panel;
            const bool panel = static_panel || prepared.mesh_program == MeshProgram::rigid_panel;
            if (static_panel) {
                vertex.variant = "static_panel";
            }
            const bool matrix_tint = instance.algorithm == "bf.tint" &&
                std::get<std::vector<std::uint32_t>>(instance.params.at("static_surface")).front() == 2;
            const bool matrix_finish =
                (instance.algorithm == "bf.paint" || instance.algorithm == "bf.panel" ||
                    instance.algorithm == "bf.coating" || instance.algorithm == "bf.coating_array" ||
                    instance.algorithm == "bf.compact_array" || instance.algorithm == "bf.projected" ||
                    instance.algorithm == "bf.projected_mask" || instance.algorithm == "bf.height_black" ||
                    instance.algorithm == "bf.constant_surface") &&
                std::get<std::vector<std::uint32_t>>(instance.params.at("layer_program")).front() == 16;
            if (matrix_tint) {
                vertex.variant = "matrix_tint";
            } else if (matrix_finish) {
                vertex.variant = prepared.mesh_program == MeshProgram::constant_surface ? "matrix_constant"
                    : instance.algorithm == "bf.coating_array"                          ? "matrix_coating_array"
                    : instance.algorithm == "bf.projected_mask"                         ? "matrix_projected_mask"
                    : instance.algorithm == "bf.projected"                              ? "matrix_projected"
                    : instance.algorithm == "bf.compact_array"                          ? "matrix_compact_array"
                    : instance.algorithm == "bf.panel"                                  ? "matrix_panel"
                    : instance.algorithm == "bf.paint"                                  ? "matrix_paint"
                                                                                        : "matrix_coating";
            }
            const bool static_paint = prepared.mesh_program == MeshProgram::static_paint;
            const bool paint = static_paint || prepared.mesh_program == MeshProgram::rigid_paint;
            if (static_paint) {
                vertex.variant = "static_paint";
            }
            const bool static_coating = prepared.mesh_program == MeshProgram::static_coating;
            const bool coating = static_coating || prepared.mesh_program == MeshProgram::rigid_coating;
            if (static_coating) {
                vertex.variant = "static_coating";
            }
            const bool static_projected = prepared.mesh_program == MeshProgram::static_projected;
            const bool projected = static_projected || prepared.mesh_program == MeshProgram::rigid_projected;
            const bool static_category_one = prepared.mesh_program == MeshProgram::static_layered_1;
            const bool static_mask = prepared.mesh_program == MeshProgram::static_layered_mask;
            const bool tint_mask = static_mask || prepared.mesh_program == MeshProgram::rigid_layered_mask;
            const bool separate =
                prepared.mesh_program == MeshProgram::static_layered || static_category_one || static_mask;
            const bool wind_part_layered = instance.algorithm == "bf.wind_uv4" &&
                std::get<std::vector<std::uint32_t>>(instance.params.at("layer_program")).front() == 64u;
            if (wind_part_layered) {
                vertex.variant = "wind_part";
            } else if (projected &&
                (instance.algorithm == "bf.fixture_uv4" || instance.algorithm == "bf.emissive_uv4" ||
                    instance.algorithm == "bf.direct_uv4" || instance.algorithm == "bf.weighted_uv4" ||
                    instance.algorithm == "bf.layered_uv4" || instance.algorithm == "bf.intact_uv4")) {
                const auto variant = std::get<std::vector<std::uint32_t>>(instance.params.at("layer_program")).front();
                const bool mask = (variant & 4u) != 0;
                vertex.variant =
                    static_projected ? (mask ? "static_uv4_mask" : "static_uv4") : (mask ? "rigid_uv4_mask" : "");
                if (instance.algorithm == "bf.layered_uv4" && (variant & 2u)) {
                    vertex.variant = static_projected ? (mask ? "static_uv4_1_mask" : "static_uv4_1")
                                                      : (mask ? "rigid_uv4_1_mask" : "rigid_uv4_1");
                }
            } else if (static_projected) {
                vertex.variant = (instance.algorithm == "bf.display" || instance.algorithm == "bf.compact_display")
                    ? "static_display"
                    : "static_projected";
            } else if (tint_mask) {
                const auto layer_flags =
                    std::get<std::vector<std::uint32_t>>(instance.params.at("layer_program")).front();
                vertex.variant = (layer_flags & 2u) ? (static_mask ? "static_layered_1_mask" : "rigid_layered_1_mask")
                                                    : (static_mask ? "static_layered_mask" : "rigid_layered_mask");
            } else if (separate) {
                vertex.variant = static_category_one ? "static_layered_1" : "static_layered";
            } else if (prepared.mesh_program == MeshProgram::rigid_layered_1) {
                vertex.variant = "rigid_layered_1";
            }
            if (prepared.mesh_program == MeshProgram::static_character) {
                vertex.variant = instance.algorithm == "bf.patch" ? "static_patch" : "static_character";
            }
            if (prepared.mesh_program == MeshProgram::static_lens) {
                vertex.variant = "static_lens";
            }
            if (prepared.mesh_program == MeshProgram::static_radial_glass) {
                vertex.variant = "static_radial_glass";
            }
            if (prepared.mesh_program == MeshProgram::static_weapon) {
                vertex.variant = "static_weapon";
            }
            if (prepared.mesh_program == MeshProgram::rigid_detail &&
                (instance.algorithm == "bf.compact_blend" || instance.algorithm == "bf.dual_detail" ||
                    instance.algorithm == "bf.detail_layer" || instance.algorithm == "bf.ground_detail" ||
                    instance.algorithm == "bf.ground_base")) {
                vertex.variant = "rigid_detail";
            }
            const bool basis = has_stream(1) && has_stream(2) && has_stream(3) && has_stream(4);
            const bool parts = has_stream(9) && section.stream_inputs->source_buffer.size() >= 88 &&
                little<std::uint32_t>(section.stream_inputs->source_buffer, 0) >= 88;
            const bool selector = has_stream(14);
            const bool color_stream = has_stream(8);
            const bool static_weighted = prepared.mesh_program == MeshProgram::weighted_layered;
            if (static_weighted) {
                vertex.variant = instance.algorithm == "bf.fixture" ? "static_fixture" : "static_weighted_layer";
            }
            const bool weighted = static_weighted || prepared.mesh_program == MeshProgram::rigid_weighted_layered;
            if (prepared.mesh_program == MeshProgram::skin_tint) {
                vertex.variant = "skin_tint";
            }
            const bool static_tint = prepared.mesh_program == MeshProgram::static_tint;
            if (static_tint &&
                (instance.algorithm == "bf.packed_layer" || instance.algorithm == "bf.tint" ||
                    instance.algorithm == "bf.tint_layer" || instance.algorithm == "bf.tint_bands" ||
                    instance.algorithm == "bf.matrix_tint_bands" || instance.algorithm == "bf.offset_layer")) {
                vertex.variant = "static_tint";
            }
            const bool static_glass = prepared.mesh_program == MeshProgram::static_glass;
            const auto selector_layout = instance.algorithm == "bf.selector_alpha"
                ? std::get<std::vector<std::uint32_t>>(instance.params.at("selector_layout")).front()
                : 0u;
            const bool skin_selector = selector_layout == 1 || selector_layout == 3;
            if (selector_layout == 4) {
                vertex.variant = "matrix_selector";
            }
            if (selector_layout == 2) {
                vertex.variant = "static_selector";
            }
            if (skin_selector) {
                vertex.variant = selector_layout == 3 ? "compact_skin_selector" : "skin_selector";
            }
            const auto vehicle_glass_layout = instance.algorithm == "bf.vehicle_glass"
                ? std::get<std::vector<std::uint32_t>>(instance.params.at("glass_layout")).front()
                : 0u;
            const bool matrix_glass =
                (instance.algorithm == "bf.glass" || instance.algorithm == "bf.pane_mask" ||
                    instance.algorithm == "bf.pane_layer" || instance.algorithm == "bf.glass_layer") &&
                std::get<std::vector<std::uint32_t>>(instance.params.at("static_surface")).front() == 2;
            const bool eight_vehicle = prepared.mesh_program == MeshProgram::skin_vehicle &&
                std::get<std::vector<std::uint32_t>>(instance.params.at("static_surface")).front() == 3;
            if (eight_vehicle) {
                vertex.variant = "eight_vehicle";
            }
            const bool part_vehicle = projected && instance.algorithm == "bf.vehicle_body";
            const bool matrix_vehicle =
                part_vehicle && std::get<std::vector<std::uint32_t>>(instance.params.at("static_surface")).front() == 1;
            if (part_vehicle && !matrix_vehicle) {
                vertex.variant = static_projected ? "static_vehicle" : "rigid_vehicle";
            }
            if (matrix_vehicle) {
                vertex.variant = "matrix_vehicle";
            }
            if (vehicle_glass_layout == 3 || vehicle_glass_layout == 4) {
                vertex.variant = vehicle_glass_layout == 3 ? "matrix_vehicle_glass" : "static_vehicle_glass";
            } else if (prepared.mesh_program == MeshProgram::rigid_glass && instance.algorithm == "bf.vehicle_glass") {
                vertex.variant = "rigid_vehicle_glass";
            } else if (prepared.mesh_program == MeshProgram::skin_glass && instance.algorithm == "bf.clear_glass") {
                vertex.variant = "skin_clear_glass";
            } else if (prepared.mesh_program == MeshProgram::skin_glass && vehicle_glass_layout == 2) {
                vertex.variant = "skin_compact_glass";
            } else if (matrix_glass) {
                vertex.variant = instance.algorithm == "bf.glass" ? "matrix_glass"
                    : instance.algorithm == "bf.pane_mask"        ? "matrix_pane_mask"
                    : instance.algorithm == "bf.pane_layer"       ? "matrix_pane_layer"
                                                                  : "matrix_glass_layer";
            } else if (static_glass && instance.algorithm == "bf.pane_mask") {
                vertex.variant = "static_pane_mask";
            } else if (static_glass) {
                vertex.variant = instance.algorithm == "bf.pane_layer" ? "static_pane_layer" : "static_glass";
            }
            const bool surface = prepared.mesh_program == MeshProgram::leaf && plant_mode == 5
                ? has_stream(1) && has_stream(2) && has_stream(3) && has_stream(5)
                : prepared.mesh_program == MeshProgram::leaf && (plant_mode == 4 || plant_mode == 6)
                ? basis && color_stream
                : (prepared.mesh_program == MeshProgram::stem || prepared.mesh_program == MeshProgram::leaf)
                ? section.software_plant_surface && (instance.algorithm != "bf.ground_stem" || has_stream(7)) &&
                    (!plant_mode || plant_mode == 11 || plant_mode == 3 ||
                        (has_stream(7) && little<std::uint32_t>(section.stream_inputs->source_buffer, 0) >= 88)) &&
                    has_stream(1) && has_stream(2) && has_stream(3) && has_stream(6) &&
                    (prepared.mesh_program != MeshProgram::leaf || has_stream(5))
                : prepared.mesh_program == MeshProgram::skin_fiber && (flags & 0x4000u)
                ? section.software_face && basis && has_stream(5) && has_stream(6) && has_stream(8) &&
                    ((flags & 0x8000u) || (has_stream(7) && has_stream(9)))
                : prepared.mesh_program == MeshProgram::skin_fiber && (flags & 0x100u)
                ? basis && has_stream(9) && has_stream(11) &&
                    ((flags & 0x8000u) ? section.software_skin_surface
                                       : section.software_eight_surface && has_stream(10) && has_stream(12))
                : (prepared.mesh_program == MeshProgram::skin_face || prepared.mesh_program == MeshProgram::skin_fiber)
                ? section.software_face && has_stream(1) && has_stream(2) && has_stream(3) && has_stream(4) &&
                    (instance.algorithm != "bf.rigid_face" || has_stream(14)) &&
                    (instance.algorithm == "bf.face_part" || instance.algorithm == "bf.rigid_face_part" ||
                        has_stream(5)) &&
                    has_stream(6) && has_stream(8) &&
                    ((instance.algorithm == "bf.rigid_standard_face" && (flags & 0x8000u)) ||
                        instance.algorithm == "bf.rigid_lashes" || instance.algorithm == "bf.lashes" ||
                        instance.algorithm == "bf.rigid_eye" || instance.algorithm == "bf.eye" ||
                        instance.algorithm == "bf.standard_eye" || (has_stream(7) && has_stream(9)))
                : prepared.mesh_program == MeshProgram::static_character
                ? basis && (instance.algorithm != "bf.patch" || color_stream)
                : prepared.mesh_program == MeshProgram::skin_character && (flags & 0x8000u)
                ? (instance.algorithm != "bf.masked_character" || (color_stream && selector)) &&
                    ((instance.algorithm != "bf.wind_character" && instance.algorithm != "bf.patch") || color_stream) &&
                    (instance.algorithm != "bf.patch" || has_stream(5)) && section.software_skin_surface && basis &&
                    has_stream(9) && has_stream(11)
                : prepared.mesh_program == MeshProgram::skin_character
                ? (instance.algorithm != "bf.masked_character" || (color_stream && selector)) &&
                    ((instance.algorithm != "bf.wind_character" && instance.algorithm != "bf.patch") ||
                        has_stream(8)) &&
                    (instance.algorithm != "bf.patch" || has_stream(5)) && section.software_eight_surface &&
                    has_stream(1) && has_stream(2) && has_stream(3) && has_stream(4) && has_stream(9) &&
                    has_stream(10) && has_stream(11) && has_stream(12)
                : prepared.mesh_program == MeshProgram::static_height_layer ? has_stream(1) && has_stream(6)
                : prepared.mesh_program == MeshProgram::wind_uv4            ? basis && has_stream(5) &&
                    (instance.algorithm == "bf.wind_layered" || has_stream(6)) && color_stream && selector &&
                    ((!wind_part_layered && instance.algorithm != "bf.wind_intact_uv4") || parts)
                : prepared.mesh_program == MeshProgram::skin_tint
                ? section.software_skin_surface && basis && has_stream(6) && has_stream(9) && has_stream(11)
                : prepared.mesh_program == MeshProgram::skin_uv4 || prepared.mesh_program == MeshProgram::skin_layered
                ? section.software_skin_surface && basis && has_stream(5) &&
                    (prepared.mesh_program == MeshProgram::skin_layered || has_stream(6)) && has_stream(9) &&
                    has_stream(11) && selector
                : prepared.mesh_program == MeshProgram::skin_blade ? section.software_skin_surface && basis &&
                    has_stream(5) && color_stream && has_stream(9) && has_stream(11) && selector
                : prepared.mesh_program == MeshProgram::skin_vehicle
                ? (eight_vehicle ? section.software_eight_surface && has_stream(10) && has_stream(12)
                                 : section.software_skin_surface) &&
                    basis && has_stream(5) && has_stream(6) && color_stream && has_stream(9) && has_stream(11) &&
                    selector
                : prepared.mesh_program == MeshProgram::static_lens         ? has_stream(1) && has_stream(3)
                : prepared.mesh_program == MeshProgram::static_radial_glass ? has_stream(1)
                : prepared.mesh_program == MeshProgram::static_weapon
                ? basis && has_stream(5) && color_stream && (instance.algorithm != "bf.weapon_array" || selector)
                : prepared.mesh_program == MeshProgram::skin_weapon
                ? (instance.algorithm != "bf.weapon_array" || has_stream(14)) && section.software_skin_surface &&
                    has_stream(1) && has_stream(2) && has_stream(3) && has_stream(4) && has_stream(5) &&
                    (instance.algorithm == "bf.weapon_signal" || has_stream(8)) && has_stream(9) && has_stream(11)
                : prepared.mesh_program == MeshProgram::skin_gauges ? section.software_skin_surface && has_stream(1) &&
                    has_stream(3) && has_stream(4) && has_stream(9) && has_stream(11)
                : prepared.mesh_program == MeshProgram::skin_lens &&
                    (instance.algorithm == "bf.reticle" || instance.algorithm == "bf.mapped_reticle" ||
                        instance.algorithm == "bf.edge_reticle")
                ? section.software_skin_surface && has_stream(1) && has_stream(9) && has_stream(11)
                : prepared.mesh_program == MeshProgram::skin_lens && instance.algorithm == "bf.opaque_visor" &&
                    !(flags & 0x8000u)
                ? section.software_eight_surface && has_stream(1) && has_stream(3) && has_stream(9) && has_stream(10) &&
                    has_stream(11) && has_stream(12)
                : prepared.mesh_program == MeshProgram::skin_lens
                ? section.software_skin_surface && has_stream(1) && has_stream(3) && has_stream(9) && has_stream(11)
                : prepared.mesh_program == MeshProgram::skin_coating_array ? section.software_skin_surface &&
                    has_stream(1) && has_stream(2) && has_stream(3) && has_stream(5) && has_stream(6) &&
                    has_stream(9) && has_stream(11) && color_stream && selector
                : static_array || prepared.mesh_program == MeshProgram::rigid_coating_array
                ? basis && (static_array || parts) && has_stream(5) && has_stream(6) && color_stream && selector
                : prepared.mesh_program == MeshProgram::skin_decal
                ? section.software_skin_surface && basis && has_stream(9) && has_stream(11)
                : prepared.mesh_program == MeshProgram::rigid_decal  ? parts && basis
                : prepared.mesh_program == MeshProgram::static_decal ? basis
                : prepared.mesh_program == MeshProgram::wind_cable   ? has_stream(1) &&
                    (cable_layout == 2 ||
                        (cable_layout == 1
                                ? has_stream(6) && little<std::uint32_t>(section.stream_inputs->source_buffer, 0) >= 88
                                : parts && color_stream))
                : prepared.mesh_program == MeshProgram::rigid_detail
                ? (instance.algorithm == "bf.radial_detail" || instance.algorithm == "bf.compact_blend" ? basis && parts
                          : instance.algorithm == "bf.ground_base" ? parts && has_stream(1)
                                                                   : basis && parts && has_stream(6))
                : prepared.mesh_program == MeshProgram::static_detail ? instance.algorithm == "bf.ground_base"
                    ? has_stream(1) && has_stream(2)
                    : instance.algorithm == "bf.ground_layer"     ? has_stream(1) && has_stream(2) && has_stream(6)
                    : instance.algorithm == "bf.ground_blend_uv2" ? basis && has_stream(4)
                    : (instance.algorithm == "bf.local_blend" || instance.algorithm == "bf.ground_blend")
                    ? basis && has_stream(4) && has_stream(6)
                    : instance.algorithm == "bf.cable" ? has_stream(1) && has_stream(4)
                                                       : basis &&
                        (instance.algorithm == "bf.compact_blend" || instance.algorithm == "bf.detail" ||
                            instance.algorithm == "bf.terrain_uv2" || instance.algorithm == "bf.local_uv2" ||
                            instance.algorithm == "bf.ground_pair" || instance.algorithm == "bf.ground_uv2" ||
                            instance.algorithm == "bf.ground_dual_uv2" ||
                            instance.algorithm == "bf.ground_colour_uv2" ||
                            instance.algorithm == "bf.ground_colour_mask_uv2" ||
                            instance.algorithm == "bf.ground_masked_detail" || has_stream(6))
                : weighted ? basis && (static_weighted || parts) && has_stream(5) && selector && color_stream &&
                    ((instance.algorithm != "bf.fixture" && instance.algorithm != "bf.matrix_fixture") || has_stream(6))
                : panel ? basis && (static_panel || parts) && has_stream(5) && has_stream(6) && has_stream(7) &&
                    color_stream && selector
                : projected && instance.algorithm == "bf.direct_fixture"
                ? basis && parts && has_stream(6) && color_stream && selector
                : projected &&
                    (instance.algorithm == "bf.rotor_weighted" || instance.algorithm == "bf.rotor_uv4" ||
                        instance.algorithm == "bf.rotor_projected")
                ? basis && (static_projected || parts) && has_stream(5) && has_stream(6) && color_stream && selector
                : part_vehicle
                ? basis && (static_projected || parts) && has_stream(5) && has_stream(6) && color_stream && selector
                : projected && instance.algorithm == "bf.timer" ? basis && parts && has_stream(6)
                : projected && (instance.algorithm == "bf.display" || instance.algorithm == "bf.compact_display")
                ? basis && (static_projected || parts) && selector
                : projected ? basis && (static_projected || parts) && has_stream(5) && has_stream(6) && selector &&
                    ((instance.algorithm != "bf.matrix_fixture_uv4" && instance.algorithm != "bf.fixture_uv4" &&
                         instance.algorithm != "bf.compact_array" && instance.algorithm != "bf.array_projected" &&
                         instance.algorithm != "bf.weighted_uv4" && instance.algorithm != "bf.weighted_category_uv4") ||
                        color_stream)
                : prepared.mesh_program == MeshProgram::water_screen   ? has_stream(3)
                : prepared.mesh_program == MeshProgram::gated_opaque   ? has_stream(1)
                : prepared.mesh_program == MeshProgram::forward_opaque ? parts && has_stream(1)
                : prepared.mesh_program == MeshProgram::forward_effect
                ? (instance.algorithm == "bf.forward_gate" || has_stream(3))
                : prepared.mesh_program == MeshProgram::selector_alpha
                ? (skin_selector ? section.software_skin_surface && has_stream(9) && has_stream(11)
                                 : (selector_layout == 2 || parts) && has_stream(4)) &&
                    has_stream(3) && selector
                : prepared.mesh_program == MeshProgram::projected_palette ? has_stream(1) && selector
                : prepared.mesh_program == MeshProgram::constant_surface
                ? has_stream(1) && has_stream(2) && (!matrix_finish || parts)
                : instance.algorithm == "bf.facade"                     ? basis
                : prepared.mesh_program == MeshProgram::static_backdrop ? basis && color_stream && selector
                : instance.algorithm == "bf.projected_mask_array"
                ? parts && basis && has_stream(5) && has_stream(6) && color_stream && selector
                : prepared.mesh_program == MeshProgram::scroll_mask ? basis
                : prepared.mesh_program == MeshProgram::pool        ? basis && color_stream
                : instance.algorithm == "bf.liquid_surface"         ? parts && has_stream(1)
                : prepared.mesh_program == MeshProgram::pane
                ? parts && basis && (instance.algorithm == "bf.pane" || has_stream(6))
                : instance.algorithm == "bf.pane_mask" ? (static_glass || parts) && basis && has_stream(5) && selector
                : instance.algorithm == "bf.pane_layer"
                ? (static_glass || parts) && basis && has_stream(5) && has_stream(6) && selector
                : prepared.mesh_program == MeshProgram::skin_meniscus ? section.software_face && has_stream(1) &&
                    has_stream(2) && has_stream(3) && has_stream(4) && has_stream(6) && has_stream(8)
                : prepared.mesh_program == MeshProgram::skin_visor &&
                    (instance.algorithm == "bf.scope_glass" || instance.algorithm == "bf.radial_glass")
                ? section.software_skin_surface && has_stream(1) && has_stream(9) && has_stream(11)
                : prepared.mesh_program == MeshProgram::skin_visor &&
                    (instance.algorithm == "bf.visor" || instance.algorithm == "bf.marked_visor") && !(flags & 0x8000u)
                ? section.software_eight_surface && basis && has_stream(9) && has_stream(10) && has_stream(11) &&
                    has_stream(12)
                : prepared.mesh_program == MeshProgram::skin_visor
                ? section.software_skin_surface && basis && has_stream(9) && has_stream(11)
                : prepared.mesh_program == MeshProgram::skin_canopy
                ? section.software_skin_surface && basis && has_stream(5) && has_stream(9) && has_stream(11)
                : prepared.mesh_program == MeshProgram::skin_glass ? section.software_skin_surface && basis &&
                    has_stream(5) && has_stream(9) && has_stream(11) && selector &&
                    (instance.algorithm != "bf.clear_glass" || color_stream)
                : (static_glass || prepared.mesh_program == MeshProgram::rigid_glass) ? (static_glass || parts) &&
                    basis && has_stream(5) && (instance.algorithm == "bf.vehicle_glass" || has_stream(8)) && selector &&
                    ((instance.algorithm != "bf.glass_layer" && instance.algorithm != "bf.glass_layer_clear") ||
                        has_stream(6))
                : prepared.mesh_program == MeshProgram::glazed
                ? basis && has_stream(4) && (instance.algorithm == "bf.rigid_glazed" ? parts : has_stream(6))
                : (prepared.mesh_program == MeshProgram::atlas || prepared.mesh_program == MeshProgram::uv_split)
                ? basis
                : (static_tint || prepared.mesh_program == MeshProgram::rigid_tint) ? (static_tint || parts) &&
                    has_stream(1) && has_stream(2) && has_stream(3) &&
                    ((instance.algorithm != "bf.mask_tint" && instance.algorithm != "bf.ground_tint" &&
                         instance.algorithm != "bf.fixed_packed_layer" && instance.algorithm != "bf.packed_layer" &&
                         instance.algorithm != "bf.tint_layer") ||
                        has_stream(6)) &&
                    (instance.algorithm != "bf.matrix_tint_bands" || selector) &&
                    ((instance.algorithm != "bf.tint_bands" && instance.algorithm != "bf.offset_layer") ||
                        (has_stream(6) && selector))
                                                                                    : basis &&
                    (wind ? parts && has_stream(8)
                            : paint ? (static_paint || parts) && has_stream(5) && has_stream(6) && has_stream(8)
                            : coating
                            ? (static_coating || parts) && has_stream(5) && has_stream(6) && color_stream && selector
                            : (parts || separate) && has_stream(5) && selector);
            const bool part_plant = plant_mode && has_stream(2) &&
                ((prepared.mesh_program == MeshProgram::stem_depth && (plant_mode == 1 || plant_mode == 10)) ||
                    (prepared.mesh_program == MeshProgram::leaf_shadow &&
                        ((plant_mode == 1 && has_stream(3)) || (plant_mode == 2 && section.software_depth_uv))) ||
                    (prepared.mesh_program == MeshProgram::leaf_depth && has_stream(3) &&
                        (plant_mode == 2 || plant_mode == 9 || has_stream(4))));
            const auto vehicle_layout = prepared.mesh_program == MeshProgram::part_vehicle_depth
                ? std::get<std::vector<std::uint32_t>>(instance.params.at("depth_layout")).front()
                : 0u;
            const bool single_vehicle_shadow = vehicle_layout == 1;
            if (vehicle_layout == 2) {
                vertex.variant = "skin_vehicle_depth";
            }
            if (single_vehicle_shadow) {
                vertex.variant = "single_uv";
            }
            const bool part_depth =
                (part_plant ||
                    (prepared.mesh_program == MeshProgram::wind_layer_mask_depth &&
                        instance.algorithm == "bf.wind_part_mask_depth" && section.software_vehicle_depth &&
                        has_stream(2) && has_stream(3) && has_stream(4)) ||
                    (prepared.mesh_program == MeshProgram::part_depth &&
                        ((instance.algorithm != "bf.rotor_depth" && instance.algorithm != "bf.wind_part_depth") ||
                            (section.software_depth_color && has_stream(2)))) ||
                    (prepared.mesh_program == MeshProgram::part_vehicle_depth && vehicle_layout != 2 && has_stream(2) &&
                        (single_vehicle_shadow ? section.software_depth_uv
                                               : section.software_vehicle_depth && has_stream(3) && has_stream(4))) ||
                    (prepared.mesh_program == MeshProgram::part_mask_depth_uv4 && section.software_part_uv4 &&
                        has_stream(3) &&
                        (instance.algorithm != "bf.rotor_mask_depth" ||
                            (section.software_depth_color && has_stream(2)))) ||
                    (prepared.mesh_program == MeshProgram::part_mask_depth && section.software_depth_uv &&
                        has_stream(2) &&
                        ((instance.algorithm != "bf.part_dual_scroll_depth" &&
                             instance.algorithm != "bf.matrix_dual_scroll_depth") ||
                            (section.software_dual_depth_uv && has_stream(3))))) &&
                section.software_part_depth && has_stream(1) &&
                little<std::uint32_t>(section.stream_inputs->source_buffer, 0) >= 88;
            const bool position = (flags & 0x1000u) ? section.software_float_position : section.software_half_position;
            if (position && has_stream(0) &&
                ((depth &&
                     (!plant_mode || plant_mode == 4 || plant_mode == 6 || plant_mode == 7 || plant_mode == 8 ||
                         plant_mode == 11)) ||
                    part_depth || surface)) {
                const bool has_branches = (plant_mode == 1 || plant_mode == 10) && section.wind_branches &&
                    !section.wind_branches->outside && section.wind_branches->indexed_vertices && !has_stream(15);
                // 第 16 个流指向 t2。矩阵排列仍将部件调色板写在末尾。
                const auto append_branches = [&](material::VertexMaterialInputs &inputs) {
                    auto &bytes = inputs.source_buffer;
                    const auto endpoints = std::as_bytes(std::span(section.wind_branches->endpoints));
                    const auto &component = section.wind_branches->wind;
                    const std::array<std::uint32_t, 16> record{component.position[0],
                        component.position[1],
                        component.position[2],
                        component.previous_w,
                        component.position[0],
                        component.position[1],
                        component.position[2],
                        component.current_w,
                        component.first[0],
                        component.first[1],
                        component.first[2],
                        component.first[3],
                        component.second[0],
                        component.second[1],
                        component.second[2],
                        component.second[3]};
                    if (bytes.size() > UINT32_MAX - 3u - sizeof(record) ||
                        endpoints.size() > UINT32_MAX - sizeof(record) - ((bytes.size() + 3u) & ~std::size_t{3})) {
                        return invalid_content(failure, "BF wind endpoint table exceeds the software stream range");
                    }
                    // t2 之前保留 MeshWind 输入记录，放置时把两份局部平移转换到世界。
                    const auto offset =
                        static_cast<std::uint32_t>(((bytes.size() + 3u) & ~std::size_t{3}) + sizeof(record));
                    bytes.resize(offset + endpoints.size());
                    std::memcpy(bytes.data() + offset - sizeof(record), record.data(), sizeof(record));
                    std::memcpy(bytes.data() + 60, &offset, sizeof(offset));
                    std::memcpy(bytes.data() + offset, endpoints.data(), endpoints.size());
                    return true;
                };
                const bool matrix_plant_stream = plant_mode == 9 || plant_mode == 10;
                const bool matrix_depth_stream = (matrix_plant_stream &&
                                                     (prepared.mesh_program == MeshProgram::leaf_depth ||
                                                         prepared.mesh_program == MeshProgram::stem_depth)) ||
                    instance.algorithm == "bf.matrix_depth" || instance.algorithm == "bf.matrix_scroll_depth" ||
                    instance.algorithm == "bf.matrix_dual_scroll_depth" ||
                    instance.algorithm == "bf.matrix_alpha_depth" || instance.algorithm == "bf.matrix_mask_depth";
                if (matrix_plant_stream || matrix_tint || matrix_finish || instance.algorithm == "bf.matrix_weighted" ||
                    instance.algorithm == "bf.matrix_weighted_mask" ||
                    (!static_tint && instance.algorithm == "bf.matrix_tint_bands") || selector_layout == 4 ||
                    matrix_vehicle || matrix_glass || vehicle_glass_layout == 3 ||
                    instance.algorithm == "bf.matrix_fixture" || instance.algorithm == "bf.matrix_fixture_uv4" ||
                    instance.algorithm == "bf.matrix_intact_uv4" || instance.algorithm == "bf.matrix_uv4" ||
                    instance.algorithm == "bf.matrix_intact_layered" || instance.algorithm == "bf.matrix_layered" ||
                    instance.algorithm == "bf.matrix_emissive_layered" ||
                    instance.algorithm == "bf.projected_mask_array" || matrix_depth_stream) {
                    if (section.part_transforms &&
                        section.stream_inputs->source_buffer.size() <= UINT32_MAX - section.part_transforms->size() &&
                        apply_part_pose(mesh,
                            section,
                            matrix_depth_stream       ? 2u
                                : matrix_plant_stream ? 8u
                                                      : 10u)) {
                        auto inputs = *section.stream_inputs;
                        if (has_branches && !append_branches(inputs)) {
                            return false;
                        }
                        if (inputs.source_buffer.size() > UINT32_MAX - section.part_transforms->size()) {
                            return invalid_content(
                                failure, "BF matrix and branch tables exceed the software stream range");
                        }
                        inputs.source_buffer.insert(inputs.source_buffer.end(),
                            section.part_transforms->begin(),
                            section.part_transforms->end());
                        vertex.inputs = material::retain_vertex_inputs(std::move(inputs));
                    } else {
                        vertex.diagnostic = asset::DataDiagnostic{"bf_part_transforms_missing",
                            "BF matrix-indexed streams require the original MeshSet part transforms"};
                        binding.diagnostic = vertex.diagnostic;
                    }
                } else if (plant_mode == 1 && has_branches) {
                    auto inputs = *section.stream_inputs;
                    if (!append_branches(inputs)) {
                        return false;
                    }
                    vertex.inputs = material::retain_vertex_inputs(std::move(inputs));
                } else {
                    vertex.inputs = section.stream_inputs;
                }
            } else if (instance.algorithm == "bf.rigid_face" && section.stream_inputs && !has_stream(14)) {
                vertex.diagnostic = asset::DataDiagnostic{"bf_face_adjacency",
                    "BF high-definition face requires an original adjacency table for the selected LOD"};
                binding.diagnostic = vertex.diagnostic;
            } else {
                vertex.diagnostic = asset::DataDiagnostic{"bf_vertex_layout_unresolved",
                    std::format("BF {} requires matching native software vertex streams", instance.algorithm)};
                binding.diagnostic = vertex.diagnostic;
            }
            if (camera_depth && vertex.selected && vertex.inputs && !vertex.diagnostic && !binding.diagnostic) {
                *camera_depth = prepared.camera_depth;
            }
            binding.vertex_candidates.push_back(std::move(vertex));
        }
        appearance.model_slots.push_back(std::move(binding));
        return true;
    }

    bool BundleMaterials::images(const asset::AssetRef &depot,
        std::span<const View> references,
        asset::AppearanceData &appearance,
        std::span<std::uint32_t> indices,
        diagnostics::Failure &failure,
        bool retain_native_mips) {
        struct PendingImage {
            asset::MaterialImage image;
            std::uint32_t index;
        };
        auto image_options = options;
        image_options.native_mips = options.native_mips || retain_native_mips;
        const auto cached_mips_sufficient = [&](std::uint32_t index) {
            return !image_options.native_mips || image_options.metadata_only ||
                !appearance.images[index].description.native_mips().empty();
        };
        auto next_image = static_cast<std::uint32_t>(appearance.images.size());
        std::vector<PendingImage> pending;
        std::vector<std::pair<TextureIdentity, std::uint32_t>> resolved_references;
        resolved_references.reserve(references.size());
        for (std::size_t n = 0; n < references.size(); ++n) {
            if (references[n].size() != ExportIdentity{}.size()) {
                return invalid_content(failure, "Frostbite material texture reference has an invalid original size");
            }
            TextureIdentity reference{{depot.source_path, depot.object_key}, {}};
            std::ranges::copy(references[n], reference.second.begin());
            if (const auto existing = images_by_reference.find(reference);
                existing != images_by_reference.end() && cached_mips_sufficient(existing->second)) {
                indices[n] = existing->second;
                continue;
            }
            Body texture;
            if (!texture_source(content, depot, references[n], texture, failure)) {
                return false;
            }
            const auto existing = images_by_source.find(texture.ref.asset_id);
            if (existing != images_by_source.end() && cached_mips_sufficient(existing->second)) {
                indices[n] = existing->second;
                resolved_references.emplace_back(std::move(reference), indices[n]);
                continue;
            }
            const auto staged = std::ranges::find_if(pending, [&](const auto &item) {
                return item.image.source_asset_id == texture.ref.asset_id;
            });
            if (staged != pending.end()) {
                indices[n] = staged->index;
                resolved_references.emplace_back(std::move(reference), indices[n]);
                continue;
            }
            asset::MaterialImage prepared;
            if (!texture_image(content, texture, image_options, prepared.description, failure)) {
                return false;
            }
            prepared.source_asset_id = texture.ref.asset_id;
            indices[n] = existing == images_by_source.end() ? next_image++ : existing->second;
            resolved_references.emplace_back(std::move(reference), indices[n]);
            pending.push_back({std::move(prepared), indices[n]});
        }
        for (auto &[image, index] : pending) {
            if (index < appearance.images.size()) {
                appearance.images[index] = std::move(image);
            } else {
                images_by_source.emplace(image.source_asset_id, index);
                appearance.images.push_back(std::move(image));
            }
        }
        for (auto &[reference, index] : resolved_references) {
            images_by_reference.try_emplace(std::move(reference), index);
        }
        return true;
    }
}
