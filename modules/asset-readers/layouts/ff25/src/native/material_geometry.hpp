#pragma once
#include <qcodex/materials/programs.hpp>
#include "material_packet.hpp"
namespace qcodex::asset_readers::ff25::native {
    /** @brief 校验已实现的提供方几何生产者及其颜色、顶点与实例通道声明。
     * @param[in] schema 程序声明，包含实际顶点／实例通道数量。
     * @param[in] contract 原生输入合同；未知生产者名称仍拒绝。
     * @param[out] operation_failure 失败时的合同诊断，成功时不作为输出。
     * @note 此处只核声明；原始网格、World、曲线配方及放置来源由实际输入生产者另行核验。
     */
    bool validate_material_geometry_plan(
        const materials::Declaration &schema, const materials::Declaration &contract, MaterialError &operation_failure);
}
