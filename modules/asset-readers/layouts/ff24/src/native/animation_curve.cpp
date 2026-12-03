#include "animation_curve.hpp"
#include "model_geometry.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>

namespace qcodex::asset_readers::ff24::native {
    bool read_animation_curve(const serialization::Memory &memory,
        std::size_t header_at,
        AnimationCurve &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        ByteSpan header;
        std::uint32_t raw_count;
        if (!memory.bytes(header_at, 32, header, failure) || !u32(header, 16, raw_count, failure)) {
            return false;
        }
        const auto count = std::bit_cast<std::int32_t>(raw_count);
        if (count < 0) {
            failure = {"invalid_animation_curve", "FF24 XAnimCurve declares a negative original point count"};
            return false;
        }
        std::optional<std::size_t> points_at;
        if (!memory.resolve(header_at + 8, std::size_t(count) * 12, points_at, failure)) {
            return false;
        }
        if (count && !points_at) {
            failure = {"missing_dependency", "FF24 XAnimCurve declares points with a null original data slot"};
            return false;
        }
        AnimationCurve result;
        result.header.assign(header.begin(), header.end());
        result.interpolation = header[20];
        for (std::size_t index = 0; index < std::size_t(count); ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            ByteSpan row;
            AnimationCurvePoint point;
            if (!memory.bytes(*points_at + index * 12, 12, row, failure) ||
                !model_geometry::f32(row, 0, point.x, failure) || !model_geometry::f32(row, 4, point.y, failure) ||
                !model_geometry::f32(row, 8, point.factor, failure)) {
                return false;
            }
            // 原生搜索不排序也不验证横坐标递增；factor 是源字段，插值不除以相邻横坐标差。
            result.points.push_back(point);
        }
        output = std::move(result);
        return true;
    }

}
