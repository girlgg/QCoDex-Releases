#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include "../native/containers.hpp"
#include "../native/fastfile/transport.hpp"
#include <qcodex/asset/asset_ref.hpp>
#include <format>
#include <charconv>

namespace qcodex::asset_readers::ff25::catalog_detail {
    namespace ff = native::fastfile;
    /** @brief 当前目录定位；类型和公开序号由 AssetRef 提供，只有嵌入区域保留私有位置。 */
    struct Occurrence {
        std::uint32_t type = 0;
        std::uint64_t ordinal = 0;
        std::optional<native::EmbeddedRegion> region;
    };
    inline bool occurrence(const asset::AssetRef &ref, Occurrence &output, diagnostics::Failure &failure) {
        const auto &payload = ref.payload;
        const bool embedded = payload.format == "ff25.xsub-zone-occurrence";
        if (payload.provider_id != "native" || payload.version != 3 ||
            (!embedded && payload.format != "ff25.zone-occurrence") || payload.bytes.size() != (embedded ? 40 : 0)) {
            failure = {"invalid_asset_ref",
                localization::message("message.occurrence.iw_ff25_occurrence_locator_differs_from_its_reference")};
            return false;
        }
        std::uint32_t type = 0;
        const auto &type_id = ref.type_id;
        if (type_id.size() != 18 || !type_id.starts_with("native:25:")) {
            failure = {"invalid_asset_ref", "FastFile occurrence has no canonical native type"};
            return false;
        }
        const auto parsed = std::from_chars(type_id.data() + 10, type_id.data() + type_id.size(), type, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != type_id.data() + type_id.size() ||
            std::format("native:25:{:08x}", type) != type_id) {
            failure = {"invalid_asset_ref", "FastFile occurrence native type is malformed"};
            return false;
        }
        Occurrence result{type, ref.ordinal, {}};
        if (embedded) {
            std::uint64_t nested, object, key, offset, size;
            if (!ff::u64(payload.bytes, 0, nested, failure) || !ff::u64(payload.bytes, 8, object, failure) ||
                !ff::u64(payload.bytes, 16, key, failure) || !ff::u64(payload.bytes, 24, offset, failure) ||
                !ff::u64(payload.bytes, 32, size, failure)) {
                return false;
            }
            result.ordinal = nested;
            result.region = native::EmbeddedRegion{object, key, offset, size};
            if (ref.object_key != std::format("{:016x}:{}", key, object)) {
                failure = {"invalid_asset_ref",
                    localization::message("message.occurrence.container_object_identity_differs_from_its_locator")};
                return false;
            }
        } else if (ref.object_key) {
            failure = {"invalid_asset_ref",
                localization::message("message.occurrence.standalone_occurrence_has_a_container_object_key")};
            return false;
        }
        output = std::move(result);
        return true;
    }
}
