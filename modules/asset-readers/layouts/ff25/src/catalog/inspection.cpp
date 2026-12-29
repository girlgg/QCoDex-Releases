#include <qcodex/localization/message.hpp>
#include "inspection.hpp"
#include "bounded.hpp"
#include "map_names.hpp"
#include <qcodex/asset_readers/ff25/names.hpp>
#include "source_types.hpp"
#include "../native/fastfile/asset_directory.hpp"
#include "../native/model_record.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <format>
#include <map>
#include <chrono>
#include <charconv>

namespace qcodex::asset_readers::ff25 {
    asset::NameEvidence model_name_evidence(native::fastfile::ModelName &record, const std::string &revision) {
        return {std::move(record.name),
            asset::NameKind::direct,
            "asset",
            std::format("{:016x}", record.key & 0x7fffffffffffffff),
            "fnv-layout25:xmodel.name+8:utf8:v2",
            revision};
    }

    namespace {
        namespace ff = native::fastfile;
        /** @brief 完整核对槽位后才交给目录写入；无法读取的来源交由常规名称任务诊断和重试。 */
        bool prepare_names(const ff::PackageLoader &packages,
            const source::SourceContext &installation,
            const std::shared_ptr<const ff::RangedSource> &prepared,
            ff::ModelNames &names,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &input = prepared->input;
            const auto &entries = input.directory.assets;
            if (std::ranges::find(entries, 0xddc67364u, &ff::AssetRange::type_hash) == entries.end()) {
                return true;
            }
            if (!packages.open_names(installation, prepared, names, failure, stop, true)) {
                return false;
            }
            if (names.source.input_sha256 != input.receipt.input_sha256 || names.declared_slots != entries.size() ||
                !names.source.lease || !names.source.lease->verify(failure)) {
                return false;
            }
            std::ranges::sort(names.names, {}, &ff::ModelName::ordinal);
            std::optional<std::size_t> last;
            for (const auto &name : names.names) {
                if (name.ordinal >= entries.size() || last == name.ordinal || name.name.empty() ||
                    name.type_hash != entries[name.ordinal].type_hash || name.key != entries[name.ordinal].key) {
                    return false;
                }
                last = name.ordinal;
            }
            return true;
        }

        bool append(asset::SourceInspection &result,
            const ff::SourceInput &input,
            const ModelLayouts &layouts,
            std::optional<native::EmbeddedRegion> region,
            asset::SourceObjectContent &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            std::map<std::string, std::uint64_t> &counts,
            asset::ISourceIndexSink *sink,
            std::span<const std::uint32_t> selected,
            std::uint64_t &physical_slots,
            std::span<ff::ModelName> names = {}) {
            result.timings.transport_ms += input.timings.transport_ms;
            result.timings.input_hash_ms += input.timings.input_hash_ms;
            result.timings.patch_ms += input.timings.patch_ms;
            const auto since = std::chrono::steady_clock::now();
            const auto &index = input.directory;
            result.timings.directory_ms += input.timings.directory_ms;
            const auto base = physical_slots;
            physical_slots += index.assets.size();
            result.effective_body_bytes += input.payload.body.size();
            result.scriptstring_slots += index.scriptstrings;
            result.indexed_body_bytes += input.payload.body.size();
            for (std::size_t n = 0; n < index.assets.size(); ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &e = index.assets[n];
                if (!selected.empty() && std::ranges::find(selected, e.type_hash) == selected.end()) {
                    continue;
                }
                ++result.declared_asset_slots;
                asset::SourceIdentityEntry entry{
                    base + n, std::format("native:25:{:08x}", e.type_hash), std::format("0x{:016x}", e.key), true};
                entry.normalized_name_key = asset_name_key(e.key);
                if (!names.empty() && names.front().ordinal == n) {
                    entry.file_names.push_back(model_name_evidence(names.front(), input.receipt.input_sha256));
                    names = names.subspan(1);
                }
                if (!region && e.type_hash == 0x02dbd7a1) {
                    std::optional<std::string> display_name;
                    if (!catalog_detail::verified_map_name(
                            input.receipt.path, e.key, display_name, operation_failure)) {
                        return false;
                    }
                    entry.display_name = std::move(display_name);
                }
                if (const auto kind = catalog_detail::localized_kind(e.type_hash);
                    kind && layouts.feature_failure.code.empty()) {
                    entry.text_available = e.size >= layouts.features.roots.at(*kind).fallback->wire.size;
                }
                if (region) {
                    entry.object_key = std::format("{:016x}:{}", region->key, region->ordinal);
                    entry.input_sha256 = input.receipt.input_sha256;
                }

                entry.payload = {"native",
                    region ? "ff25.xsub-zone-occurrence" : "ff25.zone-occurrence",
                    3,
                    ff::Bytes(region ? 40 : 0)};
                const auto write_locator_field = [&](std::size_t at, std::uint64_t value, std::size_t count = 8) {
                    for (std::size_t b = 0; b < count; ++b) {
                        entry.payload.bytes[at + b] = static_cast<std::uint8_t>(value >> (8 * b));
                    }
                };
                if (region) {
                    write_locator_field(0, n);
                    write_locator_field(8, region->ordinal);
                    write_locator_field(16, region->key);
                    write_locator_field(24, region->offset);
                    write_locator_field(32, region->size);
                }

                ++counts[entry.type_id];
                if (sink) {
                    if (!sink->entry(std::move(entry), operation_failure)) {
                        return false;
                    }
                } else {
                    result.native_entries.push_back(std::move(entry));
                }
            }
            result.timings.directory_ms +=
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count();
            operation_output = asset::SourceObjectContent{input.receipt.input_sha256, base, index.assets.size()};
            return true;
        }
        void types(asset::SourceInspection &result, const std::map<std::string, std::uint64_t> &counts) {
            for (const auto &[id, count] : counts) {
                const auto type = std::ranges::find_if(source_types, [&](const auto &t) {
                    return std::format("native:25:{:08x}", t.hash) == id;
                });
                const auto name = type == std::end(source_types) ? std::optional<std::string>{}
                                                                 : std::optional<std::string>{type->name};
                result.types.push_back({id, "0x" + id.substr(10), name, name.value_or("type_" + id.substr(10)), count});
            }
        }
    } // namespace
    bool inspect_source(const ff::PackageLoader &packages,
        const ModelLayouts &layouts,
        const source::SourceContext &installation,
        const std::filesystem::path &selected,
        asset::SourceInspection &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress,
        asset::ISourceIndexSink *sink,
        std::span<const std::string> types_filter) {
        const auto &inputs = packages.inputs();
        std::filesystem::path path;
        if (!ff::checked_source_path(installation, selected, path, operation_failure)) {
            return false;
        }
        asset::SourceInspection result;
        result.index_complete = true;
        std::map<std::string, std::uint64_t> counts;
        result.indexed_types.assign(types_filter.begin(), types_filter.end());
        result.selected_types_complete = !types_filter.empty();
        std::vector<std::uint32_t> selected_types;
        std::uint64_t physical_slots = 0;
        for (const auto &id : types_filter) {
            std::uint32_t hash = 0;
            if (id.size() != 18 || !id.starts_with("native:25:")) {
                operation_failure = diagnostics::Failure{"invalid_asset_type",
                    qcodex::localization::message(
                        "message.inspection.expected_native_25_followed_by_eight_hexadecimal_digits")};
                return false;
            }
            const auto parsed = std::from_chars(id.data() + 10, id.data() + 18, hash, 16);
            if (parsed.ec != std::errc{} || parsed.ptr != id.data() + 18) {
                operation_failure = diagnostics::Failure{
                    "invalid_asset_type", qcodex::localization::message("message.inspection.invalid_type_hash")};
                return false;
            }
            selected_types.push_back(hash);
        }
        if (!native::container_source(path)) {
            ff::SourceInput directory;
            std::shared_ptr<const ff::RangedSource> prepared;
            ff::ModelNames names;
            if (sink && types_filter.empty()) {
                diagnostics::Failure name_failure;
                if (inputs.index_input(installation, path, prepared, name_failure, stop, progress) &&
                    prepare_names(packages, installation, prepared, names, name_failure, stop)) {
                    result.file_name_reader_revision = model_names_revision;
                } else {
                    names = {};
                    if (stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                }
            }
            if (!prepared && !inputs.open(installation, path, directory, operation_failure, stop, progress, {}, true)) {
                return false;
            }
            const auto &input = prepared ? prepared->input : directory;
            // 入口模式声明与模型名共享本次扫描固定的目录、补丁和正文页。
            // 仅有 streaminginfo 的分区由可达请求按需投影，不在扫描时遍历所有分区。
            if (prepared && std::ranges::any_of(input.directory.assets, [](const auto &asset) {
                return asset.type_hash == 0x29c39002;
            })) {
                ff::PackageLoader::RequestBatch pending;
                ff::SourceRequestFields fields;
                diagnostics::Failure issue;
                if (packages.open_source_requests(installation, prepared, pending, fields, issue, stop)) {
                    packages.flush_requests(pending, stop);
                } else if (stop.stop_requested() || issue.code == "source_changed" ||
                    issue.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = std::move(issue);
                    return false;
                }
            }
            static_cast<asset::SourceReceipt &>(result) = input.receipt;
            if (names.source.lease) {
                result.lease = names.source.lease;
            }
            if (progress) {
                progress({asset::SourcePhase::directory, 0, 0});
            }
            if (sink && !sink->begin(result, operation_failure)) {
                return false;
            }
            asset::SourceObjectContent operation_checked;
            if (!append(result,
                    input,
                    layouts,
                    {},
                    operation_checked,
                    operation_failure,
                    stop,
                    counts,
                    sink,
                    selected_types,
                    physical_slots,
                    names.names)) {
                return false;
            }
        } else {
            const bool objects_only = installation.identity == ff::container_description().identity;
            const auto desc = objects_only ? ff::container_description() : ff::source_description();
            qcodex::asset_readers::ff25::native::ContainerDirectory directory;
            if (!native::ContainerDirectory::open(path, directory, operation_failure, stop)) {
                return false;
            }
            result.identity = desc.identity;
            result.adapter_revision = desc.adapter_revision;
            result.reader_revision = desc.reader_revision;
            result.path = path;
            result.format = directory.remote() ? "ff25-kapi23-cdn-catalog" : "ff25-xsub-v23";
            const auto &file = directory.file();
            result.components.push_back(
                {file->path(), file->opened_observation().size, file->opened_observation().revision_key()});
            std::optional<std::string> observation;
            if (!ff::input_observation(result.components, observation, operation_failure)) {
                return false;
            }
            result.observation_key = std::move(observation);
            result.lease = ff::source_lease({file});
            if (!result.observation_key) {
                operation_failure = {"source_changed", "Container has no stable observation"};
                return false;
            }
            std::optional<std::string> indexed_revision;
            const std::array files{file};
            if (!ff::indexed_input_revision(installation, desc, files, stop, indexed_revision, operation_failure)) {
                return false;
            }
            result.input_sha256 = indexed_revision ? *indexed_revision : *result.observation_key;
            if (sink && !sink->begin(result, operation_failure)) {
                return false;
            }
            for (std::uint64_t first = 0; first < directory.count();) {
                const auto count =
                    static_cast<std::size_t>((std::min)(directory.count() - first, std::uint64_t{262144}));
                qcodex::asset_readers::ff25::native::fastfile::Bytes raw;
                if (!directory.rows(first, count, raw, operation_failure, stop)) {
                    return false;
                }
                std::vector<std::uint8_t> flags(count, 0);
                if (!objects_only) {
                    std::vector<std::uint8_t> values;
                    if (!directory.fastfile_flags(raw, values, operation_failure, stop)) {
                        return false;
                    }
                    flags = std::move(values);
                }
                for (std::size_t n = 0; n < count; ++n) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto row = ff::ByteSpan(raw).subspan(n * 20, 20);
                    asset::SourceObject object;
                    if (!directory.object(row, first + n, object, operation_failure)) {
                        return false;
                    }
                    bool embedded = false;
                    if (flags[n] != 0) {
                        bool magic;
                        if (!directory.fastfile_magic(object, magic, operation_failure, stop)) {
                            return false;
                        }
                        embedded = magic;
                    }
                    const auto before = result.declared_asset_slots;
                    if (embedded) {
                        object.format = "ff25-fastfile-iwffa100";
                        native::EmbeddedInput embedded_input;
                        if (!directory.embedded_input(row, object.ordinal, embedded_input, operation_failure)) {
                            return false;
                        }
                        const auto region = embedded_input.region();
                        ff::SourceInput input;
                        if (!inputs.open_embedded(
                                embedded_input, result.input_sha256, input, operation_failure, stop, progress)) {
                            return false;
                        }
                        asset::SourceObjectContent content;
                        if (!append(result,
                                input,
                                layouts,
                                region,
                                content,
                                operation_failure,
                                stop,
                                counts,
                                sink,
                                selected_types,
                                physical_slots)) {
                            return false;
                        }
                        object.content = std::move(content);
                    }
                    if (selected_types.empty() || result.declared_asset_slots != before) {
                        if (sink) {
                            if (!sink->object(std::move(object), operation_failure)) {
                                return false;
                            }
                        } else {
                            result.objects.push_back(std::move(object));
                        }
                    }
                }
                first += count;
                if (progress) {
                    progress({asset::SourcePhase::directory, first, directory.count()});
                }
            }
        }
        if (sink && types_filter.empty() && !counts.contains("native:25:ddc67364") &&
            result.format == "ff25-xsub-v23") {
            result.file_name_reader_revision = model_names_revision;
        }
        types(result, counts);
        // 普通 FF 和容器的索引结果均只保留元数据与文件 / decoder 租约；目录窗口已离开作用域。
        std::uint64_t retained = sizeof(asset::SourceIndex) + 4096 + result.types.size() * 512;
        for (const auto &component : result.components) {
            retained += 4096 + component.path.native().capacity() * sizeof(wchar_t) * 2;
        }
        for (const auto &member : result.membership) {
            retained += sizeof(member) + member.path.native().capacity() * sizeof(wchar_t) * 2;
        }
        result.retained_memory_bytes = retained;
        if (!result.lease->verify(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (progress) {
            progress({asset::SourcePhase::directory, result.declared_asset_slots, result.declared_asset_slots});
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25
