// Shared original packed QTangent arithmetic, without CPU normalization.
// Constant, omitted-component permutation and tangent sign are preserved.
struct qcm_Qtangent {
    float3 normal;
    float4 tangent;
};
qcm_Qtangent qcm_Qtangent_make(float3 normal, float4 tangent) {
    qcm_Qtangent result = {normal, tangent};
    return result;
}
qcm_Qtangent qcm_decode_qtangent(uint word) {
 precise float3 a = float3(float(word&1023u)*0.0013824179768562317, float((word>>10u)&1023u)*0.0013824179768562317, float((word>>20u)&511u)*0.0027675412129610777)-((float3)(0.7071067690849304));
 precise float d = sqrt(1.0-clamp(dot(a,a),0.0,1.0));precise float4 q = float4(a, d);
 switch (word>>30u) {case 0u:{q=float4(d, a.x, a.y, a.z); break; }case 1u:{q=float4(a.x, d, a.y, a.z); break; }case 2u:{q=float4(a.x, a.y, d, a.z); break; }default:{ break; }}
 precise float x = q.x;precise float y = q.y;precise float z = q.z;precise float w = q.w;
 precise float3 n = float3(2.0*(z*x+w*y), 2.0*(y*z-w*x), 1.0-2.0*x*x-2.0*y*y);
 precise float3 t = float3(1.0-2.0*y*y-2.0*z*z, 2.0*(y*x+w*z), 2.0*(z*x-w*y));
 return qcm_Qtangent_make(n,float4(t, select((word&536870912u)!=0u, -1.0, 1.0)));
}
