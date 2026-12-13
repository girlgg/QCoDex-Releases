#include <qcodex/localization/message.hpp>
#include "record.hpp"
#include "../native/fastfile/zone/source_requests.hpp"
#include "../native/world_transients.hpp"
#include "../name_exchange_rules.hpp"
#include <qcodex/io/path.hpp>
#include <format>
#include <map>

namespace qcodex::asset_readers::ff25::catalog_detail {
    namespace {
        using namespace native::fastfile;
        using View = zone::View;

        bool string(const PackageGraph &graph,
            View row,
            std::size_t offset,
            std::string &operation_output,
            diagnostics::Failure &operation_failure) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
            if (!graph.resolve(row, offset, view, operation_failure)) {
                return false;
            }
            if (!view) {
                operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                    qcodex::localization::message("message.record-streaming.name_materialization_binding_missing")};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
            if (!graph.bytes(*view, bytes, operation_failure)) {
                return false;
            }
            if (bytes.empty() || bytes.back() != 0) {
                operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                    qcodex::localization::message("message.record-streaming.name_is_unterminated")};
                return false;
            }
            bytes = bytes.first(bytes.size() - 1);
            if (bytes.empty() || std::ranges::find(bytes, 0) != bytes.end()) {
                operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                    qcodex::localization::message(
                        "message.record-streaming.name_is_empty_or_contains_an_embedded_terminator")};
                return false;
            }
            std::string out(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            if (!io::valid_utf8(out)) {
                operation_failure = diagnostics::Failure{
                    "invalid_streaminginfo", localization::message("message.record-streaming.name_is_not_utf_8")};
                return false;
            }
            operation_output = std::move(out);
            return true;
        }
        bool array(const PackageGraph &graph,
            View metadata,
            std::size_t at,
            std::size_t count,
            std::size_t stride,
            std::optional<View> &operation_output,
            diagnostics::Failure &operation_failure) {
            if (!count) {
                operation_output = std::optional<View>{};
                return true;
            }
            if (count > SIZE_MAX / stride) {
                operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                    qcodex::localization::message("message.record-streaming.catalog_array_size_overflow")};
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
            if (!graph.resolve(metadata, at, view, operation_failure)) {
                return false;
            }
            if (!view) {
                operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                    qcodex::localization::message(
                        "message.record-streaming.catalog_array_materialization_binding_missing")};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_1;
            if (!graph.bytes(*view, read_1, operation_failure)) {
                return false;
            }
            if (std::move(read_1).size() != count * stride) {
                operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                    qcodex::localization::message(
                        "message.record-streaming.catalog_array_length_does_not_match_its_declaration")};
                return false;
            }
            operation_output = std::move(view);
            return true;
        }
    } // namespace
    bool streaming_record(const native::fastfile::PackageGraph &graph,
        View header,
        asset::RecordData &data,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto *root = native::streaming_header_layout(graph, header, operation_failure);
        if (!root) {
            return false;
        }
        const auto directory_slot = static_cast<std::uint32_t>(root->child("directory")->offset);
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan body;
        if (!graph.bytes(header, body, operation_failure)) {
            return false;
        }
        data.bytes.assign(body.begin(), body.end());
        data.record_size = root->wire.size;
        std::size_t files = 0, asset_count = 0, without_file = 0;
        std::vector<native::TransientFile> declared_files;
        std::map<std::pair<std::uint32_t, std::uint64_t>, std::size_t> indexed;
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> metadata;
        if (!graph.resolve(header, directory_slot, metadata, operation_failure)) {
            return false;
        }
        if (!metadata) {
            std::uint64_t read_1;
            if (!u64(body, directory_slot, read_1, operation_failure)) {
                return false;
            }
            if (read_1) {
                operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                    qcodex::localization::message(
                        "message.record-streaming.streaminginfo_metadata_materialization_binding_missing")};
                return false;
            }

        } else {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
            if (!graph.bytes(*metadata, bytes, operation_failure)) {
                return false;
            }
            const auto *layout = native::streaming_metadata_layout(graph, *metadata, operation_failure);
            if (!layout) {
                return false;
            }
            const auto &file_field = *layout->child("file_rows");
            const auto &asset_field = *layout->child("asset_rows");
            const auto &row_layout = *asset_field.element;
            const auto &type = row_layout.wire.fields.at("type");
            const auto &file_index = row_layout.wire.fields.at("file_index");
            const auto &name = *row_layout.child("name_or_key");
            const auto &when = *name.condition;
            const bool indexed_types = type.width == sizeof(std::uint16_t);
            std::uint32_t read_2;
            if (!u32(bytes, file_field.count_offset, read_2, operation_failure)) {
                return false;
            }
            files = read_2;
            std::uint32_t read_3;
            if (!u32(bytes, asset_field.count_offset, read_3, operation_failure)) {
                return false;
            }
            asset_count = read_3;
            if (files > UINT16_MAX || asset_count > 1'000'000) {
                operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                    qcodex::localization::message(
                        "message.record-streaming.streaminginfo_count_exceeds_the_configured_read_limit")};
                return false;
            }
            if (!native::read_transient_files(graph, header, declared_files, operation_failure, stop)) {
                return false;
            }
            std::optional<View> read_4;
            if (!array(
                    graph, *metadata, asset_field.offset, asset_count, asset_field.stride, read_4, operation_failure)) {
                return false;
            }
            if (const auto rows = std::move(read_4)) {
                for (std::size_t i = 0; i < asset_count; ++i) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    qcodex::asset_readers::ff25::native::fastfile::zone::View row;
                    if (!graph.subview(*rows, i * asset_field.stride, asset_field.stride, row, operation_failure)) {
                        return false;
                    }
                    qcodex::asset_readers::ff25::native::fastfile::ByteSpan b;
                    if (!graph.bytes(row, b, operation_failure)) {
                        return false;
                    }
                    std::optional<std::uint32_t> kind;
                    if (indexed_types) {
                        kind = zone::indexed_type_kind(zone::decode<std::uint16_t>(b.subspan(type.offset, type.width)));
                    } else {
                        std::uint32_t type_hash;
                        if (!u32(b, type.offset, type_hash, operation_failure)) {
                            return false;
                        }
                        kind = zone::type_kind(type_hash);
                    }
                    if (!kind) {
                        operation_failure = diagnostics::Failure{"semantic_unknown",
                            qcodex::localization::message(
                                "message.record-streaming.transient_mapping_type_is_not_registered")};
                        return false;
                    }
                    std::uint32_t file = 0;
                    if (file_index.width == sizeof(std::uint32_t)) {
                        if (!u32(b, file_index.offset, file, operation_failure)) {
                            return false;
                        }
                    } else {
                        file = zone::decode<std::uint16_t>(b.subspan(file_index.offset, file_index.width));
                    }
                    if (file == row_layout.constants.at("absent_file")) {
                        ++without_file;
                        continue;
                    }
                    if (file >= files) {
                        operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                            qcodex::localization::message(
                                "message.record-streaming.transient_asset_file_index_out_of_range")};
                        return false;
                    }
                    std::uint64_t hash = 0;
                    const bool selected = std::ranges::find(when.values, *kind & when.mask) != when.values.end();
                    if (selected != when.invert) {
                        std::string logical_name;
                        if (!string(graph, row, name.offset, logical_name, operation_failure)) {
                            return false;
                        }
                        hash = name_exchange::asset_hash(logical_name);
                    } else {
                        std::uint64_t key;
                        if (!u64(b, name.offset, key, operation_failure)) {
                            return false;
                        }
                        hash = key;
                    }
                    hash &= zone::name_mask;
                    const auto [it, inserted] = indexed.emplace(std::pair{*kind, hash}, file);
                    if (!inserted && it->second != file) {
                        operation_failure = diagnostics::Failure{"ambiguous_input",
                            qcodex::localization::message(
                                "message.record-streaming.transient_assets_of_the_same_type_point_to_different_files")};
                        return false;
                    }
                }
            }
        }
        // 嵌套文件依赖按原生文件索引保留，与 World 分区读取共用。
        for (const auto &file : declared_files) {
            data.dependencies.push_back({directory_slot, "fastfile", file.name, "declared_transient_file"});
        }
        data.fields.push_back({directory_slot,
            8,
            "resolved_transient_directory",
            std::format(
                "files={}, assets={}, indexed={}, without_file={}", files, asset_count, indexed.size(), without_file)});
        data.diagnostics.push_back({"transient_directory",
            qcodex::localization::message(
                "message.record-streaming.transient_files_and_type_specific_asset_mappings_resolved_using_materialization_bindings_other_streaminginfo")});

        return true;
    }
} // namespace qcodex::asset_readers::ff25::catalog_detail
