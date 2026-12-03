// native GA local-XY decode. Evidence covers normalize(n).xy; carrying this Z
// through the tangent frame remains the original preview approximation.
// Strength is the decoded raw-byte / 255 value; zero is the flat normal.
float3 qcm_normal_ga(float4 sampled, float strength) {
    float u = strength * (2.0 * sampled.g - 1.0);
    float v = strength * (2.0 * sampled.a - 1.0);
    return normalize(float3((u + v) * 0.5, (u - v) * 0.5, 1.0 - max(abs(u), abs(v))));
}
