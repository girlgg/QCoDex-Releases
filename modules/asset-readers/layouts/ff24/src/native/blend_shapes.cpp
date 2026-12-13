#include "blend_shapes.hpp"
#include "model_geometry.hpp"
#include "model_record.hpp"
#include "xanim_layout.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <format>
namespace qcodex::asset_readers::ff24::native {
    namespace {
        bool source_array(const serialization::Memory &memory,
            std::size_t slot,
            std::size_t bytes,
            Bytes &output,
            bool &present,
            diagnostics::Failure &failure) {
            std::optional<std::size_t> address;
            if (!memory.resolve(slot, bytes, address, failure)) {
                return false;
            }
            present = address.has_value();
            if (!address) {
                output.clear();
                return true;
            }
            ByteSpan source;
            if (!memory.bytes(*address, bytes, source, failure)) {
                return false;
            }
            output.assign(source.begin(), source.end());
            return true;
        }
    }
    bool read_blend_shape_animation(const serialization::Memory &memory,
        std::size_t header_at,
        BlendShapeAnimation &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        ByteSpan header;
        BlendShapeAnimation result;
        const auto &layout = memory.animation_layout().root;
        if (!memory.bytes(header_at, layout.size, header, failure) ||
            !model_geometry::u16(header, layout.at("numframes"), result.last_frame, failure) ||
            !model_geometry::u16(header, layout.count_at("secondary_identifiers"), result.declared_weights, failure)) {
            return false;
        }
        result.header.assign(header.begin(), header.end());
        const auto original_count = (std::uint32_t(result.last_frame) + 1u) * result.declared_weights;
        if (std::bit_cast<std::int32_t>(original_count) < 0) {
            failure = {"invalid_animation", "FF24 blendshape frame-major count overflows its signed native extent"};
            return false;
        }
        if (!source_array(memory,
                header_at + layout.at("secondary_identifiers"),
                std::size_t(result.declared_weights) * 4,
                result.identifier_bytes,
                result.identifiers_present,
                failure) ||
            !source_array(memory,
                header_at + layout.at("secondary_values"),
                std::size_t(original_count) * 2,
                result.sample_bytes,
                result.samples_present,
                failure)) {
            return false;
        }
        for (std::size_t index = 0; index < result.identifier_bytes.size() / 4; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::uint32_t identifier;
            if (!u32(result.identifier_bytes, index * 4, identifier, failure)) {
                return false;
            }
            result.identifiers.push_back(identifier);
        }
        for (std::size_t index = 0; index < result.sample_bytes.size() / 2; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::uint16_t value;
            if (!model_geometry::u16(result.sample_bytes, index * 2, value, failure)) {
                return false;
            }
            result.samples.push_back(value);
        }
        output = std::move(result);
        return true;
    }
    bool read_surface_blend_shapes(const serialization::Memory &memory,
        std::size_t surface_header,
        SurfaceBlendShapes &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto &layouts = memory.model_layouts();
        const auto &layout = layouts.blend;
        std::optional<std::size_t> descriptor;
        if (!memory.resolve(surface_header + layouts.surface.at("blend_shape"), layout.size, descriptor, failure)) {
            return false;
        }
        SurfaceBlendShapes result;
        if (!descriptor) {
            output = std::move(result);
            return true;
        }
        result.present = true;
        ByteSpan header;
        std::uint16_t count;
        if (!memory.bytes(*descriptor, layout.size, header, failure) ||
            !u32(header, layout.at("buffer_offset"), result.shared_offset, failure) ||
            !u32(header, layout.at("byte_count"), result.shared_bytes, failure) ||
            !model_geometry::u16(header, layout.count_at("controls"), count, failure) ||
            !model_geometry::u16(header, layout.at("model_weight_count"), result.model_weights, failure) ||
            !model_geometry::u16(header, layout.at("control_bound"), result.control_boundary, failure)) {
            return false;
        }
        result.header.assign(header.begin(), header.end());
        for (std::size_t group = 0; group < result.vertex_groups.size(); ++group) {
            if (!model_geometry::u16(header,
                    layout.at(model_record::blend_vertex_counts[group]),
                    result.vertex_groups[group],
                    failure)) {
                return false;
            }
        }
        if (!source_array(memory,
                *descriptor + layout.at("controls"),
                std::size_t(count) * 2,
                result.control_bytes,
                result.controls_present,
                failure)) {
            return false;
        }
        if (count && !result.controls_present) {
            failure = {"missing_surface_blend_shape_controls",
                "FF24 surface blendshape descriptor declares controls with a null original array"};
            return false;
        }
        result.controls.reserve(count);
        for (std::size_t index = 0; index < count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::uint16_t control;
            if (!model_geometry::u16(result.control_bytes, index * 2, control, failure)) {
                return false;
            }
            result.controls.push_back(control);
        }
        output = std::move(result);
        return true;
    }
    bool read_surface_blend_shape_data(
        const SurfaceBlendShapes &source, ByteSpan shared, Bytes &output, diagnostics::Failure &failure) {
        Bytes result;
        if (source.present && source.shared_bytes) {
            if (source.shared_offset == UINT32_MAX) {
                failure = {"missing_surface_blend_shape_data",
                    "FF24 surface blendshape byte range has a missing shared-data offset"};
                return false;
            }
            ByteSpan bytes;
            if (!model_geometry::range(shared, source.shared_offset, source.shared_bytes, bytes, failure)) {
                return false;
            }
            result.assign(bytes.begin(), bytes.end());
        }
        output = std::move(result);
        return true;
    }
    bool read_model_blend_shapes(const serialization::Memory &memory,
        std::size_t header_at,
        ModelBlendShapes &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        ByteSpan model;
        std::optional<std::size_t> descriptor;
        if (!memory.bytes(header_at, 232, model, failure) ||
            !memory.resolve(header_at + 0xb0, 24, descriptor, failure)) {
            return false;
        }
        ModelBlendShapes result;
        result.model_header.assign(model.begin(), model.end());
        if (!descriptor) {
            output = std::move(result);
            return true;
        }
        result.present = true;
        ByteSpan header;
        std::uint16_t weights, mappings;
        if (!memory.bytes(*descriptor, 24, header, failure) ||
            !model_geometry::u16(header, 0, result.targets, failure) ||
            !model_geometry::u16(header, 2, weights, failure) || !model_geometry::u16(header, 4, mappings, failure)) {
            return false;
        }
        result.header.assign(header.begin(), header.end());
        bool identifiers_present, mappings_present;
        if (!source_array(memory,
                *descriptor + 8,
                std::size_t(weights) * 4,
                result.identifier_bytes,
                identifiers_present,
                failure) ||
            !source_array(
                memory, *descriptor + 16, std::size_t(mappings) * 8, result.mapping_bytes, mappings_present, failure)) {
            return false;
        }
        if ((weights && !identifiers_present) || (mappings && !mappings_present)) {
            failure = {"missing_dependency", "FF24 model blendshape descriptor has a required null array"};
            return false;
        }
        for (std::size_t index = 0; index < weights; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::uint32_t identifier;
            if (!u32(result.identifier_bytes, index * 4, identifier, failure)) {
                return false;
            }
            result.identifiers.push_back(identifier);
        }
        for (std::size_t index = 0; index < mappings; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            BlendShapeMapping mapping;
            if (!model_geometry::u16(result.mapping_bytes, index * 8, mapping.weight, failure) ||
                !model_geometry::u16(result.mapping_bytes, index * 8 + 2, mapping.target, failure) ||
                !model_geometry::f32(result.mapping_bytes, index * 8 + 4, mapping.threshold, failure)) {
                return false;
            }
            if (mapping.weight >= weights || mapping.target >= result.targets) {
                failure = {"invalid_blend_shape_mapping",
                    std::format("FF24 model blendshape row {} has weight {}/{} or target {}/{} out of range",
                        index,
                        mapping.weight,
                        weights,
                        mapping.target,
                        result.targets)};
                return false;
            }
            result.mappings.push_back(mapping);
        }
        output = std::move(result);
        return true;
    }
}
