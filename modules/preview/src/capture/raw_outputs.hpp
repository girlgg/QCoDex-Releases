#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/pipeline/scene_plan.hpp>
#include <qcodex/materials/image_uploads.hpp>

#include <filesystem>
#include "capture_geometry.hpp"
#include <qcodex/serialization/json.hpp>
#include <span>
namespace qcodex::preview {
    bool capture_input_provenance(const materials::PreparedMaterials &,
        const materials::PreparedImageUploads &,
        std::size_t first_material,
        std::string_view source_asset,
        glz::raw_json &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool raw_geometry_provenance(const pipeline::SceneGeometry &,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    struct RawOutputOwner {
        std::size_t material = 0;
        bool visible = false;
        std::vector<CaptureSourceMaterial> source_materials;
        glz::raw_json program, instance_inputs, bound_inputs;
    };
    struct CaptureFrameProvenance {
        std::uint64_t snapshot_session = 0, read_generation = 0;
        std::uint32_t slot = 0;
        bool gpu_completed = true, same_submission_as_png = true;
    };
    /// @brief PNG 同一提交的来源证据；子文档已由所属生产者编码，不经重新解析。
    struct RawOutputProvenance {
        CaptureIdentity identity;
        glz::raw_json material_inputs, geometry, device, capture_settings, environment;
        CaptureFrameProvenance frame;
        /// @brief 显式动画捕获的原生来源和前后两次骨骼求值证据。
        std::optional<glz::raw_json> animation;
    };
    struct RawCapturedOutput {
        std::string source, group, resource, native_resource;
        glz::raw_json descriptor;
        std::uint64_t usage = 0, staging_bytes = 0;
        std::string expected_file, status;
        std::optional<std::string> file, sha256, digest_scope, error, source_sha256;
        std::optional<std::uint64_t> bytes, source_bytes;
    };
    /// @brief 原始输出的已发布/部分发布事实；不把文件发布失败伪装为完整回滚。
    struct RawOutputManifest {
        std::string schema = "qcodex.raw-outputs/1", status = "failed", group;
        std::vector<std::size_t> owner_materials;
        std::uint64_t max_bytes = 0, peak_bytes = 0;
        RawOutputProvenance provenance;
        std::vector<RawCapturedOutput> outputs;
        std::string visual_acceptance = "pending";
        std::optional<std::vector<glz::raw_json>> owner_programs;
        std::optional<std::vector<RawOutputOwner>> selected_owners, visible_group_owners, contributors;
        std::optional<glz::raw_json> visible_meshes, prepared_input_resources, source_images, frame_inputs,
            camera_composition_frame_inputs;
        std::optional<std::uint32_t> recorded_slot;
        std::optional<std::string> prepared_input_scope, capture_settings_sha256, capture_settings_digest_format,
            shader_compiler, executable_sha256, output_directory, manifest_file, manifest_error, error;
    };
    RawOutputManifest save_raw_outputs(const std::filesystem::path &capture,
        std::vector<render::OutputBytes>,
        const pipeline::SceneOutputPlan &,
        RawOutputProvenance provenance,
        std::span<const CaptureMaterialSources>,
        std::stop_token,
        const std::function<bool(diagnostics::Failure &)> &verify);
} // namespace qcodex::preview

template<> struct glz::meta<qcodex::preview::RawOutputManifest> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
};
template<> struct glz::meta<qcodex::preview::RawCapturedOutput> : glz::meta<qcodex::preview::RawOutputManifest> {};
