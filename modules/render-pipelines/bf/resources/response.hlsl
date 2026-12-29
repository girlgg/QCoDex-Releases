// 89f8d05b %95..110、%153..204 与 48066959 %716..782 共享的项。
float bfFifthPower(float value) {
    float square = value * value;
    return square * square * value;
}

float bfVisibilityRoot(float cosine, float alpha2) {
    return sqrt((cosine - alpha2 * cosine) * cosine + alpha2);
}

float bfDiffuseResponse(float lh, float nh, float nl, float viewComplement, float alpha2) {
    float k = saturate(log2(2 / alpha2 - 1) * 0.0555555559694767);
    float a = lh + bfFifthPower(1 - lh);
    float b = (1 - bfFifthPower(1 - nl)) * (1 - bfFifthPower(viewComplement));
    float weight = saturate(2.2 * k - 0.5);
    float peak = ((24.5 - 59 * k) + 34.5 * (k * k)) * lh;
    float slope = max(73.2 * k - 21.2, 8.9);
    return max(lerp(a, b, weight) + peak * exp2(-slope * sqrt(nh)), 0);
}
