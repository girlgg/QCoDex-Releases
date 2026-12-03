#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/cli/commands.hpp>
#include <qcodex/io/path.hpp>

namespace qcodex::cli {
    inline bool has_installation(const CommandLine &input) {
        return input.location.empty() != input.resource_id.empty();
    }
    inline bool assign_installation(CommandLine &input,
        std::string_view key,
        std::string_view value,
        bool &operation_output,
        diagnostics::Failure &operation_failure) {
        if (key == "--encoding" &&
            (input.command == Command::catalog_query || input.command == Command::catalog_text ||
                input.command == Command::asset) &&
            input.text_encoding.empty()) {
            input.text_encoding = value;
            operation_output = true;
            return true;
        }
        if (!input.location.empty() || !input.resource_id.empty()) {
            operation_output = false;
            return true;
        }
        if (key == "--source") {
            std::filesystem::path read_1;
            if (!io::decode_path(value, read_1, operation_failure)) {
                return false;
            }
            input.location = std::move(read_1);
            operation_output = true;
            return true;
        }
        if (key == "--resource") {
            input.resource_id = value;
            operation_output = true;
            return true;
        }
        operation_output = false;
        return true;
    }
} // namespace qcodex::cli
