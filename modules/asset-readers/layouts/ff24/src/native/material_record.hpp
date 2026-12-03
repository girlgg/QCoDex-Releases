#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include "serialization/content.hpp"
#include <qcodex/io/path.hpp>
namespace qcodex::asset_readers::ff24::native {
    inline bool material_array(const serialization::Memory &memory,
        std::size_t slot,
        std::size_t size,
        Bytes &operation_output,
        diagnostics::Failure &operation_failure,
        bool optional = false) {
        if (!size) {
            operation_output = Bytes{};
            return true;
        }
        std::optional<std::size_t> at;
        if (!memory.resolve(slot, size, at, operation_failure)) {
            return false;
        }
        if (!at) {
            if (optional) {
                operation_output = Bytes{};
                return true;
            }
            operation_failure = diagnostics::Failure{"missing_dependency",
                qcodex::localization::message("message.material-record.declared_iw_ff24_material_array_is_absent")};
            return false;
        }
        qcodex::asset_readers::ff24::native::ByteSpan bytes;
        if (!memory.bytes(*at, size, bytes, operation_failure)) {
            return false;
        }
        operation_output = Bytes(bytes.begin(), bytes.end());
        return true;
    }
    inline bool material_name(const serialization::Memory &memory,
        std::size_t slot,
        std::optional<std::string> &operation_output,
        diagnostics::Failure &operation_failure) {
        std::optional<std::size_t> at;
        if (!memory.resolve(slot, 1, at, operation_failure)) {
            return false;
        }
        if (!at) {
            operation_output = std::optional<std::string>{};
            return true;
        }
        std::string value;
        bool terminated;
        if (!memory.text(*at, std::size_t(1 << 20) + 1, value, terminated, operation_failure)) {
            return false;
        }
        if (!terminated) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.material-record.iw_ff24_shader_name_is_not_terminated_within_original_1mib_range")};
            return false;
        }
        if (!io::valid_utf8(value)) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.material-record.iw_ff24_shader_name_is_not_utf_8")};
            return false;
        }
        operation_output = std::optional{value};
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native
