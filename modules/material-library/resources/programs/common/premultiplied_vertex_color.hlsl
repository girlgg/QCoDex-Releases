UnlitAttributes evaluate_material(Surface surface) {
    UnlitAttributes material;
    material.color = surface.color.rgb;
    material.opacity = surface.color.a;
    return material;
}
