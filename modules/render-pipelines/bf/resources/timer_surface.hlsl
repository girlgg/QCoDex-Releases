// 35524dd2 %340..406、%656..773、%867..883。发光仅随点阵亮度变化。
BfGBuffer timerGBuffer(BfLayeredVertex v) {
    float2 uv = v.uv.xy;
    bool active = timer.timer_words.x != 0;
    float3 base = backgroundMap.SampleBias(surfaceSampler, uv - float2(0, active ? 0.5 : 0), mipBias).rgb;
    float2 dx = ddx_coarse(uv), dy = ddy_coarse(uv);
    if (active) {
        float time = asfloat(timer.timer_words.y);
        float flash = step(0.5, frac(time < asfloat(timer.timer_words.w) ? time * 2 : time));
        float value = timerSignal(uv, time, dx, dy);
        base = float3(base.x + flash * 0.5 + value, (base.yz + value) * flash);
    }
    float4 scale = asfloat(timer.surface_words[0]);
    float2 gridUV = (uv * scale.xy + scale.zw) * timer.grid_scale * asfloat(timer.surface_words[4].z);
    float3 grid = gridMap.SampleBias(surfaceSampler, gridUV, 1).rgb;
    float peak = max(grid.x, max(grid.y, grid.z));
    float3 color = grid * base;
    float scalar = asfloat(timer.surface_words[5].w) + peak * 0.4;
    float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    float3 mapped = axis;
    float coefficient = 0.5;
    float mask = 0;
    bfApplySurfaceLayer(asfloat(timer.surface_words[1]), asfloat(timer.surface_words[2]),
        asfloat(timer.surface_words[6].zw), asfloat(timer.surface_words[7]), asfloat(timer.surface_words[8]),
        asfloat(timer.surface_words[9]), asfloat(timer.surface_words[10]), timer.collection_words, surfaceSampler,
        v.world, v.world.y - v.origin.y, v.uv.zw, axis, 1, 1, color, scalar, coefficient, mask, mapped);
    bfHeightFactors(timer.collection_words[0], timer.collection_words[1], timer.surface_words[10].z != 0,
        v.world.y, 0, color, coefficient, scalar);
    BfGBuffer result = bfProjectedOutput(mapped, normalize(eye - v.world), float4(color, scalar), coefficient, 0, 1, 1);
    result.radiance.rgb = grid * 0.8 * peak * characterLight.w * inverseHdrExposure * timer.grid_intensity;
    return result;
}
