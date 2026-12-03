#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/material.hpp>
#include <set>
#include <variant>
#include <type_traits>

namespace qcodex::asset {
    /// @note 提供方投影原始字段，消费者仅序列化这些声明类型；原生布局和私有载荷解码仍属于提供方。
    using SourceValue = std::variant<std::vector<std::uint8_t>,
        std::vector<std::uint16_t>,
        std::vector<std::uint32_t>,
        std::vector<std::uint64_t>,
        std::vector<float>,
        std::vector<double>,
        std::vector<Vec2>,
        std::vector<Vec3>,
        std::vector<Vec4>,
        std::string>;
    /**
     * @brief 原始导出属性名与强类型值，保留格式字段名。
     */
    struct SourceProperty {
        std::string name;
        SourceValue value;
        static bool validate_all(
            const std::vector<SourceProperty> &properties, diagnostics::Failure &operation_failure) {
            std::set<std::string> names;
            for (const auto &property : properties) {
                if (property.name.empty() || property.name.size() > UINT16_MAX ||
                    property.name.find('\0') != std::string::npos || !names.insert(property.name).second) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.model-source.source_property_name_is_invalid_or_duplicated")};
                    return false;
                }
                if (!std::visit([&operation_failure](const auto &value) -> bool {
                    using T = std::decay_t<decltype(value)>;
                    if constexpr (std::is_same_v<T, std::string>) {
                        if (value.find('\0') != std::string::npos) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message("message.model-source.source_text_contains_nul")};
                            return false;
                        }
                    } else {
                        if (value.size() > UINT32_MAX) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.model-source.source_property_count_exceeds_its_format")};
                            return false;
                        }
                        using E = typename T::value_type;
                        if constexpr (std::is_floating_point_v<E>) {
                            for (auto v : value) {
                                if (!std::isfinite(v)) {
                                    operation_failure = diagnostics::Failure{"invalid_content",
                                        qcodex::localization::message(
                                            "message.model-source.non_finite_source_property")};
                                    return false;
                                }
                            }
                        } else if constexpr (std::is_same_v<E, Vec2> || std::is_same_v<E, Vec3> ||
                            std::is_same_v<E, Vec4>) {
                            for (const auto &row : value) {
                                for (auto v : row) {
                                    if (!std::isfinite(v)) {
                                        operation_failure = diagnostics::Failure{"invalid_content",
                                            qcodex::localization::message(
                                                "message.model-source.non_finite_source_property")};
                                        return false;
                                    }
                                }
                            }
                        }
                    }
                    return true;
                }, property.value)) {
                    return false;
                }
            }

            return true;
        }
    };
    /**
     * @brief 网格导出所需的原始属性和 UV / color 层。
     */
    struct MeshSourceData {
        std::vector<SourceProperty> properties;
        std::vector<std::vector<Vec2>> uv_layers;
        std::vector<std::vector<std::uint32_t>> color_layers;
    };
    /**
     * @brief 材质原始槽索引、声明图像和可用 cast_slot 映射。
     */
    struct MaterialSourceSlot {
        std::uint32_t index = 0;
        std::optional<std::uint32_t> image;
        std::optional<std::string> cast_slot;
    };
    /**
     * @brief 经提供方声明的材质 semantic 与原始槽映射。
     * @note 提供方保留原始数值绑定身份，导出器只负责给它命名。
     */
    struct MaterialSourceBinding {
        std::uint32_t semantic = 0, slot = 0;
    };
    /**
     * @brief 原始材质字段、槽与已声明绑定，导出不运行预览 shader 规则。
     */
    struct MaterialSourceData {
        std::string name;
        /// @note 提供方产生的标准 JSON 对象文本，不承载原生字节格式。
        std::string fields_json;
        std::vector<MaterialSourceSlot> texture_slots;
        std::vector<MaterialSourceBinding> bindings;
    };
    /**
     * @brief 模型、骨架、骨骼、网格和材质的原始导出补充数据。
     */
    struct ModelSourceData {
        std::vector<SourceProperty> properties, skeleton_properties;
        std::vector<std::vector<SourceProperty>> bone_properties;
        std::vector<MeshSourceData> meshes;
        std::vector<MaterialSourceData> materials;
        bool validate(const ModelGeometry &model,
            const AppearanceData &appearance,
            diagnostics::Failure &operation_failure) const {
            if (meshes.size() != model.meshes.size() || materials.size() != appearance.materials.size() ||
                bone_properties.size() != (model.skeleton ? model.skeleton->bones.size() : 0)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model-source.source_export_references_differ_from_model")};
                return false;
            }
            if (!SourceProperty::validate_all(properties, operation_failure)) {
                return false;
            }

            if (!SourceProperty::validate_all(skeleton_properties, operation_failure)) {
                return false;
            }

            for (const auto &fields : bone_properties) {
                if (!SourceProperty::validate_all(fields, operation_failure)) {
                    return false;
                }
            }
            for (std::size_t n = 0; n < meshes.size(); ++n) {
                const auto &source = meshes[n];
                if (!SourceProperty::validate_all(source.properties, operation_failure)) {
                    return false;
                }

                for (const auto &layer : source.uv_layers) {
                    if (layer.size() != model.meshes[n].positions.size()) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message("message.model-source.source_uv_layer_count_differs")};
                        return false;
                    }
                    for (const auto &uv : layer) {
                        for (auto v : uv) {
                            if (!std::isfinite(v)) {
                                operation_failure = diagnostics::Failure{"invalid_content",
                                    qcodex::localization::message(
                                        "message.model-source.source_uv_layer_is_non_finite")};
                                return false;
                            }
                        }
                    }
                }
                for (const auto &layer : source.color_layers) {
                    if (layer.size() != model.meshes[n].positions.size()) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message("message.model-source.source_color_layer_count_differs")};
                        return false;
                    }
                }
            }
            constexpr std::array<std::string_view, 11> standard = {"albedo",
                "diffuse",
                "normal",
                "specular",
                "gloss",
                "roughness",
                "emissive",
                "emask",
                "ao",
                "cavity",
                "aniso"};
            for (std::size_t n = 0; n < materials.size(); ++n) {
                const auto &source = materials[n];
                const auto &material = appearance.materials[n];
                if (source.name.empty() || source.name.find('\0') != std::string::npos || source.fields_json.empty() ||
                    source.texture_slots.size() != material.texture_slots.size()) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.model-source.source_material_fields_or_references_are_invalid")};
                    return false;
                }
                for (std::size_t i = 0; i < source.texture_slots.size(); ++i) {
                    const auto &a = source.texture_slots[i];
                    const auto &b = material.texture_slots[i];
                    if (a.index != b.index || a.image != b.image ||
                        (a.cast_slot && std::ranges::find(standard, *a.cast_slot) == standard.end())) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.model-source.source_material_slot_differs_from_declared_reference")};
                        return false;
                    }
                }
            }

            return true;
        }
    };
} // namespace qcodex::asset
