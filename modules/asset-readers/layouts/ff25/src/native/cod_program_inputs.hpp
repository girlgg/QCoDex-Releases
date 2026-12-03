#pragma once
#include "material_packet.hpp"

namespace qcodex::asset_readers::ff25::native {
    /** @brief 当前原生程序分支不满足的具体字段；不是未选候选的运行故障。 */
    struct CodInputMismatch {
        std::string gate;
        localization::Text detail;
        std::optional<MaterialInputError> input;
    };
    /** @brief 对当前程序实际读取的原生字段执行直接检查，失败调用不发布输出。 */
    using CodInputQualifier = bool (*)(const material_evidence::MaterialSnapshot &,
        const MaterialPacket &,
        std::span<const std::uint32_t>,
        std::optional<CodInputMismatch> &,
        MaterialError &);
    /** @brief 原生程序的一个着色阶段，哈希属于已核验的同一来源程序。 */
    struct CodShaderSource {
        const char *stage;
        bool prepass = false;
        std::vector<std::string_view> hashes;
    };
    /** @brief 精确程序身份与该程序读取的原生记录检查。 */
    struct CodNativeProgram {
        std::string_view id;
        CodInputQualifier qualify;
        std::vector<CodShaderSource> sources;
    };
    /** @brief 细化自身 CE8A World 来源的已识别阻断，不声明算法或可执行程序。
     * @param[in] technique 唯一已重建的原生技术；其它来源或原字不匹配时不产生诊断。
     * @param[out] output 成功核对完整来源后才发布实际非零 MFP 帧缺口；失败不发布部分结果。
     * @note 仅在无执行候选且没有更早失败的末端调用，不替代来源、租约或依赖错误。
     */
    bool inspect_map_ce8a_blocked_source(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        std::optional<std::uint32_t> technique,
        std::optional<CodInputMismatch> &output,
        MaterialError &failure);
    /** @brief 核验原程序已确认的普通模型帧输入缺口。
     * @param[in] technique 实际选择的原生颜色通道。
     * @param[out] output 仅在来源、通道绑定和实际原生分支均核验后发布输入诊断。
     */
    bool inspect_model_blocked_source(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        std::optional<std::uint32_t> technique,
        std::optional<CodInputMismatch> &output,
        MaterialError &failure);
    /** @brief 查找提供方已经实现的原生程序；未知身份返回 nullptr。 */
    const CodNativeProgram *cod_native_program(std::string_view id);
    /// @brief 已核验原色程序按顶点角度及三角形翻转符号恢复附加层法线基底。
    bool cod_uses_world_angular_basis(std::string_view id);
    /// @brief 原 World 双层色程与不透明深度程序是否共用逐顶点地表位移。
    bool cod_uses_world_displacement(std::string_view id);
    /// @brief 模型程序是否按后层序号读取原 UV、法线角度及独立翻转符号。
    bool cod_uses_model_ordinal_angles(std::string_view id);
    /** @brief 取得编译入提供方的具体原生分支检查；不存在的身份返回 nullptr。 */
    CodInputQualifier cod_input_qualifier(std::string_view program);
}
