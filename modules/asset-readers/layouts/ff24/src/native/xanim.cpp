#include "xanim.hpp"
#include "xanim_layout.hpp"
#include "blend_shapes.hpp"
#include "model_geometry.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/serialization/cbor.hpp>
#include <algorithm>
#include <bit>
#include <format>
#include <numeric>

namespace qcodex::asset_readers::ff24::native {
    namespace xanim_wire {
        /** @brief 原生动画字段与实际流来源的私有 CBOR 快照，资源键保留完整 64 位。 */
        struct Snapshot {
            Bytes header, primary, channel_mappings, secondary_identifiers, secondary_values, stream_wrappers;
            std::vector<std::string> stream_sources;
            std::vector<std::uint16_t> mapping_words;
        };
        /** @brief 三条独立根运动通道的原头、描述符、原值及原帧号。 */
        struct RootSnapshot {
            Bytes header;
            std::vector<Bytes> records, values;
            std::vector<std::vector<std::uint32_t>> frames;
        };
        /** @brief 独立权重身份与原 u16 正文的来源快照，不与 primary scalar 合并。 */
        struct BlendShapeSnapshot {
            Bytes header, identifiers, values;
        };
    }
    namespace {
        using Memory = serialization::Memory;
        using C = asset::AnimCurveClass;
        using xanim_wire::Snapshot;

        bool fail(diagnostics::Failure &failure, std::string text) {
            failure = {"invalid_animation", std::move(text)};
            return false;
        }

        struct Cursor {
            ByteSpan bytes;
            std::size_t at = 0;
            bool take(std::size_t count, ByteSpan &output, diagnostics::Failure &failure) {
                if (at > bytes.size() || count > bytes.size() - at) {
                    return fail(
                        failure, std::format("FF24 XAnim stream range {}+{} exceeds {}", at, count, bytes.size()));
                }
                output = bytes.subspan(at, count);
                at += count;
                return true;
            }
            bool word(std::uint16_t &output, diagnostics::Failure &failure) {
                ByteSpan value;
                return take(2, value, failure) && model_geometry::u16(value, 0, output, failure);
            }
            bool floating(float &output, diagnostics::Failure &failure) {
                ByteSpan value;
                return take(4, value, failure) && model_geometry::f32(value, 0, output, failure);
            }
        };

        bool array(const Memory &memory,
            std::size_t slot,
            std::size_t count,
            ByteSpan &output,
            diagnostics::Failure &failure,
            bool required = true) {
            std::optional<std::size_t> at;
            if (!memory.resolve(slot, count, at, failure)) {
                return false;
            }
            if (!at) {
                if (count && required) {
                    return fail(
                        failure, std::format("FF24 XAnim declared array is null at slot {} ({} bytes)", slot, count));
                }
                output = {};
                return true;
            }
            return memory.bytes(*at, count, output, failure);
        }

        bool words(ByteSpan bytes, std::vector<std::uint16_t> &output, diagnostics::Failure &failure) {
            if (bytes.size() % 2) {
                return fail(failure, "FF24 XAnim word range has an odd byte count");
            }
            output.resize(bytes.size() / 2);
            for (std::size_t index = 0; index < output.size(); ++index) {
                if (!model_geometry::u16(bytes, index * 2, output[index], failure)) {
                    return false;
                }
            }
            return true;
        }

        struct Series {
            std::size_t curve = 0;
            std::size_t components = 0, width = 0;
            bool signed_components = false;
            std::vector<std::uint32_t> frames;
        };

        bool frame_list(Cursor &cursor,
            std::size_t count,
            std::size_t width,
            std::uint32_t last_frame,
            std::vector<std::uint32_t> &output,
            diagnostics::Failure &failure) {
            ByteSpan raw;
            if (!cursor.take(count * width, raw, failure)) {
                return false;
            }
            output.resize(count);
            for (std::size_t index = 0; index < count; ++index) {
                std::uint16_t value = raw[index * width];
                if (width == 2 && !model_geometry::u16(raw, index * 2, value, failure)) {
                    return false;
                }
                output[index] = value;
                if (value > last_frame || (index && output[index - 1] >= value)) {
                    return fail(
                        failure, "FF24 XAnim sample positions are outside the original frame domain or not increasing");
                }
            }
            return true;
        }

        /** @brief 沿原生九分区消费位置、常量与范围池；长位置表按源 n 分段，不按端点猜边界。 */
        bool metadata(const xanim_layout::Layout &layouts,
            ByteSpan header,
            ByteSpan body,
            ByteSpan full_indices,
            asset::AnimDocument &document,
            std::vector<Series> &series,
            Snapshot &snapshot,
            diagnostics::Failure &failure) {
            const auto &root = layouts.root;
            std::uint32_t byte_start, short_start, int_start, byte_count;
            std::uint16_t short_count, int_count;
            if (!u32(header, root.at("byte_pool_start"), byte_start, failure) ||
                !u32(header, root.at("short_pool_start"), short_start, failure) ||
                !u32(header, root.at("int_pool_start"), int_start, failure) ||
                !u32(header, root.at("byte_pool_count"), byte_count, failure) ||
                !model_geometry::u16(header, root.at("short_pool_count"), short_count, failure) ||
                !model_geometry::u16(header, root.at("int_pool_count"), int_count, failure)) {
                return false;
            }
            Cursor shorts{body, short_start}, bytes{body, byte_start}, integers{body, int_start};
            Cursor complete{full_indices};
            std::array<std::uint16_t, 9> counts{};
            for (std::size_t index = 0; index < counts.size(); ++index) {
                if (!model_geometry::u16(
                        header, root.at(xanim_layout::channel_classes[index]), counts[index], failure)) {
                    return false;
                }
            }
            const auto bones = document.bone_identifiers.size();
            if (std::accumulate(counts.begin(), counts.begin() + 5, std::size_t{}) != bones ||
                std::accumulate(counts.begin() + 5, counts.end(), std::size_t{}) != bones) {
                return fail(
                    failure, "FF24 XAnim rotation/translation partitions differ from the declared bone identity count");
            }
            const auto append = [&](C classification, std::size_t bone, asset::AnimBoneCurves curve) {
                curve.bone.ordinal = static_cast<std::uint32_t>(bone);
                curve.bone.identifier = document.bone_identifiers[bone];
                curve.translation_quantization = asset::AnimTranslationQuantization::raw_components;
                document.curves.push_back(std::move(curve));
                document.curve_classes.push_back(classification);
            };
            const auto dynamic = [&](C classification, std::size_t bone, bool mapped) {
                std::uint16_t last;
                if (mapped) {
                    std::uint16_t mapping;
                    if (!shorts.word(mapping, failure)) {
                        return false;
                    }
                    snapshot.mapping_words.push_back(mapping);
                    bone = mapping & 0x7fff;
                }
                if (bone >= bones) {
                    return fail(failure, "FF24 XAnim dynamic channel has an out-of-range bone mapping");
                }
                if (!shorts.word(last, failure)) {
                    return false;
                }
                Series value;
                value.curve = document.curves.size();
                value.components = classification == C::rot2d_anim ? 2 : classification == C::rot3d_anim ? 4 : 3;
                value.width = classification == C::trans_byte ? 1 : 2;
                value.signed_components = classification == C::rot2d_anim || classification == C::rot3d_anim;
                const auto count = std::size_t(last) + 1;
                if (layouts.frame_width(document.numframes) == 1) {
                    if (!frame_list(bytes, count, 1, document.numframes, value.frames, failure)) {
                        return false;
                    }
                } else if (last < 64) {
                    if (!frame_list(shorts, count, 2, document.numframes, value.frames, failure)) {
                        return false;
                    }
                } else {
                    if (!frame_list(complete, count, 2, document.numframes, value.frames, failure)) {
                        return false;
                    }
                    const auto coarse_count = ((std::size_t(last) - 1) >> 8) + 2;
                    for (std::size_t index = 0; index < coarse_count; ++index) {
                        std::uint16_t coarse;
                        if (!shorts.word(coarse, failure)) {
                            return false;
                        }
                        const auto expected =
                            index + 1 == coarse_count ? value.frames.back() : value.frames[index * 256];
                        if (coarse != expected) {
                            return fail(
                                failure, "FF24 XAnim coarse positions differ from the complete u16 position table");
                        }
                    }
                }
                asset::AnimBoneCurves curve;
                if (classification == C::trans_byte || classification == C::trans_u16) {
                    for (auto &component : curve.trans_mins) {
                        if (!integers.floating(component, failure)) {
                            return false;
                        }
                    }
                    for (auto &component : curve.trans_scale) {
                        if (!integers.floating(component, failure)) {
                            return false;
                        }
                    }
                }
                append(classification, bone, std::move(curve));
                series.push_back(std::move(value));
                return true;
            };
            std::size_t rotation_bone = 0;
            for (unsigned family = 0; family < counts.size(); ++family) {
                for (std::size_t index = 0; index < counts[family]; ++index) {
                    const auto classification = static_cast<C>(family);
                    if (family == 1 || family == 2 || family == 5 || family == 6) {
                        if (!dynamic(classification, rotation_bone, family >= 5)) {
                            return false;
                        }
                    } else {
                        asset::AnimBoneCurves curve;
                        std::size_t bone = rotation_bone;
                        if (family >= 7) {
                            std::uint16_t mapping;
                            if (!shorts.word(mapping, failure)) {
                                return false;
                            }
                            snapshot.mapping_words.push_back(mapping);
                            bone = mapping & 0x7fff;
                            if (bone >= bones) {
                                return fail(
                                    failure, "FF24 XAnim constant translation has an out-of-range bone mapping");
                            }
                        }
                        if (family == 3) {
                            std::uint16_t first, second;
                            if (!shorts.word(first, failure) || !shorts.word(second, failure)) {
                                return false;
                            }
                            curve.rotation = asset::Vec2{float(std::bit_cast<std::int16_t>(first)) / 32767.f,
                                float(std::bit_cast<std::int16_t>(second)) / 32767.f};
                        } else if (family == 4) {
                            asset::AnimI4 quaternion;
                            for (auto &component : quaternion) {
                                std::uint16_t raw;
                                if (!shorts.word(raw, failure)) {
                                    return false;
                                }
                                component = std::bit_cast<std::int16_t>(raw);
                            }
                            curve.rotation = quaternion;
                        } else if (family == 7) {
                            asset::Vec3 translation;
                            for (auto &component : translation) {
                                if (!integers.floating(component, failure)) {
                                    return false;
                                }
                            }
                            curve.translation = translation;
                        }
                        append(classification, bone, std::move(curve));
                    }
                    if (family < 5) {
                        ++rotation_bone;
                    }
                }
            }
            const auto consumed_bytes = byte_start == UINT32_MAX ? 0 : bytes.at - byte_start;
            const auto consumed_shorts = short_start == UINT32_MAX ? 0 : (shorts.at - short_start) / 2;
            const auto consumed_ints = int_start == UINT32_MAX ? 0 : (integers.at - int_start) / 4;
            if (complete.at != full_indices.size() || consumed_bytes != byte_count || consumed_shorts != short_count ||
                consumed_ints != int_count) {
                return fail(failure,
                    std::format(
                        "FF24 XAnim metadata consumption differs: indices={}/{}, byte={}/{}, short={}/{}, float={}/{}",
                        complete.at,
                        full_indices.size(),
                        consumed_bytes,
                        byte_count,
                        consumed_shorts,
                        short_count,
                        consumed_ints,
                        int_count));
            }
            return true;
        }

        /** @brief 按 MSB0 存储位及逐块游标还原原始分量；简单小序列只推进 chunk0，不制造缺样本。 */
        bool components(const Memory &memory,
            std::size_t header_at,
            ByteSpan header,
            const std::vector<Bytes> &bodies,
            const std::vector<Series> &series,
            asset::AnimDocument &document,
            const std::function<bool(std::size_t, diagnostics::Failure &)> &read_chunk,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto chunks = bodies.size();
            ByteSpan short_offsets, byte_offsets, bit_bytes;
            std::uint32_t word_count, bit_count;
            const auto &root = memory.animation_layout().root;
            if (!array(memory, header_at + root.at("short_offsets"), chunks * 4, short_offsets, failure, false) ||
                !array(memory, header_at + root.at("byte_offsets"), chunks * 4, byte_offsets, failure, false) ||
                !u32(header, root.count_at("channel_bitmap"), word_count, failure) ||
                !u32(header, root.at("bitmap_bit_count"), bit_count, failure) ||
                !array(
                    memory, header_at + root.at("channel_bitmap"), std::size_t(word_count) * 4, bit_bytes, failure)) {
                return false;
            }
            if (std::uint64_t(bit_count) > std::uint64_t(word_count) * 32) {
                return fail(failure, "FF24 XAnim sample bitset capacity exceeds its storage");
            }
            // 先按真实序列/存储位确定实际消费的槽；空资源槽不因固定 chunkCount 被伪造为缺档。
            std::size_t required_bit_cursor = 0;
            for (const auto &entry : series) {
                const auto count = entry.frames.size();
                const bool simple = count < 4 || chunks == 1;
                if (!simple && (required_bit_cursor > bit_count || count * chunks > bit_count - required_bit_cursor)) {
                    return fail(failure, "FF24 XAnim dynamic sequence exceeds its sample storage bitset");
                }
                for (std::size_t chunk = 0; chunk < chunks; ++chunk) {
                    bool stored = simple && chunk == 0;
                    if (!simple) {
                        for (std::size_t sample = 0; sample < count; ++sample) {
                            const auto bit = required_bit_cursor + chunk * count + sample;
                            std::uint32_t word;
                            if (!u32(bit_bytes, (bit / 32) * 4, word, failure)) {
                                return false;
                            }
                            if (word & (0x80000000u >> (bit % 32))) {
                                stored = true;
                                break;
                            }
                        }
                    }
                    document.streams[chunk].required = document.streams[chunk].required || stored;
                }
                if (!simple) {
                    required_bit_cursor += count * chunks;
                }
            }
            bool all_streams_available = true;
            for (std::size_t chunk = 0; chunk < chunks; ++chunk) {
                if (!document.streams[chunk].required) {
                    continue;
                }
                diagnostics::Failure chunk_failure;
                if (!read_chunk(chunk, chunk_failure)) {
                    if (chunk_failure.kind == diagnostics::FailureKind::cancelled ||
                        chunk_failure.code == "source_changed") {
                        failure = std::move(chunk_failure);
                        return false;
                    }
                    document.diagnostics.push_back({chunk_failure.code, chunk_failure.message});
                    all_streams_available = false;
                }
            }
            if (!all_streams_available) {
                document.curves.clear();
                document.curve_classes.clear();
                return true;
            }
            std::vector<Cursor> short_cursors, byte_cursors;
            for (std::size_t index = 0; index < chunks; ++index) {
                std::uint32_t short_at = UINT32_MAX, byte_at = UINT32_MAX;
                if ((!short_offsets.empty() && !u32(short_offsets, index * 4, short_at, failure)) ||
                    (!byte_offsets.empty() && !u32(byte_offsets, index * 4, byte_at, failure))) {
                    return false;
                }
                short_cursors.push_back({bodies[index], short_at});
                byte_cursors.push_back({bodies[index], byte_at});
            }
            std::size_t bit_cursor = 0;
            for (const auto &entry : series) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto count = entry.frames.size();
                const bool simple = count < 4 || chunks == 1;
                std::vector<std::optional<std::array<std::uint16_t, 4>>> values(count);
                if (!simple && (bit_cursor > bit_count || count * chunks > bit_count - bit_cursor)) {
                    return fail(failure, "FF24 XAnim dynamic sequence exceeds its sample storage bitset");
                }
                for (std::size_t chunk = 0; chunk < chunks; ++chunk) {
                    auto &cursor = entry.width == 1 ? byte_cursors[chunk] : short_cursors[chunk];
                    for (std::size_t sample = 0; sample < count; ++sample) {
                        bool stored = simple && chunk == 0;
                        if (!simple) {
                            const auto bit = bit_cursor + chunk * count + sample;
                            std::uint32_t word;
                            if (!u32(bit_bytes, (bit / 32) * 4, word, failure)) {
                                return false;
                            }
                            stored = (word & (0x80000000u >> (bit % 32))) != 0;
                        }
                        if (!stored) {
                            continue;
                        }
                        ByteSpan raw;
                        if (!cursor.take(entry.components * entry.width, raw, failure)) {
                            return false;
                        }
                        std::array<std::uint16_t, 4> decoded{};
                        for (std::size_t component = 0; component < entry.components; ++component) {
                            decoded[component] = raw[component * entry.width];
                            if (entry.width == 2 &&
                                !model_geometry::u16(raw, component * 2, decoded[component], failure)) {
                                return false;
                            }
                        }
                        if (values[sample] && *values[sample] != decoded) {
                            return fail(
                                failure, "FF24 XAnim chunks contain conflicting values for the same original sample");
                        }
                        values[sample] = decoded;
                    }
                }
                if (!simple) {
                    bit_cursor += count * chunks;
                }
                auto &curve = document.curves[entry.curve];
                const auto build = [&]<class T>(asset::AnimTrack<T> &track) {
                    for (std::size_t sample = 0; sample < count; ++sample) {
                        if (!values[sample]) {
                            continue;
                        }
                        T value{};
                        for (std::size_t component = 0; component < value.size(); ++component) {
                            using Element = typename T::value_type;
                            if constexpr (std::is_signed_v<Element>) {
                                value[component] = std::bit_cast<std::int16_t>((*values[sample])[component]);
                            } else {
                                value[component] = (*values[sample])[component];
                            }
                        }
                        track.frames.push_back(entry.frames[sample]);
                        track.values.push_back(value);
                    }
                    return !track.values.empty();
                };
                bool available = false;
                if (entry.signed_components && entry.components == 2) {
                    asset::AnimTrack<asset::AnimI2> track;
                    available = build(track);
                    curve.rotation = std::move(track);
                } else if (entry.signed_components) {
                    asset::AnimTrack<asset::AnimI4> track;
                    available = build(track);
                    curve.rotation = std::move(track);
                } else if (entry.width == 1) {
                    asset::AnimTrack<asset::AnimI3> track;
                    available = build(track);
                    curve.translation = std::move(track);
                } else {
                    asset::AnimTrack<asset::AnimU3> track;
                    available = build(track);
                    curve.translation = std::move(track);
                }
                if (!available) {
                    return fail(failure, "FF24 XAnim sequence has no stored samples in any declared chunk");
                }
            }
            // 0493c020 的简单路径不推进位游标；实际尾部容量保留，但非零未知位不得静默丢弃。
            for (std::size_t bit = bit_cursor; bit < bit_count; ++bit) {
                std::uint32_t word;
                if (!u32(bit_bytes, (bit / 32) * 4, word, failure)) {
                    return false;
                }
                if (word & (0x80000000u >> (bit % 32))) {
                    return fail(
                        failure, "FF24 XAnim has nonzero sample storage bits beyond the verified sequence layout");
                }
            }
            return true;
        }

        /** @brief 保留同源 SS 索引、配对回溯及 tag/value 原字；不把源索引当作运行时 intern ID。 */
        bool notifications(const Memory &memory,
            std::size_t header_at,
            ByteSpan header,
            asset::AnimDocument &document,
            diagnostics::Failure &failure) {
            ByteSpan rows;
            const auto &layouts = memory.animation_layout();
            const auto &root = layouts.root;
            const auto &notify = layouts.notify;
            const auto &parameter_layout = layouts.parameter;
            const auto count = header[root.count_at("notifications")];
            if (!array(memory, header_at + root.at("notifications"), std::size_t(count) * notify.size, rows, failure)) {
                return false;
            }
            std::optional<std::size_t> rows_at;
            if (!memory.resolve(
                    header_at + root.at("notifications"), std::size_t(count) * notify.size, rows_at, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows.subspan(index * notify.size, notify.size);
                asset::AnimEvent event;
                std::uint32_t flags, backlink, parameter_count;
                if (!u32(row, notify.at("script_string_index"), event.identifier_index, failure) ||
                    !model_geometry::f32(row, notify.at("normalized_frame"), event.frame, failure) ||
                    !u32(row, notify.at("backlink"), backlink, failure) ||
                    !u32(row, notify.at("flags"), flags, failure) ||
                    !u32(row, notify.count_at("parameters"), parameter_count, failure)) {
                    return false;
                }
                if (event.identifier_index < memory.scriptstrings.size()) {
                    event.identifier = memory.scriptstrings[event.identifier_index];
                }
                event.frame_absolute = event.frame * float(document.numframes);
                event.seconds = document.seconds_reciprocal > 0 ? event.frame / document.seconds_reciprocal : 0;
                switch (flags & 7) {
                case 0:
                    event.classification = asset::AnimEventClass::plain;
                    break;
                case 1:
                    event.classification = asset::AnimEventClass::window_start;
                    break;
                case 2:
                    event.classification = asset::AnimEventClass::window_end;
                    break;
                case 4:
                    event.classification = asset::AnimEventClass::accompanied;
                    break;
                default:
                    event.classification = asset::AnimEventClass::unknown;
                    break;
                }
                if ((flags & 7) == 2 && backlink > index) {
                    return fail(failure, "FF24 XAnim notify window backlink precedes its notification array");
                }
                ByteSpan parameters;
                if (!array(memory,
                        *rows_at + index * notify.size + notify.at("parameters"),
                        std::size_t(parameter_count) * parameter_layout.size,
                        parameters,
                        failure)) {
                    return false;
                }
                if (parameter_count) {
                    event.bundle.emplace();
                    for (std::size_t parameter = 0; parameter < parameter_count; ++parameter) {
                        std::uint32_t tag, raw;
                        if (!u32(parameters,
                                parameter * parameter_layout.size + parameter_layout.at("tag"),
                                tag,
                                failure) ||
                            !u32(parameters,
                                parameter * parameter_layout.size + parameter_layout.at("value"),
                                raw,
                                failure)) {
                            return false;
                        }
                        asset::AnimEventParam value{asset::AnimEventParam::Kind::raw, std::uint64_t(raw)};
                        if (tag == layouts.script_parameter_tag) {
                            value.kind = asset::AnimEventParam::Kind::name_ref;
                        }
                        event.bundle->push_back(std::move(value));
                    }
                }
                Bytes original(row.begin(), row.end());
                original.insert(original.end(), parameters.begin(), parameters.end());
                event.payload = {"native", "ff24.animation-notify", 1, std::move(original)};
                document.events.push_back(std::move(event));
            }
            return true;
        }

        /** @brief 独立读取三条根运动通道与原稀疏时间；不绑定首骨或推断两种旋转的合成顺序。 */
        bool root_motion(
            const Memory &memory, std::size_t header_at, asset::AnimDocument &document, diagnostics::Failure &failure) {
            const auto &layouts = memory.animation_layout();
            const auto &delta = layouts.delta;
            std::optional<std::size_t> root;
            if (!memory.resolve(header_at + layouts.root.at("delta_tracks"), delta.size, root, failure)) {
                return false;
            }
            if (!root) {
                return true;
            }
            xanim_wire::RootSnapshot snapshot;
            ByteSpan root_header;
            if (!memory.bytes(*root, delta.size, root_header, failure)) {
                return false;
            }
            snapshot.header.assign(root_header.begin(), root_header.end());
            asset::AnimRootMotion motion;
            const auto &prefix_layout = layouts.delta_prefix;
            for (std::size_t channel = 0; channel < 3; ++channel) {
                std::optional<std::size_t> track_at;
                if (!memory.resolve(*root + delta.at(xanim_layout::delta_children[channel]),
                        prefix_layout.size,
                        track_at,
                        failure)) {
                    return false;
                }
                if (!track_at) {
                    snapshot.records.emplace_back();
                    snapshot.values.emplace_back();
                    snapshot.frames.emplace_back();
                    continue;
                }
                ByteSpan prefix;
                if (!memory.bytes(*track_at, prefix_layout.size, prefix, failure)) {
                    return false;
                }
                std::uint16_t last;
                if (!model_geometry::u16(prefix, prefix_layout.at("last_key_index"), last, failure)) {
                    return false;
                }
                const bool animated = last != layouts.constant_last_key_index;
                const auto &body = layouts.track_body(channel, animated);
                const auto fixed = prefix_layout.size + body.size;
                const auto components = channel == 0 ? 3 : channel == 1 ? 2 : 4;
                const auto width = channel == 0 && prefix[prefix_layout.at("compact_samples")] ? 1 : 2;
                ByteSpan record, values;
                std::vector<std::uint32_t> frames;
                if (!animated) {
                    if (!memory.bytes(*track_at, fixed, record, failure)) {
                        return false;
                    }
                    values = record.subspan(prefix_layout.size, body.size);
                    if (channel == 0) {
                        asset::Vec3 translation;
                        for (std::size_t axis = 0; axis < 3; ++axis) {
                            if (!model_geometry::f32(
                                    values, body.at(xanim_layout::delta_values[axis]), translation[axis], failure)) {
                                return false;
                            }
                        }
                        motion.translation = translation;
                    }
                } else {
                    const auto index_width = layouts.frame_width(document.numframes);
                    const auto count = std::size_t(last) + 1;
                    if (!memory.bytes(*track_at, fixed + count * index_width, record, failure)) {
                        return false;
                    }
                    Cursor indices{record, fixed};
                    if (!frame_list(indices, count, index_width, document.numframes, frames, failure) ||
                        !array(memory,
                            *track_at + prefix_layout.size + body.at("samples"),
                            count * components * width,
                            values,
                            failure)) {
                        return false;
                    }
                    if (channel == 0) {
                        for (std::size_t axis = 0; axis < 3; ++axis) {
                            if (!model_geometry::f32(record,
                                    prefix_layout.size + body.at(xanim_layout::translation_mins[axis]),
                                    motion.trans_mins[axis],
                                    failure) ||
                                !model_geometry::f32(record,
                                    prefix_layout.size + body.at(xanim_layout::translation_scale[axis]),
                                    motion.trans_scale[axis],
                                    failure)) {
                                return false;
                            }
                        }
                    }
                }
                if (channel == 0 && animated) {
                    if (width == 1) {
                        asset::AnimTrack<asset::AnimI3> track;
                        track.frames = frames;
                        for (std::size_t sample = 0; sample < frames.size(); ++sample) {
                            track.values.push_back(
                                {values[sample * 3], values[sample * 3 + 1], values[sample * 3 + 2]});
                        }
                        motion.translation = std::move(track);
                    } else {
                        asset::AnimTrack<asset::AnimU3> track;
                        track.frames = frames;
                        for (std::size_t sample = 0; sample < frames.size(); ++sample) {
                            asset::AnimU3 value;
                            for (std::size_t axis = 0; axis < 3; ++axis) {
                                if (!model_geometry::u16(values, (sample * 3 + axis) * 2, value[axis], failure)) {
                                    return false;
                                }
                            }
                            track.values.push_back(value);
                        }
                        motion.translation = std::move(track);
                    }
                } else if (channel) {
                    auto &rotation = channel == 1 ? motion.rotation2d : motion.rotation3d;
                    const auto decode = [&]<class T>(T &value, std::size_t sample) {
                        for (std::size_t axis = 0; axis < value.size(); ++axis) {
                            std::uint16_t word;
                            const auto offset =
                                animated ? (sample * components + axis) * 2 : body.at(xanim_layout::delta_values[axis]);
                            if (!model_geometry::u16(values, offset, word, failure)) {
                                return false;
                            }
                            value[axis] = std::bit_cast<std::int16_t>(word);
                        }
                        return true;
                    };
                    if (!animated && channel == 1) {
                        asset::AnimI2 raw;
                        if (!decode(raw, 0)) {
                            return false;
                        }
                        rotation = asset::Vec2{float(raw[0]) / 32767.f, float(raw[1]) / 32767.f};
                    } else if (!animated) {
                        asset::AnimI4 value;
                        if (!decode(value, 0)) {
                            return false;
                        }
                        rotation = value;
                    } else if (channel == 1) {
                        asset::AnimTrack<asset::AnimI2> track;
                        track.frames = frames;
                        for (std::size_t sample = 0; sample < frames.size(); ++sample) {
                            asset::AnimI2 value;
                            if (!decode(value, sample)) {
                                return false;
                            }
                            track.values.push_back(value);
                        }
                        rotation = std::move(track);
                    } else {
                        asset::AnimTrack<asset::AnimI4> track;
                        track.frames = frames;
                        for (std::size_t sample = 0; sample < frames.size(); ++sample) {
                            asset::AnimI4 value;
                            if (!decode(value, sample)) {
                                return false;
                            }
                            track.values.push_back(value);
                        }
                        rotation = std::move(track);
                    }
                }
                snapshot.records.emplace_back(record.begin(), record.end());
                snapshot.values.emplace_back(values.begin(), values.end());
                snapshot.frames.push_back(std::move(frames));
            }
            Bytes wire;
            if (const auto error = glz::write_cbor(snapshot, wire)) {
                failure = {"invalid_content", glz::format_error(error, wire)};
                return false;
            }
            motion.payload = {"native", "ff24.animation-root-motion", 1, std::move(wire)};
            document.root_motion = std::move(motion);
            return true;
        }

        /** @brief 解码九个累计 scalar 分区，另存第二身份/数值表；不把 scalar 目标猜成骨骼缩放。 */
        bool value_tracks(const Memory &memory,
            std::size_t header_at,
            ByteSpan header,
            asset::AnimDocument &document,
            Snapshot &snapshot,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &layouts = memory.animation_layout();
            const auto &root = layouts.root;
            const auto &primary_layout = layouts.primary;
            std::optional<std::size_t> primary_at;
            if (!memory.resolve(header_at + root.at("primary_channels"), primary_layout.size, primary_at, failure)) {
                return false;
            }
            if (primary_at) {
                ByteSpan primary;
                if (!memory.bytes(*primary_at, primary_layout.size, primary, failure)) {
                    return false;
                }
                std::uint16_t identifiers_count, float_count, stride;
                if (!model_geometry::u16(primary, primary_layout.count_at("words"), identifiers_count, failure) ||
                    !model_geometry::u16(primary, primary_layout.count_at("values"), float_count, failure) ||
                    !model_geometry::u16(primary, primary_layout.count_at("samples"), stride, failure)) {
                    return false;
                }
                ByteSpan identities, floating, samples;
                if (!array(memory,
                        *primary_at + primary_layout.at("words"),
                        std::size_t(identifiers_count) * 4,
                        identities,
                        failure) ||
                    !array(memory,
                        *primary_at + primary_layout.at("values"),
                        std::size_t(float_count) * 4,
                        floating,
                        failure) ||
                    !array(memory,
                        *primary_at + primary_layout.at("samples"),
                        (std::size_t(document.numframes) + 1) * stride,
                        samples,
                        failure)) {
                    return false;
                }
                snapshot.primary.assign(primary.begin(), primary.end());
                snapshot.primary.insert(snapshot.primary.end(), identities.begin(), identities.end());
                snapshot.primary.insert(snapshot.primary.end(), floating.begin(), floating.end());
                snapshot.primary.insert(snapshot.primary.end(), samples.begin(), samples.end());
                for (std::size_t index = 0; index < identifiers_count; ++index) {
                    std::uint32_t identity;
                    if (!u32(identities, index * 4, identity, failure)) {
                        return false;
                    }
                    document.identifiers.push_back(std::format("{:08x}", identity));
                }
                asset::AnimTrackBlock block;
                Cursor constants{floating};
                std::size_t entry = 0, sample_offset = 0;
                for (std::size_t family = 0; family < 9; ++family) {
                    std::uint16_t end;
                    if (!model_geometry::u16(
                            primary, primary_layout.at(xanim_layout::primary_partitions[family]), end, failure)) {
                        return false;
                    }
                    if (end < entry || end > identifiers_count) {
                        return fail(
                            failure, "FF24 XAnim scalar partition is not cumulative or exceeds its identifier count");
                    }
                    for (; entry < end; ++entry) {
                        if (family == 0) {
                            block.entries.emplace_back(asset::AnimConstantZero{});
                        } else if (family == 1) {
                            block.entries.emplace_back(asset::AnimConstantOne{});
                        } else if (family == 2) {
                            float value;
                            if (!constants.floating(value, failure)) {
                                return false;
                            }
                            block.entries.emplace_back(asset::AnimStaticFloat{value});
                        } else {
                            const auto width = family <= 4 ? 4 : family <= 6 ? 2 : 1;
                            if (sample_offset > stride || width > stride - sample_offset) {
                                return fail(
                                    failure, "FF24 XAnim scalar frame stride is smaller than its declared channels");
                            }
                            const auto fill = [&]<class T>(asset::AnimTrack<T> &track) {
                                track.interpolation =
                                    family % 2 == 0 ? asset::AnimInterpolation::held : asset::AnimInterpolation::linear;
                                for (std::uint32_t frame = 0; frame <= document.numframes; ++frame) {
                                    if ((frame & 0xfff) == 0 && stop.stop_requested()) {
                                        failure = diagnostics::cancellation_failure();
                                        return false;
                                    }
                                    const auto at = std::size_t(frame) * stride + sample_offset;
                                    T value{};
                                    if constexpr (std::is_same_v<T, float>) {
                                        if (!model_geometry::f32(samples, at, value, failure)) {
                                            return false;
                                        }
                                    } else if constexpr (std::is_same_v<T, std::uint16_t>) {
                                        if (!model_geometry::u16(samples, at, value, failure)) {
                                            return false;
                                        }
                                    } else {
                                        value = samples[at];
                                    }
                                    track.frames.push_back(frame);
                                    track.values.push_back(value);
                                }
                                return true;
                            };
                            if (family <= 4) {
                                asset::AnimTrack<float> track;
                                if (!fill(track)) {
                                    return false;
                                }
                                block.entries.emplace_back(std::move(track));
                            } else if (family <= 6) {
                                asset::AnimU16Scaled value;
                                value.input_scale = std::bit_cast<float>(0x37800080u);
                                value.sampling = asset::AnimAffineSampling::interpolated_input;
                                if (!constants.floating(value.scale, failure) ||
                                    !constants.floating(value.bias, failure) || !fill(value.track)) {
                                    return false;
                                }
                                block.entries.emplace_back(std::move(value));
                            } else {
                                asset::AnimU8Scaled value;
                                value.input_scale = std::bit_cast<float>(0x3b808081u);
                                value.sampling = asset::AnimAffineSampling::interpolated_input;
                                if (!constants.floating(value.scale, failure) ||
                                    !constants.floating(value.bias, failure) || !fill(value.track)) {
                                    return false;
                                }
                                block.entries.emplace_back(std::move(value));
                            }
                            sample_offset += width;
                        }
                    }
                }
                if (entry != identifiers_count || constants.at != floating.size() || sample_offset != stride) {
                    return fail(
                        failure, "FF24 XAnim scalar track declarations do not consume their original value pools");
                }
                document.track_block = std::move(block);
                document.capabilities.track_block = true;
            }
            BlendShapeAnimation secondary;
            if (!read_blend_shape_animation(memory, header_at, secondary, failure, stop)) {
                return false;
            }
            snapshot.secondary_identifiers = secondary.identifier_bytes;
            snapshot.secondary_values = secondary.sample_bytes;
            if (secondary.declared_weights) {
                const auto count = std::size_t(secondary.declared_weights);
                if (secondary.identifiers.size() != count ||
                    secondary.samples.size() != (std::size_t(secondary.last_frame) + 1) * count) {
                    failure = {"missing_animation_blend_shape_values",
                        "FF24 declares blendshape source weights without complete original identities and frame values"};
                    return false;
                }
                asset::AnimBlendShapeWeights weights;
                for (std::size_t channel = 0; channel < count; ++channel) {
                    weights.identifiers.push_back(std::format("{:08x}", secondary.identifiers[channel]));
                    asset::AnimU16Scaled value;
                    value.scale = std::bit_cast<float>(0x39a00140u);
                    value.bias = -10.f;
                    for (std::uint32_t frame = 0; frame <= secondary.last_frame; ++frame) {
                        if ((frame & 0xfff) == 0 && stop.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        value.track.frames.push_back(frame);
                        value.track.values.push_back(secondary.samples[std::size_t(frame) * count + channel]);
                    }
                    weights.values.entries.emplace_back(std::move(value));
                }
                xanim_wire::BlendShapeSnapshot original{
                    secondary.header, secondary.identifier_bytes, secondary.sample_bytes};
                Bytes encoded;
                if (const auto error = glz::write_cbor(original, encoded)) {
                    failure = {"invalid_content", glz::format_error(error, encoded)};
                    return false;
                }
                weights.payload = {"native", "ff24.animation-blendshape-weights", 1, std::move(encoded)};
                document.blend_shape_weights = std::move(weights);
            }
            ByteSpan values;
            std::uint16_t channel_count, curve_count;
            if (!model_geometry::u16(header, root.at("channel_count"), channel_count, failure) ||
                !model_geometry::u16(header, root.at("mapping_count"), curve_count, failure) ||
                !array(memory,
                    header_at + root.at("channel_mappings"),
                    std::size_t(channel_count) * curve_count * 2,
                    values,
                    failure,
                    false)) {
                return false;
            }
            snapshot.channel_mappings.assign(values.begin(), values.end());
            return true;
        }
    }

    bool read_model_scalar_channels(const serialization::Memory &memory,
        std::size_t model_header,
        ModelScalarChannels &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        std::optional<std::size_t> descriptor;
        if (!memory.resolve(model_header + 0xe0, 40, descriptor, failure)) {
            return false;
        }
        ModelScalarChannels result;
        if (!descriptor) {
            output = std::move(result);
            return true;
        }
        ByteSpan header;
        if (!memory.bytes(*descriptor, 40, header, failure) ||
            !model_geometry::u16(header, 2, result.columns, failure)) {
            return false;
        }
        result.present = true;
        result.header.assign(header.begin(), header.end());
        const auto rows = std::size_t(header[0]);
        const auto read_array = [&](std::size_t offset, std::size_t count, Bytes &bytes, bool &present) {
            std::optional<std::size_t> data;
            if (!memory.resolve(*descriptor + offset, count * 4, data, failure)) {
                return false;
            }
            present = data.has_value();
            if (!data) {
                if (count) {
                    failure = {"missing_model_scalar_channels",
                        std::format(
                            "FF24 model scalar descriptor+{} declares {} values with a null data slot", offset, count)};
                    return false;
                }
                return true;
            }
            ByteSpan source;
            if (!memory.bytes(*data, count * 4, source, failure)) {
                return false;
            }
            bytes.assign(source.begin(), source.end());
            return true;
        };
        if (!read_array(8, rows, result.identifier_bytes, result.identifiers_present) ||
            !read_array(16, rows, result.value_bytes, result.values_present) ||
            !read_array(24, rows * result.columns, result.matrix_bytes, result.matrix_present)) {
            return false;
        }
        for (std::size_t index = 0; index < rows; ++index) {
            std::uint32_t identifier;
            std::uint32_t value;
            if (!u32(result.identifier_bytes, index * 4, identifier, failure) ||
                !u32(result.value_bytes, index * 4, value, failure)) {
                return false;
            }
            result.identifiers.push_back(identifier);
            result.value_words.push_back(value);
        }
        for (std::size_t index = 0; index < rows * result.columns; ++index) {
            if ((index & 0xfff) == 0 && stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::uint32_t value;
            if (!u32(result.matrix_bytes, index * 4, value, failure)) {
                return false;
            }
            result.matrix_words.push_back(value);
        }
        output = std::move(result);
        return true;
    }
    bool animation(const serialization::Memory &memory,
        std::size_t header_at,
        const StreamReader &read_stream,
        asset::AnimationData &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        ByteSpan header;
        const auto &layouts = memory.animation_layout();
        const auto &root = layouts.root;
        const auto &stream_layout = layouts.stream;
        if (!memory.bytes(header_at, root.size, header, failure)) {
            return false;
        }
        asset::AnimationData result;
        auto &document = result.animation;
        std::uint64_t key;
        std::uint16_t frames, bones;
        if (!u64(header, root.at("registered_asset_key"), key, failure) ||
            !model_geometry::u16(header, root.at("numframes"), frames, failure) ||
            !model_geometry::u16(header, root.count_at("bone_identifiers"), bones, failure) ||
            !model_geometry::f32(header, root.at("framerate"), document.framerate, failure) ||
            !model_geometry::f32(header, root.at("seconds_reciprocal"), document.seconds_reciprocal, failure)) {
            return false;
        }
        if (key >> 63) {
            failure = {"missing_dependency",
                std::format(
                    "FF24 XAnim {:016x} is a native placeholder; decoding requires its frozen real definition", key)};
            return false;
        }
        result.logical_key = std::format("{:016x}", key);
        document.logical_key = result.logical_key;
        document.numframes = frames;
        document.frame_domain = asset::AnimFrameDomain::inclusive_last_frame;
        document.translation_space = asset::AnimTranslationSpace::base_relative_offset;
        Snapshot snapshot;
        snapshot.header.assign(header.begin(), header.end());
        ByteSpan identifiers;
        if (!array(memory, header_at + root.at("bone_identifiers"), std::size_t(bones) * 4, identifiers, failure)) {
            return false;
        }
        for (std::size_t index = 0; index < bones; ++index) {
            std::uint32_t identity;
            if (!u32(identifiers, index * 4, identity, failure)) {
                return false;
            }
            document.bone_identifiers.push_back(std::format("{:08x}", identity));
        }
        if (!notifications(memory, header_at, header, document, failure) ||
            !root_motion(memory, header_at, document, failure) ||
            !value_tracks(memory, header_at, header, document, snapshot, failure, stop)) {
            return false;
        }
        const auto chunk_count = std::size_t(header[root.count_at("stream_records")]);
        document.capabilities.stream_count = static_cast<std::uint32_t>(chunk_count);
        // 这里只发布原始通道与来源；不由文件布局声明游戏运行时播放能力。
        for (const auto &event : document.events) {
            if (std::ranges::find(document.capabilities.event_classes, event.classification) ==
                document.capabilities.event_classes.end()) {
                document.capabilities.event_classes.push_back(event.classification);
            }
        }
        ByteSpan wrappers;
        std::optional<std::size_t> wrappers_at;
        if (!array(
                memory, header_at + root.at("stream_records"), chunk_count * stream_layout.size, wrappers, failure) ||
            !memory.resolve(
                header_at + root.at("stream_records"), chunk_count * stream_layout.size, wrappers_at, failure)) {
            return false;
        }
        snapshot.stream_wrappers.assign(wrappers.begin(), wrappers.end());
        const bool external = (header[root.at("stream_flags")] & layouts.external_mask) != 0;
        const auto key_at = stream_layout.at(external ? "resource_key" : "resident_bytes");
        const auto size_at = external ? stream_layout.at("word_08") : stream_layout.count_at("resident_bytes");
        std::vector<Bytes> bodies(chunk_count);
        snapshot.stream_sources.resize(chunk_count, "not-consumed");
        for (std::size_t index = 0; index < chunk_count; ++index) {
            std::uint64_t source_key;
            std::uint32_t size;
            if (!u64(wrappers, index * stream_layout.size + key_at, source_key, failure) ||
                !u32(wrappers, index * stream_layout.size + size_at, size, failure)) {
                return false;
            }
            asset::AnimStream stream;
            stream.identifier = std::format("{:016x}", source_key);
            stream.size = size;
            stream.required = false;
            document.streams.push_back(std::move(stream));
        }
        const auto load_chunk = [&](std::size_t index, diagnostics::Failure &stream_failure) {
            if (stop.stop_requested()) {
                stream_failure = diagnostics::cancellation_failure();
                return false;
            }
            auto &stream = document.streams[index];
            if (stream.loaded) {
                return true;
            }
            std::uint64_t source_key;
            std::uint32_t size;
            if (!u64(wrappers, index * stream_layout.size + key_at, source_key, stream_failure) ||
                !u32(wrappers, index * stream_layout.size + size_at, size, stream_failure)) {
                return false;
            }
            std::string physical;
            if (external) {
                if (!source_key) {
                    stream_failure = {
                        "missing_stream", std::format("FF24 required header+0xc8[{}] is a null resource slot", index)};
                } else {
                    StreamData loaded;
                    stream.loaded = read_stream(source_key, size, loaded, stream_failure);
                    if (stream.loaded) {
                        bodies[index] = std::move(loaded.bytes);
                        physical = std::move(loaded.source);
                        if (bodies[index].size() != size) {
                            document.capabilities.unsupported.push_back({"external_wrapper_word08_semantics",
                                "FF24 external wrapper+8 differs from the native index decoded size; its original word is preserved without interpreting it as a payload extent"});
                        }
                        stream.size = static_cast<std::uint32_t>(bodies[index].size());
                    }
                }
            } else {
                ByteSpan resident;
                stream.loaded =
                    array(memory, *wrappers_at + index * stream_layout.size + key_at, size, resident, stream_failure);
                if (stream.loaded) {
                    bodies[index].assign(resident.begin(), resident.end());
                    physical = "resident";
                }
            }
            if (!stream.loaded) {
                stream.diagnostic = asset::DataDiagnostic{stream_failure.code, stream_failure.message};
                return false;
            }
            snapshot.stream_sources[index] = std::move(physical);
            return true;
        };
        bool metadata_available = true;
        if (!bodies.empty()) {
            std::uint32_t byte_count;
            std::uint16_t short_count, int_count;
            if (!u32(header, root.at("byte_pool_count"), byte_count, failure) ||
                !model_geometry::u16(header, root.at("short_pool_count"), short_count, failure) ||
                !model_geometry::u16(header, root.at("int_pool_count"), int_count, failure)) {
                return false;
            }
            document.streams[0].required = bones || byte_count || short_count || int_count;
            diagnostics::Failure stream_failure;
            if (document.streams[0].required && !load_chunk(0, stream_failure)) {
                if (stream_failure.kind == diagnostics::FailureKind::cancelled ||
                    stream_failure.code == "source_changed") {
                    failure = std::move(stream_failure);
                    return false;
                }
                document.diagnostics.push_back({stream_failure.code, stream_failure.message});
                metadata_available = false;
            }
        }
        if (metadata_available && !bodies.empty()) {
            std::uint32_t index_count;
            ByteSpan indices;
            if (!u32(header, root.count_at("frame_indices"), index_count, failure) ||
                !array(memory,
                    header_at + root.at("frame_indices"),
                    std::size_t(index_count) * layouts.frame_width(frames),
                    indices,
                    failure)) {
                return false;
            }
            if (layouts.frame_width(frames) == 1 && index_count) {
                document.diagnostics.push_back({"animation_index_variant_unverified",
                    "FF24 nonempty serialized header+0x10 u8 consumer is unverified"});
            } else {
                std::vector<Series> series;
                if (!metadata(layouts, header, bodies.front(), indices, document, series, snapshot, failure) ||
                    !components(memory, header_at, header, bodies, series, document, load_chunk, failure, stop)) {
                    return false;
                }
            }
        } else if (metadata_available && bones) {
            document.diagnostics.push_back(
                {"missing_stream", "FF24 XAnim declares bone channels without any component stream"});
        }
        Bytes wire;
        if (const auto error = glz::write_cbor(snapshot, wire)) {
            failure = {"invalid_content", glz::format_error(error, wire)};
            return false;
        }
        document.payload = {"native", "ff24.animation", 1, std::move(wire)};
        if (!result.validate(failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
}
