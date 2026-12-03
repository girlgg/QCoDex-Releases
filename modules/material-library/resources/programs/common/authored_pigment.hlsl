UnlitAttributes evaluate_material(Surface surface) {
    UnlitAttributes material;
    material.color = params.pigment;
    material.opacity = 1.0;
    return material;
}
