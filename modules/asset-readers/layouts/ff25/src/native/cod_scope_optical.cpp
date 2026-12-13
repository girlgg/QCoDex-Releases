#include "cod_scope_optical.hpp"
#include <array>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        bool qualify_scope_optical(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &,
            std::span<const std::uint32_t>,
            std::optional<CodInputMismatch> &mismatch,
            MaterialError &) {
            // The PS has no layer-count or file-constant branch. Required image
            // operands are checked by the binding path, not an invented tuple.
            mismatch.reset();
            return true;
        }
        bool bind_scope_optical_images(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            std::uint32_t primary = 0;
            if (!packet.texture(42u, primary, failure, 40u)) {
                return false;
            }
            std::uint32_t relief = 0;
            if (!packet.texture(43u, relief, failure, 44u)) {
                return false;
            }
            // No forced linear/sRGB view or sampler override: retain the
            // actual typed image source. Native s8 publishing remains missing.
            output.textures.emplace("primary", material::TextureRef{primary, {}, {}});
            output.textures.emplace("relief", material::TextureRef{relief, {}, {}});
            return true;
        }
        bool bind_scope_optical_banks(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &,
            NativeMaterialBindings &,
            MaterialError &) {
            return true;
        }
    } // namespace
    bool qualify_scope_optical_pass(
        const material_evidence::Technique &technique, const NativePassState &state, MaterialError &failure) {
        const fastfile::ByteSpan header = technique.header.bytes;
        const auto layout = technique.source_layout.value_or(material_evidence::TechniqueCoordinates{});
        if (std::max({layout.attachments, layout.stage_mode, layout.variant_count}) >= header.size()) {
            failure = MaterialInputError(MaterialFailure::unresolved_source,
                "scope_optical_pass_state",
                "Selected optical technique lacks its original PSO state and variant count");
            return false;
        }
        if (header[layout.stage_mode] != 0) {
            failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                "scope_optical_pass_state",
                "Selected optical technique uses a native shader-stage assembly mode outside the verified VS/PS path");
            return false;
        }
        const material_evidence::TechniqueArray *variants = nullptr;
        for (const auto &array : technique.arrays) {
            if (array.offset == layout.variant_slot) {
                if (variants) {
                    failure = MaterialInputError(MaterialFailure::invalid_operand,
                        "scope_optical_pass_state",
                        "Selected optical technique has ambiguous format variant arrays");
                    return false;
                }
                variants = &array;
            }
        }
        if (!variants || header[layout.variant_count] == 0) {
            failure = MaterialInputError(MaterialFailure::unresolved_source,
                "scope_optical_pass_state",
                "Selected optical technique has no sourced format variant table");
            return false;
        }
        if (!layout.variant_stride || variants->stride != layout.variant_stride ||
            variants->count != header[layout.variant_count] ||
            variants->bytes.bytes.size() / layout.variant_stride != variants->count ||
            variants->bytes.bytes.size() % layout.variant_stride ||
            std::ranges::max(layout.variant_fields) >= layout.variant_stride) {
            failure = MaterialInputError(MaterialFailure::invalid_operand,
                "scope_optical_pass_state",
                "Selected optical technique variant table shape differs from its original count");
            return false;
        }
        // 原 PSO 的有效附件数来自 header+9f；未消费的行尾字节不限定。
        if (header[layout.attachments] != 3) {
            failure = MaterialInputError(MaterialFailure::unresolved_source,
                "scope_optical_pass_state",
                "Selected optical technique does not declare the verified three active color attachments");
            return false;
        }
        for (std::size_t index = 0; index < variants->count; ++index) {
            const auto row = variants->bytes.bytes.data() + index * layout.variant_stride;
            if (row[layout.variant_fields[0]] != 0x1a || row[layout.variant_fields[1]] != 4 ||
                row[layout.variant_fields[2]] != 0x28 || row[layout.variant_fields[3]] != 0x28 ||
                row[layout.variant_fields[4]] != 0x28) {
                failure = MaterialInputError(MaterialFailure::unresolved_source,
                    "scope_optical_pass_state",
                    "Selected optical technique includes a depth/color/sample variant outside the verified "
                    "three-target four-sample contract; no source-selected variant is available");
                return false;
            }
        }
        constexpr std::array<std::uint32_t, 3> additive{2, 2, 1};
        if (state.rt0.color != additive || state.rt0.alpha != additive || state.rt0.write_mask != 15 ||
            state.rt0.independent) {
            failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                "scope_optical_pass_state",
                "Selected optical technique does not use the verified shared ONE+ONE ADD RGB/alpha state "
                "and full color write mask");
            return false;
        }
        std::uint64_t raster;
        if (diagnostics::Failure read_failure; !fastfile::u64(header, layout.raster, raster, read_failure)) {
            failure = read_failure;
            return false;
        }
        if ((raster & 0x0c) != 0) {
            failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                "scope_optical_pass_state",
                "Selected optical technique requests wire fill or disabled depth clipping outside the verified "
                "solid/clipped execution contract");
            return false;
        }
        if ((raster & (std::uint64_t{1} << 35)) != 0) {
            failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                "scope_optical_pass_state",
                "Selected optical technique requests native depth-bounds behavior not prepared by this execution path");
            return false;
        }
        if (((raster >> 37) & 7) != 2) {
            failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                "scope_optical_pass_state",
                "Selected optical technique uses a native topology class outside the verified triangle path");
            return false;
        }
        if ((raster & 0x30) != 0) {
            failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                "scope_optical_pass_state",
                "Selected optical technique enables source raster bias outside the unbiased execution contract");
            return false;
        }
        return true;
    }
    const CodNativeProgram &cod_scope_optical_native() {
        static const CodNativeProgram value{"ff25.scope.optical.902b.sp", qualify_scope_optical};
        return value;
    }
    const CodProgramImages &cod_scope_optical_images() {
        static const CodProgramImages value{"ff25.scope.optical.902b.sp",
            bind_scope_optical_images,
            bind_scope_optical_banks,
            {"primary", "relief"},
            {},
            true};
        return value;
    }
    const MaterialParameters &cod_scope_optical_parameters() {
        static const MaterialParameters value{};
        return value;
    }
} // namespace qcodex::asset_readers::ff25::native
