#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <variant>
#include <type_traits>
#include <utility>
#include <vector>

namespace qcodex::material {
    using VertexColors = std::variant<std::array<float, 4>, std::vector<std::array<float, 4>>>;
    /**
     * @brief 提供方准备的原生顶点材质输入，按实际顶点数核对通道长度。
     */
    struct VertexMaterialInputs {
        VertexColors colors = std::array<float, 4>{1, 1, 1, 1};
        /// @note 空 texcoords 采用网格主 UV；额外通道含义由提供方定义，renderer 仅传输有限数值。
        std::vector<std::vector<std::array<float, 2>>> texcoords;
        std::vector<std::vector<std::array<float, 4>>> normal_transforms, material_values;
        /// @brief 提供方已求值的局部位置，数量须等于原网格顶点数；缺席保留原资产位置。
        std::optional<std::vector<std::array<float, 3>>> positions;
        /// @brief 本网格实际只读 shader 源字节；公共层不解释其私有布局，空值不代表默认来源。
        std::vector<std::uint8_t> source_buffer;
        bool validate(std::size_t vertices, diagnostics::Failure &operation_failure) const {
            const auto finite = [](const auto &values) {
                return std::ranges::all_of(values, [](float value) {
                    return std::isfinite(value);
                });
            };
            const bool colour = std::visit([&](const auto &values) {
                using T = std::decay_t<decltype(values)>;
                if constexpr (std::is_same_v<T, std::array<float, 4>>) {
                    return finite(values);
                } else {
                    return values.size() == vertices && std::ranges::all_of(values, finite);
                }
            }, colors);
            const auto channels = [&](const auto &all) {
                return std::ranges::all_of(all, [&](const auto &values) {
                    return values.size() == vertices && std::ranges::all_of(values, finite);
                });
            };
            if ((positions && (positions->size() != vertices || !std::ranges::all_of(*positions, finite))) ||
                (!source_buffer.empty() && source_buffer.size() % 4 != 0) || !colour || texcoords.size() > 4 ||
                normal_transforms.size() > 3 || material_values.size() > 8 || !channels(texcoords) ||
                !channels(normal_transforms) || !channels(material_values)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.geometry.material_vertex_channels_are_invalid")};
                return false;
            }

            return true;
        }
    };
    /// @brief 使用网格原始位置、主 UV 和默认白色的不可变顶点输入。
    inline std::shared_ptr<const VertexMaterialInputs> default_vertex_inputs() {
        static const auto inputs = std::make_shared<const VertexMaterialInputs>();
        return inputs;
    }
    /// @brief 发布已准备的不可变输入；相同的默认输入共用一个拥有者。
    inline std::shared_ptr<const VertexMaterialInputs> retain_vertex_inputs(VertexMaterialInputs inputs) {
        const auto *color = std::get_if<std::array<float, 4>>(&inputs.colors);
        if (color && *color == std::array<float, 4>{1, 1, 1, 1} && inputs.texcoords.empty() &&
            inputs.normal_transforms.empty() && inputs.material_values.empty() && !inputs.positions &&
            inputs.source_buffer.empty()) {
            return default_vertex_inputs();
        }
        return std::make_shared<const VertexMaterialInputs>(std::move(inputs));
    }
    /**
     * @brief 提供方准备的实例材质通道，按 program 声明的通道数核验。
     */
    struct InstanceMaterialInputs {
        std::vector<std::array<float, 4>> values;
        bool validate(std::uint32_t requested, diagnostics::Failure &operation_failure) const {
            if (values.size() != requested || !std::ranges::all_of(values, [](const auto &value) {
                return std::ranges::all_of(value, [](float lane) {
                    return std::isfinite(lane);
                });
            })) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.geometry.material_instance_channels_are_invalid")};
                return false;
            }

            return true;
        }
    };
} // namespace qcodex::material
