#ifdef QCODEX_WATER_STATIC_SUN_DEPTH
[[vk::binding(QCODEX_WATER_STATIC_SUN_DEPTH, 0)]] StructuredBuffer<uint4> water_static_sun_depth;

// 原 World 根表的每棵树保留各自的深度区间。取最近的正深度，并保留矩编码的合并区间。
float3 water_shadow_sample(float2 uv, float stop_depth, bool read_depth = true) {
    const uint4 shape = water_static_sun_depth[3];
    const float2 pixel = uv * float(shape.x);
    const uint2 texel = uint2(pixel);
    const uint2 tile = texel / shape.y;
    const float2 local = frac(pixel / float(shape.y));
    const uint4 roots = water_static_sun_depth[4 + tile.y * shape.z + tile.x];
    uint total, stride;
    water_static_sun_depth.GetDimensions(total, stride);
    const uint nodes = total - shape.w;
    float3 sampled_depth = float3(-1e30, 1e30, -1e30);
    for (uint layer = 0; layer < 4; ++layer) {
        if (roots[layer] == 0 || roots[layer] >= nodes) {
            continue;
        }
        const uint4 tree = water_static_sun_depth[shape.w + roots[layer]];
        const float2 range = asfloat(tree.yz);
        sampled_depth.y = min(sampled_depth.y, range.y);
        sampled_depth.z = max(sampled_depth.z, range.x + range.y);
        if (!read_depth) {
            continue;
        }
        uint node = tree.x;
        int bit = firstbithigh(tree.w) - 1;
        for (uint step = 0; step <= 10 && node < nodes; ++step) {
            const uint4 entry = water_static_sun_depth[shape.w + node];
            if ((entry.x & 0x80000000u) != 0u) {
                float depth = asfloat(entry.y);
                if ((entry.x & 0x40000000u) != 0u) {
                    const float numerator = asfloat(entry.w) - dot(asfloat(entry.yz), local);
                    const float denominator = asfloat(entry.x & 0x3fffffffu);
                    depth = denominator > 0.0 ? saturate(numerator / denominator) : float(numerator > 0.0);
                }
                if (depth > 0.0) {
                    sampled_depth.x = max(sampled_depth.x, mad(depth, range.x, range.y));
                    if (sampled_depth.x > stop_depth) {
                        return sampled_depth;
                    }
                }
                break;
            }
            const uint2 quadrant = bit < 0 ? 0u : (texel >> uint(bit)) & 1u;
            node = entry[quadrant.x | (quadrant.y << 1)];
            --bit;
        }
    }
    return sampled_depth;
}

float2 water_shadow_project(float3 source_position) {
    const float4 position = float4(source_position, 1.0);
    return float2(dot(asfloat(water_static_sun_depth[0]), position), dot(asfloat(water_static_sun_depth[1]), position));
}

float water_shadow_clipmap_texel(uint layer) {
    return float(4u << layer) / float(water_static_sun_depth[3].x);
}

#ifdef QCODEX_WATER_SUN_MOMENT_CENTERS
[[vk::binding(QCODEX_WATER_SUN_MOMENT_CENTERS, 0)]] Texture2D<int4> water_sun_moment_centers;
#endif

float2 water_shadow_clipmap_center(uint layer) {
    const float group = 8.0 * water_shadow_clipmap_texel(layer);
#ifdef QCODEX_WATER_SUN_MOMENT_CENTERS
    return float2(water_sun_moment_centers.Load(int3(layer, 0, 0)).xy) * group;
#else
    const float2 projected_camera = water_shadow_project(engine_source_position(frame.camera_exposure.xyz));
    return trunc(projected_camera / group) * group;
#endif
}

#ifdef QCODEX_WATER_SUN_MOMENT_TILE_FILTER
// FF24 水面 PS 的 MSM_VOGEL_DISK 与 MSM_VOGEL_DISK_ROTATIONS 常量，按原二进制浮点保留。
static const float2 water_moment_vogel_disk[16] = {
    float2(-0.275236011f, -0.0486852005f),
    float2(-0.130349994f, 0.119410999f),
    float2(0.258345991f, -0.164339006f),
    float2(-0.0642559975f, -0.49585399f),
    float2(-0.162955001f, -0.313760012f),
    float2(-0.0858559012f, 0.319379985f),
    float2(0.152109995f, 0.198400006f),
    float2(0.352245986f, 0.128638998f),
    float2(-0.389946014f, -0.225980997f),
    float2(0.125f, 0.0f),
    float2(0.129593998f, 0.413165003f),
    float2(-0.365379989f, 0.150823995f),
    float2(0.456797987f, -0.100426003f),
    float2(-0.278432995f, 0.396043003f),
    float2(0.0189282f, -0.215676993f),
    float2(0.175716996f, -0.375497997f),
};

static const float2 water_moment_vogel_rotations[64] = {
    float2(1.0f, -0.0f),
    float2(-0.737369001f, -0.675490022f),
    float2(0.0874255002f, 0.996170998f),
    float2(0.608439028f, -0.793600976f),
    float2(-0.984713972f, 0.174181998f),
    float2(0.843755007f, 0.536728024f),
    float2(-0.259604007f, -0.965714991f),
    float2(-0.460907996f, 0.887448013f),
    float2(0.939321995f, -0.343037993f),
    float2(-0.924345016f, -0.381556988f),
    float2(0.423844993f, 0.905735016f),
    float2(0.299284995f, -0.954164028f),
    float2(-0.865212023f, 0.501407027f),
    float2(0.976675987f, 0.214720994f),
    float2(-0.575128019f, -0.818063021f),
    float2(-0.128511995f, 0.991707981f),
    float2(0.764649987f, -0.644446015f),
    float2(-0.999145985f, -0.0413192995f),
    float2(0.708827972f, 0.705380976f),
    float2(-0.0461897999f, -0.998933017f),
    float2(-0.64071101f, 0.767782986f),
    float2(0.991069973f, -0.133344993f),
    float2(-0.820856988f, -0.571133018f),
    float2(0.219478995f, 0.975616992f),
    float2(0.497182995f, -0.867645979f),
    float2(-0.952692986f, 0.303932995f),
    float2(0.907790005f, 0.419425011f),
    float2(-0.386058986f, -0.922474027f),
    float2(-0.338454992f, 0.940982997f),
    float2(0.885191023f, -0.465227991f),
    float2(-0.966969013f, -0.254893005f),
    float2(0.540835023f, 0.841127992f),
    float2(0.169378996f, -0.985551f),
    float2(-0.790624976f, 0.612300992f),
    float2(0.996585011f, 0.0825681016f),
    float2(-0.679077029f, -0.734067023f),
    float2(0.00487506017f, 0.999988019f),
    float2(0.671887994f, -0.740652978f),
    float2(-0.995733023f, 0.092280902f),
    float2(0.796557009f, 0.604562998f),
    float2(-0.178979993f, -0.983852983f),
    float2(-0.532608986f, 0.846361995f),
    float2(0.964438021f, -0.264308989f),
    float2(-0.889684975f, -0.45657599f),
    float2(0.347613007f, 0.937637985f),
    float2(0.377045989f, -0.926194012f),
    float2(-0.903657973f, 0.428256005f),
    float2(0.955612004f, 0.294629991f),
    float2(-0.505618989f, -0.862757027f),
    float2(-0.209957004f, 0.977711022f),
    float2(0.815249979f, -0.579110026f),
    float2(-0.992322981f, -0.123676002f),
    float2(0.648166001f, 0.761498988f),
    float2(0.0364479013f, -0.999336004f),
    float2(-0.701916993f, 0.712258995f),
    float2(0.998696029f, -0.0510591008f),
    float2(-0.770896971f, -0.63696003f),
    float2(0.138174996f, 0.990408003f),
    float2(0.567125022f, -0.823632002f),
    float2(-0.974536002f, 0.224233001f),
    float2(0.870059013f, 0.492947012f),
    float2(-0.308573991f, -0.951200008f),
    float2(-0.414994001f, 0.909824014f),
    float2(0.920580983f, -0.390551001f),
};

// FF24 水面 PS %4405–%4415。乘法、异或及位移使用原 uint32 环绕。
uint water_shadow_vogel_hash(uint seed) {
    const uint a = seed * uint(-63);
    const uint b = a ^ (a >> 17u);
    const uint c = (b * uint(-511)) ^ (b * uint(-8176));
    const uint d = c * uint(-7);
    return d ^ ((d ^ (c * uint(-7168))) >> 15u);
}

float2 water_shadow_vogel_offset(float2 uv, uint resolution) {
    const float source_edge = float(resolution);
    // 原 FF24 帧常量写入先读取并递增一个字节（0571d837–0571d855）。
    const uint frame_phase = frame.frame_sequence.x & 255u;
    const uint sample_seed = uint(uv.y * 353.0 * source_edge + uv.x * 613.0) + frame_phase;
    const uint rotation_seed = uint(uv.y * 277.0 * source_edge + uv.x * 599.0);
    const float2 sample = water_moment_vogel_disk[water_shadow_vogel_hash(sample_seed) & 15u];
    const float2 rotation = water_moment_vogel_rotations[water_shadow_vogel_hash(rotation_seed) & 63u];
    // 原第二个点积只反转 rotation 的 X 分量（%4450–%4452 / %4548–%4550）。
    return float2(dot(sample, rotation), dot(sample, float2(-rotation.x, rotation.y)));
}

bool water_shadow_near_tile_edge(float2 tile_uv, float margin) {
    return any(tile_uv < margin) || any(tile_uv > 1.0 - margin);
}
#endif
#endif
