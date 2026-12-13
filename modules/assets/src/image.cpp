#include <qcodex/assets/image.hpp>
#include <qcodex/image/pixels.hpp>
#include <algorithm>
namespace qcodex::assets {
    bool native_payload_complete(const asset::ImageData &data, bool require_mip_chain) {
        if (data.diagnostic || !data.selected_mip || *data.selected_mip >= 32) {
            return false;
        }
        const auto topology = data.dimension == asset::ImageDimension::d2 ? data.depth == 1 && data.array_layers == 1
            : data.dimension == asset::ImageDimension::d2_array           ? data.depth == 1 && data.array_layers > 0
            : data.dimension == asset::ImageDimension::d3                 ? data.depth > 0 && data.array_layers == 1
                                                          : data.dimension == asset::ImageDimension::cube &&
                data.depth == 1 && data.array_layers == 6 && data.width == data.height;
        if (!topology) {
            return false;
        }
        const auto start = *data.selected_mip;
        std::vector<image::MipView> mips;
        if (data.native_mips().empty()) {
            mips.push_back({start,
                (std::max)(data.width >> start, 1u),
                (std::max)(data.height >> start, 1u),
                data.dimension == asset::ImageDimension::d3 ? (std::max)(data.depth >> start, 1u) : data.depth,
                data.array_layers,
                data.native_payload()});
        } else {
            for (const auto &mip : data.native_mips()) {
                mips.push_back({mip.level, mip.width, mip.height, mip.depth, mip.array_layers, mip.bytes});
            }
        }
        return image::valid_mip_chain(data.width,
            data.height,
            data.depth,
            data.array_layers,
            data.dxgi_format,
            data.mip_count,
            start,
            data.dimension == asset::ImageDimension::d3,
            mips,
            require_mip_chain || (data.dimension != asset::ImageDimension::d2 && !data.native_mips().empty()));
    }
}
