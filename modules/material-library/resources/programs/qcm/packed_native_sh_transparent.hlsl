/** @brief 使用已分别核验的本地薄层输入；原有 RGB 背景输出不变。 */
PackedLitAttributes evaluate_material(Surface s){
    return iw24_evaluate_native_thin_inputs(s);
}
