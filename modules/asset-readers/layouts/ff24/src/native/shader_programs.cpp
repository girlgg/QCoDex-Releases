#include <qcodex/asset_readers/iw_fastfile/lighting_signature.hpp>
#include <qcodex/localization/message.hpp>
#include "shader_programs.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
namespace qcodex::asset_readers::ff24::native {
    namespace {
        constexpr std::size_t limit = 64 * 1024 * 1024;
        ShaderRead failure(const std::string &code, localization::Text message) {
            return {std::nullopt, ShaderDiagnostic{code, localization::render(message, "en")}};
        }
        diagnostics::Failure bad() {
            return {"invalid_content",
                localization::message("message.shader-programs.iw_ff24_shader_wrapper_or_dxbc_range_is_invalid")};
        }
        bool digest(ByteSpan bytes,
            std::string &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            std::string read_1;
            if (!crypto::sha256(std::as_bytes(bytes), read_1, operation_failure, cancel)) {
                return false;
            }
            operation_output = std::move(read_1);
            return true;
        }
    } // namespace
    bool shader_dxbc_chunks(ByteSpan dxbc,
        std::vector<std::string> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        bool condition_read_4 = static_cast<bool>(dxbc.size() < 32);
        if (!condition_read_4) {
            bool condition_read_3 = static_cast<bool>(dxbc.size() > limit);
            if (!condition_read_3) {
                bool condition_read_2 = static_cast<bool>(!magic(dxbc, "DXBC"));
                if (!condition_read_2) {
                    std::uint32_t read_1;
                    if (!u32(dxbc, 24, read_1, operation_failure)) {
                        return false;
                    }
                    condition_read_2 = static_cast<bool>(read_1 != dxbc.size());
                }
                condition_read_3 = static_cast<bool>(condition_read_2);
            }
            condition_read_4 = static_cast<bool>(condition_read_3);
        }
        if (condition_read_4) {
            operation_failure = bad();
            return false;
        }

        std::uint32_t count;
        if (!u32(dxbc, 28, count, operation_failure)) {
            return false;
        }
        if (!count || count > 128 || 32 + count * 4 > dxbc.size()) {
            operation_failure = bad();
            return false;
        }
        std::vector<std::string> chunks;
        std::vector<std::pair<std::size_t, std::size_t>> ranges;
        for (std::size_t n = 0; n < count; ++n) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::uint32_t read_5;
            if (!u32(dxbc, 32 + n * 4, read_5, operation_failure)) {
                return false;
            }
            const auto at = std::size_t(read_5);
            if (at < 32 + count * 4 || at > dxbc.size() || dxbc.size() - at < 8) {
                operation_failure = bad();
                return false;
            }
            std::uint32_t read_6;
            if (!u32(dxbc, at + 4, read_6, operation_failure)) {
                return false;
            }
            const auto end = at + 8 + std::size_t(read_6);
            if (end > dxbc.size()) {
                operation_failure = bad();
                return false;
            }
            std::string chunk(reinterpret_cast<const char *>(dxbc.data() + at), 4);
            if (!io::valid_utf8(chunk)) {
                operation_failure = bad();
                return false;
            }
            chunks.push_back(chunk);
            ranges.emplace_back(at, end);
        }
        std::ranges::sort(ranges);
        for (std::size_t n = 1; n < ranges.size(); ++n) {
            if (ranges[n - 1].second > ranges[n].first) {
                operation_failure = bad();
                return false;
            }
        }
        operation_output = std::move(chunks);
        return true;
    }
    bool ShaderPrograms::program(const ShaderLayouts &layout,
        Bytes bytes,
        std::uint32_t size,
        const std::string &source,
        ShaderRead &operation_output,
        diagnostics::Failure &operation_failure) {
        ShaderRead decoded_value;
        diagnostics::Failure decoded_failure;
        const auto &wrapper = layout.wrapper;
        const bool decoded = [&]() -> bool {
            if ((this->cancel).stop_requested()) {
                decoded_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto mask = layout.wrapper_alignment - 1;
            const auto extent = (std::size_t(size) + wrapper.size + mask) & ~mask;
            bool condition_read_4 = static_cast<bool>(size < 32);
            if (!condition_read_4) {
                bool condition_read_3 = static_cast<bool>(extent > limit);
                if (!condition_read_3) {
                    bool condition_read_2 = static_cast<bool>(bytes.size() != extent);
                    if (!condition_read_2) {
                        std::uint64_t read_1;
                        if (!u64(bytes, wrapper.at("bytecode_size"), read_1, decoded_failure)) {
                            return false;
                        }
                        condition_read_2 = static_cast<bool>(read_1 != size);
                    }
                    condition_read_3 = static_cast<bool>(condition_read_2);
                }
                condition_read_4 = static_cast<bool>(condition_read_3);
            }
            if (condition_read_4) {
                decoded_failure = bad();
                return false;
            }

            const auto dxbc = ByteSpan(bytes).subspan(wrapper.size, size);
            std::vector<std::string> chunks;
            if (!shader_dxbc_chunks(dxbc, chunks, decoded_failure, this->cancel)) {
                return false;
            }
            std::string read_5;
            if (!digest(bytes, read_5, decoded_failure, this->cancel)) {
                return false;
            }
            std::string read_6;
            if (!digest(dxbc, read_6, decoded_failure, this->cancel)) {
                return false;
            }
            auto signature = iw_fastfile::lighting_signature(dxbc);
            decoded_value = {ShaderProgram{source,
                                 std::move(read_5),
                                 std::move(read_6),
                                 size,
                                 std::move(chunks),
                                 {std::move(bytes)},
                                 std::move(signature)},
                std::nullopt};
            return true;
        }();
        if (decoded) {
            operation_output = std::move(decoded_value);
            return true;
        }
        const auto &error = decoded_failure;
        if (error.kind == diagnostics::FailureKind::cancelled || error.code == "source_changed") {
            operation_failure = diagnostics::Failure(error);
            return false;
        }
        operation_output = failure(error.code, error.message);
        return true;
    }
    bool ShaderPrograms::external(const ShaderLayouts &layout,
        std::uint64_t key,
        std::uint32_t size,
        ShaderRead &operation_output,
        diagnostics::Failure &operation_failure) {
        if ((this->cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto &wrapper = layout.wrapper;
        const auto identity =
            std::tuple{key, size, wrapper.size, wrapper.at("bytecode_size"), layout.wrapper_alignment};
        if (const auto found = external_records.find(identity); found != external_records.end()) {
            operation_output = found->second;
            return true;
        }
        if (!key && !size) {
            operation_output = failure("no_shader_program_declared",
                qcodex::localization::message("message.shader-programs.shader_record_has_no_program_body"));
            return true;
        }
        if (!key || size < 32 || size > limit - wrapper.size) {
            operation_output = failure("invalid_content",
                qcodex::localization::message(
                    "message.shader-programs.iw_ff24_shader_stream_key_or_declared_size_is_invalid"));
            return true;
        }
        const auto mask = layout.wrapper_alignment - 1;
        const auto extent = (std::size_t(size) + wrapper.size + mask) & ~mask;
        ShaderRead value;
        StreamData input_value;
        diagnostics::Failure input_failure;
        const bool input = fetch(key, extent, input_value, input_failure);
        if (input) {
            ShaderRead decoded;
            if (!program(layout, std::move(input_value.bytes), size, input_value.source, decoded, operation_failure)) {
                return false;
            }
            value = std::move(decoded);
        } else {
            const auto &error = input_failure;
            if (error.kind == diagnostics::FailureKind::cancelled || error.code == "source_changed") {
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            value = failure(error.code, error.message);
        }
        std::size_t retained = 0;
        for (const auto &[id, entry] : external_records) {
            if (entry.program) {
                retained += entry.program->bytes.bytes.size();
            }
        }
        if (retained + extent > limit || external_records.size() >= 512) {
            external_records.clear();
        }
        external_records.emplace(identity, value);
        operation_output = std::move(value);
        return true;
    }
    bool ShaderPrograms::read_source(const ShaderLayouts &layouts,
        ByteSpan header,
        std::optional<ByteSpan> resident,
        ShaderRead &operation_output,
        diagnostics::Failure &operation_failure) {
        if ((this->cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto &layout = layouts.shader;
        if (header.size() != layout.size) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.shader-programs.iw_ff24_shader_descriptor_length_differs")};
            return false;
        }
        std::uint32_t declared;
        if (!u32(header, layouts.shader_coordinates.declared, declared, operation_failure)) {
            return false;
        }
        std::uint32_t flags;
        if (!u32(header, layout.at("bytecode_flags"), flags, operation_failure)) {
            return false;
        }
        if (flags & layouts.resident_mask) {
            std::uint32_t read_1;
            if (!u32(header, layout.count_at("bytecode"), read_1, operation_failure)) {
                return false;
            }
            if (read_1 > limit) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message(
                        "message.shader-programs.iw_ff24_resident_shader_exceeds_original_64mib_limit")};
                return false;
            }

            if (!resident) {
                operation_failure = diagnostics::Failure{"missing_dependency",
                    qcodex::localization::message("message.shader-programs.resident_shader_buffer_is_absent")};
                return false;
            }
            ShaderRead read_2;
            if (!program(layouts,
                    Bytes(resident->begin(), resident->end()),
                    declared,
                    "fastfile",
                    read_2,
                    operation_failure)) {
                return false;
            }
            operation_output = std::move(read_2);
            return true;
        }

        std::uint64_t read_4;
        if (!u64(header, layouts.shader_coordinates.stream_key, read_4, operation_failure)) {
            return false;
        }
        ShaderRead read_5;
        if (!external(layouts, read_4, declared, read_5, operation_failure)) {
            return false;
        }
        operation_output = std::move(read_5);
        return true;
    }
    bool ShaderPrograms::read(const serialization::Memory &memory,
        std::size_t at,
        bool retain,
        ShaderRead &operation_output,
        diagnostics::Failure &operation_failure) {
        if ((this->cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto &layouts = memory.shader_layouts();
        const auto &layout = layouts.shader;
        ByteSpan header;
        if (!memory.bytes(at, layout.size, header, operation_failure)) {
            return false;
        }
        std::optional<ByteSpan> resident;
        std::uint32_t flags;
        if (!u32(header, layout.at("bytecode_flags"), flags, operation_failure)) {
            return false;
        }
        if (flags & layouts.resident_mask) {
            std::uint32_t size;
            if (!u32(header, layout.count_at("bytecode"), size, operation_failure)) {
                return false;
            }
            if (size > limit) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message(
                        "message.shader-programs.iw_ff24_resident_shader_exceeds_original_64mib_limit")};
                return false;
            }
            resident = ByteSpan{};
            if (size) {
                std::optional<std::size_t> payload;
                if (!memory.resolve(at + layout.at("bytecode"), size, payload, operation_failure)) {
                    return false;
                }
                if (!payload) {
                    operation_failure = diagnostics::Failure{"missing_dependency",
                        qcodex::localization::message("message.shader-programs.resident_shader_buffer_is_absent")};
                    return false;
                }
                qcodex::asset_readers::ff24::native::ByteSpan read_1;
                if (!memory.bytes(*payload, size, read_1, operation_failure)) {
                    return false;
                }
                resident = std::move(read_1);
            }
        }

        ShaderRead value;
        if (!read_source(layouts, header, resident, value, operation_failure)) {
            return false;
        }
        if (!retain && value.program) {
            value.program->bytes.bytes.clear();
        }
        operation_output = std::move(value);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native
