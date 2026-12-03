// Shared local eye fields under explicit studio illumination.
// Native scatter/SG services are not consumed by this programme.
SurfaceEyeAttributes evaluate_material(Surface s) { return qcm_eye_evaluate(s); }
