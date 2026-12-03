/** @brief 自身三层 NULL 材质上下文参考，复用同一已证基础响应。 */
SurfaceLitAttributes evaluate_material(Surface s) {
    return qcm_weapon_reference_surface(s);
}
