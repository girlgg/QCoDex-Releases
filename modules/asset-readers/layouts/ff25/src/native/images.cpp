#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
// Native image bytes from frozen native/images.rs; preview resizing is separate.
#include "images.hpp"
#include "model_record.hpp"
#include <qcodex/image/pixels.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <format>
#include <set>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace fastfile;

        bool valid_image_coordinates(const ImageCoordinates &layout, ByteSpan bytes) {
            if (layout.root_size != bytes.size() || layout.root_size > 65536 || !layout.stream_stride ||
                layout.stream_stride > 65536 || !layout.direct.valid() || !layout.compact.valid()) {
                return false;
            }
            const auto fits = [](std::size_t offset, std::size_t width, std::size_t size) {
                return offset <= size && width <= size - offset;
            };
            const std::pair<std::size_t, std::size_t> fields[] = {{layout.asset_key, 8},
                {layout.flags, 4},
                {layout.resident_bytes, 4},
                {layout.width, 2},
                {layout.height, 2},
                {layout.depth, 2},
                {layout.array_layers, 2},
                {layout.internal_format, 1},
                {layout.variant_word, 1},
                {layout.mip_count, 1},
                {layout.stream_count, 1}};
            for (const auto &[offset, width] : fields) {
                if (!fits(offset, width, bytes.size())) {
                    return false;
                }
            }
            return fits(layout.stream_key, 8, layout.stream_stride) &&
                fits(layout.stream_auxiliary, 8, layout.stream_stride) &&
                fits(layout.packed_word, 8, layout.stream_stride);
        }
        diagnostics::Failure invalid(localization::Text message) {
            return {"invalid_image", std::move(message)};
        }
        diagnostics::Failure unsupported(localization::Text message) {
            return {"unsupported_image_format", std::move(message)};
        }
        bool add(std::size_t a, std::size_t b, std::size_t &operation_output, diagnostics::Failure &operation_failure) {
            if (b > SIZE_MAX - a) {
                operation_failure = invalid(qcodex::localization::message("message.images.image_range_overflow"));
                return false;
            }
            operation_output = a + b;
            return true;
        }
        bool multiply(
            std::size_t a, std::size_t b, std::size_t &operation_output, diagnostics::Failure &operation_failure) {
            if (a && b > SIZE_MAX / a) {
                operation_failure = invalid(qcodex::localization::message("message.pixels.image_extent_overflow"));
                return false;
            }
            operation_output = a * b;
            return true;
        }
        bool aligned(std::size_t n,
            std::size_t alignment,
            std::size_t &operation_output,
            diagnostics::Failure &operation_failure) {
            std::size_t read_1;
            if (!add(n, alignment - 1, read_1, operation_failure)) {
                return false;
            }
            operation_output = read_1 / alignment * alignment;
            return true;
        }
        std::uint32_t small(ByteSpan b, std::size_t at) {
            return static_cast<std::uint32_t>(b[at]) | (static_cast<std::uint32_t>(b[at + 1]) << 8);
        }
        std::uint32_t dimension(std::uint32_t n, std::uint32_t mip) {
            return (std::max)(1u, n >> mip);
        }
        constexpr std::uint32_t dxgi[] = {0,
            61,
            65,
            61,
            49,
            49,
            28,
            29,
            87,
            91,
            63,
            51,
            56,
            35,
            11,
            58,
            37,
            13,
            54,
            34,
            10,
            41,
            16,
            2,
            55,
            40,
            20,
            62,
            57,
            42,
            36,
            17,
            12,
            3,
            25,
            85,
            115,
            24,
            0,
            67,
            26,
            71,
            72,
            74,
            75,
            77,
            78,
            80,
            83,
            84,
            95,
            96,
            98,
            99,
            31,
            66};
        bool extent(std::uint32_t width,
            std::uint32_t height,
            std::uint32_t format,
            std::size_t &output,
            diagnostics::Failure &failure) {
            return image::encoded_size(width, height, format, output, failure);
        }
        struct StreamMip {
            std::uint64_t key;
            std::uint32_t width, height;
            /// @brief mips 为归一化后的累计覆盖级数，added 为该分片自身的级数。
            std::uint32_t mips, added;
            std::size_t size;
        };
        enum class StreamPacking {
            direct,
            compact
        };
        std::uint64_t mask(unsigned bits) {
            return (std::uint64_t{1} << bits) - 1;
        }

        std::pair<std::uint32_t, std::uint32_t> dimensions(std::uint64_t packed, const ImageStreamPacking &packing) {
            const auto bits = packing.dimension_bits;
            return {static_cast<std::uint32_t>(packed & mask(bits)) + packing.dimension_bias,
                static_cast<std::uint32_t>((packed >> bits) & mask(bits)) + packing.dimension_bias};
        }

        bool layout(ByteSpan bytes,
            const ImageCoordinates &wire,
            std::vector<StreamMip> &operation_output,
            diagnostics::Failure &operation_failure,
            StreamPacking packing = StreamPacking::direct,
            bool independent_mip_counts = false) {
            if (bytes.size() % wire.stream_stride) {
                operation_failure =
                    invalid(qcodex::localization::message("message.images.image_stream_descriptors_are_truncated"));
                return false;
            }
            std::size_t size = 0;
            std::uint32_t mips = 0;
            std::vector<StreamMip> rows;
            const auto &encoding = packing == StreamPacking::compact ? wire.compact : wire.direct;
            for (std::size_t at = 0; at < bytes.size(); at += wire.stream_stride) {
                std::uint64_t packed;
                if (!u64(bytes, at + wire.packed_word, packed, operation_failure)) {
                    return false;
                }
                const auto next_size = static_cast<std::size_t>(
                    ((packed >> encoding.extent_shift) & mask(encoding.extent_width)) * encoding.extent_scale);
                const auto mip_word =
                    static_cast<std::uint32_t>((packed >> encoding.mip_shift) & mask(encoding.mip_width));
                const auto next_mips = independent_mip_counts ? mips + mip_word : mip_word;
                const auto [w, h] = dimensions(packed, encoding);
                if (!w || !h || next_size <= size || next_mips <= mips) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.images.image_stream_ranges_are_invalid"));
                    return false;
                }
                std::uint64_t read_1;
                if (!u64(bytes, at + wire.stream_key, read_1, operation_failure)) {
                    return false;
                }
                rows.push_back({read_1, w, h, next_mips, next_mips - mips, next_size - size});
                size = next_size;
                mips = next_mips;
            }
            operation_output = std::move(rows);
            return true;
        }
        bool describe(
            const ImageInput &input, asset::ImageData &operation_output, diagnostics::Failure &operation_failure) {
            const auto &h = input.header;
            const auto &wire = input.layout();
            if (!valid_image_coordinates(wire, h)) {
                operation_failure =
                    invalid(qcodex::localization::message("message.images.image_header_length_differs"));
                return false;
            }
            asset::ImageData out;
            out.internal_format = h[wire.internal_format];
            out.dxgi_format = image_dxgi_format(h[wire.internal_format]);
            if (!out.dxgi_format) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.images.internal_image_format_has_no_established_dxgi_mapping"));
                return false;
            }
            std::uint64_t read_1;
            if (!u64(h, wire.asset_key, read_1, operation_failure)) {
                return false;
            }
            out.logical_key = std::format("{:016x}", read_1);
            out.width = small(h, wire.width);
            out.height = small(h, wire.height);
            out.depth = small(h, wire.depth);
            out.array_layers = small(h, wire.array_layers);
            out.mip_count = h[wire.mip_count];
            std::uint32_t read_2;
            if (!u32(h, wire.flags, read_2, operation_failure)) {
                return false;
            }
            const auto dimension = read_2 & wire.dimension_mask;
            if (dimension == wire.volume_dimension) {
                out.dimension = asset::ImageDimension::d3;
            } else if (dimension == wire.cube_dimension) {
                out.dimension = asset::ImageDimension::cube;
                out.array_layers = 6;
            } else if (dimension == wire.array_dimension) {
                out.dimension = asset::ImageDimension::d2_array;
            }

            const auto f = out.dxgi_format;
            out.srgb = f == 29 || f == 91 || f == 72 || f == 75 || f == 78 || f == 99;
            operation_output = std::move(out);
            return true;
        }
        /// @brief 立方体面、带行填充的纹理及按 mip 对齐的紧密行共用解包路径。
        struct StreamRows {
            bool cube = false;
            std::size_t mip_alignment = 0;
        };

        /// @brief 单个 mip 在解压后分片内的字节范围及行布局。BC 格式的行按块计。
        struct StreamLevel {
            std::size_t offset = 0, end = 0, row_bytes = 0, rows = 0, pitch = 0;
        };

        /// @brief 从上一层末尾推进到当前层，分片预检和实际解包共用同一套对齐与边界规则。
        bool next_stream_level(const StreamMip &row,
            std::uint32_t local,
            std::uint32_t format,
            StreamRows storage,
            StreamLevel &level,
            diagnostics::Failure &failure) {
            image::SurfaceLayout surface;
            if (!image::surface_layout(
                    dimension(row.width, local), dimension(row.height, local), format, surface, failure)) {
                return false;
            }
            level.offset = level.end;
            if (storage.mip_alignment && !aligned(level.end, storage.mip_alignment, level.offset, failure)) {
                return false;
            }
            level.row_bytes = surface.row_bytes;
            level.rows = surface.rows;
            level.pitch = surface.row_bytes;
            if (!storage.cube && !storage.mip_alignment &&
                (!aligned(level.end, 512, level.offset, failure) ||
                    !aligned(surface.row_bytes, 256, level.pitch, failure))) {
                return false;
            }
            std::size_t plane_bytes, size;
            if (!multiply(level.pitch, level.rows, plane_bytes, failure) ||
                !multiply(plane_bytes, storage.cube ? 6 : 1, size, failure) ||
                !add(level.offset, size, level.end, failure)) {
                return false;
            }
            std::size_t stored_end = level.end;
            if (storage.mip_alignment && !aligned(level.end, storage.mip_alignment, stored_end, failure)) {
                return false;
            }
            if (stored_end > row.size) {
                failure = invalid(localization::message("message.images.image_mip_stream_is_truncated"));
                return false;
            }
            if (local + 1 == row.added && stored_end != row.size) {
                failure = invalid(localization::message("message.images.image_stream_has_unconsumed_bytes"));
                return false;
            }
            return true;
        }

        bool unpack(Bytes bytes,
            const StreamMip &row,
            std::uint32_t first,
            std::uint32_t format,
            StreamRows storage,
            std::uint32_t retain_begin,
            std::uint32_t retain_end,
            std::vector<asset::ImageMip> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            const bool cube = storage.cube;
            if (cube && (format != 95 || bytes.size() != row.size)) {
                operation_failure =
                    invalid(qcodex::localization::message("message.images.cube_native_stream_size_or_format_differs"));
                return false;
            }
            if (bytes.size() != row.size) {
                operation_failure =
                    invalid(localization::message("message.images.decoded_image_stream_length_differs"));
                return false;
            }
            StreamLevel level;
            std::vector<asset::ImageMip> mips;
            for (std::uint32_t local = 0; local < row.added; ++local) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!next_stream_level(row, local, format, storage, level, operation_failure)) {
                    return false;
                }
                const auto &[offset, end, row_bytes, rows, pitch] = level;
                const auto w = dimension(row.width, local);
                const auto h = dimension(row.height, local);
                asset::ImageMip mip{first + local, w, h, 1, cube ? 6u : 1u, {}};
                if (mip.level >= retain_begin && mip.level < retain_end) {
                    if (pitch == row_bytes) {
                        if (row.added == 1 && end == bytes.size()) {
                            mip.bytes = std::move(bytes);
                        } else {
                            mip.bytes.assign(bytes.begin() + offset, bytes.begin() + end);
                        }
                    } else {
                        // 行对齐已通过 pitch × rows 核验；紧凑布局的行字节数不会更大。
                        mip.bytes.reserve(row_bytes * rows);
                        for (std::size_t y = 0; y < rows; ++y) {
                            if (cancel.stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }
                            const auto at = offset + y * pitch;
                            mip.bytes.insert(mip.bytes.end(), bytes.begin() + at, bytes.begin() + at + row_bytes);
                        }
                    }
                    mips.push_back(std::move(mip));
                }
            }
            operation_output = std::move(mips);
            return true;
        }
        bool hash(crypto::Sha256 &digest, ByteSpan bytes, diagnostics::Failure &operation_failure) {
            return digest.append(std::as_bytes(bytes), operation_failure);
        }
        bool native_bc6h(const ImageInput &input,
            asset::ImageData out,
            std::optional<std::uint32_t> mip,
            const StreamReader &extract,
            asset::ImageData &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            if (mip && *mip != 0) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.images.native_array_or_cube_requires_the_complete_mip0_suffix"));
                return false;
            }
            out.mip_selectable = false;
            const auto &h = input.header;
            const auto &wire = input.layout();
            const bool cube = out.dimension == asset::ImageDimension::cube;
            std::uint32_t flags;
            if (!u32(h, wire.flags, flags, operation_failure)) {
                return false;
            }
            std::uint32_t declared;
            if (!u32(h, wire.resident_bytes, declared, operation_failure)) {
                return false;
            }
            if (out.dxgi_format != 95 || out.srgb || out.depth != 1 || out.array_layers != (cube ? 6u : 1u) ||
                (cube && out.width != out.height) ||
                (flags & wire.dimension_mask) != (cube ? wire.cube_dimension : wire.array_dimension) ||
                (flags & (0x10000000u | wire.dimension_mask | wire.streamed_mask)) !=
                    ((cube ? wire.cube_dimension : 0x10000000u | wire.array_dimension) | wire.streamed_mask) ||
                h[wire.variant_word] != 0x31 || !(h[wire.stream_count] & wire.stream_count_mask) ||
                input.streams.size() !=
                    std::size_t(h[wire.stream_count] & wire.stream_count_mask) * wire.stream_stride ||
                !input.resident.empty()) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.images.unsupported_bc6h_native_array_cube_storage_contract"));
                return false;
            }
            std::set<std::uint64_t> keys;
            for (std::size_t at = 0; at < input.streams.size(); at += wire.stream_stride) {
                std::uint64_t key;
                if (!u64(input.streams, at + wire.stream_key, key, operation_failure)) {
                    return false;
                }
                if (!key) {
                    operation_failure = invalid(
                        localization::message("message.images.invalid_or_repeated_bc6h_native_stream_descriptor"));
                    return false;
                }
                std::uint64_t aux;
                if (!u64(input.streams, at + wire.stream_auxiliary, aux, operation_failure)) {
                    return false;
                }
                if (aux || !keys.insert(key).second) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.images.invalid_or_repeated_bc6h_native_stream_descriptor"));
                    return false;
                }
            }
            std::vector<StreamMip> rows;
            if (!layout(input.streams, wire, rows, operation_failure)) {
                return false;
            }
            std::size_t total = 0;
            auto previous = out.mip_count;
            for (const auto &row : rows) {
                if (row.mips > out.mip_count) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.images.bc6h_native_mip_range_exceeds_header"));
                    return false;
                }
                const auto first = out.mip_count - row.mips;
                if (first + row.added != previous || row.width != dimension(out.width, first) ||
                    row.height != dimension(out.height, first)) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.images.bc6h_mip_ranges_or_dimensions_are_discontinuous"));
                    return false;
                }
                std::size_t read_1;
                if (!add(total, row.size, read_1, operation_failure)) {
                    return false;
                }
                total = read_1;
                previous = first;
            }
            if (previous || total != declared) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.images.bc6h_descriptors_do_not_cover_the_complete_original_mip0_suffix"));
                return false;
            }
            crypto::Sha256 read_2;
            if (!crypto::Sha256::open(read_2, operation_failure)) {
                return false;
            }
            crypto::Sha256 digest = std::move(read_2);
            for (auto it = rows.rbegin(); it != rows.rend(); ++it) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                qcodex::asset_readers::ff25::native::StreamData data;
                if (!extract(it->key, it->size, data, operation_failure)) {
                    return false;
                }
                if (data.bytes.size() != it->size || data.source.empty()) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.images.bc6h_decoded_stream_differs_from_descriptor"));
                    return false;
                }
                if (out.source.empty()) {
                    out.source = data.source;
                }
                if (!hash(digest, data.bytes, operation_failure)) {
                    return false;
                }

                std::vector<asset::ImageMip> mips;
                if (!unpack(std::move(data.bytes),
                        *it,
                        out.mip_count - it->mips,
                        out.dxgi_format,
                        {.cube = cube},
                        0,
                        out.mip_count,
                        mips,
                        operation_failure,
                        cancel)) {
                    return false;
                }
                for (auto &m : mips) {
                    out.append_native_mip(std::move(m));
                }
            }
            if (out.native_mips().size() != out.mip_count) {
                operation_failure =
                    invalid(qcodex::localization::message("message.images.bc6h_native_mip_suffix_is_incomplete"));
                return false;
            }
            for (std::size_t i = 0; i < out.native_mips().size(); ++i) {
                const auto &m = out.native_mips()[i];
                const auto w = dimension(out.width, static_cast<std::uint32_t>(i));
                const auto h2 = dimension(out.height, static_cast<std::uint32_t>(i));
                if (m.level != i || m.width != w || m.height != h2) {
                    operation_failure =
                        invalid(localization::message("message.images.bc6h_native_mip_and_face_sequence_differs"));
                    return false;
                }
                std::size_t face_size;
                if (!extent(w, h2, out.dxgi_format, face_size, operation_failure)) {
                    return false;
                }
                std::size_t byte_count;
                if (!multiply(face_size, cube ? 6 : 1, byte_count, operation_failure)) {
                    return false;
                }
                if (m.bytes.size() != byte_count) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.images.bc6h_native_mip_and_face_sequence_differs"));
                    return false;
                }
            }
            out.selected_mip = 0;
            std::string read_3;
            if (!digest.finish(read_3, operation_failure)) {
                return false;
            }
            out.source_sha256 = std::move(read_3);
            operation_output = std::move(out);
            return true;
        }
    } // namespace
    std::uint32_t image_dxgi_format(std::uint8_t native_format) {
        return native_format < std::size(dxgi) ? dxgi[native_format] : 0u;
    }

    const ImageCoordinates &ImageInput::layout() const {
        static constexpr ImageCoordinates legacy{
            .root_size = 64,
            .stream_stride = 24,
            .asset_key = 0,
            .flags = 20,
            .resident_bytes = 24,
            .width = 32,
            .height = 34,
            .depth = 36,
            .array_layers = 38,
            .internal_format = 42,
            .variant_word = 43,
            .mip_count = 44,
            .stream_count = 46,
            .stream_key = 0,
            .stream_auxiliary = 8,
            .packed_word = 16,
            .source_slots = {8, 48, 56},
            .stream_count_mask = 15,
            .streamed_mask = 4,
            .independent_mips_mask = 8,
            .dimension_mask = 0x3800,
            .volume_dimension = 0x1000,
            .cube_dimension = 0x1800,
            .array_dimension = 0x2000,
            .direct = {15, 0, 30, 27, 4, 57, 4},
            .compact = {14, 1, 28, 27, 4, 55, 4},
        };
        return source_layout ? *source_layout : legacy;
    }

    bool ImageInput::source_slots_are_clear() const {
        const auto bytes = fastfile::ByteSpan(header);
        return valid_image_coordinates(layout(), bytes) && std::ranges::all_of(layout().source_slots, [&](auto offset) {
            return offset <= bytes.size() && 8 <= bytes.size() - offset &&
                std::ranges::none_of(bytes.subspan(offset, 8), [](auto value) {
                return value != 0;
            });
        });
    }

    bool image_input(const fastfile::PackageGraph &graph,
        fastfile::zone::View view,
        ImageInput &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::ByteSpan h;
        const fastfile::LoadedZone *owner;
        if (!graph.origin(view, owner, operation_failure) || !graph.bytes(view, h, operation_failure)) {
            return false;
        }
        const auto &layouts = *owner->session->wire_body().model_layouts;
        if (!layouts.image_failure.code.empty()) {
            operation_failure = layouts.image_failure;
            return false;
        }
        const auto &wire = layouts.image.coordinates;
        if (h.size() != wire.root_size) {
            operation_failure = invalid(qcodex::localization::message("message.images.image_header_length_differs"));
            return false;
        }
        ImageInput input;
        input.source_layout = wire;
        const auto &image = layouts.image;
        if (image.tight_changelist && owner->session->wire_body().source_changelist == image.tight_changelist) {
            std::uint32_t flags;
            if (!u32(h, wire.flags, flags, operation_failure)) {
                return false;
            }
            if ((flags & image.tight_mask) == image.tight_value) {
                input.source_layout->tight_mip_alignment = image.tight_mip_alignment;
            }
        }
        input.header.assign(h.begin(), h.end());
        const auto bytes = [&](std::size_t slot,
                               std::size_t size,
                               Bytes &operation_output,
                               diagnostics::Failure &operation_failure) -> bool {
            Bytes out;
            if (!size) {
                operation_output = std::move(out);
                return true;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> target;
            if (!graph.resolve(view, slot, target, operation_failure)) {
                return false;
            }
            if (!target) {
                operation_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message("message.images.native_image_field_has_no_bound_source")};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan b;
            if (!graph.bytes(*target, b, operation_failure)) {
                return false;
            }
            if (b.size() != size) {
                operation_failure = invalid(
                    qcodex::localization::message("message.images.native_image_field_length_differs_from_header"));
                return false;
            }
            out.assign(b.begin(), b.end());
            operation_output = std::move(out);
            return true;
        };
        Bytes streams;
        if (!bytes(wire.source_slots[1],
                std::size_t(h[wire.stream_count] & wire.stream_count_mask) * wire.stream_stride,
                streams,
                operation_failure)) {
            return false;
        }
        input.streams = std::move(streams);
        if (!(h[wire.flags] & wire.streamed_mask)) {
            std::uint32_t size;
            if (!u32(h, wire.resident_bytes, size, operation_failure)) {
                return false;
            }
            Bytes resident;
            if (!bytes(wire.source_slots[2], size, resident, operation_failure)) {
                return false;
            }
            input.resident = std::move(resident);
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(input);
        return true;
    }
    bool describe_image(
        const ImageInput &input, asset::ImageData &operation_output, diagnostics::Failure &operation_failure) {
        asset::ImageData read_1;
        if (!describe(input, read_1, operation_failure)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    static bool read_native_image(const ImageInput &input,
        const asset::ImageReadOptions &options,
        const StreamReader &extract,
        asset::ImageData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        QCODEX_MEASURE_SCOPE(Ff25::DecodeNativeImage);
        const auto mip = options.mip;
        const auto native_max_edge = mip ? std::nullopt : options.native_max_edge;
        const bool collect_mips = options.native_mips;
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        asset::ImageData out;
        if (!describe(input, out, operation_failure)) {
            return false;
        }
        const auto &h = input.header;
        const auto &wire = input.layout();
        const auto dim = out.dimension;
        std::uint32_t flags;
        if (!u32(h, wire.flags, flags, operation_failure)) {
            return false;
        }
        std::uint32_t declared;
        if (!u32(h, wire.resident_bytes, declared, operation_failure)) {
            return false;
        }
        if (!out.width || !out.height || !out.depth || !out.array_layers ||
            (dim != asset::ImageDimension::d3 && out.depth != 1) ||
            (dim != asset::ImageDimension::d2_array && dim != asset::ImageDimension::cube && out.array_layers != 1) ||
            !out.mip_count ||
            out.mip_count >
                static_cast<std::uint32_t>(std::bit_width((std::max)({out.width, out.height, out.depth})))) {
            operation_failure =
                invalid(qcodex::localization::message("message.images.invalid_image_dimensions_mip_count_or_layers"));
            return false;
        }
        const bool bc6h_array = dim == asset::ImageDimension::d2_array && out.dxgi_format == 95;
        // World 直属反射探针为单层驻留 BC6H，六级连续紧凑块。原帧逐级复制层 0。
        const bool resident_probe_array = bc6h_array && flags == 0x2000 && h[wire.internal_format] == 0x32 &&
            h[wire.variant_word] == 0x2b && out.width == 256 && out.height == 256 && out.array_layers == 1 &&
            out.mip_count == 6 && input.streams.empty() && declared == 87360;
        const bool bc4_array = dim == asset::ImageDimension::d2_array && out.dxgi_format == 80;
        const bool bc5_array = dim == asset::ImageDimension::d2_array && out.dxgi_format == 83;
        const bool r16_array = dim == asset::ImageDimension::d2_array && out.dxgi_format == 56;
        const bool compact_array = bc4_array || bc5_array || r16_array;
        // 原单块数组驻留图均按 16 B 存储。BC4 尾部对齐，原 BC5 水流块正好占 16 B。
        const bool resident_single_block = (bc4_array || bc5_array) && flags == 0x2003 && out.width == 4 &&
            out.height == 4 && out.array_layers == 1 && out.mip_count == 1 && input.streams.empty() && declared == 16;
        // 仅按原流标志和逐级检验的字节范围移除单层数组的 256 B 行对齐。
        const bool padded_array_rows = compact_array && (flags & 0x10000000) != 0;
        // 原 CloudVolume 的 R8 距离场和 BC7 噪声可使用一个紧凑流描述符，深度以原图头为准。
        const bool compact_volume = dim == asset::ImageDimension::d3 &&
            (out.dxgi_format == 61 || out.dxgi_format == 98) && (flags & 0x10003807) == 0x1007 && out.mip_count == 1 &&
            input.streams.size() == wire.stream_stride;
        // 风纹调度使用的原始备用体积为单个 RGBA8 纹素，驻留级按 16 B 对齐。
        const bool resident_rgba8_texel = out.dxgi_format == 28 && flags == 0x1003 && out.width == 1 &&
            out.height == 1 && out.depth == 1 && out.mip_count == 1 && declared == 16;
        // MP 和 SP 的 hg_lut 均声明单 mip 的 BC4 64×64×16，按驻留 XY 块切片读取。
        const bool resident_bc4_volume =
            out.dxgi_format == 80 && out.width == 64 && out.height == 64 && out.depth == 16 && out.mip_count == 1;
        // CTSkyLight 的有符号系数和无符号块图集均按 XY 块连续保存深度切片。
        const bool resident_bc6h_volume = dim == asset::ImageDimension::d3 &&
            (out.dxgi_format == 95 || out.dxgi_format == 96) && flags == 0x1003 && out.mip_count == 1 &&
            input.streams.empty();
        // 原块图集也可使用驻留 R11G11B10_FLOAT，深度切片采用原矩形的紧密行布局。
        const bool resident_packed_float_volume = dim == asset::ImageDimension::d3 && out.dxgi_format == 26 &&
            flags == 0x21003 && out.mip_count == 1 && input.streams.empty();
        // WeatherTile 的原三维查表纹理使用 RG32_FLOAT，单级紧密驻留。保留位值供着色读取。
        const bool resident_weather_lookup = dim == asset::ImageDimension::d3 && out.dxgi_format == 16 &&
            flags == 0x1003 && out.mip_count == 1 && input.streams.empty();
        if (dim == asset::ImageDimension::d3 && !compact_volume &&
            ((out.dxgi_format != 10 && out.dxgi_format != 11 && out.dxgi_format != 24 && out.dxgi_format != 54 &&
                 out.dxgi_format != 61 && !resident_rgba8_texel && !resident_bc4_volume && !resident_bc6h_volume &&
                 !resident_packed_float_volume && !resident_weather_lookup) ||
                (flags & wire.streamed_mask) || !input.streams.empty())) {
            operation_failure = unsupported(
                qcodex::localization::message("message.images.unsupported_resident_native_volume_format_or_layout"));
            return false;
        }
        // 原 World 水面数组和代码常量图逐层保存单个 RGBA8 纹素，每层占 16 B 驻留空间。
        const bool resident_rgba8_array_texel = dim == asset::ImageDimension::d2_array && out.dxgi_format == 28 &&
            flags == 0x2003 && out.width == 1 && out.height == 1 && out.mip_count == 1 && input.streams.empty() &&
            declared == std::uint64_t(out.array_layers) * 16 && input.resident.size() == declared;
        // CTSkyLight 基底使用单 mip 的驻留 RGBA16F，每个数组层的末尾分别对齐 16 B。
        const bool resident_half_array = dim == asset::ImageDimension::d2_array && out.dxgi_format == 10 &&
            flags == 0x2003 && out.mip_count == 1 && input.streams.empty();
        if (dim == asset::ImageDimension::d2_array && !bc6h_array && !compact_array && !resident_rgba8_array_texel &&
            !resident_half_array &&
            (out.dxgi_format != 61 || out.mip_count != 1 || (flags & wire.streamed_mask) || !input.streams.empty())) {
            operation_failure = unsupported(std::format(
                "FF25 image array layout is unsupported (DXGI {}, {}x{}, {} layers, {} mips, flags 0x{:08x}, "
                "declared {} B, resident {} B, stream descriptors {} B)",
                out.dxgi_format,
                out.width,
                out.height,
                out.array_layers,
                out.mip_count,
                flags,
                declared,
                input.resident.size(),
                input.streams.size()));
            return false;
        }
        if (compact_array && !resident_single_block &&
            ((flags & 0x10003804) != (padded_array_rows ? 0x10002004u : 0x2004u) ||
                (padded_array_rows && out.array_layers != 1))) {
            operation_failure = unsupported("FF25 compact image array has an unsupported streamed layout");
            return false;
        }
        if (mip && *mip >= out.mip_count) {
            operation_failure =
                invalid(qcodex::localization::message("message.images.requested_mip_exceeds_image_range"));
            return false;
        }
        if (dim == asset::ImageDimension::cube || (bc6h_array && !resident_probe_array)) {
            asset::ImageData read_1;
            if (!native_bc6h(input, std::move(out), mip, extract, read_1, operation_failure, cancel)) {
                return false;
            }
            operation_output = std::move(read_1);
            return true;
        }
        const auto minimum = image::mip_for_edge(out.width, out.height, out.mip_count, native_max_edge);
        crypto::Sha256 read_2;
        if (!crypto::Sha256::open(read_2, operation_failure)) {
            return false;
        }
        crypto::Sha256 digest = std::move(read_2);
        if (flags & wire.streamed_mask) {
            const bool tight_rows = wire.tight_mip_alignment != 0;
            if (!tight_rows && !compact_array && !compact_volume && (flags & 0x10003804) != 0x10000804) {
                operation_failure =
                    invalid(qcodex::localization::message("message.images.unsupported_image_stream_row_layout"));
                return false;
            }

            auto packing = StreamPacking::direct;
            if (!input.streams.empty() && input.streams.size() % wire.stream_stride == 0) {
                // The complete image extent selects one packing for every stream.
                // A direct 15-bit width and a 14-bit width plus one cannot coincide.
                std::uint64_t last;
                if (!u64(input.streams,
                        input.streams.size() - wire.stream_stride + wire.packed_word,
                        last,
                        operation_failure)) {
                    return false;
                }
                const auto dimensions_expected = std::pair{out.width, out.height};
                const bool direct = dimensions(last, wire.direct) == dimensions_expected;
                const bool minus_one = dimensions(last, wire.compact) == dimensions_expected;
                if (direct == minus_one) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.images.image_header_and_stream_ranges_differ"));
                    return false;
                }
                if (minus_one) {
                    packing = StreamPacking::compact;
                }
            }
            std::vector<StreamMip> rows;
            // MP 08221437 / SP 0824DDE4 按 flags 位 3 选择段内 mip 计数，与像素格式无关。
            // MP 0ABF06BE / SP 0B14253E 仍按相邻累计字节端点做差。
            const bool independent_mip_counts =
                packing == StreamPacking::compact && (flags & wire.independent_mips_mask) != 0;
            if (!layout(input.streams, wire, rows, operation_failure, packing, independent_mip_counts)) {
                return false;
            }
            if (compact_array && packing != StreamPacking::compact) {
                operation_failure = unsupported("FF25 compact image array has no compact stream descriptors");
                return false;
            }
            if (compact_volume && packing != StreamPacking::compact) {
                operation_failure = unsupported("FF25 volume has no compact stream descriptor");
                return false;
            }
            if (rows.empty()) {
                operation_failure =
                    invalid(qcodex::localization::message("message.images.image_stream_descriptors_are_missing"));
                return false;
            }
            const auto &last = rows.back();
            std::size_t total = 0;
            for (const auto &row : rows) {
                std::size_t read_4;
                if (!add(total, row.size, read_4, operation_failure)) {
                    return false;
                }
                total = read_4;
            }
            if (rows.size() != (h[wire.stream_count] & wire.stream_count_mask) || last.width != out.width ||
                last.height != out.height || last.mips != out.mip_count || total != declared) {
                operation_failure =
                    invalid(qcodex::localization::message("message.images.image_header_and_stream_ranges_differ"));
                return false;
            }
            if (compact_volume) {
                std::size_t slice_size, volume_size;
                if (!extent(out.width, out.height, out.dxgi_format, slice_size, operation_failure) ||
                    !multiply(slice_size, out.depth, volume_size, operation_failure)) {
                    return false;
                }
                if (last.size != volume_size) {
                    operation_failure = invalid("FF25 compact stream differs from the original volume extent");
                    return false;
                }
            }
            auto previous = out.mip_count;
            for (const auto &row : rows) {
                const auto first = out.mip_count - row.mips;
                if (first + row.added != previous || (compact_array && row.added != 1)) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.images.image_stream_mip_ranges_are_discontinuous"));
                    return false;
                }
                if (row.width != dimension(out.width, first) || row.height != dimension(out.height, first)) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.images.image_mip_dimensions_are_discontinuous"));
                    return false;
                }
                // 独立计数只说明段内级数。选择分片前先核验所有二维分片能否组成原图的连续链。
                if (tight_rows || (independent_mip_counts && dim == asset::ImageDimension::d2)) {
                    StreamLevel level;
                    for (std::uint32_t local = 0; local < row.added; ++local) {
                        if (!next_stream_level(row,
                                local,
                                out.dxgi_format,
                                {.mip_alignment = wire.tight_mip_alignment},
                                level,
                                operation_failure)) {
                            return false;
                        }
                    }
                }
                if (compact_array) {
                    image::SurfaceLayout surface;
                    if (!image::surface_layout(row.width, row.height, out.dxgi_format, surface, operation_failure)) {
                        return false;
                    }
                    auto pitch = surface.row_bytes;
                    if (padded_array_rows && !aligned(surface.row_bytes, 256, pitch, operation_failure)) {
                        return false;
                    }
                    std::size_t plane_bytes, bytes;
                    if (!multiply(pitch, surface.rows, plane_bytes, operation_failure) ||
                        !multiply(plane_bytes, out.array_layers, bytes, operation_failure)) {
                        return false;
                    }
                    if (row.size != bytes) {
                        operation_failure = invalid("FF25 compact array stream differs from the original layer extent");
                        return false;
                    }
                }
                previous = first;
            }
            if (previous) {
                operation_failure = invalid(
                    qcodex::localization::message("message.images.image_streams_do_not_cover_the_complete_mip_chain"));
                return false;
            }
            std::optional<std::size_t> chosen_index;
            std::optional<StreamData> chosen_data;
            for (std::size_t i = rows.size(); i-- > 0;) {
                const auto &row = rows[i];
                const auto first = out.mip_count - row.mips;
                if (mip && (*mip < first || *mip >= first + row.added)) {
                    continue;
                }
                if (first + row.added <= minimum) {
                    continue;
                }
                qcodex::asset_readers::ff25::native::StreamData loaded_value;
                if (diagnostics::Failure loaded_failure; !extract(row.key, row.size, loaded_value, loaded_failure)) {
                    if (loaded_failure.code == "missing_stream" && !mip) {
                        continue;
                    }
                    operation_failure = loaded_failure;
                    return false;
                }
                if (loaded_value.bytes.size() != row.size) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.images.decoded_image_stream_length_differs"));
                    return false;
                }
                chosen_data = std::move(loaded_value);
                chosen_index = i;
                break;
            }
            if (!chosen_index) {
                operation_failure = diagnostics::Failure{
                    "missing_stream", qcodex::localization::message("message.images.image_streams_are_absent_locally")};
                return false;
            }
            std::vector<std::optional<StreamData>> retained(*chosen_index + 1);
            retained[*chosen_index] = std::move(chosen_data);
            // MP 0ABDBD18 / SP 0B12C6D9 允许独立流跳过前片。只对已验证可映射到原图的紧凑二维分片启用。
            // MP 08221D26 / SP 0824E6C5 使用分片自身尺寸和级数，保留原图级号供调用方核验。
            const bool independent_part =
                options.prefer_independent_part && independent_mip_counts && dim == asset::ImageDimension::d2;
            const bool collect_range = collect_mips || independent_part;
            const bool collect_suffix = collect_mips && !independent_part;
            if (collect_suffix) {
                // 完整链请求需要连续 mip 后缀，最高可读分片不等于后缀完整。
                // 先从最粗级别核对到候选级别；自动请求只采用缺片以下的完整后缀。
                // 显式 mip、取消及非缺失流错误仍失败，不发布部分图像或补造级别。
                const auto candidate_index = *chosen_index;
                for (std::size_t index = 0; index <= candidate_index; ++index) {
                    if (cancel.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (retained[index]) {
                        continue;
                    }
                    const auto &row = rows[index];
                    StreamData data;
                    diagnostics::Failure stream_failure;
                    if (!extract(row.key, row.size, data, stream_failure)) {
                        if (!mip && index > 0 && stream_failure.code == "missing_stream") {
                            chosen_index = index - 1;
                            retained.resize(index);
                            break;
                        }
                        operation_failure = stream_failure;
                        return false;
                    }
                    if (data.bytes.size() != row.size) {
                        operation_failure = invalid(
                            qcodex::localization::message("message.images.decoded_image_stream_length_differs"));
                        return false;
                    }
                    retained[index] = std::move(data);
                }
            }
            const auto chosen = mip.value_or((std::max)(out.mip_count - rows[*chosen_index].mips, minimum));
            out.selected_mip = chosen;
            out.automatic_mip_upgrade = options.prefer_independent_part && !mip && minimum == 0 &&
                dim == asset::ImageDimension::d2 && chosen > 0;
            for (std::size_t i = *chosen_index + 1; i-- > 0;) {
                if (!collect_suffix && i != *chosen_index) {
                    break;
                }
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &row = rows[i];
                auto data = std::move(*retained[i]);
                if (out.source.empty()) {
                    out.source = data.source;
                }
                if (!hash(digest, data.bytes, operation_failure)) {
                    return false;
                }

                std::vector<asset::ImageMip> mips;
                if ((compact_array && !padded_array_rows) || compact_volume) {
                    // 紧凑水图数组和单 mip 云体纹理分别依次保存图层或深度切片。
                    mips.push_back({out.mip_count - row.mips,
                        row.width,
                        row.height,
                        out.depth,
                        out.array_layers,
                        std::move(data.bytes)});
                } else if (!unpack(std::move(data.bytes),
                               row,
                               out.mip_count - row.mips,
                               out.dxgi_format,
                               {.mip_alignment = wire.tight_mip_alignment},
                               chosen,
                               collect_range ? out.mip_count : chosen + 1,
                               mips,
                               operation_failure,
                               cancel)) {
                    return false;
                }
                for (auto &m : mips) {
                    if (m.level >= chosen) {
                        if (m.level == chosen && !collect_range) {
                            out.set_native_payload(std::move(m.bytes));
                        }
                        if (collect_range) {
                            out.append_native_mip(std::move(m));
                        }
                    }
                }
            }
            if (out.native_payload().empty()) {
                operation_failure = invalid(
                    qcodex::localization::message("message.images.requested_mip_is_absent_from_selected_stream"));
                return false;
            }
        } else {
            if (input.resident.size() != declared) {
                operation_failure =
                    invalid(qcodex::localization::message("message.images.resident_image_length_differs"));
                return false;
            }

            std::size_t offset = 0;
            const auto selected = mip.value_or(minimum);
            out.selected_mip = selected;
            for (std::uint32_t level = 0; level < out.mip_count; ++level) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto w = dimension(out.width, level);
                const auto height = dimension(out.height, level);
                const auto depth = dimension(out.depth, level);
                std::size_t read_6;
                if (!extent(w, height, out.dxgi_format, read_6, operation_failure)) {
                    return false;
                }
                std::size_t read_7;
                if (!multiply(read_6, depth, read_7, operation_failure)) {
                    return false;
                }
                std::size_t size;
                if (!multiply(read_7, out.array_layers, size, operation_failure)) {
                    return false;
                }
                std::size_t padded, layer_stride = read_7;
                if (resident_half_array || resident_rgba8_array_texel) {
                    if (!aligned(read_7, 16, layer_stride, operation_failure) ||
                        !multiply(layer_stride, out.array_layers, padded, operation_failure)) {
                        return false;
                    }
                } else if (!aligned(size, 16, padded, operation_failure)) {
                    return false;
                }
                if (offset > input.resident.size() || padded > input.resident.size() - offset) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.images.resident_mip_chain_is_truncated"));
                    return false;
                }
                if (level == selected || (collect_mips && level >= selected)) {
                    Bytes bytes;
                    if (layer_stride == read_7) {
                        bytes.assign(input.resident.begin() + offset, input.resident.begin() + offset + size);
                    } else {
                        bytes.reserve(size);
                        for (std::size_t layer = 0; layer < out.array_layers; ++layer) {
                            const auto begin = input.resident.begin() + offset + layer * layer_stride;
                            bytes.insert(bytes.end(), begin, begin + read_7);
                        }
                    }
                    if (level == selected && !collect_mips) {
                        out.set_native_payload(std::move(bytes));
                    }
                    if (collect_mips) {
                        out.append_native_mip({level, w, height, depth, out.array_layers, std::move(bytes)});
                    }
                }
                offset += padded;
            }
            if (offset != input.resident.size()) {
                operation_failure =
                    invalid(qcodex::localization::message("message.images.resident_mip_chain_has_unconsumed_data"));
                return false;
            }
            out.source = "resident";
            if (!hash(digest, input.resident, operation_failure)) {
                return false;
            }
        }
        std::string read_8;
        if (!digest.finish(read_8, operation_failure)) {
            return false;
        }
        out.source_sha256 = std::move(read_8);
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(out);
        return true;
    }
    bool read_image(const ImageInput &input,
        const asset::ImageReadOptions &options,
        const StreamReader &extract,
        asset::ImageData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        QCODEX_MEASURE_SCOPE(Ff25::ReadImage);
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (options.max_edge > 4096 ||
            (options.native_max_edge && (!*options.native_max_edge || *options.native_max_edge > 4096))) {
            operation_failure = diagnostics::Failure{"invalid_arguments",
                qcodex::localization::message(
                    "message.images.preview_edge_must_be_1_4096_0_preserves_original_dimensions")};
            return false;
        }
        if (options.metadata_only) {
            asset::ImageData out;
            if (!describe_image(input, out, operation_failure)) {
                return false;
            }
            out.diagnostic = asset::DataDiagnostic{
                "not_requested", qcodex::localization::message("message.images.image_pixels_are_not_requested")};
            operation_output = std::move(out);
            return true;
        }
        asset::ImageData out;
        if (!read_native_image(input, options, extract, out, operation_failure, cancel)) {
            return false;
        }
        if (options.rgba) {
            const auto level = *out.selected_mip;
            const auto width = (std::max)(1u, out.width >> level);
            const auto height = (std::max)(1u, out.height >> level);
            std::size_t plane_bytes;
            if (!image::encoded_size(width, height, out.dxgi_format, plane_bytes, operation_failure)) {
                return false;
            }
            const auto slice = options.middle_slice ? (std::max)(1u, out.depth >> level) / 2 : options.slice;
            const auto plane = std::size_t(options.layer) * (std::max)(1u, out.depth >> level) + slice;
            if (slice >= (std::max)(1u, out.depth >> level) || options.layer >= out.array_layers ||
                plane > out.native_payload().size() / plane_bytes ||
                plane_bytes > out.native_payload().size() - plane * plane_bytes) {
                operation_failure = {"invalid_image", "Requested image plane exceeds native payload"};
                return false;
            }
            if (!image::display_rgba8(std::span(out.native_payload()).subspan(plane * plane_bytes, plane_bytes),
                    width,
                    height,
                    out.dxgi_format,
                    out.rgba,
                    operation_failure,
                    {options.tone_map},
                    cancel)) {
                return false;
            }

            out.pixel_width = width;
            out.pixel_height = height;
            if (!image::resize_rgba8(out.rgba,
                    out.pixel_width,
                    out.pixel_height,
                    options.max_edge,
                    options.triangle_filter ? image::ResizeFilter::triangle : image::ResizeFilter::nearest,
                    operation_failure,
                    cancel)) {
                return false;
            }
        }
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
