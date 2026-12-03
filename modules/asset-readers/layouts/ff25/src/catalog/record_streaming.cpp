#include <qcodex/localization/message.hpp>
#include "record.hpp"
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
            std::string &operation_output,
            diagnostics::Failure &operation_failure) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
            if (!graph.resolve(row, 0, view, operation_failure)) {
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
        if (header.size != 0x90) {
            operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                qcodex::localization::message("message.record-streaming.streaminginfo_header_must_be_144_bytes")};
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan body;
        if (!graph.bytes(header, body, operation_failure)) {
            return false;
        }
        data.bytes.assign(body.begin(), body.end());
        data.record_size = 0x90;
        std::size_t files = 0, asset_count = 0, without_file = 0;
        std::vector<native::TransientFile> declared_files;
        std::map<std::pair<std::uint32_t, std::uint64_t>, std::size_t> indexed;
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> metadata;
        if (!graph.resolve(header, 0x80, metadata, operation_failure)) {
            return false;
        }
        if (!metadata) {
            std::uint64_t read_1;
            if (!u64(body, 0x80, read_1, operation_failure)) {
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
            qcodex::asset_readers::ff25::native::fastfile::zone::StreamingDirectoryLayout layout;
            if (!zone::streaming_directory_layout(bytes.size(), layout, operation_failure)) {
                return false;
            }
            std::uint32_t read_2;
            if (!u32(bytes, layout.file_count, read_2, operation_failure)) {
                return false;
            }
            files = read_2;
            std::uint32_t read_3;
            if (!u32(bytes, layout.asset_count, read_3, operation_failure)) {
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
            if (!array(graph, *metadata, layout.asset_rows, asset_count, 16, read_4, operation_failure)) {
                return false;
            }
            if (const auto rows = std::move(read_4)) {
                for (std::size_t i = 0; i < asset_count; ++i) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    qcodex::asset_readers::ff25::native::fastfile::zone::View row;
                    if (!graph.subview(*rows, i * 16, 16, row, operation_failure)) {
                        return false;
                    }
                    qcodex::asset_readers::ff25::native::fastfile::ByteSpan b;
                    if (!graph.bytes(row, b, operation_failure)) {
                        return false;
                    }
                    std::optional<std::uint32_t> kind;
                    if (layout.indexed_types) {
                        kind = zone::indexed_type_kind(zone::decode<std::uint16_t>(b.subspan(12, 2)));
                    } else {
                        std::uint32_t type;
                        if (!u32(b, 8, type, operation_failure)) {
                            return false;
                        }
                        kind = zone::type_kind(type);
                    }
                    if (!kind) {
                        operation_failure = diagnostics::Failure{"semantic_unknown",
                            qcodex::localization::message(
                                "message.record-streaming.transient_mapping_type_is_not_registered")};
                        return false;
                    }
                    std::uint32_t file = 0;
                    if (layout.indexed_types) {
                        std::uint32_t index;
                        if (!u32(b, 8, index, operation_failure)) {
                            return false;
                        }
                        file = index;
                    } else {
                        file = zone::decode<std::uint16_t>(b.subspan(12, 2));
                    }
                    if (file == (layout.indexed_types ? UINT32_MAX : UINT16_MAX)) {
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
                    if (*kind == 8 || *kind == 56 || *kind == 57 || *kind == 114) {
                        std::string name;
                        if (!string(graph, row, name, operation_failure)) {
                            return false;
                        }
                        hash = name_exchange::asset_hash(name);
                    } else {
                        std::uint64_t key;
                        if (!u64(b, 0, key, operation_failure)) {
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
        // +0x80 指向已验证的目录。嵌套文件依赖按原生文件索引保留，
        // 与普通 World 打开各分区所用的表一致。
        for (const auto &file : declared_files) {
            data.dependencies.push_back({0x80, "fastfile", file.name, "declared_transient_file"});
        }
        data.fields.push_back({0x80,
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
