static const float PI = 3.141592653589793;
struct FrameUniform {
    column_major float4x4 model;
    column_major float4x4 view_projection;
    column_major float4x4 inverse_view_projection;
    float4 camera_exposure;
    float4 environment;
    float4 diffuse_sh[9];
    uint4 light_count;
    uint4 viewport;
    column_major float3x3 model_direction;
    uint4 frame_sequence;
    float4 map_environment;
    float4 map_weather;
    float4 map_environment_gain;
    float4 map_time;
    float4 water_sunlight;
};
struct LightGpu { float4 source; float4 radiance; float4 axis_u; float4 axis_v; };
struct DrawUniform { uint4 state; };
[[vk::binding(0, 0)]] ConstantBuffer<FrameUniform> frame;
// Top three rows: affine W * inverse(B); last row: original signed xyzw rotation.
// Position and direction consumers explicitly use xyz and restore homogeneous w.
[[vk::binding(1, 0)]] StructuredBuffer<float4x4> joints;
[[vk::binding(2, 0)]] StructuredBuffer<LightGpu> lights;
[[vk::binding(3, 0)]] Texture2D<float4> environment_background;
[[vk::binding(4, 0)]] Texture2D<float4> environment_specular;
[[vk::binding(5, 0)]] SamplerState environment_sampler;
[[vk::binding(6, 0)]] Texture2D<float4> scene_color;
[[vk::binding(7, 0)]] Texture2D<float4> engine_scene_depth;
[[vk::binding(8, 0)]] Texture2D<float4> engine_scene_sample_depth;
[[vk::binding(9, 0)]] Texture2D<uint4> engine_scene_visibility;
[[vk::binding(0, 2)]] ConstantBuffer<DrawUniform> draw;
// Renderer-owned material identity; zero is background, not an asset key.
[[vk::binding(1, 2)]] ConstantBuffer<DrawUniform> engine_visibility;

// HLSL constructors/indexing are row based. Source and host matrices retain
// their column-major meaning; multiply and column extraction are explicit.
float3 engine_column3(float3x3 value, uint column) { return transpose(value)[column]; }
float4 engine_column4(float4x4 value, uint column) { return transpose(value)[column]; }
float3x3 engine_columns3(float3 x, float3 y, float3 z) { return transpose(float3x3(x, y, z)); }
float4x4 engine_columns4(float4 x, float4 y, float4 z, float4 w) { return transpose(float4x4(x, y, z, w)); }
float3 engine_source_position(float3 world) {
    float3 x = engine_column4(frame.model, 0).xyz, y = engine_column4(frame.model, 1).xyz, z = engine_column4(frame.model, 2).xyz;
    float3 relative = world - engine_column4(frame.model, 3).xyz;
    float determinant = dot(x, cross(y, z));
    return float3(dot(relative, cross(y, z)), dot(relative, cross(z, x)), dot(relative, cross(x, y))) / determinant;
}

uint2 engine_viewport_extent() { return frame.viewport.xy; }
uint2 engine_sample_grid_shape(uint samples) {
    switch (samples) {
    case 1u: return uint2(1u, 1u);
    case 2u: return uint2(2u, 1u);
    case 4u: return uint2(2u, 2u);
    case 8u: return uint2(4u, 2u);
    default: return uint2(0u, 0u);
    }
}
bool engine_visible_surface(int2 pixel, uint sample_index) {
    uint2 shape = engine_sample_grid_shape(frame.light_count.z);
    uint2 cell = uint2(sample_index % shape.x, sample_index / shape.x);
    return engine_scene_visibility.Load(int3(pixel * int2(shape) + int2(cell), 0)).x == engine_visibility.state.x;
}
// The zero tail explicitly means that the selected stage supplied only its
// material identity. It must not compare equal to a precise fragment identity.
uint4 engine_material_visibility() {
    return uint4(engine_visibility.state.x, 0u, 0u, 0u);
}
uint4 engine_fragment_visibility(uint instance_index, uint primitive_index) {
    return uint4(engine_visibility.state.x, draw.state.y, instance_index + 1u, primitive_index + 1u);
}
bool engine_visible_fragment(int2 pixel, uint sample_index, uint instance_index, uint primitive_index) {
    uint2 shape = engine_sample_grid_shape(frame.light_count.z);
    uint2 cell = uint2(sample_index % shape.x, sample_index / shape.x);
    return all(engine_scene_visibility.Load(int3(pixel * int2(shape) + int2(cell), 0))
        == engine_fragment_visibility(instance_index, primitive_index));
}
float3 engine_camera_forward() {
    float4 near_point = mul(frame.inverse_view_projection, float4(0.0, 0.0, 1.0, 1.0));
    float4 far_point = mul(frame.inverse_view_projection, float4(0.0, 0.0, 0.0, 1.0));
    return normalize(far_point.xyz * near_point.w - near_point.xyz * far_point.w);
}
float engine_view_depth(float3 world) { return dot(world - frame.camera_exposure.xyz, engine_camera_forward()); }
float engine_scene_view_depth(int2 pixel) {
    uint width, height; engine_scene_depth.GetDimensions(width, height);
    return engine_scene_depth.Load(int3(clamp(pixel, int2(0, 0), int2(width, height) - 1), 0)).r;
}
float2 scene_uv(float3 world) {
    float4 clip = mul(frame.view_projection, float4(world, 1.0));
    float2 ndc = clip.xy / max(clip.w, 1e-6);
    return float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
}
float3 scene_sample(float2 uv) { return scene_color.SampleLevel(environment_sampler, clamp(uv, 0.0, 1.0), 0.0).rgb; }

#ifdef QCODEX_MAP_SURFACE_LIGHTMAP
[[vk::binding(3, 2)]] StructuredBuffer<float2> scene_lightmap_coordinates;
#endif
struct VertexInput {
#ifdef QCODEX_MAP_SURFACE_LIGHTMAP
    uint vertex_index : SV_VertexID;
#endif
#if defined(QCODEX_FRAGMENT_IDENTITY) || defined(QCODEX_VERTEX_INSTANCE_INDEX)
    uint instance_index : SV_InstanceID;
#endif
    // w < 0: linear; otherwise the provider-prepared weight-blend coefficient.
    [[vk::location(0)]] float4 position : POSITION0;
    [[vk::location(1)]] float3 normal : NORMAL0;
    [[vk::location(2)]] float4 tangent : TANGENT0;
    [[vk::location(3)]] float4 texcoords_01 : TEXCOORD0;
    [[vk::location(4)]] float4 color : COLOR0;
    [[vk::location(5)]] uint4 joints : BLENDINDICES0;
    [[vk::location(6)]] float4 weights0 : BLENDWEIGHT0;
    [[vk::location(7)]] float4 texcoords_23 : TEXCOORD1;
    [[vk::location(8)]] float4 weights1 : BLENDWEIGHT1;
    [[vk::location(9)]] float4 instance0 : TEXCOORD2;
    [[vk::location(10)]] float4 instance1 : TEXCOORD3;
    [[vk::location(11)]] float4 instance2 : TEXCOORD4;
    [[vk::location(12)]] float4 instance3 : TEXCOORD5;
    [[vk::location(13)]] float4 normal0 : TEXCOORD6;
    [[vk::location(14)]] float4 normal1 : TEXCOORD7;
    [[vk::location(15)]] float4 normal2 : TEXCOORD8;
    [[vk::location(16)]] float4 uv_normal1 : TEXCOORD9;
    [[vk::location(17)]] float4 uv_normal2 : TEXCOORD10;
    [[vk::location(18)]] float4 uv_normal3 : TEXCOORD11;
    [[vk::location(31)]] uint baked_sample : TEXCOORD16;
};
struct VertexOutput {
    [[vk::ext_decorate(18)]] precise float4 clip_position : SV_Position;
    [[vk::location(0)]] float3 world_position : TEXCOORD0;
    [[vk::location(1)]] float3 world_normal : TEXCOORD1;
    [[vk::location(2)]] float4 world_tangent : TEXCOORD2;
    [[vk::location(3)]] float2 uv : TEXCOORD3;
    [[vk::location(4)]] float4 color : COLOR0;
    [[vk::location(5)]] float3 model_position : TEXCOORD4;
    [[vk::location(6)]] linear float3 mesh_normal : TEXCOORD5;
    [[vk::location(7)]] linear float4 mesh_tangent : TEXCOORD6;
    [[vk::location(8)]] nointerpolation float3 object_axis_x : TEXCOORD7;
    [[vk::location(9)]] nointerpolation float3 object_axis_y : TEXCOORD8;
    [[vk::location(10)]] nointerpolation float4 object_axis_z : TEXCOORD9;
    [[vk::location(11)]] float2 uv1 : TEXCOORD10;
    [[vk::location(12)]] float4 uv23 : TEXCOORD11;
    [[vk::location(13)]] float4 uv_normal1 : TEXCOORD12;
    [[vk::location(14)]] float4 uv_normal2 : TEXCOORD13;
    [[vk::location(15)]] float4 uv_normal3 : TEXCOORD14;
    [[vk::location(17)]] nointerpolation uint baked_sample : TEXCOORD16;
    // location19–23 保留给光学程序及地图光照的插值量。
    [[vk::location(24)]] nointerpolation float source_instance_y : TEXCOORD23;
#ifdef QCODEX_MAP_SURFACE_LIGHTMAP
    [[vk::location(19)]] float2 lightmap_uv : TEXCOORD18;
#endif
#if defined(QCODEX_FRAGMENT_IDENTITY) || defined(QCODEX_VERTEX_INSTANCE_INDEX)
    [[vk::location(16)]] nointerpolation uint instance_index : TEXCOORD15;
#endif
#ifdef QCODEX_FLAT_NORMAL_TRANSFORM_SIGNS
    [[vk::location(18)]] nointerpolation float3 normal_transform_signs : TEXCOORD17;
#endif
#ifdef QCODEX_MAP_VERTEX_SKY_IRRADIANCE
    [[vk::location(20)]] float4 vertex_irradiance : TEXCOORD19;
    [[vk::location(21)]] float4 irradiance_highlight : TEXCOORD20;
#ifdef QCODEX_VERTEX_SH
    [[vk::location(22)]] float4 irradiance_blue : TEXCOORD21;
#endif
#endif
};
#ifdef QCODEX_MAP_VERTEX_SKY_IRRADIANCE
#ifdef QCODEX_VERTEX_SH
uint scene_dynamic_sample(uint index, float3 world);
bool material_vertex_sh(float3 world, uint index, out float4 red, out float4 green, out float4 blue);
#endif
bool material_uses_vertex_sky_irradiance();
void scene_vertex_sky_irradiance(float3 world, float3 normal, uint baked_sample,
    out float4 irradiance, out float4 highlight);
#endif
float4x4 skin_matrix(VertexInput input) {
    uint4 joints0 = input.joints & 65535u;
    uint4 joints1 = input.joints >> 16u;
    float weight_sum = dot(input.weights0, float4(1.0, 1.0, 1.0, 1.0)) + dot(input.weights1, float4(1.0, 1.0, 1.0, 1.0));
    if (weight_sum <= 0.000001) return float4x4(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1);
    float4x4 result = joints[joints0.x] * input.weights0.x;
    result += joints[joints0.y] * input.weights0.y;
    result += joints[joints0.z] * input.weights0.z;
    result += joints[joints0.w] * input.weights0.w;
    result += joints[joints1.x] * input.weights1.x;
    result += joints[joints1.y] * input.weights1.y;
    result += joints[joints1.z] * input.weights1.z;
    result += joints[joints1.w] * input.weights1.w;
    return result * (1.0 / weight_sum);
}
float4 engine_quaternion_product(float4 a, float4 b) {
    return float4(a.w * b.xyz + b.w * a.xyz + cross(a.xyz, b.xyz), a.w * b.w - dot(a.xyz, b.xyz));
}
float3 engine_quaternion_rotate(float4 q, float3 p) {
    return p + 2.0 * cross(q.xyz, cross(q.xyz, p) + q.w * p);
}
// Preserve palette quaternion signs, including exact zero-dot hemisphere ties.
float4 engine_joint_rotation(float4x4 m) { return m[3]; }
// Shared by raster, direction overlays and acceleration-structure deformation.
// Right multiplication by the same unit source frame preserves quaternion dot
// products: blend bone rotations first, then rotate the prepared source basis.
void engine_skin_values_impl(VertexInput input, bool normalize_alternate,
                             out float3 position, out float3 normal, out float3 tangent) {
    if (input.position.w < 0.0) {
        float4x4 skin = skin_matrix(input);
        position = mul(skin, float4(input.position.xyz, 1.0)).xyz;
        normal = normalize(mul(skin, float4(input.normal, 0.0)).xyz);
        tangent = normalize(mul(skin, float4(input.tangent.xyz, 0.0)).xyz);
        return;
    }
    uint indices[8] = { input.joints.x & 65535u, input.joints.y & 65535u,
        input.joints.z & 65535u, input.joints.w & 65535u,
        input.joints.x >> 16u, input.joints.y >> 16u, input.joints.z >> 16u, input.joints.w >> 16u };
    float weights[8] = { input.weights0.x, input.weights0.y, input.weights0.z, input.weights0.w,
        input.weights1.x, input.weights1.y, input.weights1.z, input.weights1.w };
    float4 primary = engine_joint_rotation(joints[indices[0]]);
    float4 real = 0.0, dual = 0.0, alternate = 0.0;
    float3 linear_position = 0.0;
    [unroll] for (uint slot = 1u; slot <= 8u; ++slot) {
        uint i = slot & 7u;
        if (weights[i] == 0.0) continue;
        float4x4 bone = joints[indices[i]];
        float4 q = engine_joint_rotation(bone);
        float4 d = .5 * engine_quaternion_product(float4(engine_column4(bone, 3).xyz, 0.0), q);
        float signed_weight = dot(q, primary) < 0.0 ? -weights[i] : weights[i];
        real += q * signed_weight;
        dual += d * signed_weight;
        if (input.position.w != 0.0) {
            linear_position += weights[i] * mul(bone, float4(input.position.xyz, 1.0)).xyz;
            alternate += q * (dot(q, alternate) < 0.0 ? -weights[i] : weights[i]);
        }
    }
    float inverse_norm = rsqrt(dot(real, real));
    real *= inverse_norm; dual *= inverse_norm;
    position = engine_quaternion_rotate(real, input.position.xyz)
        + 2.0 * engine_quaternion_product(dual, float4(-real.xyz, real.w)).xyz;
    float4 rotation = real;
    if (input.position.w != 0.0) {
        if (normalize_alternate) {
            alternate = normalize(alternate);
        }
        if (dot(alternate, real) < 0.0) alternate = -alternate;
        rotation = normalize(real + input.position.w * (alternate - real));
        position += input.position.w * (linear_position - position);
    }
    normal = normalize(engine_quaternion_rotate(rotation, input.normal));
    tangent = normalize(engine_quaternion_rotate(rotation, input.tangent.xyz));
}
void engine_skin_values(VertexInput input, out float3 position, out float3 normal, out float3 tangent) {
    engine_skin_values_impl(input, false, position, normal, tangent);
}
VertexOutput engine_vertex_values(VertexInput input) {
    float3 position, skinned_normal, skinned_tangent;
    engine_skin_values(input, position, skinned_normal, skinned_tangent);
    float4 skinned_position = float4(position, 1.0);
    float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float3x3 instance_normal = engine_columns3(input.normal0.xyz, input.normal1.xyz, input.normal2.xyz);
    float4 world = mul(mul(frame.model, instance), skinned_position);
    VertexOutput output;
    output.baked_sample = input.baked_sample;
#ifdef QCODEX_VERTEX_SH
    if (output.baked_sample == 0u && draw.state.w != 0u) {
        output.baked_sample = scene_dynamic_sample(draw.state.w, world.xyz);
    }
#endif
    output.source_instance_y = input.instance3.y;
#ifdef QCODEX_MAP_SURFACE_LIGHTMAP
    output.lightmap_uv = 0.0;
    if (input.baked_sample == 0x80000000u) {
        uint vertex_count, stride;
        scene_lightmap_coordinates.GetDimensions(vertex_count, stride);
        if (input.vertex_index < vertex_count) {
            output.lightmap_uv = scene_lightmap_coordinates[input.vertex_index];
        }
    }
#endif
#if defined(QCODEX_FRAGMENT_IDENTITY) || defined(QCODEX_VERTEX_INSTANCE_INDEX)
    output.instance_index = input.instance_index;
#endif
    output.clip_position = mul(frame.view_projection, world);
    output.world_position = world.xyz;
    output.world_normal = normalize(mul(frame.model, float4(mul(instance_normal, skinned_normal), 0.0)).xyz);
    output.world_tangent = float4(normalize(mul(mul(frame.model, instance), float4(skinned_tangent, 0.0)).xyz), input.tangent.w * input.normal0.w);
    output.uv = input.texcoords_01.xy; output.uv1 = input.texcoords_01.zw; output.uv23 = input.texcoords_23;
    output.uv_normal1 = input.uv_normal1; output.uv_normal2 = input.uv_normal2; output.uv_normal3 = input.uv_normal3;
#ifdef QCODEX_FLAT_NORMAL_TRANSFORM_SIGNS
    output.normal_transform_signs = float3(input.uv_normal1.y, input.uv_normal2.y, input.uv_normal3.y);
#endif
    output.color = input.color; output.model_position = input.position.xyz; output.mesh_normal = input.normal; output.mesh_tangent = input.tangent;
    float4x4 object_frame = mul(frame.model, instance);
    output.object_axis_x = normalize(engine_column4(object_frame, 0).xyz);
    output.object_axis_y = normalize(engine_column4(object_frame, 1).xyz);
    output.object_axis_z = float4(normalize(engine_column4(object_frame, 2).xyz), length(engine_column4(instance, 2).xyz));
#ifdef QCODEX_MAP_VERTEX_SKY_IRRADIANCE
    output.vertex_irradiance = 0.0;
    output.irradiance_highlight = 0.0;
#ifdef QCODEX_VERTEX_SH
    output.irradiance_blue = 0.0;
    if (material_vertex_sh(output.world_position, output.baked_sample, output.vertex_irradiance,
            output.irradiance_highlight, output.irradiance_blue)) {
        return output;
    }
#endif
    if (material_uses_vertex_sky_irradiance()) {
        scene_vertex_sky_irradiance(output.world_position, output.world_normal, output.baked_sample,
            output.vertex_irradiance, output.irradiance_highlight);
    }
#endif
    return output;
}
VertexOutput vs_main(VertexInput input) { return engine_vertex_values(input); }
float2 latlong(float3 direction) {
    float angle = frame.environment.x, c = cos(angle), s = sin(angle);
    float3 d = float3(c * direction.x + s * direction.y, -s * direction.x + c * direction.y, direction.z);
    return float2(atan2(d.y, d.x) / (2.0 * PI) + 0.5, acos(clamp(d.z, -1.0, 1.0)) / PI);
}
float3 sh_irradiance(float3 n) {
    return max(0.0, frame.diffuse_sh[0].xyz * 0.282095 + frame.diffuse_sh[1].xyz * (0.488603 * n.y) +
        frame.diffuse_sh[2].xyz * (0.488603 * n.z) + frame.diffuse_sh[3].xyz * (0.488603 * n.x) +
        frame.diffuse_sh[4].xyz * (1.092548 * n.x * n.y) + frame.diffuse_sh[5].xyz * (1.092548 * n.y * n.z) +
        frame.diffuse_sh[6].xyz * (0.315392 * (3.0 * n.z * n.z - 1.0)) + frame.diffuse_sh[7].xyz * (1.092548 * n.x * n.z) +
        frame.diffuse_sh[8].xyz * (0.546274 * (n.x * n.x - n.y * n.y)));
}
float4 fs_wire([[vk::location(1)]] float3 world_normal : TEXCOORD1) : SV_Target0 {
    float normal_weight = 0.15 + 0.15 * abs(normalize(world_normal).z);
    return float4(lerp(float3(0.08 + normal_weight, 0.72, 1.0), float3(1.0, 0.42, 0.02), float(draw.state.x)), 1.0);
}
struct BackgroundOutput { float4 position : SV_Position; [[vk::location(0)]] float3 direction : TEXCOORD0; };
BackgroundOutput background_vertex(uint index) {
    const float2 positions[3] = {float2(-1.0, -3.0), float2(3.0, 1.0), float2(-1.0, 1.0)};
    float2 p = positions[index];
    float4 near_point = mul(frame.inverse_view_projection, float4(p, 1.0, 1.0));
    float4 far_point = mul(frame.inverse_view_projection, float4(p, 0.0, 1.0));
    BackgroundOutput output; output.position = float4(p, 0.0, 1.0);
    output.direction = far_point.xyz / far_point.w - near_point.xyz / near_point.w; return output;
}
BackgroundOutput vs_background(uint index : SV_VertexID) {
    BackgroundOutput output = background_vertex(index);
    output.direction = normalize(output.direction);
    return output;
}
BackgroundOutput vs_sky_atlas(uint index : SV_VertexID, uint atlas : SV_InstanceID) {
    BackgroundOutput output = background_vertex(index);
    if (atlas != frame.frame_sequence.w) {
        output.position = float4(0.0, 0.0, 0.0, 1.0);
    }
    return output;
}
float4 fs_background(BackgroundOutput input) : SV_Target0 {
    if (frame.environment.z == 0.0) return float4(0.0, 0.0, 0.0, 0.0);
    return float4(environment_background.Sample(environment_sampler, latlong(normalize(input.direction))).rgb * frame.environment.y, 1.0);
}

// The native sky reference atlas packs the upper hemisphere in rotated L1 coordinates.
// Typed buffers keep their members scoped when ray coverage includes multiple shader bodies.
struct SkySamplingParameters {
    float4 values;
};
[[vk::binding(10, 0)]] ConstantBuffer<SkySamplingParameters> sky_sampling;
[[vk::binding(11, 0)]] Texture2DArray<float4> sky_colors;
[[vk::binding(12, 0)]] Texture2DArray<float2> sky_motion;
[[vk::binding(13, 0)]] StructuredBuffer<float4> sky_motion_coefficients;
[[vk::binding(14, 0)]] Texture2D<float4> sky_blend_color;
[[vk::binding(15, 0)]] Texture2D<float4> sky_blend_mask;
[[vk::binding(16, 0)]] ConstantBuffer<SkySamplingParameters> sky_blend_sampling;
[[vk::binding(62, 0)]] Texture2D<float2> sky_distortion_vectors;
[[vk::binding(63, 0)]] Texture2D<float4> sky_distortion_blend;
[[vk::binding(64, 0)]] ConstantBuffer<SkySamplingParameters> sky_distortion_sampling;

float2 sky_atlas_direction_uv(float3 direction) {
    const float l1 = abs(direction.x) + abs(direction.y) + abs(direction.z);
    return 0.5 + 0.5 * float2(direction.y - direction.x, direction.x + direction.y) / l1;
}

float2 sky_atlas_uv(float3 direction) {
    return sky_atlas_direction_uv(direction) * sky_sampling.values.xy;
}

float4 fs_sky_atlas(BackgroundOutput input) : SV_Target0 {
    const float2 uv = sky_atlas_uv(normalize(input.direction));
    const float3 color = environment_background.SampleLevel(environment_sampler, uv, 0.0).rgb;
    return float4(color * sky_sampling.values.z, 1.0);
}

[[vk::binding(30, 0)]] Texture2D<float4> sky_gradient;
[[vk::binding(31, 0)]] Texture2D<float4> sky_panorama_mask;
[[vk::binding(32, 0)]] Texture2D<float> sky_angle_lookup;
struct SkyPanoramaMapping {
    float4 uv;
    float4 rotation_blend;
};
[[vk::binding(33, 0)]] ConstantBuffer<SkyPanoramaMapping> sky_panorama_mapping;
[[vk::binding(34, 0)]] SamplerState sky_angle_sampler;

float4 fs_sky_panorama(BackgroundOutput input) : SV_Target0 {
    const float3 direction = -normalize(input.direction);
    const float u = direction.z == 0.0 ? (direction.x < 0.0 ? 0.75 : 0.25) :
        1.0 - (atan2(direction.x, direction.z) + PI) / (2.0 * PI);
    const float angle_u = frac(direction.y * 0.4990234375 + 0.5009765625);
    const float v = 1.0 - sky_angle_lookup.SampleLevel(sky_angle_sampler, float2(angle_u, 0.5), 0.0);
    float2 gradient_uv = saturate(float2(u, v));
    float2 panorama_uv = saturate(float2(u, v) * sky_panorama_mapping.uv.xy + sky_panorama_mapping.uv.zw);
    gradient_uv.x = (gradient_uv.x + sky_panorama_mapping.rotation_blend.x) * sky_panorama_mapping.rotation_blend.y;
    panorama_uv.x = (panorama_uv.x + sky_panorama_mapping.rotation_blend.x) * sky_panorama_mapping.rotation_blend.y;
    const float3 gradient = sky_gradient.SampleLevel(environment_sampler, gradient_uv, 0.0).rgb;
    const float3 panorama = environment_background.SampleLevel(environment_sampler, panorama_uv, 0.0).rgb;
    const float mask = sky_panorama_mask.SampleLevel(environment_sampler, panorama_uv, 0.0).r;
    const float weight = mask * sky_panorama_mapping.rotation_blend.z + sky_panorama_mapping.rotation_blend.w;
    return float4(lerp(gradient, panorama, weight), 1.0);
}

float2 sky_packed_uv(float3 direction, float2 extent, float2 logical_scale) {
    const float inverse_l1 = rcp(dot(abs(direction), 1.0));
    const float2 diagonal = float2(direction.y - direction.x, direction.x + direction.y) * inverse_l1;
    const float2 uv = float2(0.5 + (direction.z >= 0.0 ? diagonal.x - 1.0 : 1.0 - diagonal.x) * 0.25,
        0.5 + diagonal.y * 0.5);
    const float2 border = float2(8.0, 4.0) / extent;
    return uv * (logical_scale - 2.0 * border) + border;
}

float4 fs_sky_packed_hemispheres(BackgroundOutput input) : SV_Target0 {
    uint width, height;
    environment_background.GetDimensions(width, height);
    const float2 padded_uv = sky_packed_uv(input.direction, float2(width, height), sky_sampling.values.xy);
    const float3 color = environment_background.SampleLevel(environment_sampler, padded_uv, 0.0).rgb;
    return float4(color * sky_sampling.values.z, 1.0);
}

/** @brief 原普通遮罩天空使用同一投影、独立图像尺寸及绿色阈值。 */
float4 fs_sky_mask_blend(BackgroundOutput input) : SV_Target0 {
    const float3 direction = input.direction;
    float2 color_uv = sky_atlas_uv(direction);
    float2 mask_uv = sky_atlas_direction_uv(direction);
    if (sky_blend_sampling.values.z != 0.0) {
        uint color_width, color_height, mask_width, mask_height;
        environment_background.GetDimensions(color_width, color_height);
        sky_blend_mask.GetDimensions(mask_width, mask_height);
        color_uv = sky_packed_uv(direction, float2(color_width, color_height), sky_sampling.values.xy);
        mask_uv = sky_packed_uv(direction, float2(mask_width, mask_height), float2(1.0, 1.0));
    }
    const float3 color = environment_background.SampleLevel(environment_sampler, color_uv, 0.0).rgb;
    const float3 next = sky_blend_color.SampleLevel(environment_sampler, color_uv, 0.0).rgb;
    const float mask = sky_blend_mask.SampleLevel(environment_sampler, mask_uv, 0.0).g;
    const float lower = saturate(mask - sky_blend_sampling.values.y);
    const float upper = saturate(mask + sky_blend_sampling.values.y);
    const float t = saturate((sky_blend_sampling.values.x - lower) / (upper - lower));
    const float blend = t * t * (3.0 - 2.0 * t);
    return float4(lerp(color, next, blend) * sky_sampling.values.z, 1.0);
}

/** @brief 原主层先用近似球面坐标重构方向，再从双半球图集采样。 */
float2 sky_distortion_spherical_uv(float3 direction) {
    const float absolute_y = abs(direction.y) + 1.0e-10;
    const bool positive_x = direction.x >= 0.0;
    const float ratio = (direction.x + (positive_x ? -absolute_y : absolute_y)) / (abs(direction.x) + absolute_y);
    const float azimuth = ((0.1963 * ratio * ratio - 0.9817) * ratio +
        (positive_x ? 0.25 * PI : 0.75 * PI)) * (direction.y >= 0.0 ? 1.0 : -1.0);
    const float z = abs(direction.z);
    const float z2 = z * z;
    const float polar = (1.570728778839 - 0.2121143937111 * z +
        0.07426100224257 * z2 - 0.01872929930687 * z * z2) * sqrt(max(0.0, 1.0 - z));
    return float2(0.5 - azimuth / (2.0 * PI), (direction.z >= 0.0 ? polar : PI - polar) / PI);
}

float3 sky_distortion_spherical_direction(float2 uv) {
    float sine_azimuth, cosine_azimuth, sine_polar, cosine_polar;
    sincos(PI - 2.0 * PI * uv.x, sine_azimuth, cosine_azimuth);
    sincos(PI * uv.y, sine_polar, cosine_polar);
    return float3(cosine_azimuth * sine_polar, sine_azimuth * sine_polar, cosine_polar);
}

float3 sky_distortion_color(float2 uv, float2 extent) {
    const float3 direction = sky_distortion_spherical_direction(uv);
    const float2 padded = sky_packed_uv(direction, extent, sky_sampling.values.xy) + 0.5 / extent;
    return environment_background.SampleLevel(environment_sampler, padded, 0.0).rgb;
}

/** @brief 原主层普通显示路径在预览固定相位零处取两次位移样本。 */
float4 fs_sky_distortion(BackgroundOutput input) : SV_Target0 {
    uint vector_width, vector_height, color_width, color_height;
    sky_distortion_vectors.GetDimensions(vector_width, vector_height);
    environment_background.GetDimensions(color_width, color_height);
    const float2 uv = sky_distortion_spherical_uv(normalize(input.direction));
    const float3 direction = sky_distortion_spherical_direction(uv);
    const float2 vector_extent = float2(vector_width, vector_height);
    const float2 vector_uv = sky_packed_uv(direction, vector_extent, float2(1.0, 1.0)) + 0.5 / vector_extent;
    const float2 vectors = sky_distortion_vectors.SampleLevel(environment_sampler, vector_uv, 0.0);
    const float mask = sky_distortion_blend.SampleLevel(
        environment_sampler, vector_uv * sky_distortion_sampling.values.x, 0.0).r;
    const float width = sky_distortion_sampling.values.y;
    const float weight = saturate((1.0 - mask * (1.0 - width)) / width);
    const float2 shifted = uv + vectors * (sky_distortion_sampling.values.z * (0.5 * sky_distortion_sampling.values.w));
    const float2 extent = float2(color_width, color_height);
    const float3 color = lerp(sky_distortion_color(uv, extent), sky_distortion_color(shifted, extent), weight);
    return float4(color * sky_sampling.values.z, 1.0);
}

float2 sky_radial_uv(float3 direction) {
    const float horizontal = length(direction.xy);
    const float2 radial = horizontal > 0.0
        ? direction.xy * (asin(min(horizontal, 1.0)) * (2.0 / PI) / horizontal)
        : float2(0.0, 0.0);
    return 0.5 + 0.5 * radial;
}

float2 sky_motion_atlas_uv(float2 uv) {
    const float2 radial = uv * 2.0 - 1.0;
    const float radius = length(radial);
    const float horizontal = sin(radius * (0.5 * PI));
    const float2 xy = radius > 0.0 ? radial * (horizontal / radius) : float2(0.0, 0.0);
    const float z = sqrt(max(0.0, 1.0 - horizontal * horizontal));
    return sky_atlas_uv(float3(xy, z));
}

float4 fs_sky_sequence(BackgroundOutput input) : SV_Target0 {
    const float position = clamp(frame.map_environment.x, 0.0, sky_sampling.values.w);
    const uint previous = uint(position);
    const float fraction = position - float(previous);
    const float3 direction = normalize(input.direction);
    if (fraction == 0.0) {
        const float3 color = sky_colors.SampleLevel(environment_sampler, float3(sky_atlas_uv(direction), previous), 0.0).rgb;
        return float4(color * sky_sampling.values.z, 1.0);
    }
    const float2 radial = sky_radial_uv(direction);
    const float4 coefficients = sky_motion_coefficients[previous];
    const float2 motion = sky_motion.SampleLevel(environment_sampler, float3(radial, previous), 0.0)
        * coefficients.xy + coefficients.zw;
    const float2 current_uv = sky_motion_atlas_uv(radial - fraction * motion);
    const float2 next_uv = sky_motion_atlas_uv(radial + (1.0 - fraction) * motion);
    const float3 current = sky_colors.SampleLevel(environment_sampler, float3(current_uv, previous), 0.0).rgb;
    const float3 next = sky_colors.SampleLevel(environment_sampler, float3(next_uv, previous + 1), 0.0).rgb;
    const float3 color = lerp(current, next, fraction);
    return float4(color * sky_sampling.values.z, 1.0);
}
