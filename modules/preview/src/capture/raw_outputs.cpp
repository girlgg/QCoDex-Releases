#include <stdexcept>
#include <qcodex/crypto/file_digest.hpp>
#include <qcodex/io/error.hpp>
#include "raw_evidence.hpp"
#include <qcodex/localization/message.hpp>
#include "raw_outputs.hpp"
#include "capture_report.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/pipeline/outputs.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/shader/artifact.hpp>
#include <Windows.h>
#include <algorithm>
#include <set>
namespace qcodex::preview::raw_geometry_records {
    /// @brief 摘要遍历的实际网格范围；不以来源网格数量替代已准备的 CPU 输入。
    struct Mesh {
        std::size_t geometry_index = 0;
        std::uint32_t mesh = 0, lod = 0, vertex_channels = 0;
        std::size_t vertices = 0, indices = 0, instances = 0;
    };
    struct Geometry {
        std::vector<Mesh> document_geometry;
        std::string geometry_sha256;
        std::string geometry_digest_format =
            "qcodex.prepared-geometry-le-gpu-abi/1:mesh count;per mesh u64 index/id/lod/channels;u64 byte-length prefixed vertices184B/indices-u32/material-values-f32x4/placements192B;display matrix-f32x16";
        std::string reference_joint_palette_sha256;
        std::string reference_joint_palette_digest_format =
            "ordered deformation matrices,16 little-endian f32 per joint;not source bone identities";
    };
}
namespace qcodex::preview {
    namespace {
        using namespace raw_evidence;

        bool check_root(const std::filesystem::path &root, diagnostics::Failure &operation_failure) {
            const auto attributes = GetFileAttributesW(root.c_str());
            bool condition_read_4 = static_cast<bool>(attributes == INVALID_FILE_ATTRIBUTES);
            if (!condition_read_4) {
                bool condition_read_3 = static_cast<bool>(!(attributes & FILE_ATTRIBUTE_DIRECTORY));
                if (!condition_read_3) {
                    bool condition_read_2 = static_cast<bool>((attributes & FILE_ATTRIBUTE_REPARSE_POINT));
                    if (!condition_read_2) {
                        std::error_code read_1_error;
                        std::filesystem::path read_1 = std::filesystem::canonical(root, read_1_error);
                        if (read_1_error) {
                            operation_failure = diagnostics::Failure{"io_error",
                                io::error_message(read_1_error),
                                diagnostics::FailureKind::error,
                                read_1_error};
                            return false;
                        }
                        condition_read_2 = static_cast<bool>(std::move(read_1) != root);
                    }
                    condition_read_3 = static_cast<bool>(condition_read_2);
                }
                condition_read_4 = static_cast<bool>(condition_read_3);
            }
            if (condition_read_4) {
                operation_failure = diagnostics::Failure{"raw_output_failed",
                    qcodex::localization::message("message.raw-outputs.raw_output_root_changed_or_is_a_link")};
                return false;
            }

            return true;
        }
        std::string format(VkFormat value) {
            switch (value) {
            case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
                return "VK_FORMAT_A2B10G10R10_UNORM_PACK32";
            case VK_FORMAT_R8G8B8A8_SRGB:
                return "VK_FORMAT_R8G8B8A8_SRGB";
            case VK_FORMAT_R16G16B16A16_UINT:
                return "VK_FORMAT_R16G16B16A16_UINT";
            case VK_FORMAT_R16G16_SFLOAT:
                return "VK_FORMAT_R16G16_SFLOAT";
            case VK_FORMAT_R16_SFLOAT:
                return "VK_FORMAT_R16_SFLOAT";
            case VK_FORMAT_R8_UNORM:
                return "VK_FORMAT_R8_UNORM";
            case VK_FORMAT_R8_UINT:
                return "VK_FORMAT_R8_UINT";
            case VK_FORMAT_R8G8_UNORM:
                return "VK_FORMAT_R8G8_UNORM";
            case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
                return "VK_FORMAT_B10G11R11_UFLOAT_PACK32";
            case VK_FORMAT_R8G8B8A8_UNORM:
                return "VK_FORMAT_R8G8B8A8_UNORM";
            case VK_FORMAT_R16G16B16A16_UNORM:
                return "VK_FORMAT_R16G16B16A16_UNORM";
            case VK_FORMAT_R32_SFLOAT:
                return "VK_FORMAT_R32_SFLOAT";
            case VK_FORMAT_R32_UINT:
                return "VK_FORMAT_R32_UINT";
            case VK_FORMAT_R32G32_UINT:
                return "VK_FORMAT_R32G32_UINT";
            case VK_FORMAT_R32G32_SFLOAT:
                return "VK_FORMAT_R32G32_SFLOAT";
            case VK_FORMAT_R16G16B16A16_SFLOAT:
                return "VK_FORMAT_R16G16B16A16_SFLOAT";
            case VK_FORMAT_R32G32B32A32_SFLOAT:
                return "VK_FORMAT_R32G32B32A32_SFLOAT";
            default:
                throw std::logic_error("Unplanned raw output format");
            }
        }
        bool length(
            crypto::Sha256 &hash, std::uint64_t value, diagnostics::Failure &operation_failure, std::stop_token stop) {
            std::array<std::byte, 8> bytes{};
            for (unsigned n = 0; n < 8; ++n) {
                bytes[n] = std::byte((value >> (n * 8)) & 255);
            }
            return hash.append(bytes, operation_failure, stop);
        }
        bool blob(crypto::Sha256 &hash,
            std::span<const std::byte> bytes,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            if (!length(hash, bytes.size(), operation_failure, stop)) {
                return false;
            }

            return hash.append(bytes, operation_failure, stop);
        }
        const char *dimension(material::TextureDimension value) {
            switch (value) {
            case material::TextureDimension::d2:
                return "d2";
            case material::TextureDimension::d2_array:
                return "d2_array";
            case material::TextureDimension::d3:
                return "d3";
            case material::TextureDimension::cube:
                return "cube";
            }
            throw std::logic_error("Unknown texture dimension");
        }
        ImageSource image_source(const materials::ImageUploadSource &source) {
            const auto diagnostic = [](const std::optional<asset::DataDiagnostic> &value) -> std::optional<Diagnostic> {
                if (!value) {
                    return std::nullopt;
                }
                return Diagnostic{value->code, localization::render(value->message, "en")};
            };
            return {source.logical_key,
                source.source,
                source.source_sha256,
                source.native_extent,
                source.internal_format,
                source.dxgi_format,
                unsigned(source.dimension),
                source.mip_count,
                source.selected_mip,
                source.native_preview_omitted,
                diagnostic(source.diagnostic),
                diagnostic(source.image_diagnostic)};
        }
        bool resource_input(const render::PassResource &resource,
            glz::raw_json &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            Resource result;
            result.resource = resource.id;
            result.immutable = resource.immutable;
            if (!std::visit([&](const auto &value) -> bool {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, render::PassBuffer>) {
                    std::size_t initialized;
                    if (!value.initial_size(initialized, operation_failure)) {
                        return false;
                    }
                    std::string read_1;
                    if (!value.initial_sha256(read_1, operation_failure, stop)) {
                        return false;
                    }
                    result.kind = "buffer";
                    result.bytes = value.size;
                    result.usage = value.usage;
                    result.initialized_bytes = initialized;
                    result.initial_sha256 = std::move(read_1);
                } else if constexpr (std::is_same_v<T, render::PassImage>) {
                    const auto &d = value.description;
                    std::vector<Upload> uploads;
                    for (const auto &upload : value.uploads) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        std::string read_2;
                        if (!crypto::sha256(upload.bytes(), read_2, operation_failure, stop)) {
                            return false;
                        }
                        uploads.push_back({upload.mip,
                            upload.first_layer,
                            upload.layer_count,
                            upload.bytes().size(),
                            std::move(read_2)});
                    }
                    result.kind = "image";
                    result.description = ImageDescription{d.size.width,
                        d.size.height,
                        d.depth,
                        d.array_layers,
                        unsigned(d.format),
                        d.usage,
                        d.aspect,
                        unsigned(d.samples),
                        d.mip_levels,
                        unsigned(d.type),
                        d.cube,
                        d.array_view};
                    result.uploads = std::move(uploads);
                } else if constexpr (std::is_same_v<T, render::PassAccelerationStructure>) {
                    result.kind = "acceleration_structure";
                    result.updateable = value.updateable;
                } else {
                    result.kind = "sampler";
                    result.description = SamplerDescription{value.flags,
                        unsigned(value.magFilter),
                        unsigned(value.minFilter),
                        unsigned(value.mipmapMode),
                        {unsigned(value.addressModeU), unsigned(value.addressModeV), unsigned(value.addressModeW)},
                        value.mipLodBias,
                        value.anisotropyEnable != VK_FALSE,
                        value.maxAnisotropy,
                        value.compareEnable != VK_FALSE,
                        unsigned(value.compareOp),
                        value.minLod,
                        value.maxLod,
                        unsigned(value.borderColor),
                        value.unnormalizedCoordinates != VK_FALSE,
                        value.pNext != nullptr};
                }
                return true;
            }, resource.value())) {
                return false;
            }

            return digest(result,
                "qcodex.resource-input/2:Glaze record JSON with ordered host upload byte hashes;not GPU readback",
                operation_output,
                operation_failure,
                stop);
        }
        bool bound_inputs(const pipeline::SceneOutputPlan::Material &material,
            const pipeline::SceneOutputPlan &plan,
            glz::raw_json &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            std::vector<BoundBinding> bindings;
            std::vector<BoundTexture> textures;
            for (const auto &binding : material.bound.bindings) {
                bindings.push_back({binding.group, binding.binding, binding.resource});
            }
            for (const auto &[binding, observed] : material.bound.textures) {
                const auto found =
                    std::ranges::find(material.instance->bindings, binding, &materials::Binding::binding);
                const auto *input = found == material.instance->bindings.end()
                    ? nullptr
                    : std::get_if<materials::TextureInput>(&found->value);
                const materials::ImageUploadSource *source = nullptr;
                if (input && input->texture) {
                    const auto origin = plan.image_sources.find({input->texture->value, input->view});
                    if (origin != plan.image_sources.end()) {
                        source = &origin->second;
                    }
                }
                textures.push_back({binding,
                    observed.resource,
                    dimension(observed.dimension),
                    observed.resident,
                    !observed.resident,
                    observed.full_view,
                    observed.availability,
                    observed.logical_ratio,
                    input && input->texture ? std::optional<std::uint32_t>(input->texture->value) : std::nullopt,
                    input ? std::optional<std::uint32_t>(unsigned(input->view)) : std::nullopt,
                    observed.resident && source && !source->diagnostic && !source->image_diagnostic,
                    source ? std::optional<ImageSource>(image_source(*source)) : std::nullopt});
            }
            return digest(BoundInputs{std::move(bindings), std::move(textures)},
                "qcodex.bound-inputs/2:Glaze record JSON of final bindings and texture observations",
                operation_output,
                operation_failure,
                stop);
        }
        bool program(const materials::Instance &instance,
            glz::raw_json &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            const auto &p = *instance.program;
            crypto::Sha256 read_1;
            if (!crypto::Sha256::open(read_1, operation_failure)) {
                return false;
            }
            crypto::Sha256 source = std::move(read_1);
            const auto append = [&](std::string_view text) -> bool {
                return blob(source, std::as_bytes(std::span(text.data(), text.size())), operation_failure, stop);
            };
            const auto &k = p.description.key;
            if (!append(k.algorithm)) {
                return false;
            }

            if (!append(k.program)) {
                return false;
            }

            if (!append(k.variant)) {
                return false;
            }

            if (!append(p.execution.id)) {
                return false;
            }

            std::vector<raw_evidence::Phase> phases;
            for (const auto &phase : p.phases) {
                if (!append(phase.name)) {
                    return false;
                }

                if (!append(phase.source.text)) {
                    return false;
                }

                std::vector<Entry> entries;
                for (const auto &entry : phase.entries) {
                    entries.push_back({entry.name,
                        entry.stage == shader::Stage::vertex         ? "vertex"
                            : entry.stage == shader::Stage::fragment ? "fragment"
                                                                     : "compute"});
                }
                std::string read_2;
                if (!crypto::sha256(std::as_bytes(std::span(phase.source.text)), read_2, operation_failure, stop)) {
                    return false;
                }
                phases.push_back({phase.name, std::move(entries), std::move(read_2)});
            }
            std::string read_3;
            if (!source.finish(read_3, operation_failure, stop)) {
                return false;
            }
            return write(Program{k.algorithm,
                             k.program,
                             k.variant,
                             p.execution.id,
                             p.execution.vertex,
                             p.execution.fragment,
                             std::move(phases),
                             std::move(read_3)},
                operation_output,
                operation_failure);
        }
        bool binding_inputs(const materials::Instance &instance,
            glz::raw_json &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto buffer = [&](const std::optional<std::vector<std::byte>> &data,
                                    std::optional<Buffer> &output) -> bool {
                if (!data) {
                    output.reset();
                    return true;
                }
                std::string hash;
                if (!crypto::sha256(*data, hash, failure, stop)) {
                    return false;
                }
                output = Buffer{data->size(), std::move(hash)};
                return true;
            };
            BindingInputs result;
            for (const auto &binding : instance.bindings) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!std::visit([&](const auto &input) -> bool {
                    using T = std::decay_t<decltype(input)>;
                    if constexpr (std::same_as<T, std::vector<std::byte>>) {
                        std::string hash;
                        if (!crypto::sha256(input, hash, failure, stop)) {
                            return false;
                        }
                        result.bindings.emplace_back(
                            UniformBinding{binding.binding, "uniform", input.size(), std::move(hash)});
                    } else if constexpr (std::same_as<T, materials::TextureInput>) {
                        result.bindings.emplace_back(TextureBinding{binding.binding,
                            "texture_reference",
                            input.texture ? std::optional<std::uint32_t>(input.texture->value) : std::nullopt,
                            unsigned(input.view),
                            unsigned(input.dimension),
                            input.fallback});
                    } else {
                        result.bindings.emplace_back(SamplerBinding{binding.binding,
                            "sampler",
                            {unsigned(input.address_u), unsigned(input.address_v), unsigned(input.address_w)},
                            {unsigned(input.min_filter), unsigned(input.mag_filter), unsigned(input.mip_filter)},
                            input.max_anisotropy});
                    }
                    return true;
                }, binding.value)) {
                    return false;
                }
            }
            const auto &state = instance.state;
            result.state = {unsigned(state.alpha),
                unsigned(state.blend),
                state.two_sided,
                unsigned(state.depth),
                state.cutoff,
                std::nullopt,
                state.stencil_reference};
            if (state.depth_stencil) {
                const auto &d = *state.depth_stencil;
                Depth depth{d.depth_test, d.depth_write, unsigned(d.compare), std::nullopt};
                if (d.stencil) {
                    const auto face = [](const material::StencilFace &f) -> StencilFace {
                        return {unsigned(f.compare), unsigned(f.fail), unsigned(f.depth_fail), unsigned(f.pass)};
                    };
                    depth.stencil = Stencil{
                        d.stencil->read_mask, d.stencil->write_mask, face(d.stencil->front), face(d.stencil->back)};
                }
                result.state.depth_stencil = std::move(depth);
            }
            if (!buffer(instance.preparation_uniform, result.preparation_uniform) ||
                !buffer(instance.resolve_uniform, result.resolve_uniform)) {
                return false;
            }
            result.accumulation_enabled = instance.accumulation_enabled;
            std::string text, hash;
            if (!capture_records::write(result, text, failure) ||
                !crypto::sha256(std::as_bytes(std::span(text)), hash, failure, stop)) {
                return false;
            }
            return write(
                glz::merge{result,
                    glz::obj{"sha256",
                        hash,
                        "digest_scope",
                        "qcodex.instance-inputs/2:Glaze record JSON of ordered uniform hashes,texture references/views/fallbacks,samplers,processing uniforms and render state;excludes texture pixels"}},
                output,
                failure);
        }
        std::variant<BufferOutput, ImageOutput> descriptor(const render::OutputBytes &item) {
            if (const auto *size = std::get_if<VkDeviceSize>(&item.source.description)) {
                return BufferOutput{"buffer", *size};
            }
            const auto &d = std::get<vulkan::ImageDescription>(item.source.description);
            return ImageOutput{"texture",
                format(d.format),
                d.array_view ? "d2_array" : "d2",
                d.size.width,
                d.size.height,
                d.array_layers,
                0,
                1,
                item.bytes_per_texel,
                item.row_bytes,
                item.row_pitch,
                d.size.height};
        }
    } // namespace
    bool capture_input_provenance(const materials::PreparedMaterials &prepared,
        const materials::PreparedImageUploads &images,
        std::size_t first_material,
        std::string_view source_asset,
        glz::raw_json &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::vector<MaterialInput> bindings;
        std::vector<glz::raw_json> programs;
        std::vector<UploadedImage> uploads;
        std::set<materials::ProgramKey> known;
        for (std::size_t n = 0; n < prepared.materials.size(); ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &selected = prepared.materials[n];
            if (!selected.source_prepared || selected.diagnostic || !selected.instance) {
                continue;
            }
            const auto &instance = *selected.instance;
            const auto &key = instance.program->description.key;
            const auto identity = key;
            if (known.insert(identity).second) {
                glz::raw_json read_1;
                if (!program(instance, read_1, operation_failure, stop)) {
                    return false;
                }
                programs.push_back(std::move(read_1));
            }
            glz::raw_json read_2;
            if (!binding_inputs(instance, read_2, operation_failure, stop)) {
                return false;
            }
            bindings.push_back({first_material + n, identity, std::move(read_2)});
        }
        for (const auto &[key, source] : images.sources) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            UploadedImage value{key.first, unsigned(key.second), image_source(source), std::nullopt, std::nullopt};
            const auto resident = images.textures.find(key);
            if (resident != images.textures.end()) {
                value.resource = resident->second.resource;
                const auto input =
                    std::ranges::find(images.resources, resident->second.resource, &render::PassResource::id);
                if (input != images.resources.end()) {
                    glz::raw_json read_3;
                    if (!resource_input(*input, read_3, operation_failure, stop)) {
                        return false;
                    }
                    value.upload = std::move(read_3);
                }
            }
            uploads.push_back(std::move(value));
        }
        return write(
            InputProvenance{std::move(programs),
                std::move(bindings),
                std::move(uploads),
                "Prepared source-level instances and immutable host upload inputs; excludes GPU readback. Geometry admission, residency and actual drawing are separate.",
                std::string(source_asset)},
            operation_output,
            operation_failure);
    }
    bool raw_geometry_provenance(const pipeline::SceneGeometry &geometry,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        crypto::Sha256 read_1;
        if (!crypto::Sha256::open(read_1, operation_failure)) {
            return false;
        }
        crypto::Sha256 hash = std::move(read_1);
        std::vector<raw_geometry_records::Mesh> meshes;
        if (!length(hash, geometry.meshes.size(), operation_failure, stop)) {
            return false;
        }

        for (std::size_t n = 0; n < geometry.meshes.size(); ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &mesh = geometry.meshes[n];
            if (!length(hash, n, operation_failure, stop)) {
                return false;
            }

            if (!length(hash, mesh.mesh, operation_failure, stop)) {
                return false;
            }

            if (!length(hash, mesh.lod_level, operation_failure, stop)) {
                return false;
            }

            if (!length(hash, mesh.vertex_channels, operation_failure, stop)) {
                return false;
            }

            const auto vertex_bytes = mesh.vertices.size() * sizeof(render::SceneVertex);
            if (!length(hash, vertex_bytes, operation_failure, stop)) {
                return false;
            }

            std::vector<std::byte> chunk((std::min)(vertex_bytes, std::size_t{64 * 1024}));
            for (std::size_t at = 0; at < vertex_bytes; at += chunk.size()) {
                auto part = std::span(chunk).first((std::min)(chunk.size(), vertex_bytes - at));
                if (!mesh.vertices.read_bytes(at, part, operation_failure, stop)) {
                    return false;
                }

                if (!hash.append(part, operation_failure, stop)) {
                    return false;
                }
            }
            if (!blob(hash, mesh.indices.bytes(), operation_failure, stop)) {
                return false;
            }

            if (!blob(hash, std::as_bytes(std::span(mesh.material_values)), operation_failure, stop)) {
                return false;
            }

            if (!blob(hash, std::as_bytes(std::span(mesh.placements->values())), operation_failure, stop)) {
                return false;
            }

            meshes.push_back({n,
                mesh.mesh,
                mesh.lod_level,
                mesh.vertex_channels,
                mesh.vertices.size(),
                mesh.indices.size(),
                mesh.placements->values().size()});
        }
        if (!blob(hash, std::as_bytes(std::span(geometry.display_model)), operation_failure, stop)) {
            return false;
        }

        std::string read_2;
        if (!hash.finish(read_2, operation_failure, stop)) {
            return false;
        }
        std::string read_3;
        if (!crypto::sha256(std::as_bytes(std::span(geometry.reference_joints)), read_3, operation_failure, stop)) {
            return false;
        }
        raw_geometry_records::Geometry record;
        record.document_geometry = std::move(meshes);
        record.geometry_sha256 = std::move(read_2);
        record.reference_joint_palette_sha256 = std::move(read_3);
        return capture_records::write(record, operation_output, operation_failure);
    }
    RawOutputManifest save_raw_outputs(const std::filesystem::path &capture,
        std::vector<render::OutputBytes> outputs,
        const pipeline::SceneOutputPlan &plan,
        RawOutputProvenance provenance,
        std::span<const CaptureMaterialSources> material_sources,
        std::stop_token stop,
        const std::function<bool(diagnostics::Failure &)> &verify) {
        RawOutputManifest manifest;
        manifest.group = localization::render(plan.group, "en");
        manifest.owner_materials.assign(plan.owner_materials.begin(), plan.owner_materials.end());
        manifest.max_bytes = plan.max_bytes;
        manifest.peak_bytes = plan.peak_bytes;
        manifest.provenance = std::move(provenance);
        if (diagnostics::Failure raw_operation_3_failure; ![&]() -> bool {
            if ((stop).stop_requested()) {
                raw_operation_3_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!verify(raw_operation_3_failure)) {
                return false;
            }

            if (!plan.recorded_slot || !plan.recorded_frame) {
                throw std::logic_error("Raw provenance has no recorded frame");
            }
            std::set<std::uint64_t> visible;
            std::vector<raw_evidence::Mesh> meshes;
            for (const auto &mesh : plan.visible_meshes) {
                visible.insert(mesh.material);
                std::vector<raw_evidence::Range> ranges;
                std::uint64_t instances = 0;
                for (const auto &range : mesh.instances) {
                    ranges.push_back({range.begin, range.end});
                    instances += range.end - range.begin;
                }
                meshes.push_back({mesh.geometry_index,
                    mesh.mesh,
                    mesh.material,
                    mesh.vertices,
                    mesh.indices,
                    instances,
                    std::move(ranges)});
            }
            const bool frame_attachments =
                !plan.resources.empty() && std::ranges::all_of(plan.resources, [](const auto &resource) {
                return !pipeline::bf_output_suffix(resource.label).empty();
            });
            std::vector<RawOutputOwner> selected, owners, contributors;
            std::vector<glz::raw_json> programs;
            for (const auto &material : plan.scene_materials) {
                const auto &instance = *material.instance;
                const auto &execution = instance.program->execution;
                const bool chosen = std::ranges::find(plan.owner_materials, material.id) != plan.owner_materials.end();
                const bool owner = visible.contains(material.id) && instance.accumulation_enabled &&
                    execution.accumulation && execution.accumulation->group == plan.group;
                const bool contributor = visible.contains(material.id) &&
                    (frame_attachments || (execution.contribution && execution.contribution->group == plan.group));
                if (!chosen && !owner && !contributor) {
                    continue;
                }
                std::vector<CaptureSourceMaterial> sources;
                for (const auto &row : material_sources) {
                    if (row.material == material.id) {
                        sources = row.source_materials;
                    }
                }
                glz::raw_json read_1;
                if (!program(instance, read_1, raw_operation_3_failure, stop)) {
                    return false;
                }
                glz::raw_json read_2;
                if (!binding_inputs(instance, read_2, raw_operation_3_failure, stop)) {
                    return false;
                }
                glz::raw_json read_3;
                if (!bound_inputs(material, plan, read_3, raw_operation_3_failure, stop)) {
                    return false;
                }
                RawOutputOwner entry{material.id,
                    visible.contains(material.id),
                    std::move(sources),
                    std::move(read_1),
                    std::move(read_2),
                    std::move(read_3)};
                if (chosen) {
                    programs.push_back(entry.program);
                    selected.push_back(entry);
                }
                if (owner) {
                    owners.push_back(entry);
                }
                if (contributor) {
                    contributors.push_back(std::move(entry));
                }
            }
            manifest.owner_programs = std::move(programs);
            manifest.selected_owners = std::move(selected);
            manifest.visible_group_owners = std::move(owners);
            manifest.contributors = std::move(contributors);
            glz::raw_json encoded_meshes;
            if (!write(meshes, encoded_meshes, raw_operation_3_failure)) {
                return false;
            }
            manifest.visible_meshes = std::move(encoded_meshes);
            manifest.recorded_slot = *plan.recorded_slot;
            std::vector<glz::raw_json> resources;
            for (const auto &resource : plan.input_resources) {
                if ((stop).stop_requested()) {
                    raw_operation_3_failure = diagnostics::cancellation_failure();
                    return false;
                }

                glz::raw_json read_4;
                if (!resource_input(resource, read_4, raw_operation_3_failure, stop)) {
                    return false;
                }
                resources.push_back(std::move(read_4));
            }
            glz::raw_json encoded_resources;
            if (!write(resources, encoded_resources, raw_operation_3_failure)) {
                return false;
            }
            manifest.prepared_input_resources = std::move(encoded_resources);
            manifest.prepared_input_scope =
                "final material bindings plus generated static UBO inputs;frame/exposure/per-mesh writes excluded and frame values captured separately";
            if (frame_attachments) {
                manifest.prepared_input_scope =
                    "BF visible material provenance and static inputs of requested frame attachments. "
                    "Dynamic BF view and wind buffers excluded. Visibility does not prove pixel coverage.";
            }
            std::vector<SourceImage> sources;
            for (const auto &[key, source] : plan.image_sources) {
                sources.push_back({key.first, unsigned(key.second), image_source(source)});
            }
            glz::raw_json encoded_sources;
            if (!write(sources, encoded_sources, raw_operation_3_failure)) {
                return false;
            }
            manifest.source_images = std::move(encoded_sources);
            const auto &frame = *plan.recorded_frame;
            std::string read_5;
            if (!crypto::sha256(std::as_bytes(std::span(&frame, 1)), read_5, raw_operation_3_failure, stop)) {
                return false;
            }
            std::string read_6;
            if (!crypto::sha256(
                    std::as_bytes(std::span(plan.recorded_lights)), read_6, raw_operation_3_failure, stop)) {
                return false;
            }
            glz::raw_json frame_inputs;
            if (!write(glz::obj{"uniform_sha256",
                           read_5,
                           "lights_sha256",
                           read_6,
                           "digest_format",
                           "native little-endian GPU ABI:SceneFrame464B;8SceneLight64B",
                           "camera_exposure",
                           frame.camera_exposure,
                           "environment",
                           frame.environment,
                           "light_count",
                           frame.light_count,
                           "viewport",
                           frame.viewport,
                           "frame_sequence",
                           frame.frame_sequence,
                           "model",
                           frame.model,
                           "view_projection",
                           frame.view_projection,
                           "inverse_view_projection",
                           frame.inverse_view_projection},
                    frame_inputs,
                    raw_operation_3_failure)) {
                return false;
            }
            manifest.frame_inputs = std::move(frame_inputs);
            if (plan.recorded_camera_composition_frame) {
                const auto &camera = *plan.recorded_camera_composition_frame;
                std::string camera_digest;
                if (!crypto::sha256(
                        std::as_bytes(std::span(&camera, 1)), camera_digest, raw_operation_3_failure, stop)) {
                    return false;
                }
                glz::raw_json camera_inputs;
                if (!write(glz::obj{"uniform_resource",
                               plan.camera_composition_frame_resource,
                               "uniform_sha256",
                               camera_digest,
                               "light_count",
                               camera.light_count,
                               "viewport",
                               camera.viewport,
                               "frame_sequence",
                               camera.frame_sequence,
                               "view_projection",
                               camera.view_projection,
                               "digest_scope",
                               "actual host-written independent camera SceneFrame; not GPU readback"},
                        camera_inputs,
                        raw_operation_3_failure)) {
                    return false;
                }
                manifest.camera_composition_frame_inputs = std::move(camera_inputs);
            }
            const auto &settings = manifest.provenance.capture_settings.str;
            std::string read_7;
            if (!crypto::sha256(std::as_bytes(std::span(settings)), read_7, raw_operation_3_failure, stop)) {
                return false;
            }
            manifest.capture_settings_sha256 = std::move(read_7);
            manifest.capture_settings_digest_format =
                "validated supplied UTF-8 JSON text;effective GPU frame and lights hashed separately";
            manifest.shader_compiler = shader::compiler_revision();
            std::wstring executable(32768, L'\0');
            const auto count = GetModuleFileNameW(nullptr, executable.data(), DWORD(executable.size()));
            if (!count || count >= executable.size()) {
                raw_operation_3_failure =
                    diagnostics::Failure{"io_error", "Cannot locate the executable for capture provenance"};
                return false;
            }
            executable.resize(count);
            io::ReadOnlyFile binary;
            if (!io::ReadOnlyFile::open(std::filesystem::path(executable), binary, raw_operation_3_failure)) {
                return false;
            }
            std::string read_8;
            if (!crypto::sha256_file(binary, read_8, raw_operation_3_failure, stop)) {
                return false;
            }
            manifest.executable_sha256 = std::move(read_8);
            if (!binary.verify(raw_operation_3_failure)) {
                return false;
            }

            auto name = capture.filename();
            name.replace_extension(L".outputs");
            std::error_code absolute_capture_error;
            std::filesystem::path absolute_capture = std::filesystem::absolute(capture, absolute_capture_error);
            if (absolute_capture_error) {
                raw_operation_3_failure = diagnostics::Failure{"io_error",
                    io::error_message(absolute_capture_error),
                    diagnostics::FailureKind::error,
                    absolute_capture_error};
                return false;
            }
            std::error_code parent_error;
            std::filesystem::path parent = std::filesystem::canonical(absolute_capture.parent_path(), parent_error);
            if (parent_error) {
                raw_operation_3_failure = diagnostics::Failure{
                    "io_error", io::error_message(parent_error), diagnostics::FailureKind::error, parent_error};
                return false;
            }
            auto root = parent / name;
            std::error_code read_9_error;
            bool read_9 = std::filesystem::create_directory(root, read_9_error);
            if (read_9_error) {
                raw_operation_3_failure = diagnostics::Failure{
                    "io_error", io::error_message(read_9_error), diagnostics::FailureKind::error, read_9_error};
                return false;
            }
            if (!std::move(read_9)) {
                raw_operation_3_failure = diagnostics::Failure{"raw_output_failed",
                    qcodex::localization::message("message.raw-outputs.raw_output_directory_already_exists")};
                return false;
            }
            if (!check_root(root, raw_operation_3_failure)) {
                return false;
            }

            std::error_code read_10_error;
            std::filesystem::path read_10 = std::filesystem::canonical(root, read_10_error);
            if (read_10_error) {
                raw_operation_3_failure = diagnostics::Failure{
                    "io_error", io::error_message(read_10_error), diagnostics::FailureKind::error, read_10_error};
                return false;
            }
            root = std::move(read_10);
            if (root.parent_path() != parent) {
                raw_operation_3_failure = diagnostics::Failure{"raw_output_failed",
                    qcodex::localization::message(
                        "message.raw-outputs.raw_output_directory_resolved_outside_the_capture_parent")};
                return false;
            }
            if (!check_root(root, raw_operation_3_failure)) {
                return false;
            }

            std::string read_11;
            if (!io::encode_path(root, read_11, raw_operation_3_failure)) {
                return false;
            }
            manifest.output_directory = std::move(read_11);
            bool failed = false;
            const auto stable = [&](diagnostics::Failure &operation_failure) {
                return check_root(root, operation_failure) && verify(operation_failure);
            };
            for (std::size_t index = 0; index < outputs.size(); ++index) {
                const auto &output = outputs[index];
                const auto file = (index < 10 ? std::string("0") : std::string{}) + std::to_string(index) + ".bin";
                RawCapturedOutput item;
                item.source = output.source.scene_sample_depth ? "engine_scene_sample_depth" : "preparation_resource";
                if (!pipeline::bf_output_suffix(output.source.label).empty()) {
                    item.source = "bf_frame_attachment";
                }
                item.group = localization::render(plan.group, "en");
                item.resource = output.source.label;
                item.native_resource = output.source.resource;
                if (!write(descriptor(output), item.descriptor, raw_operation_3_failure)) {
                    return false;
                }
                item.usage = output.usage;
                item.staging_bytes = output.staging_bytes;
                item.expected_file = file;
                diagnostics::Failure raw_operation_2_failure;
                const bool raw_operation_2 = [&]() -> bool {
                    if (!output.error.empty()) {
                        raw_operation_2_failure = diagnostics::Failure{"raw_output_failed", output.error};
                        return false;
                    }
                    if ((stop).stop_requested()) {
                        raw_operation_2_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    if (!stable(raw_operation_2_failure)) {
                        return false;
                    }

                    std::string hash;
                    if (!crypto::sha256(output.bytes, hash, raw_operation_2_failure, stop)) {
                        return false;
                    }
                    item.source_bytes = output.bytes.size();
                    item.source_sha256 = hash;
                    std::filesystem::path read_1;
                    if (!io::decode_path(file, read_1, raw_operation_2_failure)) {
                        return false;
                    }
                    if (!io::publish_new_atomically(root / std::move(read_1),
                            [&](const io::StreamWriter &write, diagnostics::Failure &stream_failure) -> bool {
                        return write(output.bytes, stream_failure);
                    },
                            raw_operation_2_failure,
                            stop,
                            [&](diagnostics::Failure &publication_issue) {
                        return stable(publication_issue);
                    })) {
                        return false;
                    }

                    item.status = "saved";
                    item.file = file;
                    item.bytes = output.bytes.size();
                    item.sha256 = hash;
                    item.digest_scope = "payload_written_without_value_conversion";
                    return true;
                }();
                if (!raw_operation_2) {
                    const auto &error = raw_operation_2_failure;
                    failed = true;
                    item.status = "failed";
                    item.error = localization::render(error.message, "en");
                }
                manifest.outputs.push_back(std::move(item));
            }
            manifest.status = failed ? "partial" : "saved";
            std::string bytes;
            if (!capture_records::write(manifest, bytes, raw_operation_3_failure)) {
                return false;
            }
            diagnostics::Failure raw_operation_1_failure;
            const bool raw_operation_1 = [&]() -> bool {
                if (!io::publish_new_atomically(root / L"manifest.json",
                        [&](const io::StreamWriter &write, diagnostics::Failure &stream_failure) -> bool {
                    return write(std::as_bytes(std::span(bytes.data(), bytes.size())), stream_failure);
                },
                        raw_operation_1_failure,
                        stop,
                        [&](diagnostics::Failure &publication_issue) {
                    return stable(publication_issue);
                })) {
                    return false;
                }

                std::string read_1;
                if (!io::encode_path(root / L"manifest.json", read_1, raw_operation_1_failure)) {
                    return false;
                }
                manifest.manifest_file = std::move(read_1);
                return true;
            }();
            if (!raw_operation_1) {
                const auto &error = raw_operation_1_failure;
                manifest.status = "partial";
                manifest.manifest_error = localization::render(error.message, "en");
            }
            return true;
        }()) {
            const auto &error = raw_operation_3_failure;
            manifest.status = "failed";
            manifest.error = localization::render(error.message, "en");
        }

        return manifest;
    }
} // namespace qcodex::preview
