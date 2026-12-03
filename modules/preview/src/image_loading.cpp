#include <qcodex/assets/log.hpp>
#include "runtime.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>

namespace qcodex::preview {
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
    jobs::Task<MaterialImagePatch> Service::start_material_images(MaterialImageRequest request) const {
        return core->image_tasks.launch("material.images",
            [this, request = std::move(request)](jobs::TaskContext context) -> jobs::Work<MaterialImagePatch> {
            if (!request.source || !request.appearance || !request.window) {
                co_return diagnostics::Failure{
                    "invalid_material_images", "Image loading needs retained source and appearance"};
            }
            if (context.stop_token().stop_requested()) {
                co_return diagnostics::cancellation_failure();
            }
            MaterialImagePatch patch{request.source, request.appearance};
            for (const auto index : material_image_candidates(*request.appearance, request.skip, request.window)) {
                patch.images.push_back({index, {}, {}});
            }
            context.report({"read", {}, "items", 0, patch.images.size()});
            if (request.progress) {
                request.progress(0, patch.images.size());
            }
            std::vector<jobs::Task<asset::SourceMaterialImage>> children;
            for (std::size_t position = 0; position < patch.images.size(); ++position) {
                const auto index = patch.images[position].index;
                auto child = core->image_reads.launch("material.image",
                    [this, request, index, position](
                        jobs::TaskContext context) -> tasks::Result<asset::SourceMaterialImage> {
                    asset::ImageReadOptions options;
                    options.mip = 0;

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
                        assets::log_asset_failure(diagnostics::Severity::warning,
                            "Preview.MaterialImage",
                            failure,
                            request.owner,
                            std::format("material image index={} source={}",
                                index,
                                diagnostics::path_text(request.source->path)));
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
            if (!patch.cancelled && !context.stop_token().stop_requested()) {
                for (const auto &item : patch.images) {
                    if (!item.error &&
                        (!item.value || item.value->image.description.selected_mip != 0 ||
                            item.value->image.description.native_payload().empty() || item.value->image.diagnostic)) {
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
                if (!item.value || item.value->image.description.selected_mip != 0 ||
                    item.value->image.description.native_payload().empty() || item.value->image.diagnostic) {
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
