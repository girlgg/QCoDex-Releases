#pragma once
#include <array>
#include <cstdint>

namespace qcodex::asset_readers::iw_fastfile {
    enum class InstructionType : std::uint32_t {
        noop = 0,
        add = 1,
        run = 2,
        copy = 3
    };
    struct Instruction {
        InstructionType type = InstructionType::noop;
        std::uint32_t size = 0;
        std::uint32_t mode = 0;
    };

    // RFC 3284 section 5.6: https://www.rfc-editor.org/rfc/rfc3284.html#section-5.6
    // A zero size reads the length from the instruction stream. COPY modes use
    // SELF, HERE, four NEAR and three SAME caches. The surrounding IW stream has
    // its own window restrictions and checksums; only this opcode table is standard.
    inline constexpr auto default_vcdiff_code_table = [] {
        using enum InstructionType;
        std::array<std::array<Instruction, 2>, 256> table{};
        std::size_t opcode = 0;
        table[opcode++][0] = {run};
        for (std::uint32_t size = 0; size <= 17; ++size) {
            table[opcode++][0] = {add, size};
        }
        for (std::uint32_t mode = 0; mode < 9; ++mode) {
            table[opcode++][0] = {copy, 0, mode};
            for (std::uint32_t size = 4; size <= 18; ++size) {
                table[opcode++][0] = {copy, size, mode};
            }
        }
        for (std::uint32_t mode = 0; mode < 9; ++mode) {
            for (std::uint32_t add_size = 1; add_size <= 4; ++add_size) {
                for (std::uint32_t copy_size = 4; copy_size <= (mode < 6 ? 6u : 4u); ++copy_size) {
                    table[opcode++] = {{{add, add_size}, {copy, copy_size, mode}}};
                }
            }
        }
        for (std::uint32_t mode = 0; mode < 9; ++mode) {
            table[opcode++] = {{{copy, 4, mode}, {add, 1}}};
        }
        return table;
    }();
} // namespace qcodex::asset_readers::iw_fastfile
