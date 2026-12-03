#pragma once
#include <qcodex/cache/contracts.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include "records.hpp"
#include "dependencies.hpp"
#include "../native/cdn.hpp"
namespace qcodex::asset_readers::ff24::catalog_detail {
    bool scene_model(std::shared_ptr<const LoadedSource>,
        std::size_t,
        std::uint32_t,
        Dependencies &,
        std::shared_ptr<native::Streams> &,
        const source::SourceContext &,
        const compression::Oodle &,
        asset::ModelGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        bool retain_packed_positions = false,
        bool retain_packed_frames = false);
    bool model_available(const asset::AssetRef &);
    /** @brief 为人物参考预览编码独立的源局部、无实例标量及显式工作台时间请求。
     * @param[in] material_time 工作台 shader-time，单位秒；须为有限 f32，不代表原游戏当前时钟。
     * @note v5 另行请求已核第二顶点流缺席默认，v4 只冻结时间；旧请求不获得新能力。
     * 不生成运行期 row、screen buffer 或流发布字节。
     */
    bool source_local_material_request(float material_time, asset::ProviderPayload &, diagnostics::Failure &);
    /** @brief 武器调用方显式冻结 v6 初始 flags 参考策略，不改变旧 v1..5 请求能力。
     * @param[in] material_time 有限工作台秒值，不表示原生当前时间。
     * @note 仅请求已证的独立 Source9 +4 flags；不创建 160B row 或当前绘制索引。
     */
    bool weapon_source_local_material_request(float material_time, asset::ProviderPayload &, diagnostics::Failure &);
    /** @brief 独立读取模型的原生 typed 声明引用，不要求几何、材质或骨程序准备成功。
     * @note 本地拥有记录按原始位置匹配目录成员；占位引用保留全部 real 候选，不选择来源。
     * 成功结果持有来源租约，取消或来源改变时不发布局部图。
     */
    bool model_references(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const asset::AssetRef &,
        asset::SourceReceipt &,
        diagnostics::Failure &,
        std::stop_token,
        const catalog::IReferences *);
    /** @brief 独立读取并核验模型骨架及原生变形限制，不读取顶点、图像或预览快照。
     * @note 成功结果持有完整来源与依赖租约；仅支持参考姿态时保留具体限制。
     */
    bool skeleton(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const asset::AssetRef &,
        asset::SourceSkeleton &,
        diagnostics::Failure &,
        std::stop_token,
        const catalog::IReferences *);
    /** @brief 为同一冻结物理来源复用声明、依赖与程序读取；不读取模型几何或骨骼。 */
    bool open_model_materials(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const asset::AssetRef &,
        std::unique_ptr<asset::IModelMaterialsReader> &,
        diagnostics::Failure &,
        std::stop_token,
        const catalog::IReferences *,
        const native::CdnStore &);
    bool model(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &,
        const asset::AssetRef &,
        const asset::ModelReadOptions &,
        asset::SourceModel &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const catalog::IReferences *,
        const native::CdnStore &);
} // namespace qcodex::asset_readers::ff24::catalog_detail
