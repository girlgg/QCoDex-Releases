#include "workbench.hpp"
#include <qcodex/forward/display_geometry.hpp>
#include <qcodex/materials/compiler.hpp>
#include <algorithm>

namespace qcodex::pipeline {
    std::shared_ptr<const Pipeline> make_workbench(std::shared_ptr<const materials::Compiler> compiler) {
        return std::make_shared<Workbench>(std::move(compiler));
    }
    bool Workbench::prepare_materials(const SceneInput &input,
        materials::PreparedMaterials &prepared,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        return forward_materials(compiler(), input, prepared, operation_failure, stop);
    }
    bool Workbench::project(const asset::GeometryPreviewSource &input,
        const materials::PreparedMaterials &materials,
        const render::Matrix &display,
        SceneGeometry &output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        return project_forward(shared_from_this(), input, materials, display, output, operation_failure, stop);
    }
    bool Workbench::supports_primitive(const materials::MaterialProgram &program, diagnostics::Failure &failure) const {
        return material_primitive_compatible(program, failure);
    }
    bool Workbench::primitive(std::shared_ptr<const materials::Instance> instance,
        int shape,
        SceneGeometry &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        if (!prepare_material_primitive(std::move(instance), shape, output, failure, stop)) {
            return false;
        }
        output.pipeline = shared_from_this();
        return true;
    }
}
