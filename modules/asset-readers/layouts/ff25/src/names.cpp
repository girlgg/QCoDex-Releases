#include <qcodex/asset_readers/ff25/names.hpp>
#include <array>
#include <format>
#include "name_exchange_rules.hpp"

namespace qcodex::asset_readers::ff25 {
    namespace {
        names::Key asset(std::string_view value) {
            return name_exchange::asset_hash(value) & 0x7fffffffffffffff;
        }
        names::Key bone(std::string_view value) {
            return name_exchange::bone_hash(value) & 0x7fffffffffffffff;
        }
        names::Key fastfile(std::string_view value) {
            return name_exchange::fastfile_hash(value) & 0x7fffffffffffffff;
        }
    }
    std::vector<names::DictionaryFile> dictionary_files() {
        constexpr std::array groups = {"animpkgs",
            "soundbanks_aliases",
            "soundbanks",
            "xanims",
            "ximages",
            "xmaterials",
            "xsounds",
            "xmodels",
            "fastfiles",
            "bones"};
        std::vector<names::DictionaryFile> result;
        for (std::string_view group : groups) {
            const bool bones = group == "bones";
            result.push_back({"csv/fnv1a_" + std::string(group) + "_v2.csv",
                bones                      ? "std-fnv1a63-v1"
                    : group == "fastfiles" ? "iw-fnv1a63-v1"
                                           : "ff25-ordinary-asset63-v2",
                bones                      ? bone
                    : group == "fastfiles" ? fastfile
                                           : asset,
                bones                      ? "bone"
                    : group == "fastfiles" ? "fastfile"
                                           : "asset"});
            if (group == "xsounds") {
                result.back().variant_suffix = ".english";
                result.back().variant_revision = "fnv-layout25:sndasset.language-variant:v2";
                result.back().variant_keys = name_exchange::audio_variant_keys;
                result.back().retired_variant_type = "native:25:91df41b0";
            }
        }
        return result;
    }
    asset::NormalizedNameKey asset_name_key(std::uint64_t value) {
        const auto key = value & 0x7fffffffffffffff;
        return {"asset",
            std::format("{:016x}", key),
            63,
            value != UINT64_MAX,
            value != UINT64_MAX ? std::optional<names::Key>{key} : std::nullopt};
    }
}
