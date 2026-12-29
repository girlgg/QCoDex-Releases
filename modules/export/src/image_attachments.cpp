#include <qcodex/localization/message.hpp>
#include "image_attachments.hpp"
#include <qcodex/asset/display_name.hpp>
#include "codec.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/export/png.hpp>
#include <qcodex/export/dds.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <set>
#include <qcodex/assets/image.hpp>
namespace qcodex::exporting::detail {
    bool encode_images(const asset::SourceReceipt &source,
        const asset::AssetRef &ref,
        const asset::AppearanceData &appearance,
        bool textures,
        TextureFormat texture_format,
        bool allow_missing,
        Transaction &transaction,
        std::map<std::string, std::string> &written,
        std::vector<localization::Text> &warnings,
        std::vector<std::optional<std::string>> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        std::optional<std::uint32_t> owner) {
        const std::string format = texture_format == TextureFormat::png ? "png" : "dds";
        std::vector<std::optional<std::string>> paths(appearance.images.size());
        std::set<std::uint32_t> required;
        for (std::size_t m = 0; m < appearance.materials.size(); ++m) {
            if (!owner || m == *owner) {
                for (const auto &slot : appearance.materials[m].texture_slots) {
                    if (slot.image) {
                        if (*slot.image >= paths.size()) {
                            operation_failure = invalid(qcodex::localization::message(
                                "message.image-attachments.native_material_image_index_out_of_range"));
                            return false;
                        }
                        required.insert(*slot.image);
                    } else if (textures && slot.diagnostic && slot.diagnostic->code == "missing_dependency") {
                        operation_failure = diagnostics::Failure{"missing_dependency",
                            qcodex::localization::message(
                                "message.image-attachments.a_required_texture_reference_declared_by_the_material_is_missing")};
                        return false;
                    }
                }
            }
        }
        if (textures) {
            for (std::size_t i = 0; i < appearance.images.size(); ++i) {
                if (owner && !required.contains(static_cast<std::uint32_t>(i))) {
                    continue;
                }
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &record = appearance.images[i];
                const auto &image = record.description;
                const bool missing =
                    record.diagnostic.has_value() || image.diagnostic.has_value() || image.native_payload().empty();
                if (missing) {
                    const auto reason = image.logical_key + ": " +
                        (record.diagnostic ? record.diagnostic->message
                                : image.diagnostic
                                ? image.diagnostic->message
                                : qcodex::localization::message("message.image-attachments.image_input_missing"));
                    if (required.contains(static_cast<std::uint32_t>(i)) || !allow_missing) {
                        operation_failure = diagnostics::Failure{record.diagnostic ? record.diagnostic->code
                                : image.diagnostic                                 ? image.diagnostic->code
                                                                                   : "missing_dependency",
                            reason};
                        return false;
                    }
                    warnings.push_back(
                        qcodex::localization::message("message.image-attachments.missing_optional_texture", {reason}));
                    continue;
                }
                if (!assets::native_payload_complete(image, texture_format == TextureFormat::dds)) {
                    operation_failure = diagnostics::Failure{
                        "invalid_image", "Texture attachment requires complete original mip payload and dimensions"};
                    return false;
                }
                const auto mip = *image.selected_mip;
                std::string material_name;
                if (owner) {
                    const auto &material = appearance.materials.at(*owner);
                    std::string read_1;
                    if (!safe_name(material.name.value_or(material.logical_key), read_1, operation_failure)) {
                        return false;
                    }
                    material_name = std::move(read_1);
                } else {
                    for (const auto &material : appearance.materials) {
                        if (std::ranges::any_of(material.texture_slots, [&](const auto &slot) {
                            return slot.image == i;
                        })) {
                            std::string read_2;
                            if (!safe_name(material.name.value_or(material.logical_key), read_2, operation_failure)) {
                                return false;
                            }
                            material_name = std::move(read_2);
                            break;
                        }
                    }
                }
                // CAST material folders own their images; identical LOD inputs still reuse files.
                std::string text;
                if (!encode_json_record(
                        glz::arr{
                            image.logical_key, image.source_sha256, mip, format, owner ? material_name : std::string{}},
                        text,
                        operation_failure)) {
                    return false;
                }
                std::string key;
                if (!crypto::sha256(std::as_bytes(std::span(text)), key, operation_failure)) {
                    return false;
                }
                if (transaction.live()) {
                    crypto::Sha256 hash;
                    std::string identity;
                    if (!encode_json_record(glz::arr{key,
                                                image.width,
                                                image.height,
                                                image.depth,
                                                image.array_layers,
                                                image.dxgi_format,
                                                image.srgb,
                                                image.dimension,
                                                image.mip_count},
                            identity,
                            operation_failure) ||
                        !crypto::Sha256::open(hash, operation_failure) ||
                        !hash.append(std::as_bytes(std::span(identity)), operation_failure, stop)) {
                        return false;
                    }
                    if (texture_format == TextureFormat::dds && !image.native_mips().empty()) {
                        for (const auto &level : image.native_mips()) {
                            const std::uint64_t length = level.bytes.size();
                            if (!hash.append(std::as_bytes(std::span(&length, 1)), operation_failure, stop) ||
                                !hash.append(std::as_bytes(std::span(level.bytes)), operation_failure, stop)) {
                                return false;
                            }
                        }
                    } else if (!hash.append(
                                   std::as_bytes(std::span(image.native_payload())), operation_failure, stop)) {
                        return false;
                    }
                    if (!hash.finish(key, operation_failure, stop)) {
                        return false;
                    }
                }
                if (const auto found = written.find(key); found != written.end()) {
                    paths[i] = found->second;
                    continue;
                }
                std::filesystem::path read_3;
                if (!io::decode_path(material_name, read_3, operation_failure)) {
                    return false;
                }
                const auto folder = std::filesystem::path(L"_images") / std::move(read_3);
                std::string read_4;
                if (!safe_name(image.name.value_or(image.logical_key), read_4, operation_failure)) {
                    return false;
                }
                std::filesystem::path read_5;
                if (!io::decode_path(std::move(read_4) + "." + format, read_5, operation_failure)) {
                    return false;
                }
                std::filesystem::path relative;
                if (!transaction.unique(folder / std::move(read_5), relative, operation_failure)) {
                    return false;
                }
                std::filesystem::path path;
                bool reused = false;
                if (!transaction.block(relative, key, path, reused, operation_failure)) {
                    return false;
                }
                if (!reused) {
                    asset::SourceImage input;
                    static_cast<asset::SourceReceipt &>(input) = source;
                    input.asset = ref;
                    input.image = image;
                    if (format == "png") {
                        std::uint64_t validation;
                        if (!write_png(path, input, validation, operation_failure, stop)) {
                            return false;
                        }

                    } else {
                        std::uint64_t validation;
                        if (!write_dds(path, input, validation, operation_failure, stop)) {
                            return false;
                        }
                    }
                }
                std::filesystem::path read_6;
                if (!transaction.dependency_path(relative, read_6, operation_failure)) {
                    return false;
                }
                relative = std::move(read_6);
                std::string name;
                if (!io::encode_path(relative, name, operation_failure)) {
                    return false;
                }
                if (!transaction.record(relative,
                        "dependency",
                        operation_failure,
                        glz::obj{"logical_key",
                            image.logical_key,
                            "name",
                            image.name,
                            "source_sha256",
                            image.source_sha256,
                            "width",
                            image.width,
                            "height",
                            image.height,
                            "mip",
                            mip,
                            "output_width",
                            (std::max)(1u, image.width >> mip),
                            "output_height",
                            (std::max)(1u, image.height >> mip),
                            "dxgi_format",
                            image.dxgi_format,
                            "srgb",
                            image.srgb})) {
                    return false;
                }

                written.emplace(key, name);
                paths[i] = name;
            }
        }
        operation_output = std::move(paths);
        return true;
    }
} // namespace qcodex::exporting::detail
