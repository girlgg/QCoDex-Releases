#include <qcodex/localization/message.hpp>
#include "map_names.hpp"
#include "../name_exchange_rules.hpp"
#include "../composition/roster_names.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <format>

namespace qcodex::asset_readers::ff25::catalog_detail {
    namespace ff = native::fastfile;
    namespace {
        class MapInputLease final : public asset::ISourceLease {
        public:
            std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
            std::filesystem::path patch;
            bool patch_present = false;
            bool verify(diagnostics::Failure &operation_failure) const override {
                std::filesystem::file_status status;
                if (!io::query_status(patch, status, operation_failure)) {
                    return false;
                }
                if (std::filesystem::exists(status) != patch_present) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        localization::message(
                            "message.map-names.map_patch_membership_changed_before_name_publication")};
                    return false;
                }
                for (const auto &file : files) {
                    if (!file->verify(operation_failure)) {
                        return false;
                    }
                }
                return true;
            }
        };
    } // namespace
    bool verified_map_name(const std::filesystem::path &source,
        std::uint64_t key,
        std::optional<std::string> &operation_output,
        diagnostics::Failure &operation_failure) {
        if (!io::filename_equals(source.extension(), L".ff")) {
            operation_output = std::optional<std::string>{};
            return true;
        }
        std::string stem;
        if (!io::encode_path(source.stem(), stem, operation_failure)) {
            return false;
        }
        if ((name_exchange::asset_hash(stem) & 0x7fffffffffffffff) != key) {
            operation_output = std::optional<std::string>{};
            return true;
        }
        operation_output = std::move(stem);
        return true;
    }
    bool MapNames::read(const source::SourceContext &installation,
        std::span<const asset::DisplayNameTarget> targets,
        asset::SourceDisplayNames &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        LocalizationCache &languages) const try {
        asset::SourceDisplayNames result;
        if (!references) {
            operation_failure = {"references_required", "Map names require a frozen catalog view"};
            return false;
        }
        roster_names::LookupCache lookups;
        for (const auto &target : targets) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &ref = target.asset;
            if (ref.type_id != "native:25:02dbd7a1" || !ref.native_key || ref.object_key) {
                continue;
            }
            std::filesystem::path path;
            if (!ff::checked_source_path(installation, ref.source_path, path, operation_failure)) {
                return false;
            }
            std::string stem;
            if (!io::encode_path(path.stem(), stem, operation_failure)) {
                return false;
            }
            const auto key = name_exchange::asset_hash(stem) & 0x7fffffffffffffff;
            if (ref.native_key != std::format("0x{:016x}", key)) {
                continue;
            }
            asset::SourceReceipt receipt;
            if (!ref.source_observation) {
                // 没有持久化观察时保留完整正文校验。读取器复用同轮扫描目录，并核对补丁成员和租约。
                std::shared_ptr<const ff::SourceInput> input;
                if (!packages.inputs().read(installation, path, input, operation_failure, stop, {})) {
                    return false;
                }
                if (input->receipt.input_sha256 != ref.source_revision) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.map-names.map_input_differs_from_its_indexed_body")};
                    return false;
                }
                receipt = input->receipt;
            } else {
                auto stamp = std::make_shared<MapInputLease>();
                stamp->patch = path;
                stamp->patch.replace_extension(L".fp");
                std::filesystem::file_status patch_status;
                if (!io::query_status(stamp->patch, patch_status, operation_failure)) {
                    return false;
                }
                stamp->patch_present = std::filesystem::exists(patch_status);
                io::ReadOnlyFile read_3;
                if (!io::ReadOnlyFile::open(path, read_3, operation_failure)) {
                    return false;
                }
                stamp->files.push_back(std::make_shared<io::ReadOnlyFile>(std::move(read_3)));
                if (stamp->patch_present) {
                    io::ReadOnlyFile read_4;
                    if (!io::ReadOnlyFile::open(stamp->patch, read_4, operation_failure)) {
                        return false;
                    }
                    stamp->files.push_back(std::make_shared<io::ReadOnlyFile>(std::move(read_4)));
                }
                std::vector<asset::SourceComponent> components;
                for (const auto &file : stamp->files) {
                    const auto &observation = file->opened_observation();
                    components.push_back({file->path(), observation.size, observation.revision_key()});
                }
                std::optional<std::string> current;
                if (!ff::input_observation(components, current, operation_failure)) {
                    return false;
                }
                if (current != ref.source_observation) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        localization::message(
                            "message.map-names.map_display_name_source_differs_from_the_indexed_occurrence")};
                    return false;
                }
                receipt.identity = installation.identity;
                receipt.adapter_revision = ref.adapter_revision;
                receipt.reader_revision = ref.reader_revision;
                receipt.path = path;
                receipt.format = "IWffa100";
                receipt.input_sha256 = ref.source_revision;
                receipt.components = std::move(components);
                receipt.observation_key = ref.source_observation;
                receipt.lease = stamp;
                receipt.patched = ff::patch_payload(stamp->files) != nullptr;
                receipt.membership.push_back({stamp->patch, stamp->patch_present});
            }
            result.sources.push_back(std::move(receipt));
            asset::OccurrenceDisplayNames entry;
            entry.asset = ref;
            entry.names.internal_name = stem;
            // Candidate identity is verified against the actual localize record key;
            // aliases and build-specific suffix substitutions are not inferred.
            const auto localized = name_exchange::asset_hash("PRESENCE/" + stem) & 0x7fffffffffffffff;
            roster_names::Tables labels;
            if (!roster_names::read(installation,
                    ref,
                    *references,
                    packages,
                    std::span(&localized, 1),
                    cache,
                    labels,
                    operation_failure,
                    stop,
                    &languages,
                    &lookups)) {
                return false;
            }
            entry.names = labels.lookup(localized, stem);
            result.sources.insert(result.sources.end(), labels.sources.begin(), labels.sources.end());
            result.lookups.insert(result.lookups.end(), labels.lookups.begin(), labels.lookups.end());
            result.entries.push_back(std::move(entry));
        }
        for (const auto &source : result.sources) {
            if (!source.lease->verify(operation_failure)) {
                return false;
            }
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;

    } catch (const std::system_error &error) {
        operation_failure = diagnostics::Failure{
            "io_error", io::error_message(error.code()), diagnostics::FailureKind::error, error.code()};
        return false;
    }
} // namespace qcodex::asset_readers::ff25::catalog_detail
