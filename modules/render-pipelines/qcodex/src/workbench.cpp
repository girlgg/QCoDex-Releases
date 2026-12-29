#include "workbench.hpp"
#include <qcodex/forward/display_geometry.hpp>
#include <qcodex/materials/compiler.hpp>
#include <algorithm>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/forward/scene_decals.hpp>
#include <set>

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
        SceneGeometry result;
        if (!project_forward(shared_from_this(), input, materials, display, result, operation_failure, stop)) {
            return false;
        }
        // 只有工作台消费静态投射图集。地形贴花由地形路径独立准备。
        const auto decals =
            std::visit([]<class T>(const std::shared_ptr<const T> &source) -> std::span<const asset::SceneDecals> {
            if constexpr (std::is_same_v<T, asset::SourceModel>) {
                return {};
            } else {
                return source->scene.decals;
            }
        }, input);
        if (!decals.empty() && !prepare_static_decals(decals, result.decals, operation_failure, stop)) {
            return false;
        }
        // 只有工作台的线框 pass 使用去重边表。索引已经包含细分网格的顶点偏移。
        for (auto &mesh : result.meshes) {
            std::set<std::pair<std::uint32_t, std::uint32_t>> edges;
            for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
                if ((i & 1023) == 0 && stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                for (std::size_t j = 0; j < 3; ++j) {
                    const auto a = mesh.indices[i + j];
                    const auto b = mesh.indices[i + (j + 1) % 3];
                    edges.emplace(std::min(a, b), std::max(a, b));
                }
            }
            if (edges.size() > UINT32_MAX / 2) {
                operation_failure = {"resource_limit",
                    localization::message("message.scene-geometry.geometry_wire_index_range_overflow")};
                return false;
            }
            mesh.wire_indices.reserve(edges.size() * 2);
            for (const auto &[a, b] : edges) {
                mesh.wire_indices.push_back(a);
                mesh.wire_indices.push_back(b);
            }
        }
        output = std::move(result);
        return true;
    }
    bool Workbench::supports_primitive(const materials::MaterialProgram &program, diagnostics::Failure &failure) const {
        return material_primitive_compatible(program, failure);
    }
    bool Workbench::primitive(std::shared_ptr<const materials::Instance> instance,
        int shape,
        SceneGeometry &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        if (!prepare_material_primitive(*this, std::move(instance), shape, true, output, failure, stop)) {
            return false;
        }
        output.pipeline = shared_from_this();
        return true;
    }
}
