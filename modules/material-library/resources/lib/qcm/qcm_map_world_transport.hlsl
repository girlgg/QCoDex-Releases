// World file-local Ready and Direct Burley operands.
// requires: qcm_map_transport
struct qcm_map_transport_demand {
    bool ready;
    bool thickness;
    bool mfp;
};

struct qcm_map_transport_plan {
    bool potential;
    qcm_map_transport_demand layers[4];
};

struct qcm_map_transport_value {
    float3 ready;
    float3 mfp;
    float thickness;
};

struct qcm_map_world_transport_surface {
    qcm_map_layer local;
    qcm_map_transport_value transport;
};

qcm_map_world_transport_surface qcm_map_world_transport_make(qcm_map_layer local, qcm_map_transport_value transport) {
    qcm_map_world_transport_surface value = {local, transport};
    return value;
}

qcm_map_transport_plan qcm_map_ready_back_plan(uint4 words[4], uint count, uint4 prefix, bool direct) {
    qcm_map_transport_plan plan = (qcm_map_transport_plan)0;
    bool sampled_thickness = qcm_map_layer_bit(prefix.y, 22u);
    for (uint i = 0u; i < count; ++i) {
        uint flags = words[i].x;
        uint mode = (flags >> 2u) & 3u;
        bool entered = qcm_map_nonzero_control_words(words[i]);
        bool ready = entered && !direct && qcm_map_layer_bit(flags, 13u);
        plan.layers[i].ready = ready && (i == 0u || mode == 0u || ((mode == 1u || mode == 2u) && plan.potential));
        plan.layers[i].thickness = entered && qcm_map_layer_bit(flags, 14u)
            && (direct || (plan.layers[i].ready && sampled_thickness));
        plan.layers[i].mfp = entered && qcm_map_layer_bit(flags, 16u) && (i == 0u || mode != 3u);
        if (ready && (i == 0u || mode == 0u)) {
            plan.potential = true;
        }
    }
    for (uint i = 0u; i < count; ++i) {
        plan.layers[i].mfp = plan.layers[i].mfp && (direct || plan.potential);
    }
    return plan;
}

qcm_map_transport_value qcm_map_world_local_transport(
    uint4 words, uint4 r86, uint4 r87, uint4 prefix, bool direct, qcm_map_transport_demand demand,
    float4 ready_sample, float4 transport_sample
) {
    qcm_map_transport_value result = (qcm_map_transport_value)0;
    if (direct) {
        result.thickness = qcm_map_local_thickness(words, r87, transport_sample);
    }
    if (demand.ready) {
        result.ready = qcm_map_prefix_selected_ready(words, r87, prefix, ready_sample, transport_sample);
    }
    if (demand.mfp) {
        result.mfp = qcm_map_local_mfp(words, r86, transport_sample);
    }
    return result;
}

qcm_map_world_transport_surface qcm_map_world_transport_fold(
    qcm_map_world_transport_surface previous, qcm_map_world_transport_surface current, uint flags, float weight
) {
    float mfp_weight = qcm_map_layer_bit(flags, 16u) ? weight : 0.0;
    float thickness_weight = qcm_map_layer_bit(flags, 14u) ? weight : 0.0;
    uint mode = (flags >> 2u) & 3u;
    qcm_map_transport_value transport = previous.transport;
    transport.ready = qcm_map_ready_fold(transport.ready, current.transport.ready, flags, weight);
    // PS87D8DD %1835..1837 / %1915..1916 / %1964..1965 and PSFE34D2 equivalents.
    if (mode == 0u) {
        transport.mfp += mfp_weight * (current.transport.mfp - transport.mfp);
        transport.thickness += thickness_weight * (current.transport.thickness - transport.thickness);
    } else if (mode == 1u || mode == 2u) {
        transport.mfp += mfp_weight * current.transport.mfp;
        transport.thickness += thickness_weight * current.transport.thickness;
    }
    return qcm_map_world_transport_make(qcm_map_layer_blend(previous.local, current.local, flags, weight), transport);
}

qcm_map_layer qcm_map_world_transport_frame(Surface s, qcm_map_layer local, uint flags, uint layer, bool angular_basis) {
    if (!qcm_map_layer_bit(flags, 8u)) {
        return local;
    }
    float4 frame = s.normal_transforms[layer];
    if (angular_basis) {
        frame = qcm_map_layer_angular_frame(frame.x, s.normal_transform_signs[layer]);
    }
    float2 xy = float2(dot(local.xy, frame.xy), dot(local.xy, frame.zw));
    return qcm_map_layer_make(local.rgb, local.s, local.g, xy, local.o, local.e);
}
float qcm_map_world_weight(float3 color,uint channels,uint flags,uint ordinal,float gate){
    uint selector=(flags>>4u)&7u,lane=selector==4u?ordinal:selector;float value=1.0;if(lane<channels)value=color[lane];return value*gate;
}
SurfaceLitAttributes qcm_map_world_ready_surface_output(
    Surface s, qcm_map_world_transport_surface value, uint4 prefix, bool direct, bool potential, uint facing
) {
    float3 direct_back = 0.0;
    float4 ready_mfp = 0.0;
    if (direct || potential) {
        float3 diffuse = qcm_map_material_diffuse(value.local);
        float3 mfp = qcm_map_post_aggregate_mfp(diffuse, prefix, value.transport.mfp);
        if (direct) {
            direct_back = qcm_map_direct_burley_thickness(diffuse, mfp, value.transport.thickness);
        } else {
            ready_mfp = float4(mfp, 1.0);
        }
    }
    SurfaceLitAttributes result = qcm_map_layer_surface_transport_output(
        s, value.local, prefix, facing, value.transport.ready, ready_mfp, surface_lit_side_defaults());
    result.direct_back_transmission = direct_back;
    if (result.material_valid) {
        engine_map_decal_surface(s, result.albedo, result.normal, result.reflectance, result.smoothness, result.occlusion);
    }
    return result;
}
