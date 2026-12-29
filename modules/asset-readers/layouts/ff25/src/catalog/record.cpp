#include <qcodex/asset_readers/iw_fastfile/script_file.hpp>
#include "../native/model_record.hpp"
#include "../native/particle_system.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/localization/message.hpp>
#include "record.hpp"
#include "occurrence.hpp"
#include "bounded.hpp"
#include "../native/audio.hpp"
#include "../native/world_source.hpp"
#include "../native/world_transients.hpp"
#include "../native/fastfile/zone/tables.hpp"
#include <qcodex/asset_readers/iw_fastfile/native_data.hpp>
#include <qcodex/io/error.hpp>
#include <array>
#include <bit>
#include <format>
#include <limits>
#include <map>
#include <tuple>
#include <set>
#include <deque>

namespace qcodex::asset_readers::ff25::catalog_detail {
    namespace {
        struct Entry {
            std::uint32_t hash, kind;
            std::string_view name, domain;
            std::uint32_t size;
            bool preview;
        };
        constexpr Entry entries[] = {
#include "record_types.inc"
        };
        const Entry *entry(std::uint32_t hash) {
            const auto it = std::ranges::find(entries, hash, &Entry::hash);
            return it != std::end(entries) ? it : nullptr;
        }

        using iw_fastfile::SourceWord;
        constexpr SourceWord key_layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true}};
        constexpr SourceWord world_layout[] = {key_layout[0], {"world", 8, 8, "world body token", true}};
        // 可独立核对的字段布局。读取器未闭合时，以下字段仍可由同一发生项的有界来源核验。
        constexpr SourceWord vehicle_prefix[] = {
            key_layout[0], {"cstring_08", 8, 8, "CString token", true}, {"cstring_10", 16, 8, "CString token", true}};
        constexpr SourceWord suit_prefix[] = {{"slot_00", 0, 8, "FastFile token", true},
            {"slot_08", 8, 8, "FastFile token", true},
            {"slot_10", 16, 8, "FastFile token", true},
            {"descriptor_count", 24, 4, "u32 LE"},
            {"registered_asset_key", 32, 8, "u64 LE", true}};
        constexpr SourceWord weather_state_prefix[] = {key_layout[0],
            {"count_08", 8, 4, "u32 LE"},
            {"array_10", 16, 8, "FastFile token", true},
            {"count_18", 24, 4, "u32 LE"},
            {"array_20", 32, 8, "FastFile token", true}};
        struct VerifiedPrefix {
            std::uint32_t kind;
            std::size_t length;
            std::span<const SourceWord> fields;
        };
        constexpr VerifiedPrefix verified_prefixes[] = {
            {69, 32, vehicle_prefix}, {81, 40, suit_prefix}, {257, 40, weather_state_prefix}, {324, 8, key_layout}};

        /// @brief 保留有界 BODY 字节的只读所有权，进入载荷后按原位置读取。
        asset::DataField bounded_bytes(const std::shared_ptr<const BoundedAsset> &source,
            std::size_t offset,
            std::string name,
            std::string format) {
            const auto size = source->bytes().size() - offset;
            asset::DataEncoding encoding{
                0, std::move(format), {}, asset::DataPosition{std::nullopt, source->range.offset + offset, true}};
            encoding.deferred_size = size;
            encoding.read_page = [source, offset, size](std::size_t at, std::span<std::uint8_t> output, auto &issue) {
                if (at > size || output.size() > size - at) {
                    issue = {"invalid_content", "Requested byte page exceeds the verified native range"};
                    return false;
                }
                if (!source->receipt.lease->verify(issue)) {
                    return false;
                }
                std::ranges::copy(source->bytes().subspan(offset + at, output.size()), output.begin());
                return source->receipt.lease->verify(issue);
            };
            asset::DataValue result{
                asset::DataRawRange{size}, std::make_shared<const asset::DataEncoding>(std::move(encoding))};
            result.state = asset::DataFieldState::unknown_bytes;
            return {std::move(name), std::move(result), {}, asset::DataFieldRole::byte_range};
        }

        /// @brief 在原生读取停止后，另从同一租约的已知范围读取能够独立核验的成员。
        bool read_verified_prefix(const source::SourceContext &installation,
            const asset::AssetRef &ref,
            const ff::PackageLoader &packages,
            const ModelLayouts &layouts,
            const Entry &entry,
            const asset::DataDiagnostic &stop_reason,
            std::optional<std::size_t> read_stop,
            asset::SourceRecord &output,
            diagnostics::Failure &failure,
            std::stop_token stop,
            bool include_body) {
            using namespace iw_fastfile;
            using asset::DataFieldState;
            const auto registered = std::ranges::find(verified_prefixes, entry.kind, &VerifiedPrefix::kind);
            VerifiedPrefix configured{};
            const VerifiedPrefix *layout = registered != std::end(verified_prefixes) ? registered : nullptr;
            const native::FeatureRecord *feature = nullptr;
            if (entry.kind == 14) {
                if (!layouts.image_failure.code.empty()) {
                    failure = layouts.image_failure;
                    return false;
                }
                configured = {entry.kind, layouts.image.root.size, layouts.image.root.words};
                layout = &configured;
            } else if (const auto root = layouts.features.roots.find(entry.kind);
                layouts.feature_failure.code.empty() && root != layouts.features.roots.end() &&
                root->second.bounded_prefix) {
                feature = root->second.fallback;
                layout = &configured;
            }
            if (!layout) {
                failure = {stop_reason.code, stop_reason.message};
                return false;
            }
            BoundedAsset bounded;
            if (!bounded_asset(installation, ref, packages.inputs(), bounded, failure, stop, include_body)) {
                return false;
            }
            if (feature) {
                feature = &layouts.features.roots.at(entry.kind).for_build(bounded.source_changelist);
                configured = {entry.kind, feature->wire.size, feature->wire.words};
            }
            const auto key = ff::zone::asset_identity_offset(entry.kind, layout->length, &layouts);
            if (!key || bounded.bytes().size() < layout->length || *key > layout->length ||
                layout->length - *key < sizeof(std::uint64_t) ||
                data_word(bounded.bytes().subspan(*key, 8)) != bounded.range.key) {
                failure = {stop_reason.code, stop_reason.message};
                return false;
            }
            auto storage = std::make_shared<const BoundedAsset>(std::move(bounded));
            const auto raw = storage->bytes().first(layout->length);
            auto fields = source_words(raw, layout->fields);
            const auto classify_tokens = [](asset::DataValue::Object &fields) {
                for (auto &field : fields) {
                    if (field.data.encoding && field.data.encoding->format.ends_with(" token")) {
                        if (data_word(field.data.encoding->bytes)) {
                            field.data.state = DataFieldState::unbound_reference;
                        } else {
                            field.data.value = std::monostate{};
                            field.data.state = DataFieldState::empty_reference;
                        }
                    }
                }
            };
            classify_tokens(fields);
            if (feature) {
                for (const auto &field : feature->fields) {
                    if (field.action != native::FeatureAction::buffer) {
                        continue;
                    }
                    const auto &descriptor = layouts.features.buffer.wire;
                    const auto bytes = raw.subspan(field.offset, descriptor.size);
                    auto members = source_words(bytes, descriptor.words);
                    classify_tokens(members);
                    native_slot(fields, field.offset) =
                        with_encoding({std::move(members)}, field.offset, "inline structure", bytes);
                }
            }
            locate_fields(fields, asset::DataPosition{std::nullopt, storage->range.offset, true});
            asset::DataValue stop_field;
            stop_field.state = DataFieldState::boundary_stop;
            stop_field.diagnostic = stop_reason;
            if (read_stop && *read_stop >= storage->range.offset &&
                *read_stop - storage->range.offset <= storage->range.size) {
                stop_field.encoding = std::make_shared<const asset::DataEncoding>(
                    asset::DataEncoding{std::nullopt, "", {}, asset::DataPosition{std::nullopt, *read_stop, true}});
            }
            fields.push_back({"Native read stop", std::move(stop_field), {}, asset::DataFieldRole::byte_range});
            if (storage->bytes().size() > layout->length) {
                asset::DataValue::Object remaining{
                    bounded_bytes(storage, layout->length, "Uninterpreted serialized bytes", "bytes")};
                fields.push_back({"Remaining serialization", {std::move(remaining)}, {}, asset::DataFieldRole::view});
            }
            asset::SourceRecord result;
            static_cast<asset::SourceReceipt &>(result) = storage->receipt;
            result.asset = ref;
            result.record.logical_key = std::format("{:016x}", storage->range.key);
            result.record.native_key = result.record.logical_key;
            result.record.type_name = entry.name;
            result.record.pool_enum = entry.kind;
            result.record.diagnostics.push_back(stop_reason);
            result.record.record_size = static_cast<std::uint32_t>(layout->length);
            const auto prefix = storage->bytes().first(layout->length);
            result.record.bytes.assign(prefix.begin(), prefix.end());
            result.data = std::make_shared<const asset::DataValue>(asset::DataValue{std::move(fields)});
            result.data_partial = true;
            result.body = storage->body;
            result.data_body_range =
                asset::DataBodyRange{storage->range.offset, storage->range.offset + storage->range.size, false};
            if (!result.lease->verify(failure)) {
                return false;
            }
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            output = std::move(result);
            return true;
        }

        bool project_bounded_text(std::shared_ptr<const BoundedAsset> source,
            const source::SourceContext &installation,
            const ModelLayouts &layouts,
            bool rawfile,
            asset::SourceRecord &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            using asset::DataFieldState;
            const auto bytes = source->bytes();
            const auto &layout = rawfile
                ? layouts.rawfile
                : layouts.features.roots.at(*localized_kind(source->range.type_hash)).fallback->wire;
            const auto root_size = layout.size;
            if (bytes.size() < root_size) {
                record.data_failure =
                    diagnostics::Failure{"record_size_mismatch", "The source is shorter than its native text root"};
                return true;
            }
            if (rawfile) {
                FileStorage storage{FileStorage::Kind::raw};
                std::uint32_t packed;
                if (!ff::u32(bytes, layout.at("packed_length"), packed, failure) ||
                    !ff::u32(bytes, layout.at("plain_length"), storage.plain, failure) ||
                    !ff::u32(bytes, layout.at("export_path_key"), storage.key, failure)) {
                    return false;
                }
                storage.compressed = packed != 0;
                record.data_partial = false;
                return project_file(record, storage, bytes.subspan(root_size), failure, stop);
            }
            auto fields = source_words(bytes.first(root_size), layout.words);
            locate_fields(fields, asset::DataPosition{std::nullopt, source->range.offset, true});
            auto &slot = native_slot(fields, layout.at("value"));
            const auto token = data_word(slot.encoding->bytes);
            asset::DataReadRule rule{.count = bytes.size() - root_size,
                .stride = 1,
                .offset_base = "Immediately after the root",
                .target = asset::DataPosition{std::nullopt, source->range.offset + root_size, true}};
            asset::LocalizedEntry localized;
            native::strings::Codec codec;
            if (diagnostics::Failure issue; !native::strings::codec(installation.text_encoding, codec, issue)) {
                record.data_failure = std::move(issue);
                return true;
            }
            if (!bounded_localize(
                    bytes, source->range, layout, record.asset.ordinal, localized, failure, stop, codec)) {
                return false;
            }
            if (!token) {
                slot.value = std::monostate{};
                slot.state = DataFieldState::empty_reference;
            } else if (localized.raw) {
                asset::DataValue::Object views;
                views.push_back(bounded_bytes(source, root_size, "Encoded string", "NUL-terminated bytes"));
                views.back().data.state = DataFieldState::decoded;
                if (localized.text) {
                    views.push_back({"Decoded text", {*localized.text}, {}, asset::DataFieldRole::view});
                }
                rule.condition = "Read through the terminating NUL";
                rule.branch = "Inline CString";
                slot.summary = asset::DataSymbol{token, {}};
                slot.value = std::move(views);
                slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
            }
            if (localized.decode_error) {
                const auto &issue = *localized.decode_error;
                slot.state = issue.code == "unsupported_reference_state" ? DataFieldState::unbound_reference
                                                                         : DataFieldState::read_failed;
                slot.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                if (!localized.raw && bytes.size() > root_size) {
                    asset::DataValue::Object contents{
                        bounded_bytes(source, root_size, "Remaining serialized bytes", "bytes")};
                    fields.push_back(
                        {"Remaining serialization", {std::move(contents)}, {}, asset::DataFieldRole::view});
                }
            }
            record.data = std::make_shared<const asset::DataValue>(asset::DataValue{std::move(fields)});
            record.data_partial = localized.decode_error.has_value();
            return true;
        }

        struct SourceHeader {
            std::size_t size;
            std::span<const SourceWord> fields;
        };

        std::optional<SourceHeader> preview_header(std::uint32_t kind, const ModelLayouts &layouts) {
            switch (kind) {
            case 14:
                return SourceHeader{layouts.image.root.size, layouts.image.root.words};
            case 186:
                return SourceHeader{layouts.sound.root.size, layouts.sound.root.words};
            default:
                return {};
            }
        }

        /** @brief 从已核验的有效 FF/FP 正文读取独立资产头，不读取专用媒体预览。 */
        bool read_preview_header(const source::SourceContext &installation,
            const asset::AssetRef &ref,
            const ff::PackageLoader &packages,
            const Entry &entry,
            SourceHeader layout,
            asset::SourceRecord &output,
            diagnostics::Failure &failure,
            std::stop_token stop,
            bool include_body) {
            BoundedAsset bounded;
            if (!bounded_asset(installation, ref, packages.inputs(), bounded, failure, stop, include_body)) {
                return false;
            }
            const auto bytes = bounded.bytes();
            if (bytes.size() < layout.size || iw_fastfile::data_word(bytes.first(8)) != bounded.range.key) {
                failure = {"unsupported_layout",
                    "The registered key and fixed root could not be bound to the serialized record"};
                return false;
            }
            const auto header = bytes.first(layout.size);
            asset::SourceRecord result;
            static_cast<asset::SourceReceipt &>(result) = bounded.receipt;
            result.body = bounded.body;
            result.asset = ref;
            result.data_body_range =
                asset::DataBodyRange{bounded.range.offset, bounded.range.offset + bounded.range.size, false};
            result.record.logical_key = std::format("{:016x}", bounded.range.key);
            result.record.native_key = result.record.logical_key;
            result.record.type_name = entry.name;
            result.record.pool_enum = entry.kind;
            result.record.record_size = static_cast<std::uint32_t>(header.size());
            result.record.bytes.assign(header.begin(), header.end());
            auto fields = iw_fastfile::source_words(header, layout.fields);
            iw_fastfile::locate_fields(fields, asset::DataPosition{std::nullopt, bounded.range.offset, true});
            if (entry.kind == 186) {
                const auto &sound = packages.model_configuration(installation)->sound;
                const auto &storage = sound.storage(bounded.source_changelist);
                const auto &record_layout = sound.root;
                const auto slot_name = "inline_token_or_resident_key";
                auto &slot = iw_fastfile::native_slot(fields, record_layout.at(slot_name));
                const auto flags_at = record_layout.at("source_flags");
                const auto count_at = record_layout.count_at(slot_name);
                const auto inline_branch = storage.inline_bytes(header[flags_at]);
                const auto token = iw_fastfile::data_word(slot.encoding->bytes);
                const auto size = iw_fastfile::data_word(header.subspan(count_at, 4));
                const auto tail_size = bytes.size() - header.size();
                if (inline_branch) {
                    asset::DataReadRule rule{.count_offset = count_at,
                        .count_width = 4,
                        .count = size,
                        .stride = 1,
                        .condition = std::format(
                            "(u8(+0x{:x}) & 0x{:x}) == 0x{:x}", flags_at, storage.mask, storage.inline_value)};
                    if (!token) {
                        slot.value = std::monostate{};
                        slot.state = asset::DataFieldState::empty_reference;
                    } else if (size && tail_size == size) {
                        const auto source = std::make_shared<const BoundedAsset>(std::move(bounded));
                        asset::DataValue::Object contents{
                            bounded_bytes(source, layout.size, "Inline coded bytes", "coded audio bytes")};
                        contents.front().data.state = asset::DataFieldState::decoded;
                        slot.summary = asset::DataSymbol{token, {}};
                        slot.value = std::move(contents);
                        slot.navigation_field = 0;
                        rule.offset_base = "Immediately after the root";
                        rule.branch = "Inline coded bytes";
                        rule.target = asset::DataPosition{std::nullopt, source->range.offset + layout.size, true};
                    } else if (size) {
                        slot.state = asset::DataFieldState::unbound_reference;
                    }
                    slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
                }
                if (tail_size && (!inline_branch || !token || tail_size != size)) {
                    const auto source = std::make_shared<const BoundedAsset>(std::move(bounded));
                    asset::DataValue::Object contents{
                        bounded_bytes(source, layout.size, "Remaining serialized bytes", "bytes")};
                    fields.push_back(
                        {"Remaining serialization", {std::move(contents)}, {}, asset::DataFieldRole::view});
                }
            }
            result.data = std::make_shared<const asset::DataValue>(asset::DataValue{std::move(fields)});
            result.data_partial = true;
            if (!result.lease->verify(failure)) {
                return false;
            }
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            output = std::move(result);
            return true;
        }
        /** @brief 只从实际表面分区选择表报告使用量。几何及材质无需解码。 */
        bool world_partition_declarations(const ff::PackageGraph &graph,
            ff::zone::View header,
            asset::RecordData &data,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<ff::zone::View> world, partitions;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            native::WorldSourceLayout layout;
            if (!native::world_source_layout(graph, *world, layout, failure)) {
                return false;
            }
            ff::zone::View surfaces;
            ff::ByteSpan surface_fields;
            const auto &inputs = *layout.draw_inputs->element;
            const auto &partition_table = *inputs.child("surface_partitions");
            if (!graph.subview(*world, layout.draw_inputs->offset, inputs.wire.size, surfaces, failure) ||
                !graph.bytes(surfaces, surface_fields, failure) ||
                !graph.resolve(surfaces, partition_table.offset, partitions, failure)) {
                return false;
            }
            const auto count = ff::zone::decode<std::uint32_t>(surface_fields.subspan(partition_table.count_offset, 4));
            if (count == 0 && !partitions) {
                return true;
            }
            if (!partitions || partitions->size != partition_table.stride * std::uint64_t(count)) {
                failure = {"invalid_content", "World surface partition table differs from its declaration"};
                return false;
            }
            ff::ByteSpan bytes;
            if (!graph.bytes(*partitions, bytes, failure)) {
                return false;
            }
            std::map<std::uint32_t, std::uint32_t> uses;
            for (std::size_t n = 0; n < count; ++n) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto index = ff::zone::decode<std::uint16_t>(bytes.subspan(partition_table.stride * n, 2));
                if (index >= layout.transient_count) {
                    failure = {"invalid_content", "World surface uses a partition outside the original table"};
                    return false;
                }
                ++uses[index];
            }
            // 偏移以 GfxWorld 主体为基准。引用零值仍可由 World 的原 FastFile 声明解析。
            for (const auto &[index, surface_count] : uses) {
                data.fields.push_back(
                    {static_cast<std::uint32_t>(layout.transient_slots + layout.transient_stride * index),
                        8,
                        "world_surface_partition",
                        std::format("index={}, surfaces={}", index, surface_count)});
            }
            return true;
        }

        /** @brief 报告原 World 水体槽和网格声明，保留待进一步解析的来源身份。 */
        bool world_water_declarations(const ff::PackageGraph &graph,
            ff::zone::View header,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            std::optional<ff::zone::View> world, water;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            native::WorldSourceLayout layout;
            ff::ByteSpan world_fields;
            if (!native::world_source_layout(graph, *world, layout, failure) ||
                !graph.bytes(*world, world_fields, failure)) {
                return false;
            }
            const auto slot = static_cast<std::uint32_t>(layout.water_system->offset);
            const auto token = ff::zone::decode<std::uint64_t>(world_fields.subspan(slot, 8));
            const bool resolved = graph.asset_field(*world, slot, layout.water_system->kind, water, failure);
            if (!resolved || !water) {
                const auto state = !resolved || token ? "unresolved" : "absent";
                data.fields.push_back(
                    {slot, 8, "world_water_system", std::format("token=0x{:016x}, {}", token, state)});
                return resolved;
            }
            ff::ByteSpan fields;
            if (!graph.bytes(*water, fields, failure)) {
                return false;
            }
            const auto *water_layouts = graph.model_layouts(*water, failure);
            if (!water_layouts) {
                return false;
            }
            const auto *grid = water_layouts->features.water_scene_grid(water->size);
            if (!grid) {
                failure = {"unsupported_layout", "FF25 watersystem grid differs from the verified MP and SP layouts"};
                data.fields.push_back(
                    {slot, 8, "world_water_system", std::format("token=0x{:016x}, unsupported_layout", token)});
                return false;
            }
            const auto key = ff::zone::decode<std::uint64_t>(fields.first(8));
            data.fields.push_back(
                {slot, 8, "world_water_system", std::format("token=0x{:016x}, bound_key=0x{:016x}", token, key)});
            const auto &wire = grid->element->wire;
            for (const auto &[name, role] : {std::pair{"provider_count", "world_water_provider_count"},
                     std::pair{"grid_tile_count", "world_water_tile_count"},
                     std::pair{"grid_width", "world_water_grid_width"},
                     std::pair{"grid_height", "world_water_grid_height"}}) {
                const auto offset = static_cast<std::uint32_t>(grid->offset + wire.at(name));
                data.fields.push_back(
                    {offset, 4, role, std::to_string(ff::zone::decode<std::uint32_t>(fields.subspan(offset, 4)))});
            }
            return true;
        }
        /** @brief 报告 CTSkyLight 共用的原 40 B 流描述符和可读取的纹理描述。 */
        bool report_ctskylight_texture_buffer(const ff::PackageGraph &graph,
            ff::zone::View rows,
            std::uint32_t offset,
            std::uint32_t index,
            ff::ByteSpan fields,
            const iw_fastfile::RecordLayout &entry_layout,
            std::string_view role,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            const auto *profile = graph.model_layouts(rows, failure);
            if (!profile) {
                return false;
            }
            const auto &layout = profile->features.buffer;
            const auto descriptor = fields.subspan(offset, layout.wire.size);
            const auto header_slot = layout.wire.at("inline_bytes");
            const auto data_slot = layout.wire.at("external_bytes");
            const auto source_word =
                ff::zone::decode<std::uint64_t>(descriptor.subspan(layout.wire.at("stream_key"), 8));
            const auto selector = ff::zone::decode<std::int32_t>(descriptor.subspan(layout.wire.at("active"), 4));
            const auto flags = ff::zone::decode<std::uint32_t>(descriptor.subspan(layout.wire.at("flags"), 4));
            const auto header_token = ff::zone::decode<std::uint64_t>(descriptor.subspan(header_slot, 8));
            const auto data_token = ff::zone::decode<std::uint64_t>(descriptor.subspan(data_slot, 8));
            const auto mode = flags & layout.mode_mask;
            std::optional<ff::zone::View> source_metadata, payload;
            if ((std::ranges::find(layout.inline_modes, mode) != layout.inline_modes.end() &&
                    !graph.resolve(rows, offset + header_slot, source_metadata, failure)) ||
                (selector < layout.byte_source_below && !graph.resolve(rows, offset + data_slot, payload, failure))) {
                return false;
            }
            const char *state = "absent";
            if (payload) {
                state = "bound";
            } else if (selector >= layout.byte_source_below && (source_word || flags || header_token || data_token)) {
                state = "runtime_selected";
            } else if (data_token) {
                state = "unresolved";
            }
            data.fields.push_back({offset,
                static_cast<std::uint32_t>(layout.wire.size),
                std::string(role),
                std::format("row={}, source_word=0x{:016x}, flags=0x{:08x}, "
                            "metadata_token=0x{:016x}, metadata_bytes={}, data_token=0x{:016x}, "
                            "bound_bytes={}, state={}",
                    index,
                    source_word,
                    flags,
                    header_token,
                    source_metadata ? source_metadata->size : 0,
                    data_token,
                    payload ? payload->size : 0,
                    state)});
            if (source_metadata && source_metadata->size == entry_layout.size * 2) {
                ff::ByteSpan metadata;
                if (!graph.bytes(*source_metadata, metadata, failure)) {
                    return false;
                }
                const auto metadata_role = std::string(role) + "_metadata";
                const auto stride = static_cast<std::uint32_t>(entry_layout.size);
                for (std::uint32_t slot = 0; slot != 2; ++slot) {
                    const auto entry = metadata.subspan(slot * stride, stride);
                    const auto word = [&](std::string_view name) {
                        return ff::zone::decode<std::uint32_t>(entry.subspan(entry_layout.at(name), 4));
                    };
                    const auto half = [&](std::string_view name) {
                        return std::uint32_t{ff::zone::decode<std::uint16_t>(entry.subspan(entry_layout.at(name), 2))};
                    };
                    data.fields.push_back({slot * stride,
                        stride,
                        metadata_role,
                        std::format("row={}, entry={}, words={:08x} {:08x} {:08x} {:08x}",
                            index,
                            slot,
                            word("length"),
                            half("width") | (half("height") << 16),
                            half("extent") | (std::uint32_t{entry[entry_layout.at("flags")]} << 16) |
                                (std::uint32_t{entry[entry_layout.at("format")]} << 24),
                            word("stream_offset"))});
                }
            }
            return true;
        }

        /** @brief 核验 World 天空间接光的原图引用和光照状态行，读取范围仅限原图头和表体。 */
        bool report_world_ctskylight_sources(const ff::PackageGraph &graph,
            ff::zone::View owner,
            ff::ByteSpan fields,
            const native::FeatureField &frame_images,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            const auto &layout = *frame_images.element;
            const auto start = static_cast<std::uint32_t>(frame_images.offset);
            constexpr std::array<std::pair<std::string_view, std::string_view>, 6> images{{{"image_000", "detail_mask"},
                {"image_008", "height_map"},
                {"image_010", "svd_coefficient"},
                {"image_018", "svd_basis"},
                {"image_180", "block_indirection"},
                {"image_188", "block_atlas"}}};
            const auto location = [&](std::string_view name) {
                return start + static_cast<std::uint32_t>(layout.wire.at(name));
            };
            const auto scalar = [&](std::string_view name, std::size_t component = 0) {
                return ff::zone::decode<float>(
                    fields.subspan(location(name) + component * sizeof(float), sizeof(float)));
            };
            std::array<bool, images.size()> declared{};
            for (std::size_t index = 0; index < images.size(); ++index) {
                const auto [name, label] = images[index];
                const auto &image_field = *layout.child(name);
                const auto slot = location(name);
                const auto token = ff::zone::decode<std::uint64_t>(fields.subspan(slot, 8));
                declared[index] = token != 0;
                if (!token) {
                    data.fields.push_back({slot, 8, "world_ctskylight_image_source",
                        std::format("slot={}, state=absent", label)});
                    continue;
                }
                std::optional<ff::zone::View> image;
                diagnostics::Failure image_failure;
                ff::ByteSpan header;
                if (!graph.asset_field(owner, slot, image_field.kind, image, image_failure) ||
                    (image && !graph.bytes(*image, header, image_failure))) {
                    if (!asset::isolatable_content_error(image_failure.code)) {
                        failure = std::move(image_failure);
                        return false;
                    }
                    data.fields.push_back({slot, 8, "world_ctskylight_image_source",
                        std::format("slot={}, state=unresolved, code={}", label, image_failure.code)});
                    continue;
                }
                const auto *profile = image ? graph.model_layouts(*image, failure) : nullptr;
                if (image && !profile) {
                    return false;
                }
                if (profile && !profile->image_failure.code.empty()) {
                    failure = profile->image_failure;
                    return false;
                }
                if (!profile || header.size() != profile->image.root.size) {
                    data.fields.push_back({slot, 8, "world_ctskylight_image_source",
                        std::format("slot={}, state={}", label, image ? "unsupported_header" : "unresolved")});
                    continue;
                }
                const auto size = [&](std::size_t offset) {
                    return ff::zone::decode<std::uint16_t>(header.subspan(offset, 2));
                };
                const auto &layout = profile->image.coordinates;
                data.fields.push_back({slot,
                    8,
                    "world_ctskylight_image_source",
                    std::format(
                        "slot={}, state=bound_header, key=0x{:016x}, extent={}x{}x{}, layers={}, format=0x{:02x}, "
                        "mips={}, flags=0x{:08x}, bytes={}, streams={}",
                        label,
                        ff::zone::decode<std::uint64_t>(header.subspan(layout.asset_key, 8)) & ff::zone::name_mask,
                        size(layout.width),
                        size(layout.height),
                        size(layout.depth),
                        size(layout.array_layers),
                        header[layout.internal_format],
                        header[layout.mip_count],
                        ff::zone::decode<std::uint32_t>(header.subspan(layout.flags, 4)),
                        ff::zone::decode<std::uint32_t>(header.subspan(layout.resident_bytes, 4)),
                        header[layout.stream_count] & layout.stream_count_mask)});
            }

            // MP 087c4c60–087c4c92 / SP 08635b50–08635b82 在 144 B 行的 +0x88 选择光照状态。
            const auto &buffers = *layout.child("buffers");
            const auto &row_layout = *buffers.element;
            const auto &buffer_field = *row_layout.child("buffer");
            const auto count_slot = start + static_cast<std::uint32_t>(buffers.count_offset);
            const auto pointer_slot = start + static_cast<std::uint32_t>(buffers.offset);
            const auto count = ff::zone::decode<std::uint32_t>(fields.subspan(count_slot, 4));
            // MP 0b492f9b–0b493014 / SP 0b3117bb–0b311831 的普通静态来源门控。
            const bool authored_route = scalar("sky_maximum_xy") > scalar("sky_minimum_xy") && declared[0] &&
                declared[1] && ((declared[2] && declared[3]) || count >= 2);
            const auto minimum = location("sky_minimum_xy");
            const auto maximum = location("sky_maximum_xy");
            const auto bounds_begin = std::min(minimum, maximum);
            const auto bounds_size = std::max(minimum, maximum) + 2 * sizeof(float) - bounds_begin;
            data.fields.push_back({bounds_begin,
                static_cast<std::uint32_t>(bounds_size),
                "world_ctskylight_bounds",
                std::format("min_xy=({}, {}), max_xy=({}, {}), authored_route={}",
                    scalar("sky_minimum_xy"),
                    scalar("sky_minimum_xy", 1),
                    scalar("sky_maximum_xy"),
                    scalar("sky_maximum_xy", 1),
                    authored_route)});

            // MP 086e308a–086e309a / SP 0855c8d7–0855c8e7 选择原探针重算的边界系数。
            const auto boundary_gate = scalar("sky_boundary_weight_0", 3);
            data.fields.push_back({location("sky_boundary_weight_0") + 3 * std::uint32_t{sizeof(float)},
                4,
                "world_ctskylight_boundary_reprojection",
                std::format("gate={}, authored_route={}", boundary_gate, authored_route && boundary_gate > 0.f)});

            // MP 086f462b 与 SP 0856db22 按同一标量开启原块分支。
            // MP %9920–9963 与 SP %9653–9696 采用这里的四个寻址分量与两个逆尺寸。
            const auto block_gate = scalar("sky_blocks_gate");
            const auto cell_at = location("sky_cell_scale");
            const auto indirection_at = location("sky_indirection_scale");
            const auto atlas_at = location("sky_atlas_inv_extent");
            const auto gate_at = location("sky_blocks_gate");
            const auto block_begin = std::min({cell_at, indirection_at, atlas_at, gate_at});
            const auto block_end = std::max({cell_at + 8, indirection_at + 8, atlas_at + 8, gate_at + 4});
            data.fields.push_back({block_begin,
                block_end - block_begin,
                "world_ctskylight_block_lookup",
                std::format("gate={}, authored_route={}, source_pair={}, cell_scale=({}, {}), "
                            "indirection_scale=({}, {}), atlas_inv_extent=({}, {})",
                    block_gate,
                    authored_route && block_gate > 0.f,
                    declared[4] && declared[5],
                    scalar("sky_cell_scale"),
                    scalar("sky_cell_scale", 1),
                    scalar("sky_indirection_scale"),
                    scalar("sky_indirection_scale", 1),
                    scalar("sky_atlas_inv_extent"),
                    scalar("sky_atlas_inv_extent", 1))});
            std::optional<ff::zone::View> rows;
            if (!graph.resolve(owner, pointer_slot, rows, failure)) {
                return false;
            }
            data.fields.push_back({pointer_slot, 8, "world_ctskylight_state_table",
                std::format("rows={}, state={}", count, rows ? "bound" : count ? "unresolved" : "absent")});
            if (!rows) {
                return true;
            }
            const auto stride = static_cast<std::uint32_t>(buffers.stride);
            if (rows->size != std::uint64_t(count) * stride || rows->size > std::numeric_limits<std::uint32_t>::max()) {
                failure = {"invalid_content", "FF25 CTSkyLight state table differs from its declared rows"};
                return false;
            }
            ff::ByteSpan table;
            if (!graph.bytes(*rows, table, failure)) {
                return false;
            }
            for (std::uint32_t index = 0; index < count; ++index) {
                const auto offset = index * stride + static_cast<std::uint32_t>(row_layout.wire.at("selection_mask"));
                data.fields.push_back({offset,
                    8,
                    "world_ctskylight_state_mask",
                    std::format(
                        "row={}, mask=0x{:016x}", index, ff::zone::decode<std::uint64_t>(table.subspan(offset, 8)))});
                const auto buffer_offset = index * stride + static_cast<std::uint32_t>(buffer_field.offset);
                if (count > 1 &&
                    !report_ctskylight_texture_buffer(graph,
                        *rows,
                        buffer_offset,
                        index,
                        table,
                        buffer_field.buffer_inline_element->wire,
                        "world_ctskylight_state_buffer",
                        data,
                        failure)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 报告 World 帧选择器读取的原图像槽及原数值。 */
        bool world_environment_frame_declarations(const ff::PackageGraph &graph,
            ff::zone::View header,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            std::optional<ff::zone::View> world, layers;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            native::WorldSourceLayout layout;
            ff::ByteSpan world_fields;
            if (!native::world_source_layout(graph, *world, layout, failure) ||
                !graph.bytes(*world, world_fields, failure)) {
                return false;
            }
            std::optional<native::WorldFallbackProbeRegions> regions;
            if (!native::read_world_fallback_probe_regions(graph, *world, regions, failure)) {
                return false;
            }
            if (regions) {
                const auto stride = static_cast<std::uint32_t>(regions->table->stride);
                const auto &wire = regions->table->element->wire;
                const auto count = static_cast<std::uint32_t>(regions->rows.size() / stride);
                data.fields.push_back({static_cast<std::uint32_t>(regions->table->offset),
                    8,
                    "world_fallback_probe_region_table",
                    std::format("rows={}, {}", count, count ? "bound" : "absent")});
                data.fields.push_back({regions->layered_destination_slot,
                    4,
                    "world_fallback_probe_region_layered_destination",
                    std::to_string(regions->layered_destination)});
                data.fields.push_back({regions->first_on_miss_slot,
                    1,
                    "world_fallback_probe_region_first_on_miss",
                    regions->first_on_miss ? "true" : "false"});
                for (std::uint32_t index = 0; index < count; ++index) {
                    const auto offset = index * stride;
                    const auto row = regions->rows.subspan(offset, stride);
                    const auto value = [&](std::string_view field, std::size_t axis) {
                        return ff::zone::decode<float>(
                            row.subspan(wire.at(field) + axis * sizeof(float), sizeof(float)));
                    };
                    data.fields.push_back({offset,
                        stride,
                        "world_fallback_probe_region",
                        std::format("row={}, center=({}, {}, {}), half_extent=({}, {}, {})",
                            index,
                            value("center", 0),
                            value("center", 1),
                            value("center", 2),
                            value("half_extent", 0),
                            value("half_extent", 1),
                            value("half_extent", 2))});
                }
            }
            const auto *record_layout = native::world_body_layout(graph, *world, failure);
            if (!record_layout) {
                return false;
            }
            const auto &environment = *record_layout->child("environment");
            const auto slot = static_cast<std::uint32_t>(environment.offset);
            const auto token = ff::zone::decode<std::uint64_t>(world_fields.subspan(slot, 8));
            if (!graph.resolve(*world, slot, layers, failure)) {
                return false;
            }
            data.fields.push_back({slot,
                8,
                "world_environment_frame_table",
                std::format("token=0x{:016x}, {}",
                    token,
                    layers      ? "bound"
                        : token ? "unresolved"
                                : "absent")});
            if (!layers) {
                return true;
            }
            ff::ByteSpan fields;
            if (!graph.bytes(*layers, fields, failure)) {
                return false;
            }
            const auto *frame_layout = native::world_environment_layout(graph, *layers, failure);
            if (!frame_layout) {
                return false;
            }
            const auto &frame_images = *frame_layout->child("images_and_buffers");
            const auto &sky = frame_images.element->wire;
            const auto &probe_variants = *frame_layout->child("probe_variants");
            const auto &probe_states = *frame_layout->child("buffers");
            // MP 0b492f50 / SP 0b311770 从扩展行 +0x48 检查四个已声明的 Image14 槽。
            const auto start = static_cast<std::uint32_t>(frame_images.offset);
            constexpr std::string_view image_fields[] = {"image_000", "image_008", "image_010", "image_018"};
            for (std::uint32_t index = 0; index < std::size(image_fields); ++index) {
                const auto offset = start + static_cast<std::uint32_t>(sky.at(image_fields[index]));
                const auto image = ff::zone::decode<std::uint64_t>(fields.subspan(offset, 8));
                data.fields.push_back({offset,
                    8,
                    "world_environment_frame_image",
                    std::format("index={}, token=0x{:016x}", index, image)});
            }
            // MP 0b493226–0b49324a 从该行计算帧中的两套归一化范围和图像层倍率。
            for (const auto name : {"sky_minimum_xy", "sky_maximum_xy", "sky_column_height_ranges"}) {
                const auto offset = start + static_cast<std::uint32_t>(sky.at(name));
                for (const auto scalar : {offset, offset + std::uint32_t{sizeof(float)}}) {
                    const auto value = ff::zone::decode<float>(fields.subspan(scalar, sizeof(float)));
                    data.fields.push_back({scalar, 4, "world_environment_frame_scalar", std::format("{}", value)});
                }
            }
            if (!report_world_ctskylight_sources(graph, *layers, fields, frame_images, data, failure)) {
                return false;
            }
            const auto state_count_offset = static_cast<std::uint32_t>(probe_states.count_offset);
            const auto state_count = ff::zone::decode<std::uint32_t>(fields.subspan(state_count_offset, 4));
            data.fields.push_back(
                {state_count_offset, 4, "world_environment_frame_variant_count", std::to_string(state_count)});
            const auto collision_slot = static_cast<std::uint32_t>(frame_layout->wire.at("collision_limit"));
            const auto light_slot = static_cast<std::uint32_t>(frame_layout->wire.at("lighting_limit"));
            const auto collision_limit = ff::zone::decode<std::int32_t>(fields.subspan(collision_slot, 4));
            const auto light_limit = ff::zone::decode<std::int32_t>(fields.subspan(light_slot, 4));
            data.fields.push_back(
                {collision_slot, 4, "world_environment_collision_override_limit", std::to_string(collision_limit)});
            data.fields.push_back({light_slot, 4, "world_environment_light_state_limit", std::to_string(light_limit)});
            // MP 086e055f–086e0ada、SP 08559da9–0855a327：原回退探针有 29 个半精度通道。
            // 普通布局的后续字段随前部图像区间一起前移八字节。
            constexpr std::uint32_t probe_bytes = 58;
            const auto base_offset = start + static_cast<std::uint32_t>(frame_images.element->wire.at("inline_probe"));
            data.fields.push_back(iw_fastfile::fallback_probe_field(
                fields.subspan(base_offset).first<probe_bytes>(), base_offset, "world_fallback_probe_base", "inline"));
            const auto report_table = [&](const native::FeatureField &table_layout, std::string_view role) {
                const auto &row_layout = *table_layout.element;
                const auto stride = static_cast<std::uint32_t>(table_layout.stride);
                const auto count = ff::zone::decode<std::int32_t>(fields.subspan(table_layout.count_offset, 4));
                const auto table_at = static_cast<std::uint32_t>(table_layout.offset);
                const auto table_token = ff::zone::decode<std::uint64_t>(fields.subspan(table_at, 8));
                std::optional<ff::zone::View> table;
                if (!graph.resolve(*layers, table_at, table, failure)) {
                    return false;
                }
                if (count < 0 ||
                    (table &&
                        (table->size != std::uint64_t(count) * stride ||
                            table->size > std::numeric_limits<std::uint32_t>::max()))) {
                    failure = {"invalid_content", "FF25 World fallback probe table differs from its declared rows"};
                    return false;
                }
                data.fields.push_back({table_at,
                    8,
                    std::string(role) + "_table",
                    std::format("token=0x{:016x}, rows={}, {}",
                        table_token,
                        count,
                        table                      ? "bound"
                            : table_token || count ? "unresolved"
                                                   : "absent")});
                if (table) {
                    ff::ByteSpan rows;
                    if (!graph.bytes(*table, rows, failure)) {
                        return false;
                    }
                    for (std::uint32_t row = 0; row < std::uint32_t(count); ++row) {
                        const auto offset = row * stride;
                        const auto coefficients =
                            offset + static_cast<std::uint32_t>(row_layout.wire.at("probe_coefficients"));
                        data.fields.push_back(
                            iw_fastfile::fallback_probe_field(rows.subspan(coefficients).first<probe_bytes>(),
                                coefficients,
                                std::string(role),
                                std::format("row={}", row)));
                        if (row_layout.wire.fields.contains("selection_mask")) {
                            // MP 087beed0/087bf060、SP 0862fc20/0862fdb0 匹配当前和过渡光照状态。
                            const auto mask_slot =
                                offset + static_cast<std::uint32_t>(row_layout.wire.at("selection_mask"));
                            const auto exponent_slot =
                                offset + static_cast<std::uint32_t>(row_layout.wire.at("scale_exponent"));
                            const auto mask = ff::zone::decode<std::uint64_t>(rows.subspan(mask_slot, 8));
                            const auto exponent = ff::zone::decode<std::int32_t>(rows.subspan(exponent_slot, 4));
                            data.fields.push_back({mask_slot,
                                8,
                                "world_fallback_probe_state_mask",
                                std::format("row={}, mask=0x{:016x}", row, mask)});
                            data.fields.push_back({exponent_slot,
                                4,
                                "world_fallback_probe_state_scale_exponent",
                                std::format("row={}, exponent={}", row, exponent)});
                            // MP 087c684d / SP 0863773d 仅为原启用位为 1 的行请求纹理。
                            const auto texture_gate =
                                offset + static_cast<std::uint32_t>(row_layout.wire.at("sky_texture_gate"));
                            data.fields.push_back({texture_gate,
                                1,
                                "world_ctskylight_fallback_texture_gate",
                                std::format("row={}, value={}", row, rows[texture_gate])});
                            // MP 087c4d60–087c4dc6 / SP 08635c50–08635cb6 从 +0x48 绑定高处回退图。
                            const auto &buffer = *row_layout.child("buffer");
                            const auto buffer_offset = offset + static_cast<std::uint32_t>(buffer.offset);
                            if (!report_ctskylight_texture_buffer(graph,
                                    *table,
                                    buffer_offset,
                                    row,
                                    rows,
                                    buffer.buffer_inline_element->wire,
                                    "world_ctskylight_fallback_buffer",
                                    data,
                                    failure)) {
                                return false;
                            }
                        }
                    }
                }
                return true;
            };
            if (!report_table(probe_variants, "world_fallback_probe_variant") ||
                !report_table(probe_states, "world_fallback_probe_state")) {
                return false;
            }
            return true;
        }

        /** @brief 报告原 World 灯光命名空间的范围字段及物理灯记录数。 */
        bool world_primary_light_declarations(const ff::PackageGraph &graph,
            ff::zone::View header,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            std::optional<ff::zone::View> world;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            const auto *layout = native::world_body_layout(graph, *world, failure);
            ff::ByteSpan fields;
            if (!layout || !graph.bytes(*world, fields, failure)) {
                return false;
            }
            const auto &field = *layout->child("light_records");
            const auto count = ff::zone::decode<std::uint32_t>(fields.subspan(field.count_offset, field.count_width));
            std::optional<ff::zone::View> rows;
            if (!graph.resolve(*world, field.offset, rows, failure)) {
                return false;
            }
            if ((count && !rows) || (rows && rows->size != std::uint64_t(count) * field.stride)) {
                failure = {"invalid_content", "FF25 World light table differs from its native count"};
                return false;
            }
            data.fields.push_back({static_cast<std::uint32_t>(field.count_offset),
                static_cast<std::uint32_t>(field.count_width),
                "world_light_record_count",
                std::to_string(count)});
            // MP 089a48bd–089a494e 和 SP 0881603d–088160ce 的五个范围读取同一组字段。
            // 旧布局使用不同字段位置，暂只报告已由各自原始范围重建程序核对的布局。
            if (layout->wire.fields.contains("directional_record_count")) {
                for (const auto name : native::world_light_range_fields) {
                    const auto at = static_cast<std::uint32_t>(layout->wire.at(name));
                    const auto value = ff::zone::decode<std::uint32_t>(fields.subspan(at, sizeof(std::uint32_t)));
                    data.fields.push_back(
                        {at, sizeof(std::uint32_t), "world_light_namespace_range_word", std::to_string(value)});
                }
            }
            return true;
        }

        /** @brief 报告 FF25 ComMap 两份原灯光记录及共用 ID 的源范围。 */
        bool common_map_light_declarations(const ff::PackageGraph &graph,
            ff::zone::View header,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            native::ComMapLightTables tables;
            if (!native::read_com_map_light_tables(graph, header, tables, failure)) {
                return false;
            }
            const auto &body = *tables.body_layout;
            const auto &primary = *body.child("light_records_0");
            const auto primary_slot = static_cast<std::uint32_t>(primary.offset);
            const auto secondary_slot = static_cast<std::uint32_t>(body.child("light_records_1")->offset);
            const auto &row_layout = tables.row_layout->wire;
            const auto stride = row_layout.size;
            const auto type_slot = tables.authored_layout->wire.at("type");
            const auto profile_slot = tables.authored_layout->wire.at("profile");
            const auto intensity_slot = row_layout.at("intensity");
            data.fields.push_back({static_cast<std::uint32_t>(primary.count_offset),
                static_cast<std::uint32_t>(primary.count_width),
                "com_map_authored_light_count",
                std::to_string(tables.primary.size() / stride)});
            if (tables.primary.empty()) {
                return true;
            }
            data.fields.push_back({primary_slot,
                8,
                "com_map_authored_light_row_layout",
                std::format("stride={}, type_offset=0x{:x}, profile_offset=0x{:x}", stride, type_slot, profile_slot)});
            data.fields.push_back(iw_fastfile::common_map_light_table_field(
                tables.primary, primary_slot, stride, type_slot, intensity_slot));
            data.fields.push_back(iw_fastfile::common_map_light_table_field(
                tables.secondary, secondary_slot, stride, type_slot, intensity_slot));
            for (std::size_t index = 0; index < tables.ids.size() / tables.id_layout->wire.size; ++index) {
                const auto id = tables.id(index);
                const auto add_directional_row = [&](ff::ByteSpan table, std::uint32_t slot) {
                    const auto row = table.subspan(index * stride, stride);
                    if (row[type_slot] != 1) {
                        return;
                    }
                    // 保留原字节与独立记录身份，避免将盘面字段解释为运行时太阳输入。
                    data.fields.push_back({slot,
                        8,
                        "com_map_directional_light_row",
                        std::format(
                            "row={}, id={}, intensity={}, flags_a8={:#010x}, e0={:#010x}, e4={:#010x}, e8={:#010x}",
                            index,
                            id,
                            ff::zone::decode<float>(row.subspan(intensity_slot, sizeof(float))),
                            ff::zone::decode<std::uint32_t>(row.subspan(row_layout.at("flags"), sizeof(std::uint32_t))),
                            ff::zone::decode<std::uint32_t>(
                                row.subspan(row_layout.at("field_e0"), sizeof(std::uint32_t))),
                            ff::zone::decode<std::uint32_t>(
                                row.subspan(row_layout.at("water_sun_scale"), sizeof(std::uint32_t))),
                            ff::zone::decode<std::uint32_t>(
                                row.subspan(row_layout.at("field_e8"), sizeof(std::uint32_t))))});
                };
                add_directional_row(tables.primary, primary_slot);
                add_directional_row(tables.secondary, secondary_slot);
            }
            return true;
        }

        /** @brief 报告原反射探针候选映射中的分区和描述行范围。 */
        bool world_reflection_probe_routes(const ff::PackageGraph &graph,
            ff::zone::View owner,
            const native::FeatureRecord &layout,
            std::uint32_t world_offset,
            asset::RecordData &data,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &routes_field = *layout.child("routes");
            const auto route_slot = static_cast<std::uint32_t>(routes_field.offset);
            const auto count_slot = static_cast<std::uint32_t>(routes_field.count_offset);
            native::WorldReflectionProbeRoutes source;
            if (!native::read_world_reflection_probe_routes(graph, owner, layout, source, failure, stop)) {
                return false;
            }
            data.fields.push_back({world_offset + count_slot,
                4,
                "world_reflection_probe_candidate_count",
                std::to_string(source.candidate_count)});

            struct PartitionRoutes {
                std::uint64_t first_pairs = 0, additional_pairs = 0;
                std::uint16_t highest_first_row = 0, highest_row = 0;
            };
            std::map<std::uint16_t, PartitionRoutes> partitions;
            for (const auto &route : source.entries) {
                auto &use = partitions[route.partition];
                if (route.first) {
                    ++use.first_pairs;
                    use.highest_first_row = (std::max)(use.highest_first_row, route.descriptor);
                } else {
                    ++use.additional_pairs;
                }
                use.highest_row = (std::max)(use.highest_row, route.descriptor);
            }
            data.fields.push_back({world_offset + route_slot,
                8,
                "world_reflection_probe_empty_candidate_count",
                std::to_string(source.empty_count)});
            for (const auto &[partition, routes] : partitions) {
                data.fields.push_back({world_offset + route_slot,
                    8,
                    "world_reflection_probe_partition_routes",
                    std::format(
                        "partition={}, first_pairs={}, additional_pairs={}, highest_first_row={}, highest_row={}",
                        partition,
                        routes.first_pairs,
                        routes.additional_pairs,
                        routes.highest_first_row,
                        routes.highest_row)});
            }
            return true;
        }

        /** @brief 报告原反射探针表与 SH 记录分配，保留原 World 相对位置。 */
        bool world_reflection_probe_declarations(const ff::PackageGraph &graph,
            ff::zone::View header,
            asset::RecordData &data,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<ff::zone::View> world;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            native::WorldSourceLayout layout;
            if (!native::world_source_layout(graph, *world, layout, failure)) {
                return false;
            }
            // MP 081600ec 与 SP 07fe009c 单独把相邻的嵌入记录传给原 SH 上传函数。
            const auto table_offset = static_cast<std::uint32_t>(layout.probes->offset);
            const auto &probe_layout = *layout.probes->element;
            const auto &addresses = *probe_layout.child("addresses");
            const auto &sh = *probe_layout.child("sh_rows");
            const auto sh_count_offset = static_cast<std::uint32_t>(sh.count_terms[0].offset);
            const auto sh_slot = static_cast<std::uint32_t>(sh.offset);
            const auto probe_count_slot = static_cast<std::uint32_t>(addresses.count_offset);
            ff::zone::View table;
            ff::ByteSpan fields;
            std::optional<ff::zone::View> probe_rows, sh_rows;
            if (!graph.subview(*world, table_offset, layout.probes->element->wire.size, table, failure) ||
                !graph.bytes(table, fields, failure) || !graph.resolve(table, addresses.offset, probe_rows, failure) ||
                !graph.resolve(table, sh.offset, sh_rows, failure)) {
                return false;
            }
            const auto probe_count =
                ff::zone::decode<std::uint32_t>(fields.subspan(probe_count_slot, addresses.count_width));
            const auto sh_count = ff::zone::decode<std::uint32_t>(fields.subspan(sh_count_offset, 4));
            if ((probe_rows && probe_rows->size != std::uint64_t(probe_count) * addresses.stride) ||
                (sh_rows && sh_rows->size != std::uint64_t(sh_count) * *sh.count_terms[1].literal * sh.stride)) {
                failure = {"invalid_content", "FF25 reflection probe arrays differ from their native declarations"};
                return false;
            }
            data.fields.push_back(
                {table_offset + probe_count_slot, 4, "world_reflection_probe_count", std::to_string(probe_count)});
            data.fields.push_back(
                {table_offset + sh_count_offset, 4, "world_reflection_probe_sh_count", std::to_string(sh_count)});
            // MP 0815f677 / SP 07fdf637 测试四个状态位；每个启用状态各上传 probe_count*4 条 36 B。
            if (layout.expanded) {
                const auto state_slot = static_cast<std::uint32_t>(probe_layout.wire.at("sh_states"));
                const auto state_flags = static_cast<unsigned>(fields[state_slot]);
                data.fields.push_back({table_offset + state_slot,
                    1,
                    "world_reflection_probe_sh_state_word",
                    std::format("0x{:02x}", state_flags)});
                const auto state_count = std::popcount(state_flags & probe_layout.constants.at("sh_state_mask"));
                if (sh_rows && sh_count != std::uint64_t(probe_count) * state_count) {
                    failure = {"invalid_content", "FF25 reflection probe SH count differs from enabled state ranges"};
                    return false;
                }
            }
            data.fields.push_back({table_offset + sh_slot,
                8,
                "world_reflection_probe_sh_rows",
                std::format("token=0x{:016x}, bytes={}",
                    ff::zone::decode<std::uint64_t>(fields.subspan(sh_slot, sizeof(std::uint64_t))),
                    sh_rows ? sh_rows->size : 0)});
            if (layout.expanded) {
                // MP 08631b80 / SP 084b0eb0 用 28 B 行的首个索引定位 52 B 探针。
                const auto &instance_field = *probe_layout.child("instances");
                const auto instance_stride = instance_field.stride;
                const auto instance_slot = static_cast<std::uint32_t>(instance_field.offset);
                const auto instance_count_slot = static_cast<std::uint32_t>(instance_field.count_offset);
                const auto probe_index = instance_field.element->wire.at("probe_index");
                const auto instance_count =
                    ff::zone::decode<std::uint32_t>(fields.subspan(instance_count_slot, instance_field.count_width));
                data.fields.push_back({table_offset + instance_count_slot,
                    4,
                    "world_reflection_probe_instance_count",
                    std::to_string(instance_count)});
                std::optional<ff::zone::View> instances;
                if (!graph.resolve(table, instance_slot, instances, failure)) {
                    return false;
                }
                if (instance_count && (!instances || !probe_rows)) {
                    failure = {"missing_dependency", "FF25 reflection probe instance or probe rows are unbound"};
                    return false;
                }
                if (instances) {
                    ff::ByteSpan rows;
                    if (!graph.bytes(*instances, rows, failure)) {
                        return false;
                    }
                    if (rows.size() != std::uint64_t(instance_count) * instance_stride) {
                        failure = {
                            "invalid_content", "FF25 reflection probe instances differ from their declared count"};
                        return false;
                    }
                    for (std::size_t offset = 0; offset < rows.size(); offset += instance_stride) {
                        if (ff::zone::decode<std::uint32_t>(
                                rows.subspan(offset + probe_index, sizeof(std::uint32_t))) >= probe_count) {
                            failure = {
                                "invalid_content", "FF25 reflection probe instance points outside the probe table"};
                            return false;
                        }
                    }
                }
                data.fields.push_back({table_offset + instance_slot,
                    8,
                    "world_reflection_probe_instance_rows",
                    std::format("token=0x{:016x}, bytes={}",
                        ff::zone::decode<std::uint64_t>(fields.subspan(instance_slot, sizeof(std::uint64_t))),
                        instances ? instances->size : 0)});
                std::vector<native::WorldProbeOctahedronAddress> octahedra;
                if (!native::read_world_probe_octahedron_addresses(
                        graph, table, probe_layout, octahedra, failure, stop)) {
                    return false;
                }
                struct OctahedronPartition {
                    std::size_t probes = 0, relighting_coefficients = 0;
                    std::uint16_t highest_image = 0;
                };
                std::map<std::uint16_t, OctahedronPartition> octahedron_partitions;
                for (const auto &address : octahedra) {
                    auto &partition = octahedron_partitions[address.partition];
                    ++partition.probes;
                    partition.relighting_coefficients += address.relighting_coefficients;
                    partition.highest_image = (std::max)(partition.highest_image, address.image);
                }
                for (const auto &[slot, partition] : octahedron_partitions) {
                    const auto location = slot == native::WorldProbeOctahedronAddress::world_images
                        ? std::string("world_images")
                        : std::format("partition={}", slot);
                    data.fields.push_back({table_offset + static_cast<std::uint32_t>(addresses.offset),
                        8,
                        "world_reflection_probe_octahedron_addresses",
                        std::format("{}, probes={}, highest_image={}, relighting_coefficients={}",
                            location,
                            partition.probes,
                            partition.highest_image,
                            partition.relighting_coefficients)});
                }
                if (octahedron_partitions.contains(native::WorldProbeOctahedronAddress::world_images)) {
                    native::WorldProbeOctahedronTable bank;
                    if (!native::read_world_probe_image_table(graph, table, probe_layout, bank, failure)) {
                        return false;
                    }
                    data.fields.push_back(
                        {table_offset + static_cast<std::uint32_t>(probe_layout.wire.at("images_per_state")),
                            4,
                            "world_reflection_probe_images_per_state",
                            std::to_string(bank.images_per_state)});
                    data.fields.push_back({table_offset + static_cast<std::uint32_t>(bank.image_rows->count_offset),
                        4,
                        "world_reflection_probe_image_pointer_count",
                        std::to_string(bank.row_count)});
                    if (bank.rows) {
                        const auto default_rows = std::min(bank.images_per_state, bank.row_count);
                        for (std::uint32_t index = 0; index < default_rows; ++index) {
                            if (stop.stop_requested()) {
                                failure = diagnostics::cancellation_failure();
                                return false;
                            }
                            std::optional<ff::zone::View> image;
                            diagnostics::Failure image_failure;
                            ff::ByteSpan header;
                            const auto &image_slot = *bank.image_rows->element->child("image");
                            const auto row_offset = std::size_t(index) * bank.image_rows->stride + image_slot.offset;
                            if (!graph.asset_field(*bank.rows, row_offset, image_slot.kind, image, image_failure) ||
                                (image && !graph.bytes(*image, header, image_failure))) {
                                if (!asset::isolatable_content_error(image_failure.code)) {
                                    failure = std::move(image_failure);
                                    return false;
                                }
                                continue;
                            }
                            if (!image) {
                                continue;
                            }
                            const auto *profile = graph.model_layouts(*image, failure);
                            if (!profile) {
                                return false;
                            }
                            if (!profile->image_failure.code.empty()) {
                                failure = profile->image_failure;
                                return false;
                            }
                            const auto &image_layout = profile->image.coordinates;
                            if (header.size() != image_layout.root_size) {
                                continue;
                            }
                            data.fields.push_back({table_offset,
                                8,
                                "world_reflection_probe_image_layout",
                                std::format(
                                    "index={}, key={:016x}, flags=0x{:08x}, bytes={}, format=0x{:02x}, streams={}",
                                    index,
                                    ff::zone::decode<std::uint64_t>(header.subspan(image_layout.asset_key, 8)) &
                                        ff::zone::name_mask,
                                    ff::zone::decode<std::uint32_t>(header.subspan(image_layout.flags, 4)),
                                    ff::zone::decode<std::uint32_t>(header.subspan(image_layout.resident_bytes, 4)),
                                    header[image_layout.internal_format],
                                    header[image_layout.stream_count] & image_layout.stream_count_mask)});
                        }
                    }
                }
                return world_reflection_probe_routes(graph, table, probe_layout, table_offset, data, failure, stop);
            }
            return true;
        }

        /** @brief 保留现版 MP 原天气主曲线的选择、作者状态和原缓存的两个曲线通道。 */
        bool weather_primary_precipitation(const ff::PackageGraph &graph,
            ff::zone::View state,
            ff::ByteSpan fields,
            std::uint32_t row,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            std::optional<native::WorldPrimaryPrecipitation> source;
            diagnostics::Failure source_failure;
            if (!native::read_world_primary_precipitation(graph, state, fields, source, source_failure)) {
                if (!asset::isolatable_content_error(source_failure.code) &&
                    !source_failure.code.starts_with("dependency_index_")) {
                    failure = std::move(source_failure);
                    return false;
                }
                data.diagnostics.push_back({source_failure.code,
                    localization::Text(std::format("FF25 weather row {} primary precipitation: ", row)) +
                        source_failure.message});
                return true;
            }
            if (!source) {
                data.fields.push_back({0x60, 2, "world_weather_primary_precipitation",
                    std::format("world_row={}, primary_index=0x400, source=absent", row)});
                return true;
            }
            data.fields.push_back({0x60,
                2,
                "world_weather_primary_precipitation",
                std::format("world_row={}, primary_index={}, bound_key=0x{:016x}, author_enabled={}, mode={}, "
                            "selection_mask=0x{:08x}, native_query_scale={}, value_transform={}, "
                            "channel0_knots={}, channel1_knots={}",
                    row,
                    source->index,
                    source->native_key,
                    source->author_enabled,
                    source->mode,
                    source->selection_mask,
                    source->query_scale,
                    source->value_transform,
                    source->channels[0].size(),
                    source->channels[1].size())});
            for (std::size_t channel = 0; channel < source->channels.size(); ++channel) {
                constexpr std::array interpolation_names{"linear", "step", "cubic", "cubic_segment"};
                const auto &knots = source->channels[channel];
                for (std::size_t index = 0; index < knots.size(); ++index) {
                    const auto &knot = knots[index];
                    auto value = std::format("world_row={}, channel={}, phase={}, value={}, interpolation={}",
                        row,
                        channel,
                        knot.phase,
                        knot.value,
                        interpolation_names[static_cast<std::size_t>(knot.interpolation)]);
                    if (knot.interpolation == asset::SceneWeatherRainInterpolation::cubic_segment) {
                        const auto &next = knots[index + 1];
                        const auto midpoint = (knot.phase + next.phase) * 0.5f;
                        value += std::format(", cubic_coefficients=[{},{},{}], inverse_phase_span={}, "
                                             "midpoint_phase={}, midpoint_sample={}",
                            knot.polynomial[0],
                            knot.polynomial[1],
                            knot.polynomial[2],
                            knot.polynomial[3],
                            midpoint,
                            std::clamp(knot.sample_segment(midpoint, next), 0.f, 1.f));
                    }
                    data.fields.push_back({0x48, 16, "world_weather_primary_precipitation_knot", std::move(value)});
                }
            }
            return true;
        }

        /** @brief 报告 WeatherState 在规范化相位上选用的原脚本区间。 */
        bool weather_state_interval_declarations(const ff::PackageGraph &graph,
            ff::zone::View weather_state,
            ff::ByteSpan fields,
            std::uint32_t world_row,
            asset::RecordData &data,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto *layout = native::world_weather_state_layout(graph, weather_state, failure);
            if (!layout) {
                return false;
            }
            const auto &prefix = *layout->child("prefix");
            const auto &script_rows = *prefix.element->child("script_rows");
            const auto &intervals = *script_rows.element;
            const auto count_slot = static_cast<std::uint32_t>(prefix.offset + script_rows.count_offset);
            const auto interval_bytes = static_cast<std::uint32_t>(intervals.wire.size);
            const auto count = ff::zone::decode<std::uint32_t>(fields.subspan(count_slot, 4));
            data.fields.push_back({count_slot,
                4,
                "world_weather_state_phase_interval_count",
                std::format("world_row={}, intervals={}", world_row, count)});
            if (count == 0) {
                return true;
            }
            std::optional<ff::zone::View> table;
            if (!graph.resolve(weather_state, prefix.offset + script_rows.offset, table, failure)) {
                return false;
            }
            if (!table || table->size != std::uint64_t(count) * interval_bytes || table->size > UINT32_MAX) {
                failure = {"invalid_content", "FF25 weather phase intervals do not match their declared count"};
                return false;
            }
            ff::ByteSpan rows;
            if (!graph.bytes(*table, rows, failure)) {
                return false;
            }
            // MP 0b555909–0b555973 与 SP 0b3d0fd9–0b3d1043 按 start <= phase < end 匹配原脚本槽。
            for (std::uint32_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto offset = index * interval_bytes;
                const auto row = rows.subspan(offset, interval_bytes);
                data.fields.push_back({offset,
                    interval_bytes,
                    "world_weather_state_phase_interval",
                    std::format("world_row={}, interval={}, script_token=0x{:08x}, start={}, end={}",
                        world_row,
                        index,
                        ff::zone::decode<std::uint32_t>(row.subspan(intervals.wire.at("script"), 4)),
                        ff::zone::decode<float>(row.subspan(intervals.wire.at("start_phase"), 4)),
                        ff::zone::decode<float>(row.subspan(intervals.wire.at("end_phase"), 4)))});
            }
            return true;
        }

        /** @brief 报告已绑定 WeatherState 的次级选择表和原时间门槛，保留未解释字段位模式。 */
        bool weather_state_secondary_declarations(const ff::PackageGraph &graph,
            ff::zone::View weather_state,
            ff::ByteSpan fields,
            std::uint32_t world_row,
            asset::RecordData &data,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto *layout = native::world_weather_state_layout(graph, weather_state, failure);
            if (!layout) {
                return false;
            }
            const auto &secondary = *layout->child("tail_rows");
            const auto &row_layout = *secondary.element;
            const auto &parameters_layout = *row_layout.child("parameters");
            const auto &parameter = *parameters_layout.element;
            const auto secondary_bytes = static_cast<std::uint32_t>(row_layout.wire.size);
            const auto parameter_bytes = static_cast<std::uint32_t>(parameter.wire.size);
            // MP 01f8616d–01f861d5 / SP 01f5b1cd–01f5b235 加载各自布局的原选择表。
            const auto count_slot = static_cast<std::uint32_t>(secondary.count_offset);
            const auto count = ff::zone::decode<std::uint32_t>(fields.subspan(count_slot, 4));
            data.fields.push_back({count_slot,
                4,
                "world_weather_state_secondary_count",
                std::format("world_row={}, rows={}", world_row, count)});
            if (count == 0) {
                return true;
            }
            std::optional<ff::zone::View> table;
            if (!graph.resolve(weather_state, secondary.offset, table, failure)) {
                return false;
            }
            if (!table || table->size != std::uint64_t(count) * secondary_bytes || table->size > UINT32_MAX) {
                failure = {"invalid_content", "FF25 weather secondary table does not match its declared count"};
                return false;
            }
            ff::ByteSpan rows;
            if (!graph.bytes(*table, rows, failure)) {
                return false;
            }
            for (std::uint32_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto offset = index * secondary_bytes;
                const auto row = rows.subspan(offset, secondary_bytes);
                const auto key = ff::zone::decode<std::uint64_t>(row.subspan(row_layout.wire.at("key"), 8));
                const auto parameter_count =
                    ff::zone::decode<std::uint8_t>(row.subspan(parameters_layout.count_offset, 1));
                data.fields.push_back({offset,
                    secondary_bytes,
                    "world_weather_state_secondary_row",
                    std::format("world_row={}, secondary_row={}, key=0x{:016x}, parameters={}",
                        world_row,
                        index,
                        key,
                        parameter_count)});
                if (parameter_count == 0) {
                    continue;
                }
                std::optional<ff::zone::View> parameters;
                if (!graph.resolve(*table, offset + parameters_layout.offset, parameters, failure)) {
                    return false;
                }
                if (!parameters || parameters->size != std::uint32_t(parameter_count) * parameter_bytes) {
                    failure = {
                        "invalid_content", "FF25 weather secondary parameter list does not match its declared count"};
                    return false;
                }
                ff::ByteSpan entries;
                if (!graph.bytes(*parameters, entries, failure)) {
                    return false;
                }
                // MP 0b555c40 / SP 0b3d1310 按 64 位原键查找；计时器以 +8 的相位乘原时长。
                for (std::uint32_t lane = 0; lane < parameter_count; ++lane) {
                    const auto entry_offset = lane * parameter_bytes;
                    const auto entry = entries.subspan(entry_offset, parameter_bytes);
                    const auto parameter_key =
                        ff::zone::decode<std::uint64_t>(entry.subspan(parameter.wire.at("key"), 8));
                    const auto phase_bits_slot = parameter.wire.at("phase_bits");
                    const auto bits = ff::zone::decode<std::uint64_t>(entry.subspan(phase_bits_slot, 8));
                    data.fields.push_back({entry_offset,
                        parameter_bytes,
                        "world_weather_state_secondary_parameter",
                        std::format(
                            "world_row={}, secondary_row={}, parameter={}, key=0x{:016x}, raw=0x{:016x}, phase={}",
                            world_row,
                            index,
                            lane,
                            parameter_key,
                            bits,
                            ff::zone::decode<float>(entry.subspan(phase_bits_slot, 4)))});
                }
            }
            return true;
        }

        /** @brief 报告空间帧槽的来源、作者开关及所选图组的原引用。 */
        void weather_state_spatial_layers(std::uint32_t world_row,
            std::uint32_t state_slot,
            std::uint32_t layer,
            std::string_view source_state,
            const native::FeatureRecord *layout,
            ff::ByteSpan fields,
            asset::RecordData &data) {
            for (const auto &route : native::world_weather_spatial_routes) {
                if (route.source_slot != layer) {
                    continue;
                }
                auto value = std::format("world_row={}, frame_slot={}, layer={}, group={}, source={}",
                    world_row,
                    route.frame_slot,
                    route.source_slot,
                    route.group,
                    source_state);
                if (layout && layout->constants.at("surface_supported")) {
                    if (native::world_weather_layer_enabled(*layout, fields, route)) {
                        const auto group = native::world_weather_layer_group(*layout, route.group);
                        const auto image_slot = native::world_weather_layer_image_slot(*layout, fields, group);
                        const auto &image_record = *layout->child(image_slot == group ? "groups" : "common")->element;
                        const auto token = [&](std::size_t index) {
                            const auto slot = image_record.child(native::world_weather_image_fields[index])->offset;
                            return ff::zone::decode<std::uint64_t>(fields.subspan(image_slot + slot, 8));
                        };
                        value += std::format(", author=enabled, image_set={}, colour_reflectance=0x{:016x}, "
                                             "normal_surface=0x{:016x}, coverage=0x{:016x}, emission=0x{:016x}",
                            image_slot == group ? "override" : "common",
                            token(0),
                            token(1),
                            token(2),
                            token(3));
                    } else {
                        value += ", author=disabled";
                    }
                } else if (!fields.empty()) {
                    value += ", author=unsupported_layout";
                } else {
                    value += ", author=unknown";
                }
                data.fields.push_back({state_slot, 8, "world_weather_spatial_layer", std::move(value)});
            }
        }

        /** @brief 报告原表面天气生产者读取的六个 WeatherLayer 槽及实际来源。 */
        bool weather_state_surface_layers(const ff::PackageGraph &graph,
            ff::zone::View weather_state,
            ff::ByteSpan fields,
            std::uint32_t world_row,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            // MP 08a2b81e 与 SP 0889c757 从对应的 WeatherState 布局选择 WeatherLayer。
            const auto *layout = native::world_weather_state_layout(graph, weather_state, failure);
            if (!layout) {
                return false;
            }
            std::uint32_t layer = 0;
            for (const auto &field : layout->fields) {
                if (field.action != native::FeatureAction::asset || field.kind != 372) {
                    continue;
                }
                const auto offset = static_cast<std::uint32_t>(field.offset);
                const auto token = ff::zone::decode<std::uint64_t>(fields.subspan(offset, 8));
                std::string state = token ? "declared" : "absent";
                std::optional<ff::zone::View> source;
                ff::ByteSpan source_fields;
                const native::FeatureRecord *source_layout = nullptr;
                diagnostics::Failure source_failure;
                if (!graph.asset_field(weather_state, offset, field.kind, source, source_failure)) {
                    if (!asset::isolatable_content_error(source_failure.code) &&
                        !source_failure.code.starts_with("dependency_index_")) {
                        failure = std::move(source_failure);
                        return false;
                    }
                    state = "unresolved";
                    data.diagnostics.push_back({source_failure.code,
                        localization::Text(std::format("World weather row {} layer {}: ", world_row, layer)) +
                            source_failure.message});
                } else if (source) {
                    if (!graph.bytes(*source, source_fields, failure)) {
                        return false;
                    }
                    source_layout = native::world_weather_layer_layout(graph, *source, failure);
                    if (!source_layout && !failure.code.empty()) {
                        return false;
                    }
                    state = source_fields.size() < 8
                        ? "unsupported_layout"
                        : std::format("bound_key=0x{:016x}", ff::zone::decode<std::uint64_t>(source_fields.first(8)));
                }
                data.fields.push_back({offset,
                    8,
                    "world_weather_state_surface_layer",
                    std::format("world_row={}, layer={}, token=0x{:016x}, {}", world_row, layer, token, state)});
                weather_state_spatial_layers(world_row, offset, layer, state, source_layout, source_fields, data);
                ++layer;
            }
            return true;
        }

        /** @brief 报告已绑定天气体边界或当前布局的原帧启用量与图像索引。
         * @note offset 指向并行数组引用槽。体索引及内部字段偏移在记录值内。
         */
        void describe_world_weather_volume_records(ff::ByteSpan bytes,
            std::uint32_t row,
            std::uint32_t offset,
            const native::FeatureRecord &layout,
            bool is_bounds,
            asset::RecordData &data) {
            const auto stride = layout.wire.size;
            for (std::size_t at = 0; at < bytes.size(); at += stride) {
                const auto volume = bytes.subspan(at, stride);
                if (is_bounds) {
                    const auto bounds = native::world_weather_volume_bounds(layout, volume);
                    const auto vector = [](const asset::Vec3 &v) {
                        return std::format("[{},{},{}]", v[0], v[1], v[2]);
                    };
                    data.fields.push_back({offset,
                        8,
                        "world_weather_volume_bounds",
                        std::format("world_row={}, volume={}, center={}, axes=[{},{},{}], extents={}",
                            row,
                            at / stride,
                            vector(bounds.center),
                            vector(bounds.axes[0]),
                            vector(bounds.axes[1]),
                            vector(bounds.axes[2]),
                            vector(bounds.extents))});
                } else {
                    const auto descriptor = native::world_weather_volume_descriptor(layout, volume);
                    data.fields.push_back({offset,
                        8,
                        "world_weather_volume_descriptor",
                        std::format("world_row={}, volume={}, float_04={}, float_0c={}, float_10={}, "
                                    "amount_slots_21_25={}, amount_slots_18_20={}, image_index_2c={}, image_index_30={}, "
                                    "edge_reciprocal_width={}, priority={}, header_word={:#010x}, channel_mask={:#010x}, "
                                    "source_word_34={:#010x}, first_projection_extent=[{},{}], "
                                    "first_projection_scale=[{},{}], first_projection_offset=[{},{}], "
                                    "first_projection_border=[{},{},{}]",
                            row,
                            at / stride,
                            descriptor.auxiliary_amounts[0],
                            descriptor.auxiliary_amounts[1],
                            descriptor.auxiliary_amounts[2],
                            descriptor.classified_layer_amount,
                            descriptor.lower_layer_amount,
                            descriptor.image_indices[0],
                            descriptor.image_indices[1],
                            descriptor.edge_reciprocal_width,
                            descriptor.header_word >> 24,
                            descriptor.header_word,
                            descriptor.channel_mask,
                            descriptor.source_word_34,
                            descriptor.first_projection_extent[0],
                            descriptor.first_projection_extent[1],
                            descriptor.first_projection_scale[0],
                            descriptor.first_projection_scale[1],
                            descriptor.first_projection_offset[0],
                            descriptor.first_projection_offset[1],
                            descriptor.first_projection_border[0],
                            descriptor.first_projection_border[1],
                            descriptor.first_projection_border[2])});
                }
            }
        }

        /** @brief 报告 176 B 描述符中投影索引对应的原图。运行时门控和回退由帧组装器选择。 */
        bool describe_world_weather_projection_images(const ff::PackageGraph &graph,
            const native::FeatureRecord &layout,
            ff::zone::View rows,
            ff::ByteSpan row_bytes,
            std::uint32_t row,
            std::uint32_t index,
            ff::ByteSpan descriptors,
            native::WorldWeatherProjectionGroup group,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            const bool first = group == native::WorldWeatherProjectionGroup::first;
            const auto label = first ? "first" : "second";
            const auto &descriptor = *layout.child("rows_28")->element;
            const auto descriptor_stride = descriptor.wire.size;
            native::WorldWeatherProjectionTable table;
            diagnostics::Failure table_failure;
            if (!native::read_world_weather_projection_table(
                    graph, layout, rows, row, row_bytes, group, table, table_failure)) {
                if (!asset::isolatable_content_error(table_failure.code) &&
                    !table_failure.code.starts_with("dependency_index_")) {
                    failure = std::move(table_failure);
                    return false;
                }
                data.diagnostics.push_back({table_failure.code,
                    localization::Text(std::format("World weather row {} {} projection table: ", index, label)) +
                        table_failure.message});
                return true;
            }
            const auto slot = static_cast<std::uint32_t>(table.slot);
            for (std::size_t at = 0; at < descriptors.size(); at += descriptor_stride) {
                const auto volume =
                    native::world_weather_volume_descriptor(descriptor, descriptors.subspan(at, descriptor_stride));
                const auto image_index = volume.image_indices[first ? 0 : 1];
                std::string binding = "absent";
                std::optional<ff::zone::View> image;
                diagnostics::Failure image_failure;
                if (!native::read_world_weather_projection_image(graph, table, image_index, image, image_failure)) {
                    if (!asset::isolatable_content_error(image_failure.code) &&
                        !image_failure.code.starts_with("dependency_index_")) {
                        failure = std::move(image_failure);
                        return false;
                    }
                    binding = image_index >= table.count ? "index_out_of_range" : "unresolved_image";
                    data.diagnostics.push_back({image_failure.code,
                        localization::Text(std::format("World weather row {} volume {} {} projection: ",
                            index, at / descriptor_stride, label)) + image_failure.message});
                } else if (image) {
                    ff::ByteSpan header;
                    if (!graph.bytes(*image, header, failure)) {
                        return false;
                    }
                    binding = header.size() < 8 ? "unsupported_layout" :
                        std::format("bound_key=0x{:016x}", ff::zone::decode<std::uint64_t>(header.first(8)));
                } else if (image_index != table.absent_index) {
                    binding = "empty_source_slot";
                }
                data.fields.push_back({row + slot, 8,
                    first ? "world_weather_volume_first_projection" : "world_weather_volume_second_projection",
                    std::format("world_row={}, volume={}, index={}, count={}, binding={}",
                        index, at / descriptor_stride, image_index, table.count, binding)});
                if (!first && image_index != table.absent_index) {
                    data.fields.push_back({row + slot,
                        8,
                        "world_weather_volume_second_projection_transform",
                        std::format(
                            "world_row={}, volume={}, extent=[{},{}], scale=[{},{}], offset=[{},{}], border=[{},{},{},{}]",
                            index,
                            at / descriptor_stride,
                            volume.second_projection_extent[0],
                            volume.second_projection_extent[1],
                            volume.second_projection_scale[0],
                            volume.second_projection_scale[1],
                            volume.second_projection_offset[0],
                            volume.second_projection_offset[1],
                            volume.second_projection_border[0],
                            volume.second_projection_border[1],
                            volume.second_projection_border[2],
                            volume.second_projection_border[3])});
                }
            }
            return true;
        }

        /** @brief 记录紧凑 MP 二维页第三投影的原累计组、区域索引及有依据的白图回退。 */
        bool describe_world_weather_rain_groups(const ff::PackageGraph &graph,
            const native::FeatureRecord &layout,
            ff::zone::View rows,
            ff::ByteSpan row_bytes,
            std::uint32_t row,
            std::uint32_t index,
            ff::ByteSpan descriptors,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            const auto &groups_field = *layout.child("rows_88");
            const auto &indices_field = *layout.child("rows_80");
            const auto &descriptor = *layout.child("rows_28")->element;
            const auto &group_layout = *groups_field.element;
            const auto &group_image = *group_layout.child("image");
            const auto &group_weather = *layout.child("weather_volume");
            const auto group_stride = groups_field.stride;
            const auto descriptor_stride = descriptor.wire.size;
            const auto group_count =
                ff::zone::decode<std::uint16_t>(row_bytes.subspan(groups_field.count_offset, groups_field.count_width));
            data.fields.push_back({static_cast<std::uint32_t>(row + groups_field.count_offset),
                static_cast<std::uint32_t>(groups_field.count_width),
                "world_weather_rain_group_count",
                std::format("world_row={}, count={}", index, group_count)});
            if (!group_count) {
                return true;
            }
            const auto report = [&](diagnostics::Failure &source_failure, const std::string &context) {
                if (!asset::isolatable_content_error(source_failure.code) &&
                    !source_failure.code.starts_with("dependency_index_")) {
                    failure = std::move(source_failure);
                    return false;
                }
                data.diagnostics.push_back({source_failure.code, localization::Text(context) + source_failure.message});
                return true;
            };
            std::optional<ff::zone::View> groups, indices;
            diagnostics::Failure table_failure;
            if (!graph.resolve(rows, row + groups_field.offset, groups, table_failure) ||
                !graph.resolve(rows, row + indices_field.offset, indices, table_failure)) {
                return report(table_failure, std::format("World weather row {} rain groups: ", index));
            }
            const auto volume_count = descriptors.size() / descriptor_stride;
            if (!groups || groups->size != std::size_t(group_count) * group_stride || !indices ||
                indices->size != volume_count * indices_field.stride) {
                data.diagnostics.push_back({"invalid_content",
                    std::format("World weather row {} rain group tables differ from their declared extents", index)});
                return true;
            }
            const auto asset_key = [](ff::ByteSpan fields) {
                return std::format("0x{:016x}", ff::zone::decode<std::uint64_t>(fields.first(8)));
            };
            for (std::uint16_t group = 0; group < group_count; ++group) {
                const auto offset = std::size_t(group) * group_stride;
                std::optional<ff::zone::View> weather, image;
                std::string weather_key = "absent", mode = "unknown", image_binding = "white_fallback";
                diagnostics::Failure source_failure;
                if (!graph.asset_field(*groups,
                        offset + group_layout.wire.at("weather"),
                        group_weather.kind,
                        weather,
                        source_failure)) {
                    weather_key = "unresolved";
                    if (!report(source_failure, std::format("World weather row {} rain group {} Weather: ", index, group))) {
                        return false;
                    }
                } else if (weather) {
                    ff::ByteSpan fields;
                    if (!graph.bytes(*weather, fields, failure)) {
                        return false;
                    }
                    const auto *profile = graph.model_layouts(*weather, failure);
                    if (!profile) {
                        return false;
                    }
                    const auto *weather_layout = profile->features.root_for_extent(group_weather.kind, fields.size());
                    if (weather_layout && !weather_layout->constants.at("legacy_surface")) {
                        weather_key = asset_key(fields);
                        mode = std::to_string(fields[weather_layout->wire.at("mode")]);
                    } else {
                        weather_key = "unsupported_layout";
                    }
                }
                // 原加载器 01cedb5d–01cedb66 读取累计组 +0x18 的 Image，087a7eb0–087a7eea 选择原白图。
                if (!graph.asset_field(*groups, offset + group_image.offset, group_image.kind, image, source_failure)) {
                    image_binding = "unresolved_image";
                    if (!report(source_failure, std::format("World weather row {} rain group {} Image: ", index, group))) {
                        return false;
                    }
                } else if (image) {
                    ff::ByteSpan fields;
                    if (!graph.bytes(*image, fields, failure)) {
                        return false;
                    }
                    image_binding = fields.size() < 8 ? "unsupported_layout" : "bound_key=" + asset_key(fields);
                }
                data.fields.push_back({static_cast<std::uint32_t>(row + groups_field.offset),
                    8,
                    "world_weather_rain_group",
                    std::format("world_row={}, group={}, weather_key={}, mode={}, image_binding={}",
                        index,
                        group,
                        weather_key,
                        mode,
                        image_binding)});
            }
            ff::ByteSpan index_bytes;
            if (!graph.bytes(*indices, index_bytes, failure)) {
                return false;
            }
            for (std::size_t volume = 0; volume < volume_count; ++volume) {
                const auto group =
                    ff::zone::decode<std::uint16_t>(index_bytes.subspan(volume * indices_field.stride, 2));
                const auto fields = descriptors.subspan(volume * descriptor_stride, descriptor_stride);
                const auto input = native::world_weather_volume_descriptor(descriptor, fields);
                const auto selection = group == layout.constants.at("absent_rain_group") ? "white_fallback"
                    : group < group_count                                                ? "group"
                                                                                         : "index_out_of_range";
                // CS8F06 %195–%233 使用描述符 +0x88/+0x90/+0x98/+0xa0 的原第三投影参数。
                data.fields.push_back({static_cast<std::uint32_t>(row + indices_field.offset),
                    8,
                    "world_weather_volume_rain_projection",
                    std::format("world_row={}, volume={}, group={}, selection={}, extent=[{},{}], "
                                "scale=[{},{}], offset=[{},{}], border_r={}",
                        index,
                        volume,
                        group,
                        selection,
                        input.rain_projection_extent[0],
                        input.rain_projection_extent[1],
                        input.rain_projection_scale[0],
                        input.rain_projection_scale[1],
                        input.rain_projection_offset[0],
                        input.rain_projection_offset[1],
                        input.rain_projection_border)});
            }
            return true;
        }

        /** @brief 核验 World 天气体计数及由原加载器按此计数读取的并行数组。 */
        bool world_weather_volume_arrays(const ff::PackageGraph &graph,
            const native::FeatureRecord &layout,
            ff::zone::View rows,
            ff::ByteSpan bytes,
            std::uint32_t index,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            const auto row_bytes = layout.wire.size;
            const auto row = static_cast<std::uint32_t>(index * row_bytes);
            // MP 08a331e7、SP 0889f270 和 088a05ee 均读取活动天气行的该计数。
            // body_1e402c0 为七个并行数组使用同一原始计数。
            const auto &descriptor = *layout.child("rows_28");
            const auto count = native::world_weather_volume_count(layout, bytes.subspan(row, row_bytes));
            data.fields.push_back({static_cast<std::uint32_t>(row + descriptor.count_offset),
                static_cast<std::uint32_t>(descriptor.count_width),
                "world_weather_volume_count",
                std::format("world_row={}, count={}", index, count)});
            for (const auto name : {"rows_28", "rows_30", "rows_38", "rows_40", "rows_48", "rows_50", "rows_80"}) {
                const auto &field = *layout.child(name);
                const auto slot = static_cast<std::uint32_t>(field.offset);
                const auto offset = row + slot;
                const auto token = ff::zone::decode<std::uint64_t>(bytes.subspan(offset, 8));
                std::string_view binding = token ? "unresolved" : "absent";
                std::optional<ff::zone::View> source;
                diagnostics::Failure source_failure;
                if (token && !graph.resolve(rows, offset, source, source_failure)) {
                    if (!asset::isolatable_content_error(source_failure.code) &&
                        !source_failure.code.starts_with("dependency_index_")) {
                        failure = std::move(source_failure);
                        return false;
                    }
                    data.diagnostics.push_back({source_failure.code,
                        localization::Text(std::format("World weather row {} volume slot {:#x}: ", index, slot)) +
                            source_failure.message});
                }
                const auto length = source ? source->size : std::size_t{};
                const auto actual_stride = source && count && length % count == 0 ? length / count : 0;
                if (source) {
                    const bool extent_matches = count != 0 && actual_stride == field.stride;
                    binding = extent_matches ? "bound" : "invalid_extent";
                }
                data.fields.push_back({offset,
                    8,
                    "world_weather_volume_array",
                    std::format("world_row={}, slot={:#x}, token=0x{:016x}, binding={}, bytes={}, stride={}",
                        index,
                        slot,
                        token,
                        binding,
                        length,
                        actual_stride)});
                const bool is_bounds = std::string_view(name) == "rows_30";
                const bool is_descriptor = &field == &descriptor;
                if (binding == "bound" && field.element && (is_bounds || is_descriptor)) {
                    ff::ByteSpan records;
                    if (!graph.bytes(*source, records, failure)) {
                        return false;
                    }
                    describe_world_weather_volume_records(records, index, offset, *field.element, is_bounds, data);
                    if (is_descriptor &&
                        (!describe_world_weather_projection_images(graph,
                             layout,
                             rows,
                             bytes.subspan(row, row_bytes),
                             row,
                             index,
                             records,
                             native::WorldWeatherProjectionGroup::first,
                             data,
                             failure) ||
                            !describe_world_weather_projection_images(graph,
                                layout,
                                rows,
                                bytes.subspan(row, row_bytes),
                                row,
                                index,
                                records,
                                native::WorldWeatherProjectionGroup::second,
                                data,
                                failure) ||
                            (layout.constants.at("nearest_puddle_page") &&
                                !describe_world_weather_rain_groups(graph,
                                    layout,
                                    rows,
                                    bytes.subspan(row, row_bytes),
                                    row,
                                    index,
                                    records,
                                    data,
                                    failure)))) {
                        return false;
                    }
                }
            }
            return true;
        }

        /** @brief 报告 World 天气深度的原选择字和 96 B 投影视区。 */
        bool world_weather_depth_declarations(const ff::PackageGraph &graph,
            ff::zone::View world,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            ff::ByteSpan fields;
            if (!graph.bytes(world, fields, failure)) {
                return false;
            }
            const auto *layout = native::world_body_layout(graph, world, failure);
            if (!layout) {
                return false;
            }
            const auto &table = *layout->child("image_rows");
            const auto table_slot = table.offset;
            const auto count = ff::zone::decode<std::int32_t>(fields.subspan(table.count_offset, table.count_width));
            data.fields.push_back({static_cast<std::uint32_t>(table.count_offset),
                static_cast<std::uint32_t>(table.count_width),
                "world_weather_depth_region_count",
                std::to_string(count)});
            if (const auto source = native::world_weather_depth_source(*layout, fields)) {
                data.fields.push_back({static_cast<std::uint32_t>(source->selector_slot),
                    1,
                    "world_weather_depth_step_selector",
                    std::to_string(source->selector)});
                data.fields.push_back({static_cast<std::uint32_t>(source->minimum_slot),
                    8,
                    "world_weather_depth_height_range",
                    std::format("minimum_z={}, maximum_z={}", source->minimum_z, source->maximum_z)});
            }
            if (count <= 0) {
                return true;
            }
            std::optional<ff::zone::View> regions;
            if (!graph.resolve(world, table_slot, regions, failure)) {
                return false;
            }
            const auto stride = table.stride;
            const auto &image_slot = *table.element->child("image");
            const auto &wire = table.element->wire;
            if (!regions || regions->size != std::uint64_t(count) * stride) {
                data.diagnostics.push_back({"dependency_unresolved",
                    "FF25 projected weather depth region table is unbound or has invalid extent"});
                return true;
            }
            ff::ByteSpan records;
            if (!graph.bytes(*regions, records, failure)) {
                return false;
            }
            for (std::size_t offset = 0; offset < records.size(); offset += stride) {
                const auto row = records.subspan(offset, stride);
                const auto value = [&](std::size_t at) { return ff::zone::decode<float>(row.subspan(at, 4)); };
                std::optional<ff::zone::View> image;
                diagnostics::Failure image_failure;
                std::string binding = "absent";
                if (!graph.asset_field(*regions, offset + image_slot.offset, image_slot.kind, image, image_failure)) {
                    if (!asset::isolatable_content_error(image_failure.code) &&
                        !image_failure.code.starts_with("dependency_index_")) {
                        failure = std::move(image_failure);
                        return false;
                    }
                    data.diagnostics.push_back({image_failure.code, image_failure.message});
                    binding = "unresolved";
                } else if (image) {
                    ff::ByteSpan image_fields;
                    if (!graph.bytes(*image, image_fields, failure)) {
                        return false;
                    }
                    binding = image_fields.size() >= 8 ? std::format("bound_key={:#018x}",
                        ff::zone::decode<std::uint64_t>(image_fields.first(8))) : "unsupported_layout";
                }
                data.fields.push_back({static_cast<std::uint32_t>(table_slot),
                    8,
                    "world_weather_depth_region",
                    std::format("index={}, center=[{},{},{}], extents=[{},{},{}], depth={}",
                        offset / stride,
                        value(wire.at("center")),
                        value(wire.at("center") + 4),
                        value(wire.at("center") + 8),
                        value(wire.at("half_extent")),
                        value(wire.at("half_extent") + 4),
                        value(wire.at("half_extent") + 8),
                        binding)});
            }
            return true;
        }

        /** @brief 报告 ColMap 原遮挡瓦片位置、候选数和普通预览的首项实绑键。 */
        bool collision_weather_depth_declarations(const ff::PackageGraph &graph,
            ff::zone::View header,
            asset::RecordData &data,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::vector<native::WorldWeatherDepthTileSlot> slots;
            if (!native::read_world_weather_depth_tile_slots(graph, header, slots, failure, stop)) {
                return false;
            }
            const auto *collision = native::collision_map_layout(graph, header, failure);
            if (!collision) {
                return false;
            }
            const auto field_offset = static_cast<std::uint32_t>(collision->child("weather_depth_grid")->offset);
            data.fields.push_back(
                {field_offset, 8, "collision_weather_depth_tile_count", std::to_string(slots.size())});
            for (const auto &slot : slots) {
                std::optional<ff::zone::View> tile;
                std::string binding = "absent";
                diagnostics::Failure tile_failure;
                if (!graph.asset_field(slot.candidates, slot.tile_offset, slot.tile_kind, tile, tile_failure)) {
                    if (!asset::isolatable_content_error(tile_failure.code) &&
                        !tile_failure.code.starts_with("dependency_index_") &&
                        tile_failure.code != "ambiguous_dependency") {
                        failure = std::move(tile_failure);
                        return false;
                    }
                    data.diagnostics.push_back({tile_failure.code, tile_failure.message});
                    binding = "unresolved";
                } else if (tile) {
                    ff::ByteSpan fields;
                    if (!graph.bytes(*tile, fields, failure)) {
                        return false;
                    }
                    const auto *profile = graph.model_layouts(*tile, failure);
                    if (!profile) {
                        return false;
                    }
                    const auto *layout = profile->features.root_for_extent(slot.tile_kind, fields.size());
                    binding = layout
                        ? std::format("bound_key={:#018x}, nodes={}, damageables={}",
                              ff::zone::decode<std::uint64_t>(
                                  fields.subspan(layout->wire.at("registered_asset_key"), 8)),
                              ff::zone::decode<std::uint32_t>(fields.subspan(layout->wire.at("node_count"), 4)),
                              ff::zone::decode<std::uint32_t>(fields.subspan(layout->wire.at("damage_count"), 4)))
                        : "unsupported_layout";
                }
                data.fields.push_back({field_offset,
                    8,
                    "collision_weather_depth_tile",
                    std::format("index={}, candidates={}, first={}", slot.index, slot.candidate_count, binding)});
            }
            return true;
        }

        /** @brief 核对同一原生瓦片变体表的实际行、坐标系数和两张图像。 */
        bool sparse_weather_variants(const ff::PackageGraph &graph,
            ff::zone::View owner,
            std::size_t array_offset,
            std::uint32_t reported_offset,
            std::uint16_t slot,
            std::uint16_t count,
            const native::FeatureRecord &layout,
            bool coordinate_scales,
            asset::RecordData &data,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto variant_extent = layout.wire.size;
            std::optional<ff::zone::View> variants;
            if (!native::read_sparse_weather_variants(
                    graph, owner, array_offset, count, variant_extent, variants, failure)) {
                return false;
            }
            if (!variants) {
                return true;
            }
            ff::ByteSpan bytes;
            if (!graph.bytes(*variants, bytes, failure)) {
                return false;
            }
            for (std::size_t variant = 0; variant < count; ++variant) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto offset = variant * variant_extent;
                if (coordinate_scales) {
                    const auto scale = [&](std::size_t axis) {
                        const auto at = layout.wire.at(native::sparse_weather_scale_fields[axis]);
                        return ff::zone::decode<float>(bytes.subspan(offset + at, 4));
                    };
                    data.fields.push_back({reported_offset,
                        8,
                        "sparse_weather_variant_scales",
                        std::format("slot={}, variant={}, first=[{},{},{}], second=[{},{},{}]",
                            slot,
                            variant,
                            scale(0),
                            scale(1),
                            scale(2),
                            scale(3),
                            scale(4),
                            scale(5))});
                }
                std::size_t image_index = 0;
                for (const auto field : {"index_image", "lookup_image"}) {
                    const auto &image_slot = *layout.child(field);
                    const auto image_offset = offset + image_slot.offset;
                    std::optional<ff::zone::View> image;
                    diagnostics::Failure image_failure;
                    std::string binding = "absent";
                    if (!graph.asset_field(*variants, image_offset, image_slot.kind, image, image_failure)) {
                        if (!asset::isolatable_content_error(image_failure.code) &&
                            !image_failure.code.starts_with("dependency_index_")) {
                            failure = std::move(image_failure);
                            return false;
                        }
                        binding = "unresolved";
                        data.diagnostics.push_back({image_failure.code,
                            localization::Text(std::format(
                                "Sparse weather tile {}, variant {}, image {}: ", slot, variant, image_index)) +
                                image_failure.message});
                    } else if (image) {
                        ff::ByteSpan image_bytes;
                        if (!graph.bytes(*image, image_bytes, failure)) {
                            return false;
                        }
                        binding = image_bytes.size() < 8
                            ? "unsupported_layout"
                            : std::format("bound_key=0x{:016x}", ff::zone::decode<std::uint64_t>(image_bytes.first(8)));
                    }
                    data.fields.push_back({reported_offset,
                        8,
                        "sparse_weather_variant_image",
                        std::format("slot={}, variant={}, image={}, binding={}", slot, variant, image_index, binding)});
                    ++image_index;
                }
            }
            return true;
        }

        /** @brief 核对 World 基准天气瓦片、原变体范围和每个变体的两张图像。 */
        bool world_sparse_weather_declarations(const ff::PackageGraph &graph,
            ff::zone::View world,
            asset::RecordData &data,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            native::WorldWeatherSparseTable table{};
            if (!native::read_world_sparse_weather_table(graph, world, table, failure)) {
                return false;
            }
            const auto table_slot = table.tiles_offset;
            data.fields.push_back(
                {table.grid_offset, 2, "world_sparse_weather_grid_selector", std::to_string(table.grid_selector)});
            data.fields.push_back(
                {table.count_offset, 2, "world_sparse_weather_tile_count", std::to_string(table.count)});
            data.fields.push_back(
                {table.control_offset, 1, "world_sparse_weather_control_byte", std::to_string(table.control_byte)});
            if (!table.tiles) {
                return true;
            }
            ff::ByteSpan tile_bytes;
            if (!graph.bytes(*table.tiles, tile_bytes, failure)) {
                return false;
            }
            const auto &layout = *table.tile_layout;
            const auto &variants = *layout.child("variants");
            for (std::size_t index = 0; index < table.count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto offset = index * layout.wire.size;
                const auto tile = tile_bytes.subspan(offset, layout.wire.size);
                const auto slot = ff::zone::decode<std::uint16_t>(tile.subspan(layout.wire.at("base_tile_slot"), 2));
                const auto count = ff::zone::decode<std::uint16_t>(tile.subspan(variants.count_offset, 2));
                data.fields.push_back({table_slot,
                    8,
                    "world_sparse_weather_tile",
                    std::format("row={}, slot={}, variants={}", index, slot, count)});
                if (!sparse_weather_variants(graph,
                        *table.tiles,
                        offset + variants.offset,
                        table_slot,
                        slot,
                        count,
                        *table.variant_layout,
                        table.has_scales,
                        data,
                        failure,
                        stop)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 报告活动 WeatherTile 槽与原变体。空表保留原零计数。 */
        bool weather_tile_declarations(const ff::PackageGraph &graph,
            ff::zone::View tile,
            asset::RecordData &data,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            native::WeatherTileSource source;
            if (!native::read_weather_tile_source(graph, tile, source, failure)) {
                return false;
            }
            data.fields.push_back({static_cast<std::uint32_t>(source.registry_offset),
                2,
                "weather_tile_registry_slot",
                std::to_string(source.registry_slot)});
            data.fields.push_back({static_cast<std::uint32_t>(source.count_offset),
                2,
                "weather_tile_variant_count",
                std::to_string(source.count)});
            return sparse_weather_variants(graph,
                tile,
                source.variants_offset,
                static_cast<std::uint32_t>(source.variants_offset),
                source.registry_slot,
                source.count,
                *source.variant_layout,
                true,
                data,
                failure,
                stop);
        }

        /// @brief 报告 vtmdata 颜色索引组、空槽、驻留纹理和流键来源。
        bool virtual_texture_map_declarations(const ff::PackageGraph &graph,
            ff::zone::View header,
            asset::RecordData &data,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto *layouts = graph.model_layouts(header, failure);
            if (!layouts) {
                return false;
            }
            if (!layouts->feature_failure.code.empty()) {
                failure = layouts->feature_failure;
                return false;
            }
            const auto &layout = *layouts->features.roots.at(119).fallback;
            const auto &sets_field = *layout.child("sets");
            const auto &sets_slot = layout.wire.fields.at("sets");
            const auto slot_offset = static_cast<std::uint32_t>(sets_slot.offset);
            const auto slot_width = static_cast<std::uint32_t>(sets_slot.width);
            ff::ByteSpan root;
            if (!graph.bytes(header, root, failure)) {
                return false;
            }
            if (root.size() != layout.wire.size) {
                failure = {"unsupported_layout", "FF25 vtmdata root differs from the verified layout"};
                return false;
            }
            const auto set_count =
                ff::zone::decode<std::uint32_t>(root.subspan(sets_field.count_offset, sets_field.count_width));
            data.fields.push_back({static_cast<std::uint32_t>(sets_field.count_offset),
                static_cast<std::uint32_t>(sets_field.count_width),
                "vtm_color_index_set_count",
                std::to_string(set_count)});
            std::vector<native::WorldVirtualTextureSet> sets;
            if (!native::read_world_virtual_texture_sets(graph, header, sets, failure, stop)) {
                return false;
            }
            std::uint64_t pair_total = 0;
            for (const auto &set : sets) {
                pair_total += set.pair_count;
            }
            data.fields.push_back({slot_offset,
                slot_width,
                "vtm_color_index_set_table",
                std::format("sets={}, descriptor_pairs={}", sets.size(), pair_total)});
            std::size_t resident = 0, streamed = 0, empty = 0;
            std::map<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>, std::size_t> texture_counts;
            std::map<std::uint64_t, std::size_t> stream_extents;
            for (const auto &set : sets) {
                for (std::uint32_t index = 0; index < set.pair_count; ++index) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    std::array<native::WorldVirtualTexturePage, 2> pair;
                    if (!native::read_world_virtual_texture_pair(graph, set, index, pair, failure)) {
                        return false;
                    }
                    for (const auto &page : pair) {
                        resident += page.resident.has_value();
                        streamed += page.stream_key != 0;
                        empty += !page.resident && !page.stream_key;
                        std::uint64_t stream_extent = 0;
                        for (const auto &layer : page.layers) {
                            if (layer) {
                                ++texture_counts[{layer->width, layer->height, layer->dxgi_format}];
                                stream_extent = (std::max)(stream_extent,
                                    std::uint64_t{layer->byte_offset} + layer->storage_bytes);
                            }
                        }
                        if (page.stream_key) {
                            ++stream_extents[stream_extent];
                        }
                    }
                }
            }
            data.fields.push_back({slot_offset,
                slot_width,
                "vtm_page_sources",
                std::format("resident={}, streamed={}, empty={}", resident, streamed, empty)});
            for (const auto &[extent, count] : stream_extents) {
                data.fields.push_back({slot_offset,
                    slot_width,
                    "vtm_stream_page_extent",
                    std::format("minimum_decoded_bytes={}, count={}", extent, count)});
            }
            for (const auto &[layout, count] : texture_counts) {
                const auto &[width, height, format] = layout;
                data.fields.push_back({slot_offset,
                    slot_width,
                    "vtm_page_texture_layout",
                    std::format("width={}, height={}, dxgi={}, count={}", width, height, format, count)});
            }
            return true;
        }

        /** @brief 报告实绑天气行及云体候选，偏移从每行的原始表起点计算。 */
        bool world_weather_declarations(const ff::PackageGraph &graph,
            ff::zone::View header,
            asset::RecordData &data,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<ff::zone::View> world, rows;
            std::uint32_t count = 0;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            native::WorldWeatherLayout weather;
            if (!native::world_weather_layout(graph, *world, weather, failure) ||
                !native::world_weather_rows(graph, *world, rows, count, failure) ||
                !world_weather_depth_declarations(graph, *world, data, failure)) {
                return false;
            }
            diagnostics::Failure sparse_failure;
            if (!world_sparse_weather_declarations(graph, *world, data, sparse_failure, stop)) {
                if (!asset::isolatable_content_error(sparse_failure.code)) {
                    failure = std::move(sparse_failure);
                    return false;
                }
                data.diagnostics.push_back({sparse_failure.code, sparse_failure.message});
            }
            const auto &row_table = *weather.core->child("weather_rows");
            const auto &row_layout = *row_table.element;
            data.fields.push_back({static_cast<std::uint32_t>(weather.offset + row_table.count_offset),
                static_cast<std::uint32_t>(row_table.count_width),
                "world_weather_row_count",
                std::to_string(count)});
            if (!rows) {
                return true;
            }
            ff::ByteSpan bytes;
            if (!graph.bytes(*rows, bytes, failure)) {
                return false;
            }
            const auto row_bytes = row_table.stride;
            for (std::uint32_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!world_weather_volume_arrays(graph, row_layout, *rows, bytes, index, data, failure)) {
                    return false;
                }
                for (const auto &[name, role] : {std::pair{"weather_state", "world_weather_state"},
                         std::pair{"weather_volume", "world_weather_configuration"},
                         std::pair{"cloud_0", "world_weather_cloud"},
                         std::pair{"cloud_1", "world_weather_cloud_override"}}) {
                    const auto &field = *row_layout.child(name);
                    const auto offset = field.offset;
                    const auto kind = field.kind;
                    const auto slot = std::size_t(index) * row_bytes + offset;
                    const auto token = ff::zone::decode<std::uint64_t>(bytes.subspan(slot, 8));
                    std::optional<ff::zone::View> bound;
                    diagnostics::Failure source_failure;
                    std::string state = token ? "declared" : "absent";
                    if (!graph.asset_field(*rows, slot, kind, bound, source_failure)) {
                        if (!asset::isolatable_content_error(source_failure.code) &&
                            !source_failure.code.starts_with("dependency_index_")) {
                            failure = std::move(source_failure);
                            return false;
                        }
                        state = "unresolved";
                        data.diagnostics.push_back({source_failure.code,
                            localization::Text(std::format("World weather row {} slot 0x{:x}: ", index, offset)) +
                                source_failure.message});
                    } else if (bound) {
                        ff::ByteSpan fields;
                        if (!graph.bytes(*bound, fields, failure)) {
                            return false;
                        }
                        state = fields.size() < 8
                            ? "unsupported_layout"
                            : std::format("bound_key=0x{:016x}", ff::zone::decode<std::uint64_t>(fields.first(8)));
                        if (kind == 257) {
                            std::optional<native::WorldWeatherClockSource> clock;
                            if (!native::world_weather_clock(graph, *bound, fields, clock, failure)) {
                                return false;
                            }
                            if (clock) {
                                data.fields.push_back({clock->minutes_slot,
                                    4,
                                    "world_weather_state_clock_duration",
                                    std::format("world_row={}, minutes={}, milliseconds={}",
                                        index,
                                        clock->minutes,
                                        clock->milliseconds)});
                                data.fields.push_back({clock->end_policy_slot,
                                    1,
                                    "world_weather_state_clock_end",
                                    std::format("world_row={}, policy={}", index, clock->end_policy)});
                                if ((clock->compact_mp && !weather_primary_precipitation(
                                        graph, *bound, fields, index, data, failure)) ||
                                    !weather_state_interval_declarations(
                                        graph, *bound, fields, index, data, failure, stop) ||
                                    !weather_state_secondary_declarations(
                                        graph, *bound, fields, index, data, failure, stop) ||
                                    !weather_state_surface_layers(graph, *bound, fields, index, data, failure)) {
                                    return false;
                                }
                            }
                        }
                        const native::FeatureRecord *weather_surface = nullptr;
                        if (kind == 256) {
                            const auto *profile = graph.model_layouts(*bound, failure);
                            if (!profile) {
                                return false;
                            }
                            weather_surface = profile->features.root_for_extent(kind, fields.size());
                        }
                        const bool legacy_surface = weather_surface && weather_surface->constants.at("legacy_surface");
                        bool enabled = false;
                        if (weather_surface) {
                            const auto author_slot =
                                static_cast<std::uint32_t>(weather_surface->wire.at("author_enabled"));
                            const auto authored = fields[author_slot];
                            enabled = authored == weather_surface->constants.at("author_enabled_value");
                            state += enabled ? ", surface_enabled" : ", surface_disabled";
                            data.fields.push_back({author_slot,
                                1,
                                "world_weather_surface_author_enable",
                                std::format("world_row={}, authored={}, enabled={}", index, authored, enabled)});
                            const auto offset = static_cast<std::uint32_t>(weather_surface->wire.at("base_wetness"));
                            const auto wetness = ff::zone::decode<float>(fields.subspan(offset, 4));
                            data.fields.push_back({offset,
                                4,
                                "world_weather_surface_base_wetness",
                                std::format("world_row={}, authored={}, enabled={}", index, wetness, enabled)});
                        }
                        if (legacy_surface) {
                            // MP 08a328ba–08a328e2 / SP 0889e945–0889e96d：
                            // 原配置的两个空间层强度分别写入活动帧 +0x38c8 和 +0x38d0。
                            for (const auto &[name, role] :
                                {std::pair{"classified_layer_amount", "world_weather_surface_classified_layer_amount"},
                                    std::pair{"lower_layer_amount", "world_weather_surface_lower_layer_amount"}}) {
                                const auto offset = static_cast<std::uint32_t>(weather_surface->wire.at(name));
                                const auto bits = ff::zone::decode<std::uint32_t>(fields.subspan(offset, 4));
                                data.fields.push_back({offset,
                                    4,
                                    role,
                                    std::format("world_row={}, bits=0x{:08x}, authored={}, surface_enabled={}",
                                        index,
                                        bits,
                                        std::bit_cast<float>(bits),
                                        enabled)});
                            }
                            // MP 08a328c8 与 SP 0889e953 把 Weather +0x3c 写入活动帧。
                            // SP PS857991 让该值参与地形高度边缘的覆盖计算。
                            const auto height_slot =
                                static_cast<std::uint32_t>(weather_surface->wire.at("height_mask_amount"));
                            const auto bits = ff::zone::decode<std::uint32_t>(fields.subspan(height_slot, 4));
                            const auto strength = std::bit_cast<float>(bits);
                            data.fields.push_back({height_slot,
                                4,
                                "world_weather_surface_height_strength",
                                std::format("world_row={}, bits=0x{:08x}, authored={}, surface_enabled={}",
                                    index,
                                    bits,
                                    strength,
                                    enabled)});
                            // MP 08a32908 / SP 0889e993 以 Weather +9 设置独立帧标记。
                            // 值 1 时，原帧构造读取 +0x1c..+0x34 的表面光学参数。
                            const auto mode_slot = static_cast<std::uint32_t>(weather_surface->wire.at("optical_mode"));
                            const auto optical_mode = fields[mode_slot];
                            data.fields.push_back({mode_slot,
                                1,
                                "world_weather_surface_optical_mode",
                                std::format("world_row={}, authored={}, enabled={}",
                                    index,
                                    optical_mode,
                                    enabled && optical_mode == 1)});
                            const auto &optics = *weather_surface->child("surface_optics");
                            const auto optical = fields.subspan(optics.offset, optics.element->wire.size);
                            const auto word = [&](std::string_view name) {
                                return ff::zone::decode<std::uint32_t>(
                                    optical.subspan(optics.element->wire.at(name), 4));
                            };
                            data.fields.push_back({static_cast<std::uint32_t>(optics.offset),
                                static_cast<std::uint32_t>(optics.element->wire.size),
                                "world_weather_surface_optical_inputs",
                                std::format("world_row={}, colour_bits=[0x{:08x},0x{:08x},0x{:08x}], "
                                            "transmittance_bits=[0x{:08x},0x{:08x},0x{:08x}], thickness_bits=0x{:08x}",
                                    index,
                                    word("colour_r"),
                                    word("colour_g"),
                                    word("colour_b"),
                                    word("transmittance_r"),
                                    word("transmittance_g"),
                                    word("transmittance_b"),
                                    word("thickness"))});
                        }
                        if (kind == 140) {
                            const auto *profile = graph.model_layouts(*bound, failure);
                            if (!profile) {
                                return false;
                            }
                            if (const auto *cloud = profile->features.root_for_extent(kind, fields.size())) {
                                const auto strength =
                                    ff::zone::decode<float>(fields.subspan(cloud->wire.at("strength"), 4));
                                state += std::format(", authored_strength={}", strength);
                            }
                        }
                    }
                    data.fields.push_back({static_cast<std::uint32_t>(slot),
                        8,
                        role,
                        std::format("row={}, token=0x{:016x}, {}", index, token, state)});
                }
            }
            return true;
        }

        /// @brief 报告原环境预设的 140 B 行及模式 8 启用位。运行时选择仍取决于相机和状态。
        bool world_environment_preset_declarations(const ff::PackageGraph &graph,
            ff::zone::View header,
            asset::RecordData &data,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<ff::zone::View> world;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            std::optional<native::WorldEnvironmentPresets> presets;
            if (!native::read_world_environment_presets(graph, *world, presets, failure)) {
                return false;
            }
            if (!presets) {
                return true;
            }
            data.fields.push_back(
                {static_cast<std::uint32_t>(presets->world_slot), 8, "world_environment_preset_source", "bound"});
            data.fields.push_back({static_cast<std::uint32_t>(presets->row_count_slot),
                4,
                "world_environment_preset_row_count",
                std::to_string(presets->row_count)});
            data.fields.push_back({static_cast<std::uint32_t>(presets->mode_count_slot),
                4,
                "world_environment_preset_mode_8_count",
                std::to_string(presets->mode_count)});
            data.fields.push_back({static_cast<std::uint32_t>(presets->flags_slot),
                2,
                "world_environment_preset_flags",
                std::format("0x{:04x}", presets->flags)});
            ff::ByteSpan owner;
            if (!graph.bytes(presets->owner, owner, failure)) {
                return false;
            }
            // MP 085df2c0 与 SP 0845f070 按槽累加权重。保留末端回退、32 个可选模式及空间表计数。
            const auto &preset_layout = *presets->layout;
            const auto &routes = preset_layout.wire.fields.at("mode_8_routes");
            const auto mode_base = routes.offset;
            for (auto offset = mode_base; offset < mode_base + routes.width; offset += 2) {
                const auto value = ff::zone::decode<std::uint16_t>(owner.subspan(offset, 2));
                if (offset < mode_base + 0x10 || value) {
                    data.fields.push_back({static_cast<std::uint32_t>(offset),
                        2,
                        "world_environment_preset_mode_8_route",
                        std::format("slot={}, stored_index={}", (offset - mode_base) / 2, value)});
                }
            }
            const auto report_count = [&](std::string_view name) {
                const auto &table = *preset_layout.child(name);
                const auto count =
                    ff::zone::decode<std::uint16_t>(owner.subspan(table.count_offset, table.count_width));
                data.fields.push_back({static_cast<std::uint32_t>(table.count_offset),
                    static_cast<std::uint32_t>(table.count_width),
                    "world_environment_preset_region_count",
                    std::to_string(count)});
            };
            for (const auto name : native::world_environment_regions) {
                report_count(name);
            }
            report_count("spatial_cells");
            native::WorldEnvironmentSpatialTables spatial;
            if (!native::read_world_environment_spatial_tables(graph, *presets, spatial, failure)) {
                return false;
            }
            const auto report_spatial_table = [&](std::string_view field, std::string_view kind, std::size_t count) {
                data.fields.push_back({static_cast<std::uint32_t>(preset_layout.child(field)->offset),
                    8,
                    "world_environment_preset_spatial_table",
                    std::format("kind={}, rows={}", kind, count)});
            };
            report_spatial_table("spatial_cells", "cells", spatial.cells.size() / spatial.cell_bytes);
            report_spatial_table("spatial_indices", "indices", spatial.indices.size() / spatial.index_bytes);
            report_spatial_table("spatial_shapes", "shapes", spatial.shapes.size() / spatial.shape_bytes);
            report_spatial_table(
                "spatial_auxiliaries", "auxiliaries", spatial.auxiliaries.size() / spatial.auxiliary_bytes);
            if (!spatial.grid.empty()) {
                data.fields.push_back({static_cast<std::uint32_t>(spatial.grid_offset),
                    static_cast<std::uint32_t>(spatial.grid.size()),
                    "world_environment_preset_spatial_grid",
                    std::format("extent={}x{}x{}, index_bytes={}",
                        spatial.grid_extent[0],
                        spatial.grid_extent[1],
                        spatial.grid_extent[2],
                        spatial.index_bytes)});
                // MP 085e09ad–085e1087 / SP 084606dc–08460d97 使用原浮点边界和整数分格。
                for (std::uint32_t axis = 0; axis < 3; ++axis) {
                    const auto lane = axis * 4;
                    const auto minimum =
                        ff::zone::decode<float>(owner.subspan(preset_layout.wire.at("grid_minimum") + lane, 4));
                    const auto maximum =
                        ff::zone::decode<float>(owner.subspan(preset_layout.wire.at("grid_maximum") + lane, 4));
                    const auto origin =
                        ff::zone::decode<std::int32_t>(owner.subspan(preset_layout.wire.at("grid_origin") + lane, 4));
                    const auto step =
                        ff::zone::decode<std::int32_t>(owner.subspan(preset_layout.wire.at("grid_step") + lane, 4));
                    data.fields.push_back({static_cast<std::uint32_t>(preset_layout.wire.at("grid_minimum") + lane),
                        4,
                        "world_environment_preset_spatial_grid_axis",
                        std::format("axis={}, min={}, max={}, integer_origin={}, integer_step={}",
                            axis,
                            minimum,
                            maximum,
                            origin,
                            step)});
                }
            }
            const auto &shapes = *preset_layout.child("spatial_shapes");
            const auto &shape_wire = shapes.element->wire;
            std::array<std::uint32_t, 5> shape_counts{};
            std::uint32_t shapes_with_auxiliaries = 0;
            for (std::size_t offset = 0; offset < spatial.shapes.size(); offset += spatial.shape_bytes) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto kind = static_cast<std::uint32_t>(spatial.shapes[offset + shape_wire.at("kind")]);
                ++shape_counts[std::min(kind, 4u)];
                shapes_with_auxiliaries += spatial.shapes[offset + shape_wire.at("auxiliary_range")] != 0;
            }
            if (!spatial.shapes.empty()) {
                data.fields.push_back({static_cast<std::uint32_t>(shapes.offset),
                    8,
                    "world_environment_preset_spatial_shapes",
                    std::format("type_0={}, type_1={}, type_2={}, type_3={}, other={}, with_auxiliaries={}",
                        shape_counts[0],
                        shape_counts[1],
                        shape_counts[2],
                        shape_counts[3],
                        shape_counts[4],
                        shapes_with_auxiliaries)});
            }
            // MP 085df39f / SP 0845f14f 的原重映射在 80 字节区域行内按模式挑选索引。
            // 表的起点和行号保留原身份，原运行权重由相机、状态和优先级共同决定。
            for (const auto name : native::world_environment_regions) {
                const auto &layout = *preset_layout.child(name);
                const auto &wire = layout.element->wire;
                ff::ByteSpan regions;
                if (!native::read_world_environment_regions(graph, *presets, layout, regions, failure)) {
                    return false;
                }
                const auto stride = layout.stride;
                const auto count = regions.size() / stride;
                for (std::uint32_t row = 0; row < count; ++row) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto fields = regions.subspan(row * stride, stride);
                    const auto flags = ff::zone::decode<std::uint64_t>(fields.subspan(wire.at("flags"), 8));
                    const auto strength = ff::zone::decode<float>(fields.subspan(wire.at("weight"), 4));
                    const auto selected = ff::zone::decode<std::uint16_t>(fields.subspan(wire.at("preset_index"), 2));
                    data.fields.push_back({static_cast<std::uint32_t>(row * stride + wire.at("preset_index")),
                        2,
                        "world_environment_preset_mode_8_region",
                        std::format("table=0x{:x}, row={}, stored_index={}, coefficient={}, flags=0x{:016x}",
                            layout.offset,
                            row,
                            selected,
                            strength,
                            flags)});
                }
            }
            if (!presets->rows) {
                return true;
            }
            ff::ByteSpan rows;
            if (!graph.bytes(*presets->rows, rows, failure)) {
                return false;
            }
            if (rows.size() > UINT32_MAX) {
                failure = {"resource_limit", "FF25 environment preset rows exceed the record coordinate range"};
                return false;
            }
            for (std::uint32_t index = 0; index < presets->row_count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                // 同一行 +0x18 由 MP 085ec1e0 与 SP 0846bcf0 按实际权重积累。
                const auto offset = index * presets->row_bytes + presets->gain_layout->wire.at("cloud_gain");
                const auto value = ff::zone::decode<float>(rows.subspan(offset, 4));
                data.fields.push_back({static_cast<std::uint32_t>(offset),
                    4,
                    "world_environment_preset_mode_8_lane_18",
                    std::format("row={}, value={}", index, value)});
            }
            native::WorldCloudGainReference reference;
            if (!native::read_reference_cloud_directional_gain(graph, *world, reference, failure)) {
                return false;
            }
            const auto reference_value = reference.spatial ? std::string("requires_spatial_blending")
                : reference.fallback_gain                  ? std::format("gain={}", *reference.fallback_gain)
                                                           : std::string("not_enabled");
            data.fields.push_back({0x340, 2, "world_environment_preset_mode_8_reference", reference_value});
            return true;
        }

        /** @brief 核对分区反射探针的原索引与描述行，报告描述行的静态筛除位。 */
        bool world_zone_reflection_probe_declarations(const ff::PackageGraph &graph,
            ff::zone::View zone,
            const native::FeatureField &probe_field,
            std::uint64_t token,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            // MP 08620ed5 / SP 084a01a5 从分区读取此表。描述行的索引由原分区选择表提供。
            const auto slot = static_cast<std::uint32_t>(probe_field.offset);
            const auto &layout = *probe_field.element;
            const auto &index_field = *layout.child("table_indices");
            const auto &descriptor_field = *layout.child("table_entries");
            const auto descriptor_bytes = descriptor_field.stride;
            std::optional<ff::zone::View> table;
            if (!graph.resolve(zone, slot, table, failure)) {
                return false;
            }
            if (!table) {
                data.fields.push_back({slot, 8, "zone_reflection_probe_descriptors", token ? "unresolved" : "absent"});
                return true;
            }
            if (table->size != layout.wire.size) {
                failure = {"unsupported_layout", "FF25 partition reflection probe header has an unsupported size"};
                return false;
            }
            ff::ByteSpan fields;
            std::optional<ff::zone::View> indices, descriptors;
            if (!graph.bytes(*table, fields, failure) || !graph.resolve(*table, index_field.offset, indices, failure) ||
                !graph.resolve(*table, descriptor_field.offset, descriptors, failure)) {
                return false;
            }
            const auto count = ff::zone::decode<std::uint16_t>(fields.subspan(index_field.count_offset, 2));
            if ((indices && indices->size != std::uint64_t(count) * index_field.stride) ||
                (descriptors && descriptors->size != std::uint64_t(count) * descriptor_bytes)) {
                failure = {
                    "invalid_content", "FF25 partition reflection probe arrays differ from their declared count"};
                return false;
            }
            if (count != 0 && (!indices || !descriptors)) {
                failure = {"missing_dependency", "FF25 partition reflection probe indices or descriptors are unbound"};
                return false;
            }
            std::size_t rejected = 0;
            const auto rejected_mask = descriptor_field.element->constants.at("diagnostic_reject_mask");
            if (descriptors) {
                ff::ByteSpan rows;
                if (!graph.bytes(*descriptors, rows, failure)) {
                    return false;
                }
                // MP 08620ef1 / SP 084a01c1 在当前分区的描述行上检查 0x40。
                const auto flags = descriptor_field.element->wire.at("flags");
                for (std::size_t offset = 0; offset < rows.size(); offset += descriptor_bytes) {
                    rejected += (rows[offset + flags] & rejected_mask) != 0;
                }
            }
            data.fields.push_back({slot,
                8,
                "zone_reflection_probe_descriptors",
                count ? std::format("present, declared_count={}, rejected_by_0x{:x}={}", count, rejected_mask, rejected)
                      : "declared_empty"});
            native::WorldProbeOctahedronTable octahedra;
            if (!native::read_world_probe_octahedron_table(graph, *table, layout, octahedra, failure)) {
                return false;
            }
            std::size_t resident = 0, streamed = 0, disabled = 0, unresolved = 0;
            std::uint64_t resident_bytes = 0, streamed_bytes = 0;
            std::set<std::uint8_t> formats;
            for (std::uint32_t row = 0; row < octahedra.row_count; ++row) {
                native::WorldProbeOctahedronInput input;
                if (!native::read_world_probe_octahedron_input(graph,
                        octahedra,
                        row % octahedra.images_per_state,
                        row / octahedra.images_per_state,
                        input,
                        failure)) {
                    return false;
                }
                if (!input.format) {
                    ++disabled;
                    continue;
                }
                formats.insert(input.format);
                if (input.resident) {
                    ++resident;
                    resident_bytes += input.encoded_bytes;
                } else if (input.stream_key && input.encoded_bytes) {
                    ++streamed;
                    streamed_bytes += input.encoded_bytes;
                } else {
                    ++unresolved;
                }
            }
            data.fields.push_back({slot,
                8,
                "zone_reflection_probe_octahedron_rows",
                std::format("rows={}, images_per_state={}, resident={}, resident_bytes={}, "
                            "streamed={}, streamed_bytes={}, disabled={}, unresolved={}",
                    octahedra.row_count,
                    octahedra.images_per_state,
                    resident,
                    resident_bytes,
                    streamed,
                    streamed_bytes,
                    disabled,
                    unresolved)});
            for (auto format : formats) {
                data.fields.push_back(
                    {slot, 8, "zone_reflection_probe_octahedron_format", std::format("0x{:02x}", format)});
            }
            return true;
        }

        bool world_zone_environment_declarations(const ff::PackageGraph &graph,
            ff::zone::View zone,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            const auto *layout = native::world_partition_layout(graph, zone, failure);
            if (!layout) {
                return false;
            }
            ff::ByteSpan fields;
            if (!graph.bytes(zone, fields, failure)) {
                return false;
            }
            const auto owner = layout->wire.fields.find("owner_world");
            const auto index_offset = static_cast<std::uint32_t>(layout->wire.at("partition_index"));
            data.fields.push_back({index_offset,
                4,
                "world_partition_index",
                std::to_string(ff::zone::decode<std::uint32_t>(fields.subspan(index_offset, 4)))});
            if (owner != layout->wire.fields.end()) {
                const auto offset = static_cast<std::uint32_t>(owner->second.offset);
                const auto world = ff::zone::decode<std::uint64_t>(fields.subspan(offset, 8));
                data.fields.push_back({offset, 8, "world_partition_owner_key", std::format("0x{:016x}", world)});
            }
            // MP 08638eff–08638f06、SP 084b83ed–084b83f4 暂存原分区光照网格头。
            const auto &table_links = *layout->child("table_80");
            const auto grid_slot =
                static_cast<std::uint32_t>(table_links.offset + table_links.element->child("buffer_table")->offset);
            const auto grid_token = ff::zone::decode<std::uint64_t>(fields.subspan(grid_slot, 8));
            std::string grid_status = grid_token ? "unresolved" : "absent";
            std::optional<ff::zone::View> grid;
            diagnostics::Failure grid_failure;
            if (!graph.resolve(zone, grid_slot, grid, grid_failure)) {
                if (!asset::isolatable_content_error(grid_failure.code)) {
                    failure = std::move(grid_failure);
                    return false;
                }
                grid_status = "unresolved";
                data.diagnostics.push_back({grid_failure.code, grid_failure.message});
            } else if (grid) {
                native::NeuralGridHeader header;
                std::vector<std::optional<native::NeuralGridState>> states;
                const auto header_ready = native::read_neural_grid_header(graph, *grid, header, grid_failure);
                if (header_ready) {
                    if (const auto &point = header.authored_point) {
                        data.fields.push_back({static_cast<std::uint32_t>(header.layout->wire.at("authored_point")),
                            12,
                            "zone_neural_light_grid_authored_point",
                            std::format("{}, {}, {}", (*point)[0], (*point)[1], (*point)[2])});
                    } else {
                        data.fields.push_back({static_cast<std::uint32_t>(header.layout->wire.at("authored_gate")),
                            1,
                            "zone_neural_light_grid_authored_point",
                            "author_disabled"});
                    }
                }
                if (!header_ready || !native::read_neural_grid_states(graph, *grid, header, states, grid_failure)) {
                    if (!asset::isolatable_content_error(grid_failure.code)) {
                        failure = std::move(grid_failure);
                        return false;
                    }
                    grid_status = "present, " + grid_failure.code;
                    data.diagnostics.push_back({grid_failure.code, grid_failure.message});
                } else {
                    grid_status = std::format("present, declared_states={}", states.size());
                    const auto stride = header.layout->child("buffers")->stride;
                    for (std::size_t index = 0; index < states.size(); ++index) {
                        const auto &state = states[index];
                        const auto slot_offset = static_cast<std::uint32_t>(index * stride);
                        if (!state) {
                            data.fields.push_back({slot_offset, 8, "zone_neural_light_grid_state", "empty"});
                            continue;
                        }
                        data.fields.push_back({slot_offset,
                            8,
                            "zone_neural_light_grid_state",
                            std::format("state={}, cells={}x{}x{}, cell_size={}, variants={}",
                                index,
                                state->cells[0],
                                state->cells[1],
                                state->cells[2],
                                state->cell_size,
                                state->variants.size())});
                        const auto report_buffer = [&](const native::NeuralGridBuffer &buffer, std::string selection) {
                            data.fields.push_back({buffer.offset,
                                static_cast<std::uint32_t>(buffer.bytes.size),
                                "zone_neural_light_grid_buffer",
                                std::format("state={}, {}, stride={}, count={}, flags=0x{:08x}",
                                    index,
                                    selection,
                                    buffer.stride,
                                    buffer.count,
                                    buffer.flags)});
                        };
                        for (std::size_t slot = 0; slot < state->buffers.size(); ++slot) {
                            report_buffer(state->buffers[slot], std::format("t{}", slot));
                        }
                        for (const auto &variant : state->variants) {
                            report_buffer(variant.buffer, std::format("t8, mask=0x{:016x}", variant.mask));
                        }
                    }
                }
            }
            data.fields.push_back({grid_slot, 8, "zone_neural_light_grid", std::move(grid_status)});
            const auto &atlas = *layout->child("descriptors");
            const auto &baked = *table_links.element->child("payload");
            const auto &decals = *layout->child("decals");
            for (const auto &[base, field, role, count_offset] :
                {std::tuple{std::size_t{0}, &atlas, "zone_surface_lightmaps", std::size_t{0}},
                    std::tuple{table_links.offset, &baked, "zone_baked_lighting", baked.element->wire.at("row_count")},
                    std::tuple{std::size_t{0},
                        &decals,
                        "zone_static_decals",
                        decals.element->child("instances")->count_offset}}) {
                const auto slot = static_cast<std::uint32_t>(base + field->offset);
                std::optional<ff::zone::View> target;
                diagnostics::Failure source_failure;
                std::string value = "absent";
                if (!graph.resolve(zone, slot, target, source_failure)) {
                    if (!asset::isolatable_content_error(source_failure.code)) {
                        failure = std::move(source_failure);
                        return false;
                    }
                    value = "unresolved";
                    data.diagnostics.push_back({source_failure.code,
                        localization::Text(std::format("World zone field 0x{:x}: ", slot)) + source_failure.message});
                } else if (target) {
                    const auto *target_layout =
                        field == &atlas ? native::world_surface_atlas_layout(atlas, target->size) : field->element;
                    if (!target_layout || target->size != target_layout->wire.size) {
                        value = "unsupported_layout";
                    } else {
                        ff::ByteSpan bytes;
                        if (!graph.bytes(*target, bytes, failure)) {
                            return false;
                        }
                        std::uint32_t count = 0;
                        if (field == &atlas) {
                            const auto &groups = *target_layout->child("descriptor_sets");
                            const auto &images = *groups.element->child("descriptors");
                            const auto format = images.element->wire.at("format");
                            for (std::size_t layer = 0; layer < *groups.fixed_count; ++layer) {
                                const auto at = groups.offset + groups.stride * layer;
                                const auto first = at + images.offset + format;
                                const auto weight = bytes[first];
                                const auto lighting = bytes[first + images.stride];
                                const auto direction = bytes[first + 2 * images.stride];
                                if (weight == 0 && lighting == 0 && direction == 0) {
                                    continue;
                                }
                                ++count;
                                data.fields.push_back({static_cast<std::uint32_t>(at),
                                    static_cast<std::uint32_t>(groups.stride),
                                    "zone_surface_lightmap_layer_formats",
                                    std::format("layer={}, weight={}, lighting={}, direction={}",
                                        layer,
                                        weight,
                                        lighting,
                                        direction)});
                            }
                        } else {
                            count = ff::zone::decode<std::uint32_t>(bytes.subspan(count_offset, 4));
                        }
                        value = count ? std::format("present, declared_count={}", count) : "declared_empty";
                    }
                }
                data.fields.push_back({slot, 8, role, std::move(value)});
            }
            const auto &probes = *layout->child("probe_textures");
            const auto probe_token = ff::zone::decode<std::uint64_t>(fields.subspan(probes.offset, 8));
            return world_zone_reflection_probe_declarations(graph, zone, probes, probe_token, data, failure);
        }
    } // namespace
    bool bounded_record_data_type(std::uint32_t type) {
        const auto *registered = entry(type);
        return registered &&
            (registered->kind == 14 || registered->kind == 63 || registered->kind == 186 || localized_type(type));
    }

    bool animation_definition_references(std::uint32_t type) {
        return type == 0x6f332041 || type == 0xacf77102;
    }

    bool record_available(const asset::AssetRef &ref) {
        qcodex::asset_readers::ff25::catalog_detail::Occurrence parsed_value;
        if (diagnostics::Failure parsed_failure; !occurrence(ref, parsed_value, parsed_failure)) {
            return false;
        }
        const auto *e = entry(parsed_value.type);
        return e &&
            (e->preview || data_record_type(e->hash) || bounded_record_data_type(e->hash) ||
                observed_record_type(e->hash) || e->kind == 29 || e->kind == 41 || e->kind == 42);
    }
    bool read_record(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const ff::PackageLoader &packages,
        asset::SourceRecord &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        bool include_body,
        asset::RecordBatch *batch) try {
        qcodex::asset_readers::ff25::catalog_detail::Occurrence target;
        if (!occurrence(ref, target, operation_failure)) {
            return false;
        }
        const auto *e = entry(target.type);
        const auto configured = packages.model_configuration(installation);
        const auto &layouts = *configured;
        if (e && !observed_record_type(e->hash)) {
            if (e->kind == 14 && !layouts.image_failure.code.empty()) {
                operation_failure = layouts.image_failure;
                return false;
            }
            if (e->kind == 186 && !layouts.sound_failure.code.empty()) {
                operation_failure = layouts.sound_failure;
                return false;
            }
            if (const auto layout = preview_header(e->kind, layouts)) {
                return read_preview_header(
                    installation, ref, packages, *e, *layout, operation_output, operation_failure, stop, include_body);
            }
        }
        if (!e ||
            (!e->preview && !data_record_type(e->hash) && !bounded_record_data_type(e->hash) &&
                !observed_record_type(e->hash) && e->kind != 29 && e->kind != 41 && e->kind != 42)) {
            operation_failure = diagnostics::Failure{"unsupported_asset",
                qcodex::localization::message("message.record.this_type_has_no_original_record_preview_binding")};
            return false;
        }
        if (e->kind == 63 || localized_type(e->hash)) {
            const auto &roots = layouts.scalar_roots;
            const auto leaf = roots.find(e->kind);
            if (e->kind == 63 && !layouts.rawfile_failure.code.empty()) {
                operation_failure = layouts.rawfile_failure;
                return false;
            }
            if (e->kind != 63 && !layouts.feature_failure.code.empty()) {
                operation_failure = layouts.feature_failure;
                return false;
            }
            qcodex::asset_readers::ff25::catalog_detail::BoundedAsset bounded;
            if (!bounded_asset(installation, ref, packages.inputs(), bounded, operation_failure, stop, include_body)) {
                return false;
            }
            const auto bytes = bounded.bytes();
            if (leaf != roots.end() && bytes.size() != leaf->second.size &&
                (!leaf->second.alternate_size || bytes.size() != leaf->second.alternate_size)) {
                operation_failure = diagnostics::Failure{"unsupported_layout",
                    qcodex::localization::message(
                        "message.record.serialized_extent_differs_from_the_verified_fixed_record_layout")};
                return false;
            }
            if (e->kind == 63) {
                const auto &layout = layouts.rawfile;
                if (bytes.size() < layout.size) {
                    operation_failure = diagnostics::Failure{"record_size_mismatch",
                        std::format("RawFile header is shorter than the declared {} bytes", layout.size)};
                    return false;
                }
                std::uint32_t read_1;
                if (!ff::u32(bytes, layout.at("packed_length"), read_1, operation_failure)) {
                    return false;
                }
                const auto packed = static_cast<std::int32_t>(read_1);
                std::uint32_t read_2;
                if (!ff::u32(bytes, layout.at("plain_length"), read_2, operation_failure)) {
                    return false;
                }
                const auto plain = static_cast<std::int32_t>(read_2);
                std::uint64_t pointer;
                if (!ff::u64(bytes, layout.at("buffer"), pointer, operation_failure)) {
                    return false;
                }
                if (packed < 0 || plain < 0) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.record.rawfile_contains_a_negative_length")};
                    return false;
                }
                const auto count = static_cast<std::uint64_t>(
                    packed ? packed : static_cast<std::uint64_t>(plain) + layouts.rawfile_plain_suffix);
                if (pointer && (!(pointer & (1ull << 60)) || (pointer & (1ull << 63)))) {
                    operation_failure = diagnostics::Failure{"unsupported_reference_state",
                        qcodex::localization::message("message.record.rawfile_requires_a_shared_reference_pool")};
                    return false;
                }
                if (bytes.size() != (pointer ? layout.size + count : layout.size)) {
                    operation_failure = diagnostics::Failure{"record_size_mismatch",
                        qcodex::localization::message("message.record.rawfile_extent_differs_from_its_header_lengths")};
                    return false;
                }
            }
            asset::SourceRecord out;
            static_cast<asset::SourceReceipt &>(out) = bounded.receipt;
            out.body = bounded.body;
            out.asset = ref;
            out.data_body_range =
                asset::DataBodyRange{bounded.range.offset, bounded.range.offset + bounded.range.size, e->kind == 63};
            auto &data = out.record;
            data.logical_key = std::format("{:016x}", bounded.range.key);
            data.native_key = data.logical_key;
            data.type_name = e->name;
            data.pool_enum = e->kind;
            if (!e->domain.empty()) {
                data.domain = e->domain;
            }
            data.record_size = static_cast<std::uint32_t>(bytes.size());
            const auto count = (std::min)(bytes.size(), std::size_t{8192});
            data.bytes.assign(bytes.begin(), bytes.begin() + count);
            data.truncated = count < bytes.size();
            if (leaf != roots.end()) {
                if (e->size && e->size == bytes.size()) {
                    if (!record_fields(data, operation_failure)) {
                        return false;
                    }

                } else {
                    data.diagnostics.push_back({"field_layout_unproven",
                        qcodex::localization::message(
                            "message.record-fields.no_original_field_decoder_matches_proven_size_record")});
                }
            }
            data.diagnostics.push_back({"serialized_range",
                qcodex::localization::message(
                    "message.record.bytes_are_bounded_by_verified_effective_ff_fp_metadata_shared_pointers_are_not")});
            if (!project_bounded_text(std::make_shared<const BoundedAsset>(std::move(bounded)),
                    installation,
                    layouts,
                    e->kind == 63,
                    out,
                    operation_failure,
                    stop)) {
                return false;
            }
            if (!out.lease->verify(operation_failure)) {
                return false;
            }

            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            operation_output = std::move(out);
            return true;
        }
        std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph;
        // 文件载荷只读已绑定的数组，不需要为每个发生项重建字段观察图。
        const bool file_payload = e->kind == 64 || e->kind == 65 || e->kind == 71;
        const ff::zone::Scope scope{.mode = ff::zone::Scope::Mode::available,
            .type_hash = target.type,
            .capture = target.type == 0xddc67364 || target.type == 0xd2e4d060 || target.type == 0xc69eb639 ||
                data_record_captures_positions(target.type),
            .ordinal = static_cast<std::size_t>(target.ordinal),
            .isolate_failures = true,
            .observe_fields = target.type == 0xddc67364 || (!file_payload && observed_record_type(target.type)),
            .batch = file_payload || target.type == 0xc8f5d7e2 || target.type == 0x0121073c ? batch : nullptr};
        std::optional<ff::PackageRequest> request;
        if ((data_record_resolves_references(target.type) || animation_definition_references(target.type) ||
                e->kind == 259) &&
            references) {
            request.emplace(packages, installation, references, stop);
            if (!request->open(ref.source_path, scope, true, graph, operation_failure, {}, target.region)) {
                return false;
            }
        } else if (!packages.open(
                       installation, ref.source_path, scope, true, graph, operation_failure, stop, {}, target.region)) {
            return false;
        }
        if (graph->zones()[0].source.input_sha256 != ref.source_revision) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.record.record_input_changed_refresh_catalog")};
            return false;
        }
        const auto records = graph->zones()[0].session->records();
        if (target.ordinal >= records.size()) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.record.record_ordinal_is_absent")};
            return false;
        }
        const auto &native = records[static_cast<std::size_t>(target.ordinal)];
        if (native.diagnostic) {
            const auto issue = *native.diagnostic;
            const auto read_stop = native.read_stop;
            graph.reset();
            return read_verified_prefix(installation,
                ref,
                packages,
                layouts,
                *e,
                issue,
                read_stop,
                operation_output,
                operation_failure,
                stop,
                include_body);
        }
        if (native.type_hash != target.type || native.kind != e->kind ||
            (ref.native_key && (!native.name_key || ref.native_key != std::format("0x{:016x}", *native.name_key)))) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.record.record_identity_differs_from_catalog_occurrence")};
            return false;
        }
        if (!native.header) {
            operation_failure = diagnostics::Failure{
                "input_missing", qcodex::localization::message("message.record.record_has_no_materialized_body")};
            return false;
        }
        // The bounded record owns its copied bytes and fields. Keep physical input
        // observations so the decoded cache can release the native arena separately.
        asset::SourceRecord out;
        static_cast<asset::SourceReceipt &>(out) = graph->zones()[0].source;
        out.lease = graph->source_lease();
        out.asset = ref;
        if (native.body_range) {
            out.data_body_range = asset::DataBodyRange{native.body_range->begin, native.body_range->end, true};
        }
        auto &data = out.record;
        data.logical_key = std::format("{:016x}", native.name_key.value_or(native.key));
        data.type_name = e->name;
        data.pool_enum = e->kind;
        if (!e->domain.empty()) {
            data.domain = e->domain;
        }
        if (native.name_key) {
            data.native_key = std::format("{:016x}", *native.name_key);
        }
        const auto header = *native.header;
        if (include_body) {
            const auto &session = *graph->zones().front().session;
            std::optional<std::pair<std::size_t, std::size_t>> range;
            diagnostics::Failure issue;
            const auto root =
                session.native_range(header, range, issue) && range ? std::optional{range->first} : std::nullopt;
            out.body = session.wire_body().body_view(root);
        }
        const auto size = header.size;
        // This view exposes verified record bytes and declared fields, not a
        // promise that every referenced asset is available. Preserve direct slot
        // failures rather than hiding them behind unrelated prefix failures.
        const qcodex::asset_readers::ff25::native::fastfile::LoadedZone *read_3;
        if (!graph->origin(header, read_3, operation_failure)) {
            return false;
        }
        const auto &unresolved = (*read_3).session->storage().unresolved_bindings;
        const ff::zone::BindingKey low{header.allocation, header.offset}, high{header.allocation, header.offset + size};
        for (auto at = unresolved.lower_bound(low); at != unresolved.end() && at->first < high; ++at) {
            data.diagnostics.push_back({at->second.code,
                at->second.message + std::format(" [field=0x{:x}]", at->first.second - header.offset)});
        }
        if (data_record_type(target.type)) {
            diagnostics::Failure projection_failure;
            if (!project_record_data(*graph,
                    header,
                    target.type,
                    out,
                    projection_failure,
                    stop,
                    references,
                    installation.text_encoding)) {
                if (projection_failure.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = std::move(projection_failure);
                    return false;
                }
                out.dependencies.clear();
                out.data_failure = std::move(projection_failure);
            }
            if (target.type == 0x622d3ebe && out.data && out.record.record_size) {
                BoundedAsset serialized;
                if (!bounded_asset(installation, ref, packages.inputs(), serialized, operation_failure, stop)) {
                    return false;
                }
                const auto animation_root_size = *out.record.record_size;
                if (serialized.bytes().size() > animation_root_size) {
                    auto source = std::make_shared<const BoundedAsset>(std::move(serialized));
                    asset::DataValue::Object tail{
                        bounded_bytes(source, animation_root_size, "Serialized bytes following the root", "bytes")};
                    auto fields = std::make_shared<asset::DataValue>(*out.data);
                    std::get<asset::DataValue::Object>(fields->value)
                        .push_back({"Serialized payload", {std::move(tail)}, {}, asset::DataFieldRole::view});
                    out.data = std::move(fields);
                    if (!source->receipt.lease->verify(operation_failure)) {
                        return false;
                    }
                }
            }
        } else if (observed_record_type(target.type)) {
            diagnostics::Failure projection_failure;
            if (!project_observed_record(
                    *graph, header, out, projection_failure, stop, references, installation.text_encoding)) {
                if (projection_failure.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = std::move(projection_failure);
                    return false;
                }
                out.dependencies.clear();
                out.data_failure = std::move(projection_failure);
            }
        }
        if (e->kind == 58 && !include_body && out.data) {
            auto particle = std::make_shared<asset::ParticleRecord>();
            diagnostics::Failure issue;
            if (native::inspect_particle_components(*graph,
                    header,
                    native.name_key.value_or(native.key) & ff::zone::name_mask,
                    *particle,
                    issue,
                    stop)) {
                out.particles = std::move(particle);
            } else if (!asset::isolatable_content_error(issue.code)) {
                operation_failure = std::move(issue);
                return false;
            } else {
                out.record.diagnostics.push_back({issue.code, issue.message});
            }
        }
        if (request) {
            out.lease = graph->source_lease();
        }
        const native::FeatureRecord *field_layout = nullptr;
        std::uint32_t declared_size = e->size;
        if (e->kind == 113 && size == 1296) {
            const auto &profile = *read_3->session->wire_body().model_layouts;
            field_layout = profile.features.root_for_extent(e->kind, size);
            if (field_layout) {
                declared_size = static_cast<std::uint32_t>(field_layout->wire.size);
            }
        }
        if (e->kind == 146) {
            const auto &profile = *read_3->session->wire_body().model_layouts;
            field_layout = profile.features.root_for_extent(e->kind, size);
            if (!field_layout) {
                operation_failure = {"record_size_mismatch", "FF25 light-state record differs from the source layout"};
                return false;
            }
            declared_size = static_cast<std::uint32_t>(field_layout->wire.size);
        }
        if (e->kind == 27) {
            diagnostics::Failure sound_failure;
            if (!project_sound_bank(*graph, header, out, sound_failure, stop)) {
                if (sound_failure.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = std::move(sound_failure);
                    return false;
                }
                data.diagnostics.push_back({sound_failure.code, sound_failure.message});
            }
        }
        if (target.type == 0xe4ea2a5f) {
            if (!streaming_record(*graph, header, data, operation_failure, stop)) {
                return false;
            }

        } else if (declared_size) {
            if (size < declared_size) {
                operation_failure = diagnostics::Failure{"record_size_mismatch",
                    qcodex::localization::message(
                        "message.record.materialized_body_is_shorter_than_its_proven_record_size")};
                return false;
            }
            if (size != declared_size) {
                data.diagnostics.push_back({"record_size_mismatch",
                    qcodex::localization::message(
                        "message.record.materialized_body_has_bytes_inspecting_proven_bytes", {size, declared_size})});
            }
            data.record_size = declared_size;
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
            if (!graph->subview(header, 0, declared_size, read_4, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
            if (!graph->bytes(std::move(read_4), bytes, operation_failure)) {
                return false;
            }
            data.bytes.assign(bytes.begin(), bytes.end());
            if (!record_fields(data, operation_failure, field_layout)) {
                return false;
            }

        } else if (size && data.bytes.empty()) {
            data.record_size = static_cast<std::uint32_t>(size);
            if (size > UINT32_MAX) {
                operation_failure = diagnostics::Failure{"record_size_mismatch",
                    qcodex::localization::message(
                        "message.record.materialized_record_size_exceeds_record_coordinates")};
                return false;
            }
            const auto want = (std::min)(size, std::size_t{8192});
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_5;
            if (!graph->subview(header, 0, want, read_5, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
            if (!graph->bytes(std::move(read_5), bytes, operation_failure)) {
                return false;
            }
            data.bytes.assign(bytes.begin(), bytes.end());
            data.truncated = want < size;
            data.diagnostics.push_back({"raw_view_bounded",
                qcodex::localization::message(
                    "message.record.materialized_record_bytes_bounded_raw_inspection_maximum_8192_bytes_no_complete_native_asset",
                    {size})});
            if (data.truncated) {
                data.diagnostics.push_back({"raw_view_truncated",
                    qcodex::localization::message("message.record.showing_first_of_record_bytes", {want, size})});
            }
        } else if (!size) {
            data.diagnostics.push_back({"no_proven_size",
                qcodex::localization::message("message.record.no_materialized_extent_unbounded_reading_refused")});
        }
        if (e->kind == 29) {
            diagnostics::Failure light_failure;
            if (!common_map_light_declarations(*graph, header, data, light_failure)) {
                if (!asset::isolatable_content_error(light_failure.code)) {
                    operation_failure = std::move(light_failure);
                    return false;
                }
                data.diagnostics.push_back({light_failure.code, light_failure.message});
            }
        }
        if (e->kind == 41 || e->kind == 42) {
            diagnostics::Failure environment_failure;
            const bool inspected = e->kind == 41
                ? world_partition_declarations(*graph, header, data, environment_failure, stop)
                : world_zone_environment_declarations(*graph, header, data, environment_failure);
            if (!inspected) {
                if (!asset::isolatable_content_error(environment_failure.code)) {
                    operation_failure = std::move(environment_failure);
                    return false;
                }
                data.diagnostics.push_back({environment_failure.code, environment_failure.message});
            }
        }
        if (e->kind == 259) {
            diagnostics::Failure tile_failure;
            if (!weather_tile_declarations(*graph, header, data, tile_failure, stop)) {
                if (!asset::isolatable_content_error(tile_failure.code)) {
                    operation_failure = std::move(tile_failure);
                    return false;
                }
                data.diagnostics.push_back({tile_failure.code, tile_failure.message});
            }
        }
        if (e->kind == 117) {
            diagnostics::Failure terrain_failure;
            native::WorldTerrainTextureBindings terrain;
            if (native::read_world_terrain_texture_bindings(*graph, header, terrain, terrain_failure, stop)) {
                const auto &layout = *graph->model_layouts().features.root_for_extent(117, header.size);
                const auto enabled_at = static_cast<std::uint32_t>(layout.wire.at("avt_enabled"));
                data.fields.push_back({enabled_at, 1, "terrain_avt_enabled", terrain.enabled ? "true" : "false"});
                if (terrain.enabled) {
                    const auto &chunks = *layout.child("chunks");
                    const auto &descriptors = *layout.child("descriptors");
                    const auto &regions = *descriptors.element->child("buffers");
                    const auto layers_at =
                        static_cast<std::uint32_t>(chunks.offset + chunks.element->wire.at("avt_layer_count"));
                    const auto decals_at =
                        static_cast<std::uint32_t>(chunks.offset + chunks.element->child("materials")->count_offset);
                    const auto projected_at = static_cast<std::uint32_t>(
                        descriptors.offset + descriptors.element->child("groups")->count_offset);
                    const auto regions_at = static_cast<std::uint32_t>(descriptors.offset + regions.count_offset);
                    const auto images_at = static_cast<std::uint32_t>(layout.child("images")->offset);
                    const auto referenced = std::ranges::count(terrain.referenced_images, true);
                    data.fields.push_back(
                        {layers_at, 4, "terrain_avt_layer_count", std::to_string(terrain.layers.size())});
                    data.fields.push_back({decals_at,
                        4,
                        "terrain_avt_procedural_decal_count",
                        std::to_string(terrain.procedural_decals.size())});
                    data.fields.push_back({projected_at,
                        4,
                        "terrain_avt_projected_decal_count",
                        std::to_string(terrain.projected_decals.size())});
                    ff::ByteSpan terrain_header;
                    if (!graph->bytes(header, terrain_header, operation_failure)) {
                        return false;
                    }
                    const auto region_count =
                        ff::zone::decode<std::uint16_t>(terrain_header.subspan(regions_at, regions.count_width));
                    data.fields.push_back(
                        {regions_at, 2, "terrain_avt_projected_decal_region_count", std::to_string(region_count)});
                    data.fields.push_back({images_at,
                        8,
                        "terrain_avt_image_table",
                        std::format("slots={}, referenced={}", terrain.referenced_images.size(), referenced)});
                }
            } else {
                if (!asset::isolatable_content_error(terrain_failure.code)) {
                    operation_failure = std::move(terrain_failure);
                    return false;
                }
                data.diagnostics.push_back({terrain_failure.code, terrain_failure.message});
            }
        }
        if (e->kind == 119) {
            diagnostics::Failure texture_failure;
            if (!virtual_texture_map_declarations(*graph, header, data, texture_failure, stop)) {
                if (!asset::isolatable_content_error(texture_failure.code)) {
                    operation_failure = std::move(texture_failure);
                    return false;
                }
                data.diagnostics.push_back({texture_failure.code, texture_failure.message});
            }
        }
        if (e->kind == 302) {
            std::optional<native::Streams> streams;
            const auto read_local = [&](std::uint64_t key,
                                        std::size_t size,
                                        native::StreamData &bytes,
                                        diagnostics::Failure &failure) {
                if (!streams) {
                    native::Streams local;
                    if (!native::Streams::open(installation, local, failure, stop)) {
                        return false;
                    }
                    streams.emplace(std::move(local));
                }
                return streams->read(key, size, bytes, failure, stop);
            };
            diagnostics::Failure input_failure;
            std::vector<asset::SceneWeatherDepthNode> nodes;
            if (!native::read_world_weather_depth_nodes(*graph, header, read_local, nodes, input_failure, stop)) {
                if (!asset::isolatable_content_error(input_failure.code)) {
                    operation_failure = std::move(input_failure);
                    return false;
                }
                data.diagnostics.push_back({input_failure.code, input_failure.message});
            } else {
                const auto *profile = graph->model_layouts(header, operation_failure);
                if (!profile) {
                    return false;
                }
                const auto &layout = *profile->features.root_for_extent(e->kind, header.size);
                std::size_t opaque = 0;
                float min_z = std::numeric_limits<float>::max(), max_z = std::numeric_limits<float>::lowest();
                for (const auto &node : nodes) {
                    if (node.first_child == asset::SceneWeatherDepthNode::terminal &&
                        node.height != asset::SceneWeatherDepthNode::empty_height) {
                        ++opaque;
                        min_z = std::min(min_z, node.height);
                        max_z = std::max(max_z, node.height);
                    }
                }
                data.fields.push_back({static_cast<std::uint32_t>(layout.wire.at("node_count")),
                    4,
                    "weather_depth_decoded_nodes",
                    std::format("total={}, populated_leaves={}", nodes.size(), opaque)});
                if (opaque) {
                    const auto first = static_cast<std::uint32_t>(layout.wire.at("min_z"));
                    const auto second = static_cast<std::uint32_t>(layout.wire.at("max_z"));
                    data.fields.push_back({(std::min)(first, second),
                        (std::max)(first, second) - (std::min)(first, second) + 4,
                        "weather_depth_decoded_height_range",
                        std::format("minimum_z={}, maximum_z={}", min_z, max_z)});
                }
            }
            if (streams) {
                auto files = streams->leases();
                for (const auto &file : files) {
                    out.components.push_back(
                        {file->path(), file->opened_observation().size, file->opened_observation().revision_key()});
                }
                out.lease = ff::source_lease(std::move(files), streams->bind_lease(std::move(out.lease)));
            }
        }
        if (e->kind == 28) {
            diagnostics::Failure input_failure;
            if (!collision_weather_depth_declarations(*graph, header, data, input_failure, stop)) {
                if (!asset::isolatable_content_error(input_failure.code) &&
                    !input_failure.code.starts_with("dependency_index_")) {
                    operation_failure = std::move(input_failure);
                    return false;
                }
                data.diagnostics.push_back({input_failure.code, input_failure.message});
            }
        }
        if (e->kind == 41) {
            diagnostics::Failure water_failure;
            if (!world_water_declarations(*graph, header, data, water_failure)) {
                if (!asset::isolatable_content_error(water_failure.code) &&
                    !water_failure.code.starts_with("dependency_index_")) {
                    operation_failure = std::move(water_failure);
                    return false;
                }
                data.diagnostics.push_back({water_failure.code, water_failure.message});
            }
            for (const auto reader : {world_weather_declarations,
                     world_environment_preset_declarations,
                     world_reflection_probe_declarations}) {
                diagnostics::Failure input_failure;
                if (!reader(*graph, header, data, input_failure, stop)) {
                    if (!asset::isolatable_content_error(input_failure.code)) {
                        operation_failure = std::move(input_failure);
                        return false;
                    }
                    data.diagnostics.push_back({input_failure.code, input_failure.message});
                }
            }
            for (const auto reader : {world_environment_frame_declarations, world_primary_light_declarations}) {
                diagnostics::Failure input_failure;
                if (!reader(*graph, header, data, input_failure)) {
                    if (!asset::isolatable_content_error(input_failure.code)) {
                        operation_failure = std::move(input_failure);
                        return false;
                    }
                    data.diagnostics.push_back({input_failure.code, input_failure.message});
                }
            }
        }
        if (e->kind == 41 || e->kind == 42 || animation_definition_references(target.type)) {
            if (e->kind == 41 && !out.data && data.bytes.size() == 16) {
                // World root references are stored separately in the zone graph.
                out.data = std::make_shared<const asset::DataValue>(
                    asset::DataValue{iw_fastfile::source_words(data.bytes, world_layout)});
                out.data_partial = true;
            }
            asset::ReferenceDiscovery discovery;
            const bool animation_definition = animation_definition_references(target.type);
            discovery.reader = animation_definition ? "ff25-animation-definition-1" : "ff25-map-definition-1";
            discovery.part = animation_definition ? "animation.native-definition/1" : "map.native-definition/1";
            discovery.coverage = animation_definition
                ? "Native weapon and animation package asset declarations and pointer bindings"
                : "Verified native map definition pointer and asset-reference closure; no geometry conversion";
            discovery.nodes.push_back(
                {ref.asset_id, "", animation_definition ? "native_definition" : "map", ref.type_id, {}, {ref.ordinal}});
            const auto &storage = graph->zones()[0].session->storage();
            const auto &directory = graph->zones()[0].session->directory_records();
            std::deque<std::pair<ff::zone::View, std::string>> pending{{header, ref.asset_id}};
            std::set<ff::zone::View> visited;
            std::set<std::string> nodes{ref.asset_id};
            std::map<std::pair<std::uint32_t, std::uint64_t>, std::vector<std::uint64_t>> occurrences;
            for (const auto &row : directory) {
                if (row.name_key) {
                    occurrences[{row.kind, *row.name_key & 0x7fffffffffffffffull}].push_back(
                        ref.ordinal - target.ordinal + row.ordinal);
                }
            }
            while (!pending.empty()) {
                if (stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                auto [view, from] = std::move(pending.front());
                pending.pop_front();
                if (!visited.insert(view).second) {
                    continue;
                }
                if (visited.size() > 50000 || discovery.edges.size() > 100000) {
                    diagnostics::Failure closure_failure{
                        "resource_limit", "Map definition closure exceeds its bounded relationship budget"};
                    if (animation_definition) {
                        operation_failure = std::move(closure_failure);
                        return false;
                    }
                    // 原始记录字段已经核验。只有闭合边图超界，不发布其不完整副本。
                    data.diagnostics.push_back({closure_failure.code, std::move(closure_failure.message)});
                    discovery.nodes.clear();
                    break;
                }
                if (view.owner != header.owner) {
                    continue;
                }
                const ff::zone::BindingKey low{view.allocation, view.offset},
                    high{view.allocation, view.offset + view.size};
                for (auto at = storage.asset_references.lower_bound(low);
                    at != storage.asset_references.end() && at->first < high;
                    ++at) {
                    const auto &reference = at->second;
                    const auto id = std::format("{}:asset:{}:{:016x}", ref.asset_id, reference.kind, reference.key);
                    std::string type;
                    for (const auto &row : ff::zone::native_types) {
                        if (row.kind == reference.kind) {
                            type = std::format("native:25:{:08x}", row.hash);
                            break;
                        }
                    }
                    if (nodes.insert(id).second) {
                        discovery.nodes.push_back({id,
                            std::format("0x{:016x}", reference.key),
                            "native_asset_reference",
                            type,
                            reference.unresolved ? reference.unresolved->message : localization::Text{},
                            occurrences[{reference.kind, reference.key & 0x7fffffffffffffffull}]});
                    }
                    discovery.edges.push_back({from,
                        id,
                        std::format("offset:0x{:x}", at->first.second - view.offset),
                        reference.unresolved ? "unresolved" : "asset_reference"});
                }
                for (auto at = storage.bindings.lower_bound(low); at != storage.bindings.end() && at->first < high;
                    ++at) {
                    if (storage.asset_references.contains(at->first)) {
                        continue;
                    }
                    for (const auto &child : at->second) {
                        const auto id = std::format(
                            "{}:definition:{}:{}:{}", ref.asset_id, child.allocation, child.offset, child.size);
                        if (nodes.insert(id).second) {
                            discovery.nodes.push_back({id, "", "native_definition", "", {}, {}});
                        }
                        discovery.edges.push_back({from,
                            id,
                            std::format("offset:0x{:x}", at->first.second - view.offset),
                            "pointer_binding"});
                        pending.push_back({child, id});
                    }
                }
            }
            if (!discovery.nodes.empty()) {
                out.reference_discovery = std::move(discovery);
            }
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!out.lease->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(out);
        return true;

    } catch (const std::system_error &e) {
        operation_failure = diagnostics::Failure{"io_error", io::error_message(e.code())};
        return false;

    } catch (const std::bad_alloc &) {
        operation_failure = diagnostics::Failure{
            "resource_limit", qcodex::localization::message("message.record.record_allocation_failed")};
        return false;
    }
} // namespace qcodex::asset_readers::ff25::catalog_detail
