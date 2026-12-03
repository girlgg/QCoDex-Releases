#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "asset_directory.hpp"
#include "patch.hpp"
#include "zone/zone.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <limits>
#include <algorithm>

namespace qcodex::asset_readers::ff25::native::fastfile {
    namespace {
        diagnostics::Failure invalid(localization::Text text) {
            return {"invalid_asset_metadata", std::move(text)};
        }
        class Tables {
        public:
            explicit Tables(ByteSpan input) : bytes(input) {}
            bool range(std::size_t at, std::size_t count, diagnostics::Failure &operation_failure) const {
                if (at > this->bytes.size() || count > this->bytes.size() - at) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.asset-directory.metadata_table_exceeds_its_blob"));
                    return false;
                }
                return true;
            }
            bool word(std::size_t at, std::uint16_t &operation_output, diagnostics::Failure &operation_failure) const {
                if (!range(at, 2, operation_failure)) {
                    return false;
                }

                operation_output = std::uint16_t(this->bytes[at]) | (std::uint16_t(this->bytes[at + 1]) << 8);
                return true;
            }
            bool dword(std::size_t at, std::uint32_t &operation_output, diagnostics::Failure &operation_failure) const {
                if (!range(at, 4, operation_failure)) {
                    return false;
                }

                std::uint32_t validation_value;
                if (!u32(this->bytes, at, validation_value, operation_failure)) {
                    return false;
                }
                operation_output = validation_value;
                return true;
            }
            bool qword(std::size_t at, std::uint64_t &operation_output, diagnostics::Failure &operation_failure) const {
                if (!range(at, 8, operation_failure)) {
                    return false;
                }

                std::uint64_t validation_value;
                if (!u64(this->bytes, at, validation_value, operation_failure)) {
                    return false;
                }
                operation_output = validation_value;
                return true;
            }
            bool target(std::size_t at, std::size_t &operation_output, diagnostics::Failure &operation_failure) const {
                std::uint32_t distance;
                if (!dword(at, distance, operation_failure)) {
                    return false;
                }
                if (!distance || distance > this->bytes.size() - at) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.asset-directory.invalid_relative_metadata_pointer"));
                    return false;
                }
                operation_output = at + distance;
                return true;
            }
            bool field(std::size_t object,
                std::size_t index,
                std::size_t width,
                std::optional<std::size_t> &operation_output,
                diagnostics::Failure &operation_failure) const {
                std::uint32_t raw_distance;
                if (!dword(object, raw_distance, operation_failure)) {
                    return false;
                }
                const auto distance = static_cast<std::int32_t>(raw_distance);
                const auto table = static_cast<std::int64_t>(object) - distance;
                if (table < 0 || static_cast<std::uint64_t>(table) > this->bytes.size()) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.asset-directory.invalid_metadata_vtable_pointer"));
                    return false;
                }
                const auto at = static_cast<std::size_t>(table);
                std::uint16_t length;
                if (!word(at, length, operation_failure)) {
                    return false;
                }
                std::uint16_t extent;
                if (!word(at + 2, extent, operation_failure)) {
                    return false;
                }
                if (length < 4 || (length & 1) || extent < 4) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.asset-directory.invalid_metadata_table_extent"));
                    return false;
                }
                if (!range(at, length, operation_failure)) {
                    return false;
                }

                if (!range(object, extent, operation_failure)) {
                    return false;
                }

                if (index >= (length - 4) / 2) {
                    operation_output = std::optional<std::size_t>{};
                    return true;
                }
                std::uint16_t offset;
                if (!word(at + 4 + index * 2, offset, operation_failure)) {
                    return false;
                }
                if (!offset) {
                    operation_output = std::optional<std::size_t>{};
                    return true;
                }
                if (offset < 4 || offset > extent || width > extent - offset) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.asset-directory.metadata_field_exceeds_its_object"));
                    return false;
                }
                operation_output = std::optional<std::size_t>(object + offset);
                return true;
            }

        private:
            ByteSpan bytes;
        };
    } // namespace
    bool asset_directory(const NativePayload &payload,
        AssetDirectory &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Ff25::ReadAssetDirectory);
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (payload.metadata_blob_offset > payload.metadata.size()) {
            operation_failure = invalid(
                qcodex::localization::message("message.asset-directory.effective_metadata_blob_offset_is_invalid"));
            return false;
        }
        const auto bytes = ByteSpan(payload.metadata).subspan(payload.metadata_blob_offset);
        const Tables tables(bytes);
        std::size_t root;
        if (!tables.target(0, root, operation_failure)) {
            return false;
        }
        std::optional<std::size_t> vector_field;
        if (!tables.field(root, 0, 4, vector_field, operation_failure)) {
            return false;
        }
        std::size_t vector = 0;
        std::uint64_t count = 0;
        if (vector_field) {
            std::size_t target;
            if (!tables.target(*vector_field, target, operation_failure)) {
                return false;
            }
            vector = target;
            std::uint32_t length;
            if (!tables.dword(vector, length, operation_failure)) {
                return false;
            }
            count = length;
        }
        if (count > SIZE_MAX / 4 || count > SIZE_MAX / sizeof(AssetRange)) {
            operation_failure = invalid(
                qcodex::localization::message("message.asset-directory.metadata_asset_count_exceeds_address_space"));
            return false;
        }
        if (vector_field) {
            if (!tables.range(vector + 4, static_cast<std::size_t>(count) * 4, operation_failure)) {
                return false;
            }
        }
        AssetDirectory out;
        out.assets.reserve(static_cast<std::size_t>(count));
        for (std::size_t n = 0; n < count; ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::size_t object;
            if (!tables.target(vector + 4 + n * 4, object, operation_failure)) {
                return false;
            }
            std::optional<std::size_t> key;
            if (!tables.field(object, 0, 8, key, operation_failure)) {
                return false;
            }
            std::optional<std::size_t> type;
            if (!tables.field(object, 1, 4, type, operation_failure)) {
                return false;
            }
            std::optional<std::size_t> length;
            if (!tables.field(object, 2, 4, length, operation_failure)) {
                return false;
            }
            AssetRange row;
            if (key) {
                std::uint64_t value;
                if (!tables.qword(*key, value, operation_failure)) {
                    return false;
                }
                row.key = value;
            }
            if (type) {
                std::uint32_t value;
                if (!tables.dword(*type, value, operation_failure)) {
                    return false;
                }
                row.type_hash = value;
            }
            if (length) {
                std::uint32_t value;
                if (!tables.dword(*length, value, operation_failure)) {
                    return false;
                }
                row.size = value;
            }
            out.assets.push_back(row);
        }
        operation_output = std::move(out);
        return true;
    }
    bool prepare_asset_directory(const NativePayload &payload,
        AssetDirectory &out,
        std::shared_ptr<const zone::PreparedDirectory> &prepared,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::uint32_t count, scriptstrings;
        if (payload.body.size() < 48) {
            operation_failure = invalid(
                localization::message("message.asset-directory.metadata_asset_count_differs_from_its_body_directory"));
            return false;
        }
        if (!u32(payload.body, 16, count, operation_failure) ||
            !u32(payload.body, 0, scriptstrings, operation_failure)) {
            return false;
        }
        if (count != out.assets.size()) {
            operation_failure = invalid(
                localization::message("message.asset-directory.metadata_asset_count_differs_from_its_body_directory"));
            return false;
        }
        out.scriptstrings = scriptstrings;
        std::uint64_t serialized = 0;
        for (const auto &row : out.assets) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            if (serialized > payload.body.size() || row.size > payload.body.size() - serialized) {
                operation_failure =
                    invalid(localization::message("message.asset-directory.asset_lengths_exceed_the_effective_body"));
                return false;
            }
            serialized += row.size;
        }
        std::shared_ptr<const zone::PreparedDirectory> result;
        if (!zone::prepare_directory(payload.body, out, result, operation_failure, stop)) {
            return false;
        }
        // 仅内容读取器消费声明长度。先由真实前缀取得目录末端，再核验整个序列闭合；
        // 目录索引在上方已返回 ordinal，不把这些候选跨度写入持久定位。
        if (serialized != payload.body.size() - out.directory_end) {
            operation_failure = {
                "unsupported_layout", "Declared content lengths do not close the source-derived directory"};
            return false;
        }
        std::uint64_t cursor = out.directory_end;
        for (auto &row : out.assets) {
            row.offset = cursor;
            cursor += row.size;
        }
        if (cursor != payload.body.size()) {
            operation_failure = invalid(qcodex::localization::message(
                "message.asset-directory.metadata_ranges_do_not_close_the_effective_body"));
            return false;
        }
        prepared = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile
