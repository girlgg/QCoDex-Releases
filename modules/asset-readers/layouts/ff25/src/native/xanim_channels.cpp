#include <format>
#include <qcodex/localization/message.hpp>
#include "xanim_internal.hpp"
#include <algorithm>
#include <set>

namespace qcodex::asset_readers::ff25::native::xanim {
    bool walk(Reader s,
        const AnimationPayloadLayout &layout,
        const Header &h,
        std::size_t streams,
        Diagnostics &d,
        Walk &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto base = s.offset(layout.header.at("channels"));
        // 静态事件流可以没有通道区。只有声明了通道行时才要求该槽存在。
        if (!base && (h.nf || std::any_of(h.counts.begin() + 1, h.counts.end(), [](auto count) {
            return count != 0;
        }))) {
            diag(d,
                "channel_region_absent",
                qcodex::localization::message("message.xanim-channels.channel_region_slot_0x04_missing"));
        }
        std::size_t off = base.value_or(0);
        Walk out;
        for (std::size_t c = 1; c < 9; ++c) {
            for (std::size_t n = 0; n < h.counts[c]; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                Channel e;
                e.cls = c;
                e.ordinal = n;
                if (c >= 5) {
                    if (s.has(off, 2)) {
                        std::uint16_t read_1;
                        if (!s.read<std::uint16_t>(off, read_1, operation_failure)) {
                            return false;
                        }
                        e.bone = read_1;
                    }
                    off += 2;
                }
                if (keyed(c)) {
                    const auto k = s.get<std::uint16_t>(off);
                    off += 2;
                    e.k = k;
                    if (streams <= 1 || k < layout.multistream_key_minimum) {
                        e.ns.push_back(static_cast<std::uint16_t>(k + 1));
                    } else {
                        for (std::size_t i = 0; i < streams; ++i) {
                            e.ns.push_back(s.get<std::uint16_t>(off + i * 2));
                        }
                        off += streams * 2;
                    }
                    const auto sum = std::accumulate(e.ns.begin(), e.ns.end(), 0u);
                    if (sum != std::uint32_t(k) + 1) {
                        diag(d,
                            "channel_accounting",
                            std::format("{}[{}] Σn_s={} != k+1={}", class_names[c], n, sum, std::uint32_t(k) + 1));
                    }
                    if (h.nf > layout.compact_frame_maximum) {
                        if (k < layout.inline_key_limit) {
                            e.frames = off;
                            off += (std::size_t(k) + 1) * 2;
                        } else if (streams == 1) {
                            const auto words = (std::size_t(k) - 1) / layout.directory_page_frames + 2;
                            e.directory = {{off, words}};
                            off += words * 2;
                        }
                    }
                } else if (c == 3) {
                    const auto values = off + layout.rotation_pair.at("values");
                    e.xy = a::AnimI2{s.get<std::int16_t>(values), s.get<std::int16_t>(values + 2)};
                    off += layout.rotation_pair.size;
                } else if (c == 4) {
                    const auto values = off + layout.rotation_quaternion.at("values");
                    e.quaternion = a::AnimI4{s.get<std::int16_t>(values),
                        s.get<std::int16_t>(values + 2),
                        s.get<std::int16_t>(values + 4),
                        s.get<std::int16_t>(values + 6)};
                    off += layout.rotation_quaternion.size;
                }
                out.channels.push_back(std::move(e));
            }
        }
        out.end = (off + layout.channel_alignment - 1) & ~(layout.channel_alignment - 1);
        if (const auto slot = s.offset(layout.header.at("translation_ranges"), true); slot && *slot != out.end) {
            diag(d,
                "channel_region_end",
                qcodex::localization::message("message.xanim-channels.channel_region_aligned_end_slot_0x08",
                    {std::format("{:#x}", out.end), std::format("{:#x}", *slot)}));
        }
        operation_output = std::move(out);
        return true;
    }
    bool frames(Reader s,
        const AnimationPayloadLayout &layout,
        const Header &h,
        const Walk &walk,
        Diagnostics &d,
        Frames &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        auto narrow = s.offset(layout.header.at("narrow_frames"));
        auto u8 = narrow;
        auto wide = s.offset(layout.header.at("wide_frames"), true);
        if (!wide) {
            wide = s.offset(layout.header.at("wide_frames_alternative"), true);
        }
        Frames result;
        for (const auto &e : walk.channels) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::vector<std::vector<std::uint32_t>> lists;
            std::optional<std::size_t> at;
            std::size_t width = 2;
            if (keyed(e.cls)) {
                if (h.nf <= layout.compact_frame_maximum) {
                    at = u8;
                    width = 1;
                    if (!at) {
                        diag(d,
                            "u8_frame_list_region",
                            qcodex::localization::message(
                                "message.xanim-channels.narrow_domain_frame_table_region_slot_0x00_missing"));
                    }
                } else if (*e.k < layout.inline_key_limit) {
                    at = e.frames;
                } else {
                    at = wide;
                    if (!at) {
                        diag(d,
                            "wide_frame_table_region",
                            qcodex::localization::message(
                                "message.xanim-channels.broad_domain_frame_table_region_slot_0x38_0x3c_missing"));
                    }
                }
                if (at) {
                    for (auto count : e.ns) {
                        std::vector<std::uint32_t> list;
                        for (std::size_t n = 0; n < count; ++n) {
                            if (!s.has(*at + n * width, width)) {
                                diag(d,
                                    "payload_truncated",
                                    width == 1 ? qcodex::localization::message(
                                                     "message.xanim-channels.u8_frame_table_out_of_bounds")
                                               : qcodex::localization::message(
                                                     "message.xanim-channels.u16_frame_table_out_of_bounds"));
                            }
                            list.push_back(
                                width == 1 ? s.get<std::uint8_t>(*at + n) : s.get<std::uint16_t>(*at + n * 2));
                        }
                        *at += count * width;
                        lists.push_back(std::move(list));
                    }
                    if (h.nf <= layout.compact_frame_maximum) {
                        u8 = at;
                    } else if (*e.k >= layout.inline_key_limit) {
                        wide = at;
                    }
                }
            }
            result.push_back(std::move(lists));
        }
        if (narrow && u8) {
            const auto end = (*u8 + layout.frame_table_alignment - 1) & ~(layout.frame_table_alignment - 1);
            if (const auto slot = s.offset(layout.header.at("channels")); slot && *slot != end) {
                diag(d,
                    "u8_frame_list_region",
                    qcodex::localization::message("message.xanim-channels.u8_frame_table_aligned_end_slot_0x04",
                        {std::format("{:#x}", end), std::format("{:#x}", *slot)}));
            }
            if (*u8 - *narrow > h.h1c) {
                diag(d,
                    "u8_frame_list_region",
                    qcodex::localization::message("message.xanim-channels.u8_frame_table_bytes_exceed_the_0x1c_count"));
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool pools(Reader s,
        const AnimationPayloadLayout &layout,
        std::span<const Input> inputs,
        const Walk &walk,
        Diagnostics &d,
        Pools &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::vector<std::optional<std::size_t>> rotations(inputs.size()), translations(inputs.size());
        const auto rotation_slots = layout.header.at("rotation_pools");
        const auto translation_slots = layout.header.at("translation_pools");
        for (std::size_t n = 0; n < inputs.size(); ++n) {
            rotations[n] = s.offset(rotation_slots + n * sizeof(std::uint32_t));
            translations[n] = s.offset(translation_slots + n * sizeof(std::uint32_t));
        }
        Pools result;
        for (const auto &e : walk.channels) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!keyed(e.cls)) {
                result.push_back({});
                continue;
            }
            // 0B9AFC40 按三个字节推进 class 5；0B9B6BD0 以 vpmovzxbd 零扩展采样。
            const auto &record_layout = e.cls == 1 ? layout.rotation_pair
                : e.cls == 2                       ? layout.rotation_quaternion
                : e.cls == 5                       ? layout.translation8
                                                   : layout.translation16;
            const auto stride = record_layout.size;
            const auto value_offset = record_layout.at("values");
            std::vector<std::vector<PoolValue>> values(inputs.size());
            bool missing = false;
            for (std::size_t stream = 0; stream < e.ns.size(); ++stream) {
                const auto count = e.ns[stream];
                if (!count) {
                    continue;
                }
                auto &cursor = e.cls == 5 ? translations[stream] : rotations[stream];
                if (!cursor) {
                    diag(d,
                        "pool_absent",
                        qcodex::localization::message("message.xanim-channels.stream_value_pool_slot_missing",
                            {class_names[e.cls], e.ordinal, stream}));
                    missing = true;
                    continue;
                }
                if (!inputs[stream].payload) {
                    diag(d,
                        "pool_absent",
                        qcodex::localization::message(
                            "message.xanim-channels.stream_payload_missing", {class_names[e.cls], e.ordinal, stream}));
                    missing = true;
                    continue;
                }
                Reader payload{*inputs[stream].payload};
                const auto start = *cursor;
                for (std::size_t n = 0; n < count; ++n) {
                    const auto off = start + n * stride;
                    if (!payload.has(off, stride)) {
                        diag(d,
                            "payload_truncated",
                            qcodex::localization::message(
                                "message.xanim-channels.value_pool_out_of_bounds", {std::string(class_names[e.cls])}));
                        break;
                    }
                    const auto values_start = off + value_offset;
                    PoolValue v{};
                    if (e.cls == 5) {
                        for (std::size_t c = 0; c < 3; ++c) {
                            std::uint8_t read_1;
                            if (!payload.read<std::uint8_t>(values_start + c, read_1, operation_failure)) {
                                return false;
                            }
                            v[c] = read_1;
                        }
                    } else if (e.cls == 6) {
                        for (std::size_t c = 0; c < 3; ++c) {
                            std::uint16_t read_2;
                            if (!payload.read<std::uint16_t>(values_start + c * 2, read_2, operation_failure)) {
                                return false;
                            }
                            v[c] = read_2;
                        }
                    } else {
                        for (std::size_t c = 0; c < (e.cls == 1 ? 2 : e.cls == 2 ? 4 : 3); ++c) {
                            std::int16_t read_3;
                            if (!payload.read<std::int16_t>(values_start + c * 2, read_3, operation_failure)) {
                                return false;
                            }
                            v[c] = read_3;
                        }
                    }
                    values[stream].push_back(v);
                }
                cursor = start + std::size_t(count) * stride;
            }
            if (missing) {
                result.push_back({});
            } else {
                result.push_back(std::move(values));
            }
        }
        operation_output = std::move(result);
        return true;
    }
    void check_frames(Reader s,
        const AnimationPayloadLayout &layout,
        const Header &h,
        const Walk &walk,
        const Frames &frames,
        Diagnostics &d) {
        for (std::size_t n = 0; n < walk.channels.size(); ++n) {
            const auto &e = walk.channels[n];
            if (!e.k) {
                continue;
            }
            const auto &lists = frames[n];
            std::vector<std::uint32_t> merged;
            for (const auto &list : lists) {
                if (std::adjacent_find(list.begin(), list.end(), [](auto a, auto b) {
                    return a >= b;
                }) != list.end()) {
                    diag(d,
                        "frame_list_invariant",
                        qcodex::localization::message(
                            "message.xanim-channels.stream_frame_list_is_not_strictly_increasing"));
                }
                merged.insert(merged.end(), list.begin(), list.end());
            }
            std::ranges::sort(merged);
            if (std::adjacent_find(merged.begin(), merged.end()) != merged.end()) {
                diag(d,
                    "frame_list_invariant",
                    qcodex::localization::message("message.xanim-channels.duplicate_frame_numbers_across_streams"));
            }
            if (!merged.empty()) {
                if (merged.front() != 0) {
                    diag(d,
                        "frame_list_invariant",
                        qcodex::localization::message("message.xanim-channels.first_frame_is_not_0"));
                }
                if (merged.back() != h.nf) {
                    diag(d,
                        "frame_list_invariant",
                        qcodex::localization::message("message.xanim-channels.final_frame_differs_from_numframes"));
                }
            }
            if (merged.size() != std::size_t(*e.k) + 1) {
                diag(d,
                    "frame_list_invariant",
                    qcodex::localization::message("message.xanim-channels.merged_frame_count_differs_from_k_1"));
            }
            if (e.directory) {
                const auto [off, words] = *e.directory;
                std::vector<std::uint32_t> predicted = {merged.empty() ? 0 : merged.front()}, stored;
                const auto pages = (std::size_t(*e.k) - 1) / layout.directory_page_frames + 1;
                for (std::size_t p = 1; p < pages; ++p) {
                    const auto frame = p * layout.directory_page_frames;
                    predicted.push_back(frame < merged.size() ? merged[frame] : 0);
                }
                predicted.push_back(merged.empty() ? 0 : merged.back());
                for (std::size_t p = 0; p < words; ++p) {
                    stored.push_back(s.get<std::uint16_t>(off + p * 2));
                }
                if (stored != predicted) {
                    diag(d,
                        "wide_directory",
                        qcodex::localization::message(
                            "message.xanim-channels.directory_does_not_match_the_page_start_frame",
                            {class_names[e.cls], e.ordinal}));
                }
            }
        }
    }
} // namespace qcodex::asset_readers::ff25::native::xanim
