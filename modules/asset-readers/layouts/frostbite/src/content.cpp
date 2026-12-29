#include "content.hpp"

#include <qcodex/crypto/file_digest.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <format>
#include <charconv>
#include <set>
#include <tuple>

namespace qcodex::asset_readers::frostbite {
    bool ascii_equal(std::string_view left, std::string_view right) {
        const auto fold = [](char value) {
            return value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A')) : value;
        };
        return std::ranges::equal(left, right, [fold](char a, char b) {
            return fold(a) == fold(b);
        });
    }

    std::string hex_bytes(View bytes) {
        constexpr std::string_view digits = "0123456789abcdef";
        std::string result;
        result.reserve(bytes.size() * 2);
        for (const auto byte : bytes) {
            result += digits[byte >> 4];
            result += digits[byte & 15];
        }
        return result;
    }

    bool decode_resmeta(std::string_view hex, Bytes &output, diagnostics::Failure &failure) {
        if (hex.size() % 2) {
            return invalid_content(failure, "Frostbite catalog ResMeta has an incomplete hexadecimal byte");
        }
        Bytes result;
        result.reserve(hex.size() / 2);
        for (std::size_t at = 0; at < hex.size(); at += 2) {
            unsigned value;
            const auto *end = hex.data() + at + 2;
            const auto decoded = std::from_chars(hex.data() + at, end, value, 16);
            if (decoded.ec != std::errc{} || decoded.ptr != end) {
                return invalid_content(failure, "Frostbite catalog ResMeta contains invalid hexadecimal bytes");
            }
            result.push_back(static_cast<std::uint8_t>(value));
        }
        output = std::move(result);
        return true;
    }

    std::string resource_key(std::uint64_t value) {
        return std::format("0x{:016x}", value);
    }

    bool invalid_content(diagnostics::Failure &failure, std::string message) {
        failure = {"invalid_frostbite_content", std::move(message)};
        return false;
    }

    bool unavailable_content(diagnostics::Failure &failure, std::string message) {
        failure = {"unsupported_content", std::move(message)};
        return false;
    }

    struct ContentRead::Lease final : asset::ISourceLease {
        std::map<std::filesystem::path, io::ReadOnlyFile> files;

        bool verify(diagnostics::Failure &failure) const override {
            for (const auto &[path, file] : files) {
                if (!file.verify(failure)) {
                    return false;
                }
            }
            return true;
        }
    };

    ContentRead::ContentRead(
        const source::SourceContext &context, const catalog::IReferences *references, std::stop_token cancel)
        : context(context), references(references), cancel(cancel), lease(std::make_shared<Lease>()) {}

    bool ContentRead::open(
        const std::filesystem::path &path, const io::ReadOnlyFile *&output, diagnostics::Failure &failure) {
        const auto key = io::path_key(path);
        const auto rel = key.lexically_relative(io::path_key(context.asset_root));
        if (rel.empty() || rel.is_absolute() || *rel.begin() == L"..") {
            return invalid_content(failure, "Frostbite physical input lies outside the selected installation");
        }
        if (const auto existing = lease->files.find(key); existing != lease->files.end()) {
            output = &existing->second;
            return true;
        }
        io::ReadOnlyFile file;
        if (!io::ReadOnlyFile::open(path, file, failure)) {
            return false;
        }
        output = &lease->files.emplace(key, std::move(file)).first->second;
        return true;
    }

    bool ContentRead::verify_render_image(diagnostics::Failure &failure) {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (render_image_verified) {
            return true;
        }
        const io::ReadOnlyFile *file;
        std::string digest;
        if (!open(context.asset_root / L"bf6.exe", file, failure) ||
            !crypto::sha256_file(*file, digest, failure, cancel)) {
            return false;
        }
        if (digest != "45c89fe1d572b51f71c2783e7c3b1409fd6e9f06a3e3054d657d1a7079a01559") {
            return unavailable_content(
                failure, "The installed executable has no verified Frostbite render data layout");
        }
        render_image_verified = true;
        return true;
    }

    bool ContentRead::installation_file(
        const std::filesystem::path &relative, std::size_t limit, Bytes &output, diagnostics::Failure &failure) {
        const io::ReadOnlyFile *file;
        if (!open(context.asset_root / relative, file, failure)) {
            return false;
        }
        if (file->opened_observation().size > limit) {
            return unavailable_content(failure, "Frostbite installation file exceeds the supported read size");
        }
        Bytes bytes(static_cast<std::size_t>(file->opened_observation().size));
        if (!file->read_into(0, std::as_writable_bytes(std::span(bytes)), failure, cancel)) {
            return false;
        }
        output = std::move(bytes);
        return true;
    }

    bool ContentRead::installation_file_region(const std::filesystem::path &relative,
        std::uint64_t offset,
        std::span<std::byte> output,
        diagnostics::Failure &failure) {
        const io::ReadOnlyFile *file;
        return open(context.asset_root / relative, file, failure) && file->read_into(offset, output, failure, cancel);
    }

    bool ContentRead::candidates(std::string_view type,
        std::string_view key,
        std::vector<catalog::CatalogEntry> &output,
        diagnostics::Failure &failure,
        const std::filesystem::path &source) {
        catalog::CatalogQuery query;
        query.native_key = key;
        if (!type.empty()) {
            query.type_ids.emplace_back(type);
        }
        if (!source.empty()) {
            query.source_paths.push_back(source);
        }
        return lookup(std::move(query), output, failure);
    }

    bool ContentRead::lookup(
        catalog::CatalogQuery query, std::vector<catalog::CatalogEntry> &output, diagnostics::Failure &failure) {
        if (!references) {
            return unavailable_content(failure, "Frostbite content requires a frozen installation catalog");
        }
        query.include_source_subdirectories = true;
        query.limit = 256;
        std::vector<catalog::CatalogEntry> result;
        do {
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            catalog::CatalogPage page;
            if (!references->query(page, failure, query)) {
                return false;
            }
            name_dictionary = page.name_dictionary;
            for (auto &entry : page.entries) {
                if (entry.ref.identity == context.identity) {
                    result.push_back(std::move(entry));
                }
            }
            query.cursor = std::move(page.next_cursor);
        } while (query.cursor);
        output = std::move(result);
        return true;
    }

    bool ContentRead::layer_world(
        const asset::AssetRef &owner, Body &result, std::string &uri, diagnostics::Failure &failure) {
        if (!owner.native_key) {
            return invalid_content(failure, "BF layer has no source identity");
        }
        std::vector<catalog::CatalogEntry> layers;
        if (!candidates(owner.type_id, *owner.native_key, layers, failure, owner.source_path)) {
            return false;
        }
        const auto layer = std::ranges::find(layers, owner, &catalog::CatalogEntry::ref);
        if (layer == layers.end()) {
            failure = {"source_changed", "BF layer is absent from the frozen catalog"};
            return false;
        }
        std::string direct;
        for (const auto &item : layer->name_evidence) {
            if (item.kind == asset::NameKind::direct && !item.name.empty()) {
                if (!direct.empty() && !ascii_equal(direct, item.name)) {
                    return unavailable_content(failure, "BF layer has conflicting source URIs");
                }
                direct = item.name;
            }
        }
        if (direct.empty()) {
            return unavailable_content(failure, "BF layer has no direct source URI");
        }
        catalog::CatalogQuery query;
        query.source_paths.push_back(owner.source_path);
        query.type_ids.emplace_back(world_type);
        std::vector<catalog::CatalogEntry> worlds;
        if (!lookup(std::move(query), worlds, failure)) {
            return false;
        }
        if (worlds.size() != 1) {
            return unavailable_content(
                failure, std::format("BF ocean layer has {} candidate worlds in its TOC", worlds.size()));
        }
        if (!occurrence(worlds.front(), result, failure)) {
            return false;
        }
        uri = std::move(direct);
        return true;
    }

    bool ContentRead::bundle_members(const asset::AssetRef &owner,
        std::string_view type,
        std::vector<catalog::CatalogEntry> &output,
        diagnostics::Failure &failure) {
        catalog::CatalogQuery query;
        query.source_paths.push_back(owner.source_path);
        query.unit_key = owner.object_key;
        query.type_ids.emplace_back(type);
        return lookup(std::move(query), output, failure);
    }

    bool ContentRead::root(const asset::AssetRef &ref, Body &output, diagnostics::Failure &failure) {
        std::vector<catalog::CatalogEntry> matches;
        if (!ref.native_key || !candidates(ref.type_id, *ref.native_key, matches, failure, ref.source_path)) {
            if (!ref.native_key) {
                return invalid_content(failure, "Frostbite occurrence has no native key");
            }
            return false;
        }
        const auto exact = std::ranges::find(matches, ref, &catalog::CatalogEntry::ref);
        if (exact == matches.end()) {
            failure = {"source_changed", "Frostbite occurrence is absent from the frozen catalog"};
            return false;
        }
        return occurrence(*exact, output, failure);
    }

    bool ContentRead::occurrence(const catalog::CatalogEntry &entry, Body &output, diagnostics::Failure &failure) {
        return read(std::span(&entry, 1), entry.ref, output, failure, {});
    }

    bool ContentRead::body(const asset::AssetRef &owner,
        std::string_view type,
        std::string_view key,
        Body &output,
        diagnostics::Failure &failure,
        std::optional<std::uint64_t> expected) {
        return typed_body(owner, std::span(&type, type.empty() ? 0 : 1), key, output, failure, expected);
    }

    bool ContentRead::typed_body(const asset::AssetRef &owner,
        std::span<const std::string_view> types,
        std::string_view key,
        Body &output,
        diagnostics::Failure &failure,
        std::optional<std::uint64_t> expected) {
        catalog::CatalogQuery query;
        query.native_key = key;
        query.type_ids.assign(types.begin(), types.end());
        return dependency(owner, std::move(query), {}, output, failure, expected);
    }

    /** @brief 沿文件明确声明的 URI 解析；显示名和外部词库仅供展示。 */
    bool ContentRead::named_body(const asset::AssetRef &owner,
        std::initializer_list<std::string_view> types,
        std::string_view name,
        Body &output,
        diagnostics::Failure &failure) {
        catalog::CatalogQuery query;
        query.text = name;
        query.type_ids.assign(types.begin(), types.end());
        return dependency(owner, std::move(query), name, output, failure, {});
    }

    /** @brief 只在所属 TOC 缺少完整发生项时扩大目录查询，保持同作用域冲突规则。 */
    bool ContentRead::dependency(const asset::AssetRef &owner,
        catalog::CatalogQuery query,
        std::string_view exact_name,
        Body &output,
        diagnostics::Failure &failure,
        std::optional<std::uint64_t> expected) {
        const auto qualify = [exact_name](std::vector<catalog::CatalogEntry> &entries) {
            if (!exact_name.empty()) {
                std::erase_if(entries, [exact_name](const auto &entry) {
                    return !std::ranges::any_of(entry.name_evidence, [exact_name](const auto &evidence) {
                        return evidence.kind == asset::NameKind::direct && ascii_equal(evidence.name, exact_name);
                    });
                });
            }
        };
        std::vector<catalog::CatalogEntry> matches;
        query.source_paths.push_back(owner.source_path);
        if (!lookup(query, matches, failure)) {
            return false;
        }
        qualify(matches);
        diagnostics::Failure local_failure;
        if (read(matches, owner, output, local_failure, expected)) {
            return true;
        }
        if (local_failure.code != "missing_dependency") {
            failure = std::move(local_failure);
            return false;
        }

        query.source_paths.clear();
        if (!lookup(query, matches, failure)) {
            return false;
        }
        qualify(matches);
        if (matches.empty()) {
            const auto name = query.native_key ? std::string_view(*query.native_key) : exact_name;
            const auto type = query.type_ids.empty() ? std::string_view{} : std::string_view(query.type_ids.front());
            failure = {"missing_dependency", std::format("Frostbite catalog has no {} {}", type, name)};
            return false;
        }
        return read(matches, owner, output, failure, expected);
    }

    bool ContentRead::read(std::span<const catalog::CatalogEntry> entries,
        const asset::AssetRef &owner,
        Body &output,
        diagnostics::Failure &failure,
        std::optional<std::uint64_t> expected) {
        using Key = std::tuple<std::filesystem::path, std::uint64_t, std::uint64_t, std::string, std::string>;
        for (int rank = 0; rank != 3; ++rank) {
            std::set<Key> visited;
            std::optional<Body> selected;
            for (const auto &entry : entries) {
                const bool same_toc = entry.ref.source_path == owner.source_path;
                const int candidate_rank = same_toc ? (entry.ref.object_key == owner.object_key ? 0 : 1) : 2;
                if (candidate_rank != rank) {
                    continue;
                }
                for (const auto &location : entry.locations) {
                    if (location.logical_offset ||
                        (expected && location.logical_size && location.logical_size != *expected)) {
                        continue;
                    }
                    if (!visited
                            .emplace(io::path_key(location.path),
                                location.offset,
                                location.stored_size,
                                location.metadata,
                                location.content_token)
                            .second) {
                        continue;
                    }
                    const io::ReadOnlyFile *file;
                    if (!open(location.path, file, failure)) {
                        return false;
                    }
                    const auto length = expected
                        ? expected
                        : (location.logical_size ? std::optional{location.logical_size} : std::nullopt);
                    Bytes bytes;
                    diagnostics::Failure issue;
                    if (!read_cas(
                            *file, location.offset, location.stored_size, length, decoder, bytes, issue, cancel)) {
                        if (expected && !location.logical_size && issue.code == "frostbite_range_length") {
                            continue;
                        }
                        failure = std::move(issue);
                        return false;
                    }
                    if (selected) {
                        if (selected->bytes != bytes || selected->location.metadata != location.metadata) {
                            failure = {"ambiguous_dependency",
                                std::format("Frostbite {} has different complete candidates at the same source scope",
                                    entry.ref.native_key.value_or(entry.ref.asset_id))};
                            return false;
                        }
                    } else {
                        selected = Body{entry.ref, location, std::move(bytes), entry.name};
                    }
                }
            }
            if (selected) {
                const io::ReadOnlyFile *input;
                if (!open(selected->ref.source_path, input, failure) ||
                    !open(context.asset_root / L"Data" / L"layout.toc", input, failure)) {
                    return false;
                }
                const auto [first, last] = dependency_indices.equal_range(selected->ref.asset_id);
                if (std::none_of(first, last, [&](const auto &entry) {
                    return dependencies[entry.second] == selected->ref;
                })) {
                    dependency_indices.emplace(selected->ref.asset_id, dependencies.size());
                    dependencies.push_back(selected->ref);
                }
                output = std::move(*selected);
                return true;
            }
        }
        failure = {"missing_dependency", "Frostbite asset has no complete zero-origin CAS range of the required size"};
        return false;
    }

    bool ContentRead::seal(
        const asset::AssetRef &ref, asset::SourceReceipt &result, diagnostics::Failure &failure) const {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!lease->verify(failure)) {
            return false;
        }
        result.identity = ref.identity;
        result.reader_revision = ref.reader_revision;
        result.adapter_revision = ref.adapter_revision;
        result.input_sha256 = ref.source_revision;
        result.observation_key = ref.source_observation;
        result.path = ref.source_path;
        result.format = "frostbite-toc-bundle-cas";
        result.lease = lease;
        result.name_dictionary = name_dictionary;
        for (const auto &dependency : dependencies) {
            if (dependency != ref) {
                result.dependencies.push_back(dependency);
            }
        }
        for (const auto &[path, file] : lease->files) {
            const auto &observed = file.opened_observation();
            result.components.push_back({file.path(), observed.size, observed.revision_key(), observed.modified});
        }
        return true;
    }
}
