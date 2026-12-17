#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
// Original F0 vertex descriptors and asset-local source index evidence.
#include "geometry.hpp"
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>

namespace qcodex::asset_readers::ff25::native::geometry {
    namespace {
        bool provenance(ByteSpan h,
            const RecordLayout &layout,
            ByteSpan buffer,
            std::string_view field,
            const char *rule,
            ChannelProvenance &output,
            diagnostics::Failure &failure) {
            const auto at = layout.at(field);
            std::uint32_t offset, vertices;
            std::uint16_t flags;
            if (!u32(h, at, offset, failure) || !u16(h, layout.at("flags"), flags, failure) ||
                !u32(h, layout.at("expanded_vertex_count"), vertices, failure)) {
                return false;
            }
            output = {
                rule, flags, at, offset == UINT32_MAX ? std::nullopt : std::optional{offset}, vertices, buffer.size()};
            return true;
        }
        template<class T> NativeChannel<T> unresolved(ChannelProvenance p, const char *reason) {
            return {"unresolved", localization::render(reason, "en"), std::move(p), {}};
        }
        template<class T, class F>
        bool read_channel(ByteSpan h,
            const RecordLayout &layout,
            ByteSpan b,
            std::size_t vertices,
            std::string_view field,
            const char *rule,
            std::size_t stride,
            bool may_be_absent,
            bool short_count,
            F &&read,
            NativeChannel<T> &output,
            diagnostics::Failure &failure) {
            ChannelProvenance p;
            if (!provenance(h, layout, b, field, rule, p, failure)) {
                return false;
            }
            std::uint16_t short_vertices = 0;
            if (short_count && !u16(h, layout.at("vertex_count"), short_vertices, failure)) {
                return false;
            }
            if (short_count && p.surface_flags == 0x0012 && h[layout.count_at("subdivision")] &&
                p.declared_vertices > vertices && short_vertices == vertices && p.stream_offset) {
                // 原始流顺次保存基面和子级的顶点。导出与基础材质输入使用前缀。
                using ChannelPair = std::pair<std::string_view, std::string_view>;
                constexpr ChannelPair transitions[] = {{"position_offset", "uv_offset"},
                    {"uv_offset", "frame_offset"},
                    {"frame_offset", "meshlet_offset"}};
                const auto next = std::ranges::find(transitions, field, &ChannelPair::first);
                if (next != std::end(transitions)) {
                    std::uint32_t next_offset;
                    if (!u32(h, layout.at(next->second), next_offset, failure)) {
                        return false;
                    }
                    const auto expanded_end =
                        std::uint64_t(*p.stream_offset) + std::uint64_t(p.declared_vertices) * stride;
                    if (expanded_end == next_offset && expanded_end <= b.size()) {
                        p.declared_vertices = short_vertices;
                    }
                }
            }
            if (!vertices || p.declared_vertices != vertices || (short_count && short_vertices != vertices)) {
                output = unresolved<T>(std::move(p), "vertex_count_mismatch");
                return true;
            }
            if (!stride) {
                output = unresolved<T>(std::move(p), "unsupported_stride");
                return true;
            }
            if (!p.stream_offset) {
                output = may_be_absent ? NativeChannel<T>{"absent", {}, std::move(p), {}}
                                       : unresolved<T>(std::move(p), "missing_offset");
                return true;
            }
            const auto start = *p.stream_offset;
            if (start > b.size() || vertices * stride > b.size() - start) {
                output = unresolved<T>(std::move(p), "out_of_bounds");
                return true;
            }
            std::optional<std::vector<T>> values;
            if (!read(b.subspan(start, vertices * stride), values, failure)) {
                return false;
            }
            if (!values) {
                output = unresolved<T>(std::move(p), "non_finite");
                return true;
            }
            output = {"decoded", {}, std::move(p), std::move(values)};
            return true;
        }
        bool words(ByteSpan b, std::optional<std::vector<std::uint32_t>> &output, diagnostics::Failure &failure) {
            std::vector<std::uint32_t> values;
            for (std::size_t n = 0; n < b.size(); n += 4) {
                std::uint32_t value;
                if (!u32(b, n, value, failure)) {
                    return false;
                }
                values.push_back(value);
            }
            output = std::move(values);
            return true;
        }
        bool position_words(
            ByteSpan b, std::optional<std::vector<std::uint64_t>> &output, diagnostics::Failure &failure) {
            std::vector<std::uint64_t> values;
            values.reserve(b.size() / 8);
            for (std::size_t n = 0; n < b.size(); n += 8) {
                std::uint64_t value;
                if (!u64(b, n, value, failure)) {
                    return false;
                }
                values.push_back(value);
            }
            output = std::move(values);
            return true;
        }
        bool uv_values(ByteSpan b,
            std::size_t stride,
            std::optional<std::vector<asset::Vec2>> &output,
            diagnostics::Failure &failure,
            std::size_t ordinal = 0) {
            std::vector<asset::Vec2> values;
            for (std::size_t n = 0; n < b.size(); n += stride) {
                std::uint16_t x, y;
                if (!u16(b, n + ordinal * 4, x, failure) || !u16(b, n + ordinal * 4 + 2, y, failure)) {
                    return false;
                }
                const asset::Vec2 value{half(x), half(y)};
                if (!std::isfinite(value[0]) || !std::isfinite(value[1])) {
                    output.reset();
                    return true;
                }
                values.push_back(value);
            }
            output = std::move(values);
            return true;
        }
        template<class T, class F>
        bool regular(ByteSpan h,
            const RecordLayout &layout,
            ByteSpan b,
            std::size_t vertices,
            std::string_view field,
            bool color,
            F &&read,
            NativeChannel<T> &output,
            diagnostics::Failure &failure) {
            std::uint16_t flags;
            if (!u16(h, layout.at("flags"), flags, failure)) {
                return false;
            }
            if (!(flags & (color ? 1 : 0x40))) {
                ChannelProvenance p;
                if (!provenance(h, layout, b, field, "ff25-f0-native-vertex-v1", p, failure)) {
                    return false;
                }
                output = (flags & (color ? 4 : 0x80)) ? unresolved<T>(std::move(p), "unsupported_flags")
                                                      : NativeChannel<T>{"absent", {}, std::move(p), {}};
                return true;
            }
            return read_channel(h,
                layout,
                b,
                vertices,
                field,
                "ff25-f0-native-vertex-v1",
                4,
                false,
                false,
                std::forward<F>(read),
                output,
                failure);
        }
        template<class T, class F>
        bool multiple(ByteSpan h,
            const RecordLayout &layout,
            ByteSpan b,
            std::size_t vertices,
            std::string_view field,
            const char *rule,
            std::size_t stride,
            bool defaults,
            F &&read,
            NativeChannel<T> &output,
            diagnostics::Failure &failure) {
            std::uint16_t flags;
            if (!u16(h, layout.at("flags"), flags, failure)) {
                return false;
            }
            if (!(flags & 0x80)) {
                output = {};
                return true;
            }
            if ((flags & 0xc0) != 0x80) {
                ChannelProvenance p;
                if (!provenance(h, layout, b, field, rule, p, failure)) {
                    return false;
                }
                output = unresolved<T>(std::move(p), "unsupported_flags");
                return true;
            }
            return read_channel(
                h, layout, b, vertices, field, rule, stride, defaults, true, std::forward<F>(read), output, failure);
        }
    }
    bool instance_visibility(ByteSpan header,
        const RecordLayout &layout,
        ByteSpan buffer,
        std::size_t vertices,
        NativeVertexInputs &output,
        diagnostics::Failure &failure) {
        NativeChannel<std::uint32_t> channel;
        if (!read_channel(header,
                layout,
                buffer,
                vertices,
                "self_visibility_offset",
                "ff25-f0-instance-selfvis-v1",
                4,
                true,
                false,
                words,
                channel,
                failure)) {
            return false;
        }
        output.packed_self_visibility = std::move(channel);
        return true;
    }

    bool vertex_inputs(ByteSpan h,
        const RecordLayout &layout,
        ByteSpan b,
        std::size_t vertices,
        NativeVertexInputs &output,
        diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Model::NativeVertexFields);
        NativeVertexInputs result;
        NativeChannel<std::uint64_t> positions;
        if (!read_channel(h,
                layout,
                b,
                vertices,
                "position_offset",
                "ff25-f0-packed-position21-v1",
                8,
                false,
                true,
                position_words,
                positions,
                failure)) {
            return false;
        }
        result.packed_positions = std::move(positions);
        const auto primary_uv =
            [](ByteSpan bytes, std::optional<std::vector<std::uint32_t>> &values, diagnostics::Failure &failure) {
            for (std::size_t n = 0; n < bytes.size(); n += 4) {
                std::uint16_t x, y;
                if (!u16(bytes, n, x, failure) || !u16(bytes, n + 2, y, failure)) {
                    return false;
                }
                if (!std::isfinite(half(x)) || !std::isfinite(half(y))) {
                    values.reset();
                    return true;
                }
            }
            return words(bytes, values, failure);
        };
        if (!read_channel(h,
                layout,
                b,
                vertices,
                "uv_offset",
                "ff25-f0-primary-uv-v1",
                4,
                false,
                true,
                primary_uv,
                result.primary_uv_words,
                failure) ||
            !regular(h,
                layout,
                b,
                vertices,
                "secondary_frame_offset",
                false,
                words,
                result.packed_secondary_normal,
                failure)) {
            return false;
        }
        result.packed_secondary_normal.provenance->rule = "ff25-f0-secondary-normal-v1";
        std::uint16_t flags;
        if (!u16(h, layout.at("flags"), flags, failure)) {
            return false;
        }
        if ((flags & 2) && (flags & 0x300)) {
            constexpr auto rule = "ff25-f0-mayhem-skinned-index-v1";
            NativeChannel<std::uint32_t> channel;
            ChannelProvenance source;
            std::uint32_t declared_bytes;
            if (!provenance(h, layout, b, "skin_offset", rule, source, failure) ||
                !u32(h, layout.at("skin_byte_count"), declared_bytes, failure)) {
                return false;
            }
            if (std::uint64_t(vertices) * 4 > declared_bytes) {
                channel = unresolved<std::uint32_t>(std::move(source), "vertex_count_mismatch");
            } else if (source.stream_offset &&
                (*source.stream_offset > b.size() || declared_bytes > b.size() - *source.stream_offset)) {
                channel = unresolved<std::uint32_t>(std::move(source), "out_of_bounds");
            } else if (!read_channel(
                           h, layout, b, vertices, "skin_offset", rule, 4, false, true, words, channel, failure)) {
                return false;
            }
            result.packed_mayhem_index_words = std::move(channel);
        }
        if ((flags & 0x80) || (flags & 0x48) == 0x48) {
            ChannelProvenance p;
            if (!provenance(h, layout, b, "secondary_frame_offset", "ff25-f0-secondary-normal-v1", p, failure)) {
                return false;
            }
            result.packed_secondary_normal = unresolved<std::uint32_t>(std::move(p), "unsupported_flags");
        }
        const auto layers = h[layout.at("uv_set_count")];
        result.multiple_secondary_uv_stride = layers;
        const auto uv_multiple = [&](std::size_t ordinal, NativeChannel<asset::Vec2> &channel) {
            const auto stride = layers >= 1 && layers <= 3 && layers > ordinal ? std::size_t(layers) * 4 : 0;
            const auto read =
                [&](ByteSpan bytes, std::optional<std::vector<asset::Vec2>> &values, diagnostics::Failure &failure) {
                return uv_values(bytes, stride, values, failure, ordinal);
            };
            return multiple(h,
                layout,
                b,
                vertices,
                "secondary_attributes_offset",
                ordinal ? "ff25-f0-multiple-secondary-uv1-v1" : "ff25-f0-multiple-secondary-uv-v1",
                stride,
                false,
                read,
                channel,
                failure);
        };
        const auto secondary_uv =
            [](ByteSpan bytes, std::optional<std::vector<asset::Vec2>> &values, diagnostics::Failure &failure) {
            return uv_values(bytes, 4, values, failure);
        };
        if (!read_channel(h,
                layout,
                b,
                vertices,
                "frame_offset",
                "ff25-f0-primary-qtangent-v1",
                4,
                false,
                true,
                words,
                result.packed_primary_qtangents,
                failure) ||
            !regular(h, layout, b, vertices, "vertex_color_offset", true, words, result.packed_colors, failure) ||
            !regular(h,
                layout,
                b,
                vertices,
                "secondary_attributes_offset",
                false,
                secondary_uv,
                result.secondary_uvs,
                failure) ||
            !uv_multiple(0, result.multiple_secondary_uvs) ||
            !multiple(h,
                layout,
                b,
                vertices,
                "normal_transform_0_offset",
                "ff25-f0-multiple-secondary-normal-v1",
                4,
                true,
                words,
                result.packed_multiple_secondary_normal,
                failure) ||
            !uv_multiple(1, result.multiple_secondary_uv1) ||
            !multiple(h,
                layout,
                b,
                vertices,
                "normal_transform_1_offset",
                "ff25-f0-multiple-secondary-normal1-v1",
                4,
                true,
                words,
                result.packed_multiple_secondary_normal1,
                failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    asset::Vec4 angular_frame(std::uint32_t word) {
        const float angle =
            static_cast<float>(word & 0x7fffu) * std::bit_cast<float>(0x39490fdbu) - std::bit_cast<float>(0x40490fdbu);
        const float sign = (word & 0x8000u) != 0u ? -1.f : 1.f;
        return {angle, sign, 0.f, 0.f};
    }

    bool source_indices(ByteSpan h,
        const IndexEvidenceLayout &layout,
        ByteSpan b,
        const asset::MeshData &mesh,
        const IndexOrigin &origin,
        SourceIndices &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Model::NativeIndexFields);
        // The ordinary topology decoder already checked every triangle. This adds
        // the original narrower primitive-page limits and records immutable input.
        const auto fail = [&](std::string issue) {
            UnresolvedIndices result{"unresolved", std::move(issue)};
            if (layout != legacy_index_layout()) {
                result.source_layout = layout;
            }
            return result;
        };
        std::uint16_t read_1;
        if (!u16(h, layout.meshlet_count, read_1, operation_failure)) {
            return false;
        }
        const auto count = std::size_t(read_1);
        std::uint32_t read_2;
        if (!u32(h, layout.meshlet_offset, read_2, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan rows;
        if (!range(b, read_2, count * layout.meshlet.size, rows, operation_failure)) {
            return false;
        }
        std::size_t lookups = 0, packed_end = 0;
        for (std::size_t n = 0; n < count; ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto row = rows.subspan(n * layout.meshlet.size, layout.meshlet.size);
            std::uint32_t read_3;
            if (!u32(row, layout.meshlet.triangle_range, read_3, operation_failure)) {
                return false;
            }
            const auto faces = std::size_t((read_3 >> 24) + 1);
            std::uint32_t read_4;
            if (!u32(row, layout.meshlet.remap_range, read_4, operation_failure)) {
                return false;
            }
            const auto lookup = std::size_t((read_4 >> 24) + 1);
            const auto width = std::size_t(std::bit_width(lookup - 1));
            std::uint32_t read_5;
            if (!u32(row, layout.meshlet.packing_selector, read_5, operation_failure)) {
                return false;
            }
            const auto delta = std::size_t(read_5);
            if (faces > 64 || lookup > 192) {
                operation_output = fail("primitive_page_limit");
                return true;
            }
            if (width > 8 || (delta != 16 && (delta < 1 || delta > width))) {
                operation_output = fail("unsupported_codec");
                return true;
            }
            bool non_contiguous = (read_4 & 0xffffff) != lookups;
            if (!non_contiguous) {
                std::uint32_t packed_offset;
                if (!u32(row, layout.meshlet.packed_byte_offset, packed_offset, operation_failure)) {
                    return false;
                }
                non_contiguous = packed_offset != packed_end;
            }
            if (non_contiguous) {
                operation_output = fail("non_contiguous_tables");
                return true;
            }

            lookups += lookup;
            packed_end += (faces * (delta == 16 ? width * 3 : width + delta * 2) + 31) / 32 * 4;
        }
        std::uint32_t read_9;
        if (!u32(h, layout.remap_offset, read_9, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan lookup;
        if (!range(b, read_9, lookups * 2, lookup, operation_failure)) {
            return false;
        }
        std::uint32_t read_10;
        if (!u32(h, layout.index_bits_offset, read_10, operation_failure)) {
            return false;
        }
        std::uint32_t read_11;
        if (!u32(h, layout.index_byte_count, read_11, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan packed;
        if (!range(b, read_10, read_11, packed, operation_failure)) {
            return false;
        }
        if (packed_end > packed.size()) {
            operation_output = fail("out_of_bounds");
            return true;
        }
        const auto prefix = packed.first(packed_end);
        const auto bytes = [](ByteSpan input) {
            return serialization::Binary{Bytes(input.begin(), input.end())};
        };
        const auto hash =
            [&](ByteSpan input, std::string &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::string hash_value;
            if (!crypto::sha256(std::as_bytes(input), hash_value, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(hash_value);
            return true;
        };
        std::string read_12;
        if (!hash(h, read_12, operation_failure)) {
            return false;
        }
        std::string read_13;
        if (!hash(rows, read_13, operation_failure)) {
            return false;
        }
        std::string read_14;
        if (!hash(lookup, read_14, operation_failure)) {
            return false;
        }
        std::string read_15;
        if (!hash(prefix, read_15, operation_failure)) {
            return false;
        }
        std::string read_16;
        if (!hash(packed, read_16, operation_failure)) {
            return false;
        }
        ParsedIndices result{"source_parsed",
            origin,
            mesh.surface_index,
            mesh.material_slot,
            0,
            bytes(h),
            b.size(),
            bytes(rows),
            bytes(lookup),
            bytes(prefix),
            {0, 2, 1},
            {std::move(read_12), std::move(read_13), std::move(read_14), std::move(read_15), std::move(read_16)}};
        result.source_layout = layout;
        if (diagnostics::Failure checked_failure; !validate_source_indices(result, mesh, checked_failure)) {
            if (checked_failure.code != "invalid_content") {
                operation_failure = checked_failure;
                return false;
            }
            operation_output = fail(localization::render(checked_failure.message, "en"));
            return true;
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::geometry
