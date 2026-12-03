#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/material.hpp>
#include <qcodex/asset/model.hpp>
#include "material_configuration.hpp"
#include <qcodex/material/instance.hpp>
#include <map>
#include <span>
namespace qcodex::asset_readers::ff24::native {
    struct MaterialSnapshot;
    struct MaterialBindingIssue {
        std::string detail, gate, rule_id;
    };
    struct MaterialBoundTexture {
        std::uint32_t image = 0;
        std::string view;
    };
    struct MaterialBoundParameter {
        std::string type;
        std::variant<std::vector<double>, std::vector<std::uint32_t>, std::vector<std::int32_t>> values;
    };
    struct MaterialBoundState {
        std::string blend;
        bool two_sided = false;
        std::optional<std::string> depth;
        std::optional<double> alpha_cutoff;
    };
    struct MaterialBoundMatch {
        std::string adapter, profile, rule_id, status = "approximate";
        std::vector<std::string> evidence, notes;
    };
    /// @brief 实例准备成功的 inspection，不含图像驻留、顶点或 shader 编译结果。
    struct MaterialBindingReady {
        std::string state = "ready", algorithm, label;
        std::map<std::string, MaterialBoundTexture, std::less<>> textures;
        std::map<std::string, MaterialBoundParameter, std::less<>> params;
        MaterialBoundState render_state;
        MaterialBoundMatch matched;
        std::string source_preparation = "ready";
    };
    struct MaterialBindingNotAdmitted {
        std::string state;
        MaterialAdmission diagnostic;
    };
    struct MaterialBindingUnavailable {
        std::string state = "unavailable", code;
        MaterialBindingIssue diagnostic;
    };
    /// @brief 准入未满足、实例准备失败和准备完成分别保留实际 inspection 形态。
    using MaterialBindingInspection =
        std::variant<MaterialBindingReady, MaterialBindingNotAdmitted, MaterialBindingUnavailable>;
    struct MaterialInstanceBinding {
        asset::MaterialResolution resolution;
        MaterialBindingInspection inspection;
    };
    struct ModelMaterialSource {
        const asset::ModelGeometry &model;
        std::span<const asset::ModelMaterialBinding> slots;
        std::uint32_t material;
    };
    /** @brief 当前读取请求解析的 FF24 固定数值图像；不修改原始材质图像声明。
     * @note 索引借用本次 AppearanceData，来源身份和 lease 由正常 Dependencies 观察链保留。
     */
    struct MaterialNativeLightInputs {
        /// @brief 本次外观内 source33 的二维数值 LUT 索引。
        std::optional<std::uint32_t> energy_lut;
        /// @brief source33 解析或布局核验诊断，仅约束需要该输入的程序。
        std::optional<asset::DataDiagnostic> diagnostic;
        /// @brief 本次外观内 source80 的完整有符号三维散射图像索引。
        std::optional<std::uint32_t> eye_irradiance;
        /// @brief source80 的独立来源诊断，不代替原始材质图像槽的诊断。
        std::optional<asset::DataDiagnostic> eye_diagnostic;
        /// @brief 本次外观内 source34 原生薄膜 LUT；完整来源观察由正常依赖链保留。
        std::optional<std::uint32_t> film_lut;
        /// @brief source34 独立来源 / 采样资格诊断，不约束仅需要 source33/80 的程序。
        std::optional<asset::DataDiagnostic> film_diagnostic;
        /// @brief 自身 D2D 前置读取的原 Source37 图像；仅准备，不代造原生 noise phase。
        std::optional<std::uint32_t> source37_noise;
        std::optional<asset::DataDiagnostic> source37_diagnostic;
    };
    /** @brief 从已准入原生字段和本请求输入生成实例或精确不可用诊断。
     * @param[in] model 借用真实模型，仅此上下文能资格化次级流或参考通道缺席。
     * @param[in] native_light 借用当前外观的固定数值图像索引与来源诊断，独立于原始材质槽。
     * @retval true 已产生完整绑定报告；仍须检查来源准备、图像与执行状态。
     */
    bool material_instance(const MaterialSnapshot &,
        const asset::MaterialData &,
        std::span<const asset::MaterialImage>,
        const source::FormatIdentity &,
        MaterialInstanceBinding &operation_output,
        diagnostics::Failure &operation_failure,
        const ModelMaterialSource *model = nullptr,
        const MaterialNativeLightInputs *native_light = nullptr);
} // namespace qcodex::asset_readers::ff24::native
