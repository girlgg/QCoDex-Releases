UnlitAttributes evaluate_material(Surface surface) {
    const vehicle_coat_response coat = vehicle_evaluate_coats(surface);
    UnlitAttributes result;
    result.color = frame.light_count.y != 0u ? coat.color : 0.0.xxx;
    result.opacity = 1.0;
    return result;
}
