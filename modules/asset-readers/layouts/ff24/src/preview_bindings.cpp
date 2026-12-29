#include <qcodex/asset_readers/ff24/previews.hpp>
#include "formats/ff24.hpp"
#include "catalog/records.hpp"
#include "catalog/types.hpp"
#include <algorithm>
#include <format>

namespace qcodex::asset_readers::ff24 {
    std::vector<preview::Binding> preview_bindings() {
        const auto identity = formats::format_descriptor().identity;
        std::vector<preview::Binding> result;
        std::vector<std::uint32_t> assigned;
        const auto add = [&](const char *kind, const std::vector<std::uint32_t> &native_types) {
            std::vector<std::string> types;
            for (const auto type : native_types) {
                types.push_back(std::format("native:24:{:08x}", type));
            }
            const auto id = std::string("builtin.preview.") + kind;
            result.push_back({identity,
                std::string("ff24.preview.") + kind,
                kind,
                std::move(types),
                {{std::string("qcodex.preview.input.") + kind, 1}},
                id,
                {id}});
            if (std::string_view(kind) != "data" && std::ranges::all_of(native_types, [](std::uint32_t type) {
                return catalog_detail::data_record_type(type);
            })) {
                result.back().contracts.push_back({"qcodex.preview.input.data", 1});
                result.back().previewers.push_back("builtin.preview.data");
            }
            assigned.insert(assigned.end(), native_types.begin(), native_types.end());
        };
        add("data", {0x0000003eu});
        result.back().id = "ff24.preview.particle";
        result.back().name = "particle";
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        add("scene", {0x00000032u});
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        add("model", {0x00000009u});
        add("material", {0x0000000bu});
        add("image", {0x00000015u});
        add("animation", {0x00000007u});
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        add("audio", {0x000000c1u});
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        add("record", {0x00000042u});
        result.back().contracts.push_back({"qcodex.preview.input.data", 1});
        result.back().previewers.push_back("builtin.preview.data");
        std::vector<std::uint32_t> data_types;
        for (std::uint32_t kind = 0; kind < catalog_detail::types.size(); ++kind) {
            if (std::ranges::find(assigned, kind) == assigned.end() && catalog_detail::primary_data_record_type(kind)) {
                data_types.push_back(kind);
            }
        }
        add("data", data_types);
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        add("shape", {0x00000005u});
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        add("surface_set", {0x00000008u});
        return result;
    }
}
