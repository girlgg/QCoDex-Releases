// 27309814。f1375e71 %114..136、%164..200 与 a68c7a70 %45..100。
float bfVisorGradient(float4 a, float4 b, float4 edge, float endWeight, float y) {
    float start = 1 - b.w;
    float span = (1 - a.w) - start;
    float gradient = edge.w;
    if (abs(span) > 0.0000152587890625) {
        gradient = lerp(edge.w, endWeight, saturate((y - start) / span));
    }
    return gradient;
}

float3 bfVisorColor(float3 a, float3 b, float3 edge, float gradient, float3 axis, float3 view) {
    float grazing = 1 - saturate(dot(axis, view));
    return saturate(lerp(lerp(a, b, gradient), edge, grazing * grazing));
}
