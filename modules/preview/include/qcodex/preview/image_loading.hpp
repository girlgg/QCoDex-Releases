#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/render/spatial.hpp>
#include <qcodex/render/camera.hpp>
#include <functional>
#include <set>

namespace qcodex::pipeline {
    struct SceneGeometry;
}
namespace qcodex::preview {
    struct Snapshot;
    /// @brief 此地图文档需要按视图从原始安装读取模型。
    bool streams_map_geometry(const Snapshot &);
    /// @brief 流式地图的首开范围只用于取景。按有限反向深度投影保留尚未驻留的远处放置。
    render::CameraClipping map_clipping(const Snapshot *, render::CameraClipping);
    /// @brief 地图首次上传的基础档与当前相机需求。基础档不随升降档改变。
    struct MapMipView {
        std::shared_ptr<const asset::AppearanceData> base;
        render::VisibilityView camera;
        std::uint32_t height = 0;
        bool download = false;
        /// @brief 仅随一次重试传入的原批基础块，不挂入持久文档。
        std::shared_ptr<const asset::SourceGeometryPreview::MapState> transfer;
        bool operator==(const MapMipView &) const = default;
    };
    /// @brief 画面需求已确定的图像档位；允许下载只用于已有自动高清设置下的升档。
    struct MaterialMipTarget {
        std::uint32_t index = 0, mip = 0;
        bool download_finer = false;
    };
    /// @brief 复用视口来源空间裁剪，按可见实例、UV 与字节预算选择地图纹理目标档。
    std::vector<std::uint32_t> map_material_mip_levels(const pipeline::SceneGeometry &,
        const asset::AppearanceData &base,
        const render::VisibilityView &,
        std::uint32_t pixel_height,
        std::stop_token,
        bool highest_visible = false);
    /** @brief 一个声明图像的原始读取结果；index 保持原始材质槽身份。 */
    struct MaterialImageResult {
        std::uint32_t index = 0;
        std::optional<asset::SourceMaterialImage> value;
        std::optional<asset::DataDiagnostic> error;
        std::uint32_t target_mip = 0;
        bool exact_mip = true;
        bool usable() const;
    };
    /** @brief 图像补载报告，保留原始来源、独立结果和取消信息；不授予文档发布权限。 */
    struct MaterialImagePatch {
        std::shared_ptr<const asset::SourceReceipt> source;
        std::shared_ptr<const asset::AppearanceData> appearance;
        std::vector<MaterialImageResult> images;
        bool cancelled = false;
        std::optional<asset::DataDiagnostic> failure;
    };
    /** @brief 按声明的诊断和 mip 选择本轮候选；不读取来源，不推测贴图语义。 */
    std::vector<std::uint32_t> material_image_candidates(
        const asset::AppearanceData &, const std::set<std::uint32_t> &, std::size_t window);
    /// @brief 单次原始图像读取及所有共用该图像的视口槽。index 属于原部件。
    struct UpgradeImage {
        std::uint32_t index;
        std::vector<std::uint32_t> slots;
    };
    /// @brief 同一原始部件的有界读取窗口。视口确认发布后才提交下一窗。
    struct UpgradeBatch {
        asset::AssetRef owner;
        std::shared_ptr<const asset::SourceReceipt> source;
        std::shared_ptr<const asset::AppearanceData> appearance;
        std::vector<UpgradeImage> images;
    };
    struct RenderInput;
    /// @brief 按已绑定的图像及其真实来源生成去重计划，保留部件局部索引。
    std::vector<UpgradeBatch> material_upgrades(const RenderInput &);

    /** @brief 一轮原始 mip 0 补载；读取窗口属于业务，网络连接限制由 HTTP 负责。 */
    struct MaterialImageRequest {
        source::SourceContext installation;
        asset::AssetRef owner;
        std::shared_ptr<const asset::SourceReceipt> source;
        std::shared_ptr<const asset::AppearanceData> appearance;

        std::size_t window = 4;
        std::set<std::uint32_t> skip;
        /// @note 在读取 worker 上调用；观察者必须自行保证寿命及线程安全。
        std::function<void(std::size_t, const asset::StreamProgress &)> stream;
        /// @brief 在协调线程报告已结清的候选数和总候选数，包括读取失败与取消；不表示成功图像数。
        std::function<void(std::size_t, std::size_t)> progress;
        /// @brief 有目标时读取本窗口的明确图像和 mip；空值沿用手动补齐 mip 0。
        std::vector<MaterialMipTarget> targets;
    };
}
