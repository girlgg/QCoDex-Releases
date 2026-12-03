#include "structured_animation.hpp"
#include "source_state.hpp"
#include <bit>

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        bool array(SourceState &source,
            std::uint64_t slot,
            std::size_t count,
            std::size_t element_bytes,
            std::size_t alignment_mask,
            bool presence,
            diagnostics::Failure &failure) {
            std::optional<std::uint64_t> payload;
            return source.read_array(slot, count, element_bytes, alignment_mask, presence, payload, failure);
        }

        /** @brief 原生 i32 乘积先按32位保留，再以有符号长度核验；空槽不解释未消费的计数。 */
        bool product_array(SourceState &source,
            std::uint64_t slot,
            std::uint32_t first,
            std::uint32_t second,
            std::size_t element_bytes,
            std::size_t alignment_mask,
            bool presence,
            diagnostics::Failure &failure) {
            std::uint64_t pointer;
            if (!source.value(slot, 8, pointer, failure)) {
                return false;
            }
            if (!pointer) {
                return true;
            }
            if (!presence && pointer != UINT64_MAX && pointer != UINT64_MAX - 1) {
                return source.alias(slot, false, failure);
            }
            const auto count = std::bit_cast<std::int32_t>(first * second);
            if (count < 0) {
                failure = {"invalid_fastfile", "FF24 animation has a negative serialized array length"};
                return false;
            }
            return array(
                source, slot, static_cast<std::size_t>(count), element_bytes, alignment_mask, presence, failure);
        }

        /** @brief 帧号小于256时为u8，否则为u16；索引紧接私有固定头，没有额外对齐。 */
        bool frame_indices(SourceState &source,
            std::uint64_t at,
            std::size_t count,
            std::uint64_t animation,
            diagnostics::Failure &failure) {
            std::uint64_t frames;
            if (!source.value(animation + 86, 2, frames, failure)) {
                return false;
            }
            return source.take(at, (count + 1) * (frames < 256 ? 1 : 2), failure);
        }

        /** @brief 03b21860/03b20250：8B前缀后按数量选择12B常量或32B动态描述与尾随帧号。 */
        bool translation_track(
            SourceState &source, std::uint64_t slot, std::uint64_t animation, diagnostics::Failure &failure) {
            return source.read_fields(slot, 1, 8, 7, true, [&](std::uint64_t track, diagnostics::Failure &failure) {
                std::uint64_t count;
                if (!source.value(track, 2, count, failure)) {
                    return false;
                }
                if (!count) {
                    return source.take(track + 8, 12, failure);
                }
                if (!source.take(track + 8, 32, failure) ||
                    !frame_indices(source, track + 40, count, animation, failure)) {
                    return false;
                }
                std::uint64_t compact;
                if (!source.value(track + 2, 1, compact, failure)) {
                    return false;
                }
                return array(source, track + 32, count + 1, compact ? 3 : 6, compact ? 0 : 1, true, failure);
            }, failure);
        }

        /** @brief 03b1fbf0/03b1fc70：8B前缀后保留4B或8B常量分支，动态样本按2B对齐。 */
        bool rotation_track(SourceState &source,
            std::uint64_t slot,
            std::uint64_t animation,
            std::size_t sample_bytes,
            diagnostics::Failure &failure) {
            return source.read_fields(slot, 1, 8, 7, true, [&](std::uint64_t track, diagnostics::Failure &failure) {
                std::uint64_t count;
                if (!source.value(track, 2, count, failure)) {
                    return false;
                }
                if (!count) {
                    return source.take(track + 8, sample_bytes, failure);
                }
                return source.take(track + 8, 8, failure) &&
                    frame_indices(source, track + 16, count, animation, failure) &&
                    array(source, track + 8, count + 1, sample_bytes, 1, true, failure);
            }, failure);
        }

        /** @brief 03b1fb20：24B指针记录只检查presence，三个通道各自消费不同的私有布局。 */
        bool delta_tracks(
            SourceState &source, std::uint64_t slot, std::uint64_t animation, diagnostics::Failure &failure) {
            return source.read_fields(slot, 1, 24, 7, true, [&](std::uint64_t tracks, diagnostics::Failure &failure) {
                return translation_track(source, tracks, animation, failure) &&
                    rotation_track(source, tracks + 8, animation, 4, failure) &&
                    rotation_track(source, tracks + 16, animation, 8, failure);
            }, failure);
        }

        /** @brief 03b1fa40：48B presence记录；最后的字节数组长度为根帧数加1乘本记录u16。 */
        bool primary_tracks(
            SourceState &source, std::uint64_t slot, std::uint64_t animation, diagnostics::Failure &failure) {
            return source.read_fields(slot, 1, 48, 7, true, [&](std::uint64_t tracks, diagnostics::Failure &failure) {
                std::uint64_t first, second, channels, frames;
                if (!source.value(tracks + 42, 2, first, failure) || !source.value(tracks + 44, 2, second, failure) ||
                    !array(source, tracks, first, 4, 3, true, failure) ||
                    !array(source, tracks + 8, second, 4, 3, true, failure) ||
                    !source.value(tracks + 46, 2, channels, failure) ||
                    !source.value(animation + 86, 2, frames, failure)) {
                    return false;
                }
                return product_array(source,
                    tracks + 16,
                    static_cast<std::uint32_t>(frames) + 1,
                    static_cast<std::uint32_t>(channels),
                    1,
                    0,
                    true,
                    failure);
            }, failure);
        }

        /** @brief 03b202f0：根+16为presence；原始u32数量使用u8/u16帧号对应的宽度。 */
        bool animation_indices(SourceState &source, std::uint64_t animation, diagnostics::Failure &failure) {
            std::uint64_t frames, count;
            if (!source.value(animation + 86, 2, frames, failure) || !source.value(animation + 64, 4, count, failure)) {
                return false;
            }
            return array(source, animation + 16, count, frames < 256 ? 1 : 2, frames < 256 ? 0 : 1, true, failure);
        }

        /** @brief 03b21d70：根+136内嵌72B记录，flag bit0控制16B行是否拥有原始字节子块。 */
        bool terminal_tracks(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::uint64_t channels, count, flags;
            if (!source.value(header + 36, 1, channels, failure) ||
                !array(source, header + 16, channels, 4, 3, false, failure) ||
                !array(source, header + 24, channels, 4, 3, false, failure) ||
                !source.value(header + 48, 4, count, failure) ||
                !array(source, header + 40, count, 4, 3, false, failure) ||
                !source.value(header + 56, 1, flags, failure)) {
                return false;
            }
            return source.read_fields(
                header + 64, channels, 16, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                if (flags & 1) {
                    return true;
                }
                for (std::size_t index = 0; index < channels; ++index) {
                    const auto row = rows + index * 16;
                    std::uint64_t bytes;
                    if (!source.value(row + 8, 4, bytes, failure) ||
                        !array(source, row, bytes, 1, 15, false, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }
    }

    bool read_animation(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b21930：根固定头和资产/流作用域由SourceState的普通分派建立。
        std::uint64_t bone_count, notify_count, channel_count, curve_count, frames, index_count;
        if (!source.value(header + 112, 2, bone_count, failure) ||
            !array(source, header + 8, bone_count, 4, 3, false, failure) ||
            !source.value(header + 114, 1, notify_count, failure) ||
            !source.read_notifications(header + 24, notify_count, false, failure) ||
            !delta_tracks(source, header + 32, header, failure) ||
            !primary_tracks(source, header + 40, header, failure) ||
            !source.value(header + 88, 2, channel_count, failure) ||
            !source.value(header + 90, 2, curve_count, failure) ||
            !product_array(source,
                header + 48,
                static_cast<std::uint32_t>(channel_count),
                static_cast<std::uint32_t>(curve_count),
                2,
                1,
                false,
                failure) ||
            !animation_indices(source, header, failure) || !source.value(header + 118, 2, index_count, failure) ||
            !array(source, header + 120, index_count, 4, 3, true, failure) ||
            !source.value(header + 86, 2, frames, failure) ||
            !product_array(source,
                header + 128,
                static_cast<std::uint32_t>(frames) + 1,
                static_cast<std::uint32_t>(index_count),
                2,
                1,
                true,
                failure)) {
            return false;
        }
        return terminal_tracks(source, header + 136, failure);
    }
}
