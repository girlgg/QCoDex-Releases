#include <qcodex/export/naming.hpp>
#include <qcodex/asset/display_name.hpp>
#include <qcodex/localization/message.hpp>
#include "transaction.hpp"
#include <algorithm>
#include <cctype>

namespace qcodex::exporting {
    bool output_name(std::string_view pattern,
        std::string_view source,
        std::uint64_t sequence,
        bool batch,
        std::string &operation_output,
        diagnostics::Failure &operation_failure) {
        std::string name = asset::display_name(source);
        // Source filenames can already have an exportable extension.
        const auto strip = [](std::string &name) {
            const auto dot = name.find_last_of('.');
            if (dot != std::string::npos) {
                auto ext = name.substr(dot + 1);
                std::ranges::transform(ext, ext.begin(), [](unsigned char c) {
                    return char(std::tolower(c));
                });
                if (ext == "cast" || ext == "fbx" || ext == "gltf" || ext == "png" || ext == "dds" || ext == "wav" ||
                    ext == "flac" || ext == "json" || ext == "txt" || ext == "bin") {
                    name.resize(dot);
                }
            }
        };
        strip(name);
        std::string result = pattern.empty() ? "{name}" : std::string(pattern);
        if (result.find_first_of("/\\") != std::string::npos) {
            operation_failure = detail::invalid(localization::message("export.naming_path"));
            return false;
        }
        for (std::size_t at = 0; (at = result.find("{name}", at)) != std::string::npos; at += name.size()) {
            result.replace(at, 6, name);
        }
        strip(result);
        const auto last = result.find_last_of('#');
        std::string digits;
        if (last != std::string::npos) {
            auto first = last;
            while (first && result[first - 1] == '#') {
                --first;
            }
            digits = std::to_string(sequence);
            if (last - first + 1 > digits.size()) {
                digits.insert(0, last - first + 1 - digits.size(), '0');
            }
            result.replace(first, last - first + 1, digits);
        } else if (batch) {
            result += "_" + std::to_string(sequence);
        }
        return detail::safe_name(result, operation_output, operation_failure);
    }
    std::string primary_filename(std::string_view stem, std::string_view extension, std::string_view suffix) {
        std::string filename(stem);
        filename.append(suffix);
        filename.push_back('.');
        filename.append(extension);
        return filename;
    }

    std::string model_lod_suffix(std::uint32_t lod, std::size_t lod_count) {
        return lod_count > 1 ? "_lod" + std::to_string(lod) : std::string{};
    }
} // namespace qcodex::exporting
