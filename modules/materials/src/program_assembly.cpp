#include "program_declarations.hpp"
#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/serialization/json.hpp>
#include <algorithm>
#include <set>

namespace qcodex::materials::declarations {
    namespace {
        bool invalid(diagnostics::Failure &failure, std::string message) {
            failure = {"material_config_invalid", "Material assembly: " + message};
            return false;
        }

        bool text_field(const Declaration &object, const char *field) {
            return object.is_object() && object.contains(field) && object.at(field).is_string() &&
                !object.at(field).get_string().empty();
        }

        /// @brief 引用仅在当前不可变资源包内解析，不访问文件系统。
        bool feature(const std::map<std::string, std::string_view, std::less<>> &files,
            const std::string &ref,
            Declaration &output,
            diagnostics::Failure &failure) {
            const auto split = ref.find('#');
            auto path = ref.substr(0, split);
            const auto entry = files.find(path);
            if (split == std::string::npos || !path.starts_with("features/") || !path.ends_with(".json") ||
                path.contains("..") || entry == files.end()) {
                return invalid(failure, "invalid feature reference " + ref);
            }
            Declaration document;
            if (const auto error = glz::read<serialization::JsonReadOptions{}>(document, entry->second); error) {
                return invalid(failure, path + ": " + glz::format_error(error, entry->second));
            }
            const auto name = ref.substr(split + 1);
            if (!document.is_object() || !document.contains("features") || !document.at("features").is_object() ||
                !document.at("features").contains(name) || !document.at("features").at(name).is_object()) {
                return invalid(failure, "missing feature " + ref);
            }
            output = document.at("features").at(name);
            return true;
        }

        /// @brief 展开一层的本机字段名和层内引用；保留参数、图像与库各自的声明顺序。
        bool append_fields(Declaration &manifest,
            const Declaration &part,
            const std::string &prefix,
            bool primary,
            Declaration::array_t &members,
            diagnostics::Failure &failure) {
            for (const auto &[kind, fields] : part.get_object()) {
                if ((kind != "texture" && kind != "param") || !fields.is_array()) {
                    return invalid(failure, "unsupported contribution " + kind);
                }
                if (!manifest.contains(kind)) {
                    manifest[kind] = Declaration::array_t{};
                }
                if (!manifest.at(kind).is_array()) {
                    return invalid(failure, "expected array " + kind);
                }
                auto &dest = manifest[kind].get_array();
                for (auto field : fields.get_array()) {
                    if (!text_field(field, "name")) {
                        return invalid(failure, "missing field name");
                    }
                    const auto name = prefix + field.at("name").get_string();
                    field["name"] = name;
                    if (!primary) {
                        field.get_object().erase("base_color");
                    }
                    if (field.contains("sampler_share_with")) {
                        if (!text_field(field, "sampler_share_with")) {
                            return invalid(failure, "invalid sampler owner " + name);
                        }
                        field["sampler_share_with"] = prefix + field.at("sampler_share_with").get_string();
                    }
                    if (field.contains("inspection")) {
                        auto &inspection = field["inspection"];
                        if (!text_field(inspection, "coefficients")) {
                            return invalid(failure, "invalid inspection " + name);
                        }
                        inspection["coefficients"] = prefix + inspection.at("coefficients").get_string();
                    }
                    members.emplace_back(name);
                    dest.push_back(std::move(field));
                }
            }
            return true;
        }
    }

    bool load_assembly(const std::map<std::string, std::string_view, std::less<>> &files,
        Declaration &manifest,
        diagnostics::Failure &failure) {
        const auto &spec = manifest.at("assembly");
        if (manifest.contains("program_variants") || !spec.is_object() || !spec.contains("features") ||
            !spec.at("features").is_array() || spec.at("features").get_array().empty()) {
            return invalid(failure, "expected a nonempty feature list without enumerated variants");
        }
        std::uint32_t capacity = 1;
        if (!optional(spec, "layer_capacity", 1u, capacity, failure)) {
            return false;
        }
        if (capacity == 0 || capacity > 256 || spec.size() != (spec.contains("layer_capacity") ? 2u : 1u)) {
            return invalid(failure, "invalid assembly options");
        }
        struct Contribution {
            std::string selector, prefix;
            Declaration fields;
        };
        std::vector<Contribution> contributions;
        for (const auto &item : spec.at("features").get_array()) {
            if (!text_field(item, "ref") || item.size() != (1u + item.contains("selector") + item.contains("prefix"))) {
                return invalid(failure, "invalid feature entry");
            }
            auto &part = contributions.emplace_back();
            if (!feature(files, item.at("ref").get_string(), part.fields, failure)) {
                return false;
            }
            // 同一功能可以在多个独立选择的输入组内复用，层内引用一起重命名。
            if (item.contains("prefix")) {
                if (capacity != 1 || !text_field(item, "prefix")) {
                    return invalid(failure, "invalid feature prefix");
                }
                part.prefix = item.at("prefix").get_string();
            }
            if (item.contains("selector")) {
                if (!text_field(item, "selector")) {
                    return invalid(failure, "invalid selector");
                }
                part.selector = item.at("selector").get_string();
                if (!manifest.contains("param") || !manifest.at("param").is_array() ||
                    std::ranges::none_of(manifest.at("param").get_array(), [&](const auto &param) {
                    return text_field(param, "name") && param.at("name").get_string() == part.selector &&
                        text_field(param, "type") && param.at("type").get_string() == "u32";
                })) {
                    return invalid(failure, "missing scalar selector " + part.selector);
                }
            }
        }
        // 字段由选择项独占。库可以被不同功能共同引用，按当前有效功能取并集。
        Declaration selection = Declaration::object_t{};
        selection["features"] = Declaration::array_t{};
        for (auto &part : contributions) {
            Declaration item = Declaration::object_t{};
            item["selector"] = part.selector;
            item["members"] = Declaration::array_t{};
            if (part.fields.contains("libs")) {
                if (!part.fields.at("libs").is_array()) {
                    return invalid(failure, "expected library list");
                }
                item["libs"] = part.fields.at("libs");
                part.fields.get_object().erase("libs");
            }
            selection["features"].get_array().push_back(std::move(item));
        }
        for (std::uint32_t layer = 0; layer < capacity; ++layer) {
            const auto prefix = capacity == 1 ? std::string{} : "l" + std::to_string(layer) + "_";
            for (std::size_t i = 0; i < contributions.size(); ++i) {
                auto &members = selection["features"].get_array()[i]["members"].get_array();
                if (!append_fields(manifest,
                        contributions[i].fields,
                        prefix + contributions[i].prefix,
                        layer == 0 && contributions[i].prefix.empty(),
                        members,
                        failure)) {
                    return false;
                }
            }
        }
        // 归属在装载时检查一次。可选功能不能被始终启用的字段或另一开关引用。
        std::map<std::string, std::string> owners;
        for (const auto &item : selection.at("features").get_array()) {
            for (const auto &member : item.at("members").get_array()) {
                if (!owners.emplace(member.get_string(), item.at("selector").get_string()).second) {
                    return invalid(failure, "duplicate feature member " + member.get_string());
                }
            }
        }
        std::map<std::string, std::string> kinds;
        for (const auto *kind : {"param", "texture"}) {
            if (!manifest.contains(kind)) {
                continue;
            }
            if (!manifest.at(kind).is_array()) {
                return invalid(failure, "expected array " + std::string(kind));
            }
            for (const auto &field : manifest.at(kind).get_array()) {
                if (!text_field(field, "name") || !kinds.emplace(field.at("name").get_string(), kind).second) {
                    return invalid(failure, "invalid or duplicate field name");
                }
            }
        }
        if (manifest.contains("texture")) {
            for (const auto &field : manifest.at("texture").get_array()) {
                const auto &name = field.at("name").get_string();
                const auto compatible = [&](const Declaration &object, const char *key, const char *kind) {
                    if (!text_field(object, key)) {
                        return false;
                    }
                    const auto &target = object.at(key).get_string();
                    return kinds.contains(target) && kinds.at(target) == kind &&
                        (!owners.contains(target) || owners.at(target).empty() || owners.at(target) == owners[name]);
                };
                if ((field.contains("sampler_share_with") && !compatible(field, "sampler_share_with", "texture")) ||
                    (field.contains("inspection") && !compatible(field.at("inspection"), "coefficients", "param"))) {
                    return invalid(failure, "unavailable sampler or inspection input for " + name);
                }
            }
        }
        manifest["assembly"] = std::move(selection);
        return true;
    }

    bool specialize(Declaration &manifest, std::string_view variant, diagnostics::Failure &failure) {
        const bool complete = variant.empty();
        if (!complete && !variant.starts_with("v1")) {
            return invalid(failure, "invalid variant " + std::string(variant));
        }
        if (!complete) {
            variant.remove_prefix(2);
        }
        std::set<std::string> removed, enabled;
        std::map<std::string, bool> active;
        for (const auto &item : manifest.at("assembly").at("features").get_array()) {
            const auto &name = item.at("selector").get_string();
            if (!name.empty()) {
                if (complete) {
                    return invalid(failure, "missing assembly selector " + name);
                }
                auto [at, first] = active.try_emplace(name);
                if (first) {
                    if (!variant.starts_with("_0") && !variant.starts_with("_1")) {
                        return invalid(failure, "invalid value for " + name);
                    }
                    at->second = variant[1] == '1';
                    variant.remove_prefix(2);
                }
                auto &members = at->second ? enabled : removed;
                for (const auto &member : item.at("members").get_array()) {
                    members.insert(member.get_string());
                }
                if (!at->second) {
                    continue;
                }
            }
            if (item.contains("libs")) {
                if (!manifest.contains("libs")) {
                    manifest["libs"] = Declaration::array_t{};
                }
                if (!manifest.at("libs").is_array()) {
                    return invalid(failure, "expected program library list");
                }
                auto &libs = manifest["libs"].get_array();
                for (const auto &lib : item.at("libs").get_array()) {
                    if (!lib.is_string()) {
                        return invalid(failure, "invalid library");
                    }
                    if (std::ranges::none_of(libs, [&](const auto &other) {
                        return other.is_string() && other.get_string() == lib.get_string();
                    })) {
                        libs.push_back(lib);
                    }
                }
            }
        }
        if (!variant.empty() || (!complete && active.empty())) {
            return invalid(failure, "unexpected selector suffix");
        }
        for (const auto *kind : {"param", "texture"}) {
            if (manifest.contains(kind)) {
                std::erase_if(manifest[kind].get_array(), [&](const auto &field) {
                    return removed.contains(field.at("name").get_string());
                });
            }
        }
        // 明确启用的图像必须实际绑定。
        if (!enabled.empty() && manifest.contains("texture")) {
            for (auto &texture : manifest["texture"].get_array()) {
                if (enabled.contains(texture.at("name").get_string())) {
                    texture["required"] = true;
                }
            }
        }
        manifest.get_object().erase("assembly");
        return true;
    }
}
