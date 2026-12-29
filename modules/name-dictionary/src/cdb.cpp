#include "input.hpp"
#include <qcodex/compression/lz4.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <cstring>

namespace qcodex::names::detail {
    bool read_cdb(const io::ReadOnlyFile &file,
        const std::shared_ptr<memory::Budget> &cpu,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const NameRow &publish) {
        const auto size = file.opened_observation().size;
        if (size > 256u * 1024 * 1024) {
            failure = {"name_dictionary_limit", "CDB input exceeds 256 MiB"};
            return false;
        }
        memory::Lease input;
        std::vector<std::byte> data;
        if (!cpu->reserve(size, input, failure) ||
            !file.read_bytes(0, static_cast<std::size_t>(size), data, failure, stop)) {
            return false;
        }
        return read_cdb(data, cpu, failure, stop, publish);
    }

    bool read_cdb(std::span<const std::byte> data,
        const std::shared_ptr<memory::Budget> &cpu,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const NameRow &publish) {
        // Saluki: https://github.com/echo000/porter-lib/blob/main/crates/porter-utils/src/name_database.rs
        constexpr std::size_t header_size = 16;
        if (data.size() < header_size) {
            failure = {"invalid_name_cdb", "Incomplete Saluki CDB header"};
            return false;
        }
        const auto u32 = [&](std::size_t offset) {
            return std::to_integer<std::uint32_t>(data[offset]) |
                (std::to_integer<std::uint32_t>(data[offset + 1]) << 8) |
                (std::to_integer<std::uint32_t>(data[offset + 2]) << 16) |
                (std::to_integer<std::uint32_t>(data[offset + 3]) << 24);
        };
        const auto count = u32(4);
        const auto compressed_size = u32(8);
        const auto decoded_size = u32(12);
        const auto keys_size = std::uint64_t{count} * sizeof(std::uint64_t);
        if (u32(0) != 0x42444e50 || data.size() - header_size != compressed_size ||
            decoded_size < keys_size + count || (count == 0 && decoded_size != 0)) {
            failure = {"invalid_name_cdb", "Invalid Saluki CDB header or payload size"};
            return false;
        }
        constexpr auto size_limit = 256u * 1024 * 1024;
        if (compressed_size > size_limit || decoded_size > size_limit) {
            failure = {"name_dictionary_limit", "CDB compressed or decoded payload exceeds 256 MiB"};
            return false;
        }
        if (!count && !compressed_size) {
            return true;
        }

        memory::Lease workspace;
        if (!cpu->reserve(decoded_size, workspace, failure)) {
            return false;
        }
        std::vector<std::uint8_t> decoded;
        const auto *payload = reinterpret_cast<const std::uint8_t *>(data.data() + header_size);
        if (!compression::decode_lz4({payload, compressed_size}, decoded_size, decoded, failure, stop)) {
            return false;
        }
        if (!count) {
            return true;
        }
        const auto name_end = decoded.size() - static_cast<std::size_t>(keys_size);
        const auto *names = reinterpret_cast<const char *>(decoded.data());
        std::size_t offset = 0;
        for (std::uint32_t i = 0; i < count; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto *terminator = static_cast<const char *>(std::memchr(names + offset, 0, name_end - offset));
            if (!terminator) {
                failure = {"invalid_name_cdb", "Incomplete name in Saluki CDB"};
                return false;
            }
            std::uint64_t key;
            std::memcpy(&key, decoded.data() + name_end + i * sizeof(key), sizeof(key));
            if (!publish(std::string_view(names + offset, terminator), key, failure)) {
                return false;
            }
            offset = static_cast<std::size_t>(terminator - names) + 1;
        }
        if (offset != name_end) {
            failure = {"invalid_name_cdb", "Unexpected bytes between the name and key records"};
            return false;
        }
        return true;
    }
} // namespace qcodex::names::detail
