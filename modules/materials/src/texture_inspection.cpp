#include <qcodex/materials/texture_inspection.hpp>
#include <qcodex/material/cod_nog.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <cmath>

namespace qcodex::materials {
    bool inspect_texture(const asset::ImageData &source,
        const TextureInspectionRequest &request,
        TextureInspection &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto invalid = [&](localization::Text message) {
            failure = diagnostics::Failure{"texture_inspection_unavailable", message};
            return false;
        };
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const bool derived = request.mode >= TextureInspectionMode::nog_normal_xy;
        if (static_cast<unsigned>(request.mode) > static_cast<unsigned>(TextureInspectionMode::nog_gloss) ||
            (derived && !request.nog_coefficients)) {
            return invalid(localization::message("message.texture-inspection.undeclared_nog"));
        }
        if (source.diagnostic && source.native_payload().empty()) {
            failure = diagnostics::Failure{source.diagnostic->code, source.diagnostic->message};
            return false;
        }
        TextureInspection result;
        const auto selected = source.selected_mip.value_or(0);
        result.mip = request.mip.value_or(selected);
        image::MipView mip{selected,
            std::max(1u, source.width >> std::min(selected, 31u)),
            std::max(1u, source.height >> std::min(selected, 31u)),
            source.dimension == asset::ImageDimension::d3 ? std::max(1u, source.depth >> std::min(selected, 31u))
                                                          : source.depth,
            source.array_layers,
            source.native_payload()};
        if (!source.native_mips().empty()) {
            const asset::ImageMip *found = nullptr;
            for (const auto &candidate : source.native_mips()) {
                result.available_mips.push_back(candidate.level);
                if (candidate.level == result.mip) {
                    found = &candidate;
                }
            }
            if (!found) {
                return invalid(localization::message("message.texture-inspection.mip_not_retained"));
            }
            mip = {found->level, found->width, found->height, found->depth, found->array_layers, found->bytes};
        } else {
            result.available_mips.push_back(selected);
            if (result.mip != selected) {
                return invalid(localization::message("message.texture-inspection.mip_not_retained"));
            }
        }
        if (!source.width || !source.height || mip.bytes.empty() || request.layer >= mip.layers ||
            request.slice >= mip.depth) {
            return invalid(localization::message("message.texture-inspection.plane_unavailable"));
        }
        image::SurfaceLayout layout;
        if (!image::surface_layout(mip.width, mip.height, source.dxgi_format, layout, failure)) {
            return false;
        }
        const auto plane = std::uint64_t(request.layer) * mip.depth + request.slice;
        if (!layout.slice_bytes || plane >= mip.bytes.size() / layout.slice_bytes) {
            return invalid(localization::message("message.texture-inspection.plane_out_of_range"));
        }
        image::PixelBuffer decoded;
        if (!image::decode_surface(
                {mip.width,
                    mip.height,
                    source.dxgi_format,
                    mip.bytes.subspan(static_cast<std::size_t>(plane) * layout.slice_bytes, layout.slice_bytes)},
                decoded,
                failure,
                stop)) {
            return false;
        }
        // 已证 NOG 以线性 RGBA UNORM 采样为输入，不把高位深/有符号显示映射当作原生采样。
        if (derived && decoded.dxgi_format != 28 && decoded.dxgi_format != 29) {
            return invalid(localization::message("message.texture-inspection.nog_format"));
        }
        result.width = decoded.width;
        result.height = decoded.height;
        if (!image::display_rgba8(
                decoded.bytes, decoded.width, decoded.height, decoded.dxgi_format, result.rgba, failure, {}, stop)) {
            return false;
        }
        const auto byte = [](float value) {
            return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
        };
        for (std::size_t offset = 0; offset < result.rgba.size(); offset += 4) {
            if (offset % (std::size_t(result.width) * 4) == 0 && stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto *pixel = result.rgba.data() + offset;
            if (request.mode >= TextureInspectionMode::red && request.mode <= TextureInspectionMode::alpha) {
                const auto value = pixel[static_cast<unsigned>(request.mode) - 1];
                pixel[0] = pixel[1] = pixel[2] = value;
                pixel[3] = 255;
            } else if (derived) {
                const auto local = material::decode_cod_nog(
                    {pixel[0] / 255.0f, pixel[1] / 255.0f, pixel[2] / 255.0f, pixel[3] / 255.0f},
                    *request.nog_coefficients);
                if (request.mode == TextureInspectionMode::nog_normal_xy) {
                    pixel[0] = byte(local.normal_xy[0] * 0.5f + 0.5f);
                    pixel[1] = byte(local.normal_xy[1] * 0.5f + 0.5f);
                    pixel[2] = 0;
                } else {
                    const auto value =
                        byte(request.mode == TextureInspectionMode::nog_ao ? local.ambient_occlusion : local.gloss);
                    pixel[0] = pixel[1] = pixel[2] = value;
                }
                pixel[3] = 255;
            }
        }
        if (!image::resize_rgba8(result.rgba,
                result.width,
                result.height,
                request.max_edge,
                image::ResizeFilter::nearest,
                failure,
                stop)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
}
