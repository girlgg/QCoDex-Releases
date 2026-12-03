// requires: iw24_distorted_primary

/** @brief 保留 PS1c1ce 原始 mode1 颜色乘法；反射率和发光不由此分支改写。 */
float3 iw24_layer_colour_mode1(float3 base,float3 layer,float weight){
    precise float3 delta=layer-1.0;
    delta=weight*delta;
    delta=delta+1.0;
    return delta*base;
}
