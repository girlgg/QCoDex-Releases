#include <qcodex/asset_readers/ff25/previews.hpp>
#include "formats/ff25.hpp"
#include "catalog/record.hpp"
#include "native/fastfile/zone/tables.hpp"
#include <algorithm>
#include <format>

namespace qcodex::asset_readers::ff25 {
    std::vector<preview::Binding> preview_bindings() {
        const auto identity = formats::format_descriptor().identity;
        std::vector<preview::Binding> result;
        std::vector<std::uint32_t> assigned;
        const auto add = [&](const char *kind, const std::vector<std::uint32_t> &native_types) {
            std::vector<std::string> types;
            for (const auto type : native_types) {
                types.push_back(std::format("native:25:{:08x}", type));
            }
            const auto id = std::string("builtin.preview.") + kind;

            result.push_back({identity,
                std::string("ff25.preview.") + kind,
                kind,
                std::move(types),
                {{std::string("qcodex.preview.input.") + kind, 1}},
                id,
                {id}});
            if (std::string_view(kind) != "data" && std::ranges::all_of(native_types, [](std::uint32_t type) {
                return catalog_detail::data_record_type(type) || catalog_detail::bounded_record_data_type(type) ||
                    type == 0x02dbd7a1 || type == 0xf2af5147;
            })) {
                result.back().contracts.push_back({"qcodex.preview.input.data", 1});
                result.back().previewers.push_back("builtin.preview.data");
            }
            assigned.insert(assigned.end(), native_types.begin(), native_types.end());
        };
        add("particle", {0xb10e2d1eu});
        result.back().contracts.push_back({"qcodex.preview.input.data", 1});
        result.back().previewers.push_back("builtin.preview.data");
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        add("scene", {0x02dbd7a1u, 0xf2af5147u});
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        add("model", {0xddc67364u});
        add("material", {0xd2e4d060u});
        add("image", {0xb35135fau});
        add("animation", {0x622d3ebeu});
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        add("audio", {0x91df41b0u});
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        add("shape", {0x0aa295d1u});
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        add("surface_set", {0xc69eb639u});
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        struct Entry {
            std::uint32_t hash, kind;
            std::string_view name, domain;
            std::uint32_t size;
            bool preview;
        };
        constexpr Entry entries[] = {
#include "catalog/record_types.inc"
        };
        std::vector<std::uint32_t> records, data_types;
        for (const auto &e : entries) {
            if (std::ranges::find(assigned, e.hash) != assigned.end()) {
                continue;
            }
            if (catalog_detail::data_record_type(e.hash) || catalog_detail::bounded_record_data_type(e.hash) ||
                catalog_detail::observed_record_type(e.hash) || e.kind == 42) {
                data_types.push_back(e.hash);
            } else if (e.preview) {
                records.push_back(e.hash);
            }
        }
        if (!records.empty()) {
            add("record", records);
        }
        add("data", data_types);
        result.back().contracts.push_back({"qcodex.preview.input.record", 1});
        result.back().previewers.push_back("builtin.preview.record");
        return result;
    }
}
