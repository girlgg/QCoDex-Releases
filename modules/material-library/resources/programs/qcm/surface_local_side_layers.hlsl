// Shared file-local layer evaluation; each programme declares its consumers.
SurfaceLitAttributes evaluate_material(Surface s) { return qcm_local_layers_evaluate(s); }
