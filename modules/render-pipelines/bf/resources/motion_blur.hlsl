// BF 运动模糊。全分辨率输入，速度采用裁剪空间位移。
[[vk::binding(0,0)]] cbuffer MotionParameters {
    int2 frameSize;
    int tileWidth;
    float shutter;
    float2 jitter;
    float2 depthConstants;
    float motionScale;
};
[[vk::binding(1,0)]] Texture2D<float2> velocity;
[[vk::binding(2,0)]] Texture2D<float> depth;
[[vk::binding(3,0)]] Texture2D<uint> stencil;
[[vk::binding(4,0)]] Texture2D<float4> tiles;

float response(float2 v, float threshold) {
    float s = motionScale * length(v);
    float t = saturate(s * s / threshold);
    return t * t * (3 - 2 * t);
}

// 三次全屏模板测试依次覆盖同一目标，最后一次仍读取原速度。
float2 prepareVelocity(float4 pos : SV_Position) : SV_Target {
    int2 p = int2(pos.xy);
    float2 v = velocity[p];
    uint bits = stencil[p];
    if ((bits & 128) != 0) {
        return v * lerp(0.5, 1, response(v, 0.015));
    }
    if ((bits & 40) == 40) {
        return v * lerp(1, 50.0, response(v, 0.003));
    }
    return v * 0.5;
}

float2 depthAndMask(int2 p) {
    p = clamp(p, 0, frameSize - 1);
    return float2(depth[p], (stencil[p] & 8) != 0 ? 1 : 0);
}

float removeJitter(float4 pos : SV_Position, out float result : SV_Target1) : SV_Target0 {
    float2 q = (pos.xy / frameSize) * frameSize - jitter - 0.5;
    int2 p = int2(floor(q));
    float2 f = frac(q);
    float4 w = float4(1-f.x, f.x, 1-f.x, f.x) * float4(1-f.y, 1-f.y, f.y, f.y);
    float2 a = depthAndMask(p);
    float2 b = depthAndMask(p + int2(1,0));
    float2 c = depthAndMask(p + int2(0,1));
    float2 d = depthAndMask(p + 1);
    result = dot(w, float4(a.x,b.x,c.x,d.x));
    return dot(w, float4(a.y,b.y,c.y,d.y));
}

struct Reduction {
    float2 longest;
    float longestSquared;
    float2 sum;
    float2 squares;
    float variance;
    int count;
};

void includeVelocity(inout Reduction r, float2 v, float variance) {
    float square = dot(v,v);
    if (square > r.longestSquared) {
        r.longest = v;
        r.longestSquared = square;
    }
    r.sum += v;
    r.squares += v * v;
    r.variance += variance;
    ++r.count;
}

float totalVariance(Reduction r, float weight) {
    float2 mean = r.sum / r.count;
    float2 var = r.squares / r.count - mean * mean;
    return (var.x + var.y) * weight + r.variance;
}

float4 horizontal(float4 pos : SV_Position) : SV_Target {
    Reduction r = (Reduction)0;
    int start = int(pos.x) * tileWidth;
    for (int x = start; x < min(frameSize.x, start + tileWidth); ++x) {
        float2 v = velocity[int2(x, int(pos.y))] * float2(0.5,-0.5) * shutter;
        includeVelocity(r, v, 0);
    }
    return float4(r.longest, totalVariance(r, 1), 0);
}

float4 vertical(float4 pos : SV_Position) : SV_Target {
    Reduction r = (Reduction)0;
    int start = int(pos.y) * tileWidth;
    for (int y = start; y < min(frameSize.y, start + tileWidth); ++y) {
        float3 v = tiles[int2(int(pos.x), y)].xyz;
        includeVelocity(r, v.xy, v.z);
    }
    return float4(r.longest, totalVariance(r, tileWidth), 0);
}

// a2947ca5 先按归一化坐标选最大速度，最后才转为像素并限幅。
float4 expandTiles(float4 pos : SV_Position) : SV_Target {
    Reduction r = (Reduction)0;
    int2 p = int2(pos.xy);
    int2 start = max(p - 2, 0);
    int2 end = min(p + 3, (frameSize + tileWidth - 1) / tileWidth);
    for (int y = start.y; y < end.y; ++y) {
        for (int x = start.x; x < end.x; ++x) {
            float3 v = tiles[int2(x,y)].xyz;
            float2 d = int2(x,y) - p;
            float2 direction = v.xy * float2(float(frameSize.x) / frameSize.y, 1);
            bool accept = all(d == 0);
            if (!accept && dot(direction,direction) > 0) {
                accept = abs(dot(normalize(direction),d)) > 0.7 * length(d)
                    && all(abs(v.xy) * 0.5 * frameSize > tileWidth * abs(d) - tileWidth);
            }
            if (accept) {
                includeVelocity(r, v.xy, v.z);
            }
        }
    }
    float2 pixels = r.longest * 0.5 * frameSize;
    float radius = length(pixels);
    float limited = min(radius, 2.0 * tileWidth);
    float deviation = sqrt(totalVariance(r, tileWidth * tileWidth)) / tileWidth;
    return float4(pixels * (limited / max(radius, 1e-6)), deviation, limited);
}

float2 speedDepth(float4 pos : SV_Position) : SV_Target {
    int2 p = int2(pos.xy);
    float2 pixels = velocity[p] * float2(0.25,-0.25) * shutter * frameSize;
    return float2(min(length(pixels), 2.0 * tileWidth), depthConstants.x / (depth[p] - depthConstants.y));
}

[[vk::binding(5,0)]] Texture2D<float3> scene;
[[vk::binding(6,0)]] Texture2D<float2> pixelData;
[[vk::binding(7,0)]] SamplerState linearClamp;

struct Vertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

Vertex motionVertex(uint id : SV_VertexID) {
    Vertex v;
    v.uv = float2(id == 1 ? 2 : 0, id == 2 ? 2 : 0);
    v.position = float4(v.uv * float2(2,-2) + float2(-1,1), 1, 1);
    return v;
}

// 48dc29a3 %21..150 仅取十字形五次线性采样，坐标按末块索引缩放。
float4 sampleMotion(float2 uv) {
    float2 scale = max((frameSize - 1) / tileWidth, 1);
    float2 p = uv * scale;
    float2 base = floor(p - 0.5) + 0.5;
    float2 f = p - base;
    float2 a = ((1 - 0.5*f)*f - 0.5)*f;
    float2 b = 1 + f*f*(1.5*f - 2.5);
    float2 c = ((2 - 1.5*f)*f + 0.5)*f;
    float2 d = f*f*(0.5*f - 0.5);
    float2 mid = b+c;
    float2 center = (base + c/mid) / scale;
    float2 lo = (base-1) / scale;
    float2 hi = (base+2) / scale;
    float4 row = tiles.SampleLevel(linearClamp, center, 0)*mid.x
        + tiles.SampleLevel(linearClamp, float2(lo.x,center.y), 0)*a.x
        + tiles.SampleLevel(linearClamp, float2(hi.x,center.y), 0)*d.x;
    float4 column = tiles.SampleLevel(linearClamp, float2(center.x,hi.y), 0)*d.y
        + tiles.SampleLevel(linearClamp, float2(center.x,lo.y), 0)*a.y;
    return row*mid.y + column*mid.x;
}

float sampleWeight(float2 data, float2 origin, float distanceBias) {
    float delta = data.y - origin.y;
    return dot(saturate(float2(0.5 + delta, 0.5 - delta)),
        saturate(float2(origin.x, data.x) - distanceBias));
}

// 两帧均为全分辨率、无额外掩码的排列。无效样本不参与分母，缺少的权重由中心补回。
float3 resolveMotion(Vertex input) : SV_Target {
    float2 pos = input.position.xy;
    int2 p = int2(pos);
    float3 original = scene[p];
    float4 motion = sampleMotion(input.uv);
    if (motion.w <= 1) {
        return original;
    }
    int count = clamp(2 * int(0.5 * motion.w), 2, 20);
    int pairs = count / 2;
    float offset = (((p.x+1)&1)*0.5 - 0.25) * ((p.y&1)*2 - 1);
    float inv = 1.0 / (count+1);
    float2 first = pos + ((inv*offset+inv)*2-1)*motion.xy;
    float2 stepSize = 2*motion.xy*inv;
    bool complexMotion = motion.z >= 0.25 * 0.0025;
    float2 origin = 0;
    if (complexMotion) {
        float2 v = velocity[p] * float2(0.25,-0.25) * shutter * frameSize;
        origin = float2(min(length(v), 2.0*tileWidth), depthConstants.x / (depth[p]-depthConstants.y));
    }
    float4 sum = 0;
    float valid = 0;
    for (int i = 0; i < pairs; ++i) {
        float2 left = first + (pairs-1-i)*stepSize;
        float2 right = first + (pairs+i)*stepSize;
        bool useLeft = all(left >= 0) && all(left < frameSize);
        bool useRight = all(right >= 0) && all(right < frameSize);
        int2 l = clamp(int2(left), 0, frameSize-1);
        int2 r = clamp(int2(right), 0, frameSize-1);
        float wl = 1, wr = 1;
        if (complexMotion) {
            float2 a = useLeft ? pixelData[l] : 0;
            float2 b = useRight ? pixelData[r] : 0;
            float bias = max((i + 0.5) * (2 * motion.w * inv) - 1, 0);
            float wa = sampleWeight(a, origin, bias);
            float wb = sampleWeight(b, origin, bias);
            bool deeper = a.y > b.y;
            bool faster = b.x > a.x;
            wl = deeper && faster ? wb : wa;
            wr = deeper || faster ? wb : wl;
        }
        sum += float4(scene[l],1) * (useLeft ? wl : 0);
        sum += float4(scene[r],1) * (useRight ? wr : 0);
        valid += float(useLeft) + float(useRight);
    }
    sum *= 1.0 / max(valid, 1e-5);
    return sum.rgb + (1-sum.a)*original;
}
