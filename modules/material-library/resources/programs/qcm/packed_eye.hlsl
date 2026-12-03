// Original compact/noncompact static-eye projection.
PackedEyeAttributes evaluate_material(Surface s){
    return iw24_evaluate_eye(s,false,uint4(0,0,0,0));
}
