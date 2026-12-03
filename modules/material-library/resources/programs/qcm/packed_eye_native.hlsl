// Source-qualified noncompact FF24 eye, using its original resource83 bytes.
PackedEyeAttributes evaluate_material(Surface s){
    return iw24_evaluate_eye(s,true,params.native_eye_tint_words);
}
