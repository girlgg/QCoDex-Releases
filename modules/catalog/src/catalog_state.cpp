#include "catalog_state.hpp"
#include <qcodex/asset/display_name.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <algorithm>
#include <charconv>
#include <cwctype>
#include <format>
#define XXH_INLINE_ALL
#include <xxhash.h>

namespace qcodex::catalog {
    bool CatalogState::Scan::matches(const database::Version &current, const source::SourceContext &source) const {
        if (current.id != version || current.catalog_revision != revision ||
            scope.members.size() != source.members.size()) {
            return false;
        }
        const auto same_binding = [](const source::SourceContext &left, const source::SourceContext &right) {
            return left.identity == right.identity && left.adapter_revision == right.adapter_revision &&
                left.asset_root == right.asset_root && left.dependency_root == right.dependency_root &&
                (left.format_layout == right.format_layout ||
                    (left.format_layout && right.format_layout &&
                        left.format_layout->revision == right.format_layout->revision));
        };
        return scope.members.empty() ? same_binding(scope, source)
                                     : std::ranges::equal(scope.members, source.members, same_binding);
    }
}
namespace qcodex::catalog::detail {
    std::filesystem::path relative(const std::filesystem::path &path, const std::filesystem::path &root) {
        return io::path_key(path).lexically_relative(io::path_key(root));
    }
    std::filesystem::path root(const source::SourceContext &context) {
        return io::path_key(context.members.empty() ? context.asset_root : context.input);
    }
    bool digest(std::initializer_list<std::string_view> values,
        std::string &operation_output,
        diagnostics::Failure &operation_failure) {
        io::FieldWriter fields;
        fields.text("qcodex.occurrence/1");
        for (auto value : values) {
            fields.text(value);
        }
        std::string hash_value;
        if (!crypto::sha256(std::as_bytes(std::span(fields.bytes)), hash_value, operation_failure)) {
            return false;
        }
        operation_output = std::move(hash_value);
        return true;
    }
    bool catalog_id(
        const source::SourceContext &context, std::string &operation_output, diagnostics::Failure &operation_failure) {
        std::string path;
        if (!io::encode_path(root(context), path, operation_failure)) {
            return false;
        }
        return digest({path}, operation_output, operation_failure);
    }
    bool catalog_id(
        const database::Version &version, std::string &operation_output, diagnostics::Failure &operation_failure) {
        std::string path;
        if (!io::encode_path(io::path_key(version.root), path, operation_failure)) {
            return false;
        }
        return digest({path}, operation_output, operation_failure);
    }
    bool version(database::ReadSession &view,
        const source::SourceContext &context,
        database::Version &operation_output,
        diagnostics::Failure &operation_failure) {
        std::vector<database::Version> versions;
        if (!view.versions(versions, operation_failure)) {
            return false;
        }
        const auto path = root(context);
        std::optional<database::Version> best;
        for (const auto &version : versions) {
            const auto rel = detail::relative(path, version.root);
            if (io::path_key(version.root) == path) {
                operation_output = std::move(version);
                return true;
            }
            if (!rel.empty() && *rel.begin() != L".." &&
                (!best || version.root.native().size() > best->root.native().size())) {
                best = version;
            }
        }
        operation_output = std::move(best.value_or(database::Version{0, path}));
        return true;
    }
    bool unhex(
        std::string_view value, std::vector<std::uint8_t> &operation_output, diagnostics::Failure &operation_failure) {
        if (value.size() != 64) {
            operation_failure = diagnostics::Failure{"invalid_asset_id", "Expected a 64 digit content identity"};
            return false;
        }
        std::vector<std::uint8_t> bytes;
        bytes.reserve(32);
        for (std::size_t n = 0; n < value.size(); n += 2) {
            unsigned number = 0;
            const auto read = std::from_chars(value.data() + n, value.data() + n + 2, number, 16);
            if (read.ec != std::errc{} || read.ptr != value.data() + n + 2) {
                operation_failure = diagnostics::Failure{"invalid_asset_id", "Invalid hexadecimal content identity"};
                return false;
            }
            bytes.push_back(static_cast<std::uint8_t>(number));
        }
        operation_output = std::move(bytes);
        return true;
    }
    std::string hex(std::span<const std::uint8_t> value) {
        constexpr char digits[] = "0123456789abcdef";
        std::string result;
        result.reserve(value.size() * 2);
        for (auto c : value) {
            result += digits[c >> 4];
            result += digits[c & 15];
        }
        return result;
    }
    /// @brief 文件观察直接比较完整字段；该数字用于既有 AssetRef 的逻辑代次字段。
    static bool source_generation(std::string_view revision, std::uint64_t &output, diagnostics::Failure &failure) {
        if (revision.starts_with("qcf1:")) {
            output = XXH64(revision.data(), revision.size(), 0) & INT64_MAX;
            return true;
        }
        std::vector<std::uint8_t> bytes;
        if (!unhex(revision, bytes, failure)) {
            return false;
        }
        std::uint64_t value = 0;
        for (std::size_t n = 0; n < 8; ++n) {
            value |= std::uint64_t(bytes[n]) << (8 * n);
        }
        output = value & INT64_MAX;
        return true;
    }
    bool prepare(const source::SourceContext &context,
        const asset::SourceIndex &source,
        const asset::SourceIdentityEntry &item,
        std::string_view source_id,
        std::string_view catalog,
        database::Asset &operation_output,
        diagnostics::Failure &operation_failure) {
        database::Asset result;
        for (const auto &location : item.locations) {
            result.locations.push_back({location.component,
                0,
                {},
                location.offset,
                location.stored_size,
                location.logical_offset,
                location.logical_size,
                location.content_token,
                location.metadata,
                location.native_key,
                location.type_id});
        }
        result.ordinal = item.ordinal;
        result.type_id = item.type_id;
        result.native_key = item.native_key;
        if (item.normalized_name_key) {
            result.key_domain = item.normalized_name_key->domain;
            result.name_key = item.normalized_name_key->dictionary_key;
        }
        result.binding = {source.identity.provider_id,
            source.identity.family_id,
            source.identity.format_version,
            source.adapter_revision,
            source.reader_revision,
            source.input_sha256,
            source.format,
            item.object_key,
            item.input_sha256};
        const auto metadata = std::ranges::find(source.types, item.type_id, &asset::SourceTypeCount::type_id);
        result.type_name = metadata == source.types.end() ? item.type_id : metadata->display_name;
        std::string identity;
        if (!digest({catalog,
                        source_id,
                        source.input_sha256,
                        source.reader_revision,
                        item.type_id,
                        std::to_string(item.ordinal)},
                identity,
                operation_failure) ||
            !unhex(identity, result.locator, operation_failure)) {
            return false;
        }
        io::FieldWriter fields;
        fields.flag(item.identity_verified);
        fields.flag(item.text_available);
        fields.flag(item.normalized_name_key.has_value());
        if (item.normalized_name_key) {
            fields.number(item.normalized_name_key->bit_width);
            fields.flag(item.normalized_name_key->solvable);
        }
        result.codec = {item.payload.provider_id, item.payload.format, item.payload.version};
        fields.number(item.payload.bytes.size());
        fields.bytes.insert(fields.bytes.end(), item.payload.bytes.begin(), item.payload.bytes.end());
        result.locator.insert(result.locator.end(), fields.bytes.begin(), fields.bytes.end());
        if (item.display_name && !item.display_name->empty()) {
            result.names.push_back({"", *item.display_name, "direct", ""});
        }
        for (const auto &name : item.file_names) {
            if (name.input_sha256 != source.input_sha256 || name.name.empty() || name.domain.empty() ||
                name.rule.empty()) {
                operation_failure = {"invalid_name_evidence", "Indexed name does not belong to its source"};
                return false;
            }
            result.names.push_back(
                {"", name.name, name.kind == asset::NameKind::direct ? "direct" : "verified_hash", ""});
        }
        operation_output = std::move(result);
        return true;
    }
    bool entry(const database::Asset &stored,
        const assets::SourceService &sources,
        const source::SourceContext &context,
        catalog::CatalogEntry &operation_output,
        diagnostics::Failure &operation_failure,
        bool references_only) {
        if (stored.locator.size() < 32) {
            operation_failure = diagnostics::Failure{"invalid_locator", "Truncated asset locator"};
            return false;
        }
        io::FieldReader fields(std::span(stored.locator).subspan(32));
        catalog::CatalogEntry result;
        auto &ref = result.ref;
        ref.asset_id = hex(std::span(stored.locator).first(32));
        ref.ordinal = stored.ordinal;
        ref.type_id = stored.type_id;
        ref.native_key = stored.native_key;
        const auto &binding = stored.binding;
        ref.identity = {binding.provider, binding.family, binding.format_version};
        ref.adapter_revision = binding.adapter_revision;
        ref.reader_revision = binding.reader_revision;
        if (!catalog_id(database::Version{0, stored.installation_root}, ref.catalog_id, operation_failure) ||
            !digest({ref.catalog_id, stored.relative_path}, ref.source_id, operation_failure)) {
            return false;
        }
        ref.source_path = stored.source_path;
        ref.source_revision = binding.revision;
        ref.object_key = binding.object_key;
        bool verified;
        if (!fields.flag(verified, operation_failure)) {
            return false;
        }
        bool text;
        if (!fields.flag(text, operation_failure)) {
            return false;
        }
        bool has_key;
        if (!fields.flag(has_key, operation_failure)) {
            return false;
        }
        if (has_key) {
            std::uint64_t bits;
            bool solvable;
            if (!fields.number(bits, operation_failure) || !fields.flag(solvable, operation_failure) || bits > 64 ||
                !bits) {
                return false;
            }
            std::uint64_t key = stored.name_key.value_or(0);
            if (!stored.name_key && stored.native_key) {
                auto text = std::string_view(*stored.native_key);
                if (text.starts_with("0x")) {
                    text.remove_prefix(2);
                }
                const auto parsed = std::from_chars(text.data(), text.data() + text.size(), key, 16);
                if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) {
                    operation_failure = {"invalid_locator", "Name key has no scalar native identity"};
                    return false;
                }
                if (bits < 64) {
                    key &= (std::uint64_t{1} << bits) - 1;
                }
            }
            if (!references_only) {
                result.normalized_name_key = asset::NormalizedNameKey{stored.key_domain.value_or(""),
                    std::format("{:016x}", key),
                    static_cast<std::uint16_t>(bits),
                    solvable,
                    stored.name_key};
            }
        }
        std::vector<std::uint8_t> payload_bytes;
        if (!fields.blob(payload_bytes, operation_failure)) {
            return false;
        }
        ref.payload = {stored.codec.provider, stored.codec.format, stored.codec.version, std::move(payload_bytes)};
        if (!fields.finish(operation_failure)) {
            return false;
        }

        if (!source_generation(ref.source_revision, ref.source_generation, operation_failure)) {
            return false;
        }
        if (references_only) {
            operation_output = std::move(result);
            return true;
        }

        result.name_input_sha256 = binding.object_revision;
        result.text_available = text;
        result.type_name = stored.type_name;
        for (const auto &location : stored.locations) {
            result.locations.push_back({location.path,
                location.offset,
                location.stored_size,
                location.logical_offset,
                location.logical_size,
                hex(location.content_token),
                hex(location.metadata),
                location.native_key,
                location.type_id});
        }
        result.unit_ordinal = stored.unit_ordinal;
        for (const auto &location : stored.unit_locations) {
            result.unit_locations.push_back({location.path,
                location.offset,
                location.stored_size,
                location.logical_offset,
                location.logical_size,
                hex(location.content_token),
                hex(location.metadata),
                location.native_key,
                location.type_id});
        }
        std::string filename;
        if (!io::encode_path(ref.source_path.filename(), filename, operation_failure)) {
            return false;
        }
        result.source_name = std::move(filename);
        if (ref.object_key) {
            result.source_name += "::" + *ref.object_key;
        }
        result.state = verified ? (ref.native_key ? "identified" : "unresolved") : "identity_pending";
        result.name = ref.native_key.value_or(result.type_name + " #" + std::to_string(ref.ordinal));
        const source::SourceContext *member = nullptr;
        asset::SourceAdapterDescription description;
        diagnostics::Failure member_failure;
        if (!sources.context(context, ref, member, member_failure)) {
            member = nullptr;
        } else if (!sources.descriptor(*member, description, operation_failure)) {
            return false;
        }
        const bool persistent_names = member && detail::persist_display_names(context) &&
            detail::current_display_reader(stored.display_reader_revision, description.display_name_reader_revision);
        std::set<std::string> distinct;
        result.display_names_current = persistent_names && !stored.display_reader_revision.empty();
        std::string prepared_internal;
        asset::DisplayNames localized;
        localized.internal_name = result.name;
        for (const auto &name : stored.names) {
            if (name.language.empty()) {
                const auto kind = name.origin == "direct" ? names::EvidenceKind::direct
                    : name.origin == "verified_hash"      ? names::EvidenceKind::verified_hash_match
                                                          : names::EvidenceKind::external_mapping;
                result.name_evidence.push_back({name.name,
                    kind,
                    result.normalized_name_key ? result.normalized_name_key->domain : "",
                    result.normalized_name_key ? result.normalized_name_key->key : ref.native_key.value_or(""),
                    "",
                    ref.source_revision});
                distinct.insert(name.name);
            } else if (name.language == "x-qcodex-internal") {
                prepared_internal = name.name;
            } else if (persistent_names && name.language == "und") {
                localized.unbound.push_back({name.name, "", ref.source_revision, ref.source_path, ref.ordinal});
            } else if (persistent_names && name.language == "zh-CN") {
                localized.chinese = asset::DisplayNameText{name.name, "", "", {}, 0};
            } else if (persistent_names && name.language == "en-US") {
                localized.english = asset::DisplayNameText{name.name, "", "", {}, 0};
            }
        }
        if (persistent_names && !stored.display_details.empty()) {
            localized.chinese.reset();
            localized.english.reset();
            localized.unbound.clear();
            for (const auto &detail : stored.display_details) {
                if (!detail.error_code.empty()) {
                    const asset::DataDiagnostic error{detail.error_code, detail.error_message};
                    if (detail.language == "zh-CN") {
                        localized.chinese_error = error;
                    } else if (detail.language == "en-US") {
                        localized.english_error = error;
                    }
                    continue;
                }
                std::filesystem::path relative;
                if (!io::decode_path(detail.source_path, relative, operation_failure)) {
                    return false;
                }
                const asset::DisplayNameText text{detail.text,
                    detail.key,
                    detail.source_revision,
                    stored.installation_root / relative,
                    detail.ordinal};
                if (detail.language == "zh-CN") {
                    localized.chinese = text;
                } else if (detail.language == "en-US") {
                    localized.english = text;
                } else if (detail.language == "und") {
                    localized.unbound.push_back(text);
                }
            }
        }
        result.name_ambiguous = distinct.size() > 1;
        if (distinct.size() == 1) {
            result.name = *distinct.begin();
        }
        if (stored.dictionary_name) {
            result.shared_name = stored.dictionary_name;
            if (distinct.size() != 1 && !stored.dictionary_name->name.empty()) {
                result.name = stored.dictionary_name->name;
            }
        }
        localized.internal_name = prepared_internal.empty() ? result.name : prepared_internal;
        if (localized.chinese || localized.english || !localized.unbound.empty() || !prepared_internal.empty() ||
            localized.chinese_error || localized.english_error) {
            result.display_names = localized;
            result.name = localized.internal_name.empty() ? result.name : localized.internal_name;
        }
        if (!member) {
            result.state = "source_unavailable";
            result.text_available = false;
            operation_output = std::move(result);
            return true;
        }
        if (description.reader_revision != ref.reader_revision) {
            result.state = "source_changed";
            result.text_available = false;
        }
        result.record_available = result.state == "identified" && sources.record_available(context, ref);
        result.image_available = result.state == "identified" && sources.image_available(context, ref);
        result.model_available = result.state == "identified" && sources.model_available(context, ref);
        result.scene_available = result.state == "identified" && sources.scene_available(context, ref);
        result.material_available = result.state == "identified" && sources.material_available(context, ref);
        operation_output = std::move(result);
        return true;
    }
    bool status(database::ReadSession &view,
        const database::Version &version,
        const source::SourceContext &context,
        const assets::SourceService &sources,
        catalog::CatalogStatus &operation_output,
        diagnostics::Failure &operation_failure) {
        catalog::CatalogStatus result;
        std::string id;
        if (!catalog_id(version, id, operation_failure)) {
            return false;
        }
        result.catalog_id = std::move(id);
        result.generation = view.view_id();
        if (context.identity.provider_id.empty()) {
            result.scope = "registered-root";
        } else {
            asset::SourceAdapterDescription description_input_value;
            if (!sources.descriptor(context, description_input_value, operation_failure)) {
                return false;
            }
            auto description = std::move(description_input_value);
            result.scope = description.discovery_scope;
        }
        if (!view.file_count(version.id, result.sources, operation_failure)) {
            return false;
        }
        if (!view.object_count(version.id, result.objects, operation_failure)) {
            return false;
        }
        if (!view.asset_count(version.id, result.assets, operation_failure)) {
            return false;
        }
        if (!view.query_indexes_ready(result.query_indexes_ready, operation_failure)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    bool source_ref(database::ReadSession &view,
        const database::File &file,
        asset::SourceRef &output,
        diagnostics::Failure &failure) {
        database::Version version;
        database::IndexBinding binding;
        std::filesystem::path relative;
        std::string catalog, source_id;
        if (!view.version(file.version, version, failure) || !view.source(file.id, binding, failure) ||
            !io::decode_path(file.relative_path, relative, failure) || !catalog_id(version, catalog, failure) ||
            !digest({catalog, file.relative_path}, source_id, failure)) {
            return false;
        }
        asset::SourceRef result{{binding.provider, binding.family, binding.format_version},
            binding.adapter_revision,
            binding.reader_revision,
            std::move(catalog),
            std::move(source_id),
            0,
            version.root / relative,
            binding.revision,
            binding.format,
            {}};
        if (!source_generation(binding.revision, result.source_generation, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
} // namespace qcodex::catalog::detail

namespace qcodex::catalog {
    bool retained_source_revision(const database::Database &database,
        const source::FormatIdentity &identity,
        std::string_view adapter,
        std::string_view reader,
        std::span<const source::ObservedFile> observed,
        std::stop_token stop,
        std::optional<std::string> &output,
        diagnostics::Failure &failure) {
        output.reset();
        if (observed.empty()) {
            return true;
        }
        database::ReadSession view;
        std::vector<database::Version> versions;
        if (!database.read(view, failure, stop) || !view.versions(versions, failure)) {
            return false;
        }
        std::map<std::filesystem::path, io::FileObservation> physical;
        for (const auto &file : observed) {
            physical.emplace(io::path_key(file.path), io::FileObservation{file.size, file.modified});
        }
        std::optional<std::string> revision;
        for (const auto &version : versions) {
            const auto relative = detail::relative(observed.front().path, version.root);
            if (relative.empty() || *relative.begin() == L".." || relative == L".") {
                continue;
            }
            std::string encoded;
            std::optional<database::File> file;
            if (!io::encode_path(relative, encoded, failure) || !view.file(version.id, encoded, file, failure)) {
                return false;
            }
            if (!file || file->size != observed.front().size || file->modified_time != observed.front().modified) {
                continue;
            }
            database::IndexBinding binding;
            diagnostics::Failure binding_failure;
            if (!view.source(file->id, binding, binding_failure)) {
                if (binding_failure.code == "source_changed") {
                    continue;
                }
                failure = std::move(binding_failure);
                return false;
            }
            if (binding.provider != identity.provider_id || binding.family != identity.family_id ||
                binding.format_version != identity.format_version || binding.adapter_revision != adapter ||
                binding.reader_revision != reader || binding.revision.empty()) {
                continue;
            }
            std::vector<database::File> inputs;
            if (!view.inputs_for_file(file->id, inputs, failure)) {
                return false;
            }
            if (inputs.size() != physical.size()) {
                continue;
            }
            bool matches = true;
            for (const auto &input : inputs) {
                const auto owner = std::ranges::find(versions, input.version, &database::Version::id);
                std::filesystem::path path;
                if (owner == versions.end()) {
                    matches = false;
                    break;
                }
                if (!io::decode_path(input.relative_path, path, failure)) {
                    return false;
                }
                const auto found = physical.find(io::path_key(owner->root / path));
                if (found == physical.end() || found->second != io::FileObservation{input.size, input.modified_time}) {
                    matches = false;
                    break;
                }
            }
            if (!matches) {
                continue;
            }
            if (revision && *revision != binding.revision) {
                return true;
            }
            revision = std::move(binding.revision);
        }
        output = std::move(revision);
        return true;
    }
} // namespace qcodex::catalog
