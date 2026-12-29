#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "../native/fastfile/package.hpp"

namespace qcodex::asset_readers::ff25::native {
    class MaterialReader;
    struct FeatureRecord;
}

namespace qcodex::asset_readers::ff25::catalog_detail {
    bool record_available(const asset::AssetRef &);
    /// @brief 武器及动画包声明的独立原生引用读取范围。
    bool animation_definition_references(std::uint32_t);
    /// @brief 为可独立核验序列化边界的文本类型声明原始资产视图。
    bool bounded_record_data_type(std::uint32_t);
    /// @brief 同一 FF25 原始资产规则登记驱动能力声明、读取分派与来源准备。
    bool data_record_type(std::uint32_t);
    bool data_record_resolves_references(std::uint32_t);
    /// @brief 将图内已核验的目标位置绑定到唯一完整目录引用，查找失败时不替换输出。
    bool typed_record_ref(const native::fastfile::PackageGraph &,
        native::fastfile::zone::View,
        std::uint32_t kind,
        std::uint32_t type,
        const catalog::IReferences &,
        std::optional<asset::AssetRef> &,
        diagnostics::Failure &);
    /// @brief 将实际图像发生项发布为材质导航依赖。
    bool bind_material_images(native::MaterialReader &,
        const native::fastfile::PackageGraph &,
        const catalog::IReferences *,
        asset::SourceReceipt &,
        diagnostics::Failure &);
    /// @brief 原始投影是否消费此类型已物化的 BODY 和逻辑流位置。
    bool data_record_captures_positions(std::uint32_t);
    /// @brief 此类型可由当前经过核验的 zone 字段和绑定投影原始资产。
    bool observed_record_type(std::uint32_t);
    /// @brief 按已物化的 FF25 声库行及原生 sndasset 引用投影别名表。
    bool project_sound_bank(const native::fastfile::PackageGraph &,
        native::fastfile::zone::View,
        asset::SourceRecord &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 用同一读取单元实际消费的字段投影记录，保留当前来源租约和部分结果。
    bool project_observed_record(const native::fastfile::PackageGraph &,
        native::fastfile::zone::View,
        asset::SourceRecord &,
        diagnostics::Failure &,
        std::stop_token,
        const catalog::IReferences *,
        std::string_view text_encoding);
    /// @brief 按登记读取已经核验的原生记录。
    bool project_record_data(const native::fastfile::PackageGraph &,
        native::fastfile::zone::View,
        std::uint32_t,
        asset::SourceRecord &,
        diagnostics::Failure &,
        std::stop_token,
        const catalog::IReferences *,
        std::string_view text_encoding);
    bool read_record(const source::SourceContext &,
        const asset::AssetRef &,
        const native::fastfile::PackageLoader &,
        asset::SourceRecord &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const catalog::IReferences *,
        bool include_body = false,
        asset::RecordBatch *batch = nullptr);
    bool record_fields(asset::RecordData &, diagnostics::Failure &, const native::FeatureRecord *layout = nullptr);
    bool streaming_record(const native::fastfile::PackageGraph &,
        native::fastfile::zone::View,
        asset::RecordData &,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::asset_readers::ff25::catalog_detail
