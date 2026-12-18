#include <qcodex/localization/message.hpp>
#include "images.hpp"
#include "serialization/structured_layouts.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <format>
namespace qcodex::asset_readers::ff24::native {
    namespace {

        std::uint32_t small(ByteSpan b, std::size_t at) {
            return std::uint32_t(b[at]) | (std::uint32_t(b[at + 1]) << 8);
        }

        bool valid_image_coordinates(const ImageCoordinates &layout, ByteSpan bytes) {
            if (layout.root_size != bytes.size() || layout.root_size > 65536 || !layout.stream_stride ||
                layout.stream_stride > 65536) {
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
                {layout.mip_count, 1},
                {layout.stream_count, 1}};
            for (const auto &[offset, width] : fields) {
                if (!fits(offset, width, bytes.size())) {
                    return false;
                }
            }
            for (const auto slot : layout.source_slots) {
                if (!fits(slot, 8, bytes.size()) || std::ranges::any_of(bytes.subspan(slot, 8), [](auto value) {
                    return value != 0;
                })) {
                    return false;
                }
            }
            const auto &bits = layout.stream_bits;
            return fits(layout.stream_key, 8, layout.stream_stride) &&
                fits(layout.packed_extent, 8, layout.stream_stride) &&
                std::ranges::all_of(bits,
                    [](auto width) {
                return width && width <= 32;
            }) &&
                bits[0] + bits[1] + bits[2] + bits[3] == 64 && bits[4] <= bits[3];
        }
        constexpr std::array<std::uint32_t, 52> formats = {0,
            61,
            65,
            61,
            49,
            49,
            28,
            29,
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
            17,
            3,
            25,
            85,
            115,
            24,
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
            0,
            0};
        bool extent(std::uint32_t w,
            std::uint32_t h,
            std::uint32_t f,
            std::size_t &operation_output,
            diagnostics::Failure &operation_failure) {
            // The established FF24 container subset is narrower than standard CPU format support.
            switch (f) {
            case 71:
            case 72:
            case 80:
            case 81:
            case 74:
            case 75:
            case 77:
            case 78:
            case 83:
            case 84:
            case 95:
            case 96:
            case 98:
            case 99:
            case 10:
            case 28:
            case 29:
            case 42:
            case 49:
            case 54:
            case 56:
            case 61:
            case 65:
                return image::encoded_size(w, h, f, operation_output, operation_failure);
            default:
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    qcodex::localization::message(
                        "message.images.iw_ff24_dxgi_cpu_decoding_is_not_implemented_in_the_original_provider", {f})};
                return false;
            }
        }
        struct Row {
            std::uint64_t key;
            std::uint32_t width, height;
            std::size_t size, cumulative;
            std::uint32_t mips, added;
        };
        bool rows(const ImageInput &input,
            const asset::ImageData &image,
            bool independent_mip_counts,
            std::vector<Row> &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto &layout = input.layout();
            const auto count = input.header[layout.stream_count];
            if (!count || count > image.mip_count ||
                input.streams.size() != std::size_t(count) * layout.stream_stride) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.images.iw_ff24_image_stream_row_count_differs")};
                return false;
            }
            std::vector<Row> result;
            std::size_t previous = 0;
            std::uint32_t mips = 0;
            for (std::size_t n = 0; n < count; ++n) {
                const auto row = ByteSpan(input.streams).subspan(n * layout.stream_stride, layout.stream_stride);
                std::uint64_t packed;
                if (!u64(row, layout.packed_extent, packed, operation_failure)) {
                    return false;
                }
                const auto mask = [](unsigned bits) {
                    return (std::uint64_t{1} << bits) - 1;
                };
                const auto width = static_cast<std::uint32_t>(packed & mask(layout.stream_bits[0]));
                packed >>= layout.stream_bits[0];
                const auto height = static_cast<std::uint32_t>(packed & mask(layout.stream_bits[1]));
                packed >>= layout.stream_bits[1];
                const auto cumulative = static_cast<std::size_t>(packed & mask(layout.stream_bits[2]));
                packed >>= layout.stream_bits[2];
                // FF24 55bfb10：flags bit3 置位时，行内 4 位 mip 数直接用于本行。
                // 例如天空的 1000² 和 2000² BC6H 行各提供 1 个 mip，字节界仍按累计值核验。
                const auto mip_word = static_cast<std::uint32_t>(packed);
                const auto next_mips = independent_mip_counts
                    ? mips + static_cast<std::uint32_t>(mip_word & mask(layout.stream_bits[4]))
                    : mip_word;
                if (next_mips <= mips || next_mips > image.mip_count || cumulative <= previous) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.images.iw_ff24_image_cumulative_mip_range_differs")};
                    return false;
                }
                const auto first = image.mip_count - next_mips;
                if (width != (std::max)(1u, image.width >> first) || height != (std::max)(1u, image.height >> first)) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.images.iw_ff24_image_mip_dimensions_are_discontinuous")};
                    return false;
                }
                std::uint64_t read_1;
                if (!u64(row, layout.stream_key, read_1, operation_failure)) {
                    return false;
                }
                result.push_back(
                    {read_1, width, height, cumulative - previous, cumulative, next_mips, next_mips - mips});
                previous = cumulative;
                mips = next_mips;
            }
            if (mips != image.mip_count) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.images.iw_ff24_image_stream_rows_do_not_cover_all_mips")};
                return false;
            }
            operation_output = std::move(result);
            return true;
        }
        bool unpack(ByteSpan bytes,
            std::uint32_t width,
            std::uint32_t height,
            std::uint32_t depth,
            std::uint32_t layers,
            std::uint32_t levels,
            std::uint32_t first,
            std::uint32_t format,
            std::vector<asset::ImageMip> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            std::size_t cursor = 0;
            std::vector<asset::ImageMip> result;
            result.reserve(levels);
            for (std::uint32_t n = 0; n < levels; ++n) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto w = (std::max)(1u, width >> n);
                const auto h = (std::max)(1u, height >> n);
                const auto d = (std::max)(1u, depth >> n);
                std::size_t tight;
                if (!extent(w, h, format, tight, operation_failure)) {
                    return false;
                }
                tight *= std::size_t(layers) * d;
                const auto padded = (tight + 15) & ~std::size_t{15};
                if (cursor > bytes.size() || padded > bytes.size() - cursor) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.images.iw_ff24_padded_image_mip_chain_is_truncated")};
                    return false;
                }
                result.push_back(
                    {first + n, w, h, d, layers, Bytes(bytes.begin() + cursor, bytes.begin() + cursor + tight)});
                cursor += padded;
            }
            if (cursor != bytes.size()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.images.iw_ff24_16_byte_aligned_mip_chain_does_not_consume_its_payload")};
                return false;
            }
            operation_output = std::move(result);
            return true;
        }
        /** @brief 读取 FF24 常驻体纹理，保留完整的原始三维 mip 或显式选择的载荷。
         * @note RGBA 仅用于明确选择的二维显示切片，三维消费者使用原始 mip。
         */
        bool resident_volume(const ImageInput &input,
            const asset::ImageReadOptions &options,
            asset::ImageData image,
            asset::ImageData &output,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            const auto &layout = input.layout();
            std::uint32_t flags;
            if (!u32(input.header, layout.flags, flags, failure)) {
                return false;
            }
            // World 块图集的非压缩布局为紧密 R11G11B10_FLOAT。
            const bool sky_block_atlas =
                image.dxgi_format == 26 && flags == 0x21003u && image.depth == 16 && image.mip_count == 1;
            const auto pixel_bytes = image.dxgi_format == 11 ? 8u
                : sky_block_atlas                            ? 4u
                : image.dxgi_format == 54                    ? 2u
                : image.dxgi_format == 61                    ? 1u
                                                             : 0u;
            // 云噪声的 BC7 三维 mip 与水面 hg_lut 的 BC4 驻留体均按完整 XY 块切片存储。
            const bool cloud_noise = image.dxgi_format == 98 && flags == 0x1001u;
            // 1816 t31 的 gtso_lut 和 hg_lut 均为单级 BC4 体。
            const bool bc4_table = image.dxgi_format == 80 && (image.width == 64 || image.width == 16) &&
                image.height == image.width && image.depth == 16 && image.mip_count == 1;
            const bool sky_svd_coefficients =
                image.dxgi_format == 96 && flags == 0x1003u && image.depth == 8 && image.mip_count == 1;
            // 压缩块图集与有符号系数体均按 Z 切片存储，块图集采用无符号 BC6H 和 16 层深度。
            const bool sky_compressed_block_atlas =
                image.dxgi_format == 95 && flags == 0x1003u && image.depth == 16 && image.mip_count == 1;
            const bool compressed = cloud_noise || bc4_table || sky_svd_coefficients || sky_compressed_block_atlas;
            if ((flags & (0x10000000u | layout.dimension_mask | layout.streamed_mask)) != layout.volume_dimension ||
                (!compressed && (!pixel_bytes || image.mip_count != 1)) || !image.depth || image.depth > 16384 ||
                image.array_layers != 1 || !input.streams.empty()) {
                failure = {"semantic_unknown", "FF24 native volume requires a verified resident mip layout"};
                return false;
            }
            const auto selected = options.mip.value_or(0);
            if (selected >= image.mip_count || options.layer != 0 ||
                options.slice >= (std::max)(1u, image.depth >> selected)) {
                failure = {"invalid_image", "FF24 native volume mip, layer or slice exceeds its declared range"};
                return false;
            }
            if (input.resident.empty()) {
                image.diagnostic =
                    asset::DataDiagnostic{"missing_dependency", "FF24 native volume resident payload is unavailable"};
                output = std::move(image);
                return true;
            }
            std::vector<asset::ImageMip> mips;
            if (compressed) {
                if (!unpack(input.resident,
                        image.width,
                        image.height,
                        image.depth,
                        image.array_layers,
                        image.mip_count,
                        0,
                        image.dxgi_format,
                        mips,
                        failure,
                        cancel)) {
                    return false;
                }
                mips.erase(mips.begin(), mips.begin() + selected);
            } else {
                const auto volume_bytes = std::uint64_t(image.width) * image.height * image.depth * pixel_bytes;
                if (volume_bytes != input.resident.size()) {
                    failure = {"invalid_content", "FF24 native volume size differs from its declared extent"};
                    return false;
                }
                mips.push_back({0, image.width, image.height, image.depth, 1, input.resident});
            }
            crypto::Sha256 digest;
            if (!crypto::Sha256::open(digest, failure) ||
                !digest.append(std::as_bytes(std::span(input.resident)), failure, cancel) ||
                !digest.finish(image.source_sha256, failure, cancel)) {
                return false;
            }
            const auto &mip = mips.front();
            if (options.rgba) {
                const auto slice = options.middle_slice ? mip.depth / 2 : options.slice;
                const auto plane_bytes = mip.bytes.size() / mip.depth;
                const auto bytes = ByteSpan(mip.bytes).subspan(std::size_t(slice) * plane_bytes, plane_bytes);
                if (!image::display_rgba8(bytes,
                        mip.width,
                        mip.height,
                        image.dxgi_format,
                        image.rgba,
                        failure,
                        {options.tone_map},
                        cancel)) {
                    return false;
                }
                image.pixel_width = mip.width;
                image.pixel_height = mip.height;
            }
            image.selected_mip = selected;
            image.mip_selectable = image.mip_count > 1;
            if (options.native_mips) {
                image.set_native_mips(std::move(mips));
            } else {
                image.set_native_payload(std::move(mips.front().bytes));
            }
            image.diagnostic.reset();
            output = std::move(image);
            return true;
        }
        bool load(const ImageInput &input,
            const asset::ImageReadOptions &options,
            const StreamReader &fetch,
            asset::ImageData &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            asset::ImageData image;
            if (!describe_image(input, image, operation_failure)) {
                return false;
            }
            const auto &h = input.header;
            const auto &layout = input.layout();
            if (image.dimension == asset::ImageDimension::d3) {
                return resident_volume(input, options, std::move(image), operation_output, operation_failure, cancel);
            }
            std::uint32_t flags;
            if (!u32(h, layout.flags, flags, operation_failure)) {
                return false;
            }
            // 原水体遮罩、高度和流向数组均使用 0x2000 布局及各 mip 的独立行。
            const bool water_array = image.dimension == asset::ImageDimension::d2_array && image.array_layers > 0 &&
                (image.dxgi_format == 56 || image.dxgi_format == 80 || image.dxgi_format == 83);
            const bool sky_svd_basis = image.dimension == asset::ImageDimension::d2_array && flags == 0x2003u &&
                image.dxgi_format == 10 && image.array_layers == 6 && image.mip_count == 1;
            if (image.depth != 1 || (image.array_layers != 1 && !water_array && !sky_svd_basis)) {
                image.diagnostic = asset::DataDiagnostic{"semantic_unknown",
                    qcodex::localization::message(
                        "message.images.original_iw_ff24_image_reader_supports_only_2d_single_layer_textures")};
                operation_output = std::move(image);
                return true;
            }
            if (options.mip && *options.mip >= image.mip_count) {
                operation_failure = diagnostics::Failure{"invalid_arguments",
                    qcodex::localization::message("message.images.requested_iw_ff24_image_mip_does_not_exist")};
                return false;
            }
            std::uint32_t size;
            if (!u32(h, layout.resident_bytes, size, operation_failure)) {
                return false;
            }
            crypto::Sha256 read_1;
            if (!crypto::Sha256::open(read_1, operation_failure)) {
                return false;
            }
            crypto::Sha256 hash = std::move(read_1);
            std::uint32_t selected = 0;
            std::vector<asset::ImageMip> mips;
            const auto stream_layout = flags & (0x10000000u | layout.dimension_mask);
            // World 反射探针块实际引用的 BC6H 八面体图使用单层六级 mip，并保留原数组视图。
            const bool streamed_probe_image = flags == 0x2004u && image.dxgi_format == 95 && image.array_layers == 1 &&
                image.width == 256 && image.height == 256 && image.mip_count == 6;
            // 原 4×4 驻留流向和水深数组均以 16 B 间距存储单块。
            const bool resident_water_blocks = water_array && (image.dxgi_format == 83 || image.dxgi_format == 80) &&
                flags == 0x2003u && image.width == 4 && image.height == 4 && image.mip_count == 1 &&
                size == 16u * image.array_layers;
            if (water_array && !resident_water_blocks &&
                (!(flags & layout.streamed_mask) || stream_layout != layout.array_dimension)) {
                operation_failure = {"semantic_unknown", "FF24 water image array has an unsupported layout"};
                return false;
            }
            if (flags & layout.streamed_mask) {
                if (stream_layout != 0x800u && !water_array && !streamed_probe_image) {
                    image.diagnostic = asset::DataDiagnostic{"semantic_unknown",
                        qcodex::localization::message(
                            "message.images.original_iw_ff24_streamed_image_layout_is_not_recovered")};
                    operation_output = std::move(image);
                    return true;
                }

                std::vector<Row> table;
                if (!rows(input, image, (flags & layout.independent_mips_mask) != 0, table, operation_failure)) {
                    return false;
                }
                // 每段流保存同一 mip 的全部层，层按原始纹理数组顺序保留。
                if (water_array && std::ranges::any_of(table, [](const Row &row) {
                    return row.added != 1;
                })) {
                    operation_failure = {"semantic_unknown", "FF24 water image array stream contains multiple mips"};
                    return false;
                }
                if (table.empty() || table.back().cumulative != size) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.images.iw_ff24_image_stream_total_differs_from_header")};
                    return false;
                }
                std::optional<std::pair<std::size_t, StreamData>> chosen;
                std::optional<asset::DataDiagnostic> missing;
                for (std::size_t n = table.size(); n-- > 0;) {
                    const auto &row = table[n];
                    const auto first = image.mip_count - row.mips;
                    if (options.mip && (*options.mip < first || *options.mip >= first + row.added)) {
                        continue;
                    }
                    StreamData fetched_value;
                    diagnostics::Failure fetched_failure;
                    const bool fetched = fetch(row.key, row.size, fetched_value, fetched_failure);
                    if (fetched) {
                        chosen = std::pair{n, std::move(fetched_value)};
                        break;
                    }
                    const auto &error = fetched_failure;
                    if (error.code != "missing_stream" && error.code != "missing_cdn") {
                        operation_failure = diagnostics::Failure(error);
                        return false;
                    }
                    missing = asset::DataDiagnostic{error.code, error.message};
                    if (options.mip) {
                        break;
                    }
                }
                if (!chosen) {
                    if (!missing) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.images.iw_ff24_streamed_image_has_no_requested_mip_range")};
                        return false;
                    }
                    image.diagnostic = missing;
                    operation_output = std::move(image);
                    return true;
                }
                const auto index = chosen->first;
                const auto &row = table[index];
                image.source = chosen->second.source;
                selected = options.mip.value_or(image.mip_count - row.mips);
                if (!hash.append(std::as_bytes(std::span(chosen->second.bytes)), operation_failure, cancel)) {
                    return false;
                }

                std::vector<asset::ImageMip> read_3;
                if (!unpack(chosen->second.bytes,
                        row.width,
                        row.height,
                        1,
                        image.array_layers,
                        row.added,
                        image.mip_count - row.mips,
                        image.dxgi_format,
                        read_3,
                        operation_failure,
                        cancel)) {
                    return false;
                }
                mips = std::move(read_3);
                if (options.native_mips) {
                    for (std::size_t n = index; n-- > 0;) {
                        const auto &lower = table[n];
                        StreamData data;
                        StreamData fetched_value;
                        if (diagnostics::Failure fetched_failure;
                            !fetch(lower.key, lower.size, fetched_value, fetched_failure)) {
                            const auto &error = fetched_failure;
                            if (error.code != "missing_stream" && error.code != "missing_cdn") {
                                operation_failure = diagnostics::Failure(error);
                                return false;
                            }
                            image.diagnostic = asset::DataDiagnostic{error.code, error.message};
                            operation_output = std::move(image);
                            return true;
                        }
                        data = std::move(fetched_value);
                        if (!hash.append(std::as_bytes(std::span(data.bytes)), operation_failure, cancel)) {
                            return false;
                        }

                        std::vector<asset::ImageMip> next;
                        if (!unpack(data.bytes,
                                lower.width,
                                lower.height,
                                1,
                                image.array_layers,
                                lower.added,
                                image.mip_count - lower.mips,
                                image.dxgi_format,
                                next,
                                operation_failure,
                                cancel)) {
                            return false;
                        }
                        for (auto &mip : next) {
                            mips.push_back(std::move(mip));
                        }
                    }
                }
            } else {
                if (input.resident.empty()) {
                    image.diagnostic = asset::DataDiagnostic{"missing_dependency",
                        qcodex::localization::message("message.images.iw_ff24_resident_image_buffer_is_empty")};
                    operation_output = std::move(image);
                    return true;
                }
                if (input.resident.size() != size) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.images.iw_ff24_resident_image_length_differs")};
                    return false;
                }
                if (!hash.append(std::as_bytes(std::span(input.resident)), operation_failure, cancel)) {
                    return false;
                }

                selected = options.mip.value_or(0);
                if (resident_water_blocks && image.dxgi_format == 80) {
                    // BC4 的 8 B 是实际块，去除每层存储末尾的填充后上传。
                    Bytes blocks;
                    blocks.reserve(std::size_t(image.array_layers) * 8);
                    for (std::size_t layer = 0; layer < image.array_layers; ++layer) {
                        const auto block = ByteSpan(input.resident).subspan(layer * 16, 8);
                        blocks.insert(blocks.end(), block.begin(), block.end());
                    }
                    mips.push_back({0, image.width, image.height, 1, image.array_layers, std::move(blocks)});
                } else if (sky_svd_basis) {
                    // World +0x658 的六层原基底逐层按 16 B 对齐，上传前只保留实际 RGBA16F 纹素。
                    std::size_t plane_bytes;
                    if (!extent(image.width, image.height, image.dxgi_format, plane_bytes, operation_failure)) {
                        return false;
                    }
                    const auto plane_stride = (plane_bytes + 15) & ~std::size_t{15};
                    if (input.resident.size() != plane_stride * image.array_layers) {
                        operation_failure = {"invalid_content", "FF24 sky SVD basis has a different layer stride"};
                        return false;
                    }
                    Bytes texels;
                    texels.reserve(plane_bytes * image.array_layers);
                    for (std::size_t layer = 0; layer < image.array_layers; ++layer) {
                        const auto plane = ByteSpan(input.resident).subspan(layer * plane_stride, plane_bytes);
                        texels.insert(texels.end(), plane.begin(), plane.end());
                    }
                    mips.push_back({0, image.width, image.height, 1, image.array_layers, std::move(texels)});
                } else if (!unpack(input.resident,
                        image.width,
                        image.height,
                        1,
                        image.array_layers,
                        image.mip_count,
                        0,
                        image.dxgi_format,
                        mips,
                        operation_failure,
                        cancel)) {
                    return false;
                }
            }

            std::erase_if(mips, [&](const auto &mip) {
                return mip.level < selected;
            });
            if (mips.empty() || mips.front().level != selected) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.images.iw_ff24_selected_mip_range_is_incomplete")};
                return false;
            }
            const auto &mip = mips.front();
            image.selected_mip = selected;
            if (options.rgba) {
                if (options.slice || options.layer >= mip.array_layers) {
                    operation_failure = {"invalid_image", "FF24 image plane is outside the verified payload"};
                    return false;
                }
                const auto plane_bytes = mip.bytes.size() / mip.array_layers;
                const auto plane = ByteSpan(mip.bytes).subspan(std::size_t(options.layer) * plane_bytes, plane_bytes);
                std::vector<std::uint8_t> read_6;
                if (!image::display_rgba8(plane,
                        mip.width,
                        mip.height,
                        image.dxgi_format,
                        read_6,
                        operation_failure,
                        {options.tone_map},
                        cancel)) {
                    return false;
                }
                image.rgba = std::move(read_6);
                image.pixel_width = mip.width;
                image.pixel_height = mip.height;
            }
            std::string read_7;
            if (!hash.finish(read_7, operation_failure, cancel)) {
                return false;
            }
            image.source_sha256 = std::move(read_7);
            if (options.native_mips) {
                if (mips.size() != image.mip_count - selected) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.images.iw_ff24_original_mip_suffix_is_incomplete")};
                    return false;
                }
                image.set_native_mips(std::move(mips));
            } else {
                image.set_native_payload(std::move(mips.front().bytes));
            }
            image.diagnostic.reset();
            operation_output = std::move(image);
            return true;
        }
    } // namespace
    bool read_partition_reflection_probe(const serialization::Memory &memory,
        std::size_t row,
        std::string resident_key,
        const StreamReader &fetch,
        asset::ImageData &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto &layout = memory.configuration_record("GraphicsZoneDataRefRow");
        const auto &reference = *layout.child("data_ref");
        const auto &payload_field = *reference.element->child("payload");
        const auto &constants = layout.constants;
        ByteSpan header, payload;
        std::uint32_t flags, length;
        if (!memory.bytes(row, layout.layout.size, header, failure) ||
            !u32(header, reference.offset + payload_field.flags_offset, flags, failure) ||
            !u32(header, layout.layout.at("image_byte_count"), length, failure)) {
            return false;
        }
        if (length != constants.at("expected_payload_bytes")) {
            failure = {
                "unsupported_layout", "FF24 partition probe does not declare a complete six-mip BC6H octahedron"};
            return false;
        }
        asset::ImageData result;
        StreamData stream;
        Bytes resident;
        if (flags & payload_field.payload_mask) {
            std::uint32_t resident_length;
            if (!u32(header, reference.offset + payload_field.count_offset, resident_length, failure)) {
                return false;
            }
            if (resident_length != length) {
                failure = {
                    "invalid_content", "FF24 resident reflection probe length differs from its source declaration"};
                return false;
            }
            std::optional<std::size_t> at;
            if (!memory.resolve(row + reference.offset + payload_field.offset, length, at, failure)) {
                return false;
            }
            if (!at) {
                failure = {"missing_dependency", "FF24 partition reflection probe has no resident payload"};
                return false;
            }
            resident.resize(length);
            if (!memory.original_payload(*at, resident, failure)) {
                return false;
            }
            payload = resident;
            result.logical_key = std::move(resident_key);
            result.source = "fastfile";
        } else {
            std::uint64_t key;
            if (!u64(header, reference.offset + payload_field.count_offset, key, failure)) {
                return false;
            }
            if (!key) {
                failure = {"missing_stream", "FF24 partition reflection probe has no stream key"};
                return false;
            }
            if (!fetch(key, length, stream, failure)) {
                return false;
            }
            result.logical_key = std::format("{:016x}", key);
            result.source = std::move(stream.source);
            payload = stream.bytes;
        }
        // 03b10bd0 物化驻留载荷。原分区两种来源的六级 256² BC6H 块均按从大到小存储。
        const auto format = constants.at("format");
        if (format >= std::size(formats) || !formats[format]) {
            failure = {"unsupported_layout", "FF24 partition probe format has no verified image mapping"};
            return false;
        }
        result.internal_format = static_cast<std::uint32_t>(format);
        result.dxgi_format = formats[result.internal_format];
        result.width = static_cast<std::uint32_t>(constants.at("width"));
        result.height = static_cast<std::uint32_t>(constants.at("height"));
        result.mip_count = static_cast<std::uint32_t>(constants.at("mip_count"));
        result.dimension = asset::ImageDimension::d2_array;
        result.selected_mip = 0;
        std::vector<asset::ImageMip> mips;
        if (!unpack(payload,
                result.width,
                result.height,
                1,
                1,
                result.mip_count,
                0,
                result.dxgi_format,
                mips,
                failure,
                stop) ||
            !crypto::sha256(std::as_bytes(payload), result.source_sha256, failure, stop)) {
            return false;
        }
        result.set_native_mips(std::move(mips));
        output = std::move(result);
        return true;
    }

    const ImageCoordinates &legacy_image_coordinates() {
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
            .mip_count = 44,
            .stream_count = 46,
            .stream_key = 0,
            .packed_extent = 16,
            .source_slots = {8, 48, 56},
            .streamed_mask = 4,
            .independent_mips_mask = 8,
            .dimension_mask = 0x3800,
            .volume_dimension = 0x1000,
            .array_dimension = 0x2000,
            .stream_bits = {15, 15, 29, 5, 4},
        };
        return legacy;
    }

    const ImageCoordinates &ImageInput::layout() const {
        return source_layout ? *source_layout : legacy_image_coordinates();
    }

    bool image_input(const serialization::Memory &memory,
        std::size_t at,
        ImageInput &operation_output,
        diagnostics::Failure &operation_failure) {
        const auto &layout = memory.image_layout().coordinates;
        qcodex::asset_readers::ff24::native::ByteSpan source;
        if (!memory.bytes(at, layout.root_size, source, operation_failure)) {
            return false;
        }
        ImageInput result;
        result.source_layout = layout;
        result.header.assign(source.begin(), source.end());
        const auto &h = result.header;
        std::uint32_t read_1;
        if (!u32(h, layout.flags, read_1, operation_failure)) {
            return false;
        }
        if (read_1 & layout.streamed_mask) {
            const auto count = h[layout.stream_count];
            if (!count || count > 15) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.images.iw_ff24_streamed_image_row_count_is_invalid")};
                return false;
            }
            std::optional<std::size_t> array;
            if (!memory.resolve(
                    at + layout.source_slots[1], std::size_t(count) * layout.stream_stride, array, operation_failure)) {
                return false;
            }
            if (!array) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.images.iw_ff24_streamed_image_descriptors_are_absent")};
                return false;
            }
            qcodex::asset_readers::ff24::native::ByteSpan raw;
            if (!memory.bytes(*array, std::size_t(count) * layout.stream_stride, raw, operation_failure)) {
                return false;
            }
            result.streams.assign(raw.begin(), raw.end());
        } else {
            std::uint32_t size;
            if (!u32(h, layout.resident_bytes, size, operation_failure)) {
                return false;
            }
            if (!size || size > 512 * 1024 * 1024) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.images.iw_ff24_resident_image_length_is_invalid")};
                return false;
            }
            std::optional<std::size_t> read_2;
            if (!memory.resolve(at + layout.source_slots[2], size, read_2, operation_failure)) {
                return false;
            }
            if (const auto buffer = std::move(read_2)) {
                qcodex::asset_readers::ff24::native::ByteSpan raw;
                if (!memory.bytes(*buffer, size, raw, operation_failure)) {
                    return false;
                }
                result.resident.assign(raw.begin(), raw.end());
            }
        }

        for (const auto slot : layout.source_slots) {
            std::fill_n(result.header.begin() + slot, 8, 0);
        }
        if (asset::ImageData validated_value; !describe_image(result, validated_value, operation_failure)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    bool describe_image(
        const ImageInput &input, asset::ImageData &operation_output, diagnostics::Failure &operation_failure) {
        const auto &h = input.header;
        const auto &layout = input.layout();
        if (!valid_image_coordinates(layout, h)) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.images.iw_ff24_image_snapshot_header_contains_invalid_references")};
            return false;
        }
        std::uint32_t read_1;
        if (!u32(h, layout.flags, read_1, operation_failure)) {
            return false;
        }
        const bool streamed = (read_1 & layout.streamed_mask) != 0;
        bool condition_read_6 = static_cast<bool>((streamed &&
            (input.streams.size() != std::size_t(h[layout.stream_count]) * layout.stream_stride ||
                !input.resident.empty())));
        if (!condition_read_6) {
            bool condition_read_5 = static_cast<bool>(!streamed);
            if (condition_read_5) {
                bool condition_read_4 = static_cast<bool>(!input.streams.empty());
                if (!condition_read_4) {
                    bool condition_read_3 = static_cast<bool>(!input.resident.empty());
                    if (condition_read_3) {
                        std::uint32_t read_2;
                        if (!u32(h, layout.resident_bytes, read_2, operation_failure)) {
                            return false;
                        }
                        condition_read_3 = static_cast<bool>(input.resident.size() != read_2);
                    }
                    condition_read_4 = static_cast<bool>(condition_read_3);
                }
                condition_read_5 = static_cast<bool>(condition_read_4);
            }
            condition_read_6 = static_cast<bool>(condition_read_5);
        }
        if (condition_read_6) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.images.iw_ff24_image_snapshot_payload_differs_from_header")};
            return false;
        }

        asset::ImageData result;
        std::uint64_t read_7;
        if (!u64(h, layout.asset_key, read_7, operation_failure)) {
            return false;
        }
        result.logical_key = std::format("{:016x}", read_7);
        result.internal_format = h[layout.internal_format];
        result.dxgi_format = h[layout.internal_format] < formats.size() ? formats[h[layout.internal_format]] : 0;
        result.width = small(h, layout.width);
        result.height = small(h, layout.height);
        result.depth = small(h, layout.depth);
        result.array_layers = small(h, layout.array_layers);
        if ((read_1 & layout.dimension_mask) == layout.volume_dimension) {
            result.dimension = asset::ImageDimension::d3;
        } else if ((read_1 & layout.dimension_mask) == layout.array_dimension) {
            result.dimension = asset::ImageDimension::d2_array;
        }
        result.mip_count = h[layout.mip_count];
        if (!result.width || !result.height || result.width > 16384 || result.height > 16384 || !result.mip_count ||
            result.mip_count > 15) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.images.iw_ff24_image_dimensions_or_mip_count_exceeds_original_range")};
            return false;
        }
        const auto f = result.dxgi_format;
        result.srgb = f == 29 || f == 72 || f == 75 || f == 78 || f == 99;
        result.source = "fastfile";
        result.diagnostic = asset::DataDiagnostic{
            "not_requested", qcodex::localization::message("message.images.image_pixels_are_not_requested")};
        operation_output = std::move(result);
        return true;
    }
    bool read_image(const ImageInput &input,
        const asset::ImageReadOptions &options,
        const StreamReader &fetch,
        asset::ImageData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (options.max_edge > 4096) {
            operation_failure = diagnostics::Failure{"invalid_arguments",
                qcodex::localization::message(
                    "message.images.preview_edge_must_be_1_4096_0_preserves_original_dimensions")};
            return false;
        }
        if (options.metadata_only) {
            asset::ImageData read_1;
            if (!describe_image(input, read_1, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_1);
            return true;
        }
        asset::ImageData loaded_value;
        if (diagnostics::Failure loaded_failure; !load(input, options, fetch, loaded_value, loaded_failure, cancel)) {
            const auto &error = loaded_failure;
            if (error.code != "semantic_unknown") {
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            asset::ImageData result;
            if (!describe_image(input, result, operation_failure)) {
                return false;
            }
            result.diagnostic = asset::DataDiagnostic{error.code, error.message};
            operation_output = std::move(result);
            return true;
        }
        auto value = std::move(loaded_value);
        /// @brief 缺源或未解释布局可只返回元数据诊断；没有显示像素时保留原原因，不送入缩放。
        const bool unavailable_pixels = value.diagnostic && value.rgba.empty();
        if (options.rgba && !unavailable_pixels &&
            !image::resize_rgba8(value.rgba,
                value.pixel_width,
                value.pixel_height,
                options.max_edge,
                options.triangle_filter ? image::ResizeFilter::triangle : image::ResizeFilter::nearest,
                operation_failure,
                cancel)) {
            return false;
        }

        operation_output = std::move(value);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native
