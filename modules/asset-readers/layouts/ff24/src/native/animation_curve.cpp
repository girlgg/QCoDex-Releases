#include "animation_curve.hpp"
#include "model_geometry.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>

namespace qcodex::asset_readers::ff24::native {
    bool read_animation_curve_source(const serialization::Memory &memory,
        std::size_t header_at,
        AnimationCurveSource &output,
        diagnostics::Failure &failure) {
        const auto &layout = *memory.root_layout(106).structured;
        const auto &field = *layout.child("points");
        AnimationCurveSource source;
        std::uint32_t raw_count;
        if (!memory.bytes(header_at, layout.layout.size, source.header, failure) ||
            !u32(source.header, field.count_offset, raw_count, failure)) {
            return false;
        }
        const auto count = std::bit_cast<std::int32_t>(raw_count);
        if (count < 0) {
            failure = {"invalid_animation_curve", "FF24 XAnimCurve declares a negative original point count"};
            return false;
        }
        const auto size = std::size_t(count) * field.stride;
        std::optional<std::size_t> points_at;
        if (!memory.resolve(header_at + field.offset, size, points_at, failure)) {
            return false;
        }
        if (count && !points_at) {
            failure = {"missing_dependency", "FF24 XAnimCurve declares points with a null original data slot"};
            return false;
        }
        if (count && !memory.bytes(*points_at, size, source.points, failure)) {
            return false;
        }
        output = source;
        return true;
    }

    bool read_animation_curve(const serialization::Memory &memory,
        std::size_t header_at,
        AnimationCurve &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        AnimationCurveSource source;
        if (!read_animation_curve_source(memory, header_at, source, failure)) {
            return false;
        }
        const auto &layout = *memory.root_layout(106).structured;
        const auto &row_layout = layout.child("points")->element->layout;
        AnimationCurve result;
        result.header.assign(source.header.begin(), source.header.end());
        result.interpolation = source.header[layout.layout.at("interpolation")];
        for (std::size_t offset = 0; offset < source.points.size(); offset += row_layout.size) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = source.points.subspan(offset, row_layout.size);
            AnimationCurvePoint point;
            if (!model_geometry::f32(row, row_layout.at("x"), point.x, failure) ||
                !model_geometry::f32(row, row_layout.at("y"), point.y, failure) ||
                !model_geometry::f32(row, row_layout.at("factor"), point.factor, failure)) {
                return false;
            }
            // 原生搜索不排序也不验证横坐标递增；factor 是源字段，插值不除以相邻横坐标差。
            result.points.push_back(point);
        }
        output = std::move(result);
        return true;
    }
}
