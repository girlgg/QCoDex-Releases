#pragma once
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
    bool prepare_capture_geometry(const preview::Snapshot &,
        const pipeline::Pipeline &,
        const CaptureSettings &,
        const catalog::Service *,
        CaptureMaterialReport &material_report,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        std::vector<std::shared_ptr<const materials::Instance>> *raw_owners = nullptr);
}

template<> struct glz::meta<qcodex::preview::CaptureMaterialReport> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return key != "only_material" && !value;
        }
        return false;
    }
};
