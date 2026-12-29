#pragma once
#include "vector.hpp"
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/serialization/json.hpp>
#include "capture_settings.hpp"
#include <qcodex/preview/rendering.hpp>
#include <qcodex/preview/session.hpp>
namespace qcodex::catalog {
    class Service;
}
namespace qcodex::preview {
    /// @brief 计算材质隔离后实际保留的放置几何在显示空间的包围盒，无可见几何时返回空值。
    bool isolated_bounds(const pipeline::SceneGeometry &geometry,
        std::optional<std::array<Vector3, 2>> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop);

    /// @brief 来源材质表的完整证据，不从显示名或共享母材质推导来源关系。
    struct CaptureSourceMaterial {
        std::size_t id = 0;
        std::string logical_key, source_asset;
        std::size_t local_material = 0;
        std::string input_sha256, reader_revision, adapter_revision;
        bool operator==(const CaptureSourceMaterial &) const = default;
    };
    struct CaptureMaterialSources {
        std::size_t material = 0;
        std::vector<CaptureSourceMaterial> source_materials;
    };
    struct CaptureIdentity {
        std::string provider, game, build;
    };
    struct CaptureSource {
        std::string asset_id;
        CaptureIdentity identity;
        std::string input_sha256, reader_revision, adapter_revision;
    };
    struct CaptureParameter {
        std::string type;
        material::Value values;
    };
    struct CaptureOverride {
        std::string logical_key, source_asset, algorithm, program;
        bool source_prepared = true;
        std::map<std::string, CaptureParameter, std::less<>> parameters;
    };
    struct CaptureRawOwner {
        std::size_t id = 0;
        std::string logical_key, source_asset;
    };
    /// @brief 本次来源重准备与材质覆盖的普通报告，准备失败时不作为成功结果发布。
    struct CaptureMaterialReport {
        std::vector<CaptureSourceMaterial> materials;
        std::vector<CaptureOverride> overrides;
        std::optional<std::uint32_t> only_material;
        std::optional<CaptureRawOwner> raw_owner;
        std::vector<CaptureSource> sources;
        std::optional<std::vector<glz::raw_json>> prepared_sources, isolated_geometry;
        std::optional<std::vector<CaptureMaterialSources>> render_materials;
    };
    /// @brief 用实际绘制槽号建立选择状态。没有高亮时保持空状态，允许固定视图裁剪。
    std::vector<render::MeshViewState> scene_object_states(const PreparedGeometry &);
    /// @brief 升档目标数、实际改善数、仍低于目标的数量，后两项可重叠。
    struct MapResidency {
        /// @brief 加载前的放置需求，各计原始档号，阴影和相机可以重合。
        std::vector<std::uint64_t> camera_lods, shadow_lods;
        std::uint64_t unbounded_instances = 0, rejected_instances = 0;
        std::uint32_t requested_images = 0, upgraded_images = 0, unmet_images = 0;
    };
    /// @brief 捕获与离线视图的灯光覆盖。仅在本次同步调用期间借用。
    /// @note 仅单帧捕获在视图选定后重新关联材质与所有者。
    struct MapCapture {
        const CaptureSettings &settings;
        CaptureMaterialReport *report = nullptr;
        std::vector<std::shared_ptr<const materials::Instance>> *owners = nullptr;
        const render::SceneLighting *lighting = nullptr;
        std::optional<std::uint32_t> environment_state;
    };
    /// @brief 按最终相机同步准备视口或离屏地图，发布前复核补图租约。
    bool prepare_map_residency(const Snapshot &,
        const catalog::Service &,
        const source::SourceContext &,
        PreparedGeometry &,
        const render::VisibilityView &,
        std::uint32_t height,
        bool highest,
        MapResidency &,
        diagnostics::Failure &,
        std::stop_token,
        bool download = false,
        MapCapture *capture = nullptr);
    bool prepare_capture_geometry(const preview::Snapshot &,
        const pipeline::Pipeline &,
        const CaptureSettings &,
        const catalog::Service *,
        CaptureMaterialReport &material_report,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        std::vector<std::shared_ptr<const materials::Instance>> *raw_owners = nullptr,
        const render::Matrix *display = nullptr);
}

template<> struct glz::meta<qcodex::preview::CaptureMaterialReport> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return key != "only_material" && !value;
        }
        return false;
    }
};
