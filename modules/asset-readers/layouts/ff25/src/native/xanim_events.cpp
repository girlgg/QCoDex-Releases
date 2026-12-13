#include <format>
#include <qcodex/localization/message.hpp>
#include "xanim_internal.hpp"
#include <algorithm>

namespace qcodex::asset_readers::ff25::native::xanim {
    bool region(Reader s,
        const AnimationPayloadLayout &layout,
        const Header &h,
        Diagnostics &d,
        Region &operation_output,
        diagnostics::Failure &operation_failure) {
        Region out;
        const auto translation_slot = layout.header.at("translation_ranges");
        if (!s.has(translation_slot, sizeof(std::uint32_t))) {
            diag(d, "region08_absent", qcodex::localization::message("message.xanim-events.slot_0x08_region_missing"));
            operation_output = std::move(out);
            return true;
        }
        const auto base = s.offset(translation_slot);
        const auto window_count = std::size_t(h.counts[5]) + h.counts[6];
        const auto translation_count = std::size_t(h.counts[7]);
        if (!base && (window_count || translation_count)) {
            diag(d, "region08_absent", qcodex::localization::message("message.xanim-events.slot_0x08_region_missing"));
        }
        std::size_t off = base.value_or(0);
        const auto min_offset = layout.translation_range.at("minimum");
        const auto scale_offset = layout.translation_range.at("scale");
        for (std::size_t n = 0; base && n < window_count; ++n) {
            if (!s.has(off, layout.translation_range.size)) {
                diag(d,
                    "payload_truncated",
                    qcodex::localization::message("message.xanim-events.translation_mins_scale_out_of_bounds"));
                break;
            }
            a::Vec3 minimum{}, scale{};
            for (std::size_t c = 0; c < 3; ++c) {
                float read_1;
                if (!s.read<float>(off + min_offset + c * sizeof(float), read_1, operation_failure)) {
                    return false;
                }
                minimum[c] = read_1;
                float read_2;
                if (!s.read<float>(off + scale_offset + c * sizeof(float), read_2, operation_failure)) {
                    return false;
                }
                scale[c] = read_2;
            }
            out.windows.emplace_back(minimum, scale);
            off += layout.translation_range.size;
        }
        const auto coordinates = layout.static_translation.at("coordinates");
        for (std::size_t n = 0; base && n < translation_count; ++n) {
            if (!s.has(off, layout.static_translation.size)) {
                diag(d,
                    "payload_truncated",
                    qcodex::localization::message("message.xanim-events.trans_static_floats_out_of_bounds"));
                break;
            }
            float read_3;
            if (!s.read<float>(off + coordinates, read_3, operation_failure)) {
                return false;
            }
            float read_4;
            if (!s.read<float>(off + coordinates + sizeof(float), read_4, operation_failure)) {
                return false;
            }
            float read_5;
            if (!s.read<float>(off + coordinates + 2 * sizeof(float), read_5, operation_failure)) {
                return false;
            }
            out.translations.push_back({read_3, read_4, read_5});
            off += layout.static_translation.size;
        }
        const auto direct = static_cast<std::uint16_t>(std::accumulate(h.counts.begin(), h.counts.begin() + 5, 0u));
        const auto stored = s.offset(layout.header.at("bone_hashes"), true);
        if (direct && (stored || base)) {
            if (!stored) {
                diag(d,
                    "region08_hash_base",
                    qcodex::localization::message(
                        "message.xanim-events.bone_hash_list_slot_0x34_missing_falling_back_to_the_position_after_floats"));
            }
            const auto hashes = stored.value_or(off);
            const auto table_size = std::size_t(direct) * sizeof(std::uint64_t);
            const auto events = s.offset(layout.header.at("events"), true);
            // +0x34 独立定位骨骼键表；仅有旋转的手指姿态可省略 +0x08 浮点区。
            const auto alignment = layout.bone_hash_alignment;
            const bool aligned = hashes % alignment == 0 &&
                (base ? hashes >= off && hashes - off < alignment : hashes >= layout.header.size);
            out.explicit_hash_table = stored && aligned &&
                s.has(hashes, table_size) && (!events || (*events >= hashes && *events - hashes >= table_size));
            if (!base && !out.explicit_hash_table) {
                diag(d,
                    "region08_hash_base",
                    qcodex::localization::message("message.xanim-events.bone_hash_list_out_of_bounds"));
                operation_output = std::move(out);
                return true;
            }
            if (!aligned) {
                diag(d,
                    "region08_hash_base",
                    qcodex::localization::message(
                        "message.xanim-events.bone_hash_base_and_float_end_do_not_match_0_7b_alignment_padding"));
            }
            for (std::size_t n = 0; n < direct; ++n) {
                if (!s.has(hashes + n * 8, 8)) {
                    diag(d,
                        "payload_truncated",
                        qcodex::localization::message("message.xanim-events.bone_hash_list_out_of_bounds"));
                    break;
                }
                std::uint64_t read_6;
                if (!s.read<std::uint64_t>(hashes + n * 8, read_6, operation_failure)) {
                    return false;
                }
                out.hashes.push_back(read_6);
            }
        }
        // Preserve the original computed-end lower bound, separate from hash slot alignment.
        out.end = out.hashes.empty() ? off : (base ? off : *stored) + sizeof(std::uint64_t) * direct;
        operation_output = std::move(out);
        return true;
    }
    namespace {
        a::AnimEventClass classification(std::uint16_t type) {
            const auto lo = type & 255, hi = type >> 8;
            if (lo == 0x40 && !hi) {
                return a::AnimEventClass::plain;
            }
            if (lo == 0x44 && !hi) {
                return a::AnimEventClass::accompanied;
            }
            if (lo == 0x44 && (hi == 1 || hi == 2 || hi == 14)) {
                return a::AnimEventClass::compound;
            }
            if (lo == 0x41 && !hi) {
                return a::AnimEventClass::window_start;
            }
            if (lo == 0x42 && !hi) {
                return a::AnimEventClass::window_end;
            }
            if (lo == 0xc4 && !hi) {
                return a::AnimEventClass::bit7;
            }
            return a::AnimEventClass::unknown;
        }
        template<class T> auto stored_curve(const a::AnimTrack<T> &track) {
            using Value = std::conditional_t<std::is_floating_point_v<T>, double, std::uint16_t>;
            return StoredCurve<Value>{track.frames, {track.values.begin(), track.values.end()}};
        }
        StoredEntry stored_entry(const a::AnimTrackEntry &entry) {
            return std::visit([](const auto &value) -> StoredEntry {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, a::AnimConstantZero>) {
                    return std::string("constant_zero");
                } else if constexpr (std::is_same_v<T, a::AnimConstantOne>) {
                    return std::string("constant_one");
                } else if constexpr (std::is_same_v<T, a::AnimStaticFloat>) {
                    return StaticFloatEntry{{value.value}};
                } else if constexpr (std::is_same_v<T, a::AnimStaticU8>) {
                    return StaticByteEntry{{value.value}};
                } else if constexpr (std::is_same_v<T, a::AnimTrack<float>>) {
                    return FloatEntry{{stored_curve(value)}};
                } else if constexpr (std::is_same_v<T, a::AnimTrack<std::uint16_t>>) {
                    return IntegerEntry{{stored_curve(value)}};
                } else if constexpr (std::is_same_v<T, a::AnimU16Scaled>) {
                    return ScaledIntegerEntry{{value.bias, value.scale, stored_curve(value.track)}};
                } else {
                    return ScaledByteEntry{{value.bias, value.scale, stored_curve(value.track)}};
                }
            }, entry);
        }
    } // namespace
    bool events(Reader s,
        const AnimationPayloadLayout &layout,
        const Header &h,
        Diagnostics &d,
        std::vector<a::AnimEvent> &operation_output,
        diagnostics::Failure &operation_failure) {
        std::vector<a::AnimEvent> out;
        const auto base = s.offset(layout.header.at("events"), true);
        if (!base) {
            operation_output = std::move(out);
            return true;
        }
        const auto rows = s.get<std::uint16_t>(layout.header.at("event_count"));
        const auto second = s.offset(layout.header.at("event_parameters"), true);
        const auto count = second ? s.get<std::uint16_t>(layout.header.at("event_parameter_count")) : 0;
        std::vector<std::pair<std::uint64_t, std::uint64_t>> table;
        const auto kind_offset = layout.parameter.at("kind");
        const auto value_offset = layout.parameter.at("value");
        for (std::size_t n = 0; n < count; ++n) {
            const auto off = *second + n * layout.parameter.size;
            if (!s.has(off, layout.parameter.size)) {
                diag(d,
                    "payload_truncated",
                    qcodex::localization::message("message.xanim-events.second_table_entry_out_of_bounds"));
                continue;
            }
            std::uint64_t read_1;
            if (!s.read<std::uint64_t>(off + kind_offset, read_1, operation_failure)) {
                return false;
            }
            std::uint64_t read_2;
            if (!s.read<std::uint64_t>(off + value_offset, read_2, operation_failure)) {
                return false;
            }
            table.emplace_back(read_1, read_2);
        }
        const auto identifier = layout.event.at("identifier_word");
        const auto normalized_time = layout.event.at("normalized_time");
        const auto parameter = layout.event.at("parameter");
        const auto type_word = layout.event.at("type_word");
        for (std::size_t n = 0; n < rows; ++n) {
            const auto off = *base + n * layout.event.size;
            if (!s.has(off + identifier, sizeof(std::uint32_t))) {
                diag(d,
                    "payload_truncated",
                    qcodex::localization::message("message.xanim-events.event_row_out_of_bounds"));
                break;
            }
            std::uint32_t id;
            if (!s.read<std::uint32_t>(off + identifier, id, operation_failure)) {
                return false;
            }
            const auto norm = s.get<float>(off + normalized_time);
            const auto param = s.get<std::uint16_t>(off + parameter);
            const auto type = s.get<std::uint16_t>(off + type_word);
            a::AnimEvent e;
            e.classification = classification(type);
            if (e.classification == a::AnimEventClass::unknown) {
                diag(d,
                    "event_unknown_type",
                    qcodex::localization::message("message.xanim-events.event_row_has_unknown_type_data_retained",
                        {n, std::format("{:#04x}", type)}));
            }
            const bool compound = e.classification == a::AnimEventClass::compound;
            if (!compound && (id >> 16)) {
                diag(d,
                    "event_structure",
                    qcodex::localization::message("message.xanim-events.noncompound_event_has_id_hi"));
            }
            if (compound) {
                const auto start = std::size_t(id >> 16);
                const auto size = std::size_t(type >> 8);
                if (start + size > table.size()) {
                    diag(d,
                        "event_bundle_bounds",
                        qcodex::localization::message(
                            "message.xanim-events.event_parameter_bundle_exceeds_the_second_table"));
                } else {
                    e.bundle.emplace();
                    for (std::size_t p = start; p < start + size; ++p) {
                        const auto [kind, value] = table[p];
                        using Kind = a::AnimEventParam::Kind;
                        if (kind == 1) {
                            e.bundle->push_back({Kind::name_ref, value});
                        } else if (kind == 2 || kind == 5) {
                            e.bundle->push_back(
                                {Kind::floating, std::bit_cast<float>(static_cast<std::uint32_t>(value))});
                        } else {
                            e.bundle->push_back({kind == 4 ? Kind::boolean : Kind::raw, value});
                        }
                    }
                }
            }
            if (!out.empty() && norm < out.back().frame) {
                diag(d,
                    "event_order",
                    qcodex::localization::message(
                        "message.xanim-events.event_normalized_time_is_earlier_than_the_preceding_row"));
            }
            e.identifier_index = compound ? id & 0xffff : id;
            e.frame = norm;
            e.frame_absolute = norm * h.nf;
            e.seconds = h.fps > 0 ? e.frame_absolute / h.fps : 0;
            if (!store_snapshot(EventSnapshot{param, type}, "ff25.animation-event", e.payload, operation_failure)) {
                return false;
            }
            out.push_back(std::move(e));
        }
        operation_output = std::move(out);
        return true;
    }
    bool static_tail(Reader s,
        const AnimationPayloadLayout &layout,
        const Header &h,
        const Walk &walk,
        const Region &region,
        Diagnostics &d,
        std::vector<std::uint64_t> &operation_output,
        diagnostics::Failure &operation_failure) {
        std::vector<std::uint64_t> out;
        if (h.nf) {
            operation_output = std::move(out);
            return true;
        }
        const auto event = s.offset(layout.header.at("events"), true);
        if (!event) {
            diag(d,
                "nf0_tail",
                qcodex::localization::message("message.xanim-events.nf_0_record_lacks_an_event_row_offset"));
            operation_output = std::move(out);
            return true;
        }
        // 两个可选区均为空时，流头仍占用已声明的字节，不能计入尾部骨骼哈希。
        auto base = (std::max)({walk.end, region.end, static_cast<std::size_t>(layout.header.size)});
        const auto alignment = layout.bone_hash_alignment;
        base += (alignment - base % alignment) % alignment;
        const auto count = (*event > base ? *event - base : 0) / 8;
        const auto want = static_cast<std::uint16_t>(h.counts[7] + h.counts[8]);
        if (count != want) {
            diag(d,
                "nf0_tail",
                qcodex::localization::message("message.xanim-events.nf_0_trailing_hash_count_differs_from_zt_ts"));
        }
        for (std::size_t n = 0; n < count; ++n) {
            if (!s.has(base + n * 8, 8)) {
                diag(d,
                    "payload_truncated",
                    qcodex::localization::message("message.xanim-events.nf_0_trailing_hashes_out_of_bounds"));
                break;
            }
            std::uint64_t read_1;
            if (!s.read<std::uint64_t>(base + n * 8, read_1, operation_failure)) {
                return false;
            }
            out.push_back(read_1);
        }
        const auto end = *event + layout.event.size + layout.static_trailing_bytes;
        const auto end_alignment = layout.static_end_alignment;
        if (((end + end_alignment - 1) & ~(end_alignment - 1)) != s.bytes.size()) {
            diag(d,
                "nf0_tail",
                qcodex::localization::message(
                    "message.xanim-events.nf_0_size_does_not_match_align16_event_row_end_16"));
        }
        operation_output = std::move(out);
        return true;
    }
    bool tracks(Reader s,
        const AnimationPayloadLayout &layout,
        const Header &h,
        Diagnostics &d,
        std::optional<Track> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto base = s.offset(layout.header.at("track_header"), true);
        if (!base) {
            operation_output = std::optional<Track>{};
            return true;
        }
        std::uint32_t read_1;
        if (!s.read<std::uint32_t>(layout.header.at("track_bone_order"), read_1, operation_failure)) {
            return false;
        }
        const auto order = std::size_t(read_1);
        std::uint32_t read_2;
        if (!s.read<std::uint32_t>(layout.header.at("track_scale_bias"), read_2, operation_failure)) {
            return false;
        }
        const auto sb_base = std::size_t(read_2);
        std::uint32_t read_3;
        if (!s.read<std::uint32_t>(layout.header.at("track_values"), read_3, operation_failure)) {
            return false;
        }
        const auto table = std::size_t(read_3);
        const Reader track_header{
            s.has(*base, 0) ? s.bytes.subspan(*base, std::min(layout.track.size, s.bytes.size() - *base)) : Span{}};
        const auto segments = layout.track.at("segments");
        std::array<std::uint16_t, 9> c{};
        for (std::size_t n = 0; n < c.size(); ++n) {
            c[n] = track_header.get<std::uint16_t>(segments + n * sizeof(std::uint16_t));
        }
        const auto total = track_header.get<std::uint16_t>(layout.track.at("total"));
        const auto aux = track_header.get<std::uint16_t>(layout.track.at("scale_bias_count"));
        const auto stride = std::size_t(track_header.get<std::uint16_t>(layout.track.at("stride")));
        if (total != c[8]) {
            diag(d,
                "track_total",
                qcodex::localization::message("message.xanim-events.total_track_entry_count_differs_from_c8"));
        }
        const auto difference = [&](std::size_t hi, std::size_t lo) {
            return std::size_t(static_cast<std::uint16_t>(c[hi] - c[lo]));
        };
        const auto n3 = difference(2, 1);
        const auto pairs = difference(8, 4);
        if (aux != n3 + 2 * pairs) {
            diag(d,
                "track_aux",
                qcodex::localization::message("message.xanim-events.track_auxiliary_count_differs_from_n3_2_n6_n9"));
        }
        const auto n4 = difference(3, 2);
        const auto n5 = difference(4, 3);
        const auto n6 = difference(5, 4);
        const auto n7 = difference(6, 5);
        const auto n8 = difference(7, 6);
        const auto n9 = difference(8, 7);
        if (4 * (n4 + n5) + 2 * (n6 + n7) + n8 + n9 != stride) {
            diag(d,
                "track_stride",
                qcodex::localization::message("message.xanim-events.track_row_width_differs_from_storage_stride"));
        }
        if ((table > sb_base ? table - sb_base : 0) != 4 * std::size_t(aux)) {
            diag(d,
                "track_sb_block",
                qcodex::localization::message("message.xanim-events.scale_bias_block_byte_count_differs_from_4_aux"));
        }
        std::vector<float> sb, scales, biases;
        for (std::size_t n = 0; n < n3 + 2 * pairs; ++n) {
            sb.push_back(s.get<float>(sb_base + n * 4));
        }
        for (std::size_t n = 0; n < sb.size(); ++n) {
            (n % 2 ? biases : scales).push_back(sb[n]);
        }
        std::vector<std::uint8_t> bones;
        for (std::size_t n = 0; n < total; ++n) {
            bones.push_back(s.get<std::uint8_t>(order + n, 0xff));
        }
        Track out;
        const auto metadata = [&] {
            TrackSnapshot snapshot;
            snapshot.biases.assign(biases.begin(), biases.end());
            snapshot.bone_order.assign(bones.begin(), bones.end());
            snapshot.scale_bias_count = aux;
            snapshot.segments = c;
            snapshot.stride = stride;
            snapshot.scales.assign(scales.begin(), scales.end());
            snapshot.entries.reserve(out.shared.entries.size());
            for (const auto &entry : out.shared.entries) {
                snapshot.entries.push_back(stored_entry(entry));
            }
            return snapshot;
        };
        const auto rows = std::size_t(h.nf) + 1;
        if (stride && !s.has(table, rows * stride)) {
            diag(d,
                "track_table",
                qcodex::localization::message("message.xanim-events.track_block_per_frame_value_table_out_of_bounds"));
            out.native = metadata();
            operation_output = std::move(out);
            return true;
        }
        const auto row = [&](std::size_t n) {
            const auto at = table + n * stride;
            return Reader{s.has(at, stride) ? s.bytes.subspan(at, stride) : Span{}};
        };
        const auto value = [&](std::size_t n) {
            return n < sb.size() ? sb[n] : 0.f;
        };
        std::vector<std::uint32_t> frames(rows);
        std::iota(frames.begin(), frames.end(), 0u);
        for (std::size_t n = 0; n < c[0]; ++n) {
            out.shared.entries.push_back(a::AnimConstantZero{});
        }
        for (std::size_t n = 0; n < difference(1, 0); ++n) {
            out.shared.entries.push_back(a::AnimConstantOne{});
        }
        for (std::size_t n = 0; n < n3; ++n) {
            out.shared.entries.push_back(a::AnimStaticFloat{value(n)});
        }
        std::size_t off = 0;
        for (auto count : {n4, n5}) {
            for (std::size_t n = 0; n < count; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                a::AnimTrack<float> track;
                track.frames = frames;
                for (std::size_t f = 0; f < rows; ++f) {
                    track.values.push_back(row(f).get<float>(off + n * 4));
                }
                out.shared.entries.push_back(std::move(track));
            }
            off += 4 * count;
        }
        auto pair_base = n3;
        const std::array<std::size_t, 4> counts = {n6, n7, n8, n9};
        for (std::size_t kind = 0; kind < 4; ++kind) {
            const auto count = counts[kind];
            for (std::size_t n = 0; n < count; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto scale = value(pair_base + n * 2);
                const auto bias = value(pair_base + n * 2 + 1);
                if (kind < 2) {
                    a::AnimTrack<std::uint16_t> track;
                    track.frames = frames;
                    for (std::size_t f = 0; f < rows; ++f) {
                        track.values.push_back(row(f).get<std::uint16_t>(off + n * 2));
                    }
                    if (kind == 0) {
                        out.shared.entries.push_back(a::AnimU16Scaled{std::move(track), scale, bias});
                    } else {
                        out.shared.entries.push_back(std::move(track));
                    }
                } else if (kind == 2) {
                    a::AnimTrack<std::uint8_t> track;
                    track.frames = frames;
                    for (std::size_t f = 0; f < rows; ++f) {
                        track.values.push_back(row(f).get<std::uint8_t>(off + n));
                    }
                    out.shared.entries.push_back(a::AnimU8Scaled{std::move(track), scale, bias});
                } else {
                    out.shared.entries.push_back(a::AnimStaticU8{row(0).get<std::uint8_t>(off + n)});
                }
            }
            pair_base += 2 * count;
            off += (kind < 2 ? 2 : 1) * count;
        }
        out.native = metadata();
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::xanim
