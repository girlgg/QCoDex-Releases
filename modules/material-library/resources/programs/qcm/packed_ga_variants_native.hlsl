PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_ga_primary(s);
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
