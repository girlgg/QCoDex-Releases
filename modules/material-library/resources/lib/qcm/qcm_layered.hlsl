// native layered colour functions, from the original f323/first236 previews.
// Keep the signed-bit square-root approximation and ordered intermediates;
// ordinary sqrt is not its replacement.
float3 qcm_native_approx_sqrt(float3 s) {
    int3 bits=asint(s);
    float3 y=asfloat(int3(1597463174,1597463174,1597463174)-(bits>>uint3(1u,1u,1u)));
    precise float3 p=y*s,h=y*0.5,a=h*p,b=float3(1.5,1.5,1.5)-a;return b*p;
}
float3 qcm_layer_tint(float3 sampled,float3 tint,float3 reference,float3 scale,uint mode) {
    if(mode==1u){precise float3 difference=qcm_native_approx_sqrt(sampled)-reference;precise float3 scaled=difference*scale;float3 remapped=saturate(scaled+tint);return remapped*remapped;}
    if(mode==2u){float3 q=sqrt(tint),x=sqrt(sampled);precise float3 first=1.0-2.0*q;precise float3 second=first*x+2.0*q;precise float3 y=second*x;return y*y;}
    precise float3 first=sampled*tint;return first*tint;
}
/** @brief 原层非线性染色先按遮罩调整根空间系数，再执行二次式与输出平方。 */
float3 qcm_layer_masked_nonlinear_tint(float3 sampled, float3 tint, float mask) {
    precise float3 q = 0.5 + mask * (sqrt(tint) - 0.5);
    precise float3 x = sqrt(sampled);
    precise float3 y = ((1.0 - 2.0 * q) * x + 2.0 * q) * x;
    return y * y;
}
/** @brief 只执行原层颜色合成数值尾部；调用方独立拥有 cutoff 和有效来源条件。 */
float3 qcm_layer_blend_unthresholded(float3 previous,float3 current,float weight,uint mode) {
    if(mode==0u){precise float3 difference=current-previous;precise float3 scaled=weight*difference;return previous+scaled;}
    if(mode==1u){precise float3 difference=current-1.0;precise float3 scaled=weight*difference;return previous*(1.0+scaled);}
    if(mode==2u){precise float3 difference=sqrt(current)-0.5;precise float3 scaled=weight*difference;precise float3 q=0.5+scaled;precise float3 first=1.0-2.0*q;precise float3 second=first*previous+2.0*q;return second*previous;}
    return previous;
}

/** @brief 保留既有入口的原 1/255 cutoff；未改变其颜色分支或运算尾部。 */
float3 qcm_layer_blend(float3 previous,float3 current,float weight,uint mode) {
    if(weight<(1.0/255.0))return previous;
    return qcm_layer_blend_unthresholded(previous,current,weight,mode);
}
