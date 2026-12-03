#pragma once

#include <qcodex/asset/geometry_coverage.hpp>
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/source.hpp>
#include <span>
#include <stop_token>

namespace qcodex::asset_readers::model {
    /** @brief 已按所属格式解出的 LOD 材质槽区间；不解释原生偏移或引用。 */
    struct LodDeclaration {
        std::uint32_t surface_start = 0;
        std::uint32_t surface_count = 0;
    };

    /** @brief 核验 LOD 区间并构造公共 LOD 值；不可用原因仍由格式读取者填写。
     * @param[in] declarations 原生 LOD 顺序，不重新编号材质槽。
     * @param[in] material_count 全模型声明的原始材质槽数量。
     * @param[in] contiguous 格式是否要求全部 LOD 按顺序完整覆盖材质槽。
     * @param[out] output 仅成功时替换；不解引用格式来源。
     */
    bool read_lods(std::span<const LodDeclaration> declarations,
        std::uint32_t material_count,
        bool contiguous,
        std::vector<asset::ModelLod> &output,
        diagnostics::Failure &failure);

    /** @brief 核验并装入一个原始 surface，保持局部 surface 索引与全局材质槽。
     * @param[in,out] candidate 同步构造中的选定 LOD，不是已发布模型。
     * @param[in] mesh 已按格式解码的网格；成功后转移给 candidate。
     * @param[in] source_surface 选定 LOD 内的原始 surface 索引，部分覆盖时允许稀疏。
     * @param[in,out] coverage 非空时记录成功单元，root 须指向其完整来源引用。
     * @note 可隔离的读取失败仍由格式调用者按原有 coverage 合同记录。
     */
    bool append_surface(asset::ModelGeometry &candidate,
        asset::MeshData mesh,
        std::uint32_t source_surface,
        diagnostics::Failure &failure,
        asset::GeometryCoverage *coverage = nullptr,
        const asset::AssetRef *root = nullptr);

    /// @brief 将一个原生表面及其读取结果加入独立网格预览，维持原表面序号和资产引用。
    void append_surface_preview(asset::SourceGeometryPreview &preview,
        std::uint32_t surface,
        asset::MeshData mesh,
        std::optional<asset::DataDiagnostic> issue = {});

    /** @brief 结清同步读取的结构核验与取消检查，成功后才发布候选结果。
     * @param[in] complete 是否按完整模型合同核验；部分覆盖保留调用者的已核验单元。
     * @param[out] output 仅成功时替换。
     * @note 不修改原始骨骼标识、材质槽或格式载荷，也不执行来源 lease 核验。
     */
    bool publish(asset::ModelGeometry candidate,
        bool complete,
        asset::ModelGeometry &output,
        diagnostics::Failure &failure,
        std::stop_token stop);
}
