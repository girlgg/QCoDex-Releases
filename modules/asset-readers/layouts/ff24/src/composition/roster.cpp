#include <qcodex/localization/message.hpp>
// Names label identities; they do not select models or establish native ownership.
#include "roster.hpp"
#include "../catalog/types.hpp"
#include "../name_rules.hpp"
#include "../native/serialization/structured_layouts.hpp"
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <charconv>
#include <format>
#include <system_error>
namespace qcodex::asset_readers::ff24::roster {
    std::string folded(std::string value) {
        for (auto &c : value) {
            if (c >= 'A' && c <= 'Z') {
                c = char(c + 32);
            }
        }
        return value;
    }
    std::uint64_t name_hash(std::string_view value) {
        std::uint64_t hash = 0x47f5817a5ef961ba;
        for (unsigned char c : value) {
            if (c == '\\') {
                c = '/';
            } else if (c >= 'A' && c <= 'Z') {
                c += 32;
            }
            hash = (hash ^ c) * 0x100000001b3;
        }
        return hash & mask;
    }
    bool entries(const catalog::ReadSession &view,
        std::uint32_t kind,
        std::vector<catalog::CatalogEntry> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        std::optional<catalog::NameKeyFilter> key_filter) {
        catalog::CatalogQuery query;
        query.type_ids = {std::format("native:24:{:08x}", kind)};
        query.name_key = std::move(key_filter);
        query.limit = 500;
        std::vector<catalog::CatalogEntry> out;
        std::optional<std::uint64_t> generation;
        do {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            catalog::CatalogPage page;
            if (!view.query(page, operation_failure, query)) {
                return false;
            }
            if (generation && *generation != page.status.generation) {
                operation_failure = diagnostics::Failure{"catalog_changed",
                    qcodex::localization::message("message.roster.iw_ff24_roster_directory_changed_during_reading")};
                return false;
            }
            generation = page.status.generation;
            for (auto &value : page.entries) {
                out.push_back(std::move(value));
            }
            query.cursor = page.next_cursor;
        } while (query.cursor);
        operation_output = std::move(out);
        return true;
    }
    bool key(const Memory &records,
        std::size_t at,
        std::uint32_t kind,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure) {
        if (kind >= catalog_detail::types.size()) {
            operation_failure = diagnostics::Failure{"invalid_identity", "Unknown IW FF24 roster kind"};
            return false;
        }
        const auto &type = records.root_layout(kind);
        if (type.key_offset) {
            qcodex::asset_readers::ff24::native::ByteSpan read_1;
            if (!records.bytes(at + *type.key_offset, 8, read_1, operation_failure)) {
                return false;
            }
            std::uint64_t read_2;
            if (!native::u64(std::move(read_1), 0, read_2, operation_failure)) {
                return false;
            }
            operation_output = read_2 & mask;
            return true;
        }
        if (type.fixed_key) {
            operation_output = *type.fixed_key & mask;
            return true;
        }
        operation_failure = diagnostics::Failure{"invalid_identity",
            qcodex::localization::message("message.roster.iw_ff24_roster_record_has_no_native_identity")};
        return false;
    }
    bool direct_name(const Memory &records,
        std::size_t slot,
        std::optional<std::string> &operation_output,
        diagnostics::Failure &operation_failure) {
        std::optional<std::size_t> at;
        if (!records.resolve(slot, 1, at, operation_failure)) {
            return false;
        }
        if (!at) {
            operation_output = std::optional<std::string>{};
            return true;
        }
        std::string text;
        bool terminated;
        if (!records.text(*at, std::size_t((1 << 20) + 1), text, terminated, operation_failure)) {
            return false;
        }
        if (!terminated) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.roster.iw_ff24_roster_name_is_unterminated_or_exceeds_the_length_limit")};
            return false;
        }
        if (!io::valid_utf8(text)) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.roster.iw_ff24_asset_name_is_not_utf_8")};
            return false;
        }
        operation_output = std::move(text);
        return true;
    }
    bool Names::open(
        const Memory &records, Names &operation_output, diagnostics::Failure &operation_failure, std::stop_token stop) {
        Names result;
        for (const auto &text : records.strings) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto hash = name_hash(text);
            const auto [at, inserted] = result.values.try_emplace(hash, text);
            if (!inserted && at->second != std::optional{text}) {
                at->second.reset();
            }
        }
        operation_output = std::move(result);
        return true;
    }
    std::optional<std::string> Names::get(std::uint64_t value) const {
        const auto at = values.find(value & mask);
        return at == values.end() ? std::nullopt : at->second;
    }
    bool localization_key(const catalog_detail::LoadedSource &source,
        const asset::AssetRef &ref,
        std::uint64_t &output,
        diagnostics::Failure &failure) {
        std::size_t header;
        if (!source.header(ref, header, failure)) {
            return false;
        }
        output = 0;
        if (ref.type_id == "native:24:0000003d") {
            std::optional<std::string> token;
            if (!direct_name(source.records, header + 0x40, token, failure)) {
                return false;
            }
            if (token && !token->empty()) {
                output = name_rules::hash(*token);
            }
            return true;
        }
        if (ref.type_id == "native:24:000000de") {
            const auto &skin = source.records.root_layout(222).structured->layout;
            native::ByteSpan bytes;
            return source.records.bytes(header, skin.size, bytes, failure) &&
                native::u64(bytes, skin.at("display_key"), output, failure);
        }
        if (ref.type_id != "native:24:000000dd") {
            failure = {"unsupported_names", "This FF24 type has no declared localized name binding"};
            return false;
        }
        const auto &actor = *source.records.root_layout(221).structured;
        const auto &skins = *actor.child("skins");
        const auto &slot = *skins.element->child("skin");
        const auto &skin_layout = source.records.root_layout(slot.kind).structured->layout;
        native::ByteSpan bytes;
        std::uint64_t selected;
        if (!source.records.bytes(header, actor.layout.size, bytes, failure) ||
            !native::u64(bytes, actor.layout.at("default_skin_key"), selected, failure)) {
            return false;
        }
        const auto count = iw_fastfile::data_word(bytes.subspan(skins.count_offset, skins.count_width));
        if (count > 4096) {
            failure = {"invalid_content", "FF24 operator skin selection count exceeds its native limit"};
            return false;
        }
        std::optional<std::size_t> array;
        if (!source.records.resolve(
                header + skins.offset, static_cast<std::size_t>(count) * skins.stride, array, failure)) {
            return false;
        }
        if (count && !array) {
            failure = {"input_missing", "FF24 operator has no declared skin selection array"};
            return false;
        }
        std::size_t matches = 0;
        for (std::size_t index = 0; array && index < count; ++index) {
            std::optional<std::size_t> skin;
            if (!source.records.resolve_asset(
                    *array + index * skins.stride + slot.offset, slot.kind, skin_layout.size, skin, failure)) {
                return false;
            }
            if (!skin) {
                continue;
            }
            std::uint64_t identity;
            if (!key(source.records, *skin, slot.kind, identity, failure)) {
                return false;
            }
            if (selected && identity == (selected & mask)) {
                if (!source.records.bytes(*skin, skin_layout.size, bytes, failure) ||
                    !native::u64(bytes, skin_layout.at("display_key"), output, failure)) {
                    return false;
                }
                ++matches;
            }
        }
        if (matches != 1) {
            output = 0;
        }
        return true;
    }
    bool display_names(const catalog_detail::LoadedSource &source,
        std::span<const asset::DisplayNameTarget> targets,
        const roster_names::Tables &labels,
        asset::SourceDisplayNames &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        Names names;
        if (!Names::open(source.records, names, failure, stop)) {
            return false;
        }
        asset::SourceDisplayNames result;
        for (const auto &target : targets) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto &ref = target.asset;
            std::size_t header;
            if (!source.header(ref, header, failure)) {
                return false;
            }
            asset::OccurrenceDisplayNames entry;
            entry.asset = ref;
            std::optional<std::string> name;
            if (ref.type_id == "native:24:000000dd") {
                std::uint64_t identity;
                if (!key(source.records, header, 221, identity, failure)) {
                    return false;
                }
                name = names.get(identity);
            } else if (ref.type_id == "native:24:0000003d") {
                if (!direct_name(source.records, header + 8, name, failure)) {
                    return false;
                }
            } else if (ref.type_id == "native:24:000000de") {
                std::uint64_t identity;
                if (!key(source.records, header, 222, identity, failure)) {
                    return false;
                }
                name = names.get(identity);
            } else {
                failure = {"unsupported_names", "This FF24 asset does not declare assembly names"};
                return false;
            }
            std::uint64_t display_key;
            if (!localization_key(source, ref, display_key, failure)) {
                return false;
            }
            entry.names = labels.lookup(display_key, name.value_or(ref.native_key.value_or(ref.asset_id)));
            entry.internal_name_verified = true;
            result.entries.push_back(std::move(entry));
        }
        if (!source.receipt.lease->verify(failure)) {
            return false;
        }
        result.sources.push_back(source.receipt);
        output = std::move(result);
        return true;
    }
    bool display_names(const std::shared_ptr<cache::ICache> &cache,
        const source::SourceContext &game,
        std::span<const asset::DisplayNameTarget> targets,
        asset::SourceDisplayNames &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences &references) {
        asset::SourceDisplayNames result;
        if (targets.empty()) {
            output = std::move(result);
            return true;
        }
        compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, failure, stop)) {
            return false;
        }
        std::map<std::string, std::vector<asset::DisplayNameTarget>> groups;
        for (const auto &target : targets) {
            groups[target.asset.source_id].push_back(target);
        }
        roster_names::Cache language_cache;
        for (const auto &[id, group] : groups) {
            std::shared_ptr<const catalog_detail::LoadedSource> loaded;
            std::size_t last = 0;
            for (const auto &target : group) {
                last = std::max(last, static_cast<std::size_t>(target.asset.ordinal));
            }
            if (!catalog_detail::load_records(cache, game, group.front().asset, decoder, loaded, failure, stop, last)) {
                return false;
            }
            std::vector<std::uint64_t> keys;
            for (const auto &target : group) {
                std::uint64_t display_key;
                if (!localization_key(*loaded, target.asset, display_key, failure)) {
                    return false;
                }
                keys.push_back(display_key);
            }
            roster_names::Tables labels;
            if (!roster_names::read(
                    cache, game, group.front().asset, references, keys, labels, failure, stop, language_cache)) {
                return false;
            }
            result.sources.insert(result.sources.end(), labels.sources.begin(), labels.sources.end());
            result.lookups.insert(result.lookups.end(), labels.lookups.begin(), labels.lookups.end());
            asset::SourceDisplayNames names;
            if (!display_names(*loaded, group, labels, names, failure, stop)) {
                return false;
            }
            result.entries.insert(result.entries.end(), names.entries.begin(), names.entries.end());
            result.sources.insert(result.sources.end(), names.sources.begin(), names.sources.end());
        }
        output = std::move(result);
        return true;
    }
    bool Models::open(const catalog::ReadSession &view,
        Models &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool referenced_only) {
        Models result;
        result.view = &view;
        result.stop = stop;
        if (!referenced_only) {
            std::vector<catalog::CatalogEntry> rows;
            if (!entries(view, 9, rows, operation_failure, stop)) {
                return false;
            }
            for (auto &entry : rows) {
                if (!result.remember(std::move(entry), operation_failure)) {
                    return false;
                }
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool Models::remember(catalog::CatalogEntry entry, diagnostics::Failure &operation_failure) const {
        if (!entry.ref.native_key) {
            return true;
        }
        const auto &normalized = entry.normalized_name_key;
        if (!normalized || normalized->domain != "native:24:asset" || normalized->bit_width != 63) {
            operation_failure = diagnostics::Failure{"invalid_identity",
                qcodex::localization::message("message.roster.model_catalog_has_no_matching_iw_ff24_native_identity")};
            return false;
        }
        std::uint64_t value = 0;
        const auto &text = normalized->key;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || value > mask) {
            operation_failure = diagnostics::Failure{"invalid_identity",
                qcodex::localization::message("message.roster.invalid_iw_ff24_model_catalog_identity_key")};
            return false;
        }
        catalog_detail::Occurrence selected;
        if (!catalog_detail::occurrence(entry.ref, selected, operation_failure)) {
            return false;
        }
        if (selected.kind != 9 || (selected.key & mask) != value) {
            operation_failure = {"invalid_identity", "FF24 model occurrence differs from its normalized native key"};
            return false;
        }
        if (selected.key >> 63) {
            // 占位仅声明引用，不能以可用标记或正文位置取得模型所有权。
            return true;
        }
        const auto old = values.find(value);
        if (old == values.end()) {
            values.emplace(value, std::move(entry));
        } else if (entry.ref != old->second.ref) {
            alternatives[value].insert(old->second.ref.asset_id);
            alternatives[value].insert(entry.ref.asset_id);
        }

        return true;
    }
    bool Models::character(composition::CharacterSlot slot,
        std::uint64_t raw,
        std::string provenance,
        composition::CharacterComponent &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::AssetRef *explicit_source) const {
        if (this->view && raw && this->resolved.insert(raw & mask).second) {
            std::vector<catalog::CatalogEntry> rows;
            if (!entries(*this->view,
                    9,
                    rows,
                    operation_failure,
                    this->stop,
                    catalog::NameKeyFilter{"native:24:asset", std::format("{:016x}", raw & mask), 63})) {
                return false;
            }
            for (auto &entry : rows) {
                if (!remember(std::move(entry), operation_failure)) {
                    return false;
                }
            }
        }
        composition::CharacterComponent out;
        out.slot = slot;
        out.reference = raw & mask;
        out.provenance = std::move(provenance);
        if (explicit_source) {
            catalog::CatalogEntry explicit_entry;
            catalog_detail::Occurrence selected;
            if (!view || !view->asset(explicit_source->asset_id, explicit_entry, operation_failure) ||
                !catalog_detail::occurrence(*explicit_source, selected, operation_failure)) {
                return false;
            }
            if (explicit_entry.ref != *explicit_source || selected.kind != 9 || selected.key >> 63 ||
                (selected.key & mask) != (raw & mask)) {
                operation_failure = {"character_model_mismatch",
                    "Explicit character model differs from the native slot key or frozen catalog reference"};
                return false;
            }
            out.asset = *explicit_source;
            out.asset_id = explicit_source->asset_id;
            out.status = composition::ComponentStatus::resolved;
            if (name_hash(explicit_entry.name) == (raw & mask)) {
                out.name = explicit_entry.name;
            }
            operation_output = std::move(out);
            return true;
        }
        const auto found = values.find(raw & mask);
        if (const auto ambiguous = alternatives.find(raw & mask); ambiguous != alternatives.end()) {
            out.diagnostic = asset::DataDiagnostic{"ambiguous_model",
                std::format(
                    "Native model {:016x} has {} equally eligible frozen sources; an explicit full reference is required",
                    raw & mask,
                    ambiguous->second.size())};
        } else if (raw && found != values.end()) {
            out.asset = found->second.ref;
            out.asset_id = found->second.ref.asset_id;
            out.status = composition::ComponentStatus::resolved;
            if (name_hash(found->second.name) == (raw & mask)) {
                out.name = found->second.name;
            }
        } else {
            out.diagnostic = asset::DataDiagnostic{raw ? "model_not_indexed" : "missing_definition",
                raw ? qcodex::localization::message(
                          "message.roster.native_model_is_not_registered_in_the_current_catalog_yet",
                          {std::format("{:016x}", raw & mask)})
                    : qcodex::localization::message("message.roster.this_part_has_no_native_model_reference")};
        }
        operation_output = std::move(out);
        return true;
    }
    bool Models::native_character(const catalog_detail::LoadedSource &source,
        std::size_t header,
        composition::CharacterSlot slot,
        std::string provenance,
        composition::CharacterComponent &output,
        diagnostics::Failure &failure,
        const asset::AssetRef *explicit_source) const {
        native::ByteSpan bytes;
        std::uint64_t raw;
        if (!source.records.bytes(header, 8, bytes, failure) || !native::u64(bytes, 0, raw, failure)) {
            return false;
        }
        if (raw >> 63) {
            provenance += ";native-reference-only";
            if (explicit_source) {
                provenance += ";explicit-frozen-model=" + explicit_source->asset_id;
            }
            return character(slot, raw, std::move(provenance), output, failure, explicit_source);
        }
        std::vector<catalog::CatalogEntry> rows;
        if (!view ||
            !entries(*view,
                9,
                rows,
                failure,
                stop,
                catalog::NameKeyFilter{"native:24:asset", std::format("{:016x}", raw), 63})) {
            return false;
        }
        std::vector<asset::AssetRef> aliases;
        for (const auto &entry : rows) {
            if (entry.ref.source_id != source.anchor.source_id) {
                continue;
            }
            catalog_detail::Occurrence selected;
            if (!catalog_detail::occurrence(entry.ref, selected, failure)) {
                return false;
            }
            if (selected.key >> 63) {
                continue;
            }
            std::size_t candidate_header;
            if (!source.header(entry.ref, candidate_header, failure)) {
                return false;
            }
            if (candidate_header == header) {
                aliases.push_back(entry.ref);
            }
        }
        if (aliases.empty()) {
            composition::CharacterComponent result;
            result.slot = slot;
            result.reference = raw;
            result.provenance = std::move(provenance);
            result.diagnostic = {"owned_model_not_indexed",
                "Native typed model body is loaded, but its exact source/header object has no frozen model occurrence"};
            output = std::move(result);
            return true;
        }
        if (explicit_source && std::ranges::find(aliases, *explicit_source) == aliases.end()) {
            failure = {
                "model_source_mismatch", "Frozen model selection differs from the native owned source/header object"};
            return false;
        }
        // 全部候选已证明指向同一物理来源中的同一已读对象；目录别名只选择稳定表示。
        const auto &chosen =
            explicit_source ? *explicit_source : *std::ranges::min_element(aliases, {}, &asset::AssetRef::asset_id);
        provenance += std::format(
            ";native-owned-object:source={};equivalent-directory-aliases={}", source.anchor.source_id, aliases.size());
        return character(slot, raw, std::move(provenance), output, failure, &chosen);
    }
    bool Models::native_weapon(const catalog_detail::LoadedSource &source,
        std::size_t header,
        composition::WeaponPartSlot slot,
        std::string provenance,
        composition::WeaponComponent &output,
        diagnostics::Failure &failure,
        const asset::AssetRef *explicit_source) const {
        composition::CharacterComponent resolved;
        if (!native_character(source,
                header,
                composition::CharacterSlot::body,
                std::move(provenance),
                resolved,
                failure,
                explicit_source)) {
            return false;
        }
        composition::WeaponComponent result;
        result.slot = slot;
        result.reference = std::format("{:016x}", resolved.reference.value_or(0));
        result.name = resolved.name;
        result.asset_id = resolved.asset_id;
        result.asset = resolved.asset;
        result.status = resolved.status;
        result.diagnostic = resolved.diagnostic;
        result.provenance = std::move(resolved.provenance);
        output = std::move(result);
        return true;
    }
    bool Models::weapon(composition::WeaponPartSlot slot,
        std::uint64_t raw,
        std::string provenance,
        composition::WeaponComponent &operation_output,
        diagnostics::Failure &operation_failure) const {
        composition::CharacterComponent part;
        if (!character(composition::CharacterSlot::body, raw, std::move(provenance), part, operation_failure)) {
            return false;
        }
        composition::WeaponComponent out;
        out.slot = slot;
        out.reference = std::format("{:016x}", raw & mask);
        out.name = part.name;
        out.asset_id = part.asset_id;
        out.asset = part.asset;
        out.status = part.status;
        out.diagnostic = part.diagnostic;
        out.provenance = part.provenance;
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::roster
