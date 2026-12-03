// The model response is shared with the explicit current programme ray hooks.
MaterialSurfaceResponse engine_path_response(Surface s, MaterialAttributes a) {
    return eye_current_path_response(s, a);
}
float3 engine_path_brdf(Surface s, MaterialAttributes a, MaterialSurfaceResponse response,
    float3 n, float3 v, float3 l) {
    return eye_current_response(s, a, l);
}
float3 engine_path_debug(Surface s, MaterialAttributes a, float mode) {
    return engine_debug(s, a, mode);
}
float engine_path_back_probability(MaterialAttributes a) {
    return eye_current_path_back_probability(a);
}
