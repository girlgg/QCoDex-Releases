float vehicleRamp(float x, float width) {
    return smoothstep(0, 1, (x - 1 + width) / width);
}

float vehicleOverlay(float a, float b) {
    return a < 0.5 ? 2 * a * b : 1 - 2 * (1 - a) * (1 - b);
}
