/** @brief 各自已核 PS105c / PS55e8 普通域固定 MRT1 RGB1 的局部响应；原 state 仍是 ONE/INV_SRC1_COLOR。 */
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_ga_optical_inputs(s);
    a.native_back_response=1.0;
    a.native_full_destination_loss=1.0;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
