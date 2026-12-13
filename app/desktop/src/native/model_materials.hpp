#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/render/spatial.hpp>

namespace qcodex::desktop {
    /// @brief 单个模型预览的材质清单与显示开关。行以模型原始材质键为身份，独显仅覆盖当前显示。
    class ModelMaterials final {
    public:
        /// @brief 实际模型槽与原始 LOD，用于打开该槽绑定的材质来源。
        struct Binding {
            std::uint32_t slot, lod;
        };
        struct Actions {
            bool display_changed = false;
            std::optional<Binding> open;
        };

        /// @brief 材质总表变化时重建行，LOD 或已知名称变化时保留现有选择和开关。
        void publish(const asset::SourceModel &);
        Actions draw(std::string_view language);
        /// @brief 将独显、隐藏和高亮投影到当前已准备模型的原始网格序号。
        std::vector<render::MeshViewState> mesh_states(const asset::ModelGeometry &) const;

    private:
        struct Row {
            std::string key;
            std::string name;
            Binding first;
            std::optional<Binding> current;
            bool hidden = false, highlighted = false;
        };

        bool visible(std::size_t row) const;
        std::vector<std::optional<std::string>> material_keys;
        std::vector<std::optional<std::size_t>> slots;
        std::vector<Row> rows;
        std::optional<std::size_t> selected, solo;
        std::string search;
    };
}
