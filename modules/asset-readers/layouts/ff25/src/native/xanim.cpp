#include <format>
#include <qcodex/localization/message.hpp>
#include "xanim_internal.hpp"
#include "../name_exchange_rules.hpp"
#include <algorithm>
#include <map>

namespace qcodex::asset_readers::ff25::native::xanim {
    bool header_layout(fastfile::ByteSpan bytes, std::size_t &shift, diagnostics::Failure &failure) {
        if (bytes.size() != 144) {
            failure = {"invalid_content", "Animation root must contain its complete 144-byte layout"};
            return false;
        }
        const Reader reader{bytes};
        // MP 的原 AF46B30 已独立证明 +18/+2a/+44；SP 保留 +14/+26/+40。
        // 根内两组通道均覆盖声明骨数，实际帧表和池范围在后续读取中继续核验。
        const auto matches_counts = [&](std::size_t offset) {
            std::uint32_t rotations = 0, translations = 0;
            for (std::size_t n = 0; n < 9; ++n) {
                const auto count = reader.get<std::uint16_t>(0x2c + offset + n * 2);
                if (n < 5) {
                    rotations += count;
                } else {
                    translations += count;
                }
            }
            const auto total = reader.get<std::uint16_t>(0x3e + offset);
            return rotations == total && translations == total;
        };
        const bool compact = matches_counts(0);
        const bool expanded = matches_counts(4);
        if (!compact && !expanded) {
            failure = {"animation_header_layout_invalid",
                "Animation rotation and translation groups do not match either declared bone count"};
            return false;
        }
        if (compact && expanded) {
            for (const auto &[at, size] :
                {std::pair{0x10u, 4u}, {0x14u, 4u}, {0x18u, 4u}, {0x1cu, 2u}, {0x26u, 2u}, {0x2cu, 18u}}) {
                if (!std::ranges::equal(bytes.subspan(at, size), bytes.subspan(at + 4, size))) {
                    failure = {"animation_header_layout_ambiguous",
                        "Animation scalar and channel fields match multiple distinct root layouts"};
                    return false;
                }
            }
        }
        shift = compact ? 0 : 4;
        return true;
    }
    namespace {
        bool header(Reader r, Header &operation_output, diagnostics::Failure &operation_failure) {
            if (!r.has(0, 0x5e)) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", localization::message("message.xanim.header_shorter_than0x5e")};
                return false;
            }
            Header h;
            std::size_t shift;
            if (!header_layout(r.bytes, shift, operation_failure)) {
                return false;
            }
            std::uint16_t read_1;
            if (!r.read<std::uint16_t>(0x26 + shift, read_1, operation_failure)) {
                return false;
            }
            h.nf = read_1;
            float read_2;
            if (!r.read<float>(0x14 + shift, read_2, operation_failure)) {
                return false;
            }
            h.fps = read_2;
            float read_3;
            if (!r.read<float>(0x18 + shift, read_3, operation_failure)) {
                return false;
            }
            h.reciprocal = read_3;
            std::uint16_t read_4;
            if (!r.read<std::uint16_t>(0x1c + shift, read_4, operation_failure)) {
                return false;
            }
            h.h1c = read_4;
            if (!r.read<std::uint32_t>(0x10 + shift, h.wide_frame_words, operation_failure)) {
                return false;
            }
            std::uint16_t read_6;
            if (!r.read<std::uint16_t>(0x50, read_6, operation_failure)) {
                return false;
            }
            h.identifiers = read_6;
            // MP 01F96501 / SP 01F6B561：根+0x52 只读取 descriptor+0x0a 的独立 u8。
            std::uint8_t read_7;
            if (!r.read<std::uint8_t>(0x52, read_7, operation_failure)) {
                return false;
            }
            h.streams = read_7;
            // 每类独立读取原生 u16 计数。
            for (std::size_t n = 0; n < 9; ++n) {
                std::uint16_t read_8;
                if (!r.read<std::uint16_t>(0x2c + shift + n * 2, read_8, operation_failure)) {
                    return false;
                }
                h.counts[n] = read_8;
            }
            operation_output = std::move(h);
            return true;
        }
        void curves(a::AnimDocument &out,
            const Header &h,
            const Walk &walk,
            const Frames &frames,
            const Pools &pools,
            const Region &region,
            const std::vector<std::uint64_t> &hashes) {
            const auto hash = [&](std::size_t n) -> std::optional<std::string> {
                return n < hashes.size() ? std::optional(std::format("{:016x}", hashes[n])) : std::nullopt;
            };
            std::size_t window = 0, translation = 0;
            for (std::size_t i = 0; i < walk.channels.size(); ++i) {
                const auto &e = walk.channels[i];
                a::AnimBoneCurves curve;
                curve.bone.ordinal = static_cast<std::uint32_t>(e.ordinal);
                if (e.cls <= 4) {
                    curve.bone.identifier =
                        hash(std::accumulate(h.counts.begin(), h.counts.begin() + e.cls, std::size_t(0)) + e.ordinal);
                } else if (e.bone) {
                    curve.bone.identifier = hash(*e.bone);
                }
                if (keyed(e.cls)) {
                    std::vector<std::pair<std::uint32_t, PoolValue>> merged;
                    if (i < pools.size() && pools[i]) {
                        for (std::size_t stream = 0; stream < frames[i].size(); ++stream) {
                            const auto &values = (*pools[i])[stream];
                            const auto &keys = frames[i][stream];
                            for (std::size_t n = 0; n < (std::min)(keys.size(), values.size()); ++n) {
                                merged.emplace_back(keys[n], values[n]);
                            }
                        }
                    }
                    std::stable_sort(merged.begin(), merged.end(), [](const auto &a, const auto &b) {
                        return a.first < b.first;
                    });
                    if (e.cls >= 5) {
                        // 原 0B9B7D69..0B9B7E50 直接执行 mins + scale * 插值后的无符号码值。
                        curve.translation_quantization = a::AnimTranslationQuantization::raw_components;
                        if (window < region.windows.size()) {
                            curve.trans_mins = region.windows[window].first;
                            curve.trans_scale = region.windows[window].second;
                        }
                        ++window;
                    }
                    if (e.cls == 1) {
                        a::AnimTrack<a::AnimI2> track;
                        for (const auto &[frame, value] : merged) {
                            track.frames.push_back(frame);
                            track.values.push_back(
                                {static_cast<std::int16_t>(value[0]), static_cast<std::int16_t>(value[1])});
                        }
                        curve.rotation = std::move(track);
                    } else if (e.cls == 2) {
                        a::AnimTrack<a::AnimI4> track;
                        for (const auto &[frame, value] : merged) {
                            track.frames.push_back(frame);
                            a::AnimI4 v;
                            for (std::size_t c = 0; c < 4; ++c) {
                                v[c] = static_cast<std::int16_t>(value[c]);
                            }
                            track.values.push_back(v);
                        }
                        curve.rotation = std::move(track);
                    } else if (e.cls == 5) {
                        a::AnimTrack<a::AnimI3> track;
                        for (const auto &[frame, value] : merged) {
                            track.frames.push_back(frame);
                            a::AnimI3 v;
                            for (std::size_t c = 0; c < 3; ++c) {
                                v[c] = static_cast<std::int16_t>(value[c]);
                            }
                            track.values.push_back(v);
                        }
                        curve.translation = std::move(track);
                    } else {
                        a::AnimTrack<a::AnimU3> track;
                        for (const auto &[frame, value] : merged) {
                            track.frames.push_back(frame);
                            a::AnimU3 v;
                            for (std::size_t c = 0; c < 3; ++c) {
                                v[c] = static_cast<std::uint16_t>(value[c]);
                            }
                            track.values.push_back(v);
                        }
                        curve.translation = std::move(track);
                    }
                } else if (e.cls == 3 && e.xy) {
                    curve.rotation = a::Vec2{float((*e.xy)[0]) / 32767.f, float((*e.xy)[1]) / 32767.f};
                } else if (e.cls == 4 && e.quaternion) {
                    curve.rotation = *e.quaternion;
                } else if (e.cls == 7) {
                    curve.translation =
                        translation < region.translations.size() ? region.translations[translation] : a::Vec3{};
                    ++translation;
                }
                out.curves.push_back(std::move(curve));
                out.curve_classes.push_back(static_cast<a::AnimCurveClass>(e.cls));
            }
        }
    } // namespace
    bool decode(std::string logical,
        Span bytes,
        std::span<const Input> inputs,
        a::AnimDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        a::AnimDocument out;
        out.logical_key = std::move(logical);
        out.translation_space = a::AnimTranslationSpace::base_relative_offset;
        Header h;
        Reader r{bytes};
        if (!header(r, h, operation_failure)) {
            return false;
        }
        out.numframes = h.nf;
        out.framerate = h.fps;
        out.seconds_reciprocal = h.reciprocal;
        out.capabilities.stream_count = static_cast<std::uint32_t>(inputs.size());
        std::vector<StreamSnapshot> streams;
        for (const auto &input : inputs) {
            a::AnimStream stream;
            stream.identifier = std::format("{:016x}", input.key);
            stream.size = input.size;
            stream.loaded = input.payload.has_value();
            if (!stream.loaded) {
                stream.diagnostic = a::DataDiagnostic{"missing_stream",
                    qcodex::localization::message(
                        "message.xanim.stream_payload_missing_key", {std::format("{:#018x}", input.key)})};
            }
            out.streams.push_back(std::move(stream));
            streams.push_back({input.flags, input.key});
        }
        AnimationSnapshot snapshot{h.counts, h.streams, std::nullopt, std::move(streams), std::nullopt};
        const auto finish = [&] {
            if (!store_snapshot(snapshot, "ff25.animation", out.payload, operation_failure)) {
                return false;
            }
            operation_output = std::move(out);
            return true;
        };
        if (!out.diagnostics.empty()) {
            return finish();
        }
        if (inputs.empty() || !inputs[0].payload) {
            diag(out.diagnostics,
                "missing_stream",
                qcodex::localization::message(
                    "message.xanim.stream0_payload_missing_curves_and_events_cannot_be_decoded"));
            return finish();
        }
        Reader s{*inputs[0].payload};
        if (s.bytes.size() < 0xa0) {
            diag(out.diagnostics,
                "invalid_header",
                qcodex::localization::message("message.xanim.stream0_payload_is_shorter_than_the_0xa0_slot_table"));
            return finish();
        }
        auto &d = out.diagnostics;
        if (h.nf && inputs.size() != h.streams) {
            diag(d,
                "stream_count_mismatch",
                qcodex::localization::message("message.xanim.stream_table_entry_count_differs_from_u8_0x52"));
        }
        const bool decodable = inputs.size() <= 4;
        if (!decodable) {
            diag(d,
                "stream_count_unsupported",
                qcodex::localization::message(
                    "message.xanim.stream_count_is_outside_the_verified_1_4_range_curve_layout_decoding_rejected"));
        }
        Walk walked;
        if (!walk(s, h, inputs.size(), d, walked, operation_failure, stop)) {
            return false;
        }
        Frames lists;
        if (!frames(s, h, walked, d, lists, operation_failure, stop)) {
            return false;
        }
        Pools values;
        if (decodable) {
            Pools decoded_pools;
            if (!pools(s, inputs, walked, d, decoded_pools, operation_failure, stop)) {
                return false;
            }
            values = std::move(decoded_pools);
        }
        Region region08;
        if (!region(s, h, d, region08, operation_failure)) {
            return false;
        }
        std::vector<a::AnimEvent> read_1;
        if (!events(s, h, d, read_1, operation_failure)) {
            return false;
        }
        out.events = std::move(read_1);
        std::optional<Track> track;
        if (!tracks(s, h, d, track, operation_failure, stop)) {
            return false;
        }
        if (decodable) {
            check_frames(s, h, walked, lists, d);
        }
        if (h.nf > 255) {
            std::size_t total = 0;
            for (const auto &channel : walked.channels) {
                if (channel.k && *channel.k >= 64) {
                    total += std::size_t(*channel.k) + 1;
                }
            }
            if (h.wide_frame_words != total) {
                diag(d,
                    "wide_table_u16_count",
                    qcodex::localization::message(
                        "message.xanim.record_header_0x10_broad_domain_table_u16_count_differs_from_k_1"));
            }
        }
        auto hashes = std::move(region08.hashes);
        if (!h.nf && !region08.explicit_hash_table) {
            if (!static_tail(s, h, walked, region08, d, hashes, operation_failure)) {
                return false;
            }
        }
        for (const auto hash : hashes) {
            out.bone_identifiers.push_back(std::format("{:016x}", hash));
        }
        out.identifiers.resize(h.identifiers);
        if (decodable) {
            curves(out, h, walked, lists, values, region08, hashes);
        }
        if (h.nf || !out.curves.empty()) {
            out.frame_domain = a::AnimFrameDomain::inclusive_last_frame;
        }
        if (track) {
            out.capabilities.track_block = true;
            out.capabilities.unsupported.push_back({"track_value_semantics",
                qcodex::localization::message(
                    "message.xanim.physical_meaning_of_per_bone_scalar_values_in_the_track_block_is_unverified")});
            out.track_block = std::move(track->shared);
            snapshot.track_block = std::move(track->native);
        }
        if (!out.events.empty()) {
            out.capabilities.unsupported.push_back({"event_consumption_semantics",
                qcodex::localization::message(
                    "message.xanim.event_triggering_and_traversal_consumption_belong_to_entity_vm_runtime_only_event_rows")});
        }
        for (const auto &event : out.events) {
            if (std::ranges::find(out.capabilities.event_classes, event.classification) ==
                out.capabilities.event_classes.end()) {
                out.capabilities.event_classes.push_back(event.classification);
            }
        }
        const auto debug_name = [](auto c) {
            switch (c) {
            case a::AnimEventClass::plain:
                return "Plain";
            case a::AnimEventClass::accompanied:
                return "Accompanied";
            case a::AnimEventClass::compound:
                return "Compound";
            case a::AnimEventClass::window_start:
                return "WindowStart";
            case a::AnimEventClass::window_end:
                return "WindowEnd";
            case a::AnimEventClass::bit7:
                return "Bit7";
            default:
                return "Unknown";
            }
        };
        std::ranges::sort(out.capabilities.event_classes, [&](auto a, auto b) {
            return std::string_view(debug_name(a)) < debug_name(b);
        });
        out.capabilities.playback_modes = {
            a::AnimPlaybackMode::additive, a::AnimPlaybackMode::lerp_to_target, a::AnimPlaybackMode::relative_rotation};
        const bool paged = std::ranges::any_of(walked.channels, [](const auto &c) {
            return c.k && *c.k >= 64;
        });
        snapshot.frame_domain = !h.nf ? "static_tail"
            : h.nf > 255         ? (paged ? (inputs.size() == 1 ? "wide_paged" : "wide_multistream") : "wide_inline")
            : inputs.size() == 1 ? "narrow"
                                 : "narrow_multistream";
        return finish();
    }
} // namespace qcodex::asset_readers::ff25::native::xanim

namespace qcodex::asset_readers::ff25::native {
    namespace {
        /** @brief FF25 AudioOneShot 使用参数束第一槽的 script string。声库名只用于缩小目录查询。 */
        asset::AnimAudioCue file_audio_cue(
            const asset::AnimDocument &animation, const asset::AnimEvent &event, const std::filesystem::path &source) {
            asset::AnimAudioCue result;
            if (!event.bundle || event.bundle->empty() ||
                event.bundle->front().kind != asset::AnimEventParam::Kind::name_ref) {
                return result;
            }
            const auto index = std::get<std::uint64_t>(event.bundle->front().value);
            if (index >= animation.identifiers.size() || !animation.identifiers[index]) {
                return result;
            }
            result.alias = *animation.identifiers[index];
            // 以 Kilo5 MP 两套原生 SoundBankTransient 的完整别名键复核过标准 FNV-1a64。
            result.alias_key = 0xcbf29ce484222325;
            for (const unsigned char byte : result.alias) {
                const auto lower = byte >= 'A' && byte <= 'Z' ? byte + ('a' - 'A') : byte;
                result.alias_key = (result.alias_key ^ lower) * 0x100000001b3;
            }
            constexpr std::string_view prefix = "wfoly_rex_";
            const std::string_view alias = result.alias;
            if (!alias.starts_with(prefix)) {
                return result;
            }
            const auto suffix = alias.substr(prefix.size());
            const auto side = suffix.substr(0, 3);
            if (!(suffix.starts_with("plr_") || suffix.starts_with("npc_"))) {
                return result;
            }
            const auto family = suffix.substr(4);
            const auto category_end = family.find('_');
            const auto weapon_end =
                category_end == std::string_view::npos ? std::string_view::npos : family.find('_', category_end + 1);
            if (category_end == 0 || weapon_end == std::string_view::npos || weapon_end <= category_end + 1) {
                return result;
            }
            const auto bank = std::format("weapon_rex_{}_{}.all", family.substr(0, weapon_end), side);
            result.bank_type = "native:25:58a04714";
            result.bank_name_key = std::format("{:016x}", name_exchange::asset_hash(bank) & fastfile::zone::name_mask);
            if (source.filename() == "global_shared_mp.ff") {
                result.companion_bank_source = "ingame_shared_mp.ff";
            }
            return result;
        }

        /** @brief 按名称数组本身的来源解释事件身份，保留原下标及未恢复文本的完整哈希。 */
        bool read_event_identifiers(const fastfile::PackageGraph &graph,
            fastfile::zone::View clip,
            asset::AnimDocument &animation,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (animation.identifiers.empty() || animation.events.empty()) {
                return true;
            }
            std::optional<fastfile::zone::View> table;
            if (!graph.resolve(clip, 0x48, table, failure)) {
                return false;
            }
            if (!table || table->size != animation.identifiers.size() * sizeof(std::uint32_t)) {
                animation.diagnostics.push_back({"event_identifier_table", "Animation name table has no complete source range"});
                return true;
            }
            const fastfile::LoadedZone *owner;
            if (!graph.origin(*table, owner, failure)) {
                return false;
            }
            const auto &sources = owner->session->storage().script_string_sources;
            std::vector<std::uint64_t> keys(animation.identifiers.size());
            for (std::size_t n = 0; n < keys.size(); ++n) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto original = sources.find({table->allocation, table->offset + n * sizeof(std::uint32_t)});
                if (original == sources.end() || !original->second) {
                    continue;
                }
                keys[n] = original->second;
                std::string text;
                if (diagnostics::Failure text_failure; graph.script_string(*owner, keys[n], text, text_failure)) {
                    animation.identifiers[n] = std::move(text);
                } else if (text_failure.code != "script_string_missing") {
                    failure = std::move(text_failure);
                    return false;
                }
            }
            for (auto &event : animation.events) {
                if (event.identifier_index < keys.size() && keys[event.identifier_index]) {
                    event.identifier = std::format("{:016x}", keys[event.identifier_index]);
                    if (keys[event.identifier_index] == 0x77dc16df888e9d3bull) {
                        event.audio = file_audio_cue(animation, event, owner->source.path);
                    }
                }
            }
            return true;
        }
    }
    bool read_animation(const fastfile::PackageGraph &graph,
        fastfile::zone::View view,
        std::uint64_t key,
        const StreamReader &extract,
        asset::AnimationData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        using namespace xanim;
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
        if (!graph.bytes(view, bytes, operation_failure)) {
            return false;
        }
        if (bytes.size() != 0x90) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.xanim.animation_body_size_does_not_match_the_contract")};
            return false;
        }
        Reader h{bytes};
        std::uint8_t count;
        if (!h.read<std::uint8_t>(0x52, count, operation_failure)) {
            return false;
        }
        std::vector<Input> inputs;
        if (count) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> table;
            if (!graph.resolve(view, 0x68, table, operation_failure)) {
                return false;
            }
            if (!table) {
                operation_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message("message.xanim.animation_lacks_its_declared_stream_table")};
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::ByteSpan stream_table_bytes;
            if (!graph.bytes(*table, stream_table_bytes, operation_failure)) {
                return false;
            }
            if (std::move(stream_table_bytes).size() != std::size_t(count) * 24) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.xanim.animation_stream_table_length_does_not_match_the_declaration")};
                return false;
            }

            // Like shader buffers, +8 is an external key OR resident span/flags.
            // 1E07020 consumes the span only when its high word is 0x80000000.
            // +20 is preserved metadata, not the resident flag used by that loader.
            for (std::size_t n = 0; n < count; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View row;
                if (!graph.subview(*table, n * 24, 24, row, operation_failure)) {
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_2;
                if (!graph.bytes(row, read_2, operation_failure)) {
                    return false;
                }
                Reader record{std::move(read_2)};
                Input input;
                std::uint64_t read_3;
                if (!record.read<std::uint64_t>(8, read_3, operation_failure)) {
                    return false;
                }
                input.key = read_3;
                std::uint32_t read_4;
                if (!record.read<std::uint32_t>(16, read_4, operation_failure)) {
                    return false;
                }
                input.size = read_4;
                std::uint32_t read_5;
                if (!record.read<std::uint32_t>(20, read_5, operation_failure)) {
                    return false;
                }
                input.flags = read_5;
                if (diagnostics::Failure loaded_failure; ![&]() -> bool {
                    if (input.size) {
                        if ((input.key >> 32) == 0x80000000u) {
                            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_1;
                            if (!graph.resolve(row, 0, read_1, loaded_failure)) {
                                return false;
                            }
                            if (const auto data = std::move(read_1)) {
                                qcodex::asset_readers::ff25::native::fastfile::ByteSpan value;
                                if (!graph.bytes(*data, value, loaded_failure)) {
                                    return false;
                                }
                                if (value.size() != input.size) {
                                    loaded_failure = diagnostics::Failure{"invalid_content",
                                        qcodex::localization::message(
                                            "message.xanim.resident_animation_stream_length_does_not_match_the_declaration")};
                                    return false;
                                }
                                input.payload = Bytes(value.begin(), value.end());
                            }

                        } else {
                            qcodex::asset_readers::ff25::native::StreamData read_2;
                            if (!extract(input.key, input.size, read_2, loaded_failure)) {
                                return false;
                            }
                            input.payload = std::move(read_2).bytes;
                        }
                    }
                    return true;
                }()) {
                    const auto &error = loaded_failure;
                    if (error.kind == diagnostics::FailureKind::cancelled ||
                        (error.code != "missing_stream" && error.code != "input_missing" &&
                            error.code != "missing_input")) {
                        operation_failure = diagnostics::Failure(error);
                        return false;
                    }
                }
                inputs.push_back(std::move(input));
            }
        }
        asset::AnimationData result;
        result.logical_key = std::format("{:016x}", key);
        a::AnimDocument read_6;
        if (!decode(result.logical_key, bytes, inputs, read_6, operation_failure, stop)) {
            return false;
        }
        if (!read_event_identifiers(graph, view, read_6, operation_failure, stop)) {
            return false;
        }
        result.animation = std::move(read_6);
        if (!result.validate(operation_failure)) {
            auto detail = localization::render(operation_failure.message) + "; asset_key=" + result.logical_key;
            std::map<std::pair<std::string, std::string>, std::size_t> occurrences;
            for (const auto &diagnostic : result.animation.diagnostics) {
                ++occurrences[{diagnostic.code, localization::render(diagnostic.message)}];
            }
            for (const auto &[diagnostic, occurrence_count] : occurrences) {
                detail += "\n" + diagnostic.first + ": " + diagnostic.second;
                if (occurrence_count > 1) {
                    detail += " (occurrences=" + std::to_string(occurrence_count) + ")";
                }
            }
            operation_failure.message = std::move(detail);
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
