#include "audit.hpp"
#include "content_lease.hpp"
#include "dependencies.hpp"
#include "configuration.hpp"
#include "types.hpp"
#include "../native/animation_curve.hpp"
#include "../native/blend_space.hpp"
#include "../native/animation_references.hpp"
#include "../native/blend_shapes.hpp"
#include "../native/model_audit.hpp"
#include "../native/model_geometry.hpp"
#include "../native/physics_library.hpp"
#include "../native/serialization/structured_layouts.hpp"
#include "../native/xanim.hpp"
#include "../native/xanim_layout.hpp"
#include <qcodex/catalog/contracts.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <bit>
#include <format>
#include <map>
#include <set>

namespace qcodex::asset_readers::ff24::catalog_detail {
    namespace {
        std::string status(std::string_view code) {
            if (code.starts_with("missing_") || code.starts_with("dependency_index_") || code == "input_missing") {
                return "input_missing";
            }
            if (code.starts_with("unsupported_") || code.ends_with("_unverified") || code == "semantic_unknown") {
                return "unsupported";
            }
            return "failed";
        }
        void problem(
            asset::ParseAuditRecord &record, const asset::DataDiagnostic &diagnostic, bool retain_all = false) {
            ++record.values["diagnostic_count"];
            if (retain_all || record.diagnostics.size() < 16) {
                record.diagnostics.push_back(diagnostic);
            }
            if (record.status == "complete") {
                record.status = "partial";
            }
        }
        /** @brief 缓存每个规范化资产键的全部登记定义及逐定义核验结果，不承担运行时选择。 */
        struct AuditCandidate {
            asset::AssetRef ref;
            std::optional<asset::DataDiagnostic> diagnostic;
        };
        struct AuditCandidates {
            std::vector<AuditCandidate> definitions;
            std::optional<asset::DataDiagnostic> query_diagnostic;
            bool query_complete = false;
        };
        void animation_values(asset::ParseAuditRecord &record, const asset::AnimDocument &document) {
            record.values["original_frame_bound"] = document.numframes;
            record.values["sample_count"] = document.sample_count();
            record.values["framerate_f32_bits"] = std::bit_cast<std::uint32_t>(document.framerate);
            record.values["seconds_reciprocal_f32_bits"] = std::bit_cast<std::uint32_t>(document.seconds_reciprocal);
            record.values["curves"] = document.curves.size();
            record.values["events"] = document.events.size();
            record.values["bone_identifiers"] = document.bone_identifiers.size();
            record.values["streams_declared"] = document.streams.size();
            record.values["bone_channels_decode_complete"] =
                document.diagnostics.empty() && document.curves.size() == document.bone_identifiers.size() * 2;
            record.values["scalar_tracks"] = document.track_block ? document.track_block->entries.size() : 0;
            record.values["root_motion_declared"] = document.root_motion.has_value();
            record.values[document.numframes < 256 ? "narrow_frame_positions" : "wide_frame_positions"] = 1;
            std::set<std::string> identifiers;
            for (const auto &identity : document.bone_identifiers) {
                identifiers.insert(identity);
            }
            record.values["unique_bone_identifiers"] = identifiers.size();
            for (const auto &stream : document.streams) {
                record.values["stream_declared_bytes"] += stream.size;
                record.values["streams_loaded"] += stream.loaded;
                record.values["streams_required"] += stream.required;
                record.values["streams_required_loaded"] += stream.required && stream.loaded;
                record.values["stream_slots_not_consumed"] += !stream.required;
                if (stream.loaded) {
                    record.values["stream_decoded_bytes_read"] += stream.size;
                }
            }
            record.values["required_streams_all_loaded"] =
                std::ranges::all_of(document.streams, [](const auto &stream) {
                return !stream.required || stream.loaded;
            });
            for (const auto &curve : document.curves) {
                std::visit([&](const auto &track) {
                    if constexpr (requires { track.frames; }) {
                        record.values["rotation_keys"] += track.frames.size();
                    }
                }, curve.rotation);
                std::visit([&](const auto &track) {
                    if constexpr (requires { track.frames; }) {
                        record.values["translation_keys"] += track.frames.size();
                    }
                }, curve.translation);
            }
            for (const auto &diagnostic : document.diagnostics) {
                problem(record, diagnostic);
            }
            for (const auto &feature : document.capabilities.unsupported) {
                problem(record, {feature.feature, feature.reason});
            }
        }
        /** @brief 按原字段记录动画布局变体分母；内容失败时仍保留实际已读的计数与 flag。 */
        bool animation_variants(const native::serialization::Memory &memory,
            std::size_t header,
            asset::ParseAuditRecord &record,
            diagnostics::Failure &failure) {
            native::ByteSpan fields;
            const auto &layout = memory.animation_layout().root;
            if (!memory.bytes(header, layout.size, fields, failure)) {
                return false;
            }
            for (const auto offset : {layout.count_at("frame_indices"),
                     layout.count_at("channel_bitmap"),
                     layout.at("bitmap_bit_count"),
                     layout.at("stream_flags_word")}) {
                std::uint32_t value;
                if (!native::u32(fields, offset, value, failure)) {
                    return false;
                }
                record.values[std::format("native_u32_0x{:02x}", offset)] = value;
            }
            for (const auto offset : {layout.at("numframes"),
                     layout.at("channel_count"),
                     layout.at("mapping_count"),
                     layout.count_at("secondary_identifiers")}) {
                std::uint16_t value;
                if (!native::model_geometry::u16(fields, offset, value, failure)) {
                    return false;
                }
                record.values[std::format("native_u16_0x{:02x}", offset)] = value;
            }
            for (const auto field : native::xanim_layout::channel_classes) {
                const auto offset = layout.at(field);
                std::uint16_t count;
                if (!native::model_geometry::u16(fields, offset, count, failure)) {
                    return false;
                }
                record.values[std::format("native_curve_partition_0x{:02x}", offset)] = count;
            }
            for (const auto offset : {layout.at("byte_5c"), layout.count_at("stream_records")}) {
                record.values[std::format("native_u8_0x{:02x}", offset)] = fields[offset];
            }
            return true;
        }

        bool blend_shape_source_values(const native::serialization::Memory &memory,
            std::size_t header,
            const asset::AnimDocument &document,
            asset::ParseAuditRecord &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            native::BlendShapeAnimation source;
            if (!native::read_blend_shape_animation(memory, header, source, failure, stop)) {
                return false;
            }
            record.values["blend_shape_weight_count_declared"] = source.declared_weights;
            record.values["blend_shape_identifiers_present"] = source.identifiers_present;
            record.values["blend_shape_values_present"] = source.samples_present;
            record.values["blend_shape_identifiers_read"] = source.identifiers.size();
            record.values["blend_shape_values_read"] = source.samples.size();
            if (!source.declared_weights) {
                return true;
            }
            const bool complete = source.identifiers.size() == source.declared_weights &&
                source.samples.size() == (std::size_t(source.last_frame) + 1) * source.declared_weights;
            record.values["blend_shape_source_values_complete"] = complete;
            if (!complete) {
                problem(record,
                    {"blend_shape_source_incomplete",
                        "FF24 declares blendshape weights with a null original identity or value slot; no values were invented"});
                return true;
            }
            if (!document.blend_shape_weights ||
                document.blend_shape_weights->identifiers.size() != source.declared_weights ||
                document.blend_shape_weights->values.entries.size() != source.declared_weights) {
                failure = {"animation_blend_shape_projection_mismatch",
                    "Decoded independent weight tracks differ from the declared original source extent"};
                return false;
            }
            for (std::size_t channel = 0; channel < source.declared_weights; ++channel) {
                const auto *entry =
                    std::get_if<asset::AnimU16Scaled>(&document.blend_shape_weights->values.entries[channel]);
                if (!entry || entry->track.values.size() != std::size_t(source.last_frame) + 1) {
                    failure = {"animation_blend_shape_projection_mismatch",
                        "Decoded independent weights do not retain their original u16 frame rows"};
                    return false;
                }
                for (std::size_t frame = 0; frame <= source.last_frame; ++frame) {
                    if (entry->track.values[frame] != source.samples[frame * source.declared_weights + channel]) {
                        failure = {"animation_blend_shape_projection_mismatch",
                            "Decoded independent weight code differs from the original frame-major u16 value"};
                        return false;
                    }
                }
            }
            record.values["blend_shape_source_projection_verified"] = 1;
            return true;
        }
        bool model_blend_shape_values(const native::serialization::Memory &memory,
            std::size_t header,
            asset::ParseAuditRecord &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            native::ModelBlendShapes model;
            if (!native::read_model_blend_shapes(memory, header, model, failure, stop)) {
                return false;
            }
            record.values["model_blend_shape_descriptor_inspected"] = 1;
            record.values["model_blend_shape_descriptor_present"] = model.present;
            if (!model.present) {
                return true;
            }
            record.values["model_blend_shape_weight_identifiers_read"] = model.identifiers.size();
            record.values["model_blend_shape_target_count_declared"] = model.targets;
            record.values["model_blend_shape_mapping_rows_read"] = model.mappings.size();
            return true;
        }
        bool package_kind(std::uint32_t kind) {
            return kind == 56 || kind == 57 || kind == 58 || kind == 86 || kind == 87 || kind == 92 || kind == 116 ||
                kind == 225;
        }
        bool configuration_kind(std::uint32_t kind) {
            return kind == 60 || kind == 61 || kind == 65 || kind == 66 || kind == 163 || kind == 164 || kind == 220 ||
                kind == 221 || kind == 222;
        }
        /** @brief 记录原生选择字段的真实值，不为这些局部门控赋予未经核验的全局枚举含义。 */
        bool configuration_variants(const native::serialization::Memory &memory,
            std::size_t header,
            std::uint32_t kind,
            asset::ParseAuditRecord &record,
            diagnostics::Failure &failure) {
            if (kind == 56) {
                const auto &root = *memory.root_layout(kind).structured;
                const auto count_a_at = root.layout.at("count_a");
                const auto count_b_at = root.layout.at("count_b");
                const auto token_at = root.layout.at("class_label");
                native::ByteSpan fields;
                std::uint16_t count_a, count_b;
                std::uint32_t token;
                if (!memory.bytes(header, root.layout.size, fields, failure) ||
                    !native::model_geometry::u16(fields, count_a_at, count_a, failure) ||
                    !native::model_geometry::u16(fields, count_b_at, count_b, failure) ||
                    !native::u32(fields, token_at, token, failure)) {
                    return false;
                }
                record.values[std::format("native_countA_u16_0x{:02x}", count_a_at)] = count_a;
                record.values[std::format("native_countB_u16_0x{:02x}", count_b_at)] = count_b;
                record.values[std::format("native_token_u32_0x{:02x}", token_at)] = token;
                const auto &descriptor_slot = *root.child("descriptor");
                std::optional<std::size_t> descriptor;
                if (!memory.resolve(header + descriptor_slot.offset, descriptor_slot.stride, descriptor, failure)) {
                    return false;
                }
                record.values[std::format("native_descriptor_0x{:02x}_declared", descriptor_slot.offset)] =
                    descriptor.has_value();
                if (descriptor) {
                    const auto &layout = *descriptor_slot.element;
                    const auto &states = *layout.child("states");
                    const auto &aliases = *layout.child("aliases");
                    const auto descriptor_token = layout.layout.at("descriptor_label");
                    std::uint16_t first_count, second_count;
                    if (!memory.bytes(*descriptor, layout.layout.size, fields, failure) ||
                        !native::model_geometry::u16(fields, states.count_offset, first_count, failure) ||
                        !native::model_geometry::u16(fields, aliases.count_offset, second_count, failure) ||
                        !native::u32(fields, descriptor_token, token, failure)) {
                        return false;
                    }
                    record.values[std::format("native_descriptor_token_u32_0x{:02x}", descriptor_token)] = token;
                    record.values[std::format(
                        "native_descriptor_rows{}_u16_0x{:02x}", states.stride, states.count_offset)] = first_count;
                    record.values[std::format(
                        "native_descriptor_rows{}_u16_0x{:02x}", aliases.stride, aliases.count_offset)] = second_count;
                }
            } else if (kind == 225) {
                native::ByteSpan fields;
                std::uint32_t selector;
                if (!memory.bytes(header, memory.root_layout(kind).size, fields, failure) ||
                    !native::u32(fields, 8, selector, failure)) {
                    return false;
                }
                record.values["native_node_selector_u32_0x08"] = selector;
            } else if (kind == 60) {
                const auto &layout = *memory.root_layout(kind).structured;
                const auto &models = *layout.child("world_models");
                const auto blueprint_selector = layout.layout.at("blueprint_selector");
                const auto runtime_mode_selector = layout.layout.at("runtime_mode_selector");
                native::ByteSpan fields;
                std::uint32_t count;
                if (!memory.bytes(header, layout.layout.size, fields, failure) ||
                    !native::u32(fields, models.count_offset, count, failure)) {
                    return false;
                }
                record.values[std::format("native_selector_0x{:x}", blueprint_selector)] = fields[blueprint_selector];
                record.values[std::format("native_selector_0x{:x}", runtime_mode_selector)] =
                    fields[runtime_mode_selector];
                record.values[std::format("native_model_rows_0x{:x}", models.count_offset)] = count;
            } else if (kind == 65) {
                const auto &layout = *memory.root_layout(kind).structured;
                const auto &array = *layout.child("groups");
                const auto &embedded = *layout.child("inline_group");
                const auto &group_layout = *array.element;
                const auto group_key = group_layout.layout.at("key");
                const auto &characters_array = *group_layout.child("characters");
                const auto &distribution = *group_layout.child("distribution");
                const auto distribution_count = group_layout.layout.at("distribution_count");
                native::ByteSpan fields;
                std::uint32_t count;
                if (!memory.bytes(header, layout.layout.size, fields, failure) ||
                    !native::u32(fields, array.count_offset, count, failure)) {
                    return false;
                }
                if (count > 100000) {
                    failure = {"resource_limit", "AIType65 group array exceeds 100000 original rows"};
                    return false;
                }
                record.values[std::format("native_group_count_u32_0x{:02x}", array.count_offset)] = count;
                std::optional<std::size_t> groups;
                if (!memory.resolve(header + array.offset, std::size_t(count) * array.stride, groups, failure)) {
                    return false;
                }
                record.values[std::format("native_group_storage_0x{:02x}_present", array.offset)] = groups.has_value();
                const auto group = [&](std::size_t at, std::string_view prefix) {
                    native::ByteSpan data;
                    std::uint32_t key, characters, cdf_count, extent;
                    if (!memory.bytes(at, group_layout.layout.size, data, failure) ||
                        !native::u32(data, group_key, key, failure) ||
                        !native::u32(data, characters_array.count_offset, characters, failure) ||
                        !native::u32(data, distribution_count, cdf_count, failure) ||
                        !native::u32(data, distribution.count_offset, extent, failure)) {
                        return false;
                    }
                    std::optional<std::size_t> cdf;
                    if (!memory.resolve(
                            at + distribution.offset, std::size_t(extent) * distribution.stride, cdf, failure)) {
                        return false;
                    }
                    record.values[std::format("{}_key_u32_0x{:02x}", prefix, group_key)] = key;
                    record.values[std::format("{}_characters_u32_0x{:02x}", prefix, characters_array.count_offset)] =
                        characters;
                    record.values[std::format("{}_cdf_count_u32_0x{:02x}", prefix, distribution_count)] = cdf_count;
                    record.values[std::format("{}_cdf_storage_0x{:02x}_present", prefix, distribution.offset)] =
                        cdf.has_value();
                    record.values["native_character_groups_observed"] += 1;
                    record.values["native_character_groups_cdf_enabled"] += cdf.has_value() && cdf_count != 0;
                    return true;
                };
                if (!group(header + embedded.offset, std::format("native_inline_group_0x{:02x}", embedded.offset))) {
                    return false;
                }
                for (std::uint32_t index = 0; groups && index < count; ++index) {
                    if (!group(*groups + std::size_t(index) * array.stride,
                            std::format("native_array_group[{}]", index))) {
                        return false;
                    }
                }
            } else if (kind == 164) {
                native::ByteSpan fields;
                const auto &layout = memory.root_layout(kind).structured->layout;
                if (!memory.bytes(header, layout.size, fields, failure)) {
                    return false;
                }
                const auto offset = layout.at("runtime_mode_selector");
                record.values[std::format("native_selector_0x{:x}", offset)] = fields[offset];
            } else if (kind == 61) {
                const auto &weapon = *memory.root_layout(kind).structured;
                const auto &field = *weapon.child("definition");
                const auto &layout = field.element->layout;
                std::optional<std::size_t> definition;
                if (!memory.resolve(header + field.offset, layout.size, definition, failure)) {
                    return false;
                }
                record.values["weapon_definition_declared"] = definition.has_value();
                if (definition) {
                    for (const auto name : {"selector_2b94", "selector_2b95", "selector_2b96"}) {
                        const auto offset = layout.at(name);
                        native::ByteSpan wire;
                        if (!memory.bytes(*definition + offset, 1, wire, failure)) {
                            return false;
                        }
                        record.values[std::format("native_WeaponDef_selector_0x{:x}", offset)] = wire.front();
                    }
                }
            }
            return true;
        }
    }

    bool parse_audit(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const std::filesystem::path &path,
        const asset::ParseAuditOptions &options,
        const native::CdnStore &cdn,
        asset::SourceParseAudit &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references) {
        std::string reference_revision;
        if (references && !references->reference_revision(reference_revision, failure)) {
            return false;
        }
        std::shared_ptr<const PreparedIndex> indexed;
        if (!prepare_index(cpu_cache, installation, path, indexed, failure, stop)) {
            return false;
        }
        asset::SourceParseAudit result;
        static_cast<asset::SourceReceipt &>(result) = indexed->facts;
        auto lease = std::make_shared<ContentLease>();
        lease->sources.push_back(indexed->facts.lease);
        const auto &directory = *indexed->source->input->directory;
        auto &audit = result.audit;
        audit.declared = directory.entries.size();
        audit.consumed_bytes = indexed->records.consumed;
        audit.walked = std::ranges::count_if(indexed->records.assets, [](const auto &asset) {
            return asset.walked;
        });
        audit.structure_complete = indexed->facts.index_complete;
        audit.state_gap = indexed->records.diagnostic.has_value();
        audit.records.reserve(directory.entries.size());
        std::optional<std::size_t> last;
        for (std::size_t ordinal = 0; ordinal < directory.entries.size(); ++ordinal) {
            const auto type = std::format("native:24:{:08x}", directory.entries[ordinal].kind);
            const bool selected =
                options.types.empty() || std::ranges::find(options.types, type) != options.types.end();
            if (selected && !options.structure_only && indexed->records.assets[ordinal].walked &&
                (!options.asset_limit || *options.asset_limit)) {
                last = ordinal;
            }
        }
        // 全量内容审计保留整份主来源，后续同源候选复用此 Memory，不为依赖再读一次正文。
        if (last && !options.asset_limit && indexed->facts.index_complete) {
            last = directory.entries.size() - 1;
        }
        compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, failure, stop)) {
            return false;
        }
        std::optional<native::serialization::Memory> memory;
        std::optional<diagnostics::Failure> memory_failure;
        if (last) {
            auto reader = std::make_shared<native::Reader>(indexed->source->lease->file,
                indexed->source->lease->patch,
                decoder,
                cpu_cache->budget(),
                stop,
                false,
                indexed->source->input);
            native::serialization::Memory records;
            diagnostics::Failure content_failure;
            if (!reader->initialize(failure)) {
                return false;
            }
            if (native::serialization::read(reader, directory, *last, records, content_failure, stop)) {
                memory = std::move(records);
            } else if (content_failure.kind == diagnostics::FailureKind::cancelled ||
                content_failure.code == "source_changed") {
                failure = std::move(content_failure);
                return false;
            } else {
                memory_failure = std::move(content_failure);
            }
        }
        std::shared_ptr<native::Streams> streams;
        Dependencies dependencies(cpu_cache, installation, references, decoder, stop);
        std::vector<std::shared_ptr<const LoadedSource>> borrowed_model_sources;
        const native::ModelAuditStreams model_stream =
            [&](std::uint64_t key, std::size_t size, native::StreamData &value, diagnostics::Failure &stream_failure) {
            if (!streams) {
                native::Streams opened;
                if (!native::Streams::open(installation.dependency_root, opened, stream_failure, stop)) {
                    return false;
                }
                streams = std::make_shared<native::Streams>(std::move(opened));
            }
            return streams->read(key, size, decoder, value, stream_failure, stop);
        };
        const auto extract =
            [&](std::uint64_t key, std::size_t, native::StreamData &value, diagnostics::Failure &stream_failure) {
            if (!streams) {
                native::Streams opened;
                if (!native::Streams::open(installation.dependency_root, opened, stream_failure, stop)) {
                    return false;
                }
                streams = std::make_shared<native::Streams>(std::move(opened));
            }
            std::size_t size;
            if (!streams->resource_size(key, size, stream_failure, stop)) {
                return false;
            }
            if (streams->read(key, size, decoder, value, stream_failure, stop)) {
                return true;
            }
            if (stream_failure.code != "missing_stream" && stream_failure.code != "missing_cdn") {
                return false;
            }
            native::CdnData available;
            if (!cdn.read_available_image(
                    *streams, installation.dependency_root, key, size, decoder, available, stream_failure, stop, {})) {
                return false;
            }
            if (available.lease) {
                lease->caches.push_back(std::move(available.lease));
            }
            value = std::move(available.data);
            return true;
        };
        std::map<std::pair<std::uint32_t, std::uint64_t>, AuditCandidates> candidate_cache;
        std::map<std::string, asset::AssetRef> verified_candidates;
        std::map<std::string, std::size_t> primary_candidate_headers;
        std::optional<catalog::CatalogStatus> candidate_catalog_status;
        const auto candidates = [&](std::uint32_t kind,
                                    std::uint64_t raw,
                                    const AuditCandidates *&value,
                                    diagnostics::Failure &candidate_failure) {
            const auto key = raw & 0x7fffffffffffffffull;
            const auto [entry, inserted] = candidate_cache.try_emplace(std::pair{kind, key});
            auto &found = entry->second;
            value = &found;
            if (!inserted) {
                return true;
            }
            if (!references) {
                found.query_diagnostic = asset::DataDiagnostic{"dependency_index_pending",
                    "FF24 reference candidates require a frozen catalog reference snapshot"};
                return true;
            }
            catalog::CatalogQuery query;
            query.type_ids = {std::format("native:24:{:08x}", kind)};
            query.name_key = catalog::NameKeyFilter{"native:24:asset", std::format("{:016x}", key), 63};
            query.limit = 500;
            query.include_summary = !candidate_catalog_status.has_value();
            std::set<std::string> registered;
            do {
                if (stop.stop_requested()) {
                    candidate_failure = diagnostics::cancellation_failure();
                    return false;
                }
                catalog::CatalogPage page;
                diagnostics::Failure query_failure;
                if (!references->query(page, query_failure, query)) {
                    if (query_failure.kind == diagnostics::FailureKind::cancelled ||
                        query_failure.code == "source_changed") {
                        candidate_failure = std::move(query_failure);
                        return false;
                    }
                    found.query_diagnostic = asset::DataDiagnostic{query_failure.code, query_failure.message};
                    break;
                }
                if (query.include_summary) {
                    candidate_catalog_status = page.status;
                    query.include_summary = false;
                }
                for (const auto &candidate : page.entries) {
                    Occurrence selected;
                    if (!occurrence(candidate.ref, selected, candidate_failure)) {
                        return false;
                    }
                    if (selected.kind != kind || (selected.key & 0x7fffffffffffffffull) != key) {
                        candidate_failure = {
                            "source_changed", "FF24 frozen reference query returned another native identity"};
                        return false;
                    }
                    if (!(selected.key >> 63) && registered.insert(candidate.ref.asset_id).second) {
                        found.definitions.push_back({candidate.ref, {}});
                    }
                }
                query.cursor = page.next_cursor;
                if (!query.cursor) {
                    found.query_complete = true;
                }
            } while (query.cursor);
            // 每个真实定义分别校验，不以首个可读定义消除多个登记来源的歧义。
            for (auto &candidate : found.definitions) {
                diagnostics::Failure validation_failure;
                const bool validated = [&] {
                    if (verified_candidates.contains(candidate.ref.asset_id)) {
                        return true;
                    }
                    if (memory && io::path_key(candidate.ref.source_path) == io::path_key(indexed->facts.path) &&
                        last && candidate.ref.ordinal <= *last) {
                        catalog::CatalogEntry current;
                        if (!references->asset(candidate.ref.asset_id, current, validation_failure)) {
                            return false;
                        }
                        if (current.ref != candidate.ref || candidate.ref.identity != indexed->facts.identity ||
                            candidate.ref.adapter_revision != indexed->facts.adapter_revision ||
                            candidate.ref.reader_revision != indexed->facts.reader_revision ||
                            candidate.ref.source_revision != indexed->facts.input_sha256 ||
                            (candidate.ref.source_observation &&
                                candidate.ref.source_observation != indexed->facts.observation_key) ||
                            candidate.ref.ordinal >= directory.entries.size() ||
                            directory.entries[candidate.ref.ordinal].kind != kind) {
                            validation_failure = {
                                "source_changed", "FF24 candidate differs from the retained physical source"};
                            return false;
                        }
                        Occurrence selected;
                        std::size_t candidate_header;
                        if (!occurrence(candidate.ref, selected, validation_failure) ||
                            !record_header(*memory, selected, candidate_header, validation_failure)) {
                            return false;
                        }
                        primary_candidate_headers.emplace(candidate.ref.asset_id, candidate_header);
                        return true;
                    }
                    ResolvedRecord resolved;
                    return dependencies.read_candidate(candidate.ref, resolved, validation_failure);
                }();
                if (!validated) {
                    if (validation_failure.kind == diagnostics::FailureKind::cancelled ||
                        validation_failure.code == "source_changed") {
                        candidate_failure = std::move(validation_failure);
                        return false;
                    }
                    candidate.diagnostic = asset::DataDiagnostic{validation_failure.code, validation_failure.message};
                } else {
                    verified_candidates.try_emplace(candidate.ref.asset_id, candidate.ref);
                }
            }
            return true;
        };
        const native::ModelAuditDependency model_dependency = [&](std::uint32_t kind,
                                                                  std::uint64_t key,
                                                                  native::ModelAuditSource &value,
                                                                  diagnostics::Failure &dependency_failure) {
            const AuditCandidates *found;
            if (!candidates(kind, key, found, dependency_failure)) {
                return false;
            }
            if (found->query_diagnostic) {
                dependency_failure = {found->query_diagnostic->code, found->query_diagnostic->message};
                return false;
            }
            if (found->definitions.size() != 1) {
                dependency_failure = {found->definitions.empty() ? "missing_dependency" : "ambiguous_dependency",
                    std::format("FF24 kind {} / raw 0x{:016x} has {} registered real definitions",
                        kind,
                        key,
                        found->definitions.size())};
                return false;
            }
            const auto &candidate = found->definitions.front();
            if (candidate.diagnostic) {
                dependency_failure = {candidate.diagnostic->code, candidate.diagnostic->message};
                return false;
            }
            if (const auto primary = primary_candidate_headers.find(candidate.ref.asset_id);
                primary != primary_candidate_headers.end()) {
                value = {&*memory, primary->second};
                return true;
            }
            ResolvedRecord resolved;
            if (!dependencies.read_candidate(candidate.ref, resolved, dependency_failure)) {
                return false;
            }
            value = {&resolved.source->records, resolved.header};
            borrowed_model_sources.push_back(std::move(resolved.source));
            return true;
        };
        const auto reference_values = [&](const std::vector<native::AnimationReference> &edges,
                                          asset::ParseAuditRecord &row,
                                          diagnostics::Failure &reference_failure) {
            row.values["references_declared"] = edges.size();
            std::set<std::pair<std::uint32_t, std::uint64_t>> raw_keys;
            std::set<std::string> registered, usable;
            for (const auto &edge : edges) {
                ++row.values[std::format("references_kind_{}", edge.kind)];
                ++row.values[edge.key >> 63 ? "references_raw_key_high_bit" : "references_raw_key_clear_high_bit"];
                ++row.values[std::format("reference_raw_kind_{}_{:016x}", edge.kind, edge.key)];
                raw_keys.emplace(edge.kind, edge.key);
                const AuditCandidates *found;
                if (!candidates(edge.kind, edge.key, found, reference_failure)) {
                    return false;
                }
                const auto context =
                    std::format("{} (kind {}, raw 0x{:016x}, header {})", edge.field, edge.kind, edge.key, edge.header);
                row.values["registered_real_candidate_instances_observed"] += found->definitions.size();
                ++row.values[found->query_complete ? "references_catalog_query_complete"
                                                   : "references_catalog_query_unresolved"];
                if (found->query_diagnostic) {
                    problem(row,
                        {found->query_diagnostic->code,
                            localization::Text(context + ": ") + found->query_diagnostic->message},
                        true);
                }
                if (found->definitions.empty() && found->query_complete) {
                    const bool complete = candidate_catalog_status && candidate_catalog_status->generation &&
                        candidate_catalog_status->complete && !candidate_catalog_status->source_errors &&
                        candidate_catalog_status->freshness != "changed";
                    ++row.values[complete ? "references_missing" : "references_no_registered_real_in_partial_catalog"];
                    problem(row,
                        {complete ? "missing_dependency" : "dependency_index_incomplete",
                            context + ": no registered real definition was found in the frozen catalog"},
                        true);
                }
                if (found->definitions.size() > 1) {
                    ++row.values["references_ambiguous"];
                    problem(row,
                        {"ambiguous_dependency",
                            context +
                                std::format(
                                    ": {} registered real definitions; the source declaration does not select one",
                                    found->definitions.size())},
                        true);
                }
                std::size_t valid = 0;
                for (const auto &candidate : found->definitions) {
                    registered.insert(candidate.ref.asset_id);
                    if (candidate.diagnostic) {
                        ++row.values["registered_real_candidate_instances_invalid"];
                        problem(row,
                            {candidate.diagnostic->code,
                                localization::Text(context +
                                    std::format("; candidate {} / source {} / ordinal {}: ",
                                        candidate.ref.asset_id,
                                        candidate.ref.source_id,
                                        candidate.ref.ordinal)) +
                                    candidate.diagnostic->message},
                            true);
                    } else {
                        ++valid;
                        usable.insert(candidate.ref.asset_id);
                    }
                }
                row.values["registered_real_candidate_instances_verified"] += valid;
                if (!found->definitions.empty() && !valid) {
                    ++row.values["references_all_candidates_unusable"];
                }
            }
            row.values["reference_distinct_raw_full_keys"] = raw_keys.size();
            row.values["registered_real_candidates_unique_observed"] = registered.size();
            row.values["registered_real_candidates_unique_verified"] = usable.size();
            return true;
        };
        std::map<std::pair<std::uint32_t, std::size_t>, asset::ParseAuditRecord> decoded;
        std::size_t attempted = 0;
        for (std::size_t ordinal = 0; ordinal < directory.entries.size(); ++ordinal) {
            borrowed_model_sources.clear();
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto kind = directory.entries[ordinal].kind;
            const auto &indexed_asset = indexed->records.assets[ordinal];
            asset::ParseAuditRecord row;
            row.ordinal = ordinal;
            row.native_key = indexed_asset.key.value_or(0);
            row.values["native_key_known"] = indexed_asset.key.has_value();
            row.type_id = std::format("native:24:{:08x}", kind);
            row.structure_verified = indexed_asset.walked;
            row.header_bytes =
                indexed_asset.walked && kind < types.size() ? indexed->source->input->layouts->roots[kind].size : 0;
            if (indexed_asset.origin) {
                row.values["header_body_origin"] = *indexed_asset.origin;
            }
            if (!indexed_asset.walked) {
                row.checker = "not_walked";
                if (indexed->records.diagnostic) {
                    const auto &diagnostic = *indexed->records.diagnostic;
                    row.diagnostics.push_back({diagnostic.code, diagnostic.message});
                }
            } else if (options.structure_only) {
                row.status = "structure_only";
                row.checker = "native_structure_requested";
            } else if (!options.types.empty() && std::ranges::find(options.types, row.type_id) == options.types.end()) {
                row.checker = "content_not_selected";
            } else if (options.asset_limit &&
                (!*options.asset_limit || (memory_failure && attempted >= *options.asset_limit))) {
                row.checker = "content_limit_reached";
            } else if (memory_failure) {
                row.status = status(memory_failure->code);
                row.checker = "native_content_prefix";
                row.diagnostics.push_back({memory_failure->code, memory_failure->message});
                ++attempted;
            } else {
                std::optional<std::size_t> header;
                diagnostics::Failure content_failure;
                const bool read = [&] {
                    if (!memory ||
                        !memory->resolve_asset(memory->table + ordinal * 16 + 8,
                            kind,
                            memory->root_layout(kind).size,
                            header,
                            content_failure)) {
                        return false;
                    }
                    if (!header) {
                        row.status = "structure_only";
                        row.checker = "null_directory_record";
                        return true;
                    }
                    const auto cache_key = std::pair{kind, *header};
                    if (const auto found = decoded.find(cache_key); found != decoded.end()) {
                        const auto original_key = row.native_key;
                        const auto origin = indexed_asset.origin;
                        row = found->second;
                        row.ordinal = ordinal;
                        row.native_key = original_key;
                        row.values["reused_alias"] = 1;
                        if (origin) {
                            row.values["header_body_origin"] = *origin;
                        }
                        return true;
                    }
                    if (options.asset_limit && attempted >= *options.asset_limit) {
                        row.checker = "content_limit_reached";
                        return true;
                    }
                    ++attempted;
                    row.status = "complete";
                    if (kind == 0) {
                        row.checker = "physics_library_tag0_declared_fields";
                        native::physics_library::Library library;
                        if (!native::physics_library::read_record(*memory, *header, library, content_failure, stop)) {
                            return false;
                        }
                        row.values["material_selector"] = library.selectors[0];
                        row.values["body_quality_selector"] = library.selectors[1];
                        row.values["motion_properties_selector"] = library.selectors[2];
                        row.values["reflection_type_selector"] = library.selectors[3];
                        row.values["payload_bytes"] = library.payload_bytes;
                        row.values["record_count"] = library.entries.size();
                        row.values["type_reference_count"] = library.type_references.size();
                        row.values["tag0_types"] = library.source.types.size() - 1;
                        row.values["tag0_items"] = library.source.items.size() - 1;
                        row.values["tag0_patches"] = library.source.patches.size();
                        row.values["padding_bytes"] = library.padding_bytes;
                        row.values["initialization_bytes"] = library.initialization_bytes;
                        row.values["unparsed_bytes"] = library.unparsed_bytes;
                        row.values["referenced_objects"] = library.objects.size();
                        if (library.unparsed_bytes) {
                            row.status = "partial";
                        }
                    } else if (kind == 7) {
                        row.checker = "animation_original_curves_root_tracks_events";
                        const native::serialization::Memory *animation_memory = &*memory;
                        std::size_t animation_header = *header;
                        native::ModelAuditSource resolved;
                        if (row.native_key >> 63) {
                            if (!model_dependency(kind, row.native_key, resolved, content_failure)) {
                                return false;
                            }
                            animation_memory = resolved.memory;
                            animation_header = resolved.header;
                            row.values["placeholder_resolved"] = 1;
                        }
                        asset::AnimationData animation;
                        if (!animation_variants(*animation_memory, animation_header, row, content_failure)) {
                            return false;
                        }
                        row.values["source_curve_decode_attempted"] = 1;
                        if (!native::animation(
                                *animation_memory, animation_header, extract, animation, content_failure, stop)) {
                            return false;
                        }
                        row.values["source_curve_decode_returned"] = 1;
                        animation_values(row, animation.animation);
                        if (!blend_shape_source_values(
                                *animation_memory, animation_header, animation.animation, row, content_failure, stop)) {
                            return false;
                        }
                    } else if (kind == 8 || kind == 9) {
                        if (!native::audit_model(
                                *memory, kind, *header, row, content_failure, stop, model_dependency, model_stream)) {
                            return false;
                        }
                        if (kind == 9) {
                            const native::serialization::Memory *model_memory = &*memory;
                            std::size_t model_header = *header;
                            native::ModelAuditSource resolved;
                            if (row.native_key >> 63) {
                                if (!model_dependency(kind, row.native_key, resolved, content_failure)) {
                                    return false;
                                }
                                model_memory = resolved.memory;
                                model_header = resolved.header;
                            }
                            if (!model_blend_shape_values(*model_memory, model_header, row, content_failure, stop)) {
                                return false;
                            }
                        }
                    } else if (kind == 102 || kind == 103 || kind == 110) {
                        if (!native::audit_model_auxiliary(
                                *memory, kind, *header, row, content_failure, stop, model_dependency)) {
                            return false;
                        }
                    } else if (kind == 106) {
                        row.checker = "animation_curve_original_header_points";
                        native::AnimationCurve curve;
                        if (!native::read_animation_curve(*memory, *header, curve, content_failure, stop)) {
                            return false;
                        }
                        row.values["points"] = curve.points.size();
                        row.values["interpolation_byte"] = curve.interpolation;
                        bool increasing = true;
                        for (std::size_t index = 1; index < curve.points.size(); ++index) {
                            const auto previous = curve.points[index - 1].x;
                            const auto current = curve.points[index].x;
                            row.values["equal_adjacent_abscissae"] += previous == current;
                            row.values["descending_adjacent_abscissae"] += previous > current;
                            increasing = increasing && previous < current;
                        }
                        row.values["abscissae_strictly_increasing"] = increasing;
                    } else if (package_kind(kind) || configuration_kind(kind)) {
                        row.checker = kind == 56 ? "animation_class_native_header_and_conditional_vfx_references"
                            : package_kind(kind) ? "animation_package_native_typed_references"
                                                 : "configuration_native_fields_and_typed_references";
                        std::vector<native::AnimationReference> edges;
                        if (!configuration_fields(*memory, *header, kind, edges, content_failure, stop) ||
                            !configuration_variants(*memory, *header, kind, row, content_failure) ||
                            !reference_values(edges, row, content_failure)) {
                            return false;
                        }
                        if (!(row.native_key >> 63)) {
                            std::vector<ConfigurationScriptString> tokens;
                            if (!configuration_scriptstrings(*memory, *header, kind, tokens, content_failure, stop)) {
                                return false;
                            }
                            row.values["scriptstring_slots"] = tokens.size();
                            std::set<std::uint32_t> token_indices;
                            for (const auto &token : tokens) {
                                token_indices.insert(token.index);
                                row.values["scriptstring_zero_indices"] += token.index == 0;
                                row.values["scriptstring_source_null_slots"] += token.table_index_valid && !token.text;
                                row.values["scriptstring_decoded_slots"] +=
                                    token.table_index_valid && token.text.has_value();
                                row.values["scriptstring_undecoded_slots"] += !token.table_index_valid;
                                if (token.consumer_property) {
                                    ++row.values["scriptstring_consumer_fields_declared"];
                                    ++row.values["scriptstring_consumer_fields_unverified"];
                                }
                            }
                            row.values["scriptstring_unique_indices"] = token_indices.size();
                            if (row.values["scriptstring_undecoded_slots"]) {
                                problem(row,
                                    {"invalid_scriptstring_index",
                                        "Native configuration ScriptString slots exceed the original source-order table; valid NULL table entries are preserved"});
                            }
                        }
                        if (row.native_key >> 63) {
                            row.values["configuration_reference_only"] = 1;
                            problem(row,
                                {"configuration_reference_only",
                                    "This configuration header is reference-only; null local arrays do not establish an empty real definition"},
                                true);
                        }
                        if (kind == 116 && !(row.native_key >> 63)) {
                            native::BlendSpace blend;
                            if (!native::read_blend_space(*memory, *header, blend, content_failure, stop)) {
                                return false;
                            }
                            row.checker = "blend_space_original_header_children_indices";
                            row.values["blend_space_original_children"] = blend.children.size();
                            row.values["blend_space_original_u32_indices"] = blend.triangle_indices.size();
                            row.values["blend_space_original_triangles"] = blend.triangle_indices.size() / 3;
                            row.values["blend_space_dimensions"] = blend.one_dimensional ? 1 : 2;
                            row.values["blend_space_recursive_children"] = blend.recursive;
                        }
                    } else if (kind == 47 || kind == 48 || kind == 215 || kind == 216) {
                        row.checker = "map_entities_original_structure";
                        row.values["scriptstring_slots"] = directory.scriptstring_slots.size();
                        row.values["reference_only"] = row.native_key >> 63;
                        if (kind == 47 || kind == 48) {
                            native::ByteSpan root;
                            if (!memory->bytes(*header, memory->root_layout(kind).size, root, content_failure)) {
                                return false;
                            }
                            if (kind == 47) {
                                for (const auto [offset, label] : {std::pair{184, "compiled_rows_56"},
                                         std::pair{200, "compiled_group_count"},
                                         std::pair{1904, "compiled_rows_40"}}) {
                                    row.values[label] =
                                        std::uint16_t(root[offset]) | (std::uint16_t(root[offset + 1]) << 8);
                                }
                            } else {
                                std::uint32_t count;
                                if (!native::u32(root, 16, count, content_failure)) {
                                    return false;
                                }
                                row.values["partition_rows_12"] = count;
                            }
                        }
                    } else {
                        row.checker = "native_structure_and_original_payload";
                        row.status = "raw_only";
                    }
                    decoded.emplace(cache_key, row);
                    return true;
                }();
                if (!read) {
                    if (content_failure.kind == diagnostics::FailureKind::cancelled ||
                        content_failure.code == "source_changed") {
                        failure = std::move(content_failure);
                        return false;
                    }
                    row.status = status(content_failure.code);
                    row.diagnostics.push_back({content_failure.code, content_failure.message});
                }
            }
            audit.records.push_back(std::move(row));
        }
        if (references) {
            std::string revision;
            if (!references->reference_revision(revision, failure)) {
                return false;
            }
            if (revision != reference_revision) {
                failure = {"source_changed", "FF24 frozen reference view changed during parse audit"};
                return false;
            }
        }
        for (const auto &[id, candidate] : verified_candidates) {
            result.dependencies.push_back(candidate);
        }
        for (const auto &[id, observed] : dependencies.observations()) {
            if (!verified_candidates.contains(observed.ref.asset_id)) {
                result.dependencies.push_back(observed.ref);
            }
            if (!source_components(result, observed.receipt, failure)) {
                return false;
            }
            lease->sources.push_back(observed.receipt.lease);
        }
        lease->streams = std::move(streams);
        if (!stream_components(result, *lease, failure) || !lease->verify(failure)) {
            return false;
        }
        result.lease = std::move(lease);
        output = std::move(result);
        return true;
    }
}
