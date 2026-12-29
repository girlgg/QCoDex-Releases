// e96bfcc6、cb754e67、53122f47。t0 每项 72 字节，t1 风场每项 64 字节。
struct BfWind {
    float4 current;
    float4 previous;
    float4 other[2];
};
[[vk::binding(18, 0)]] StructuredBuffer<BfWind> winds : register(t1);

struct BfClothInput {
    uint address;
    uint base;
    float enabled;
    float3 local;
    float2 coord;
    float3 color;
    float3 target;
    uint wind;
};

BfClothInput bfClothInput(BfVertex input) {
    BfClothInput p;
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint record = 72 * (firstInstance + index);
    p.wind = instanceRecords.Load(record);
    // 从第二个字开始，变换索引及其后十六个偏移与刚体相同。
    p.address = record + 4;
    p.base = bfTransformBase(p.address, false, 0);
    uint narrow = input.vertex * 4;
    uint bit = streams.Load(bfStreamOffset(p.address, 10) + narrow) & 65535;
    uint word = asuint(transforms[p.base + 4 + (bit >> 7)][(bit >> 5) & 3]);
    p.enabled = float((word >> (bit & 31)) & 1);
    p.local = bfHalf4(bfStreamOffset(p.address, 1) + input.vertex * 8).xyz;
    p.coord = bfHalf2(streams.Load(bfStreamOffset(p.address, 5) + narrow));
    uint channels = streams.Load(bfStreamOffset(p.address, 9) + narrow);
    p.color = float3(channels & 255, (channels >> 8) & 255, (channels >> 16) & 255);
    // 53122f47 %182..194、%459..461，历史位置也朝当前变换生成的目标插值。
    p.target = bfTransform(bfObject(p.base), float3(0, 1 - p.coord.y, p.coord.x));
    return p;
}

float3x3 bfAxisRotation(float3 axis, float angle) {
    float s, co;
    sincos(angle, s, co);
    float3 v = axis * (1 - co);
    return float3x3(
        co + axis.x * v.x, axis.y * v.x - axis.z * s, axis.x * v.z + axis.y * s,
        axis.y * v.x + axis.z * s, co + axis.y * v.y, axis.z * v.y - axis.x * s,
        axis.x * v.z - axis.y * s, axis.z * v.y + axis.x * s, co + axis.z * v.z);
}

// %183..228 以未归一化的八位分量求扰动。运动矢量采用相同系数和另一种加法顺序。
float bfWaveBytes(float2 color, float time, float phase, bool motion) {
    float x = color.x;
    float y = color.y;
    float4 t = time * float4(8.9841404, -11.1252422, 15.1544, -16.155411);
    float4 u = x * float4(-0.0165669676, 0.072623998, -0.1378709823, -0.178470582);
    float4 v = y * float4(0.00318811764, -0.0186488219, 0.021798823, -0.01298588235);
    float4 waves = sin((motion ? (v + u) + t : (t + u) + v) + phase);
    float3 gain = saturate(x * float3(0.00980392192, 0.0196078438, 0.0313725509));
    float4 weighted = gain.xyzy * float4(0.1, 0.04, 0.02, 0.01) * waves;
    return weighted.y + weighted.x + weighted.z + weighted.w;
}

struct BfDeformed {
    float3 world;
    float4 dynamics;
    float3x3 rotation;
    float blend;
};

BfDeformed bfDeform(BfClothInput p, uint base, float4 wind, bool motion) {
    BfDeformed result;
    float3x4 rows = bfObject(base);
    float3 origin = float3(rows[0].w, rows[1].w, rows[2].w);
    float3 up = float3(rows[0].y, rows[1].y, rows[2].y);
    float3 forward = float3(rows[0].z, rows[1].z, rows[2].z);
    precise float3 direction = float3(wind.x, -0.00001, wind.z) + forward * 0.001;
    precise float speed = length(direction);
    direction = normalize(direction);
    precise float angle = acos(dot(forward, direction));
    precise float seed = frac(sin(dot(origin.xxz, float3(15.5244, 17.9746, -36.8514))) * 159.139542);
    float phase = seed * 6.28;
    float3 world = bfTransform(rows, p.local);
    result.blend = 0;
    result.rotation = float3x3(1,0,0, 0,1,0, 0,0,1);
    result.dynamics = float4(wind.w, speed, seed, 0);
    if (p.color.z / 255.0 > 0.5) {
        float2 rg = p.color.xy / 255.0;
        float perturbation = bfWaveBytes(p.color.xy, wind.w, phase, motion);
        float amplitude = saturate(abs(speed * 9 * perturbation));
        result.dynamics.w = amplitude * amplitude;
        result.blend = min(saturate((speed - 0.4) / 0.2), 0.9);
        world = lerp(world, p.target, result.blend);
        float turn = sign(dot(cross(up, forward), direction)) * angle;
        if (motion) {
            turn += perturbation * speed;
        } else {
            // %349..401。用于位置的波形按归一化通道逐项乘风速。
            float3 gain = saturate(rg.x * float3(2.5, 5, 8));
            precise float4 waves = sin(wind.w * float4(8.9841404, -11.1252422, 15.1544, -16.155411)
                + rg.x * float4(-4.224577, 18.5191193, -35.1571, -45.51)
                + rg.y * float4(0.81297, -4.75545, 5.5587, -3.3114) + phase);
            precise float4 weighted = gain.xyzy * waves * speed * float4(0.1, 0.04, 0.02, 0.01);
            turn += weighted.x + weighted.y + weighted.z + weighted.w;
        }
        result.rotation = bfAxisRotation(normalize(up), turn);
        world = mul(result.rotation, world - origin) + origin;
        if (motion) {
            world.y += p.color.x * 0.000509803882 *
                sin((p.color.y * 0.00250980398 + p.color.x * 0.00588235306) + wind.w * 5 + phase) *
                saturate(speed * 3);
        } else {
            world.y += rg.x * sin(wind.w * 5 + rg.x * 1.5 + rg.y * 0.64 + phase) * saturate(speed * 3) * 0.13;
        }
    } else {
        float3 vertical = float3(0, 1, 0);
        float turn = saturate(1 - p.coord.y) * angle * sign(dot(cross(vertical, forward), direction));
        world = mul(bfAxisRotation(vertical, turn), world - origin) + origin;
    }
    result.world = world * p.enabled;
    return result;
}

float4 bfClothClip(float3 world) {
    precise float3 v = world - eye;
    return float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
}

struct BfClothDepth {
    float2 uv : TEXCOORD0;
    float4 clip : SV_Position;
};

BfClothDepth clothDepth(BfVertex input) {
    BfClothInput p = bfClothInput(input);
    BfClothDepth result;
    result.uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + input.vertex * 4));
    result.clip = bfClothClip(bfDeform(p, p.base, winds[p.wind].current, false).world);
    return result;
}

BfMotionOutput clothMotion(BfVertex input) {
    BfClothInput p = bfClothInput(input);
    BfWind wind = winds[p.wind];
    uint history = bfTransformBase(p.address, true, frameTag);
    float3 current = bfDeform(p, p.base, wind.current, true).world;
    float3 previous = bfDeform(p, history, wind.previous, true).world - previousEye;
    BfMotionOutput result;
    result.current = bfClothClip(current).xyw;
    result.previous = float3(bfProjectRow(previousX, previous), bfProjectRow(previousY, previous),
        bfProjectRow(previousW, previous));
    result.clip = bfClothClip(bfDeform(p, p.base, wind.current, false).world);
    return result;
}

struct BfClothVertex {
    float4 dynamics : TEXCOORD0;
    float3 world : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float3 rowX : TEXCOORD3;
    float3 rowY : TEXCOORD4;
    float3 rowZ : TEXCOORD5;
    float4 clip : SV_Position;
};

BfClothVertex clothVertex(BfVertex input) {
    BfClothInput p = bfClothInput(input);
    BfDeformed deformed = bfDeform(p, p.base, winds[p.wind].current, false);
    float3 n = bfHalf4(bfStreamOffset(p.address, 2) + input.vertex * 8).xyz;
    float4 packed = bfHalf4(bfStreamOffset(p.address, 3) + input.vertex * 8);
    float3 t = -packed.xyz;
    float3 b = packed.w * cross(n, t);
    float3x3 basis = (float3x3)bfObject(p.base);
    t = mul(basis, mul(deformed.rotation, lerp(t, float3(0, 0, 1), deformed.blend)));
    b = mul(basis, mul(deformed.rotation, lerp(b, float3(0, 1, 0), deformed.blend)));
    n = mul(basis, mul(deformed.rotation, lerp(n, float3(-1, 0, 0), deformed.blend)));
    BfClothVertex result;
    result.dynamics = deformed.dynamics;
    result.world = deformed.world;
    result.uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + input.vertex * 4));
    result.rowX = float3(t.x, b.x, n.x);
    result.rowY = float3(t.y, b.y, n.y);
    result.rowZ = float3(t.z, b.z, n.z);
    result.clip = bfClothClip(deformed.world);
    return result;
}
