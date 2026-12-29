#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/names/dictionary.hpp>
#include <qcodex/render/spatial.hpp>

namespace qcodex::preview {
    struct PreparedGeometry;
}
namespace qcodex::desktop {
    /// @brief 从文件标签基线或几何槽生成查询键。原生标签不参加词库替换。
    std::optional<names::IDictionary::LookupKey> material_label_key(
        const asset::SourceReceipt &, std::string_view, std::optional<std::uint32_t> index = {});
    /// @brief 模型与组装共用的材质清单。材质键只在原始部件内合并，独显范围覆盖整个视口。
    class ModelMaterials final {
    public:
        /// @brief 实际模型槽与原始 LOD，用于打开该槽绑定的材质来源。
        struct Binding {
            std::uint32_t slot, lod;
            std::size_t part = 0;
        };
        struct Actions {
            bool display_changed = false;
            std::optional<Binding> open;
        };

        /// @brief 来源部件及其在扁平材质表中的范围。
        struct Group {
            std::string asset_id, name;
            std::size_t part, first, end;
            std::string_view role;
        };
        /// @brief 一条可操作的材质，优先使用当前 LOD 的绑定。
        struct Row {
            std::string key;
            std::string name;
            Binding first;
            std::optional<Binding> current;
            bool hidden = false, highlighted = false;
            std::optional<names::IDictionary::LookupKey> lookup;
        };

        /// @brief 面板键鼠交互和脚本共用的材质行操作。
        enum class Operation {
            select,
            open,
            visibility,
            isolate,
            highlight,
            reset
        };
        /// @brief 根据已发布的几何建立部件、原始槽与最终网格的对应，保留同一材质的显示状态。
        void publish(const preview::PreparedGeometry &);
        /// @brief 按行顺序仅替换词库标签，不改变部件与视口操作。
        void apply_names(const names::Snapshot &);
        Actions draw(std::string_view language);
        Actions apply(Operation, std::size_t index = 0);
        std::vector<render::MeshViewState> mesh_states() const;
        bool visible(std::size_t row) const;
        const auto &parts() const {
            return groups;
        }
        const auto &materials() const {
            return rows;
        }
        bool isolated(std::size_t index) const {
            return solo == index;
        }

    private:
        std::vector<Group> groups;
        std::vector<std::optional<std::size_t>> mesh_rows;
        std::vector<Row> rows;
        std::optional<std::size_t> selected, solo;
        std::string search;
    };
}
