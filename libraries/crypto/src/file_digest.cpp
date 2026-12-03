#include <qcodex/crypto/file_digest.hpp>
#include <qcodex/io/file.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <array>

namespace qcodex::crypto {
    bool sha256_file(const io::ReadOnlyFile &file,
        std::string &output,
        diagnostics::Failure &failure,
        std::stop_token cancel,
        const HashProgress &progress) {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!file.verify(failure)) {
            return false;
        }
        Sha256 hash;
        if (!Sha256::open(hash, failure)) {
            return false;
        }
        std::array<std::byte, 65536> buffer{};
        const auto size = file.opened_observation().size;
        if (progress) {
            progress(0, size);
        }
        if (!io::read_blocks(file,
                0,
                size,
                buffer,
                [&](std::uint64_t offset, std::span<const std::byte> block, diagnostics::Failure &block_failure) {
            if (!hash.append(block, block_failure, cancel)) {
                return false;
            }
            if (progress) {
                progress(offset + block.size(), size);
            }
            return true;
        },
                failure,
                cancel)) {
            return false;
        }
        return file.verify(failure) && hash.finish(output, failure, cancel);
    }
} // namespace qcodex::crypto
