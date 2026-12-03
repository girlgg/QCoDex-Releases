#include "ebx.hpp"

#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/image/pixels.hpp>
#include <algorithm>
#include <array>

namespace qcodex::asset_readers::frostbite {
    namespace {
        // 当前 Texture 原生转换表和标准块足迹已逐格式与原始头核验。
        constexpr TextureFormat formats[]{{6, 61},
            {18, 28},
            {20, 29, true},
            {27, 24},
            {31, 56},
            {36, 35},
            {40, 10},
            {41, 11},
            {45, 41},
            {51, 2},
            {54, 71},
            {55, 72, true},
            {56, 71},
            {57, 72, true},
            {60, 77},
            {61, 78, true},
            {62, 80},
            {63, 83},
            {64, 95},
            {66, 98},
            {67, 99, true}};

        /** @brief 按原生 Texture 维度解释头中的深度和层数。 */
        bool texture_dimension(View bytes, asset::ImageData &image, diagnostics::Failure &failure) {
            const auto type = little<std::uint32_t>(bytes, 8);
            const auto slices = little<std::uint16_t>(bytes, 28);
            // 当前原生头两处均记录切片数；公共合同区分体深度和数组层。
            if (!slices || little<std::uint16_t>(bytes, 26) != slices) {
                return invalid_content(failure, "Frostbite Texture slice counts disagree");
            }
            switch (type) {
            case 0: {
                if (slices == 1) {
                    return true;
                }
                break;
            }
            case 1: {
                if (slices == 6 && image.width == image.height) {
                    image.dimension = asset::ImageDimension::cube;
                    image.array_layers = slices;
                    return true;
                }
                break;
            }
            case 2: {
                image.dimension = asset::ImageDimension::d3;
                image.depth = slices;
                return true;
            }
            case 3: {
                image.dimension = asset::ImageDimension::d2_array;
                image.array_layers = slices;
                return true;
            }
            default: {
                return unavailable_content(failure, "Frostbite Texture has no verified dimension mapping");
            }
            }
            return invalid_content(failure, "Frostbite Texture depth or layer count does not match its dimension");
        }

        /** @brief 核对当前 mip 的数据摘要，按预览选项生成其选定颜色平面。 */
        bool finish_texture_image(ContentRead &read,
            const asset::ImageReadOptions &options,
            asset::ImageData &image,
            std::size_t plane_offset,
            std::size_t plane_size,
            diagnostics::Failure &failure) {
            if (!crypto::sha256(
                    std::as_bytes(std::span(image.native_payload())), image.source_sha256, failure, read.stop())) {
                return false;
            }
            if (!options.rgba) {
                return true;
            }
            const auto level = *image.selected_mip;
            image.pixel_width = (std::max)(1u, image.width >> level);
            image.pixel_height = (std::max)(1u, image.height >> level);
            const auto view = View(image.native_payload()).subspan(plane_offset, plane_size);
            return image::display_rgba8(view,
                       image.pixel_width,
                       image.pixel_height,
                       image.dxgi_format,
                       image.rgba,
                       failure,
                       {options.tone_map},
                       read.stop()) &&
                image::resize_rgba8(image.rgba,
                    image.pixel_width,
                    image.pixel_height,
                    options.max_edge,
                    options.triangle_filter ? image::ResizeFilter::triangle : image::ResizeFilter::nearest,
                    failure,
                    read.stop());
        }

        /** @brief 从 LightCookieAtlas 原始资源读取 BC3 sRGB 路径的完整文件 mip。 */
        bool light_cookie_atlas_image(ContentRead &read,
            const Body &header,
            const asset::ImageReadOptions &options,
            asset::ImageData &output,
            diagnostics::Failure &failure) {
            Bytes metadata;
            if (!decode_resmeta(header.location.metadata, metadata, failure)) {
                return false;
            }
            const View bytes(header.bytes);
            if (bytes.size() != 92 || metadata.size() != 16 || little<std::uint32_t>(metadata, 0) != 3) {
                return unavailable_content(failure, "Frostbite AtlasTexture header or ResMeta version is unsupported");
            }
            const auto flags = little<std::uint16_t>(bytes, 0);
            // 已核验的图像属于 LightCookieAtlas。其他 atlas 槽由独立原始标志和目标格式选择。
            if (flags != 4 && flags != 6) {
                return unavailable_content(failure, "Frostbite AtlasTexture has no verified light cookie layout");
            }

            asset::ImageData image;
            image.logical_key = header.ref.native_key.value_or(header.ref.asset_id);
            image.name = header.name;
            image.source = "frostbite-light-cookie-atlas-cas";
            image.width = little<std::uint16_t>(bytes, 2);
            image.height = little<std::uint16_t>(bytes, 4);
            image.mip_count = bytes[6];
            image.internal_format = 61;
            image.dxgi_format = 78;
            image.srgb = true;
            if (!image.width || !image.height || !image.mip_count || image.mip_count > 15 ||
                image.mip_count != bytes[7]) {
                return invalid_content(failure, "Frostbite light cookie dimensions or mip counts are invalid");
            }

            std::array<std::size_t, 16> offsets{};
            for (std::uint32_t mip = 0; mip < image.mip_count; ++mip) {
                std::size_t size;
                if (!image::encoded_size((std::max)(1u, image.width >> mip),
                        (std::max)(1u, image.height >> mip),
                        image.dxgi_format,
                        size,
                        failure)) {
                    return false;
                }
                if (size != little<std::uint32_t>(bytes, 32 + mip * 4)) {
                    return invalid_content(
                        failure, "Frostbite light cookie mip byte count differs from the BC3 footprint");
                }
                offsets[mip + 1] = offsets[mip] + size;
            }
            const auto automatic =
                image::mip_for_edge(image.width, image.height, image.mip_count, options.native_max_edge);
            const auto level = options.mip.value_or(automatic);
            if (level >= image.mip_count) {
                failure = {"missing_mip", "The requested Frostbite light cookie mip has no declared source"};
                return false;
            }
            if (options.layer || (!options.middle_slice && options.slice)) {
                failure = {"invalid_image", "The requested plane exceeds the Frostbite light cookie dimensions"};
                return false;
            }
            image.selected_mip = level;
            if (!options.metadata_only) {
                Body chunk;
                if (!read.body(header.ref,
                        chunk_type,
                        hex_bytes(bytes.subspan(16, 16)),
                        chunk,
                        failure,
                        offsets[image.mip_count])) {
                    return false;
                }
                const auto end = options.native_mips ? image.mip_count : level + 1;
                for (auto mip = level; mip < end; ++mip) {
                    const auto data = View(chunk.bytes).subspan(offsets[mip], offsets[mip + 1] - offsets[mip]);
                    Bytes payload(data.begin(), data.end());
                    if (options.native_mips) {
                        image.append_native_mip({mip,
                            (std::max)(1u, image.width >> mip),
                            (std::max)(1u, image.height >> mip),
                            1,
                            1,
                            std::move(payload)});
                    } else {
                        image.set_native_payload(std::move(payload));
                    }
                }
                if (!finish_texture_image(read, options, image, 0, offsets[level + 1] - offsets[level], failure)) {
                    return false;
                }
            }
            output = std::move(image);
            return true;
        }

    }

    /** @brief 读取原始 IesResource 在 t67 光型数组中使用的 R16F 平面。 */
    bool ies_image(ContentRead &read,
        const Body &body,
        const asset::ImageReadOptions &options,
        asset::ImageData &output,
        diagnostics::Failure &failure) {
        Bytes metadata;
        if (!decode_resmeta(body.location.metadata, metadata, failure)) {
            return false;
        }
        constexpr std::uint32_t side = 128;
        constexpr auto pixel_bytes = side * side * 2;
        constexpr std::size_t offset = 32;
        const View bytes(body.bytes);
        if (bytes.size() != offset + pixel_bytes + 4 || metadata.size() != 16 ||
            little<std::uint32_t>(metadata, 0) != offset + pixel_bytes || little<std::uint32_t>(metadata, 4) != 4 ||
            little<std::uint32_t>(bytes, 0) != side || little<std::uint32_t>(bytes, 12) != offset) {
            return unavailable_content(failure, "Frostbite IesResource has no verified R16F source layout");
        }
        if (options.mip.value_or(0) != 0) {
            failure = {"missing_mip", "Frostbite IesResource stores only mip zero"};
            return false;
        }
        if (options.layer || (!options.middle_slice && options.slice)) {
            failure = {"invalid_image", "The requested plane exceeds the Frostbite IesResource dimensions"};
            return false;
        }

        asset::ImageData image;
        image.logical_key = body.ref.native_key.value_or(body.ref.asset_id);
        image.name = body.name;
        image.source = "frostbite-ies-resource-cas";
        image.width = side;
        image.height = side;
        image.mip_count = 1;
        image.selected_mip = 0;
        image.dxgi_format = 54;
        if (!options.metadata_only) {
            const auto pixels = bytes.subspan(offset, pixel_bytes);
            for (std::size_t index = 0; index < pixels.size(); index += 2) {
                if (little<std::uint16_t>(pixels, index) > 0x7bff) {
                    return invalid_content(failure, "Frostbite IES light profile has a negative or nonfinite sample");
                }
            }
            Bytes payload(pixels.begin(), pixels.end());
            if (options.native_mips) {
                image.append_native_mip({0, side, side, 1, 1, std::move(payload)});
            } else {
                image.set_native_payload(std::move(payload));
            }
            if (!finish_texture_image(read, options, image, 0, pixel_bytes, failure)) {
                return false;
            }
        }
        output = std::move(image);
        return true;
    }
    const TextureFormat *texture_format(std::uint32_t native) {
        const auto found = std::ranges::find(formats, native, &TextureFormat::native);
        return found == std::end(formats) ? nullptr : found;
    }

    bool texture_source(
        ContentRead &read, const asset::AssetRef &owner, View ids, Body &texture, diagnostics::Failure &failure) {
        if (ids.size() != 32) {
            return invalid_content(failure, "Frostbite material texture reference has an invalid original size");
        }
        Body texture_asset;
        if (!read.typed_body(owner, texture_asset_types, hex_bytes(ids.last(16)), texture_asset, failure)) {
            return false;
        }
        Ebx ebx;
        std::size_t object;
        if (!ebx.parse(texture_asset.bytes, failure) || !ebx.export_object(ids.first(16), object, failure)) {
            return false;
        }
        if (ebx.objects.empty() || object != ebx.object(0) || !std::ranges::equal(ebx.file_guid, ids.last(16))) {
            return invalid_content(failure, "Frostbite material texture does not match its full authored identity");
        }
        return payload_resource(read, texture_asset, texture_type, texture, failure);
    }

    bool read_texture_mips(ContentRead &read,
        const asset::AssetRef &owner,
        const TextureReferences &references,
        std::optional<std::uint32_t> max_edge,
        TextureMipReads &output,
        diagnostics::Failure &failure) {
        asset::ImageReadOptions options;
        options.native_mips = false;
        options.native_max_edge = max_edge;
        TextureMipReads result;
        for (const auto &ids : references) {
            if (read.stop().stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            Body texture;
            asset::ImageData image;
            diagnostics::Failure issue;
            if (!texture_source(read, owner, ids, texture, issue) ||
                !texture_image(read, texture, options, image, issue)) {
                if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                    issue.code != "ambiguous_dependency" && issue.code != "missing_mip") {
                    failure = std::move(issue);
                    return false;
                }
                ++result.unavailable[localization::render(issue.message)];
                continue;
            }
            ++result.readable;
        }
        output = std::move(result);
        return true;
    }

    bool texture_image(ContentRead &read,
        const Body &header,
        const asset::ImageReadOptions &options,
        asset::ImageData &output,
        diagnostics::Failure &failure) {
        const View bytes(header.bytes);
        Bytes metadata;
        if (!decode_resmeta(header.location.metadata, metadata, failure)) {
            return false;
        }
        if (bytes.size() != 180 || metadata.size() != 16 || little<std::uint32_t>(metadata, 0) != 12) {
            return unavailable_content(failure, "Texture header or ResMeta version is unsupported");
        }
        asset::ImageData image;
        image.logical_key = header.ref.native_key.value_or(header.ref.asset_id);
        image.name = header.name;
        image.source = "frostbite-cas";
        image.width = little<std::uint16_t>(bytes, 22);
        image.height = little<std::uint16_t>(bytes, 24);
        image.mip_count = bytes[30];
        image.internal_format = little<std::uint32_t>(bytes, 12);
        const auto *format = texture_format(image.internal_format);
        if (!format) {
            return unavailable_content(failure, "Frostbite Texture format has no verified DXGI mapping");
        }
        image.dxgi_format = format->dxgi;
        image.srgb = format->srgb;
        if (!image.width || !image.height || !image.mip_count || image.mip_count > 15) {
            return invalid_content(failure, "Frostbite Texture dimensions or mip count are invalid");
        }
        if (!texture_dimension(bytes, image, failure)) {
            return false;
        }

        std::array<std::uint64_t, 16> offsets{};
        std::array<std::size_t, 15> plane_sizes{};
        std::uint64_t declared_sum = 0;
        for (std::uint32_t level = 0; level < image.mip_count; ++level) {
            const auto width = (std::max)(1u, image.width >> level);
            const auto height = (std::max)(1u, image.height >> level);
            const auto depth = (std::max)(1u, image.depth >> level);
            if (!image::encoded_size(width, height, image.dxgi_format, plane_sizes[level], failure)) {
                return false;
            }
            // 原始表按一个面／数组层声明，体纹理的每项已包含该级全部深度切片。
            const auto layer_bytes = std::uint64_t{plane_sizes[level]} * depth;
            if (layer_bytes != little<std::uint32_t>(bytes, 56 + level * 4)) {
                return invalid_content(failure, "Frostbite Texture mip byte count does not match its format");
            }
            declared_sum += layer_bytes;
            offsets[level + 1] = offsets[level] + layer_bytes * image.array_layers;
        }
        const auto total = offsets[image.mip_count];
        if (little<std::uint32_t>(bytes, 116) != declared_sum) {
            return invalid_content(failure, "Frostbite Texture mip sum does not match its source header");
        }
        const std::uint32_t main_start = little<std::uint16_t>(bytes, 20) & 0x1000 ? 1 : 0;
        const auto top_guid = bytes.subspan(164, 16);
        const bool has_top = std::ranges::any_of(top_guid, [](std::uint8_t byte) {
            return byte != 0;
        });
        const auto first = main_start && !has_top ? 1u : 0u;
        const auto automatic = image::mip_for_edge(image.width, image.height, image.mip_count, options.native_max_edge);
        const auto level = options.mip.value_or((std::max)(first, automatic));
        if (level < first || level >= image.mip_count) {
            failure = {"missing_mip", "The requested Frostbite Texture mip has no declared available source"};
            return false;
        }
        const auto depth = (std::max)(1u, image.depth >> level);
        const auto slice = options.middle_slice ? depth / 2 : options.slice;
        if (options.layer >= image.array_layers || slice >= depth) {
            failure = {"invalid_image", "Requested image plane exceeds native Texture dimensions"};
            return false;
        }
        image.selected_mip = level;
        if (options.metadata_only) {
            output = std::move(image);
            return true;
        }
        const auto end_level = options.native_mips ? image.mip_count : level + 1;
        Body top, main;
        if (level < main_start && !read.body(header.ref, chunk_type, hex_bytes(top_guid), top, failure, offsets[1])) {
            return false;
        }
        if (end_level > main_start &&
            !read.body(
                header.ref, chunk_type, hex_bytes(bytes.subspan(40, 16)), main, failure, total - offsets[main_start])) {
            return false;
        }
        for (auto mip = level; mip < end_level; ++mip) {
            const auto payload = mip < main_start
                ? View(top.bytes)
                : View(main.bytes).subspan(offsets[mip] - offsets[main_start], offsets[mip + 1] - offsets[mip]);
            std::vector<std::uint8_t> copy(payload.begin(), payload.end());
            if (options.native_mips) {
                image.append_native_mip({mip,
                    (std::max)(1u, image.width >> mip),
                    (std::max)(1u, image.height >> mip),
                    (std::max)(1u, image.depth >> mip),
                    image.array_layers,
                    std::move(copy)});
            } else {
                image.set_native_payload(std::move(copy));
            }
        }
        const auto plane = std::size_t{options.layer} * depth + slice;
        if (!finish_texture_image(read, options, image, plane * plane_sizes[level], plane_sizes[level], failure)) {
            return false;
        }
        output = std::move(image);
        return true;
    }

    bool read_image(ContentRead &read,
        const asset::AssetRef &ref,
        const asset::ImageReadOptions &options,
        asset::SourceImage &output,
        diagnostics::Failure &failure) {
        Body root;
        if (!read.root(ref, root, failure)) {
            return false;
        }
        Body header;
        const auto type = ref.type_id == atlas_texture_type || ref.type_id == atlas_texture_asset_type
            ? atlas_texture_type
            : ref.type_id == ies_resource_type || ref.type_id == ies_asset_type ? ies_resource_type
                                                                                : texture_type;
        if (ref.type_id == type) {
            header = std::move(root);
        } else if (!payload_resource(read, root, type, header, failure)) {
            return false;
        }
        asset::SourceImage result;
        result.asset = ref;
        const auto decode = type == atlas_texture_type ? light_cookie_atlas_image
            : type == ies_resource_type                ? ies_image
                                                       : texture_image;
        if (!decode(read, header, options, result.image, failure) || !read.seal(ref, result, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
}
