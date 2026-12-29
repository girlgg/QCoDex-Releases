#include <qcodex/render/image_upload.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/materials/image_uploads.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/assets/image.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <set>

namespace qcodex::materials {
    namespace {
        diagnostics::Failure invalid(localization::Text message) {
            return {"invalid_image", std::move(message)};
        }
        bool dimension(asset::ImageDimension d,
            material::TextureDimension &operation_output,
            diagnostics::Failure &operation_failure) {
            switch (d) {
            case asset::ImageDimension::d2: {
                operation_output = material::TextureDimension::d2;
                return true;
            }
            case asset::ImageDimension::d3: {
                operation_output = material::TextureDimension::d3;
                return true;
            }
            case asset::ImageDimension::d2_array: {
                operation_output = material::TextureDimension::d2_array;
                return true;
            }
            case asset::ImageDimension::cube: {
                operation_output = material::TextureDimension::cube;
                return true;
            }
            }
            operation_failure =
                invalid(qcodex::localization::message("message.image-uploads.unknown_image_upload_dimension"));
            return false;
        }
        bool digest(const std::string &hash) {
            return hash.size() == 64 && std::ranges::all_of(hash, [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            });
        }
        struct Upload {
            render::PassImage image;
            ResidentTexture resident;
        };
        bool prepare(const asset::ImageData &data,
            bool srgb,
            Upload &output,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            std::vector<image::MipView> mips;
            for (const auto &mip : data.native_mips()) {
                mips.push_back({mip.level, mip.width, mip.height, mip.depth, mip.array_layers, mip.bytes});
            }
            render::ImageDimension topology;
            switch (data.dimension) {
            case asset::ImageDimension::d2: {
                topology = render::ImageDimension::d2;
                break;
            }
            case asset::ImageDimension::d3: {
                topology = render::ImageDimension::d3;
                break;
            }
            case asset::ImageDimension::d2_array: {
                topology = render::ImageDimension::d2_array;
                break;
            }
            case asset::ImageDimension::cube: {
                topology = render::ImageDimension::cube;
                break;
            }
            default: {
                failure = invalid("Unknown image upload dimension");
                return false;
            }
            }
            render::ImageUploadRequest request{data.width,
                data.height,
                data.depth,
                data.array_layers,
                data.dxgi_format,
                data.mip_count,
                data.selected_mip,
                topology,
                srgb,
                data.native_preview_omitted,
                mips,
                data.native_payload()};
            request.pixel_owner = data.native_owner();
            render::PreparedImageUpload prepared;
            if (!render::prepare_image_upload(request, prepared, failure, cancel)) {
                return false;
            }
            Upload result;
            result.image = std::move(prepared.image);
            if (!dimension(data.dimension, result.resident.dimension, failure)) {
                return false;
            }
            result.resident.logical_extent = prepared.logical_extent;
            if (!data.source.empty() && digest(data.source_sha256) && assets::native_payload_complete(data)) {
                result.resident.source_mip = mips.empty() ? data.selected_mip.value_or(0) : mips.front().level;
            }
            result.resident.source_mip_count = data.mip_count;
            output = std::move(result);
            return true;
        }
    } // namespace
    std::optional<ResidentTexture> PreparedImageUploads::resolve(const TextureInput &input) const {
        if (!input.texture) {
            return {};
        }
        const auto found = textures.find({input.texture->value, input.view});
        return found == textures.end() ? std::nullopt : std::optional{found->second};
    }
    bool PreparedImageUploads::ready(const PreparedMeshMaterial &mesh) const {
        if (!mesh.inputs_prepared || mesh.diagnostic || !mesh.instance ||
            mesh.instance->program->description.key.algorithm == "engine.error") {
            return false;
        }
        diagnostics::Failure image_failure;
        return ready(*mesh.instance, image_failure);
    }
    bool PreparedImageUploads::ready(const Instance &instance, diagnostics::Failure &operation_failure) const {
        for (const auto &binding : instance.bindings) {
            const auto *texture = std::get_if<TextureInput>(&binding.value);
            if (!texture || !texture->texture) {
                continue;
            }
            const auto resident = resolve(*texture);
            if (resident && resident->dimension == texture->dimension) {
                continue;
            }
            const auto issue = std::ranges::find_if(diagnostics, [&](const auto &diagnostic) {
                return diagnostic.image == texture->texture->value && diagnostic.view == texture->view;
            });
            operation_failure = issue != diagnostics.end()
                ? qcodex::diagnostics::Failure{issue->diagnostic.code, issue->diagnostic.message}
                : qcodex::diagnostics::Failure{"material_image_unavailable",
                      resident ? "The declared image dimension differs from its prepared upload"
                               : "The declared image has no available upload"};
            const auto source = sources.find({texture->texture->value, texture->view});
            operation_failure.message = localization::Text("image=" + std::to_string(texture->texture->value) +
                                            " key=" + (source == sources.end() ? "" : source->second.logical_key) +
                                            " binding=" + std::to_string(binding.binding) + ": ") +
                operation_failure.message;
            return false;
        }
        return true;
    }
    const ImageUploadDiagnostic *PreparedImageUploads::failure(const PreparedMeshMaterial &mesh) const {
        if (!mesh.instance) {
            return nullptr;
        }
        for (const auto &binding : mesh.instance->bindings) {
            const auto *texture = std::get_if<TextureInput>(&binding.value);
            if (!texture || !texture->texture) {
                continue;
            }
            const auto found = std::ranges::find_if(diagnostics, [&](const ImageUploadDiagnostic &issue) {
                return issue.image == texture->texture->value && issue.view == texture->view;
            });
            if (found != diagnostics.end()) {
                return &*found;
            }
        }
        return nullptr;
    }
    static bool prepare_uploads(const PreparedMaterials &model,
        const asset::AppearanceData &appearance,
        std::string prefix,
        PreparedImageUploads result,
        const std::set<std::uint32_t> *changed,
        const PreparedImageUploads *donor,
        const std::map<std::uint32_t, std::uint32_t> &remap,
        PreparedImageUploads &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        const auto &images = appearance.images;
        std::map<std::string_view, const render::PassResource *> definitions;
        if (donor && !remap.empty()) {
            for (const auto &resource : donor->resources) {
                if (resource.immutable) {
                    definitions.emplace(resource.id, &resource);
                }
            }
        }
        std::map<std::pair<std::uint32_t, bool>, std::optional<ResidentTexture>> uploaded;
        std::map<std::pair<std::uint32_t, bool>, asset::DataDiagnostic> upload_failures;
        const auto prepare_texture = [&](const TextureInput *input) {
            if (input && input->texture) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto index = input->texture->value;
                if (changed && !changed->contains(index)) {
                    return true;
                }
                if (result.sources.contains({index, input->view})) {
                    return true;
                }
                if (index >= images.size()) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.image-uploads.material_upload_references_a_missing_image"));
                    return false;
                }
                const auto &source = images[index];
                const auto &data = source.description;
                result.sources.emplace(std::pair{index, input->view},
                    ImageUploadSource{data.logical_key,
                        data.source,
                        data.source_sha256,
                        {data.width, data.height, data.depth, data.array_layers},
                        data.internal_format,
                        data.dxgi_format,
                        data.mip_count,
                        data.dimension,
                        data.selected_mip,
                        source.diagnostic,
                        data.diagnostic,
                        data.native_preview_omitted});
                const bool srgb = input->view == material::TextureView::srgb ||
                    (input->view == material::TextureView::native && source.description.srgb);
                const auto key = std::pair{index, srgb};
                auto cached = uploaded.find(key);
                if (cached == uploaded.end()) {
                    std::optional<ResidentTexture> resident;
                    const auto id = prefix + "/image/" + std::to_string(index) + (srgb ? "/srgb" : "/linear");
                    if (const auto old = remap.find(index); donor && old != remap.end() && !source.diagnostic) {
                        const auto match = donor->textures.find({old->second, input->view});
                        if (match != donor->textures.end()) {
                            const auto saved = definitions.find(match->second.resource);
                            if (saved != definitions.end()) {
                                resident = match->second;
                                resident->resource = id;
                                result.resources.push_back(*saved->second);
                                result.resources.back().id = id;
                            }
                        }
                    }
                    if (source.diagnostic) {
                        if (source.diagnostic->code == "source_changed" || source.diagnostic->code == "cancelled") {
                            operation_failure = source.diagnostic->code == "cancelled"
                                ? diagnostics::cancellation_failure()
                                : diagnostics::Failure{source.diagnostic->code, source.diagnostic->message};
                            return false;
                        }
                        upload_failures.emplace(key, *source.diagnostic);
                    } else if (!resident) {
                        Upload upload_value;
                        diagnostics::Failure upload_failure;
                        const bool upload = prepare(source.description, srgb, upload_value, upload_failure, cancel);
                        if (upload) {
                            auto pending = std::move(upload_value);
                            pending.resident.resource = id;
                            render::PassResource resource{id, std::move(pending.image), true};
                            if (!resource.immutable_image_upload_key(
                                    pending.resident.immutable_upload_key, operation_failure, cancel)) {
                                return false;
                            }
                            resident = std::move(pending.resident);
                            result.resources.push_back(std::move(resource));
                        } else {
                            const auto &issue = upload_failure;
                            if (issue.kind == diagnostics::FailureKind::cancelled || issue.code == "source_changed") {
                                operation_failure = issue;
                                return false;
                            }
                            upload_failures.emplace(key, asset::DataDiagnostic{issue.code, issue.message});
                        }
                    }
                    cached = uploaded.emplace(key, std::move(resident)).first;
                }
                if (cached->second) {
                    result.textures.emplace(std::pair{index, input->view}, *cached->second);
                } else if (const auto issue = upload_failures.find(key); issue != upload_failures.end()) {
                    result.diagnostics.push_back({index, input->view, issue->second});
                }
            }
            return true;
        };
        for (const auto &mesh : model.meshes) {
            for (const auto &binding : mesh.instance->bindings) {
                if (!prepare_texture(std::get_if<TextureInput>(&binding.value))) {
                    return false;
                }
            }
        }
        for (const auto &input : model.scene_textures) {
            if (!prepare_texture(&input)) {
                return false;
            }
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }

    bool prepare_images(const PreparedMaterials &model,
        std::string prefix,
        PreparedImageUploads &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        if (!model.appearance) {
            output = {};
            return true;
        }
        return prepare_uploads(
            model, *model.appearance, std::move(prefix), {}, nullptr, nullptr, {}, output, failure, cancel);
    }

    bool prepare_image_changes(const PreparedMaterials &model,
        const asset::AppearanceData &appearance,
        const PreparedImageUploads &previous,
        std::span<const std::uint32_t> changed,
        PreparedImageUploads &output,
        diagnostics::Failure &failure,
        std::stop_token cancel,
        const PreparedImageUploads *donor,
        const std::map<std::uint32_t, std::uint32_t> &remap) {
        const std::set<std::uint32_t> indices(changed.begin(), changed.end());
        auto result = previous;
        std::set<std::string> retired;
        std::erase_if(result.textures, [&](const auto &entry) {
            if (!indices.contains(entry.first.first)) {
                return false;
            }
            retired.insert(entry.second.resource);
            return true;
        });
        std::erase_if(result.resources, [&](const auto &entry) {
            return retired.contains(entry.id);
        });
        std::erase_if(result.sources, [&](const auto &entry) {
            return indices.contains(entry.first.first);
        });
        std::erase_if(result.diagnostics, [&](const auto &entry) {
            return indices.contains(entry.image);
        });
        return prepare_uploads(
            model, appearance, "map-mips", std::move(result), &indices, donor, remap, output, failure, cancel);
    }
} // namespace qcodex::materials
