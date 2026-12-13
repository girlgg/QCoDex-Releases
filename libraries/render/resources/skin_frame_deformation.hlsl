// Source and result use SceneVertex. Only the first three vertex attributes and the skin inputs change.
[[vk::binding(0, 3)]] ByteAddressBuffer source_vertices;
[[vk::binding(1, 3)]] RWByteAddressBuffer deformed_vertices;
[[vk::binding(2, 3)]] ByteAddressBuffer frame_control;
[[vk::binding(3, 3)]] ByteAddressBuffer frame_offsets;
[[vk::binding(4, 3)]] ByteAddressBuffer frame_triangles;
[[vk::binding(5, 3)]] ByteAddressBuffer bone_frame_factors;
[[vk::binding(6, 3)]] ByteAddressBuffer dismemberment_bone_groups;
[[vk::binding(7, 3)]] ByteAddressBuffer dismemberment_group_points;
[[vk::binding(8, 3)]] ByteAddressBuffer original_influence_counts;
[[vk::binding(9, 3)]] ByteAddressBuffer subdivision_parameters;
[[vk::binding(10, 3)]] ByteAddressBuffer subdivision_points;
[[vk::binding(11, 3)]] ByteAddressBuffer subdivision_position_weights;
[[vk::binding(12, 3)]] ByteAddressBuffer subdivision_tangent_sources;
[[vk::binding(13, 3)]] ByteAddressBuffer subdivision_normal_pairs;

static const uint scene_vertex_bytes = 188;

float3 frame_unit(float3 direction, float3 alternative) {
    float squared = dot(direction, direction);
    return squared > 1e-20 && isfinite(squared) ? direction * rsqrt(squared) : alternative;
}

bool begin_skin_frame(uint vertex, out uint offset, out VertexInput input, bool force = false) {
    input = (VertexInput)0;
    offset = vertex * scene_vertex_bytes;
    uint bytes;
    source_vertices.GetDimensions(bytes);
    if (vertex >= bytes / scene_vertex_bytes) {
        return false;
    }
    for (uint block = 0; block < 176; block += 16) {
        deformed_vertices.Store4(offset + block, source_vertices.Load4(offset + block));
    }
    deformed_vertices.Store3(offset + 176, source_vertices.Load3(offset + 176));
    if (!force && frame_control.Load(0) == 0) {
        return false;
    }
    input.position = asfloat(source_vertices.Load4(offset));
    input.normal = asfloat(source_vertices.Load3(offset + 16));
    input.tangent = asfloat(source_vertices.Load4(offset + 28));
    input.joints = source_vertices.Load4(offset + 76);
    input.weights0 = asfloat(source_vertices.Load4(offset + 92));
    input.weights1 = asfloat(source_vertices.Load4(offset + 124));
    return true;
}

void write_skin_frame(uint offset, float3 position, float3 normal, float3 tangent) {
    deformed_vertices.Store4(offset, asuint(float4(position, -1.0)));
    deformed_vertices.Store3(offset + 16, asuint(normal));
    deformed_vertices.Store3(offset + 28, asuint(tangent));
    // The already skinned result takes the identity arm of the common vertex path.
    deformed_vertices.Store4(offset + 92, uint4(0, 0, 0, 0));
    deformed_vertices.Store4(offset + 124, uint4(0, 0, 0, 0));
}

[numthreads(64, 1, 1)]
void cs_skin_for_frame_rebuild(uint3 id : SV_DispatchThreadID) {
    uint offset;
    VertexInput input;
    if (begin_skin_frame(id.x, offset, input)) {
        float3 position, normal, tangent;
        engine_skin_values(input, position, normal, tangent);
        write_skin_frame(offset, position, normal, tangent);
    }
}

float4 skin_frame_rotation(float3 x, float3 y, float3 z);
float4 quantize_skin_frame(float4 q);

void rebuild_skin_frame(uint vertex, bool force) {
    uint bytes;
    deformed_vertices.GetDimensions(bytes);
    if (vertex >= bytes / scene_vertex_bytes || (!force && frame_control.Load(0) == 0)) {
        return;
    }
    uint offset = vertex * scene_vertex_bytes;
    float3 position = asfloat(deformed_vertices.Load3(offset));
    uint2 range = frame_offsets.Load2(vertex * 4);
    float3 normal_sum = 0.0, tangent_sum = 0.0, last_normal = 0.0;
    for (uint n = range.x; n < range.y; ++n) {
        uint4 entry = frame_triangles.Load4(n * 16);
        float3 a = asfloat(deformed_vertices.Load3(entry.x * scene_vertex_bytes)) - position;
        float3 b = asfloat(deformed_vertices.Load3(entry.y * scene_vertex_bytes)) - position;
        float length_product = dot(a, a) * dot(b, b);
        if (length_product <= 1e-30) {
            continue;
        }
        float angle = acos(clamp(dot(a, b) * rsqrt(length_product), -1.0, 1.0));
        last_normal = angle * cross(b, a);
        normal_sum += last_normal;
        float2 coefficients = asfloat(entry.zw);
        tangent_sum += angle * frame_unit(coefficients.x * a + coefficients.y * b, 0.0);
    }
    float3 old_normal = asfloat(deformed_vertices.Load3(offset + 16));
    float3 old_tangent = asfloat(deformed_vertices.Load3(offset + 28));
    float3 normal = frame_unit(normal_sum, frame_unit(last_normal, old_normal));
    float3 tangent = frame_unit(tangent_sum - normal * dot(normal, tangent_sum),
        frame_unit(old_tangent - normal * dot(normal, old_tangent), old_tangent));
    float4 frame = quantize_skin_frame(skin_frame_rotation(tangent, cross(normal, tangent), normal));
    deformed_vertices.Store3(offset + 16, asuint(engine_quaternion_rotate(frame, float3(0, 0, 1))));
    deformed_vertices.Store3(offset + 28, asuint(engine_quaternion_rotate(frame, float3(1, 0, 0))));
}

[numthreads(64, 1, 1)]
void cs_rebuild_skin_frame(uint3 id : SV_DispatchThreadID) {
    rebuild_skin_frame(id.x, false);
}

[numthreads(64, 1, 1)]
void cs_rebuild_dismembered_skin_frame(uint3 id : SV_DispatchThreadID) {
    rebuild_skin_frame(id.x, true);
}

float3 limit_frame_displacement(float3 value) {
    float squared = dot(value, value);
    return squared > 0.81 ? value * (0.9 * rsqrt(squared)) : value;
}

// Match the positive trace and three dominant axis arms of the native frame encoders.
float4 skin_frame_rotation(float3 x, float3 y, float3 z) {
    float4 q;
    float diagonal;
    float trace = x.x + y.y + z.z;
    if (trace > 0.0) {
        q = float4(y.z - z.y, z.x - x.z, x.y - y.x, 1.0 + trace);
        diagonal = q.w;
    } else if (x.x > y.y && x.x > z.z) {
        q = float4(1.0 + x.x - y.y - z.z, x.y + y.x, x.z + z.x, y.z - z.y);
        diagonal = q.x;
    } else if (y.y > z.z) {
        q = float4(x.y + y.x, 1.0 + y.y - x.x - z.z, y.z + z.y, z.x - x.z);
        diagonal = q.y;
    } else {
        q = float4(x.z + z.x, y.z + z.y, 1.0 + z.z - x.x - y.y, x.y - y.x);
        diagonal = q.z;
    }
    return q * (0.5 * rsqrt(diagonal));
}

// Pack three components and recover the omitted one as the native frame consumer does.
float4 quantize_skin_frame(float4 q) {
    float4 magnitude = abs(q);
    uint dominant = magnitude.z >= max(magnitude.x, magnitude.y) ? 2u : (magnitude.y >= magnitude.x ? 1u : 0u);
    if (magnitude.w > magnitude[dominant]) {
        dominant = 3u;
    }
    float3 stored = dominant == 0u ? q.yzw : (dominant == 1u ? q.xzw : (dominant == 2u ? q.xyw : q.xyz));
    float signed_scale = q[dominant] > 0.0 ? 1.4142135 : -1.4142135;
    const float3 maxima = float3(1023, 1023, 511);
    float3 packed = floor(saturate(stored * (signed_scale * 0.5) + 0.5) * maxima);
    float3 values = (packed * (2.0 / maxima) - 1.0) / 1.4142135;
    float missing = sqrt(max(0.0, 1.0 - dot(values, values)));
    switch (dominant) {
    case 0u: return float4(missing, values);
    case 1u: return float4(values.x, missing, values.yz);
    case 2u: return float4(values.xy, missing, values.z);
    default: return float4(values, missing);
    }
}

void apply_frame_factors(uint vertex, VertexInput input, inout float3 normal, inout float3 tangent) {
    uint4 low = input.joints & 65535u, high = input.joints >> 16u;
    uint indices[8] = {low.x, low.y, low.z, low.w, high.x, high.y, high.z, high.w};
    float4 source_position = float4(input.position.xyz, 1.0);
    float3 primary = mul(joints[indices[0]], source_position).xyz;
    float3 axis_a = 0.0, axis_b = 0.0;
    for (uint lane = 1; lane < 8; ++lane) {
        float2 factor = asfloat(bone_frame_factors.Load2((vertex * 7 + lane - 1) * 8));
        if (any(factor != 0.0)) {
            float3 delta = mul(joints[indices[lane]], source_position).xyz - primary;
            axis_a += factor.x * delta;
            axis_b += factor.y * delta;
        }
    }
    float sign = input.tangent.w;
    float3 t1 = tangent + limit_frame_displacement(axis_a);
    float3 v = sign * cross(normal, tangent) + limit_frame_displacement(axis_b);
    float3 n = frame_unit(cross(v, t1), -sign * normal);
    float3 t = frame_unit(t1 - n * dot(t1, n), tangent);
    float4 q = quantize_skin_frame(skin_frame_rotation(t, sign * cross(t, n), n));
    normal = engine_quaternion_rotate(q, float3(0, 0, 1));
    tangent = engine_quaternion_rotate(q, float3(1, 0, 0));
}

[numthreads(64, 1, 1)]
void cs_skin_with_frame_factors(uint3 id : SV_DispatchThreadID) {
    uint offset;
    VertexInput input;
    if (!begin_skin_frame(id.x, offset, input)) {
        return;
    }
    float3 position, normal, tangent;
    engine_skin_values(input, position, normal, tangent);
    apply_frame_factors(id.x, input, normal, tangent);
    write_skin_frame(offset, position, normal, tangent);
}

void skin_dismembered(uint vertex, bool frame_factors) {
    uint offset;
    VertexInput input;
    if (!begin_skin_frame(vertex, offset, input, true)) {
        return;
    }
    uint mode = dismemberment_group_points.Load(0);
    bool detached = (mode & 1u) != 0u;
    input.position.w = (mode & 2u) != 0u ? max(0.0, input.position.w) : 0.0;
    uint counts_bytes;
    original_influence_counts.GetDimensions(counts_bytes);
    if (vertex >= counts_bytes / 4) {
        return;
    }
    uint influence_count = original_influence_counts.Load(vertex * 4);
    uint4 low = input.joints & 65535u, high = input.joints >> 16u;
    uint indices[8] = {low.x, low.y, low.z, low.w, high.x, high.y, high.z, high.w};
    float weights[8] = {input.weights0.x, input.weights0.y, input.weights0.z, input.weights0.w,
        input.weights1.x, input.weights1.y, input.weights1.z, input.weights1.w};
    uint point_group = detached ? 0u : 255u;
    bool dropped = false;
    float kept_mass = 0.0;
    for (uint slot = 1; slot <= influence_count; ++slot) {
        uint lane = slot == influence_count ? 0u : slot;
        uint group = dismemberment_bone_groups.Load(indices[lane] * 4);
        bool grouped = group != 255u;
        if (grouped) {
            point_group = group;
        }
        if (grouped == detached) {
            kept_mass += weights[lane];
        } else {
            weights[lane] = 0.0;
            dropped = true;
        }
    }

    float3 anchor_position = 0.0;
    if (point_group != 255u) {
        uint point_offset = 4 + point_group * 20;
        uint2 point_bones = dismemberment_group_points.Load2(point_offset);
        float3 bind_position = asfloat(dismemberment_group_points.Load3(point_offset + 8));
        anchor_position = mul(joints[detached ? point_bones.y : point_bones.x], float4(bind_position, 1.0)).xyz;
        if (kept_mass < 0.001) {
            write_skin_frame(offset, anchor_position, input.normal, input.tangent.xyz);
            return;
        }
    }

    VertexInput masked = input;
    masked.weights0 = float4(weights[0], weights[1], weights[2], weights[3]) / kept_mass;
    masked.weights1 = float4(weights[4], weights[5], weights[6], weights[7]) / kept_mass;
    float3 position, normal, tangent;
    engine_skin_values_impl(masked, dropped, position, normal, tangent);
    if (frame_factors) {
        apply_frame_factors(vertex, input, normal, tangent);
    } else {
        float4 frame = quantize_skin_frame(skin_frame_rotation(tangent, cross(normal, tangent), normal));
        normal = engine_quaternion_rotate(frame, float3(0, 0, 1));
        tangent = engine_quaternion_rotate(frame, float3(1, 0, 0));
    }
    if (point_group != 255u && kept_mass < 1.0) {
        position = lerp(anchor_position, position, kept_mass);
    }
    write_skin_frame(offset, position, normal, tangent);
}

[numthreads(64, 1, 1)]
void cs_skin_dismembered(uint3 id : SV_DispatchThreadID) {
    skin_dismembered(id.x, false);
}

[numthreads(64, 1, 1)]
void cs_skin_dismembered_with_frame_factors(uint3 id : SV_DispatchThreadID) {
    skin_dismembered(id.x, true);
}

bool subdivision_active() {
    return frame_control.Load(0) != 0 || subdivision_parameters.Load(16) != 0;
}

// Native face coordinates cross a packed-21 boundary before edge and vertex stencils read them.
void subdivide_skin_point(uint point_index, uint base_vertices, float radius) {
    uint3 begin = subdivision_points.Load3(point_index * 12);
    uint3 end = subdivision_points.Load3((point_index + 1) * 12);
    float3 position = 0.0, tangent = 0.0;
    for (uint i = begin.x; i < end.x; ++i) {
        uint2 term = subdivision_position_weights.Load2(i * 8);
        position += asfloat(deformed_vertices.Load3(term.x * scene_vertex_bytes)) * asfloat(term.y);
    }
    for (uint i = begin.y; i < end.y; ++i) {
        uint vertex = subdivision_tangent_sources.Load(i * 4);
        tangent += asfloat(deformed_vertices.Load3(vertex * scene_vertex_bytes + 28));
    }
    const float levels = 2097151.0;
    float3 quantized = floor(saturate(position * (0.5 / radius) + 0.5) * levels);
    position = (quantized * (2.0 / levels) - 1.0) * radius;
    uint target = (base_vertices + point_index) * scene_vertex_bytes;
    float3 authored = asfloat(deformed_vertices.Load3(target + 28));
    deformed_vertices.Store3(target, asuint(position));
    deformed_vertices.Store3(target + 28, asuint(frame_unit(tangent, authored)));
}

[numthreads(64, 1, 1)]
void cs_subdivide_skin_faces(uint3 id : SV_DispatchThreadID) {
    uint4 dimensions = subdivision_parameters.Load4(0);
    if (id.x < dimensions.z && subdivision_active()) {
        subdivide_skin_point(id.x, dimensions.x, asfloat(dimensions.w));
    }
}

[numthreads(64, 1, 1)]
void cs_subdivide_skin_points(uint3 id : SV_DispatchThreadID) {
    uint4 dimensions = subdivision_parameters.Load4(0);
    uint point_index = dimensions.z + id.x;
    if (point_index < dimensions.y && subdivision_active()) {
        subdivide_skin_point(point_index, dimensions.x, asfloat(dimensions.w));
    }
}

[numthreads(64, 1, 1)]
void cs_subdivide_skin_normals(uint3 id : SV_DispatchThreadID) {
    uint2 dimensions = subdivision_parameters.Load2(0);
    if (id.x >= dimensions.y || !subdivision_active()) {
        return;
    }
    uint target = (dimensions.x + id.x) * scene_vertex_bytes;
    float3 position = asfloat(deformed_vertices.Load3(target));
    uint begin = subdivision_points.Load(id.x * 12 + 8);
    uint end = subdivision_points.Load((id.x + 1) * 12 + 8);
    float3 sum = 0.0;
    for (uint i = begin; i < end; ++i) {
        uint2 pair = subdivision_normal_pairs.Load2(i * 8) + dimensions.xx;
        float3 low = asfloat(deformed_vertices.Load3(pair.x * scene_vertex_bytes)) - position;
        float3 high = asfloat(deformed_vertices.Load3(pair.y * scene_vertex_bytes)) - position;
        sum += cross(high, low);
    }
    float3 old_normal = asfloat(deformed_vertices.Load3(target + 16));
    float3 old_tangent = asfloat(deformed_vertices.Load3(target + 28));
    float3 normal = frame_unit(sum, old_normal);
    float3 bitangent = cross(normal, old_tangent);
    float3 tangent = cross(bitangent, normal);
    if (dot(tangent, tangent) < 1e-20) {
        return;
    }
    float4 q = quantize_skin_frame(skin_frame_rotation(tangent, bitangent, normal));
    deformed_vertices.Store3(target + 16, asuint(engine_quaternion_rotate(q, float3(0, 0, 1))));
    deformed_vertices.Store3(target + 28, asuint(engine_quaternion_rotate(q, float3(1, 0, 0))));
}
