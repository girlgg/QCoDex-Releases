#include <qcodex/localization/message.hpp>
#include "internal.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>

namespace qcodex::materials {
    std::string ParameterType::hlsl() const {
        if ((scalar != shader::Scalar::f32 && scalar != shader::Scalar::u32 && scalar != shader::Scalar::i32) ||
            !lanes || lanes > 4 || (array_count && lanes != 4)) {
            diagnostics::fatal(
                localization::render(qcodex::localization::message("message.layout.invalid_parameter_type")));
        }
        const auto name = scalar == shader::Scalar::f32 ? "float" : scalar == shader::Scalar::u32 ? "uint" : "int";
        return std::string(name) + (lanes == 1 ? "" : std::to_string(lanes));
    }
    bool Layout::pack(
        const Values &values, std::vector<std::byte> &operation_output, diagnostics::Failure &operation_failure) const {
        std::vector<std::byte> bytes(size);
        for (const auto &f : fields) {
            const auto found = values.find(f.name);
            if (found == values.end()) {
                operation_failure = diagnostics::Failure{"material_config_invalid",
                    qcodex::localization::message("message.layout.missing_parameter", {f.name})};
                return false;
            }
            if (!std::visit([&](const auto &data) -> bool {
                using T = typename std::decay_t<decltype(data)>::value_type;
                constexpr auto scalar = std::is_same_v<T, float> ? shader::Scalar::f32
                    : std::is_same_v<T, std::uint32_t>           ? shader::Scalar::u32
                                                                 : shader::Scalar::i32;
                if (f.type.scalar != scalar || data.size() != f.type.components()) {
                    operation_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message("message.layout.parameter_type_component_mismatch", {f.name})};
                    return false;
                }
                if (f.offset > bytes.size() || data.size() > (bytes.size() - f.offset) / 4) {
                    operation_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message("message.layout.parameter_exceeds_reflected_buffer", {f.name})};
                    return false;
                }
                for (std::size_t i = 0; i < data.size(); ++i) {
                    if constexpr (std::is_same_v<T, float>) {
                        if (!std::isfinite(data[i])) {
                            operation_failure = diagnostics::Failure{"material_config_invalid",
                                qcodex::localization::message("message.layout.non_finite_parameter", {f.name})};
                            return false;
                        }
                    }
                    const auto word = std::bit_cast<std::uint32_t>(data[i]);
                    for (std::size_t b = 0; b < 4; ++b) {
                        bytes[f.offset + i * 4 + b] = static_cast<std::byte>((word >> (8 * b)) & 255);
                    }
                }
                return true;
            }, found->second)) {
                return false;
            }
        }
        operation_output = std::move(bytes);
        return true;
    }
    std::pair<std::string, std::uint32_t> Source::resolve(std::uint32_t line) const {
        for (const auto &s : segments) {
            if (line >= s.first_line && line - s.first_line < s.line_count) {
                return {s.origin, line - s.first_line + 1};
            }
        }
        return {"<generated>", line};
    }
    const Phase &MaterialProgram::phase(std::string_view name) const {
        const auto i = std::find_if(phases.begin(), phases.end(), [&](const auto &p) {
            return p.name == name;
        });
        if (i == phases.end()) {
            diagnostics::fatal(localization::render(
                qcodex::localization::message("message.layout.unknown_material_phase", {std::string(name)})));
        }
        return *i;
    }
    namespace detail {
        Layout layout(const std::vector<std::pair<std::string, ParameterType>> &fields) {
            Layout out;
            std::uint64_t offset = 0, max_align = 1;
            for (const auto &[name, type] : fields) {
                const std::uint64_t align = type.lanes == 1 ? 4 : type.lanes == 2 ? 8 : 16;
                max_align = (std::max)(max_align, align);
                offset = (offset + align - 1) / align * align;
                if (offset > UINT32_MAX) {
                    diagnostics::fatal(
                        localization::render(qcodex::localization::message("message.layout.material_layout_overflow")));
                }
                out.fields.push_back({name, type, static_cast<std::uint32_t>(offset)});
                offset += type.components() * 4ull;
            }
            offset = (offset + max_align - 1) / max_align * max_align;
            const auto size = (offset + 15) / 16 * 16;
            if (size > UINT32_MAX) {
                diagnostics::fatal(
                    localization::render(qcodex::localization::message("message.layout.material_layout_overflow")));
            }
            out.span = static_cast<std::uint32_t>(offset);
            out.size = static_cast<std::uint32_t>(size);
            return out;
        }
        std::vector<std::pair<std::string, ParameterType>> selected_fields(
            const Declaration &m, const Declaration &names) {
            std::vector<std::pair<std::string, ParameterType>> out;
            std::set<std::string> seen;
            for (const auto &n : names.get_array()) {
                const auto name = n.get_string();
                const auto &params = declaration_array(m, "param");
                const auto p = std::find_if(params.begin(), params.end(), [&](const auto &p) {
                    return p.at("name").get_string() == name;
                });
                if (!seen.insert(name).second || p == params.end()) {
                    diagnostics::fatal(localization::render(
                        qcodex::localization::message("message.layout.invalid_shared_material_parameter", {name})));
                }
                out.emplace_back(name, parameter_type(p->at("type")));
            }
            return out;
        }
    } // namespace detail
} // namespace qcodex::materials
