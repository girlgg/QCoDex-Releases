// globals 8088，3253d742。常量按原始寄存器读取，保留第 3 行的实际方向。
[[vk::binding(0,0)]] cbuffer MeshWindParameters : register(b0) {
    float4 clockAndSpeed;
    float4 gust;
    float4 variation;
    float4 direction;
};
struct WindInput {
    float3 priorPosition;
    uint source;
    float4 position;
    float4 first;
    float4 second;
};
struct WindHistory {
    float4 current;
    float4 previous;
    float4 secondCurrent;
    float4 secondPrevious;
};
[[vk::binding(1,0)]] StructuredBuffer<WindInput> inputs : register(t0);
[[vk::binding(2,0)]] RWStructuredBuffer<WindHistory> history : register(u0);

float windWave(float phase) {
    float f = phase - floor(phase + 0.5);
    float v = 7.5894665718 * f * (0.5 - abs(f));
    return v * (abs(v) + 1.633843422);
}

float3 windForce(float3 position) {
    float t = clockAndSpeed.x - dot(position, direction.xyz) * 0.035;
    float f = gust.z;
    float4 weights = float4(1, f, f*f, f*f*f);
    float4 wave = float4(windWave(t * 0.2364637852), windWave(t * 0.7298634648),
        windWave(t * 1.536638618), windWave(t * 5.024131298));
    float speed = clockAndSpeed.w + gust.w * dot(wave, weights) / dot(weights, float4(1,1,1,1));
    float yaw = variation.x * windWave(t * 0.1591549367 * variation.y);
    float3 flow = normalize(direction.xyz + float3(-direction.z, 0, direction.x) * yaw) * speed;
    return 0.49 * length(flow) * flow;
}

// %125..230 和 %231..326。积分相位 W 只随重力校正后的位移长度增长。
float4 advanceWind(float4 current, float3 previous, float3 delta, float4 p, float3 force, float exponent) {
    float dt = clockAndSpeed.y;
    float3 velocity = (current.xyz - previous) * clockAndSpeed.z;
    float along = saturate(dot(normalize(force), current.xyz));
    float attenuation = exp2(log2(along) * exponent);
    float3 shifted = current.xyz + delta;
    float3 acceleration = ((force - attenuation * force) * p.w - shifted * p.x - p.y * velocity) * p.z;
    acceleration.y -= (1 - saturate(-shifted.y)) * 9.82;
    float3 value = clamp(current.xyz + (velocity + acceleration * dt) * dt, -1, 1);
    float3 corrected = value;
    corrected.y -= (1 - saturate(-current.y)) * clamp(-9.82 / (p.x * p.z), -1, 1);
    return float4(value, current.w + dt * length(corrected));
}

[numthreads(64,1,1)]
void meshWind(uint3 tid : SV_DispatchThreadID) {
    uint count, stride;
    inputs.GetDimensions(count, stride);
    if (tid.x >= count || clockAndSpeed.y == 0) {
        return;
    }
    WindInput p = inputs[tid.x];
    uint slot = tid.x + 1;
    WindHistory old = history[slot];
    float3 force = windForce(p.position.xyz);
    float3 delta = p.position.xyz - p.priorPosition;
    WindHistory next;
    next.current = advanceWind(old.current, old.previous.xyz, delta, p.first, force, p.position.w);
    next.previous = old.current;
    next.secondCurrent = advanceWind(old.secondCurrent, old.secondPrevious.xyz, delta, p.second, force, p.position.w);
    next.secondPrevious = old.secondCurrent;
    history[slot] = next;
}

// 仅在显式捕获时按原布局回写积分入口的 t0 与 b0。
[[vk::binding(3,0)]] RWStructuredBuffer<WindInput> capturedInput;
[[vk::binding(4,0)]] RWStructuredBuffer<float4> capturedParameters;

[numthreads(64,1,1)]
void captureWindInput(uint3 tid : SV_DispatchThreadID) {
    uint count, stride;
    inputs.GetDimensions(count, stride);
    if (tid.x < count) {
        capturedInput[tid.x] = inputs[tid.x];
    }
}

[numthreads(1,1,1)]
void captureWindParameters() {
    capturedParameters[0] = clockAndSpeed;
    capturedParameters[1] = gust;
    capturedParameters[2] = variation;
    capturedParameters[3] = direction;
}
