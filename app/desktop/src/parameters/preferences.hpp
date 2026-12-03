#pragma once
#include <qcodex/asset/asset_ref.hpp>
#include <map>
#include <variant>
namespace qcodex::desktop::parameters {
    // Runtime parameter-form state. Factories own their configuration formats;
    // this state is never persisted by the settings repository.
    using ParameterValue = std::variant<std::monostate, bool, std::int64_t, double, std::string, asset::AssetRef>;
    struct ParameterProfile {
        std::uint32_t schema_version = 1;
        std::map<std::string, ParameterValue, std::less<>> values;
        bool operator==(const ParameterProfile &) const = default;
    };
    struct ProfileOptions {
        std::map<std::string, std::string, std::less<>> choices;
        std::map<std::string, ParameterProfile, std::less<>> configurations;
        bool operator==(const ProfileOptions &) const = default;
    };
    struct PreviewOptions : ProfileOptions {
        bool operator==(const PreviewOptions &) const = default;
    };
    struct ExportOptions : ProfileOptions {
        std::string directory;
        int existing = 0;
        bool stop_on_failure = false, individual_directories = false;
        bool operator==(const ExportOptions &) const = default;
    };
}
