#pragma once
#include <qcodex/asset/asset_ref.hpp>
#include <qcodex/asset/diagnostic.hpp>
#include <algorithm>

namespace qcodex::asset {
    /**
     * @brief 几何覆盖的具体资产、LOD / surface / 实例位置及可用性诊断。
     * @note 紧凑 GPU 投影仍保留原始条目与子对象 ID；缺少能力表示内容不可用，不冒充已支持的不透明类型。
     */
    struct GeometryUnit {
        AssetRef asset;
        std::string object, capability;
        std::optional<std::uint32_t> lod, surface, material_slot, instance;
        std::optional<std::uint32_t> mesh;
        std::optional<DataDiagnostic> diagnostic;
    };
    /**
     * @brief 逐单元记录实际几何覆盖，不把部分成功声明为全量支持。
     */
    struct GeometryCoverage {
        std::vector<GeometryUnit> units;
        bool complete() const {
            return std::ranges::none_of(units, [](const auto &unit) {
                return unit.diagnostic.has_value();
            });
        }
    };
}
