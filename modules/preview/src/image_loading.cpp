#include <qcodex/assets/log.hpp>
#include <qcodex/pipeline/scene_geometry.hpp>
#include <qcodex/preview/offline_render.hpp>
#include <qcodex/image/pixels.hpp>
#include "runtime.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <unordered_map>

namespace qcodex::preview {
    std::vector<std::uint32_t> map_material_mip_levels(const pipeline::SceneGeometry &scene,
        const asset::AppearanceData &base,
        const render::VisibilityView &view,
        std::uint32_t pixel_height,
        std::stop_token stop) {
        constexpr auto unavailable = UINT32_MAX;
        std::vector<std::uint32_t> target(base.images.size(), unavailable);
        std::vector<float> projected_uv(base.images.size());
        std::unordered_map<const render::InstanceSet *, std::optional<std::pair<float, std::uint32_t>>> nearest;
        const auto texel_size = [&](std::size_t index, std::uint32_t mip) {
            const auto &image = base.images[index].description;
            std::size_t bytes = 0;
            diagnostics::Failure failure;
            if (!image::encoded_size(std::max(1u, image.width >> mip),
                    std::max(1u, image.height >> mip),
                    image.dxgi_format,
                    bytes,
                    failure)) {
                return std::size_t(0);
            }
            return bytes;
        };
        for (std::size_t index = 0; index < base.images.size(); ++index) {
            const auto &image = base.images[index].description;
            if (image.map_mip_streamable && image.selected_mip && image.mip_count > 1 && image.mip_count <= 32) {
                target[index] = *image.selected_mip;
            }
        }
        for (const auto &mesh : scene.meshes) {
            if (stop.stop_requested()) {
                return {};
            }
            if (!mesh.material || !mesh.placements || mesh.indices.size() < 3 ||
                !std::ranges::any_of(mesh.material->bindings, [&](const auto &binding) {
                const auto *texture = std::get_if<materials::TextureInput>(&binding.value);
                return texture && texture->texture && texture->texture->value < target.size() &&
                    target[texture->texture->value] != unavailable;
            })) {
                continue;
            }
            auto [entry, inserted] = nearest.try_emplace(mesh.placements.get());
            if (inserted) {
                entry->second = mesh.placements->closest_visible(view);
            }
            if (!entry->second) {
                continue;
            }
            const auto [distance, placement] = *entry->second;
            const auto &transform = mesh.placements->values()[placement].transform;
            float pixels_per_uv = 0;
            // 四条原 UV0 边的投影只是优先级估算；实际纹素过滤仍由 shader 和采样器决定。
            const auto triangles = mesh.indices.size() / 3;
            const auto samples = std::min<std::size_t>(4, triangles);
            for (std::size_t n = 0; n < samples; ++n) {
                const auto triangle = n * triangles / samples * 3;
                const auto a = mesh.vertices[mesh.indices[triangle]];
                for (std::size_t corner = 1; corner <= 2; ++corner) {
                    const auto b = mesh.vertices[mesh.indices[triangle + corner]];
                    const auto uv =
                        std::hypot(a.texcoords_01[0] - b.texcoords_01[0], a.texcoords_01[1] - b.texcoords_01[1]);
                    if (uv <= 1e-5f) {
                        continue;
                    }
                    render::Point3 extent{};
                    for (std::size_t axis = 0; axis < extent.size(); ++axis) {
                        extent[axis] = transform[axis] * (a.position[0] - b.position[0]) +
                            transform[axis + 4] * (a.position[1] - b.position[1]) +
                            transform[axis + 8] * (a.position[2] - b.position[2]);
                    }
                    pixels_per_uv = std::max(pixels_per_uv,
                        std::hypot(extent[0], extent[1], extent[2]) * float(pixel_height) /
                            (2 * std::max(view.tan_half_fov, 0.01f) * std::max(distance, 0.01f) * uv));
                }
            }
            for (const auto &binding : mesh.material->bindings) {
                const auto *texture = std::get_if<materials::TextureInput>(&binding.value);
                if (texture && texture->texture && texture->texture->value < target.size() &&
                    target[texture->texture->value] != unavailable) {
                    auto &demand = projected_uv[texture->texture->value];
                    demand = std::max(demand, pixels_per_uv);
                }
            }
        }
        std::vector<std::size_t> order(target.size());
        std::iota(order.begin(), order.end(), 0);
        std::ranges::sort(order, [&](std::size_t left, std::size_t right) {
            return projected_uv[left] > projected_uv[right];
        });
        // 预留线性、sRGB 两份物理上传；基础档和前一帧的退休资源另由 Render 管理。
        std::size_t remaining = 128 * 1024 * 1024;
        for (const auto index : order) {
            if (projected_uv[index] <= 0) {
                break;
            }
            const auto &image = base.images[index].description;
            const auto resolution = std::max(image.width, image.height);
            const auto wanted = static_cast<std::uint32_t>(
                std::clamp(std::floor(std::log2(float(resolution) / projected_uv[index])), 0.f, float(target[index])));
            while (target[index] > wanted) {
                const auto bytes = texel_size(index, target[index] - 1);
                if (!bytes || bytes > remaining) {
                    break;
                }
                remaining -= bytes;
                --target[index];
            }
        }
        return target;
    }

    bool MaterialImageResult::usable() const {
        return !error && value && !value->image.diagnostic && value->image.description.selected_mip &&
            (!exact_mip || *value->image.description.selected_mip == target_mip) &&
            !value->image.description.native_payload().empty();
    }

    std::vector<std::uint32_t> material_image_candidates(
        const asset::AppearanceData &appearance, const std::set<std::uint32_t> &skip, std::size_t window) {
        std::vector<std::uint32_t> result;
        if (!window) {
            return result;
        }
        for (std::uint32_t index = 0; index < appearance.images.size(); ++index) {
            if (skip.contains(index)) {
                continue;
            }
            const auto &image = appearance.images[index];
            const auto code = image.diagnostic ? image.diagnostic->code : std::string{};
            if (image.description.selected_mip.value_or(0) > 0 || code == "missing_stream" || code == "missing_cdn" ||
                code == "not_requested") {
                result.push_back(index);
                if (result.size() >= std::min<std::size_t>(window, 32)) {
                    break;
                }
            }
        }
        return result;
    }
    jobs::Task<std::shared_ptr<const RenderInput>> Service::start_material_image_upgrade(
        const source::SourceContext &installation,
        const asset::AssetRef &owner,
        std::shared_ptr<const RenderInput> base) const {
        if (!base || !base->snapshot) {
            return {};
        }
        const auto *origin = std::get_if<AssetOrigin>(&base->snapshot->request.origin);
        if (!origin || origin->asset != owner) {
            return {};
        }
        const auto &input = base->geometry;
        if (!input.materials || !input.images || !input.source || !input.materials->appearance ||
            (!std::holds_alternative<std::shared_ptr<const asset::SourceModel>>(base->snapshot->source) &&
                !std::holds_alternative<std::shared_ptr<const asset::SourceMaterial>>(base->snapshot->source))) {
            return {};
        }

        // 只处理当前程序实际引用、由读取器允许补图的槽。多视图共享一次读取。
        const auto &slots = input.materials->appearance->images;
        std::vector<std::uint32_t> indices;
        for (const auto &[key, image] : input.images->sources) {
            const auto index = key.first;
            if (index < slots.size() && slots[index].description.automatic_mip_upgrade &&
                (indices.empty() || indices.back() != index)) {
                indices.push_back(index);
            }
        }
        if (indices.empty()) {
            return {};
        }
        MaterialImageRequest request{installation, owner, input.source, input.materials->appearance};
        return core->image_tasks.launch("preview.material-images",
            [this, base = std::move(base), request = std::move(request), indices = std::move(indices)](
                jobs::TaskContext context) mutable -> jobs::Work<std::shared_ptr<const RenderInput>> {
            const auto stop = context.stop_token();
            auto appearance = std::make_shared<asset::AppearanceData>(*request.appearance);
            std::vector<std::shared_ptr<const asset::ISourceLease>> leases;
            for (std::size_t first = 0; first < indices.size(); first += request.window) {
                if (stop.stop_requested()) {
                    co_return diagnostics::cancellation_failure();
                }
                request.targets.clear();
                for (auto i = first; i < std::min(indices.size(), first + request.window); ++i) {
                    request.targets.push_back({indices[i], 0, true});
                }
                auto task = start_material_images(request);
                task.context().parent(context.id());
                const std::stop_callback cancel(stop, [&task] {
                    task.cancel();
                });
                auto result = co_await task;
                if (!result) {
                    co_return result.error();
                }
                auto patch = std::move(result).value();
                if (stop.stop_requested() || patch.cancelled) {
                    co_return diagnostics::cancellation_failure();
                }
                if (patch.failure) {
                    co_return diagnostics::Failure{patch.failure->code, patch.failure->message};
                }
                if (patch.source != request.source || patch.appearance != request.appearance ||
                    patch.images.size() != request.targets.size()) {
                    co_return diagnostics::Failure{"source_changed", "Material image source changed"};
                }
                for (std::size_t i = 0; i < patch.images.size(); ++i) {
                    auto &item = patch.images[i];
                    if (item.error) {
                        co_return diagnostics::Failure{item.error->code, item.error->message};
                    }
                    const auto index = request.targets[i].index;
                    auto &slot = appearance->images[index];
                    if (item.index != index || !item.usable() || !item.value->lease ||
                        item.value->image_index != index || slot.source_asset_id != item.value->image.source_asset_id ||
                        slot.description.logical_key != item.value->image.description.logical_key) {
                        co_return diagnostics::Failure{"source_changed", "Material image no longer matches its slot"};
                    }
                    leases.push_back(item.value->lease);
                    slot = std::move(item.value->image);
                }
            }
            auto next = std::make_shared<RenderInput>(*base);
            auto updated = std::make_shared<materials::PreparedMaterials>(*base->geometry.materials);
            updated->appearance = appearance;
            auto uploads = std::make_shared<materials::PreparedImageUploads>();
            diagnostics::Failure failure;
            if (!materials::prepare_image_changes(
                    *updated, *appearance, *base->geometry.images, indices, *uploads, failure, stop)) {
                co_return failure;
            }
            for (const auto &issue : uploads->diagnostics) {
                if (std::ranges::binary_search(indices, issue.image)) {
                    co_return diagnostics::Failure{issue.diagnostic.code, issue.diagnostic.message};
                }
            }
            next->geometry.materials = std::move(updated);
            next->geometry.images = std::move(uploads);
            next->verify = [verify = base->verify, leases = std::move(leases)](diagnostics::Failure &error) {
                return (!verify || verify(error)) && std::ranges::all_of(leases, [&](const auto &lease) {
                    return lease->verify(error);
                });
            };
            if (!next->verify_sources(failure)) {
                co_return failure;
            }
            co_return std::shared_ptr<const RenderInput>(std::move(next));
        });
    }

    jobs::Task<MaterialImagePatch> Service::start_material_images(MaterialImageRequest request) const {
        return core->image_tasks.launch("material.images",
            [this, request = std::move(request)](jobs::TaskContext context) mutable -> jobs::Work<MaterialImagePatch> {
            if (!request.source || !request.appearance || !request.window) {
                co_return diagnostics::Failure{
                    "invalid_material_images", "Image loading needs retained source and appearance"};
            }
            if (context.stop_token().stop_requested()) {
                co_return diagnostics::cancellation_failure();
            }
            MaterialImagePatch patch{request.source, request.appearance};
            const bool adaptive = !request.targets.empty();
            if (!adaptive) {
                for (const auto index : material_image_candidates(*request.appearance, request.skip, request.window)) {
                    request.targets.push_back({index, 0, true});
                }
            }
            for (const auto &target : request.targets) {
                if (target.index >= request.appearance->images.size()) {
                    co_return diagnostics::Failure{"invalid_material_images", "Requested image is outside its source"};
                }
                patch.images.push_back({target.index, {}, {}, target.mip, target.download_finer});
            }
            context.report({"read", {}, "items", 0, patch.images.size()});
            if (request.progress) {
                request.progress(0, patch.images.size());
            }
            std::vector<jobs::Task<asset::SourceMaterialImage>> children;
            for (std::size_t position = 0; position < patch.images.size(); ++position) {
                const auto target = request.targets[position];
                auto child = core->image_reads.launch("material.image",
                    [this, request, target, position](
                        jobs::TaskContext context) -> tasks::Result<asset::SourceMaterialImage> {
                    asset::ImageReadOptions options;
                    options.prefer_independent_part =
                        request.appearance->images[target.index].description.automatic_mip_upgrade;
                    const auto index = target.index;
                    if (target.download_finer) {
                        options.mip = target.mip;
                    } else {
                        const auto &image = request.appearance->images[index].description;
                        options.native_max_edge =
                            std::clamp(std::max(image.width, image.height) >> std::min(target.mip, 31u), 1u, 4096u);
                    }

                    if (request.stream) {
                        options.stream_progress = [sink = request.stream, position](
                                                      const asset::StreamProgress &progress) {
                            sink(position, progress);
                        };
                    }
                    asset::SourceMaterialImage value;
                    diagnostics::Failure failure;
                    if (!core->catalog_service.material_image(request.installation,
                            request.owner,
                            *request.source,
                            *request.appearance,
                            index,
                            value,
                            failure,
                            options,
                            context.stop_token())) {
                        if (target.download_finer || failure.code == "source_changed") {
                            assets::log_asset_failure(diagnostics::Severity::warning,
                                "Preview.MaterialImage",
                                failure,
                                request.owner,
                                std::format("material image index={} source={}",
                                    index,
                                    diagnostics::path_text(request.source->path)));
                        }
                        return failure;
                    }
                    return value;
                });
                child.context().parent(context.id());
                children.push_back(std::move(child));
            }
            const std::stop_callback cancel(context.stop_token(), [&children] {
                for (const auto &child : children) {
                    child.cancel();
                }
            });
            for (std::size_t position = 0; position < children.size(); ++position) {
                auto result = co_await children[position];
                auto &item = patch.images[position];
                if (result) {
                    item.value = std::move(result).value();
                } else if (result.error().kind == diagnostics::FailureKind::cancelled) {
                    patch.cancelled = true;
                } else {
                    item.error = asset::DataDiagnostic{result.error().code, result.error().message};
                    if (item.error->code == "source_changed") {
                        patch.failure = item.error;
                        for (const auto &child : children) {
                            child.cancel();
                        }
                    }
                }
                context.report({"read", {}, "items", position + 1, children.size()});
                if (request.progress) {
                    request.progress(position + 1, children.size());
                }
            }
            if (!adaptive && !patch.cancelled && !context.stop_token().stop_requested()) {
                for (const auto &item : patch.images) {
                    if (!item.error && !item.usable()) {
                        const auto diagnostic = item.value ? item.value->image.diagnostic : std::nullopt;
                        const diagnostics::Failure failure{diagnostic ? diagnostic->code : "missing_material_image",
                            diagnostic ? diagnostic->message : "No usable mip 0 returned"};
                        assets::log_asset_failure(diagnostics::Severity::warning,
                            "Preview.MaterialImage",
                            failure,
                            request.owner,
                            std::format("material image index={} source={}",
                                item.index,
                                diagnostics::path_text(request.source->path)));
                    }
                }
            }
            // 全部读取结清后才发布报告；来源变化不会作为可发布的部分补载。
            co_return patch;
        },
            jobs::Priority::foreground,
            [](const tasks::Result<MaterialImagePatch> &result) -> std::optional<diagnostics::Failure> {
            const auto &patch = result.value();
            if (patch.failure) {
                return diagnostics::Failure{
                    patch.failure->code, patch.failure->message, diagnostics::FailureKind::error, {}, true};
            }
            if (patch.cancelled) {
                return diagnostics::cancellation_failure();
            }
            for (const auto &item : patch.images) {
                if (item.error) {
                    return diagnostics::Failure{
                        item.error->code, item.error->message, diagnostics::FailureKind::error, {}, true};
                }
                if (!item.usable()) {
                    const auto error = item.value ? item.value->image.diagnostic : std::nullopt;
                    return diagnostics::Failure{error ? error->code : "missing_material_image",
                        error ? error->message : "No usable mip 0 returned",
                        diagnostics::FailureKind::error,
                        {},
                        true};
                }
            }
            return {};
        });
    }
}
