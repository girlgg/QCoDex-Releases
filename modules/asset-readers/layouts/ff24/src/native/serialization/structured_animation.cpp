#include "structured_animation.hpp"
#include "source_state.hpp"
#include "../xanim_layout.hpp"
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
            const auto &layout = source.animation_layout();
            std::uint64_t frames;
            if (!source.value(animation + layout.root.at("numframes"), 2, frames, failure)) {
                return false;
            }
            return source.take(at, (count + 1) * layout.frame_width(frames), failure);
        }

        /** @brief 根运动通道先读前缀，再按最后帧索引选择常量或动态描述、帧号与样本。 */
        bool delta_track(SourceState &source,
            std::uint64_t slot,
            std::uint64_t animation,
            std::size_t channel,
            diagnostics::Failure &failure) {
            const auto &layouts = source.animation_layout();
            const auto &prefix = layouts.delta_prefix;
            return source.read_fields(
                slot, 1, prefix.size, 7, true, [&](std::uint64_t track, diagnostics::Failure &failure) {
                std::uint64_t count;
                if (!source.value(track + prefix.at("last_key_index"), 2, count, failure)) {
                    return false;
                }
                const bool animated = count != layouts.constant_last_key_index;
                const auto &body = layouts.track_body(channel, animated);
                const auto start = track + prefix.size;
                if (!source.take(start, body.size, failure)) {
                    return false;
                }
                if (!animated) {
                    return true;
                }
                if (!frame_indices(source, start + body.size, count, animation, failure)) {
                    return false;
                }
                std::uint64_t compact = 0;
                if (channel == 0 && !source.value(track + prefix.at("compact_samples"), 1, compact, failure)) {
                    return false;
                }
                const auto components = channel == 0 ? 3u : channel == 1 ? 2u : 4u;
                const auto width = compact ? 1u : 2u;
                return array(
                    source, start + body.at("samples"), count + 1, components * width, width - 1, true, failure);
            }, failure);
        }

        /** @brief 03b1fb20：24B指针记录只检查presence，三个通道各自消费不同的私有布局。 */
        bool delta_tracks(
            SourceState &source, std::uint64_t slot, std::uint64_t animation, diagnostics::Failure &failure) {
            const auto &layout = source.animation_layout().delta;
            return source.read_fields(
                slot, 1, layout.size, 7, true, [&](std::uint64_t tracks, diagnostics::Failure &failure) {
                for (const auto step : layout.read_order) {
                    const auto child = tracks + layout.at(xanim_layout::delta_children[step]);
                    if (!delta_track(source, child, animation, step, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        /** @brief 03b1fa40：48B presence记录；最后的字节数组长度为根帧数加1乘本记录u16。 */
        bool primary_tracks(
            SourceState &source, std::uint64_t slot, std::uint64_t animation, diagnostics::Failure &failure) {
            const auto &layouts = source.animation_layout();
            const auto &layout = layouts.primary;
            return source.read_fields(
                slot, 1, layout.size, 7, true, [&](std::uint64_t tracks, diagnostics::Failure &failure) {
                std::uint64_t first, second, channels, frames;
                if (!source.value(tracks + layout.count_at("words"), 2, first, failure) ||
                    !source.value(tracks + layout.count_at("values"), 2, second, failure)) {
                    return false;
                }
                for (const auto step : layout.read_order) {
                    const auto child = tracks + layout.at(xanim_layout::primary_children[step]);
                    if (step < 2) {
                        if (!array(source, child, step == 0 ? first : second, 4, 3, true, failure)) {
                            return false;
                        }
                    } else if (!source.value(tracks + layout.count_at("samples"), 2, channels, failure) ||
                        !source.value(animation + layouts.root.at("numframes"), 2, frames, failure) ||
                        !product_array(source,
                            child,
                            static_cast<std::uint32_t>(frames) + 1,
                            static_cast<std::uint32_t>(channels),
                            1,
                            0,
                            true,
                            failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        /** @brief 03b202f0：根+16为presence；原始u32数量使用u8/u16帧号对应的宽度。 */
        bool animation_indices(SourceState &source, std::uint64_t animation, diagnostics::Failure &failure) {
            const auto &layout = source.animation_layout();
            std::uint64_t frames, count;
            if (!source.value(animation + layout.root.at("numframes"), 2, frames, failure) ||
                !source.value(animation + layout.root.count_at("frame_indices"), 4, count, failure)) {
                return false;
            }
            const auto width = layout.frame_width(frames);
            return array(source, animation + layout.root.at("frame_indices"), count, width, width - 1, true, failure);
        }

        /** @brief 03b21d70：终端流的存储位选择资源键或原始内联字节。 */
        bool stream_records(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            const auto &layouts = source.animation_layout();
            const auto &root = layouts.root;
            const auto &layout = layouts.stream;
            std::uint64_t channels, flags;
            if (!source.value(header + root.count_at("stream_records"), 1, channels, failure) ||
                !source.value(header + root.at("stream_flags"), 1, flags, failure)) {
                return false;
            }
            return source.read_fields(header + root.at("stream_records"),
                channels,
                layout.size,
                7,
                false,
                [&](std::uint64_t rows, diagnostics::Failure &failure) {
                if (flags & layouts.external_mask) {
                    return true;
                }
                for (std::size_t index = 0; index < channels; ++index) {
                    const auto row = rows + index * layout.size;
                    std::uint64_t bytes;
                    if (!source.value(row + layout.count_at("resident_bytes"), 4, bytes, failure) ||
                        !array(source, row + layout.at("resident_bytes"), bytes, 1, 15, false, failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }
    }

    bool read_animation(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b21930：根固定头和资产/流作用域由SourceState的普通分派建立。
        using xanim_layout::Child;
        const auto &layout = source.animation_layout().root;
        for (const auto step : layout.read_order) {
            const auto name = xanim_layout::children[step];
            const auto slot = header + layout.at(name);
            std::uint64_t count, first, second;
            switch (static_cast<Child>(step)) {
            case Child::bone_identifiers:
            case Child::secondary_identifiers:
            case Child::short_offsets:
            case Child::byte_offsets:
            case Child::channel_bitmap: {
                const auto kind = static_cast<Child>(step);
                const auto width = kind == Child::channel_bitmap                  ? 4
                    : kind == Child::short_offsets || kind == Child::byte_offsets ? 1
                                                                                  : 2;
                if (!source.value(header + layout.count_at(name), width, count, failure) ||
                    !array(source, slot, count, 4, 3, kind == Child::secondary_identifiers, failure)) {
                    return false;
                }
                break;
            }
            case Child::notifications:
                if (!source.value(header + layout.count_at(name), 1, count, failure) ||
                    !source.read_notifications(slot, count, false, failure)) {
                    return false;
                }
                break;
            case Child::delta_tracks:
                if (!delta_tracks(source, slot, header, failure)) {
                    return false;
                }
                break;
            case Child::primary_channels:
                if (!primary_tracks(source, slot, header, failure)) {
                    return false;
                }
                break;
            case Child::channel_mappings:
                if (!source.value(header + layout.at("channel_count"), 2, first, failure) ||
                    !source.value(header + layout.at("mapping_count"), 2, second, failure) ||
                    !product_array(source,
                        slot,
                        static_cast<std::uint32_t>(first),
                        static_cast<std::uint32_t>(second),
                        2,
                        1,
                        false,
                        failure)) {
                    return false;
                }
                break;
            case Child::frame_indices:
                if (!animation_indices(source, header, failure)) {
                    return false;
                }
                break;
            case Child::secondary_values:
                if (!source.value(header + layout.at("numframes"), 2, first, failure) ||
                    !source.value(header + layout.count_at("secondary_identifiers"), 2, second, failure) ||
                    !product_array(source,
                        slot,
                        static_cast<std::uint32_t>(first) + 1,
                        static_cast<std::uint32_t>(second),
                        2,
                        1,
                        true,
                        failure)) {
                    return false;
                }
                break;
            case Child::stream_records:
                if (!stream_records(source, header, failure)) {
                    return false;
                }
                break;
            }
        }
        return true;
    }
}
