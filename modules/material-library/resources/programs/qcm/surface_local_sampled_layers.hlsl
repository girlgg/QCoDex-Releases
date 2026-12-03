// The exact native programme qualifies the two-layer material and its complete
// enabled inputs. The shared recurrence folds sampled thickness for both layers.
SurfaceLitAttributes evaluate_material(Surface s) {
    return qcm_local_layers_evaluate(s, true);
}
