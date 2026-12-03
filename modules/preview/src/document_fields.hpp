#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/preview/session.hpp>
#include <type_traits>

namespace qcodex::preview::document_detail {
// Ordered current-format value schema shared by reader and writer.
// Changing an existing field layout requires a document format version change.
#define QCP_FIELDS(Type, ...) \
    template<class A, class T> \
        requires std::is_same_v<std::remove_cv_t<T>, Type> \
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) { \
        return a(operation_failure, __VA_ARGS__); \
    }
    // Message identity is serialized only at this versioned user-document boundary.
    QCP_FIELDS(localization::Message, v.id, v.arguments, v.plural_count)
    QCP_FIELDS(localization::Argument, v.value)
    QCP_FIELDS(localization::TextSequence, v.parts)
    QCP_FIELDS(source::FormatIdentity, v.provider_id, v.family_id, v.format_version)
    QCP_FIELDS(asset::DataDiagnostic, v.code, v.message)
    QCP_FIELDS(asset::ProviderPayload, v.provider_id, v.format, v.version, v.bytes)
    QCP_FIELDS(asset::AssetRef,
        v.identity,
        v.adapter_revision,
        v.reader_revision,
        v.catalog_id,
        v.source_id,
        v.asset_id,
        v.source_generation,
        v.ordinal,
        v.source_path,
        v.source_revision,
        v.type_id,
        v.source_observation,
        v.native_key,
        v.payload,
        v.object_key)
    QCP_FIELDS(names::Source, v.repository, v.branch)
    QCP_FIELDS(names::Identity, v.source, v.generation)
    QCP_FIELDS(names::Failure, v.code, v.message)
    QCP_FIELDS(names::SnapshotState, v.identity, v.ready, v.error)
    QCP_FIELDS(asset::LabelTarget, v.kind, v.index)
    QCP_FIELDS(asset::LabelBaseline, v.target, v.key, v.value)
    QCP_FIELDS(asset::SourceComponent, v.path, v.size, v.revision)
    QCP_FIELDS(asset::DiscoveredReferenceNode, v.id, v.name, v.kind, v.type_id, v.diagnostic, v.ordinals, v.asset)
    QCP_FIELDS(asset::ReferenceEdge, v.from, v.to, v.field, v.kind)
    QCP_FIELDS(asset::ReferenceDiscovery, v.reader, v.part, v.coverage, v.nodes, v.edges)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SourceReceipt>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure,
                v.identity,
                v.adapter_revision,
                v.reader_revision,
                v.path,
                v.format,
                v.input_sha256,
                v.components,
                v.patched,
                v.observation_key,
                v.name_dictionary,
                v.label_baseline,
                v.dependencies,
                v.reference_discovery,
                v.reference_error)) {
            return false;
        }

        if constexpr (A::reading) {
            v.lease = a.lease();
        }
        return true;
    }
    template<class T> decltype(auto) receipt(T &value) {
        if constexpr (std::is_const_v<T>) {
            return static_cast<const asset::SourceReceipt &>(value);
        } else {
            return static_cast<asset::SourceReceipt &>(value);
        }
    }
    QCP_FIELDS(asset::BoneTransform, v.translation, v.rotation)
    QCP_FIELDS(asset::BoneTranslationBasis, v.offset, v.scale)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::Bone>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.identifier, v.name, v.parent, v.local, v.reference_world)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version <= 12 || a.document_version == 14) {
                return true;
            }
        }
        return a(operation_failure, v.translation_basis);
    }
    QCP_FIELDS(asset::BoneAttachmentFrame, v.identifier, v.bone, v.local)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SkeletonData>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.bones, v.ordinary_bone_count, v.root_count, v.bind_pose_verified, v.payload)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version <= 12 || a.document_version == 14) {
                return true;
            }
        }
        return a(operation_failure, v.attachment_frames);
    }
    QCP_FIELDS(asset::DeformationRestriction, v.reason, v.message)
    QCP_FIELDS(asset::SkinWeights, v.joints, v.weights, v.reference_pose_only)
    QCP_FIELDS(asset::MeshData,
        v.surface_index,
        v.material_slot,
        v.positions,
        v.normals,
        v.tangents,
        v.uvs,
        v.triangles,
        v.skin,
        v.payload)
    QCP_FIELDS(asset::ModelLod, v.index, v.surface_start, v.surface_count, v.unavailable_reason)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::ModelGeometry>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure,
                v.name,
                v.logical_key,
                v.selected_lod,
                v.lods,
                v.material_keys,
                v.meshes,
                v.skeleton,
                v.payload,
                v.skeleton_diagnostic)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 12) {
                return true;
            }
        }
        if (!a(operation_failure, v.source_units_per_meter)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 40 && !a.frostbite_v17_source_axis) {
                return true;
            }
        }
        return a(operation_failure, v.source_up_axis);
    }
    QCP_FIELDS(asset::SceneSkyInterval, v.next_ref, v.motion_ref, v.next_color, v.motion, v.displacement)
    QCP_FIELDS(asset::ScenePanoramaSky, v.profile, v.images, v.textures, v.panorama_uv, v.rotation_blend)
    QCP_FIELDS(asset::SceneSkyMaskBlend, v.color_ref, v.mask_ref, v.color, v.mask, v.position_width)
    QCP_FIELDS(asset::SceneSkyDistortion, v.vectors_ref, v.blend_ref, v.vectors, v.blend, v.sampling)
    QCP_FIELDS(asset::SceneSkyRegion, v.row, v.atlas, v.groups)
    QCP_FIELDS(asset::SceneEnvironmentOverrides, v.first_row, v.sky_atlases)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneSky>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure,
                v.map_metadata,
                v.material,
                v.timeline,
                v.image_ref,
                v.sample,
                v.radiance_scale,
                v.image)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 18) {
                return true;
            }
        }
        if (!a(operation_failure, v.intervals)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 40) {
                return true;
            }
        }
        if (!a(operation_failure, v.projection)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 61) {
                return true;
            }
        }
        if (!a(operation_failure, v.mask_blend)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 65) {
                return true;
            }
        }
        return a(operation_failure, v.distortion);
    }
    QCP_FIELDS(asset::ScenePartition, v.label, v.payload)
    QCP_FIELDS(asset::SceneInstance, v.mesh_index, v.partition, v.transform)
    QCP_FIELDS(asset::SceneModelLod, v.max_distance, v.meshes)
    QCP_FIELDS(asset::SceneModel, v.reference_vertical_fov_radians, v.lods)
    QCP_FIELDS(asset::SceneModelInstance, v.model_index, v.partition, v.transform, v.payload)
    QCP_FIELDS(asset::SceneWaterImage, v.source, v.image)
    QCP_FIELDS(asset::SceneWaterHeight, v.image, v.layer, v.scale)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWaterFlow>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.image, v.layer)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 60) {
                return true;
            }
        }
        return a(operation_failure, v.uses_alternate);
    }
    QCP_FIELDS(asset::SceneWaterSmoothness, v.base, v.distance_curve)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWaterSurfaceResponse>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.color, v.reflectance, v.textured)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 48) {
                return true;
            }
        }
        if (!a(operation_failure, v.color_configuration, v.color_texture, v.texture_reflectance)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 56) {
                return true;
            }
        }
        return a(operation_failure, v.smoothness);
    }
    QCP_FIELDS(
        asset::SceneWaterWave, v.wave_number, v.amplitude, v.angular_speed, v.horizontal_strength, v.direction, v.phase)
    QCP_FIELDS(asset::SceneWaterMovingNormal,
        v.configuration,
        v.texture,
        v.world_frequency,
        v.uv_scale,
        v.velocity_scale_bias,
        v.speed_multiplier,
        v.cell_frequency,
        v.cell_uv_scale,
        v.flow_mip_floor,
        v.slope_scale,
        v.image_declared)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWaterOpticalProfile>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.phase, v.scattering, v.absorption)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 47) {
                return true;
            }
        }
        if (!a(operation_failure, v.surface_response)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 52) {
                return true;
            }
        }
        if (!a(operation_failure, v.waves)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 60) {
                return true;
            }
        }
        return a(operation_failure, v.moving_normal);
    }
    QCP_FIELDS(asset::SceneWaterOpticalLayer, v.profile, v.mask, v.layer)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWaterOptics>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.source, v.profiles, v.masks, v.mask_uv)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 48) {
                return true;
            }
        }
        if (!a(operation_failure, v.surface_colors)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 56) {
                return true;
            }
        }
        if (!a(operation_failure, v.environment_brdf)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 57) {
                return true;
            }
        }
        if (!a(operation_failure, v.hg_phase)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 60) {
                return true;
            }
        }
        return a(operation_failure, v.moving_normals);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWaterTile>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.origin, v.mask, v.layer)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 23) {
                return true;
            }
        }
        if (!a(operation_failure, v.height)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 32) {
                return true;
            }
        }
        if (!a(operation_failure, v.optical_layers)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 53) {
                return true;
            }
        }
        if (!a(operation_failure, v.wave_fade_distance)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 59) {
                return true;
            }
        }
        return a(operation_failure, v.flow);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWater>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.source, v.tile_size, v.masks, v.tiles)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 23) {
                return true;
            }
        }
        if (!a(operation_failure, v.height_maps, v.height_uv)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 32) {
                return true;
            }
        }
        if (!a(operation_failure, v.optics)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 59) {
                return true;
            }
        }
        if (!a(operation_failure, v.flow_maps)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 60) {
                return true;
            }
        }
        return a(operation_failure, v.flow_velocity_scale, v.flow_texture_extent, v.moving_normal_distance);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneDirectionalLight>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.source, v.record_ids, v.direction, v.linear_rgb, v.intensity)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 44) {
                return true;
            }
        }
        return a(operation_failure, v.preview_radiance_scale);
    }
    QCP_FIELDS(asset::SceneDirectionalLightSelection, v.selector, v.light)
    QCP_FIELDS(asset::SceneDirectionalLighting, v.collision, v.rows)
    QCP_FIELDS(asset::SceneColorGrade, v.configuration, v.source, v.image_ref, v.image)
    QCP_FIELDS(asset::SceneVeil, v.configuration, v.weight, v.authored, v.clamp_hdr_input)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneLocalExposure>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure,
                v.configuration,
                v.weight,
                v.log_luminance_deadzone,
                v.weight_authored,
                v.deadzone_authored,
                v.blend)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 79) {
                return true;
            }
        }
        return a(operation_failure, v.pyramid_guide);
    }
    QCP_FIELDS(asset::SceneAtmosphericFog,
        v.configuration,
        v.source,
        v.image_ref,
        v.curve,
        v.start_distance,
        v.half_distance,
        v.range,
        v.height_base,
        v.height_half_distance,
        v.height_clamp_depth,
        v.height_density_add,
        v.direction,
        v.rayleigh_albedo,
        v.mie_albedo,
        v.mie_blend,
        v.mie_anisotropy,
        v.extinction_neutral_blend,
        v.scattering_radiance,
        v.rayleigh_phase_scale)
    QCP_FIELDS(asset::SceneWeatherRain, v.curve_configuration, v.strength)
    QCP_FIELDS(asset::SceneWeatherRainKnot, v.phase, v.value, v.interpolation, v.polynomial)
    QCP_FIELDS(asset::SceneWeatherRainCurve, v.curve_configuration, v.knots, v.scale)
    QCP_FIELDS(asset::SceneWeatherTiming, v.duration_minutes, v.duration_milliseconds, v.end_policy)
    QCP_FIELDS(asset::SceneWeatherLayerImages,
        v.slot, v.source, v.override_images, v.colour_reflectance, v.normal_surface, v.coverage, v.emission)
    QCP_FIELDS(asset::SceneWeatherLocalMaskRamps, v.slope_only, v.smoothness_weighted)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWeatherSpatialSurface>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.slope_bias, v.smoothness_exponent)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 100) {
                v.local_mask_ramps.reset();
                return true;
            }
        }
        if (!a(operation_failure, v.local_mask_ramps)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 102) {
                v.occlusion_bias.reset();
                return true;
            }
        }
        return a(operation_failure, v.occlusion_bias);
    }
    QCP_FIELDS(asset::SceneWeatherSpatialSampling,
        v.reflectance, v.smoothness, v.normal_scale, v.emission_scale, v.emission_rgb, v.coverage_target)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWeatherSpatialLayer>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.frame_slot, v.author_enabled, v.images, v.world_uv_scale,
                v.coverage_transition_width, v.coverage_ramp, v.surface_weights)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 101) {
                v.sampling.reset();
                return true;
            }
        }
        return a(operation_failure, v.sampling);
    }
    QCP_FIELDS(asset::SceneWeatherSpatialDefaults,
        v.lower_layer_amount, v.classified_layer_amount, v.height_mask_amount)
    QCP_FIELDS(asset::SceneWeatherVolumeBounds, v.center, v.axes, v.extents)
    QCP_FIELDS(asset::SceneWeatherVolumeSecondaryProjection, v.extent, v.scale, v.offset, v.border, v.slot_empty, v.image)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWeatherVolumeClassifiedInput>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.edge_reciprocal_width, v.priority, v.contributes_base, v.subtracts_projection,
                v.projection_extent, v.projection_scale, v.projection_offset, v.projection_border,
                v.projection_image_index, v.projection_slot_empty, v.projection_image)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 107) {
                v.secondary_projection_image_index.reset();
                return true;
            }
        }
        if (!a(operation_failure, v.secondary_projection_image_index)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 108) {
                v.secondary_projection.reset();
                return true;
            }
        }
        return a(operation_failure, v.secondary_projection);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWeatherVolume>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.bounds, v.classified_layer_amount, v.lower_layer_amount)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 104) {
                v.classified_input.reset();
                return true;
            }
        }
        return a(operation_failure, v.classified_input);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWeatherRow>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.row, v.state, v.configuration, v.base_wetness)) {
            return false;
        }
        if constexpr (A::reading) {
            v.surface_enabled = true;
            v.rain_curve.reset();
            v.surface_layer_images.clear();
            v.spatial_layers.clear();
            v.spatial_defaults.reset();
            v.spatial_volume_count.reset();
            v.spatial_volumes.clear();
            if (a.document_version < 34) {
                v.constant_rain.reset();
                return true;
            }
        }
        if (!a(operation_failure, v.constant_rain)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 46) {
                return true;
            }
        }
        if (!a(operation_failure, v.surface_enabled)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 49) {
                return true;
            }
        }
        if (!a(operation_failure, v.rain_curve)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 77) {
                return true;
            }
        }
        if (!a(operation_failure, v.timing)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 96) {
                return true;
            }
        }
        if (!a(operation_failure, v.surface_layer_images)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 98) {
                return true;
            }
        }
        if (!a(operation_failure, v.spatial_layers)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 99) {
                return true;
            }
        }
        if (!a(operation_failure, v.spatial_defaults)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 102) {
                return true;
            }
        }
        if (!a(operation_failure, v.spatial_volume_count)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 103) {
                return true;
            }
        }
        return a(operation_failure, v.spatial_volumes);
    }
    QCP_FIELDS(asset::SceneImageSource, v.source, v.image)
    QCP_FIELDS(asset::SceneWeatherSparseVariant, v.coordinate_scales, v.index_image, v.lookup_image)
    QCP_FIELDS(asset::SceneWeatherSparseTile, v.slot, v.base_variant_count, v.replacement, v.variants)
    QCP_FIELDS(asset::SceneWeatherSparseTiles, v.grid_selector, v.control_byte, v.tiles)
    QCP_FIELDS(asset::SceneWeatherDepthNode, v.first_child, v.height)
    QCP_FIELDS(asset::SceneWeatherDepthTile, v.source, v.index, v.minimum_xy, v.extent, v.nodes)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWeatherDepthSetup>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.authored_height_range, v.edge_texels, v.cascade_steps)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 106) {
                v.authored_tiles.reset();
                v.tiles.clear();
                return true;
            }
        }
        return a(operation_failure, v.authored_tiles, v.tiles);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneWeather>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.rows)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 97) {
                v.surface_layer_textures.clear();
                v.dynamic_depth.reset();
                return true;
            }
        }
        if (!a(operation_failure, v.surface_layer_textures)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 105) {
                v.dynamic_depth.reset();
                return true;
            }
        }
        if (!a(operation_failure, v.dynamic_depth)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 109) {
                return true;
            }
        }
        return a(operation_failure, v.sparse_tiles);
    }
    QCP_FIELDS(asset::SceneSkySvdVariant,
        v.mask, v.stream_key, v.coefficients, v.basis, v.coefficient_bias, v.coefficient_scale,
        v.basis_bias, v.boundary_coefficients)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneSkySvdBlocks>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure, v.indirection, v.atlas, v.cell_scale, v.indirection_scale, v.atlas_inv_extent)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 90) {
                return true;
            }
        }
        return a(failure, v.secondary_distance);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneSkySvd>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure,
                v.detail_mask,
                v.height_map,
                v.coefficients,
                v.basis,
                v.minimum_xy,
                v.maximum_xy,
                v.normal_offset,
                v.column_height_ranges,
                v.height_uv,
                v.basis_uv,
                v.depth_uv,
                v.coefficient_bias,
                v.coefficient_scale,
                v.basis_bias,
                v.lighting_colors)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 89) {
                return true;
            }
        }
        if (!a(failure, v.boundary_coefficients, v.blocks)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 91) {
                return true;
            }
        }
        if (!a(failure, v.variants)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 94) {
                return true;
            }
        }
        if (!a(failure, v.baked_volume_blend_radius)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 95) {
                return true;
            }
        }
        return a(failure, v.boundary_projection);
    }
    QCP_FIELDS(asset::SceneReflectionProbeResponse,
        v.radiance,
        v.orientation,
        v.directional_edge_fade,
        v.bypass_parallax,
        v.limit_to_scene_irradiance,
        v.runtime_selection)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneReflectionProbe>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure,
                v.candidate,
                v.descriptor,
                v.priority,
                v.statically_disabled,
                v.origin,
                v.center,
                v.half_extent,
                v.axes,
                v.negative_fade_width,
                v.positive_fade_width,
                v.parallax_planes)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 85) {
                return true;
            }
        }
        if (!a(failure, v.octahedron)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 86) {
                return true;
            }
        }
        return a(failure, v.response);
    }
    QCP_FIELDS(asset::SceneReflectionProbePartition, v.partition, v.source, v.probes)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneReflectionProbes>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure, v.partitions, v.angular_lut, v.roughness_lut)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 85) {
                return true;
            }
        }
        if (!a(failure, v.octahedra)) {
            return false;
        }
        if constexpr (A::reading) {
            // 早期反射探针归档曾将原格式 0x32 标记为 signed，原 BC6H 块未改变。
            for (auto &octahedron : v.octahedra) {
                if (octahedron.image.internal_format == 0x32 && octahedron.image.dxgi_format == 96) {
                    octahedron.image.dxgi_format = 95;
                }
            }
            if (a.document_version < 86) {
                return true;
            }
        }
        return a(failure, v.environment_brdf);
    }
    QCP_FIELDS(asset::SceneGlobalWind,
        v.configuration,
        v.entities,
        v.flow,
        v.ripple,
        v.direction,
        v.speed,
        v.cell_size,
        v.noise_frequency,
        v.angular_noise_radians,
        v.speed_encoding_scale)
    QCP_FIELDS(asset::SceneEnvironmentCellBounds, v.center, v.half_extent)
    QCP_FIELDS(asset::SceneWeatherProjection, v.depth, v.projection, v.depth_jitter, v.radius)
    QCP_FIELDS(asset::SceneProjectedWeatherRegion, v.bounds, v.has_geometry, v.projection)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneProjectedWeather>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if constexpr (A::reading) {
            if (a.map_document_version() < 69) {
                auto &region = v.regions.emplace_back();
                region.has_geometry = true;
                auto &projection = region.projection.emplace();
                return a(failure,
                    v.configuration,
                    projection.depth,
                    v.rain,
                    projection.projection,
                    projection.depth_jitter,
                    projection.radius,
                    v.wetness,
                    v.rain_strength,
                    v.receivers);
            }
        }
        return a(failure, v.configuration, v.rain, v.wetness, v.rain_strength, v.regions, v.receivers);
    }
    QCP_FIELDS(asset::SceneCloudProfile, v.type_map, v.profiles)
    QCP_FIELDS(asset::SceneCloudBlendSphere,
        v.center,
        v.direction,
        v.squared_radius,
        v.distance_scale,
        v.distance_offset,
        v.direction_scale,
        v.direction_offset,
        v.fixed_direction,
        v.view_direction)
    QCP_FIELDS(asset::SceneCloudBlendExclusion, v.axes, v.center, v.half_extent, v.negative_scale, v.positive_scale)
    QCP_FIELDS(asset::SceneCloudBlendShape, v.planes, v.plane_scales, v.sphere, v.exclusions)
    QCP_FIELDS(asset::SceneCloudBlendRegion, v.shape, v.priority, v.weight, v.gain)
    QCP_FIELDS(asset::SceneCloudGainField,
        v.source,
        v.fallback_gain,
        v.minimum,
        v.maximum,
        v.grid_origin,
        v.grid_step,
        v.grid_extent,
        v.grid,
        v.cells,
        v.local_regions,
        v.global_regions,
        v.shapes)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneCloudDirectLight>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure,
                v.configuration,
                v.phase_table,
                v.gain,
                v.anisotropy,
                v.shadow_density_scale,
                v.shadow_distance)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 75) {
                return true;
            }
        }
        return a(failure, v.phase_coefficients, v.jittered_shadow);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneCloudRgbNoise>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure, v.noise_volume, v.color, v.frequencies, v.density, v.exponent, v.lod_scale)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 73) {
                return true;
            }
        }
        return a(failure, v.direct_light);
    }
    QCP_FIELDS(asset::SceneCloudLinearNoise, v.offset, v.center)
    QCP_FIELDS(asset::SceneCloudJitter, v.texture)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneCloudOptics>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure, v.type_map, v.profiles, v.noise_volume, v.color, v.phase_anisotropy, v.density, v.noise)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 51) {
                return true;
            }
        }
        if (!a(failure, v.linear_noise)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 72) {
                return true;
            }
        }
        if (!a(failure, v.ambient_occlusion_scale)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 75) {
                return true;
            }
        }
        return a(failure, v.direct_light);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneCloudShape>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure, v.source, v.image_ref, v.distance_field, v.minimum, v.extent)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 31) {
                return true;
            }
        }
        if (!a(failure, v.optics)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 35) {
                return true;
            }
        }
        if (!a(failure, v.profile)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 37) {
                return true;
            }
        }
        return a(failure, v.rgb_noise);
    }
    QCP_FIELDS(asset::SceneWeatherClouds, v.shapes, v.rows)
    QCP_FIELDS(asset::SceneLocalLightSoftDistance,
        v.width,
        v.near_offset,
        v.radiance_scale,
        v.camera_fade_start,
        v.camera_fade_length)
    QCP_FIELDS(asset::SceneLocalLightCameraWindow,
        v.fade_in_start,
        v.fade_in_end,
        v.fade_out_start,
        v.fade_out_end,
        v.reverse_fade_out)
    QCP_FIELDS(asset::SceneLocalLightFiniteSegment, v.width, v.near_offset, v.radiance_scale)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneSpotLight>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure,
                v.record_id,
                v.position,
                v.direction,
                v.segment,
                v.linear_rgb,
                v.intensity,
                v.radius,
                v.fade_fraction,
                v.cone_axis_offset,
                v.cone_scale,
                v.cone_bias)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 39) {
                return true;
            }
        }
        if (!a(failure, v.soft_distance)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 81) {
                return true;
            }
        }
        if (!a(failure, v.camera_window)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 82) {
                return true;
            }
        }
        return a(failure, v.finite_segment);
    }
    QCP_FIELDS(asset::ScenePointLightCone, v.direction, v.scale, v.bias)
    QCP_FIELDS(asset::SceneLightProfileBinding, v.layer, v.azimuth_reference, v.azimuth_tangent)
    QCP_FIELDS(asset::SceneLightProfile, v.source, v.image)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::ScenePointLight>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure,
                v.source,
                v.source_offset,
                v.position,
                v.linear_rgb,
                v.intensity,
                v.radius,
                v.preview_radiance_scale)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 46) {
                return true;
            }
        }
        if (!a(failure, v.cone)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 49) {
                return true;
            }
        }
        return a(failure, v.profile);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneAreaSpotLight>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure,
                v.source,
                v.source_offset,
                v.position,
                v.half_tangent,
                v.half_bitangent,
                v.cone_origin,
                v.linear_rgb,
                v.cone,
                v.radiance,
                v.radius,
                v.preview_radiance_scale)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 48) {
                return true;
            }
        }
        return a(failure, v.diffuse, v.specular);
    }
    QCP_FIELDS(asset::SceneRectangularLight,
        v.source,
        v.source_offset,
        v.position,
        v.half_tangent,
        v.half_bitangent,
        v.linear_rgb,
        v.radiance,
        v.radius,
        v.preview_radiance_scale,
        v.diffuse,
        v.specular)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneAreaLighting>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure, v.transforms, v.integrals, v.spot_lights)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 50) {
                return true;
            }
        }
        return a(failure, v.rectangular_lights);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneLocalLighting>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure, v.source, v.spot_lights)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 45) {
                return true;
            }
        }
        if (!a(failure, v.point_lights)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 47) {
                return true;
            }
        }
        if (!a(failure, v.area)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 49) {
                return true;
            }
        }
        return a(failure, v.profiles);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneDecalImages>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure,
                v.material_binding,
                v.material,
                v.mask,
                v.color_image,
                v.coverage_image,
                v.modulation_image,
                v.mask_image,
                v.modulation_color)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 43) {
                return true;
            }
        }
        if (!a(operation_failure, v.surface_image, v.projected_normal_strength)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 45) {
                return true;
            }
        }
        if (!a(operation_failure, v.projected_reflectance_range, v.projected_gloss_range)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 55) {
                if (v.mask.asset_id.empty()) {
                    v.mask_origin = v.mask_image == v.coverage_image ? asset::SceneDecalMaskOrigin::coverage
                                                                     : asset::SceneDecalMaskOrigin::code_image;
                }
                return true;
            }
        }
        return a(operation_failure, v.mask_origin);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneDecalTexture>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if constexpr (A::reading) {
            if (a.map_document_version() < 80) {
                auto image = std::make_shared<asset::ImageData>();
                if (!a(operation_failure, v.source, *image)) {
                    return false;
                }
                v.image = std::move(image);
                return true;
            }
        }
        return a(operation_failure, v.source, v.image);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneDecalProjection>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure,
                v.record_index,
                v.images,
                v.projection_rows,
                v.facing,
                v.surface_uv,
                v.mask_uv,
                v.edge_fade,
                v.mask_range)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 28) {
                return true;
            }
        }
        if (!a(operation_failure, v.center, v.plane_radius, v.opacity, v.distance_scale, v.distance_class)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 54) {
                return true;
            }
            if (a.map_document_version() == 54) {
                bool additive_normal = false;
                if (!a(operation_failure, additive_normal)) {
                    return false;
                }
                v.normal_mode = additive_normal ? asset::SceneDecalNormalMode::add_vector
                                                : asset::SceneDecalNormalMode::interpolate;
                return true;
            }
        }
        return a(operation_failure, v.normal_mode);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneDecals>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.zone, v.source_count, v.images, v.volumes)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 28) {
                return true;
            }
        }
        if (!a(operation_failure, v.textures)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 42) {
                return true;
            }
        }
        return a(operation_failure, v.partition);
    }
    QCP_FIELDS(asset::SceneBakedSample, v.rows, v.origin, v.span)
    QCP_FIELDS(asset::SceneBakedPlacement, v.instance, v.sample)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneBakedLighting>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.zone, v.sample_count, v.lighting, v.high_bands)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 28) {
                return true;
            }
        }
        if (!a(operation_failure, v.samples, v.placements)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 30) {
                return true;
            }
        }
        if (!a(operation_failure, v.bands)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 44) {
                return true;
            }
        }
        return a(operation_failure, v.partition);
    }
    QCP_FIELDS(asset::SceneSurfaceLightmap::Receiver, v.mesh, v.coordinates)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneSurfaceLightmap>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.zone, v.weight, v.lighting, v.direction, v.receivers)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 41) {
                return true;
            }
        }
        return a(operation_failure, v.partition, v.layer);
    }
    QCP_FIELDS(asset::SceneSkyFallbackTextures, v.source, v.stream_key, v.dc, v.bands)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneFallbackProbeState>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure, v.coefficients, v.selection_mask, v.scale_exponent)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 92) {
                return true;
            }
        }
        return a(failure, v.sky_texture_gate, v.sky_textures);
    }
    QCP_FIELDS(asset::SceneFallbackProbeRegion, v.center, v.half_extent)
    QCP_FIELDS(asset::SceneFallbackProbeViewRegions, v.rows, v.first_on_miss)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneFallbackProbes>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.inline_probe, v.variants, v.states)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 87) {
                return true;
            }
        }
        if (!a(operation_failure, v.lighting_state_limit)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 93) {
                return true;
            }
        }
        return a(operation_failure, v.root_view_regions);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneCloudProbeGain>
    bool fields(A &a, T &v, diagnostics::Failure &failure) {
        if (!a(failure, v.configuration, v.gain, v.authored)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 70) {
                return true;
            }
        }
        if (!a(failure, v.world_fallback_partition)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 71) {
                return true;
            }
        }
        return a(failure, v.camera_phase);
    }
    /** @brief 地图分支在公共 v39 场景字段之后保存的环境输入。 */
    template<class A, class T>
    bool map_environment_fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if constexpr (A::reading) {
            if (a.map_document_version() < 50) {
                return true;
            }
        }
        if (!a(operation_failure, v.weather_clouds)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 58) {
                return true;
            }
        }
        if (!a(operation_failure, v.sky_alternatives, v.sky_regions)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 62) {
                return true;
            }
        }
        if (!a(operation_failure, v.directional_lighting)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 63) {
                return true;
            }
        }
        if (!a(operation_failure, v.environment_overrides)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 66) {
                return true;
            }
        }
        if (!a(operation_failure, v.fallback_probes)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 67) {
                return true;
            }
        }
        if (!a(operation_failure, v.atmospheric_fog_states)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 68) {
                return true;
            }
        }
        if (!a(operation_failure, v.cloud_probe_gain)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 72) {
                return true;
            }
        }
        if (!a(operation_failure, v.cloud_jitter)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 74) {
                return true;
            }
        }
        if (!a(operation_failure, v.veil)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 76) {
                return true;
            }
        }
        if (!a(operation_failure, v.cloud_gain_field)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 78) {
                return true;
            }
        }
        return a(operation_failure, v.local_exposure);
    }
    QCP_FIELDS(asset::SceneVirtualTextureLayerRange,
        v.width,
        v.height,
        v.dxgi_format,
        v.byte_offset,
        v.storage_bytes,
        v.encoded_bytes,
        v.native_format)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneVirtualTexturePage>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.stream_key, v.decoded_layers)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 112) {
                return true;
            }
        }
        if (!a(operation_failure, v.stream_layers)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 113) {
                return true;
            }
        }
        return a(operation_failure, v.stream_diagnostic);
    }
    QCP_FIELDS(asset::SceneVirtualTextureSet, v.selector, v.pages)
    QCP_FIELDS(asset::SceneVirtualTextureSource, v.source, v.minimum, v.extent, v.sets)
    QCP_FIELDS(asset::SceneTerrainDecalPage, v.index, v.subindex)
    QCP_FIELDS(asset::SceneTerrainDecalPlacement,
        v.center,
        v.half_axis_u,
        v.half_axis_v,
        v.page,
        v.definition,
        v.blend_selector,
        v.flip_u,
        v.flip_v,
        v.tint,
        v.saturation)
    QCP_FIELDS(asset::SceneTerrainDecalGroup, v.range_counts, v.placements)
    QCP_FIELDS(asset::SceneTerrainDecalRegion, v.groups, v.diagnostic)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneTerrainTextureBindings>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.source, v.enabled, v.images, v.layers, v.procedural_decals)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 114) {
                return true;
            }
        }
        if (!a(operation_failure, v.projected_decals)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 115) {
                return true;
            }
        }
        return a(operation_failure, v.projected_decal_regions);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SceneGeometry>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure,
                v.logical_key,
                v.meshes,
                v.material_keys,
                v.instances,
                v.models,
                v.model_instances,
                v.partitions,
                v.diagnostics)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 12) {
                return true;
            }
        }
        if (!a(operation_failure, v.source_units_per_meter)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.frostbite_v17_source_axis) {
                return a(operation_failure, v.source_up_axis);
            }
            if (a.document_version < 17) {
                return true;
            }
        }
        if (!a(operation_failure, v.sky, v.sky_issue)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 19) {
                return true;
            }
        }
        if (!a(operation_failure, v.water)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 20) {
                return true;
            }
        }
        if (!a(operation_failure, v.directional_light)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 21) {
                return true;
            }
        }
        if (!a(operation_failure, v.color_grade)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 22) {
                return true;
            }
        }
        if (!a(operation_failure, v.atmospheric_fog)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 24) {
                return true;
            }
        }
        if (!a(operation_failure, v.cloud_shape)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 25) {
                return true;
            }
        }
        if (!a(operation_failure, v.local_lighting)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 26) {
                return true;
            }
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 42) {
                std::optional<asset::SceneDecals> primary_decals;
                if (!a(operation_failure, primary_decals)) {
                    return false;
                }
                if (primary_decals) {
                    v.decals.push_back(std::move(*primary_decals));
                }
            } else if (!a(operation_failure, v.decals)) {
                return false;
            }
        } else if (!a(operation_failure, v.decals)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 27) {
                return true;
            }
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 44) {
                std::optional<asset::SceneBakedLighting> volume;
                if (!a(operation_failure, volume)) {
                    return false;
                }
                if (volume) {
                    v.baked_lighting.push_back(std::move(*volume));
                }
            } else if (!a(operation_failure, v.baked_lighting)) {
                return false;
            }
        } else if (!a(operation_failure, v.baked_lighting)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 29) {
                return true;
            }
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 41) {
                std::optional<asset::SceneSurfaceLightmap> atlas;
                if (!a(operation_failure, atlas)) {
                    return false;
                }
                if (atlas) {
                    v.surface_lightmaps.push_back(std::move(*atlas));
                }
            } else if (!a(operation_failure, v.surface_lightmaps)) {
                return false;
            }
        } else if (!a(operation_failure, v.surface_lightmaps)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 33) {
                return true;
            }
        }
        if (!a(operation_failure, v.weather)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 36) {
                return true;
            }
        }
        if (!a(operation_failure, v.global_wind)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 38) {
                return true;
            }
        }
        if (!a(operation_failure, v.projected_weather)) {
            return false;
        }
        if (!map_environment_fields(a, v, operation_failure)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 40) {
                return true;
            }
        }
        if (!a(operation_failure, v.source_up_axis)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 43) {
                return true;
            }
        }
        if (!a(operation_failure, v.panorama_sky)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 84) {
                return true;
            }
        }
        if (!a(operation_failure, v.reflection_probes)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 88) {
                return true;
            }
        }
        if (!a(operation_failure, v.sky_svd)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 110) {
                return true;
            }
        }
        if (!a(operation_failure, v.virtual_texture)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 111) {
                return true;
            }
        }
        return a(operation_failure, v.terrain_texture_bindings);
    }
    QCP_FIELDS(asset::ImageMip, v.level, v.width, v.height, v.depth, v.array_layers, v.bytes)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::ImageData>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        // 磁盘保留既有的选中载荷及后缀字段；编码直接借用，解码后只留下一个拥有者。
        std::vector<std::uint8_t> selected_bytes;
        std::vector<asset::ImageMip> suffix;
        const auto selected = [&]() -> decltype(auto) {
            if constexpr (A::reading) {
                return (selected_bytes);
            } else {
                return v.native_payload();
            }
        };
        const auto mips = [&]() -> decltype(auto) {
            if constexpr (A::reading) {
                return (suffix);
            } else {
                return v.native_mips();
            }
        };
        if (!a(operation_failure,
                v.logical_key,
                v.source,
                v.source_sha256,
                v.internal_format,
                v.dxgi_format,
                v.width,
                v.height,
                v.depth,
                v.array_layers,
                v.mip_count,
                v.dimension,
                v.srgb,
                v.mip_selectable,
                v.selected_mip,
                selected(),
                mips(),
                v.pixel_width,
                v.pixel_height,
                v.rgba,
                v.name,
                v.diagnostic,
                v.native_preview_omitted)) {
            return false;
        }
        if constexpr (A::reading) {
            if (!suffix.empty()) {
                if (selected_bytes != suffix.front().bytes) {
                    operation_failure = {"document_invalid", "Selected image bytes differ from its mip suffix"};
                    return false;
                }
                v.set_native_mips(std::move(suffix));
            } else {
                v.set_native_payload(std::move(selected_bytes));
            }
        }
        return true;
    }
    QCP_FIELDS(material::SamplerState, v.address_u, v.address_v, v.address_w, v.min_filter, v.mag_filter, v.mip_filter)
    QCP_FIELDS(material::SamplerOverride, v.address_u, v.address_v, v.address_w, v.filter)
    QCP_FIELDS(material::TextureRef, v.image, v.view, v.sampler)
    QCP_FIELDS(material::StencilFace, v.compare, v.fail, v.depth_fail, v.pass)
    QCP_FIELDS(material::StencilState, v.read_mask, v.write_mask, v.front, v.back)
    QCP_FIELDS(material::DepthStencilState, v.depth_test, v.depth_write, v.compare, v.stencil)
    QCP_FIELDS(
        material::StateOverride, v.blend, v.depth, v.depth_stencil, v.stencil_reference, v.two_sided, v.alpha_cutoff)
    QCP_FIELDS(material::SourceIdentity, v.format, v.adapter_revision)
    QCP_FIELDS(material::SourceRecord, v.identity, v.format, v.version, v.status, v.reason)
    QCP_FIELDS(material::MatchInfo, v.adapter, v.profile, v.rule_id, v.status, v.evidence, v.notes)
    QCP_FIELDS(material::PreviewBasisFields, v.anchor, v.axis_u, v.axis_v, v.axis_w)
    QCP_FIELDS(material::PreviewBasisInput, v.point, v.axis_signs, v.outputs, v.paired_caps, v.duplicate_single, v.note)
    QCP_FIELDS(material::InstanceDesc,
        v.algorithm,
        v.program,
        v.label,
        v.textures,
        v.params,
        v.state,
        v.matched,
        v.source_record,
        v.preview_geometry)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, material::VertexMaterialInputs>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.colors, v.texcoords, v.normal_transforms, v.material_values)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 14) {
                return true;
            }
        }
        return a(operation_failure, v.positions, v.source_buffer);
    }
    QCP_FIELDS(material::InstanceMaterialInputs, v.values)
    QCP_FIELDS(asset::MaterialTextureSlot, v.index, v.image, v.diagnostic)
    QCP_FIELDS(material::SupportIssue, v.severity, v.stage, v.code, v.behavior, v.reason)
    QCP_FIELDS(material::SupportAssessment, v.checked, v.level, v.issues)
    QCP_FIELDS(asset::MaterialResolution, v.technique, v.instance, v.diagnostic, v.source_preparation, v.support)
    QCP_FIELDS(asset::MaterialAdaptation, v.selected, v.candidates)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::MaterialData>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure,
                v.logical_key,
                v.texture_slots,
                v.diagnostics,
                v.payload,
                v.adaptation,
                v.name,
                v.base_color,
                v.inspection_json)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.map_document_version() < 64) {
                return true;
            }
        }
        return a(operation_failure, v.native_read_only_blend);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::MaterialImage>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.description, v.payload, v.diagnostic)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 42) {
                return true;
            }
        }
        return a(operation_failure, v.source_asset_id);
    }
    QCP_FIELDS(asset::MaterialInstancePreparation, v.source, v.placement, v.inputs, v.diagnostic)
    QCP_FIELDS(asset::MaterialVertexPreparation,
        v.mesh_index,
        v.rule_id,
        v.algorithm,
        v.program,
        v.variant,
        v.inputs,
        v.diagnostic,
        v.instance_channels,
        v.instances,
        v.selected)
    QCP_FIELDS(asset::ModelMaterialBinding, v.slot, v.material, v.diagnostic, v.vertex_candidates)
    QCP_FIELDS(asset::AppearanceData, v.model_slots, v.materials, v.images, v.inspection_json)
    QCP_FIELDS(asset::SourceProperty, v.name, v.value)
    QCP_FIELDS(asset::MeshSourceData, v.properties, v.uv_layers, v.color_layers)
    QCP_FIELDS(asset::MaterialSourceSlot, v.index, v.image, v.cast_slot)
    QCP_FIELDS(asset::MaterialSourceData, v.name, v.fields_json, v.texture_slots)
    QCP_FIELDS(asset::ModelSourceData, v.properties, v.skeleton_properties, v.bone_properties, v.meshes, v.materials)
    QCP_FIELDS(asset::RecordField, v.offset, v.width, v.role, v.value)
    QCP_FIELDS(asset::RecordDependency, v.slot_offset, v.target_type, v.reference, v.edge_kind)
    QCP_FIELDS(asset::RecordData,
        v.logical_key,
        v.type_name,
        v.pool_enum,
        v.record_size,
        v.domain,
        v.native_key,
        v.bytes,
        v.fields,
        v.dependencies,
        v.diagnostics,
        v.truncated,
        v.native_rejected)
    QCP_FIELDS(asset::SourceRecord, receipt(v), v.asset, v.record)
    QCP_FIELDS(asset::SourceImage, receipt(v), v.asset, v.image)
    QCP_FIELDS(asset::SourceModel, receipt(v), v.asset, v.model, v.appearance, v.native_export)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SourceScene>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, receipt(v), v.asset, v.scene, v.appearance)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.geometry_document_version() < 41) {
                if (a.geometry_document_version() == 40 || a.frostbite_v17_source_axis) {
                    // 早期 Frostbite v17 与 v40 的场景快照沿用普通预览灯组。
                    v.map_scene = false;
                }
                return true;
            }
        }
        return a(operation_failure, v.map_scene);
    }
    QCP_FIELDS(asset::GeometryUnit,
        v.asset,
        v.object,
        v.capability,
        v.lod,
        v.surface,
        v.material_slot,
        v.instance,
        v.mesh,
        v.diagnostic)
    QCP_FIELDS(asset::GeometryCoverage, v.units)
    /** @brief 仅消费 v16 归档中已停用的表面集材质上下文；不进入运行期来源或请求。 */
    struct RetiredSurfaceModelContext {
        asset::AssetRef model;
        localization::Text name;
        std::uint32_t lod = 0;
    };
    QCP_FIELDS(RetiredSurfaceModelContext, v.model, v.name, v.lod)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::SourceGeometryPreview>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, receipt(v), v.asset, v.scene, v.appearance, v.coverage, v.skeleton, v.selected_lod)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 16) {
                return true;
            }
        }
        std::vector<RetiredSurfaceModelContext> retired_models;
        std::optional<RetiredSurfaceModelContext> retired_selection;
        return a(operation_failure, retired_models, retired_selection);
    }
    QCP_FIELDS(asset::SourceMaterial, receipt(v), v.asset, v.appearance, v.material, v.inspection_json)
    QCP_FIELDS(asset::AudioDecoded,
        v.logical_key,
        v.stream_source,
        v.stream_sha256,
        v.audio.sample_rate,
        v.audio.channels,
        v.packet_count,
        v.decoded_samples,
        v.end_trim_samples,
        v.end_trim_ratio,
        v.duration_secs,
        v.audio.samples,
        v.diagnostics)
    QCP_FIELDS(asset::AudioUnavailable, v.code, v.message, v.header_hex)
    QCP_FIELDS(asset::SourceAudio, receipt(v), v.asset, v.data)
    template<class A, class E>
    bool fields(A &a, const asset::AnimTrack<E> &v, diagnostics::Failure &operation_failure) {
        return a(operation_failure, v.frames, v.values, v.interpolation);
    }
    template<class A, class E> bool fields(A &a, asset::AnimTrack<E> &v, diagnostics::Failure &operation_failure) {
        if constexpr (A::reading) {
            if (a.document_version <= 12 || a.document_version == 14) {
                return a(operation_failure, v.frames, v.values);
            }
        }
        return a(operation_failure, v.frames, v.values, v.interpolation);
    }
    QCP_FIELDS(asset::AnimBoneRef, v.ordinal, v.identifier)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::AnimBoneCurves>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.bone, v.rotation, v.translation, v.trans_mins, v.trans_scale)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version <= 12 || a.document_version == 14) {
                return true;
            }
        }
        return a(operation_failure, v.translation_quantization);
    }
    QCP_FIELDS(asset::AnimRootMotion, v.translation, v.trans_mins, v.trans_scale, v.rotation2d, v.rotation3d, v.payload)
    QCP_FIELDS(asset::AnimEventParam, v.kind, v.value)
    QCP_FIELDS(asset::AnimEvent,
        v.identifier_index,
        v.identifier,
        v.frame,
        v.frame_absolute,
        v.seconds,
        v.classification,
        v.bundle,
        v.payload)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::AnimConstantZero>
    bool fields(A &, T &, diagnostics::Failure &) {
        return true;
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::AnimConstantOne>
    bool fields(A &, T &, diagnostics::Failure &) {
        return true;
    }
    QCP_FIELDS(asset::AnimStaticFloat, v.value)
    QCP_FIELDS(asset::AnimStaticU8, v.value)
    template<class A, class T>
        requires(std::is_same_v<std::remove_cv_t<T>, asset::AnimU16Scaled> ||
            std::is_same_v<std::remove_cv_t<T>, asset::AnimU8Scaled>)
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.track, v.scale, v.bias)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version <= 12 || a.document_version == 14) {
                return true;
            }
        }
        return a(operation_failure, v.input_scale, v.sampling);
    }
    QCP_FIELDS(asset::AnimTrackBlock, v.entries)
    QCP_FIELDS(asset::AnimBlendShapeWeights, v.identifiers, v.values, v.payload)
    QCP_FIELDS(asset::AnimUnsupported, v.feature, v.reason)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::AnimStream>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.identifier, v.size, v.loaded, v.diagnostic)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version <= 12 || a.document_version == 14) {
                return true;
            }
        }
        return a(operation_failure, v.required);
    }
    QCP_FIELDS(asset::AnimCapabilities, v.stream_count, v.playback_modes, v.track_block, v.event_classes, v.unsupported)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, asset::AnimDocument>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if constexpr (A::reading) {
            if (a.document_version <= 12 || a.document_version == 14) {
                return a(operation_failure,
                    v.logical_key,
                    v.numframes,
                    v.framerate,
                    v.seconds_reciprocal,
                    v.streams,
                    v.bone_identifiers,
                    v.identifiers,
                    v.curves,
                    v.curve_classes,
                    v.events,
                    v.track_block,
                    v.capabilities,
                    v.diagnostics,
                    v.payload);
            }
        }
        if (!a(operation_failure,
                v.logical_key,
                v.numframes,
                v.framerate,
                v.seconds_reciprocal,
                v.streams,
                v.bone_identifiers,
                v.identifiers,
                v.curves,
                v.curve_classes,
                v.frame_domain,
                v.translation_space,
                v.root_motion,
                v.blend_shape_weights,
                v.events,
                v.track_block,
                v.capabilities,
                v.diagnostics,
                v.payload)) {
            return false;
        }
        return true;
    }
    QCP_FIELDS(asset::AnimationData, v.name, v.logical_key, v.animation)
    QCP_FIELDS(asset::SourceAnimation, receipt(v), v.asset, v.data)
    QCP_FIELDS(composition::NativeModelSource, v.asset_id, v.lod)
    QCP_FIELDS(composition::CharacterCustomization, v.profile, v.viewhands)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, composition::CharacterSelection>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure,
                v.skin_identity,
                v.roster_input_sha256,
                v.head_asset_id,
                v.body_asset_id,
                v.display_name,
                v.kind,
                v.lod)) {
            return false;
        }

        if (!a(operation_failure, v.root, v.head, v.body)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version == 14) {
                return a(operation_failure, v.auxiliary);
            }
        }
        if constexpr (A::reading) {
            if (a.document_version <= 12 || a.document_version == 14) {
                return true;
            }
        }
        if (!a(operation_failure, v.customization)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 15) {
                return true;
            }
        }
        return a(operation_failure, v.auxiliary);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, composition::WeaponSelection>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure,
                v.blueprint_identity,
                v.roster_input_sha256,
                v.display_name,
                v.model_asset_ids,
                v.mount_tags,
                v.assembly_source)) {
            return false;
        }

        return a(operation_failure, v.root, v.model_references);
    }
    QCP_FIELDS(composition::WeaponSlotSelection, v.slot, v.option)
    QCP_FIELDS(composition::WeaponConfiguration, v.base, v.selections)
    QCP_FIELDS(composition::AnimationScope, v.id, v.label, v.bones)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, composition::ModelPart>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.source, v.reference, v.bone_map)) {
            return false;
        }

        return a(operation_failure, v.preview, v.placement_error);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, composition::ModelDocument>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.identity, v.selection, v.name, v.logical_key, v.parts, v.skeleton, v.scopes)) {
            return false;
        }

        if constexpr (A::reading) {
            v.selection_leases = {a.lease()};
        }
        return true;
    }
    QCP_FIELDS(sequence::Mount, v.parent, v.scope, v.bone)
    QCP_FIELDS(sequence::Object, v.id, v.label, v.source, v.transform, v.mount)
    QCP_FIELDS(sequence::WeightKey, v.time, v.value)
    QCP_FIELDS(sequence::Clip,
        v.id,
        v.object,
        v.scope,
        v.label,
        v.animation,
        v.content_revision,
        v.start,
        v.duration,
        v.source_in,
        v.speed,
        v.weight,
        v.looping,
        v.muted,
        v.solo,
        v.mode,
        v.weight_keys,
        v.bone_mask)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, sequence::Project>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        return a(operation_failure, v.version, v.identity, v.resource_id, v.objects, v.clips);
    }
    QCP_FIELDS(sequence::ObjectSource, v.id, v.model)
    QCP_FIELDS(
        sequence::ObjectRig, v.id, v.source, v.root, v.bone_map, v.bones, v.scopes, v.local, v.reference, v.mount_bone)
    QCP_FIELDS(sequence::Scene, v.skeleton, v.sources, v.objects, v.diagnostics)
    QCP_FIELDS(AssetOrigin, v.asset)
    QCP_FIELDS(CompositionOrigin, v.identity, v.registration, v.inputs, v.selection)
    QCP_FIELDS(EditorOrigin, v.identity, v.registration, v.project_id, v.revision, v.snapshot)
    QCP_FIELDS(PreviewContract, v.id, v.version)
    QCP_FIELDS(Configuration, v.schema_version, v.values)
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, Request>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure, v.origin, v.previewer_id, v.configuration)) {
            return false;
        }

        // 保留当前文档版本的历史布尔槽；读取后丢弃，写入固定 false，不进入业务请求。
        bool reserved = false;
        if (!a(operation_failure, v.window_bytes, v.max_edge, reserved, v.inspect_materials)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version <= 12 || a.document_version == 14) {
                return true;
            }
        }
        if (!a(operation_failure, v.dependency_selections)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version < 16) {
                return true;
            }
        }
        std::optional<RetiredSurfaceModelContext> retired_selection;
        return a(operation_failure, retired_selection);
    }
    template<class A, class T>
        requires std::is_same_v<std::remove_cv_t<T>, Snapshot>
    bool fields(A &a, T &v, diagnostics::Failure &operation_failure) {
        if (!a(operation_failure,
                v.session_id,
                v.read_generation,
                v.request,
                v.view_contract,
                v.view_id,
                v.display_name)) {
            return false;
        }
        if constexpr (A::reading) {
            if (a.document_version == 17) {
                const auto &identity = std::visit([](const auto &origin) -> const source::FormatIdentity & {
                    using Origin = std::decay_t<decltype(origin)>;
                    if constexpr (std::is_same_v<Origin, AssetOrigin>) {
                        return origin.asset.identity;
                    } else {
                        return origin.identity;
                    }
                }, v.request.origin);
                a.frostbite_v17_source_axis = identity.provider_id == "native" && identity.family_id == "frostbite" &&
                    identity.format_version == "toc-bundle-1";
            }
        }
        return a(operation_failure, v.source, v.display_text, v.record_hex, v.record_metadata);
    }
#undef QCP_FIELDS
} // namespace qcodex::preview::document_detail
