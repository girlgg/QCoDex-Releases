// %85..301。外层和两处矩形分区均使用原生行值，后一个分区优先。
struct BfFacadeLayout {
    // 两层深度及其表面索引，按深度、索引交错。
    float4 first;
    // 每列宽度、窗框索引、玻璃索引、横档位置。
    float4 second;
    // 每行 xy、zw 分别控制一层。左下给出起点和间隔，右上给出末端留量和开口尺寸。
    float4 left;
    float4 bottom;
    float4 right;
    float4 top;
};

BfFacadeLayout bfFacadeLayout(int style, float2 extent, float2 uv) {
    float height = extent.y;
    BfFacadeLayout rows[3];
    if (style == 0 || style == 3) {
        BfFacadeLayout zone0 = {
            float4(0.5, style == 0 ? 0 : 16, 0.3, style == 0 ? 0 : 16),
            float4(0.75, 5, 2, 0.4),
            float4(0.5, 0, 0.5, 1),
            float4(height - 4.75, 0, height - 4.75, 0.5),
            float4(0.5, 1000, 2, 1),
            float4(1, 10, 2, 1.5)};
        rows[0] = zone0;
        BfFacadeLayout zone1 = {
            float4(0.3, style == 0 ? 0 : 16, 0.3, style == 0 ? 0 : 16),
            float4(0.75, 1, 2, 0),
            float4(2.25, 0.5, 2, 1),
            float4(8.5, 0, 8, 0.5),
            float4(1.75, 2, 2, 1.5),
            float4(5, 1000, 7, 2)};
        rows[1] = zone1;
        BfFacadeLayout zone2 = {
            float4(0.5, style == 0 ? 0 : 16, 2, 4),
            float4(2.5, 5, 2, 0.8),
            float4(1, 0, 1, 1),
            float4(0.5, 0, 0.5, 0.2),
            float4(3, 1000, 4, 10),
            float4(height - 8, 6, height - 7, 6)};
        rows[2] = zone2;
    } else if (style == 1) {
        BfFacadeLayout zone0 = {
            float4(0.4, 9, 0.2, 10),
            float4(0.75, 1, 2, 0.4),
            float4(0.5, 0.3, -1, 3),
            float4(height - 5, 0, height - 5, 0.5),
            float4(0.5, 3.7, 2, 1),
            float4(1, 10, 2, 1.5)};
        rows[0] = zone0;
        BfFacadeLayout zone1 = {
            float4(0.3, 9, 0.2, 10),
            float4(0.75, 1, 2, 0),
            float4(1.5, 0.5, 0.5, 1.5),
            float4(8.5, 0.3, 8.35, 0.75),
            float4(1.5, 1000, 1.5, 1.5),
            float4(5.5, 2.2, 5.65, 1.75)};
        rows[1] = zone1;
        BfFacadeLayout zone2 = {
            float4(0.4, 9, 0.2, 9),
            float4(2, 3, 2, 0.5),
            float4(1, 0, 1, 1),
            float4(0.5, 0.5, 0, 1),
            float4(1, 1000, 1, 1.5),
            float4(height - 8, 2.5, height - 7.5, 2)};
        rows[2] = zone2;
    } else if (style == 2 || style == 4) {
        BfFacadeLayout zone0 = {
            float4(0.4, 14, 0.2, 14),
            float4(0.75, 3, 2, 0.4),
            float4(0.2, 0.1, 0, 3),
            float4(height - 2.5, 0.5, 0, 0.5),
            float4(0.2, 100, 100, 1),
            float4(0.5, 0.2, 100, 1.5)};
        rows[0] = zone0;
        BfFacadeLayout zone1 = {
            float4(0.3, 14, 0.2, 10),
            float4(2, 3, 2, 0.4),
            float4(0.5, 0.5, 0.5, 1.25),
            float4(4.5, 0.3, 4.35, 0.75),
            float4(0.5, 1000, 1.5, 1.25),
            float4(2.5, 2.2, 2.65, 1.75)};
        rows[1] = zone1;
        BfFacadeLayout zone2 = {
            float4(0.2, style == 2 ? 9 : 14, 0.2, style == 2 ? 9 : 14),
            float4(2, 3, 2, 0.5),
            float4(0, 0, 0, 2),
            float4(0.5, 0.5, 0, 1),
            float4(0, 1000, 2, 1),
            float4(height - 4, 1.5, height - 3.5, 1)};
        rows[2] = zone2;
    } else if (style == 8) {
        BfFacadeLayout zone0 = {
            float4(0.1, 3, 0.2, 8),
            float4(2, 5, 7, 0),
            float4(2, 0.2, 2, 0.2),
            float4(height - 9.75, 0, height - 9.75, 0.2),
            float4(2, 2, 2, 2),
            float4(1, 10, 6.8, 1)};
        rows[0] = zone0;
        BfFacadeLayout zone1 = {
            float4(0.5, 3, 0.1, 6),
            float4(1.5, 5, 7, 0),
            float4(1, 2, 1.5, 0.2),
            float4(12.5, 0.3, 12.5, 0.5),
            float4(1.5, 200, 2.5, 3),
            float4(10, 2.7, 13, 2.5)};
        rows[1] = zone1;
        BfFacadeLayout zone2 = {
            float4(0.5, 3, 1, 3),
            float4(2.5, 1, 2, 0.8),
            float4(1, 0, 1, 1),
            float4(0.5, 0, 0.5, 0.2),
            float4(3, 1000, 4, 8),
            float4(height - 10, 6, height - 9, 6)};
        rows[2] = zone2;
    } else if (style == 9 || style == 11) {
        BfFacadeLayout zone0 = {
            float4(0.1, style == 9 ? 11 : 5, 0.3, style == 9 ? 11 : 5),
            float4(2, 5, 7, 0),
            float4(2, 0, 2, 0.5),
            float4(height - 8.75, 0, height - 8.75, style == 9 ? 0.2 : 5),
            float4(2, 1000, 3, 2),
            float4(1, 10, 2, style == 9 ? 4 : 1)};
        rows[0] = zone0;
        BfFacadeLayout zone1 = {
            float4(0.4, style == 9 ? 11 : 5, 0.2, style == 9 ? 3 : 6),
            float4(1.5, 1, 12, 0),
            float4(0.5, 1, 0.45, 1.1),
            float4(4, 0.3, 7.5, 0.5),
            float4(1.5, 3, 1.55, 2.9),
            float4(10, 1000, 14, 3)};
        rows[1] = zone1;
        BfFacadeLayout zone2 = {
            float4(0.4, style == 9 ? 13 : 3, 0.2, 3),
            float4(1, 1, 7, 0),
            float4(8.5, 1.5, 8.45, 1.6),
            float4(0.5, 0.3, 4, 0.5),
            float4(5.5, 2.5, 5.55, 2.4),
            float4(10, 1000, 14, 3)};
        rows[2] = zone2;
    } else if (style == 10 || style == 12) {
        BfFacadeLayout zone0 = {
            float4(0.1, style == 10 ? 8 : 5, 0.3, style == 10 ? 8 : 5),
            float4(2, 5, 7, 0),
            float4(2, 0, 2, 0.5),
            float4(height - 3.75, 0, height - 3.75, 0.2),
            float4(2, 1000, 3, 2),
            float4(1, 10, 2, 4)};
        rows[0] = zone0;
        BfFacadeLayout zone1 = {
            float4(0.4, style == 10 ? 8 : 5, 0.2, style == 10 ? 3 : 6),
            float4(1.5, 1, 12, 0),
            float4(0.5, 1, 0.25, 1.5),
            float4(4, 0.5, 3.875, 0.75),
            float4(1.5, 5, 1.75, 4.5),
            float4(6.5, 3, 10.125, 2.75)};
        rows[1] = zone1;
        BfFacadeLayout zone2 = {
            float4(0.6, 5, 0.2, 5),
            float4(1.5, 1, 15, 0),
            float4(12.5, 0.2, 12.45, 0.3),
            float4(4, 0.2, 3.95, 0.3),
            float4(13.5, 5.8, 13.55, 5.7),
            float4(6.5, 3.3, 10.05, 3.2)};
        rows[2] = zone2;
    } else {
        return (BfFacadeLayout)0;
    }
    BfFacadeLayout result = rows[0];
    [unroll]
    for (int i = 1; i < 3; ++i) {
        BfFacadeLayout zone = rows[i];
        if (all(uv > float2(zone.left.x, zone.bottom.x)) && all(uv < extent - float2(zone.right.x, zone.top.x))) {
            result = zone;
        }
    }
    return result;
}

// %1042..1080。每行分别给出底色、内沿、外沿、标量区间和覆盖系数。
struct BfFacadeFinish {
    float3 base;
    float3 inner;
    float3 outer;
    float2 range;
    float coverage;
};

BfFacadeFinish bfFacadeFinish(int style, float response) {
    switch (style) {
    default: {
        BfFacadeFinish finish = {
            float3(1, 0.52273494, 0.150809661),
            float3(0.645662546, 0.271208286, 0.105023764),
            float3(0.369218439, 0.212928116, 0.0928503647),
            float2(0.1, 0.3),
            0};
        return finish;
    }
    case 1: {
        BfFacadeFinish finish = {
            float3(0.38987723, 0.38987723, 0.38987723),
            float3(0.338071734, 0.338071734, 0.338071734),
            float3(0.638283193, 0.638283193, 0.638283193),
            float2(0.2, 0.7),
            0};
        return finish;
    }
    case 2: {
        BfFacadeFinish finish = {
            float3(0.00436120434, 0.00479100412, 0.00530721527),
            float3(0.029683454, 0.029683454, 0.0386150815),
            float3(0.0879742801, 0.101039462, 0.120123319),
            float2(0.9, 1),
            0};
        return finish;
    }
    case 3: {
        BfFacadeFinish finish = {
            float3(1.16787076, 1.15731502, 1.13773763),
            float3(1.1746558, 1.1260947, 1.08520555),
            float3(1.1746558, 1.14300644, 1.08520555),
            float2(0.5, 0.8),
            0};
        return finish;
    }
    case 4: {
        BfFacadeFinish finish = {
            float3(0.293053061, 0.283428311, 0.264580756),
            float3(0.273155779, 0.265226543, 0.255773932),
            float3(0.472790211, 0.454638809, 0.440342665),
            float2(0.1, 0.4),
            0};
        return finish;
    }
    case 5: {
        BfFacadeFinish finish = {
            float3(0.0870436952, 0.0787957311, 0.0741762146),
            float3(0.0212864038, 0.0212864038, 0.0212864038),
            float3(0.00614642585, 0.00614642585, 0.00614642585),
            float2(0.2, 0.7),
            0};
        return finish;
    }
    case 6: {
        BfFacadeFinish finish = {
            float3(0.279242933, 0.290959775, 0.367246479),
            float3(0.344881386, 0.370021105, 0.485484302),
            float3(0.308717936, 0.353690296, 0.464436293),
            float2(0.3, 0.6),
            0};
        return finish;
    }
    case 7: {
        BfFacadeFinish finish = {
            float3(0.833403051, 0.909262717, 1),
            float3(0.808264077, 0.891364157, 0.929988682),
            float3(0.739724457, 0.873309791, 0.880923808),
            float2(0.9, 1),
            0.9 * response};
        return finish;
    }
    case 8: {
        BfFacadeFinish finish = {
            float3(0.974198222, 0.936660051, 0.936660051),
            float3(0.912252128, 0.935114741, 0.961444676),
            float3(1, 1, 1),
            float2(0.5, 0.7),
            0.7};
        return finish;
    }
    case 9: {
        BfFacadeFinish finish = {
            float3(0.404528826, 0.383616269, 0.343386263),
            float3(0.653392434, 0.547024012, 0.432340771),
            float3(1, 0.936374009, 0.886972189),
            float2(0.1, 0.3),
            0};
        return finish;
    }
    case 10: {
        BfFacadeFinish finish = {
            float3(0.163151771, 0.013570671, 0),
            float3(0.0513342917, 0.0068374332, 0.00248524942),
            float3(0.369218439, 0.126436666, 0.0712134987),
            float2(0, 0.3),
            0};
        return finish;
    }
    case 11: {
        BfFacadeFinish finish = {
            float3(1.22987139, 0.893454373, 0.545977294),
            float3(0.863761783, 0.564931989, 0.387737095),
            float3(0.524749815, 0.403670162, 0.288192928),
            float2(0.1, 0.3),
            0};
        return finish;
    }
    case 12: {
        BfFacadeFinish finish = {
            float3(0.448569894, 0.475801706, 0.529222846),
            float3(0.357060343, 0.390884906, 0.412238538),
            float3(0.419675112, 0.482929379, 0.498375028),
            float2(0.9, 1),
            response};
        return finish;
    }
    case 13: {
        BfFacadeFinish finish = {
            float3(0.141552895, 0.0205922779, 0),
            float3(0.0437555648, 0.00338789565, 0),
            float3(0.00974170398, 0.00490080984, 0.00365807861),
            float2(0.1, 0.4),
            0};
        return finish;
    }
    case 14: {
        BfFacadeFinish finish = {
            float3(0.0947346762, 0.0359628163, 0.0154210096),
            float3(0.0306014121, 0.00787673704, 0.00493975775),
            float3(0.00229724194, 0.00155307341, 0.00129547657),
            float2(0.1, 0.4),
            0};
        return finish;
    }
    case 15: {
        BfFacadeFinish finish = {
            float3(0.531570673, 0.533718109, 0.458581239),
            float3(0.423461646, 0.427913338, 0.375583053),
            float3(0.502715766, 0.491713166, 0.417529702),
            float2(0.9, 1),
            response};
        return finish;
    }
    case 16: {
        BfFacadeFinish finish = {
            float3(1.61853278, 1.420506, 1.18485236),
            float3(1.22250247, 0.976422071, 0.812678039),
            float3(1.08488262, 0.906167507, 0.725796402),
            float2(0.1, 0.3),
            0};
        return finish;
    }
    }
}

// %1519..1555。楼栋和两级窗格使用不同索引范围。
float3 bfFacadeLight(int index) {
    switch (index) {
    case 0: return float3(0.359134287, 0.413966298, 0.538669884);
    case 1: return float3(0.911407471, 0.877333879, 0.744030595);
    case 2: return float3(1, 0.779304564, 0.538669884);
    case 3: return float3(0.812834144, 0.813870907, 0.740202069);
    case 4: return float3(1, 0.841522753, 0.452553719);
    case 5: return float3(0.336511701, 0.411209971, 0.513673902);
    case 6: return float3(0.598309577, 0.838841796, 0.974227428);
    case 7: return float3(0.347290039, 0.404281765, 0.594581544);
    case 8: return float3(0.600412071, 0.672101676, 0.674189627);
    case 9: return float3(0.5484249, 0.641811728, 0.875036836);
    default: return float3(0.024143111, 0.024143111, 0.024143111);
    }
}

// 27309814，6b546c7b / 8b716e2e。由立面 UV、屏幕导数和视向逐层求交。
struct BfFacadeParams {
    uint4 surface_words[2];
    uint4 collection_words[33];
    uint draw_flags;
    float window_response;
    float interior_scale;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfFacadeParams> params;
[[vk::binding(1, 1)]] Texture2D<float4> roomMap;
[[vk::binding(2, 1)]] SamplerState facadeSampler;
[[vk::binding(3, 1)]] Texture2D<float4> roomMask;
[[vk::binding(5, 1)]] Texture2D<float4> surfaceMap;

float2 bfFacadeProject(float3 p, float3 axis) {
    float3 value = abs(axis);
    float3 weight = step(max(value.yzx, value.zxy), value);
    return p.zy * weight.x + p.xz * weight.y + p.xy * weight.z;
}

struct BfFacadeGrid {
    float2 cell;
    float2 uv;
    float2 size;
    float open;
    float border;
};

// %353..454、%645..750。边界外仍计算局部坐标，交点和遮挡分别按开口权重合并。
BfFacadeGrid bfFacadeGrid(float2 p, float2 extent, float2 start, float2 end, float2 gap, float2 width) {
    BfFacadeGrid grid;
    float2 span = extent - start - end;
    grid.cell = 0;
    grid.uv = 0;
    grid.size = 1;
    grid.open = 0;
    grid.border = 1;
    if (all(span >= 1)) {
        float2 pitch = gap + width;
        float2 scale = span / (max(1, floor(span / pitch)) * pitch);
        float2 period = scale * pitch;
        float2 offset = p - start;
        float2 coord = offset / period;
        float2 ratio = scale * gap / period;
        float2 f = frac(coord);
        grid.cell = floor(coord);
        grid.uv = (f - ratio) / (1 - ratio);
        grid.size = scale * width;
        grid.open = all(offset >= 0) && all(p <= extent - end) && all(f >= ratio) ? 1 : 0;
        float2 edge = 1 - 2 * abs(saturate(f / ratio) - 0.5);
        if (all(offset > 0.5 * scale * gap) && all(p < extent - end)) {
            grid.border = max(max(edge.x, edge.y), grid.open);
        }
    }
    return grid;
}

struct BfFacadeHit {
    float3 distance;
    float3 local;
    float3 normal;
    float back;
    float edge;
    float shadow;
};

// %455..605、%751..878、%935..1029。并列最小分量同时参与点积。
BfFacadeHit bfFacadeBox(float3 origin, float2 uv, float3 size, float3 ray, float3 n, float3 side, float3 light) {
    float3 s = sign(ray);
    float3 delta = size * s;
    float3 toFace = delta * float3(lerp(uv, 1 - uv, s.xy * 0.5 + 0.5), 1);
    float3 t = toFace / ray;
    float3 face = step(t, min(t.yzx, t.zxy));
    BfFacadeHit hit;
    hit.distance = dot(t, face) * ray;
    float3 corner = origin + toFace;
    float3 relative = origin + hit.distance - min(corner, corner - delta);
    hit.local = relative / size;
    float bevel = 1 - saturate((1 - hit.local.z) * size.z / min(size.z, 0.1));
    hit.normal = lerp(side * s.x, n, bevel) * face.x +
        lerp(float3(0, -s.y, 0), n, bevel) * face.y + n * face.z;
    hit.back = face.z;
    float3 edge = max(1, size * 0.01) * (1 - 2 * abs(hit.local - 0.5));
    hit.edge = dot(min(edge.yzx, edge.zxy), face);
    float travel = (origin.z + hit.distance.z) / light.z;
    float2 projected = (relative.xy + travel * light.xy) / size.xy;
    float2 amount = saturate(2 * size.xy * (1 - 2 * abs(projected - 0.5)));
    hit.shadow = max(min(amount.x, amount.y), 1 - 2 * saturate(abs(travel) - 0.5));
    return hit;
}

float3 bfFacadeSpace(float3 v, float3 n, float3 side) {
    return float3(v.x * side.x + v.z * n.x, v.y + v.z * n.y, v.x * side.z + v.z * n.z);
}

float3 bfFacadeNoise(float3 p, float3 world, float3 n, BfFacadeFinish finish,
    float concavity, float edge, out float noise) {
    // %1105..1335。三种尺度的红蓝和 alpha 相乘，绿色相加。
    float3 normal = cross(ddx_coarse(p), ddy_coarse(p));
    if (any(normal != 0)) {
        normal = normalize(normal);
    }
    float2 uv = bfFacadeProject(p, normal) * 0.1;
    float4 a = surfaceMap.SampleBias(facadeSampler, uv, mipBias);
    float4 b = surfaceMap.SampleBias(facadeSampler, uv * 0.1, mipBias);
    float4 c = surfaceMap.SampleBias(facadeSampler, uv * 10, mipBias);
    noise = 4 * a.a * b.a * c.a;
    float3 color = lerp(finish.base, finish.inner, saturate(concavity - 16 * a.b * b.b * c.b));
    color = lerp(color, finish.outer, saturate(-4 * (edge + (noise - 1) * 0.5)));
    color *= 1 + 0.2 * (min(32 * a.r * b.r * c.r, 2) - 1);
    color = lerp(dot(color, 0.3333.xxx).xxx, color, 1 + 0.2 * (min(8 * (a.g + b.g + c.g), 1.5) - 1));
    float blend = surfaceMap.SampleBias(facadeSampler, bfFacadeProject(world, n) * 0.001, mipBias).a;
    return lerp(color, float3(0.4050367, 0.3865393, 0.3729962), blend);
}

float3 bfFacadeWindowTint(int index) {
    int choice = index % 5;
    return bfFacadeLight(choice == 3 ? 0 : choice == 1 || choice == 2 ? choice : 10);
}

// %1336..1642。相交平面与五单位采样点分别计算近、远两种光强。
float3 bfFacadeInterior(float3 p, float3 ray, BfFacadeGrid grid, float2 local, float seed, float distanceToEye,
    float height) {
    float2 id = grid.cell + 1;
    float row = frac(sin(dot(id.yy, float2(12.9898, 78.233))) * 43758.546875);
    float base = p.y - local.y * grid.size.y;
    float above = (1 - local.y) * grid.size.y;
    float low = base - 0.2;
    float high = p.y + above + 0.2;
    float top = ray.y < 0 ? 0 : 1;
    float3 offset = ((lerp(low, high, top) - p.y) / ray.y) * ray;
    float2 uv = (p.xz + offset.xz + row * 10) * 0.01;
    float level = roomMap.SampleBias(facadeSampler, uv, mipBias).x;
    float spot = roomMap.SampleBias(facadeSampler, floor(uv * 200) * 0.005, mipBias).x;
    float3 warm = float3(1, 0.6895418, 0.3819073);
    float3 light = (exp2(log2(level) * 16) + level) * warm + (spot < 0.995 ? 0 : 10);
    float2 centered = (local - 0.5) * grid.size;
    float falloff = 1 - saturate(length(offset + float3(centered, 0)) / (3 * grid.size.y));
    light = 2 * falloff * light + falloff * falloff * float3(0.1690279, 0.1858198, 0.2);
    float mask = roomMask.SampleBias(facadeSampler, uv * 5, mipBias).x;
    light *= saturate((1 - mask) * (0.5 * top + 0.5));

    float3 farPoint = p + 5 * ray;
    float fades = 1 - saturate(length(p.xy - centered - farPoint.xy) / grid.size.y);
    float band = roomMap.SampleBias(facadeSampler, (farPoint.xz + row * 10) * 0.01, mipBias).x;
    float y = (farPoint.y - low) / (high - low);
    float3 farLight = band * y * saturate(5 * (1 - y)) * warm + fades * float3(0.4225696, 0.4645495, 0.5);
    if (offset.z <= -5) {
        light = farLight * 0.8798492;
    }

    // %1477..1578。每行、每窗以及二乘二邻域各有独立的选色索引。
    float random = frac(sin(dot(id, float2(12.989, 78.233))) * 43758.546875);
    float group = frac(sin(dot(ceil(id * 0.5), float2(12.989, 78.233))) * 43758.546875);
    float building = float(int(seed));
    int first = int(row * 159.349 + id.y + building);
    int second = int(group * 459.687 + id.y + building + float(first));
    float3 tint = bfFacadeLight(int(building + height * 0.737) % 10);
    float3 combined = bfFacadeWindowTint(first) * tint * bfFacadeWindowTint(second);
    tint = lerp(combined, tint * 0.333 * dot(combined, 1.0.xxx), 0.6);
    light *= (1 + 5 * saturate(distanceToEye * 0.005)) * asfloat(params.surface_words[1].y) * tint;

    float2 shift = (ray.xy / ray.z) * 0.2;
    if (abs(shift.x - centered.x) <= grid.size.x * 0.43 &&
        p.y - shift.y >= base + grid.size.y * 2.5 * random && random <= 0.4) {
        light = (1 - abs(2 * saturate(frac(random * 10)) - 1)) * 0.2862107 * saturate(above / (grid.size.y * 0.5));
    }
    return light;
}

BfGBuffer facadeGBuffer(BfTintVertex input) {
    float3 n = normalize(float3(input.rowX.z, input.rowY.z, input.rowZ.z));
    float3 side = n.x == 0 && n.z == 0 ? 0 : normalize(float3(-n.z, 0, n.x));
    float3 world = input.world;
    float2 uv = float2(input.uv.x, 1 - input.uv.y);
    float3 projected = bfFacadeSpace(world, n, side);
    float2 units = abs(float2(ddx_coarse(projected.x) / ddx_coarse(uv.x),
        ddy_coarse(projected.y) / ddy_coarse(uv.y))) * 0.25;
    float2 counts = max(1, select(abs(frac(units) - 0.5) < 0.01, floor(units), round(units)));
    float scale = counts.y * 4 > 30 ? 1 : 1.25;
    float2 extent = counts * 4 * scale;
    float2 coord = extent * uv;
    int style = params.surface_words[0].w != 0 ? asint(params.surface_words[1].x) : int(floor(extent.y * 0.25)) % 5;
    style = min(style + (extent.y < 50 ? 0 : 8), 12);
    BfFacadeLayout layout = bfFacadeLayout(style, extent, coord);
    float3 view = normalize(eye - world);
    float3 ray = bfFacadeSpace(view, n, side) * float3(1, -1, -1);
    ray = select(abs(ray) > 0.001, ray, 0.001.xxx);
    float3 light = bfFacadeSpace(characterLight.xyz, n, side) * float3(1, -1, 1);

    // %353..907。第一层的交点成为第二层的起点，任一层关闭时不进入内层。
    BfFacadeGrid a = bfFacadeGrid(coord, extent, float2(layout.left.x, layout.bottom.x),
        float2(layout.right.x, layout.top.x), max(float2(layout.left.y, layout.bottom.y), 0.001),
        float2(layout.right.y, layout.top.y));
    float3 p = float3(coord, 0);
    BfFacadeHit wall = bfFacadeBox(p, a.uv, float3(a.size, layout.first.x), ray, n, side, light);
    p += wall.distance * a.open;
    float3 normal = lerp(n, wall.normal, a.open);
    float finish = lerp(layout.first.y, layout.first.w, a.open * wall.back);
    BfFacadeGrid b = bfFacadeGrid(p.xy, extent, float2(layout.left.z, layout.bottom.z),
        float2(layout.right.z, layout.top.z), float2(layout.left.w, layout.bottom.w),
        float2(layout.right.w, layout.top.w));
    BfFacadeHit frame = bfFacadeBox(p, b.uv, float3(b.size, layout.first.z), ray, normal, side, light);
    float open = min(a.open, b.open);
    p += frame.distance * open;
    normal = lerp(normal, frame.normal, open);
    float pane = open * frame.back;
    finish = lerp(finish, layout.second.y, pane);

    // %908..1044。分栏数、横档高度和两侧各 0.1 的框宽决定第三层开口。
    float columns = max(1, floor(b.size.x / layout.second.x));
    float split = clamp(layout.second.w, 0.001, 0.999);
    float2 unit = float2(frac(columns * frame.local.x),
        frame.local.y <= split ? frame.local.y / split : (frame.local.y - split) / (1 - split));
    float2 size = float2(b.size.x / columns, b.size.y * (frame.local.y <= split ? split : 1 - split));
    float2 center = unit - 0.5;
    float2 inset = size * center / (size - 0.2);
    float inside = all(abs(inset) <= 0.5) ? 1 : 0;
    BfFacadeHit glass = bfFacadeBox(p, inset + 0.5, float3(size - 0.2, 0.1), ray, normal, side, light);
    float window = pane * glass.back * inside;
    finish = lerp(finish, layout.second.z, window);
    float response = asfloat(params.surface_words[0].x);
    BfFacadeFinish material = bfFacadeFinish(int(floor(finish)), response);
    float wallAO = lerp(1, wall.edge + (1 - wall.edge) * wall.local.z, a.open);
    float frameAO = lerp(1, frame.edge + (1 - frame.edge) * frame.local.z, open);
    float glassAO = lerp(1, glass.edge + (1 - glass.edge) * glass.local.z, pane * inside);
    float ao = wallAO * frameAO * glassAO;
    p += glass.distance * pane;

    float2 edge = 1 - 2 * abs(input.uv - 0.5);
    float border = min(saturate(min(edge.x, edge.y) * 2.5), lerp(b.border, a.border, 1 - a.open));
    float rim = min(1, min(lerp(1, wall.edge, a.open), lerp(1, frame.edge, open)));
    float depth = min(rim, lerp(1, glass.edge, pane));
    float2 shade = saturate(5 * size * (1 - 2 * abs(center)));
    float cut = pane * (1 - inside);
    float edgeShade = lerp(depth, 1 - 2 * abs(min(shade.x, shade.y) - 0.5), cut);
    float detail = min(border, lerp(edgeShade, min(edgeShade, lerp(depth, rim, cut)), 0.9));
    float noise;
    float3 color = bfFacadeNoise(p, world, n, material, 1 - ao, detail, noise);

    // %1489..1519、%1643..1693。远距离逐步还原几何法线和立面明度。
    float3 anchor = world - float3(coord.x * side.x, coord.y, dot(n.xy, coord));
    float3 blocks = floor(abs(anchor) * 0.02);
    float seed = blocks.x + (counts.y + counts.x) * 4 * scale + blocks.y + blocks.z;
    float distanceToEye = length(world - eye);
    float3 interior = bfFacadeInterior(p, ray, b, frame.local.xy, seed, distanceToEye, extent.y);
    float3 radiance = interior * window;
    color = lerp(color, radiance, 0.5 * window);
    float farBlend = saturate((distanceToEye - 500) * 0.0005);
    color += (0.32 - dot(color, 0.26664.xxx)) * farBlend;
    float scalar = lerp(material.range.x, material.range.y, saturate(detail * 1.5 + noise));
    scalar = lerp(scalar, 0.2, farBlend);
    float coefficient = lerp(0.5, response, window);
    float coverage = saturate((1 - farBlend) * material.coverage - window * 0.1 * inverseHdrExposure * dot(interior, 1.0.xxx));

    normal = lerp(normal, glass.normal, pane * inside);
    normal = lerp(normal, n, window);
    normal = lerp(-side, normal, saturate((extent.x - coord.x) * 5));
    normal = lerp(normal, float3(0, 1, 0), saturate(n.y));
    float shadow = dot(n, characterLight.xyz) <= 0 ? 1 :
        min(lerp(1, wall.shadow, a.open), lerp(1, frame.shadow, open));
    normal = lerp(lerp(-characterLight.xyz, normal, shadow), n, farBlend);
    float vertical = 1 - input.uv.y * 0.8;
    float facing = lerp((ao + 0.6) * vertical, 1, saturate(n.y)) + window * uv.y * response;
    facing = saturate(lerp(facing, vertical, farBlend));
    bfHeightFactors(params.collection_words[0], params.collection_words[1], params.surface_words[0].z != 0,
        world.y, coverage, color, coefficient, scalar);
    BfGBuffer result = bfProjectedOutput(normal, view, float4(color, scalar), coefficient, coverage, facing, 1);
    result.radiance = float4(characterLight.w * (1 + 4 * farBlend) * inverseHdrExposure * radiance, 1);
    return result;
}
