/** @brief 原 PS0855 固定选择自身标量背景系数；选择器不是可编辑材质参数。 */
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_native_thin_inputs(s);
    a.native_scalar_destination=1.0;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
