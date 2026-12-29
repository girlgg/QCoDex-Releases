#include "frame.hpp"
#include "particles.hpp"
#include <qcodex/pipeline/ff.hpp>

namespace qcodex::pipeline {
    using namespace render;
    using namespace materials;
    namespace ff {
        struct Cod23Renderer final : FastfileRenderer {
            static constexpr std::string_view id = "cod23";
            Cod23Renderer() {
                linear_probes = true;
                legacy_shading = true;
                local_media = true;
                map_sdr = true;
                contact_shadows = false;
            }
        };
        // 两版当前共享已还原的 FF25 算法，后续差异由各自实现持有。
        struct Cod25Renderer final : FastfileRenderer {
            static constexpr std::string_view id = "cod25";
        };
        struct Cod26Renderer final : FastfileRenderer {
            static constexpr std::string_view id = "cod26";
        };

        const FastfileRenderer &renderer(const SceneView &view) {
            static const Cod23Renderer cod23;
            static const Cod25Renderer cod25;
            static const Cod26Renderer cod26;
            if (view.renderer == Cod23Renderer::id) {
                return cod23;
            }
            if (view.renderer == Cod25Renderer::id) {
                return cod25;
            }
            return cod26;
        }
    }
    namespace {
        bool build_frame(std::shared_ptr<const SceneGeometry> geometry,
            const PreparedImageUploads &uploads,
            SceneView frame,
            std::string prefix,
            SceneDraft &draft,
            diagnostics::Failure &failure,
            std::stop_token cancel,
            std::shared_ptr<const SceneGeometryRecipe> recipe) {
            if (!geometry || !geometry->pipeline) {
                failure = {"ff_scene_invalid", "FF requires prepared scene geometry"};
                return false;
            }
            const auto selected = geometry->pipeline->resolve_renderer(*geometry, frame.renderer);
            if (selected.empty()) {
                failure = {"incompatible_renderer", "Renderer is unavailable for this Fastfile format"};
                return false;
            }
            frame.renderer = selected;
            return ff::renderer(frame).build_frame(std::move(geometry),
                uploads,
                std::move(frame),
                std::move(prefix),
                draft,
                failure,
                cancel,
                std::move(recipe));
        }

        bool accepts_fastfile(const asset::SourceReceipt &source) {
            const auto &id = source.identity;
            return id.provider_id == "native" && id.family_id == "fastfile" &&
                (id.format_version == "24" || id.format_version == "25");
        }

        bool check_input(const asset::GeometryPreviewSource &input, diagnostics::Failure &failure) {
            if (!std::visit([](const auto &source) {
                return source && accepts_fastfile(*source);
            }, input)) {
                failure = {"ff_geometry_required", "FF requires verified native Fastfile 24 or 25 geometry"};
                return false;
            }
            return true;
        }
        /// @brief FF 模型来源核验、几何准备与帧计划入口。
        class Fastfile final : public Pipeline {
        public:
            bool accepts_geometry(const asset::SourceReceipt &model) const override {
                return accepts_fastfile(model);
            }
            std::span<const std::string_view> renderers(const SceneGeometry &scene) const override {
                static constexpr std::string_view ff24[]{ff::Cod23Renderer::id};
                static constexpr std::string_view cod25[]{ff::Cod25Renderer::id, ff::Cod26Renderer::id};
                static constexpr std::string_view cod26[]{ff::Cod26Renderer::id, ff::Cod25Renderer::id};
                if (scene.model_format == "native/fastfile/24") {
                    return ff24;
                }
                // 仅在缺少目录证据时使用已核验的构建号，不按版本号大小推断世代。
                if (scene.installation_candidate == "cod25" ||
                    (scene.installation_candidate.empty() && scene.effective_changelist == 29648188u)) {
                    return cod25;
                }
                return cod26;
            }
            Kind kind() const override {
                return Kind::ff;
            }
            explicit Fastfile(std::shared_ptr<const materials::Compiler> compiler) : Pipeline(std::move(compiler)) {}

            bool prepare_materials(const SceneInput &,
                materials::PreparedMaterials &,
                diagnostics::Failure &,
                std::stop_token) const override;

            bool project(const asset::GeometryPreviewSource &,
                const materials::PreparedMaterials &,
                const render::Matrix &,
                SceneGeometry &,
                diagnostics::Failure &,
                std::stop_token) const override;

            bool supports_primitive(const materials::MaterialProgram &, diagnostics::Failure &) const override;

            bool primitive(std::shared_ptr<const materials::Instance>,
                int,
                SceneGeometry &,
                diagnostics::Failure &,
                std::stop_token) const override;

            bool plan_scene(std::shared_ptr<const SceneGeometry>,
                const materials::PreparedImageUploads &,
                SceneView,
                std::string prefix,
                ScenePlan &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel,
                std::shared_ptr<const SceneGeometryRecipe> geometry) const override;

            jobs::Work<ScenePlan> prepare_scene_async(std::shared_ptr<const SceneGeometry>,
                std::shared_ptr<const materials::PreparedImageUploads>,
                SceneView,
                std::string prefix,
                std::stop_token cancel,
                std::shared_ptr<const SceneGeometryRecipe> geometry) const override;
        };
        bool Fastfile::prepare_materials(const SceneInput &input,
            PreparedMaterials &prepared,
            diagnostics::Failure &failure,
            std::stop_token stop) const {
            if (input.neutral_inspection) {
                failure = {"ff_display_unsupported", "FF requires native model materials"};
                return false;
            }
            return check_input(input.source, failure) && forward_materials(compiler(), input, prepared, failure, stop);
        }
        bool Fastfile::project(const asset::GeometryPreviewSource &input,
            const PreparedMaterials &materials,
            const Matrix &display,
            SceneGeometry &output,
            diagnostics::Failure &failure,
            std::stop_token stop) const {
            if (!check_input(input, failure) ||
                !project_forward(shared_from_this(), input, materials, display, output, failure, stop)) {
                return false;
            }
            return std::visit([&](const auto &source) {
                if constexpr (requires { source->scene.illumination_fields; }) {
                    if (source->scene.terrain_texture_bindings && source->scene.terrain_texture_bindings->coverage) {
                        output.terrain = {source, &*source->scene.terrain_texture_bindings};
                        if (source->scene.virtual_texture) {
                            output.terrain_pages = {source, &*source->scene.virtual_texture};
                        }
                    }
                    if (!source->scene.illumination_fields.empty()) {
                        output.illumination_fields = {source, &source->scene.illumination_fields};
                    }
                    if (!source->scene.effect_sources.empty()) {
                        return ff::prepare_particles(source->scene, output, failure);
                    }
                }
                return true;
            }, input);
        }
        bool Fastfile::supports_primitive(const MaterialProgram &, diagnostics::Failure &failure) const {
            failure = {"ff_primitive_unsupported", "FF does not support material primitives"};
            return false;
        }
        bool Fastfile::primitive(std::shared_ptr<const Instance>,
            int,
            SceneGeometry &,
            diagnostics::Failure &failure,
            std::stop_token) const {
            failure = {"ff_primitive_unsupported", "FF does not support material primitives"};
            return false;
        }
        bool Fastfile::plan_scene(std::shared_ptr<const SceneGeometry> geometry,
            const PreparedImageUploads &uploads,
            SceneView frame,
            std::string prefix,
            ScenePlan &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            std::shared_ptr<const SceneGeometryRecipe> recipe) const {
            return plan_model(build_frame,
                std::move(geometry),
                uploads,
                std::move(frame),
                std::move(prefix),
                operation_output,
                operation_failure,
                cancel,
                std::move(recipe));
        }
        jobs::Work<ScenePlan> Fastfile::prepare_scene_async(std::shared_ptr<const SceneGeometry> geometry,
            std::shared_ptr<const PreparedImageUploads> uploads,
            SceneView frame,
            std::string prefix,
            std::stop_token cancel,
            std::shared_ptr<const SceneGeometryRecipe> recipe) const {
            return prepare_model_async(build_frame,
                std::move(geometry),
                std::move(uploads),
                std::move(frame),
                std::move(prefix),
                cancel,
                std::move(recipe));
        }
    }

    std::shared_ptr<const Pipeline> make_ff(std::shared_ptr<const materials::Compiler> compiler) {
        return std::make_shared<Fastfile>(std::move(compiler));
    }
}
