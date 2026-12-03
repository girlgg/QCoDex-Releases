#pragma once
#include <qcodex/diagnostics/failure.hpp>
// Desktop parameter-form exchange. Factories validate and persist their own configurations.
#include "preferences.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/export/configuration.hpp>
#include <qcodex/serialization/values.hpp>
#include <glaze/json/generic_fwd.hpp>
namespace qcodex::desktop::parameters::exchange {
    /// @brief 将参数表单的普通值交给预览工厂，不经 JSON 文本转换。
    inline bool encode_preview(
        const ParameterProfile &profile, glz::generic_sorted_u64 &output, diagnostics::Failure &failure) {
        glz::generic_sorted_u64 values = glz::generic_sorted_u64::object_t{};
        for (const auto &[key, value] : profile.values) {
            const bool encoded = std::visit([&](const auto &item) {
                using T = std::decay_t<decltype(item)>;
                if constexpr (std::is_same_v<T, asset::AssetRef>) {
                    return false;
                } else if constexpr (std::is_same_v<T, std::monostate>) {
                    values[key] = nullptr;
                    return true;
                } else {
                    values[key] = item;
                    return true;
                }
            }, value);
            if (!encoded) {
                failure = {"invalid_parameter_profile", "Preview parameters cannot contain asset references"};
                return false;
            }
        }
        output = std::move(values);
        return true;
    }
    inline bool decode_preview(std::uint32_t version,
        const glz::generic_sorted_u64 &values,
        ParameterProfile &output,
        diagnostics::Failure &failure) {
        if (!values.is_object()) {
            failure = {"invalid_parameter_profile", "Parameter values must be an object"};
            return false;
        }
        ParameterProfile profile;
        profile.schema_version = version;
        for (const auto &[key, value] : values.get_object()) {
            if (value.is_null()) {
                profile.values[key] = std::monostate{};
            } else if (value.is_boolean()) {
                profile.values[key] = value.get_boolean();
            } else if (value.is_int64()) {
                profile.values[key] = value.get<std::int64_t>();
            } else if (value.is_uint64() && value.get<std::uint64_t>() <= INT64_MAX) {
                profile.values[key] = value.as<std::int64_t>();
            } else if (value.is_double()) {
                profile.values[key] = value.get<double>();
            } else if (value.is_string()) {
                profile.values[key] = value.get_string();
            } else {
                failure = {"invalid_parameter_profile", "Invalid preview parameter value"};
                return false;
            }
        }
        output = std::move(profile);
        return true;
    }

    inline bool decode_checked(std::uint32_t version,
        const exporting::SettingsValue &values,
        ParameterProfile &output,
        diagnostics::Failure &failure) {
        if (!values.is_object()) {
            failure = {"invalid_parameter_profile", "Parameter values must be an object"};
            return false;
        }
        ParameterProfile profile;
        profile.schema_version = version;
        for (const auto &[key, value] : values.get_object()) {
            ParameterValue item;
            if (value.is_null()) {
                item = std::monostate{};
            } else if (value.is_boolean()) {
                item = value.get<bool>();
            } else if (value.is_int64() || value.is_uint64()) {
                std::int64_t number = 0;
                if (!serialization::read_integer_value(value, number)) {
                    failure = {"invalid_parameter_profile", "Parameter integer exceeds int64"};
                    return false;
                }
                item = number;
            } else if (value.is_double()) {
                item = value.get<double>();
            } else if (value.is_string()) {
                item = value.get_string();
            } else if (value.is_object()) {
                asset::AssetRef reference;
                if (!exporting::parse_reference_value(value, reference, failure)) {
                    return false;
                }
                item = std::move(reference);
            } else {
                failure = {"invalid_parameter_profile", "Unsupported parameter value"};
                return false;
            }
            profile.values.emplace(key, std::move(item));
        }
        output = std::move(profile);
        return true;
    }
    inline bool encode(
        const ParameterProfile &profile, exporting::SettingsValue &output, diagnostics::Failure &failure) {
        exporting::SettingsValue values = exporting::SettingsValue::object_t{};
        for (const auto &[key, value] : profile.values) {
            exporting::SettingsValue item;
            if (!std::visit([&](const auto &v) {
                using T = std::decay_t<decltype(v)>;
                if constexpr (std::is_same_v<T, std::monostate>) {
                    item = nullptr;
                    return true;
                } else if constexpr (std::is_same_v<T, asset::AssetRef>) {
                    return exporting::reference_value(v, item, failure);
                } else {
                    item = v;
                    return true;
                }
            }, value)) {
                return false;
            }
            values[key] = std::move(item);
        }
        output = std::move(values);
        return true;
    }
} // namespace qcodex::desktop::parameters::exchange
