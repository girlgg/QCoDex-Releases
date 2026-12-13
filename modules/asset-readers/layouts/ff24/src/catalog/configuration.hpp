#pragma once
#include "records.hpp"
#include "../native/animation_references.hpp"

namespace qcodex::asset_readers::ff24::catalog_detail {
    /** @brief 原生 ScriptValue 的已读标签及载荷槽；借用所属 Memory，不拥有私有指针。 */
    struct ScriptValue {
        std::uint8_t tag = 0;
        std::size_t payload = 0;
        std::size_t tag_slot = 0;
    };
    /** @brief 按原生二分查找读取 32 字节 ScriptObject 的属性；缺属性成功返回空。 */
    bool script_property(const native::serialization::Memory &,
        std::size_t object,
        std::uint64_t property,
        std::optional<ScriptValue> &,
        diagnostics::Failure &);
    /** @brief 按原生 tag5 字符串表示解引用；其它标签或空指针成功返回空。 */
    bool script_text(const native::serialization::Memory &,
        const ScriptValue &,
        std::optional<std::string> &,
        diagnostics::Failure &);
    /** @brief tag8 数组的第一组 16 字节值，保持原始行次序；其它标签成功返回空列表。 */
    bool script_array(
        const native::serialization::Memory &, const ScriptValue &, std::vector<ScriptValue> &, diagnostics::Failure &);
    /** @brief 原生带 seed 的规范化 FNV-1a；保留 seed 的最高位，不用显示名称作来源选择。 */
    std::uint64_t script_reference_key(std::string_view text, std::uint64_t seed);
    /** @brief 3159d60 的 tag15 原键或 tag5 带 seed 文本引用；不选择运行时 profile。 */
    bool script_reference(const native::serialization::Memory &,
        const ScriptValue &,
        std::uint64_t seed,
        std::optional<std::uint64_t> &,
        diagnostics::Failure &);
    /** @brief 2721730 / 501c880 的模型名、#x4 原键与逗号引用；未观测的全局 fallback 明确失败。 */
    bool script_model_key(std::string_view, std::uint64_t &, diagnostics::Failure &);
    /** @brief 配置字段中的原始脚本字符串槽；文本属于同一 FF 的原序表，不充当资产引用。 */
    struct ConfigurationScriptString {
        std::string field;
        std::uint32_t index = 0;
        std::optional<std::string> text;
        std::size_t slot = 0;
        bool table_index_valid = false;
        /// @brief 仅已证消费者填写；原脚本字段键及原发射位置不转成模型或动作角色。
        std::optional<std::uint64_t> consumer_property;
        std::optional<std::uint32_t> consumer_ordinal;
        std::string consumer_condition;
    };
    /** @brief 读取已证配置布局的 ScriptString 槽和所属来源原序文本，不推定模型或动作角色。
     * @param[out] output 仅成功时替换；拥有文本，不借用 Memory 的生命周期。
     */
    bool configuration_scriptstrings(const native::serialization::Memory &,
        std::size_t header,
        std::uint32_t kind,
        std::vector<ConfigurationScriptString> &output,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 投影已经读取的原生配置声明，供正常引用查询和来源结构检查复用；不执行装备选择。 */
    bool configuration_fields(const native::serialization::Memory &,
        std::size_t header,
        std::uint32_t kind,
        std::vector<native::AnimationReference> &,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 本格式原生配置及动画包是否具有声明引用投影；不等同于完整选择或曲线解码。 */
    bool configuration_references_available(const asset::AssetRef &);
    /** @brief 仅 Character66 具有已证 88B 正文及完整脚本字段消费者，不为其它配置宣称记录读取。 */
    bool configuration_record_available(const asset::AssetRef &);
    /** @brief 独立重读 Character66 的有界正文和 6aa83c0 实际脚本字段；不等同完整原生资产导出。 */
    bool configuration_record(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const asset::AssetRef &,
        asset::SourceRecord &,
        diagnostics::Failure &,
        std::stop_token,
        const catalog::IReferences *,
        bool include_body);
    /** @brief 从已持有来源读取 Character66 原始字节、脚本字段及条件声明，不求值运行分支。 */
    bool character_script_record(
        const LoadedSource &, const asset::AssetRef &, asset::SourceRecord &, diagnostics::Failure &, std::stop_token);
    /** @brief 读取一项冻结配置的原生声明引用，保留原字段、完整键及同键多来源候选。
     * @note 只发现当前根的直接引用；请求深度由目录服务组织，不隐式读取全部候选的内容。
     */
    bool configuration_references(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const asset::AssetRef &,
        asset::SourceReceipt &,
        diagnostics::Failure &,
        std::stop_token,
        const catalog::IReferences *);
}
