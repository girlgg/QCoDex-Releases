#include <qcodex/asset/reference_description.hpp>
#include <qcodex/io/path.hpp>
#include <charconv>
namespace qcodex::asset {
    bool restore_asset_reference(
        const AssetReferenceDescription &value, asset::AssetRef &output, diagnostics::Failure &failure) {
        asset::AssetRef result;
        if (!io::decode_path(value.source_path, result.source_path, failure)) {
            return false;
        }
        result.identity = {value.identity.provider, value.identity.game, value.identity.build};
        result.adapter_revision = value.adapter_revision;
        result.reader_revision = value.reader_revision;
        result.catalog_id = value.catalog_id;
        result.source_id = value.source_id;
        result.asset_id = value.asset_id;
        result.source_generation = value.source_generation;
        result.ordinal = value.ordinal;
        result.source_revision = value.source_revision;
        result.source_observation = value.source_observation;
        result.type_id = value.type_id;
        result.native_key = value.native_key;
        result.object_key = value.object_key;
        result.payload.provider_id = value.payload.provider;
        result.payload.format = value.payload.format;
        result.payload.version = value.payload.version;
        const auto &hex = value.payload.hex;
        if (hex.size() % 2) {
            failure = {"invalid_reference", "Asset reference payload requires complete hexadecimal bytes"};
            return false;
        }
        for (std::size_t index = 0; index < hex.size(); index += 2) {
            unsigned int byte;
            const auto parsed = std::from_chars(hex.data() + index, hex.data() + index + 2, byte, 16);
            if (parsed.ec != std::errc{} || parsed.ptr != hex.data() + index + 2) {
                failure = {"invalid_reference", "Asset reference payload contains an invalid hexadecimal byte"};
                return false;
            }
            result.payload.bytes.push_back(static_cast<std::uint8_t>(byte));
        }
        output = std::move(result);
        return true;
    }
    bool describe_asset_reference(
        const asset::AssetRef &ref, AssetReferenceDescription &output, diagnostics::Failure &failure) {
        AssetReferenceDescription result;
        if (!io::encode_path(ref.source_path, result.source_path, failure)) {
            return false;
        }
        result.identity = {ref.identity.provider_id, ref.identity.family_id, ref.identity.format_version};
        result.adapter_revision = ref.adapter_revision;
        result.reader_revision = ref.reader_revision;
        result.catalog_id = ref.catalog_id;
        result.source_id = ref.source_id;
        result.asset_id = ref.asset_id;
        result.source_generation = ref.source_generation;
        result.ordinal = ref.ordinal;
        result.source_revision = ref.source_revision;
        result.source_observation = ref.source_observation;
        result.type_id = ref.type_id;
        result.native_key = ref.native_key;
        result.object_key = ref.object_key;
        result.payload = {ref.payload.provider_id, ref.payload.format, ref.payload.version, {}};
        result.payload.hex.reserve(ref.payload.bytes.size() * 2);
        constexpr char alphabet[] = "0123456789abcdef";
        for (const auto byte : ref.payload.bytes) {
            result.payload.hex += alphabet[byte >> 4];
            result.payload.hex += alphabet[byte & 15];
        }
        output = std::move(result);
        return true;
    }
}
