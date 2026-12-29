#include "ebx.hpp"

#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <format>
#include <numeric>
#include <numbers>
#include <xmmintrin.h>

namespace qcodex::asset_readers::frostbite {
    namespace {
        using namespace asset;
        constexpr auto channel_type = "native:frostbite:ebx:13f189f898f6f165fbe542369fde8988";
        constexpr auto list_type = "native:frostbite:ebx:b409be3d61763b0e032fe8fc2db45b7a";
        constexpr auto definition_type = "native:frostbite:ebx:c8a3e4c2d21f785fc69904a4e87a5aea";
        constexpr auto rig_type = "native:frostbite:ebx:f19df0efda817ee66e55f06f5aec2b88";
        constexpr auto reloc_type = "native:frostbite:res:4088bf7e";

        float number(View bytes, size_t at) {
            return std::bit_cast<float>(little<uint32_t>(bytes, at));
        }

        /** @brief 以导入的文件与实例 GUID 对为键，保留定义内部的原序号。 */
        struct Dof {
            uint32_t kind;
            std::string name;
        };
        using Definitions = std::map<std::string, std::vector<Dof>>;

        bool imported(ContentRead &read,
            const AssetRef &parent,
            View pair,
            std::string_view type,
            std::string_view signature,
            Body &body,
            Ebx &e,
            size_t &at,
            diagnostics::Failure &failure) {
            if (!read.body(parent, type, hex_bytes(pair.first(16)), body, failure) || !e.parse(body.bytes, failure) ||
                !e.export_object(pair.last(16), at, failure)) {
                return false;
            }
            if (!std::ranges::equal(e.file_guid, pair.first(16)) || e.type(at) != type.substr(type.rfind(':') + 1) ||
                e.signature(at) != signature) {
                return unavailable_content(failure, "Frostbite animation import has an unmatched identity or layout");
            }
            return true;
        }

        bool definition(ContentRead &read,
            const AssetRef &parent,
            View pair,
            Definitions &definitions,
            diagnostics::Failure &failure) {
            auto [it, inserted] = definitions.try_emplace(hex_bytes(pair));
            if (!inserted) {
                return true;
            }
            Body body;
            Ebx e;
            size_t obj;
            View bytes;
            if (!imported(read, parent, pair, definition_type, "966ecb57", body, e, obj, failure) ||
                !e.array(obj + 40, 8, bytes, failure)) {
                return false;
            }
            if (bytes.size() < 32 || little<uint32_t>(bytes, 0) != 0) {
                return unavailable_content(failure, "Frostbite DOF definition requires a zero-based descriptor table");
            }
            const auto count = size_t{little<uint32_t>(bytes, 4)} + 1;
            const auto strings = little<uint32_t>(bytes, 16);
            const auto length = little<uint32_t>(bytes, 20);
            if (strings != 32 + 32 * count || !contains(bytes, strings, length)) {
                return invalid_content(failure, "Frostbite DOF descriptor or name table exceeds its packed array");
            }
            const auto names = bytes.subspan(strings, length);
            for (size_t i = 0; i < count; ++i) {
                const auto at = 32 + i * 32;
                const auto offset = little<uint32_t>(bytes, at + 12);
                if (offset >= length) {
                    return invalid_content(failure, "Frostbite DOF name exceeds its string table");
                }
                auto name = names.subspan(offset);
                const auto end = std::ranges::find(name, 0);
                if (end == name.begin() || end == name.end()) {
                    return invalid_content(failure, "Invalid Frostbite DOF name");
                }
                it->second.push_back({little<uint32_t>(bytes, at), std::string(name.begin(), end)});
            }
            return true;
        }

        /** @brief 沿原列表的定义与子列表两类边求闭包；不以列表顺序决定覆盖。 */
        bool collect(ContentRead &read,
            const AssetRef &parent,
            View pair,
            Definitions &definitions,
            std::set<std::string> &visited,
            std::set<std::string> &active,
            diagnostics::Failure &failure) {
            const auto key = hex_bytes(pair);
            if (active.size() >= 64 || !active.insert(key).second) {
                return invalid_content(failure, "Cyclic or excessive Frostbite DOF list nesting");
            }
            if (visited.insert(key).second) {
                Body body;
                Ebx e;
                size_t obj;
                if (!imported(read, parent, pair, list_type, "c8d2870b", body, e, obj, failure)) {
                    return false;
                }
                if (!contains(e.bytes.first(e.data_end), obj, 64) || little<uint64_t>(e.bytes, obj + 56) != 0) {
                    return unavailable_content(failure, "Extended Frostbite DOF list is unsupported");
                }
                for (size_t field : {40, 48}) {
                    View links;
                    if (!e.array(obj + field, 8, links, failure)) {
                        return false;
                    }
                    for (size_t i = 0; i < links.size(); i += 8) {
                        View target;
                        if (!e.external(links.data() - e.bytes.data() + i, target, failure)) {
                            return false;
                        }
                        if (field == 40) {
                            if (!definition(read, body.ref, target, definitions, failure)) {
                                return false;
                            }
                        } else if (!collect(read, body.ref, target, definitions, visited, active, failure)) {
                            return false;
                        }
                    }
                }
            }
            active.erase(key);
            return true;
        }

        /** @brief 用 Rig 的起始表关联原键，仅接受通道所引用的闭包内唯一描述符。 */
        bool channels(ContentRead &read,
            const Body &owner,
            const Ebx &source,
            size_t obj,
            std::vector<Dof> &result,
            diagnostics::Failure &failure) {
            View table, list, keys;
            Body body;
            Ebx e;
            size_t root;
            Definitions definitions;
            std::set<std::string> visited, active;
            if (!source.external(obj + 64, table, failure) || !source.external(obj + 72, list, failure) ||
                !imported(read, owner.ref, table, channel_type, "4d4d23bb", body, e, root, failure) ||
                !e.array(root + 40, 4, keys, failure) ||
                !collect(read, owner.ref, list, definitions, visited, active, failure)) {
                return false;
            }
            std::map<uint32_t, const Dof *> selected;
            for (size_t n = 0; n < keys.size(); n += 4) {
                selected.emplace(little<uint32_t>(keys, n), nullptr);
            }
            std::vector<catalog::CatalogEntry> rigs;
            if (!read.animation_rigs(rigs, failure)) {
                return false;
            }
            std::set<std::string> seen;
            for (const auto &entry : rigs) {
                if (!entry.ref.native_key || !seen.insert(*entry.ref.native_key).second) {
                    continue;
                }
                Body rig;
                Ebx r;
                if (!read.body(owner.ref, rig_type, *entry.ref.native_key, rig, failure) ||
                    !r.parse(rig.bytes, failure)) {
                    return false;
                }
                if (!r.exported_count || hex_bytes(r.file_guid) != *entry.ref.native_key) {
                    return invalid_content(failure, "Frostbite RigAsset has no matching exported root");
                }
                const auto at = r.object(0);
                if (r.signature(at) != "ed012ce9" ||
                    r.type(at) != std::string_view(rig_type).substr(std::string_view("native:frostbite:ebx:").size())) {
                    return unavailable_content(failure, "Unrecognized Frostbite RigAsset layout");
                }
                View refs, ids, starts;
                if (!r.array(at + 56, 8, refs, failure) || !r.array(at + 72, 4, ids, failure) ||
                    !r.array(at + 80, 4, starts, failure)) {
                    return false;
                }
                if (refs.size() / 8 != starts.size() / 4) {
                    return invalid_content(failure, "Frostbite RigAsset definition and start counts differ");
                }
                for (size_t n = 0; n < refs.size() / 8; ++n) {
                    View pair;
                    if (!r.external(refs.data() - r.bytes.data() + 8 * n, pair, failure)) {
                        return false;
                    }
                    const auto def = definitions.find(hex_bytes(pair));
                    if (def == definitions.end()) {
                        continue;
                    }
                    const auto start = little<uint32_t>(starts, n * 4);
                    if (!contains(ids, size_t{start} * 4, def->second.size() * 4)) {
                        return invalid_content(failure, "Frostbite RigAsset key range exceeds table");
                    }
                    for (size_t j = 0; j < def->second.size(); ++j) {
                        const auto key = little<uint32_t>(ids, (start + j) * 4);
                        auto target = selected.find(key);
                        if (target == selected.end()) {
                            continue;
                        }
                        const auto *dof = &def->second[j];
                        if (target->second && target->second != dof) {
                            return unavailable_content(
                                failure, "Ambiguous Frostbite animation channel in reachable DOF definitions");
                        }
                        target->second = dof;
                    }
                }
            }
            for (size_t n = 0; n < keys.size(); n += 4) {
                const auto key = little<uint32_t>(keys, n);
                const auto *dof = selected.at(key);
                if (!dof) {
                    return unavailable_content(failure,
                        std::format("Frostbite animation channel 0x{:08x} has no reachable RigAsset definition", key));
                }
                result.push_back(*dof);
            }
            return true;
        }

        /** @brief 对应 SkeletonAsset 原始关节键，按原名逐字节计算 FNV-1；不读取显示词库。 */
        uint32_t joint_key(std::string_view name) {
            uint32_t key = 2166136261u;
            for (unsigned char byte : name) {
                key = key * 16777619u ^ byte;
            }
            return key;
        }

        /** @brief 按物理顺序解包两组 Q/V/S。FRAM 只有恒定组，通道顺序与样本一致。 */
        bool grouped_tracks(const std::array<View, 5> &arrays,
            const std::array<size_t, 6> &counts,
            const std::vector<uint32_t> &times,
            const std::vector<Dof> &channels,
            AnimDocument &doc,
            std::stop_token stop,
            diagnostics::Failure &failure) {
            std::map<uint32_t, std::pair<std::string, uint32_t>> joints;
            std::set<std::pair<uint32_t, bool>> bound;
            size_t packed = 0;
            for (size_t group : {0, 3}) {
                const bool moving = group == 0;
                const auto values = arrays[moving ? 3 : 4];
                const size_t stride = (counts[group + 2] + counts[group + 1] + (counts[group] + 3) / 4) * 16;
                size_t base = 0;
                for (size_t kind : {2, 1, 0}) {
                    for (size_t n = 0; n < counts[group + kind]; ++n, ++packed, base += kind ? 16 : 4) {
                        if (stop.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        const auto channel = arrays[1].empty() ? packed : little<uint16_t>(arrays[1], 2 * packed);
                        if (channel >= channels.size() ||
                            (!arrays[2].empty() && little<uint16_t>(arrays[2], 2 * channel) != packed)) {
                            return invalid_content(failure, "Frostbite channel order and inverse disagree");
                        }
                        const auto &dof = channels[channel];
                        if (!kind) {
                            if (!doc.track_block) {
                                doc.track_block.emplace();
                            }
                            auto &entries = doc.track_block->entries;
                            doc.identifiers.push_back(dof.name);
                            if (!moving) {
                                const auto scalar = number(values, base);
                                if (!std::isfinite(scalar)) {
                                    return invalid_content(failure, "Invalid Frostbite scalar");
                                }
                                entries.emplace_back(AnimStaticFloat{scalar});
                            } else {
                                AnimTrack<float> scalar;
                                scalar.frames = times;
                                scalar.values.reserve(times.size());
                                for (size_t frame = 0; frame < times.size(); ++frame) {
                                    const auto value = number(values, base + frame * stride);
                                    if (!std::isfinite(value)) {
                                        return invalid_content(failure, "Invalid Frostbite scalar");
                                    }
                                    scalar.values.push_back(value);
                                }
                                entries.emplace_back(std::move(scalar));
                            }
                            continue;
                        }
                        const bool rotation = kind == 2;
                        if (dof.name.size() <= 2 || !dof.name.ends_with(rotation ? ".q" : ".t") ||
                            dof.kind != (rotation ? 14u : 0x7a2e5497u)) {
                            return unavailable_content(
                                failure, "Frostbite non-joint transform requires a distinct binding: " + dof.name);
                        }
                        const auto name = dof.name.substr(0, dof.name.size() - 2);
                        const auto key = joint_key(name);
                        auto [entry, inserted] = joints.try_emplace(key, name, static_cast<uint32_t>(joints.size()));
                        if (entry->second.first != name || !bound.emplace(key, rotation).second) {
                            return unavailable_content(failure, "Frostbite joint target is ambiguous");
                        }
                        if (inserted) {
                            doc.bone_identifiers.push_back(std::format("0x{:08x}", key));
                        }
                        auto &curve = doc.curves.emplace_back();
                        curve.bone.ordinal = entry->second.second;
                        curve.bone.identifier = doc.bone_identifiers[curve.bone.ordinal];
                        const auto value = [&](size_t frame) {
                            const auto at = base + frame * stride;
                            return Vec4{number(values, at),
                                number(values, at + 4),
                                number(values, at + 8),
                                number(values, at + 12)};
                        };
                        if (moving) {
                            AnimTrack<Vec4> track;
                            track.frames = times;
                            track.values.reserve(times.size());
                            for (size_t frame = 0; frame < times.size(); ++frame) {
                                track.values.push_back(value(frame));
                            }
                            if (rotation) {
                                curve.rotation = std::move(track);
                                doc.curve_classes.push_back(AnimCurveClass::rot3d_anim);
                            } else {
                                curve.translation = std::move(track);
                                doc.curve_classes.push_back(AnimCurveClass::trans_float);
                            }
                        } else if (rotation) {
                            curve.rotation = value(0);
                            doc.curve_classes.push_back(AnimCurveClass::rot3d_static);
                        } else {
                            curve.translation = AnimTrack<Vec4>{{0}, {value(0)}};
                            doc.curve_classes.push_back(AnimCurveClass::trans_float);
                        }
                    }
                }
            }
            doc.capabilities.track_block = doc.track_block.has_value();
            if (doc.track_block) {
                doc.capabilities.unsupported.push_back(
                    {"scalar_application", "Frostbite scalar DOFs are retained without controller evaluation"});
            }
            return true;
        }

        /** @brief 8 点逆变换的标量基。相位使用单精度 π 后按双精度求余弦。
         * @note 指令 8a2a78 所取的广播基在两个相位与该公式相差一 ULP。
         */
        const std::array<std::array<float, 8>, 8> &dct_basis() {
            static const auto basis = [] {
                std::array<std::array<float, 8>, 8> result{};
                for (size_t row = 0; row < 8; ++row) {
                    result[row][0] = .25f;
                    for (size_t frequency = 1; frequency < 8; ++frequency) {
                        const auto phase = (2 * row + 1) * frequency;
                        const auto angle = double(phase) * double(std::numbers::pi_v<float>) / 16.0;
                        float value = static_cast<float>(.5 * std::cos(angle));
                        if (phase == 9 || phase == 105) {
                            value = std::nextafter(value, 0.f);
                        }
                        result[row][frequency] = value;
                    }
                }
                return result;
            }();
            return basis;
        }

        /** @brief 每个频率的四个有符号系数各有独立位宽。DC 基值按 16 位加法回绕。 */
        struct Spectrum {
            std::array<uint16_t, 4> dc;
            std::array<std::array<uint8_t, 4>, 8> widths{};
            uint8_t frequencies;
        };

        bool dct_tracks(View object,
            const Body &resource,
            const std::vector<Dof> &channels,
            AnimDocument &doc,
            std::stop_token stop,
            diagnostics::Failure &failure) {
            const View b = resource.bytes;
            Bytes metadata;
            if (!decode_resmeta(resource.location.metadata, metadata, failure)) {
                return false;
            }
            if (metadata.size() != 16 || b.size() < 40 || little<uint32_t>(metadata, 0) != b.size() - 8 ||
                little<uint32_t>(metadata, 4) != 8 || little<uint32_t>(b, b.size() - 8) != 4 ||
                little<uint32_t>(b, b.size() - 4) != 16 || little<uint64_t>(b, 4) != 32) {
                return invalid_content(failure, "Frostbite DCT header and relocation directory disagree");
            }
            const auto explicit_count = little<uint32_t>(b, 0);
            const auto at = 32 + size_t{explicit_count} * 2;
            const auto length = little<uint32_t>(b, 12);
            if (little<uint64_t>(b, 16) != at || length < 12 || ((at + length + 15) & ~size_t{15}) != b.size() - 8) {
                return invalid_content(failure, "Frostbite DCT payload does not fit the resource");
            }
            const auto data = b.subspan(at, length);
            const size_t samples = little<uint16_t>(data, 0);
            const size_t rotations = little<uint16_t>(data, 2);
            const size_t vectors = little<uint16_t>(data, 4);
            const size_t packs = little<uint16_t>(data, 6);
            const auto divisor = little<uint16_t>(data, 8);
            const auto max_width = data[11];
            const size_t scalars = little<uint16_t>(object, 98);
            const auto records = rotations + vectors + packs;
            if (!samples || !divisor || samples != (explicit_count ? explicit_count : doc.sample_count()) || !records ||
                !contains(data, 12, records) || rotations != little<uint32_t>(object, 100) ||
                vectors != little<uint16_t>(object, 96) || vectors != little<uint16_t>(object, 104) ||
                packs != little<uint16_t>(object, 106) || packs != (scalars + 3) / 4 ||
                rotations + vectors + scalars != channels.size()) {
                return invalid_content(failure, "Frostbite DCT record counts disagree with the clip or DOF table");
            }
            if (data[10] || max_width > 16 || records * samples > UINT32_MAX / sizeof(Vec4)) {
                return unavailable_content(
                    failure, "Unsupported Frostbite DCT frequency gain, coefficient width or sample extent");
            }
            std::vector<uint32_t> times;
            for (size_t i = 0; i < samples; ++i) {
                const auto t = explicit_count ? little<uint16_t>(b, 32 + 2 * i) : static_cast<uint32_t>(i);
                if ((!i && t != 0) || (i && t <= times.back())) {
                    return invalid_content(failure, "Invalid Frostbite DCT time keys");
                }
                times.push_back(t);
            }
            if (times.back() != doc.numframes) {
                return invalid_content(failure, "Frostbite DCT time keys do not cover the original clip");
            }
            std::vector<Spectrum> descriptors(records);
            size_t cursor = (13 + records) & ~size_t{1};
            size_t full_bits = 0, dc_bits = 0;
            for (size_t i = 0; i < records; ++i) {
                auto &s = descriptors[i];
                s.frequencies = data[12 + i] >> 4;
                if (s.frequencies > 8 || (data[12 + i] & 15) || !contains(data, cursor, 8 + 2 * s.frequencies)) {
                    return invalid_content(failure, "Invalid Frostbite DCT frequency descriptor");
                }
                for (size_t c = 0; c < 4; ++c) {
                    s.dc[c] = little<uint16_t>(data, cursor + 2 * c);
                }
                cursor += 8;
                for (size_t f = 0; f < s.frequencies; ++f) {
                    const auto widths = little<uint16_t>(data, cursor);
                    cursor += 2;
                    for (size_t c = 0; c < 4; ++c) {
                        const auto nibble = static_cast<uint8_t>((widths >> (12 - 4 * c)) & 15);
                        const auto width = nibble == 15 ? max_width : nibble;
                        s.widths[f][c] = width;
                        full_bits += width;
                        if (!f) {
                            dc_bits += width;
                        }
                    }
                }
            }
            const auto bits = ((samples + 7) / 8) * full_bits - dc_bits;
            const auto stored = (std::max)(size_t{1}, (bits + 127) / 128) * 16 + 16;
            if (cursor + stored != data.size()) {
                return invalid_content(failure, "Frostbite DCT bit count does not match the stored extent");
            }
            const auto stream = data.subspan(cursor);
            if ((bits % 8 && (stream[bits / 8] >> (bits % 8))) ||
                std::ranges::any_of(stream.subspan((bits + 7) / 8), [](uint8_t v) {
                return v != 0;
            })) {
                return invalid_content(failure, "Frostbite DCT stream has nonzero trailing bits");
            }
            auto basis = dct_basis();
            const auto scale = 1.f / static_cast<float>(divisor);
            for (auto &row : basis) {
                for (auto &weight : row) {
                    weight *= scale;
                }
            }
            std::vector<Vec4> decoded(samples * records);
            size_t bit = 0;
            for (size_t block = 0; block < samples; block += 8) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                for (size_t i = 0; i < records; ++i) {
                    const auto &s = descriptors[i];
                    std::array<std::array<uint16_t, 4>, 8> words{};
                    // 首块没有 DC 差值。16 字节尾区允许在最后一个逻辑位读取 32 位窗口。
                    for (size_t f = block ? 0 : 1; f < s.frequencies; ++f) {
                        for (size_t c = 0; c < 4; ++c) {
                            const auto width = s.widths[f][c];
                            if (!width) {
                                continue;
                            }
                            const auto raw = (little<uint32_t>(stream, bit / 8) >> (bit % 8)) & ((1u << width) - 1);
                            const auto sign = 1u << (width - 1);
                            words[f][c] = static_cast<uint16_t>((raw ^ sign) - sign);
                            bit += width;
                        }
                    }
                    std::array<Vec4, 8> coeff;
                    for (size_t c = 0; c < 4; ++c) {
                        words[0][c] += s.dc[c];
                    }
                    for (size_t f = 0; f < 8; ++f) {
                        for (size_t c = 0; c < 4; ++c) {
                            coeff[f][c] = static_cast<float>(std::bit_cast<int16_t>(words[f][c]));
                        }
                    }
                    const auto term = [&](size_t sample, size_t f) {
                        return _mm_mul_ps(_mm_loadu_ps(coeff[f].data()), _mm_set1_ps(basis[sample][f]));
                    };
                    for (size_t j = 0; j < 8 && block + j < samples; ++j) {
                        auto value = _mm_add_ps(term(j, 0), term(j, 1));
                        for (size_t f = 2; f < 8; ++f) {
                            value = _mm_add_ps(value, term(j, f));
                        }
                        if (i < rotations) {
                            Vec4 v;
                            _mm_storeu_ps(v.data(), _mm_mul_ps(value, value));
                            const auto norm =
                                i < rotations / 4 * 4 ? ((v[1] + v[0]) + v[2]) + v[3] : (v[1] + v[0]) + (v[3] + v[2]);
                            if (!(norm > 0) || !std::isfinite(norm)) {
                                return invalid_content(failure, "Frostbite DCT rotation is degenerate");
                            }
                            value = _mm_mul_ps(value, _mm_rsqrt_ps(_mm_set1_ps(norm)));
                        }
                        _mm_storeu_ps(decoded[(block + j) * records + i].data(), value);
                    }
                }
            }
            if (bit != bits) {
                return invalid_content(failure, "Frostbite DCT coefficient stream was not fully consumed");
            }
            std::array<View, 5> arrays{};
            arrays[3] = View(reinterpret_cast<const uint8_t *>(decoded.data()), decoded.size() * sizeof(Vec4));
            return grouped_tracks(arrays, {scalars, vectors, rotations, 0, 0, 0}, times, channels, doc, stop, failure);
        }

        /** @brief 附加校正曲线的分量为展开后的四分量物理槽，时长以八采样块计。 */
        struct Correction {
            size_t component;
            std::vector<float> points;
            std::vector<size_t> lengths;

            void add(float *samples, size_t stride, size_t first, size_t skip, size_t count) const {
                size_t n = 0;
                while (n < lengths.size() && first >= lengths[n]) {
                    first -= lengths[n++];
                }
                const float step = n == lengths.size() ? 0.f : (points[n + 1] - points[n]) / float(lengths[n]);
                float value = points[n] + float(first) * step;
                for (size_t k = 0; k < skip + count; ++k) {
                    if (k >= skip) {
                        samples[(k - skip) * stride + component] += value;
                    }
                    value += step;
                }
            }
        };

        bool corrections(
            View bytes, size_t base, size_t components, bool vectors, float scale, std::vector<Correction> &out) {
            if (bytes.empty()) {
                return true;
            }
            size_t at = 1, component = 0;
            for (size_t i = 0; i < bytes.front(); ++i) {
                if (!contains(bytes, at, 2)) {
                    return false;
                }
                component += bytes[at++];
                const size_t points = bytes[at++];
                if (!points || component >= components || (vectors && component % 4 == 3) ||
                    !contains(bytes, at, 2 * points - 1)) {
                    return false;
                }
                auto &c = out.emplace_back();
                c.component = base + component;
                for (size_t n = 0; n < points; ++n) {
                    c.points.push_back(float(std::bit_cast<int8_t>(bytes[at++])) * (scale * (1.f / 127.f)));
                    if (n + 1 < points) {
                        if (!bytes[at]) {
                            return false;
                        }
                        c.lengths.push_back(8 * size_t{bytes[at++]});
                    }
                }
            }
            return at == bytes.size();
        }

        /** @brief VBR 的单精度相位基和偏置由 83fc53..840069 的直线算术确定。 */
        const auto &vbr_basis() {
            static const auto basis = [] {
                std::array<std::array<float, 8>, 8> result{};
                for (size_t j = 0; j < 8; ++j) {
                    result[j][0] = .125f;
                    for (size_t k = 1; k < 8; ++k) {
                        const auto phase = (2 * j + 1) * k;
                        const float angle = float(phase) * (std::numbers::pi_v<float> / 16.f);
                        float weight = static_cast<float>(std::cos(double(angle)) * .25);
                        // 保留源变换系数相对标准余弦的末位差。
                        if (phase == 25 || phase == 42 || phase == 105) {
                            weight = std::nextafter(weight, -1.f);
                        }
                        if (phase == 54 || phase == 55 || phase == 39 || phase == 90) {
                            weight = std::nextafter(weight, 1.f);
                        }
                        result[j][k] = weight;
                    }
                }
                return result;
            }();
            return basis;
        }

        bool vbr_tracks(View object,
            const Body &resource,
            const std::vector<Dof> &channels,
            AnimDocument &doc,
            std::stop_token stop,
            diagnostics::Failure &failure) {
            const View bytes = resource.bytes;
            Bytes metadata;
            if (!decode_resmeta(resource.location.metadata, metadata, failure)) {
                return false;
            }
            if (metadata.size() != 16 || bytes.size() < 60 || little<uint32_t>(metadata, 0) != bytes.size() - 12 ||
                little<uint32_t>(metadata, 4) != 12) {
                return invalid_content(failure, "Frostbite VBR relocation table does not fit");
            }
            std::array<View, 3> tables;
            size_t pos = 48;
            for (size_t n = 0; n < 3; ++n) {
                const auto length = size_t{little<uint32_t>(bytes, n * 12)} * (4 >> n);
                if (little<uint32_t>(bytes, bytes.size() - 12 + 4 * n) != n * 12 + 4 ||
                    little<uint64_t>(bytes, n * 12 + 4) != pos ||
                    !contains(bytes.first(bytes.size() - 12), pos, length)) {
                    return invalid_content(failure, "Invalid Frostbite VBR relocation");
                }
                tables[n] = bytes.subspan(pos, length);
                pos += length;
            }
            const auto field = [&](size_t offset) -> size_t {
                return little<uint16_t>(object, offset);
            };
            const auto [palette, sizes, data] = tables;
            const auto q = field(140), v = field(142), s = field(144), cq = field(146), cv = field(148),
                       cs = field(150);
            const auto key_count = field(154), colors = field(158), flags = field(164);
            const auto stride = 4 * (q + v + (s + 3) / 4);
            const auto constant_stride = 4 * (cq + cv + (cs + 3) / 4);
            const auto components = 4 * q + 3 * v + s;
            const auto index_size = colors > 256 ? 2u : 1u;
            if ((flags & ~0x186u) || !(flags & 4)) {
                return unavailable_content(failure, "Unsupported Frostbite VBR storage flags");
            }
            if (!key_count || !components || ((pos + 15) & ~size_t{15}) != bytes.size() - 12 ||
                colors != palette.size() / 4 || sizes.size() / 2 != (key_count + 7) / 8 ||
                channels.size() != q + v + s + cq + cv + cs || stride * key_count > UINT32_MAX / 4) {
                return invalid_content(failure, "Frostbite VBR block, sample or channel counts disagree");
            }
            std::array<View, 6> sections;
            pos = 0;
            const size_t lengths[] = {
                field(152), (4 * cq + 3 * cv + cs) * index_size, field(156), components * 4, field(160), field(162)};
            for (size_t n = 0; n < sections.size(); ++n) {
                if (!contains(data, pos, lengths[n])) {
                    return invalid_content(failure, "Truncated Frostbite VBR section");
                }
                sections[n] = data.subspan(pos, lengths[n]);
                pos += lengths[n];
            }
            const auto [keys, indices, runs, widths, vector_curve, scalar_curve] = sections;
            std::vector<uint32_t> times;
            if (flags & 2) {
                if (!keys.empty() || doc.sample_count() != key_count) {
                    return invalid_content(failure, "Invalid Frostbite VBR dense frame count");
                }
                times.resize(key_count);
                std::iota(times.begin(), times.end(), 0u);
            } else {
                uint32_t time = 0;
                bool stored = true;
                for (size_t at = 0; at < keys.size();) {
                    unsigned length = keys[at++];
                    if (length & 128) {
                        if (at == keys.size()) {
                            return invalid_content(failure, "Truncated Frostbite VBR time run");
                        }
                        length = ((length & 127) << 8) | keys[at++];
                    }
                    if (stored) {
                        if (times.size() + length > key_count) {
                            return invalid_content(failure, "Frostbite VBR time run exceeds key count");
                        }
                        for (unsigned n = 0; n < length; ++n) {
                            times.push_back(time + n);
                        }
                    }
                    time += length;
                    stored = !stored;
                }
                if (times.size() != key_count || times.front() != 0 || times.back() != doc.numframes) {
                    return invalid_content(failure, "Frostbite VBR sparse frame range differs");
                }
            }
            std::vector<Dof> order;
            size_t cursor = 0;
            for (size_t group : {0, 1}) {
                cursor = 0;
                for (size_t i = 0; i < runs.size(); ++i) {
                    const auto end = cursor + runs[i];
                    if (end > channels.size()) {
                        return invalid_content(failure, "Invalid Frostbite VBR channel run");
                    }
                    if (i % 2 == group) {
                        order.insert(order.end(), channels.begin() + cursor, channels.begin() + end);
                    }
                    cursor = end;
                }
                if (order.size() != (group ? channels.size() : q + v + s)) {
                    return invalid_content(failure, "Frostbite VBR channel groups disagree");
                }
            }
            std::array<float, 4> lows, ranges;
            for (size_t i = 0; i < 4; ++i) {
                lows[i] = number(object, 96 + 4 * i);
                ranges[i] = number(object, 112 + 4 * i) - lows[i];
            }
            std::vector<float> constants(constant_stride), samples(key_count * stride);
            for (size_t i = 0; i < indices.size() / index_size; ++i) {
                const auto k = index_size == 1 ? indices[i] : little<uint16_t>(indices, i * 2);
                if (size_t(k) >= colors) {
                    return invalid_content(failure, "Invalid VBR constant palette index");
                }
                const auto range = i < cq * 4 ? 0 : i < cq * 4 + cv * 3 ? 2 : 3;
                const auto slot = range == 0 ? i : range == 2 ? i + (i - cq * 4) / 3 : i + cv;
                constants[slot] = number(palette, k * 4) * ranges[range] + lows[range];
            }
            std::vector<Correction> extra;
            if (!corrections(vector_curve, 4 * q, 4 * v, true, number(object, 128), extra) ||
                !corrections(scalar_curve, 4 * (q + v), s, false, number(object, 132), extra)) {
                return invalid_content(failure, "Invalid Frostbite VBR correction segment");
            }
            const auto strength = number(object, 136);
            const auto scale = _mm_cvtss_f32(_mm_rcp_ps(_mm_set1_ps(32768.f))) * strength;
            const auto &basis = vbr_basis();
            std::array<float, 8> logs;
            for (size_t n = 0; n < 8; ++n) {
                logs[n] = static_cast<float>(std::log(double(n + 2)));
            }
            for (size_t block = 0; block < key_count; block += 8) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const size_t length = little<uint16_t>(sizes, block / 4);
                if (length < 3 || !contains(data, pos, length + 8)) {
                    return invalid_content(failure, "Truncated Frostbite VBR block");
                }
                std::array<std::array<float, 8>, 3> gains;
                for (size_t k = 0; k < 3; ++k) {
                    const float mult = (float(data[pos + k]) + 1.f) * (strength * .2f);
                    for (size_t n = 0; n < 8; ++n) {
                        gains[k][n] = (mult * logs[n] + 1.f) * scale;
                    }
                }
                const auto first = block && block + 8 > key_count ? key_count - 8 : block;
                const auto skip = block - first;
                const auto count = (std::min)(size_t{8}, key_count - block);
                auto *out = samples.data() + block * stride;
                size_t bit = 24;
                const auto take = [&](unsigned width) {
                    const auto result = (little<uint32_t>(data, pos + bit / 8) >> (bit % 8)) & ((1u << width) - 1u);
                    bit += width;
                    return result;
                };
                for (size_t i = 0; i < components; ++i) {
                    const auto word = little<uint32_t>(widths, i * 4);
                    std::array<unsigned, 8> active{};
                    std::array<bool, 8> positive{};
                    // 剩余八字节可供窗口读前瞻，逐阶段禁止越过该块的逻辑位数。
                    for (size_t n = 0; n < 8; ++n) {
                        const auto width = (word >> (4 * n)) & 15u;
                        if (width && take(1)) {
                            active[n] = width;
                        }
                    }
                    for (size_t n = 0; n < 8; ++n) {
                        positive[n] = active[n] && take(1);
                    }
                    const auto slot = i < 4 * q ? i : i < 4 * q + 3 * v ? i + (i - 4 * q) / 3 : i + v;
                    const auto range = slot < 4 * q ? 0 : slot < 4 * (q + 1) && v ? 1 : slot < 4 * (q + v) ? 2 : 3;
                    const auto gain = slot < 4 * q ? 0 : slot <= 4 * q + 4 ? 1 : 2;
                    std::array<float, 8> coeff{};
                    for (size_t n = 0; n < 8; ++n) {
                        if (bit + active[n] > length * 8) {
                            return invalid_content(failure, "Frostbite VBR coefficient crosses block end");
                        }
                        const auto magnitude = static_cast<float>(take(active[n]));
                        coeff[n] = (positive[n] ? magnitude : -magnitude) * gains[gain][n];
                    }
                    for (size_t j = 0; j < count; ++j) {
                        const auto &row = basis[skip + j];
                        auto value = coeff[0] * row[0] + .5f;
                        for (size_t n = 1; n < 8; ++n) {
                            value += coeff[n] * row[n];
                        }
                        out[j * stride + slot] = value * ranges[range] + lows[range];
                    }
                }
                if ((bit + 7) / 8 != length || ((bit % 8) && data[pos + bit / 8] >> (bit % 8))) {
                    return invalid_content(failure, "Frostbite VBR block has unconsumed data");
                }
                pos += length;
                for (const auto &curve : extra) {
                    curve.add(out, stride, first, skip, count);
                }
                for (size_t j = 0; j < count; ++j) {
                    for (size_t k = 0; k < q; ++k) {
                        auto *quat = out + j * stride + k * 4;
                        const auto vector = _mm_loadu_ps(quat);
                        const auto norm =
                            (quat[0] * quat[0] + quat[1] * quat[1]) + (quat[2] * quat[2] + quat[3] * quat[3]);
                        if (!(norm > 0) || !std::isfinite(norm)) {
                            return invalid_content(failure, "Degenerate VBR quaternion");
                        }
                        _mm_storeu_ps(quat, _mm_mul_ps(vector, _mm_rsqrt_ps(_mm_set1_ps(norm))));
                    }
                }
            }
            if (data.size() != pos + 8 || little<uint64_t>(data, pos)) {
                return invalid_content(failure, "Invalid Frostbite VBR trailing extent");
            }
            std::array<View, 5> arrays{};
            arrays[3] = View(reinterpret_cast<const uint8_t *>(samples.data()), samples.size() * sizeof(float));
            arrays[4] = View(reinterpret_cast<const uint8_t *>(constants.data()), constants.size() * sizeof(float));
            return grouped_tracks(arrays, {s, v, q, cs, cv, cq}, times, order, doc, stop, failure);
        }

        bool frame_tracks(const Body &resource,
            const std::vector<Dof> &channels,
            AnimDocument &doc,
            std::stop_token stop,
            diagnostics::Failure &failure) {
            Bytes meta;
            const View bytes = resource.bytes;
            if (!decode_resmeta(resource.location.metadata, meta, failure)) {
                return false;
            }
            if (meta.size() != 16 || bytes.size() < 36 || little<uint32_t>(meta, 0) != bytes.size() - 4 ||
                little<uint32_t>(meta, 4) != 4 || little<uint32_t>(bytes, bytes.size() - 4) != 16 ||
                little<uint64_t>(bytes, 16) != 32) {
                return invalid_content(failure, "Frostbite FRAM data pointer or relocation is invalid");
            }
            const std::array<size_t, 6> counts{
                0, 0, 0, little<uint32_t>(bytes, 0), little<uint32_t>(bytes, 4), little<uint32_t>(bytes, 8)};
            const auto length = (counts[5] + counts[4]) * 16 + counts[3] * 4;
            if (channels.empty() || counts[3] + counts[4] + counts[5] != channels.size() ||
                ((length + 15) & ~size_t{15}) != bytes.size() - 36) {
                return invalid_content(failure, "Frostbite FRAM channel counts or packed value length disagree");
            }
            std::array<View, 5> arrays{};
            arrays[4] = bytes.subspan(32, length);
            return grouped_tracks(arrays, counts, {}, channels, doc, stop, failure);
        }

        /** @brief 按区分别读取变化/恒定 Q、V、S；起点和跨度均由原 Reloc 表及计数交叉验证。 */
        bool raw_tracks(View object,
            const Body &resource,
            const std::vector<Dof> &channels,
            AnimDocument &doc,
            std::stop_token stop,
            diagnostics::Failure &failure) {
            Bytes metadata;
            if (!decode_resmeta(resource.location.metadata, metadata, failure)) {
                return false;
            }
            const View b = resource.bytes;
            if (metadata.size() != 16 || b.size() < 84 || little<uint32_t>(metadata, 0) != b.size() - 20 ||
                little<uint32_t>(metadata, 4) != 20) {
                return invalid_content(failure, "Frostbite RAW relocation size disagrees with the resource metadata");
            }
            const auto explicit_count = little<uint32_t>(object, 96);
            const auto samples = explicit_count ? explicit_count : doc.sample_count();
            std::array<size_t, 6> counts;
            for (size_t i = 0; i < counts.size(); ++i) {
                counts[i] = little<uint16_t>(object, 100 + i * 2);
            }
            const auto total = std::accumulate(counts.begin(), counts.end(), size_t{0});
            if (!total || total > 65536 || total != channels.size()) {
                return invalid_content(failure, "Frostbite RAW group counts differ from the channel table");
            }
            const auto units = [&](size_t i) {
                return counts[i + 2] + counts[i + 1] + (counts[i] + 3) / 4;
            };
            const std::array<uint64_t, 5> lengths{explicit_count, total, total, units(0) * samples, units(3)};
            std::array<View, 5> arrays;
            size_t cursor = 64;
            for (size_t n = 0; n < 5; ++n) {
                if (n == 3) {
                    cursor = (cursor + 15) & ~size_t{15};
                }
                const size_t offset = n * 12;
                const auto length = lengths[n] * (n < 3 ? 2 : 16);
                if (little<uint32_t>(b, b.size() - 20 + 4 * n) != offset + 4 ||
                    little<uint64_t>(b, offset + 4) != cursor || little<uint32_t>(b, offset) != lengths[n] ||
                    !contains(b.first(b.size() - 20), cursor, length)) {
                    return invalid_content(
                        failure, "Frostbite RAW descriptor does not match its relocation and sample extent");
                }
                arrays[n] = b.subspan(cursor, length);
                cursor += length;
            }
            if (cursor != b.size() - 20 || samples > 65536) {
                return unavailable_content(failure, "Frostbite RAW frame range or trailing data is unsupported");
            }
            std::vector<uint32_t> times;
            for (uint32_t i = 0; i < samples; ++i) {
                const auto t = explicit_count ? little<uint16_t>(arrays[0], 2 * i) : i;
                if ((!i && t != 0) || (i && t <= times.back())) {
                    return invalid_content(failure, "Frostbite RAW time keys are not increasing from zero");
                }
                times.push_back(t);
            }
            if (times.back() != doc.numframes) {
                return invalid_content(failure, "Frostbite RAW last key disagrees with end frame");
            }
            return grouped_tracks(arrays, counts, times, channels, doc, stop, failure);
        }
    }

    bool ContentRead::animation_rigs(std::vector<catalog::CatalogEntry> &output, diagnostics::Failure &failure) {
        catalog::CatalogQuery query;
        query.type_ids.emplace_back(rig_type);
        return lookup(std::move(query), output, failure);
    }

    bool read_animation(
        ContentRead &read, const asset::AssetRef &ref, asset::SourceAnimation &output, diagnostics::Failure &failure) {
        Body owner, resource;
        Ebx e;
        if (!read.root(ref, owner, failure) || !e.parse(owner.bytes, failure)) {
            return false;
        }
        if (!e.exported_count) {
            return invalid_content(failure, "Frostbite clip has no exported controller");
        }
        const auto root = e.object(0);
        const auto data = e.bytes.first(e.data_end);
        if (e.type(root) != "39ee4f1b4ab5b3bb73417843ed8f943f" || e.signature(root) != "3874b1bb" ||
            !contains(data, root, 104)) {
            return unavailable_content(failure, "Unknown Frostbite ClipControllerAsset layout");
        }
        size_t obj;
        if (!e.internal(root + 64, obj, failure)) {
            return false;
        }
        if (!contains(data, obj, 96)) {
            return invalid_content(failure, "Frostbite animation header exceeds the data section");
        }
        const auto codec = little<uint32_t>(data, obj + 40);
        constexpr uint32_t frame_tag = 0x4652414d, raw_tag = 0x52415720, dct_tag = 0x44435420, vbr_tag = 0x56425220;
        const auto supported = [&](std::string_view type, std::string_view signature, size_t bytes) {
            return e.type(obj) == type && e.signature(obj) == signature && contains(data, obj, bytes);
        };
        if (!((codec == frame_tag && supported("64158bfd18c9612beccead4f0c1b6cb0", "b385e9c1", 96)) ||
                (codec == raw_tag && supported("a9534652455f3dd50d3acdaa9063aff2", "21be8838", 113)) ||
                (codec == dct_tag && supported("610f773a123da23ccdaeb384a29b07cd", "b81a8203", 112)) ||
                (codec == vbr_tag && supported("2b3a1c4cadd6306e9f35b8e63153c47a", "b6e7614e", 166)))) {
            return unavailable_content(
                failure, "Unsupported Frostbite animation codec " + e.type(obj) + "/" + e.signature(obj));
        }
        std::string key;
        if (!e.resource(obj + 88, key, failure) || !read.body(ref, reloc_type, key, resource, failure)) {
            return false;
        }
        asset::SourceAnimation result;
        result.asset = ref;
        result.data.name = owner.name;
        result.data.logical_key = key;
        auto &doc = result.data.animation;
        doc.logical_key = key;
        doc.frame_domain = asset::AnimFrameDomain::inclusive_last_frame;
        doc.numframes = little<uint32_t>(data, obj + 56);
        if (number(data, obj + 48) != 0 ||
            (codec != frame_tag && number(data, obj + 52) != static_cast<float>(doc.numframes)) ||
            number(data, root + 80) != 1) {
            return unavailable_content(failure, "Frostbite clip trimming or time scaling is not yet supported");
        }
        doc.framerate = number(data, root + 84);
        if (!(doc.framerate > 0) || !std::isfinite(doc.framerate)) {
            return invalid_content(failure, "Invalid Frostbite clip frame rate");
        }
        doc.seconds_reciprocal = doc.numframes ? doc.framerate / static_cast<float>(doc.numframes) : 0;
        doc.capabilities.playback_modes = {asset::AnimPlaybackMode::lerp_to_target};
        doc.streams.push_back({key, static_cast<uint32_t>(resource.bytes.size()), true, {}});
        doc.capabilities.stream_count = 1;
        std::vector<Dof> order;
        if (!channels(read, owner, e, obj, order, failure)) {
            return false;
        }
        const auto decode = [&] {
            const auto object = data.subspan(obj);
            switch (codec) {
            case raw_tag:
                return raw_tracks(object, resource, order, doc, read.stop(), failure);
            case dct_tag:
                return dct_tracks(object, resource, order, doc, read.stop(), failure);
            case vbr_tag:
                return vbr_tracks(object, resource, order, doc, read.stop(), failure);
            default:
                return frame_tracks(resource, order, doc, read.stop(), failure);
            }
        };
        if (!decode() || !result.data.validate(failure) || !read.seal(ref, result, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
}
