#include <qcodex/asset_readers/iw_fastfile/index_memory.hpp>
#include <array>
namespace qcodex::asset_readers::iw_fastfile {
    namespace {
        bool word(const io::ReadOnlyFile &file,
            std::uint64_t at,
            std::size_t size,
            std::uint64_t &value,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::array<std::byte, 8> bytes{};
            if (!file.read_into(at, std::span(bytes).first(size), failure, stop)) {
                return false;
            }
            value = 0;
            for (std::size_t n = 0; n < size; ++n) {
                value |= std::uint64_t(bytes[n]) << (8 * n);
            }
            return true;
        }
        bool extent(const io::ReadOnlyFile &file,
            std::uint64_t header,
            std::uint64_t tail,
            std::uint64_t &value,
            diagnostics::Failure &failure) {
            const auto size = file.opened_observation().size;
            if (tail > size || size - tail < header) {
                failure = {"invalid_fastfile", "Directory budget header extent exceeds its physical input"};
                return false;
            }
            value = size - tail - header;
            return true;
        }
    }
    bool index_memory(const io::ReadOnlyFile &file,
        const io::ReadOnlyFile *patch,
        std::uint64_t &bytes,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::uint64_t version, body, tail;
        if (!word(file, 8, 4, version, failure, stop) || !word(file, 56, 8, body, failure, stop) ||
            !word(file, 20, 4, tail, failure, stop)) {
            return false;
        }
        constexpr auto limit = UINT64_MAX / 32;
        if ((version != 24 && version != 25) || body > limit) {
            failure = {"unsupported_fastfile", "Cannot budget this native FastFile header"};
            return false;
        }
        std::uint64_t base_metadata;
        if (!extent(file, 224, tail, base_metadata, failure)) {
            return false;
        }
        // FF24 的原始数组只登记逻辑范围：按控制页/注册头工作集、页表、块描述和块窗估算。
        // 注册头副本和来源映射的成本高于稳定页本身，不能只按已物化页折算工作集。
        const auto ff24_workspace = [](std::uint64_t size) {
            return size / 2 + size / 512 + (size / 65536 + 1) * 64;
        };
        std::uint64_t budget = (std::uint64_t{16} << 20) + (version == 24 ? ff24_workspace(body) : base_metadata * 6);
        if (patch) {
            std::uint64_t target, delta;
            if (!word(*patch, 280 + 56, 8, target, failure, stop) || !word(*patch, 48, 8, delta, failure, stop) ||
                target > limit || delta > limit) {
                if (failure.code.empty()) {
                    failure = {"resource_limit", "FastFile patch budget exceeds the format range"};
                }
                return false;
            }
            if (version == 24) {
                // 目标正文和 delta 是真实连续缓冲；基底仅保留块索引/窗口，不按完整 BODY 物化计费。
                budget = (std::uint64_t{16} << 20) + ff24_workspace(target) + target + delta +
                    (body / 65536 + delta / 65536 + 2) * 64;
            } else {
                std::uint64_t patch_tail, metadata;
                if (!word(*patch, 40, 8, patch_tail, failure, stop) ||
                    !extent(*patch, 504, patch_tail, metadata, failure)) {
                    return false;
                }
                budget += metadata * 6;
                std::uint64_t count;
                if (!word(*patch, 508, 4, count, failure, stop)) {
                    return false;
                }
                std::uint64_t at = 512;
                for (std::uint64_t n = 0; n < count; ++n) {
                    std::uint64_t tag, length;
                    if (at > 504 + metadata || 8 > 504 + metadata - at || !word(*patch, at, 4, tag, failure, stop) ||
                        !word(*patch, at + 4, 4, length, failure, stop) || length > 504 + metadata - at - 8) {
                        if (failure.code.empty()) {
                            failure = {"invalid_fastfile", "Patch metadata budget table is truncated"};
                        }
                        return false;
                    }
                    if (tag == 0x7337dacf && length >= 8) {
                        std::uint64_t target_metadata;
                        if (!word(*patch, at + 8, 8, target_metadata, failure, stop)) {
                            return false;
                        }
                        if (target_metadata > limit) {
                            failure = {"resource_limit", "FastFile target metadata budget exceeds the format range"};
                            return false;
                        }
                        budget += target_metadata * 6;
                    }
                    at += 8 + length;
                }
            }
        }
        if (!file.verify(failure) || (patch && !patch->verify(failure))) {
            return false;
        }
        bytes = budget;
        return true;
    }
}
