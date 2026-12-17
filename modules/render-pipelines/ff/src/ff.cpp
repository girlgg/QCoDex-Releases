#include "frame.hpp"
#include <qcodex/pipeline/ff.hpp>

namespace qcodex::pipeline {
    using namespace render;
    using namespace materials;
    namespace {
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
            std::visit([&](const auto &source) {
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
                }
            }, input);
            return true;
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
            return plan_model(ff::build_frame,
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
            return prepare_model_async(ff::build_frame,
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
