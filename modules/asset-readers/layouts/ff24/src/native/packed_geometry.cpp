#include <qcodex/asset_readers/model/encoding.hpp>
#include "packed_geometry.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <format>
#include <limits>
#include <cmath>
namespace qcodex::asset_readers::ff24::native {

    bool world_file_pose(
        ByteSpan row, asset::SceneTransform &operation_output, diagnostics::Failure &operation_failure) {
        using model_geometry::u16;
        float q[4];
        float norm = 0;
        for (std::size_t n = 0; n < 4; ++n) {
            std::uint16_t read_1;
            if (!u16(row, 12 + n * 2, read_1, operation_failure)) {
                return false;
            }
            q[n] = std::clamp(float(read_1) * (2.f / 65535.f) - 1.f, -1.f, 1.f);
            norm += q[n] * q[n];
        }
        if (!std::isfinite(norm) || norm < 1e-12f) {
            operation_failure = diagnostics::Failure{"invalid_content", "World instance quaternion is invalid"};
            return false;
        }
        for (auto &v : q) {
            v /= std::sqrt(norm);
        }
        const auto [x, y, z, w] = std::array{q[0], q[1], q[2], q[3]};
        std::uint16_t read_2;
        if (!u16(row, 20, read_2, operation_failure)) {
            return false;
        }
        const auto scale = half_float(read_2);
        if (!std::isfinite(scale) || scale <= 0) {
            operation_failure = diagnostics::Failure{"invalid_content", "World instance scale is invalid"};
            return false;
        }
        asset::SceneTransform m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        m[0] = (1 - 2 * (y * y + z * z)) * scale;
        m[1] = 2 * (x * y + w * z) * scale;
        m[2] = 2 * (x * z - w * y) * scale;
        m[4] = 2 * (x * y - w * z) * scale;
        m[5] = (1 - 2 * (x * x + z * z)) * scale;
        m[6] = 2 * (y * z + w * x) * scale;
        m[8] = 2 * (x * z + w * y) * scale;
        m[9] = 2 * (y * z - w * x) * scale;
        m[10] = (1 - 2 * (x * x + y * y)) * scale;
        for (std::size_t n = 0; n < 3; ++n) {
            std::uint32_t read_3;
            if (!u32(row, n * 4, read_3, operation_failure)) {
                return false;
            }
            m[12 + n] = float(std::bit_cast<std::int32_t>(read_3)) * (1.f / 4096.f);
        }
        operation_output = std::move(m);
        return true;
    }
    float half_float(std::uint16_t bits) {
        return model::half_float(bits);
    }
    std::pair<asset::Vec3, asset::Vec4> packed_tangent(std::uint32_t packed) {
        const float scale10 = std::bit_cast<float>(0x3ab53240u), scale9 = std::bit_cast<float>(0x3b355fa3u),
                    bias = std::bit_cast<float>(0xbf3504f3u);
        const float a = float(packed & 1023) * scale10 + bias, b = float((packed >> 10) & 1023) * scale10 + bias,
                    c = float((packed >> 20) & 511) * scale9 + bias;
        const float d = std::sqrt(1.f - std::clamp(a * a + b * b + c * c, 0.f, 1.f));
        asset::Vec4 q;
        switch (packed >> 30) {
        case 0:
            q = {d, a, b, c};
            break;
        case 1:
            q = {a, d, b, c};
            break;
        case 2:
            q = {a, b, d, c};
            break;
        default:
            q = {a, b, c, d};
        }
        const auto [x, y, z, w] = q;
        return {{2.f * (z * x + w * y), 2.f * (y * z - x * w), (1.f - 2.f * x * x) - 2.f * y * y},
            {(1.f - 2.f * y * y) - 2.f * z * z,
                2.f * (x * y + w * z),
                2.f * (x * z - w * y),
                packed & 0x20000000 ? -1.f : 1.f}};
    }
    bool triangle_clusters(ByteSpan tables,
        ByteSpan lookup,
        ByteSpan packed,
        std::size_t faces,
        std::size_t vertices,
        std::vector<std::array<std::uint32_t, 3>> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const TriangleClusterSplit *split) {
        using model_geometry::u16;
        std::vector<std::array<std::uint32_t, 3>> result;
        result.reserve(faces);
        std::size_t expected_lookup = 0;
        if (tables.size() % 40 || lookup.size() % 2) {
            operation_failure = {"invalid_content",
                std::format(
                    "Native triangle table/lookup alignment is invalid: {} / {} bytes", tables.size(), lookup.size())};
            return false;
        }
        for (std::size_t at = 0; at < tables.size(); at += 40) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            if (split && at / 40 == split->base_clusters && result.size() != split->base_faces) {
                operation_failure = {
                    "invalid_content", "FF24 base cluster face count differs from the subdivision record"};
                return false;
            }
            const bool additional = split && at / 40 >= split->base_clusters;
            const auto vertex_base = additional ? split->base_vertices : 0;
            const auto vertex_limit = split && !additional ? split->base_vertices : vertices - vertex_base;

            std::uint32_t read_1;
            if (!u32(tables, at + 28, read_1, operation_failure)) {
                return false;
            }
            const auto start = std::size_t(read_1);
            const auto count = std::size_t(tables[at + 35]);
            const auto local = std::size_t(tables[at + 34]);
            if (!local || !count || start != expected_lookup || count > faces - result.size() ||
                std::size_t(start) + local > lookup.size() / 2) {
                operation_failure = {"invalid_content",
                    std::format(
                        "Native triangle cluster {} has local vertices {}, triangles {}, lookup start {} (expected {}), remaining faces {}, lookup entries {}",
                        at / 40,
                        local,
                        count,
                        start,
                        expected_lookup,
                        faces - result.size(),
                        lookup.size() / 2)};
                return false;
            }
            const auto width = static_cast<unsigned>(std::bit_width(std::uint32_t(local - 1)));
            std::uint32_t offset;
            if (!u32(tables, at + 36, offset, operation_failure)) {
                return false;
            }
            const auto length = (count * 3 * width + 7) / 8;
            if (offset > packed.size() || length > packed.size() - offset) {
                operation_failure = {"invalid_content",
                    std::format("Native triangle cluster {} packed range {}+{} exceeds {} bytes",
                        at / 40,
                        offset,
                        length,
                        packed.size())};
                return false;
            }
            for (std::size_t face = 0; face < count; ++face) {
                std::array<std::uint32_t, 3> tri{};
                for (std::size_t lane = 0; lane < 3; ++lane) {
                    std::uint32_t index = 0;
                    const auto begin = (face * 3 + lane) * width;
                    for (unsigned bit = 0; bit < width; ++bit) {
                        index |= std::uint32_t((packed[offset + (begin + bit) / 8] >> ((begin + bit) % 8)) & 1) << bit;
                    }
                    if (index >= local) {
                        operation_failure = {"invalid_content",
                            std::format("Native triangle cluster {} face {} lane {} local index {} exceeds {} entries",
                                at / 40,
                                face,
                                lane,
                                index,
                                local)};
                        return false;
                    }
                    std::uint16_t read_2;
                    if (!u16(lookup, (start + index) * 2, read_2, operation_failure)) {
                        return false;
                    }
                    tri[lane] = read_2;
                    if (tri[lane] >= vertex_limit) {
                        operation_failure = {"invalid_content",
                            std::format(
                                "Native triangle cluster {} face {} lane {} vertex {} exceeds {} source vertices",
                                at / 40,
                                face,
                                lane,
                                tri[lane],
                                vertex_limit)};
                        return false;
                    }
                    tri[lane] += static_cast<std::uint32_t>(vertex_base);
                }
                if (tri[0] == tri[1] || tri[0] == tri[2] || tri[1] == tri[2]) {
                    operation_failure = {"invalid_content",
                        std::format("Native triangle cluster {} face {} has repeated vertex indices [{}, {}, {}]",
                            at / 40,
                            face,
                            tri[0],
                            tri[1],
                            tri[2])};
                    return false;
                }
                result.push_back({tri[0], tri[2], tri[1]});
            }
            expected_lookup += local;
        }
        if (result.size() != faces) {
            operation_failure = {"invalid_content",
                std::format("Native triangle clusters decoded {} of {} declared faces", result.size(), faces)};
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native
