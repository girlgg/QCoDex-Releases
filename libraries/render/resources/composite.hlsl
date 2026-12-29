[[vk::binding(0, 0)]] Texture2D<float4> hdr_texture;
[[vk::binding(1, 0)]] SamplerState hdr_sampler;
struct CompositeUniform { float4 values; };
[[vk::binding(2, 0)]] ConstantBuffer<CompositeUniform> params;
[[vk::binding(3, 0)]] Texture3D<float4> map_color_grade;
[[vk::binding(19, 0)]] Texture2D<float4> map_veil;
[[vk::binding(20, 0)]] ConstantBuffer<CompositeUniform> veil_params;
[[vk::binding(22, 0)]] Texture2D<float> local_log_luminance;
[[vk::binding(23, 0)]] Texture2D<float2> local_meter;
[[vk::binding(24, 0)]] ConstantBuffer<CompositeUniform> local_exposure_params;
struct CompositeOutput { float4 position : SV_Position; [[vk::location(0)]] float2 uv : TEXCOORD0; };
CompositeOutput vs_main(uint index : SV_VertexID) {
    const float2 positions[3] = {float2(-1.0, -3.0), float2(3.0, 1.0), float2(-1.0, 1.0)};
    CompositeOutput output; output.position = float4(positions[index], 0.0, 1.0);
    output.uv = output.position.xy * float2(0.5, -0.5) + 0.5; return output;
}
float3 linear_to_srgb(float3 value) {
    return select(value > 0.0031308, 1.055 * pow(max(value, 0.0), 1.0 / 2.4) - 0.055, 12.92 * value);
}
float4 display_color(float3 value) {
    const float3 mapped = clamp((value * (2.51 * value + 0.03)) / (value * (2.43 * value + 0.59) + 0.14), 0.0, 1.0);
    return float4(linear_to_srgb(mapped), 1.0);
}
float display_exposure() {
    float ev = params.values.x;
#ifdef FF_AUTO_EXPOSURE
    if (params.values.y > 0.0 && params.values.z == 0.0) {
        float2 meter = local_meter.Load(int3(0,0,0));
        float mean = meter.x / max(meter.y, 0.000061);
        float adjustment = log2(0.18) - mean * 1.44269504;
#ifdef FF_ASSET_METER
        // Keep detail in pale materials even when dark clothing dominates the foreground.
        adjustment = clamp(adjustment,-1.5,0.65);
#endif
        if (meter.y > 0.0) ev += adjustment;
    }
#endif
    return exp2(ev);
}
float4 fs_main(CompositeOutput input) : SV_Target0 {
    return display_color(hdr_texture.Sample(hdr_sampler, input.uv).rgb * display_exposure());
}

// cs_universal_clut_generate: PQ branch for an authored 32^3 texture with original input/output code values.
float3 map_grade_rec2020(float3 linear709) {
    const float3x3 to_rec2020 = float3x3(0.62741202, 0.32929056, 0.04330172,
        0.06912047, 0.91947850, 0.01140215,
        0.01642301, 0.08804203, 0.89562450);
    const float3 linear2020 = saturate(mul(to_rec2020, linear709) / 1024.0);
    const float3 p = pow(linear2020, 0.1593017578125);
    const float3 pq = pow((18.8515625 * p + 0.8359375) / (18.6875 * p + 1.0), 78.84375);
    const float3 uvw = (31.0 * pq + 0.5) / 32.0;
    const float3 graded = map_color_grade.SampleLevel(hdr_sampler, uvw, 0).rgb;
    const float3 n = pow(saturate(graded), 0.012683313339948654);
    const float3 unencoded = pow(max(n - 0.8359375, 0.0) / (18.8515625 - 18.6875 * n), 6.277394771575928);
    return unencoded * 1024.0;
}
float3 apply_map_color_grade(float3 linear709) {
    const float3x3 to_rec709 = float3x3(1.6605, -0.5877, -0.0728,
        -0.1246, 1.1330, -0.0084,
        -0.0182, -0.1006, 1.1187);
    return max(mul(to_rec709, map_grade_rec2020(linear709)), 0.0);
}
float4 fs_map_color_grade(CompositeOutput input) : SV_Target0 {
    const float3 value = hdr_texture.Sample(hdr_sampler, input.uv).rgb * display_exposure();
    return display_color(apply_map_color_grade(value));
}

float3 map_veil_hdr(float2 uv) {
    const float3 scene = hdr_texture.Sample(hdr_sampler, uv).rgb;
    const float weight = veil_params.values.x * params.values.y;
    const float3 veil = clamp(map_veil.Sample(hdr_sampler, uv).rgb, 0.0, 32255.0);
    return lerp(scene, veil, weight) * display_exposure();
}

float4 fs_map_veil(CompositeOutput input) : SV_Target0 {
    return display_color(map_veil_hdr(input.uv));
}

float4 fs_map_veil_color_grade(CompositeOutput input) : SV_Target0 {
    return display_color(apply_map_color_grade(map_veil_hdr(input.uv)));
}

struct FogFrame {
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
struct FogUniform {
    float4 direction_start;
    float4 extinction_inverse_range;
    float4 rayleigh_phase;
    float4 mie_anisotropy;
    float4 height;
};
[[vk::binding(4, 0)]] ConstantBuffer<FogFrame> fog_frame;
// Legacy Tonemap 仅修正场景项。Veil 从修正前的 HDR 独立采样。
float4 fs_map_local_exposure(CompositeOutput input) : SV_Target0 {
    const int3 pixel = int3(int2(input.position.xy), 0);
    const float4 scene = hdr_texture.Load(pixel);
    if (params.values.y == 0.0 || fog_frame.environment.w != 0.0) {
        return scene;
    }
    const float2 meter = local_meter.Load(int3(0, 0, 0));
    const float local_log = local_log_luminance.Load(pixel);
    const float difference = meter.x / meter.y - local_log;
    const float delta = sign(difference) * max(abs(difference) - local_exposure_params.values.y, 0.0);
    const float weight = local_exposure_params.values.x;
    const float gain = local_exposure_params.values.z != 0.0 ? exp(weight * delta) : lerp(1.0, exp(delta), weight);
    return float4(clamp(scene.rgb * gain, -65504.0, 65504.0), scene.a);
}

[[vk::binding(5, 0)]] ConstantBuffer<FogUniform> fog;
[[vk::binding(6, 0)]] Texture2D<float> fog_curve;
[[vk::binding(7, 0)]] Texture2D<float> fog_depth_single;
[[vk::binding(8, 0)]] Texture2DMS<float4> fog_color_msaa;
[[vk::binding(9, 0)]] Texture2DMS<float> fog_depth_msaa;
struct CloudShapeUniform {
    float4 minimum_distance_scale;
    float4 extent_step;
};
[[vk::binding(10, 0)]] Texture3D<float> cloud_distance;
[[vk::binding(11, 0)]] ConstantBuffer<CloudShapeUniform> cloud_shape;
[[vk::binding(12, 0)]] Texture2D<float> cloud_scene_view_depth;
struct CloudDirectParameters {
    float4 optical;
    float4 color;
    float4 phase_coefficients;
};
// 与前向场景帧已有的灯光缓冲布局一致。
struct CloudLight {
    float4 source;
    float4 radiance;
    float4 axis_u;
    float4 axis_v;
};
[[vk::binding(19, 0)]] Texture3D<float> cloud_directional_phase;
[[vk::binding(20, 0)]] ConstantBuffer<CloudDirectParameters> cloud_direct;
[[vk::binding(21, 0)]] StructuredBuffer<CloudLight> cloud_lights;

float3 map_coordinate_delta(float3 display_delta, float4x4 model_columns) {
    const float3 x = model_columns[0].xyz;
    const float3 y = model_columns[1].xyz;
    const float3 z = model_columns[2].xyz;
    return float3(dot(display_delta, x) / dot(x, x), dot(display_delta, y) / dot(y, y),
        dot(display_delta, z) / dot(z, z));
}

float3 display_ray(float2 ndc) {
    const float4 near_point = mul(fog_frame.inverse_view_projection, float4(ndc, 1.0, 1.0));
    const float4 far_point = mul(fog_frame.inverse_view_projection, float4(ndc, 0.0, 1.0));
    return normalize(far_point.xyz * near_point.w - near_point.xyz * far_point.w);
}

void cloud_ray_interval(CompositeOutput input, out float3 ray, out float3 box_minimum, out float start, out float end) {
    const float2 ndc = float2(2.0 * input.uv.x - 1.0, 1.0 - 2.0 * input.uv.y);
    const float3 display_direction = display_ray(ndc);
    const float4x4 columns = transpose(fog_frame.model);
    const float3 eye = map_coordinate_delta(fog_frame.camera_exposure.xyz - columns[3].xyz, columns);
    const float3 map_direction = map_coordinate_delta(display_direction, columns);
    const float map_per_display = length(map_direction);
    ray = map_direction / map_per_display;
    box_minimum = cloud_shape.minimum_distance_scale.xyz - eye;
    const float3 box_maximum = box_minimum + cloud_shape.extent_step.xyz;
    const float3 inv_ray = select(ray >= 0.0, 1.0, -1.0) / max(abs(ray), 1e-8);
    const float3 near_plane = min(box_minimum * inv_ray, box_maximum * inv_ray);
    const float3 far_plane = max(box_minimum * inv_ray, box_maximum * inv_ray);
    start = max(0.0, max(near_plane.x, max(near_plane.y, near_plane.z)));
    end = min(far_plane.x, min(far_plane.y, far_plane.z));
    const float scene_depth = cloud_scene_view_depth.Load(int3(int2(input.position.xy), 0));
    if (scene_depth < asfloat(0x7f7fffffu)) {
        const float along_view = dot(display_direction, display_ray(float2(0.0, 0.0)));
        end = min(end, scene_depth * (map_per_display / max(along_view, 1e-8)));
    }
}

float4 fs_map_cloud_shape(CompositeOutput input) : SV_Target0 {
    const float4 color = hdr_texture.Load(int3(int2(input.position.xy), 0));
    float3 ray, box_minimum;
    float start, end;
    cloud_ray_interval(input, ray, box_minimum, start, end);
    for (uint step = 0; step < 128 && start <= end; ++step) {
        const float3 uvw = (start * ray - box_minimum) / cloud_shape.extent_step.xyz;
        const float code = cloud_distance.SampleLevel(hdr_sampler, uvw, 0.0);
        const float distance = (code * 2.0 - 1.0) * cloud_shape.minimum_distance_scale.w;
        if (distance < 0.0) {
            return float4(lerp(color.rgb, float3(0.68, 0.73, 0.79), 0.7), color.a);
        }
        start += max(distance, cloud_shape.extent_step.w);
    }
    return color;
}

[[vk::binding(13, 0)]] Texture2D<float> cloud_type_map;
[[vk::binding(14, 0)]] Texture2D<float> cloud_density_profiles;
[[vk::binding(15, 0)]] Texture3D<float4> cloud_shape_noise;
[[vk::binding(16, 0)]] cbuffer CloudOpticalParameters {
    float4 cloud_density; // 早期密度偏置，强度，有理函数系数，剖面上限
    float4 cloud_noise; // 两频与噪声量，或 RGB 三频与指数
    float4 cloud_sampling; // x 为 RGB 密度的 mip 倍率，y 选择 FF25 双频线性模式，z 为自遮挡密度倍率
    float4 cloud_linear_noise; // xyz 原始噪声坐标偏移，w 原扰动中心值
    float4 cloud_color_phase;
    float4 cloud_probe_scale;
    uint4 cloud_probe[4];
};
[[vk::binding(17, 0)]] SamplerState cloud_noise_sampler;
[[vk::binding(18, 0)]] Texture2DArray<float> cloud_jitter;

float cloud_vertical_profile(int2 xy, uint2 extent, uint profile_width, float vertical, bool normalized_byte_type) {
    if (any(xy < 0) || any(xy >= int2(extent))) {
        return 0.0;
    }
    const float code = cloud_type_map.Load(int3(xy, 0));
    const float column = normalized_byte_type ? floor(code * (profile_width - 1u) + 0.5) : floor(code * profile_width);
    const float address = (column + 0.5) / profile_width;
    return cloud_density_profiles.SampleLevel(hdr_sampler, float2(address, vertical), 0.0);
}

float sample_cloud_profile(float3 uvw, bool normalized_byte_type) {
    uint width, height, profile_width, profile_height;
    cloud_type_map.GetDimensions(width, height);
    cloud_density_profiles.GetDimensions(profile_width, profile_height);
    const uint2 extent = uint2(width, height);
    const float2 texels = uvw.xy * float2(extent);
    const int2 cell = int2(floor(texels - 0.5));
    const float2 fraction = frac(texels + 0.5);
    const float top_left = cloud_vertical_profile(cell, extent, profile_width, uvw.z, normalized_byte_type);
    const float top_right = cloud_vertical_profile(cell + int2(1, 0), extent, profile_width, uvw.z, normalized_byte_type);
    const float bottom_left = cloud_vertical_profile(cell + int2(0, 1), extent, profile_width, uvw.z, normalized_byte_type);
    const float bottom_right =
        cloud_vertical_profile(cell + int2(1, 1), extent, profile_width, uvw.z, normalized_byte_type);
    return lerp(lerp(top_left, top_right, fraction.x), lerp(bottom_left, bottom_right, fraction.x), fraction.y);
}

/** @brief 云形检查按截断视线内的最大原剖面密度着色。 */
float4 fs_map_cloud_profile(CompositeOutput input) : SV_Target0 {
    const float4 color = hdr_texture.Load(int3(int2(input.position.xy), 0));
    float3 ray, minimum;
    float current, end;
    cloud_ray_interval(input, ray, minimum, current, end);
    const float step_range = max(cloud_shape.extent_step.w, (end - current) / 128.0);
    float peak = 0.0;
    for (uint i = 0; i < 128 && current < end && peak < 1.0; ++i) {
        const float3 uvw = (current * ray - minimum) / cloud_shape.extent_step.xyz;
        const float code = cloud_distance.SampleLevel(hdr_sampler, uvw, 0.0);
        const float distance = (code * 2.0 - 1.0) * cloud_shape.minimum_distance_scale.w;
        if (distance < 0.0) {
            peak = max(peak, sample_cloud_profile(uvw, true));
        }
        current += max(distance, step_range);
    }
    return float4(lerp(color.rgb, float3(0.68, 0.73, 0.79), 0.7 * peak), color.a);
}

/** @brief 由 FF25 CloudVolume 的类型图、垂直密度和双频噪声计算局部密度。
 * @note 固定原运动相位为 0；空气、光影与历史采样由地图帧另外负责。
 */
float local_cloud_density_ff25(float3 uvw) {
    float profile = sample_cloud_profile(uvw, false);
    if (profile > 0.0 && profile < cloud_density.w) {
        const float3 noise_position = uvw * cloud_shape.extent_step.xyz / cloud_shape.extent_step.x +
            cloud_linear_noise.xyz;
        const float broad = cloud_shape_noise.SampleLevel(cloud_noise_sampler, noise_position * cloud_noise.x, 0.0).r;
        const float detail = cloud_shape_noise.SampleLevel(cloud_noise_sampler, noise_position * cloud_noise.y, 0.0).g;
        if (cloud_sampling.y != 0.0) {
            // FF25 MP %909–916、SP %914–921 使用双频采样和原中心值直接扰动剖面。
            profile = saturate(profile + 2.0 * cloud_noise.z * (broad + detail - 2.0 * cloud_linear_noise.w));
        } else {
            const float base = pow(lerp(1.0 - detail, 1.0 - broad, profile), 10.0 - cloud_noise.z);
            const float eroded = saturate((profile - base) / (1.0 - base));
            profile = eroded * eroded / cloud_density.w;
        }
    }
    if (profile <= 0.0) {
        return 0.0;
    }
    const float biased = profile * 0.1 * cloud_density.x;
    // 对应 MP %932–946 / SP 同一段两个近似倒数，按原 32 位编码做减法。
    const float raw = biased * asfloat(2129859010u - asuint(1.0 - profile + biased));
    return asfloat(2129859010u - asuint(1.0 + cloud_density.z * raw)) * raw * cloud_density.y;
}

/** @brief 三个原线性通道分别采样，在稳定地图位置评估 FF24 的局部密度。 */
float local_cloud_density_rgb(float3 uvw, float footprint) {
    const float profile = sample_cloud_profile(uvw, true);
    if (profile <= 0.0) {
        return 0.0;
    }
    const float3 frequency = cloud_noise.xyz;
    const float3 lod = log2(max(1.0, footprint * frequency));
    const float broad = cloud_shape_noise.SampleLevel(cloud_noise_sampler, uvw * frequency.x, lod.x).r;
    const float detail = cloud_shape_noise.SampleLevel(cloud_noise_sampler, uvw * frequency.y, lod.y).g;
    const float fine = cloud_shape_noise.SampleLevel(cloud_noise_sampler, uvw * frequency.z, lod.z).b;
    const float value = pow(broad * detail * fine, cloud_noise.w) * profile * profile * cloud_density.w;
    // 保留原 i32→f32→i32 舍入和两次位模式近似倒数（原 %623–648）。
    const float biased = asfloat((int)(float)asint(value * cloud_density.x));
    const float residual = asfloat((int)(float)asint(1.0 - value));
    const float raw = asfloat(2129859010u - asuint(biased + residual)) * biased;
    return asfloat(2129859010u - asuint(1.0 + cloud_density.z * raw)) * raw * cloud_density.y;
}

float cloud_probe_coefficient(uint lane) {
    const uint pair = lane / 2;
    const uint packed = cloud_probe[pair / 4][pair % 4];
    return f16tof32((packed >> ((lane % 2) * 16)) & 0xffff);
}

float3 cloud_probe_band(uint band) {
    return float3(cloud_probe_coefficient(band), cloud_probe_coefficient(9 + band),
        cloud_probe_coefficient(18 + band));
}

/** @brief 使用原球谐基函数评价入射探针，方向按相应原云积分路径给定。 */
float3 cloud_world_incident(float3 ray, float phase) {
    const float x = ray.x;
    const float y = ray.y;
    const float z = ray.z;
    const float3 order_one = (cloud_probe_band(2) * z - cloud_probe_band(1) * y - cloud_probe_band(3) * x) *
        (phase * 0.48860251903533936);
    const float3 order_two =
        ((cloud_probe_band(8) * (x * x - y * y) + cloud_probe_band(4) * (2.0 * x * y)) * 0.5462742447853088 +
            (cloud_probe_band(7) * x + cloud_probe_band(5) * y) * (-1.0925484895706177 * z) +
            cloud_probe_band(6) * (0.946174681186676 * z * z - 0.31539157032966614)) * (phase * phase);
    return (0.282094806432724 * cloud_probe_band(0) + order_one + order_two) * cloud_probe_scale.x;
}

/** @brief 以 FF25 原云体的上行短射线衰减球谐探针，空间变换已核验为恒等。 */
float cloud_ambient_visibility(float3 position, float step_size) {
    if (any(position < 0.0) || any(position > 1.0)) {
        return 1.0;
    }
    const float code = cloud_distance.SampleLevel(hdr_sampler, position, 0.0);
    const float sdf = (code * 2.0 - 1.0) * cloud_shape.minimum_distance_scale.w;
    if (sdf >= 0.0) {
        return 1.0;
    }
    const float path = step_size + max(abs(sdf), step_size);
    return exp(-local_cloud_density_ff25(position) * path * cloud_sampling.z);
}

/** @brief FF24 云体短射线以相同的原剖面与密度函数估计指向地图方向光的遮挡。 */
float cloud_directional_visibility(float3 position, float footprint) {
    if (any(position < 0.0) || any(position > 1.0)) {
        return 1.0;
    }
    const float code = cloud_distance.SampleLevel(hdr_sampler, position, 0.0);
    if (code >= 0.5) {
        return 1.0;
    }
    return saturate(exp(-local_cloud_density_rgb(position, footprint) * cloud_direct.optical.w * cloud_direct.optical.z));
}

/** @brief FF25 原解析双瓣相函数使用位级平方根的分母近似。 */
float cloud_analytic_hg(float cosine, float anisotropy) {
    const float denominator = max(abs(1.0 + anisotropy * anisotropy - 2.0 * anisotropy * cosine), 0.001);
    const float root = asfloat((asuint(denominator) >> 1u) + 532487669u);
    return (1.0 - anisotropy * anisotropy) * (0.079577468 / (root * denominator));
}

float cloud_solar_phase(float cosine) {
    if (cloud_direct.color.w > 0.0) {
        const float4 coefficients = cloud_direct.phase_coefficients;
        const float phase = cloud_analytic_hg(cosine, coefficients.x);
        if (coefficients.w == 0.0) {
            return phase;
        }
        const float secondary = cloud_analytic_hg(cosine, coefficients.y) * (1.0 + cosine * cosine * coefficients.z) /
            (1.0 + coefficients.z * (1.0 / 3.0) * (1.0 + 2.0 * coefficients.y * coefficients.y));
        return lerp(phase, secondary, coefficients.w);
    }
    const float g = cloud_direct.optical.y;
    const float direction_sign = g > 0.0 ? 1.0 : -1.0;
    const float3 coordinate = float3(direction_sign * 0.5 * cosine + 0.4921875,
        0.07176496833562851, abs(g) - 0.03125);
    return cloud_directional_phase.SampleLevel(hdr_sampler, coordinate, 0.0);
}

float4 render_map_cloud_density(CompositeOutput input, bool rgb_noise, bool ambient_occlusion,
    bool directional_scattering, bool jittered_directional) {
    const int2 pixel = int2(input.position.xy);
    const float4 color = hdr_texture.Load(int3(pixel, 0));
    float3 ray, minimum;
    float current, end;
    cloud_ray_interval(input, ray, minimum, current, end);
    const float step_range = max(cloud_shape.extent_step.w, (end - current) / 192.0);
    uint noise_width, noise_height, noise_depth;
    cloud_shape_noise.GetDimensions(noise_width, noise_height, noise_depth);
    const float texel_scale = length(float3(noise_width, noise_height, noise_depth) / cloud_shape.extent_step.xyz);
    // 屏幕积分使用当前投影的像素锥，原低分辨率体积积分的 b2 光线锥不跨预览视图复用。
    const float cone = max(length(ddx(ray)), length(ddy(ray))) * texel_scale * cloud_sampling.x;
    float transmittance = 1.0;
    float3 scattered = 0.0;
    const bool has_world_probe = cloud_probe_scale.x > 0.0;
    float3 probe_direction = ray;
    if (rgb_noise && has_world_probe) {
        // FF24 b3[112] 是相机中心向量。其一阶球谐符号与 FF25 原像素视线约定相反。
        probe_direction = -normalize(map_coordinate_delta(display_ray(float2(0.0, 0.0)), transpose(fog_frame.model)));
    }
    const float3 world_incident = has_world_probe ? cloud_world_incident(probe_direction, cloud_color_phase.w) : 0.0;
    bool has_direct_light = false;
    float3 direct_incident = 0.0;
    float3 solar_direction = 0.0;
    float3 directional_offset = 0.0;
    float directional_footprint = 0.0;
    if (directional_scattering && fog_frame.light_count.x != 0 && fog_frame.light_count.w != 0) {
        const CloudLight light = cloud_lights[0];
        const float gain = fog_frame.map_environment_gain.x >= 0.0 ? fog_frame.map_environment_gain.x :
            cloud_direct.optical.x;
        has_direct_light = gain > 0.0 && light.source.w == 0.0 && any(light.radiance.rgb > 0.0);
        if (has_direct_light) {
            solar_direction = light.source.xyz;
            const float phase = cloud_solar_phase(dot(solar_direction, ray));
            direct_incident = phase * (3.141592653589793 * gain) * light.radiance.rgb;
            directional_offset = solar_direction * cloud_direct.optical.w / cloud_shape.extent_step.xyz;
            directional_footprint = cloud_direct.optical.w * cone;
        }
    }
    float probe_step = 0.0;
    float3 ambient_offset = 0.0;
    float ray_jitter = 0.0;
    if (ambient_occlusion) {
        uint width, height, depth;
        cloud_distance.GetDimensions(width, height, depth);
        const float2 horizontal_voxel = cloud_shape.extent_step.xy / float2(width, height);
        probe_step = 0.7071067690849304 * min(horizontal_voxel.x, horizontal_voxel.y);
        // MP %74–102 / SP 对应原像素地址。固定预览帧读取原第 0 层，槽 3 的整数像素偏移为 33、90。
        const uint2 pixel_cell = uint2(pixel) & 127u;
        const float shadow_jitter = cloud_jitter.Load(int4(pixel_cell, 0, 0));
        ray_jitter = cloud_jitter.Load(int4((pixel_cell + uint2(33, 90)) & 127u, 0, 0));
        const float shadow_step = probe_step * (0.25 + 0.75 * shadow_jitter);
        ambient_offset.z = shadow_step;
        if (jittered_directional) {
            directional_offset = solar_direction * shadow_step / cloud_shape.extent_step.xyz;
        }
    }
    for (uint i = 0; i < 192 && current < end && transmittance > 0.001; ++i) {
        const float3 uvw = (current * ray - minimum) / cloud_shape.extent_step.xyz;
        const float sdf = (cloud_distance.SampleLevel(hdr_sampler, uvw, 0.0) * 2.0 - 1.0) * cloud_shape.minimum_distance_scale.w;
        if (sdf > 0.0) {
            current += max(sdf, step_range);
            continue;
        }
        const float step = min(end - current, step_range);
        const float3 sample_position = uvw + (ray * (0.5 * step)) / cloud_shape.extent_step.xyz;
        const float density = rgb_noise
            ? local_cloud_density_rgb(sample_position, (current + 0.5 * step) * cone)
            : local_cloud_density_ff25(sample_position);
        const float optical_depth = density * step;
        // FF24 %669–687、FF25 MP %986–1012 / SP %991–1017 在阈值以内保留上一段的颜色和透射率。
        if (optical_depth <= cloud_probe_scale.y) {
            current += step;
            continue;
        }
        const float next_transmission = exp(-optical_depth);
        if (has_world_probe) {
            float visibility = 1.0;
            if (ambient_occlusion) {
                const float3 position = uvw + (ray * (step * ray_jitter) + ambient_offset) /
                    cloud_shape.extent_step.xyz;
                visibility = cloud_ambient_visibility(position, probe_step);
            }
            scattered += world_incident * cloud_color_phase.rgb *
                (visibility * transmittance * (1.0 - next_transmission));
        }
        if (has_direct_light) {
            float visibility;
            if (jittered_directional) {
                const float3 position = uvw + directional_offset +
                    ray * (step * ray_jitter) / cloud_shape.extent_step.xyz;
                visibility = cloud_ambient_visibility(position, probe_step);
            } else {
                visibility = cloud_directional_visibility(uvw + directional_offset, directional_footprint);
            }
            scattered += direct_incident * cloud_direct.color.rgb *
                (visibility * transmittance * (1.0 - next_transmission));
        }
        transmittance *= next_transmission;
        current += step;
    }
    return float4(color.rgb * transmittance + scattered, color.a);
}

float4 fs_map_cloud_density(CompositeOutput input) : SV_Target0 {
    return render_map_cloud_density(input, false, false, false, false);
}

float4 fs_map_cloud_rgb_density(CompositeOutput input) : SV_Target0 {
    return render_map_cloud_density(input, true, false, false, false);
}

float4 fs_map_cloud_occluded_density(CompositeOutput input) : SV_Target0 {
    return render_map_cloud_density(input, false, true, false, false);
}

float4 fs_map_cloud_rgb_density_with_light(CompositeOutput input) : SV_Target0 {
    return render_map_cloud_density(input, true, false, true, false);
}

float4 fs_map_cloud_occluded_density_with_light(CompositeOutput input) : SV_Target0 {
    return render_map_cloud_density(input, false, true, true, true);
}

// Atmospheric branch of the original forward surface fog shaders. The native 1D curve is stored as a single row.
float3 apply_map_fog(float3 color, float2 uv, float depth) {
    if (depth <= 0.0) {
        return color;
    }
    const float4 display_h = mul(fog_frame.inverse_view_projection,
        float4(2.0 * uv.x - 1.0, 1.0 - 2.0 * uv.y, depth, 1.0));
    const float4x4 columns = transpose(fog_frame.model);
    const float3 eye = fog_frame.camera_exposure.xyz;
    const float3 to_surface = map_coordinate_delta(display_h.xyz / display_h.w - eye, columns);
    const float length_to_surface = length(to_surface);
    if (length_to_surface <= fog.direction_start.w) {
        return color;
    }
    const float q = saturate((length_to_surface - fog.direction_start.w) * fog.extinction_inverse_range.w);
    const float x = q * (2.0 - q) * (127.0 / 128.0) + 1.0 / 256.0;
    const float curve = fog_curve.SampleLevel(hdr_sampler, float2(x, 0.5), 0.0);
    const float optical_curve = q - curve;
    if (optical_curve <= 0.0) {
        return color;
    }
    const float eye_height = map_coordinate_delta(eye - columns[3].xyz, columns).z;
    // Evaluate the same line integral from the denser endpoint to avoid 0 * infinity on long descending rays.
    const float endpoint_height = max(eye_height - fog.height.x, -fog.height.z) + min(to_surface.z, 0.0);
    const float height_span = abs(to_surface.z) * fog.height.y;
    const float average = height_span > 1e-6 ? (1.0 - exp(-height_span)) / height_span : 1.0;
    const float integrated_density = exp(-endpoint_height * fog.height.y) * average;
    const float density = (integrated_density + fog.height.w) * optical_curve;
    const float3 transmission = exp2(-fog.extinction_inverse_range.xyz * density);
    const float sun_angle = dot(to_surface / length_to_surface, fog.direction_start.xyz);
    const float rayleigh = (1.0 + sun_angle * sun_angle) * fog.rayleigh_phase.w;
    const float g = fog.mie_anisotropy.w;
    const float angle_term = 1.0 - g * sun_angle;
    const float mie = (1.0 - g * g) * 0.079577468 / (angle_term * angle_term);
    const float3 scatter = rayleigh * fog.rayleigh_phase.xyz + mie * fog.mie_anisotropy.xyz;
    return color * transmission + scatter * (1.0 - transmission);
}
float4 fs_map_fog_single(CompositeOutput input) : SV_Target0 {
    const int3 pixel = int3(input.position.xy, 0);
    const float4 color = hdr_texture.Load(pixel);
    return float4(apply_map_fog(color.rgb, input.uv, fog_depth_single.Load(pixel)), color.a);
}
float4 fs_map_fog_msaa(CompositeOutput input) : SV_Target0 {
    uint width, height, count;
    fog_depth_msaa.GetDimensions(width, height, count);
    const int2 pixel = int2(input.position.xy);
    float4 result = 0.0;
    for (uint sample = 0; sample < count; ++sample) {
        const float4 color = fog_color_msaa.Load(pixel, sample);
        result += float4(apply_map_fog(color.rgb, input.uv, fog_depth_msaa.Load(pixel, sample)), color.a);
    }
    return result / (float)count;
}
