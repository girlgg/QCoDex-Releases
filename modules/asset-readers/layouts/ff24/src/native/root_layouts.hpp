#pragma once
#include <qcodex/source/context.hpp>
#include "types.hpp"
#include "serialization/structured_layouts.hpp"

namespace qcodex::asset_readers::iw_fastfile {
    struct PhysicsEventLayouts;
    struct PhysicsDebugLayouts;
    struct PhysicsAssetLayouts;
    struct PhysicsFxLayouts;
}

namespace qcodex::asset_readers::ff24::native {
    struct TextLayouts;
    struct SoundTableLayouts;
    struct ImageLayout;
    struct MaterialLayout;
    struct ShaderLayouts;
}

namespace qcodex::asset_readers::ff24::native::physics_library {
    struct Layout;
}

namespace qcodex::asset_readers::ff24::native::serialization::rawfile {
    struct Layout;
}

namespace qcodex::asset_readers::ff24::native::serialization::string_table {
    struct Layout;
}

namespace qcodex::asset_readers::ff24::native::serialization {
    struct ScriptLayouts;
}

namespace qcodex::asset_readers::ff24::native::model_record {
    struct Layouts;
}

namespace qcodex::asset_readers::ff24::native::xanim_layout {
    struct Layout;
}

namespace qcodex::asset_readers::ff24::native::sndasset {
    struct Layout;
}

namespace qcodex::asset_readers::ff24 {
    /// @brief 该格式当前绑定的固定资产根头；读取状态由各请求独立持有。
    struct RootLayouts final : source::FormatLayout {
        std::array<native::Type, native::asset_types.size()> roots{};
        native::serialization::StructuredLayouts structured;
        std::shared_ptr<const native::serialization::ScriptLayouts> script;
        std::shared_ptr<const native::serialization::rawfile::Layout> rawfile;
        std::shared_ptr<const native::serialization::string_table::Layout> string_table;
        std::shared_ptr<const native::model_record::Layouts> model;
        std::shared_ptr<const native::xanim_layout::Layout> animation;
        std::shared_ptr<const native::TextLayouts> text;
        std::shared_ptr<const native::sndasset::Layout> sound;
        std::shared_ptr<const native::SoundTableLayouts> sound_tables;
        std::shared_ptr<const iw_fastfile::PhysicsEventLayouts> physics_events;
        std::shared_ptr<const iw_fastfile::PhysicsDebugLayouts> physics_debug;
        std::shared_ptr<const iw_fastfile::PhysicsAssetLayouts> physics_asset;
        std::shared_ptr<const native::physics_library::Layout> physics_library;
        std::shared_ptr<const iw_fastfile::PhysicsFxLayouts> physics_fx;
        std::shared_ptr<const native::ImageLayout> image;
        std::shared_ptr<const native::MaterialLayout> material;
        std::shared_ptr<const native::ShaderLayouts> shaders;
        diagnostics::Failure failure;
    };
}
