// Provider independently qualifies each full PS/VS and source branch.
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_ga_optical_inputs(s);
    a.native_back_response=1.0;
    a.native_sequential_destination_coverage=params.native_square_destination_coverage!=0u?0.0:1.0;
    a.native_scalar_destination=0.0;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
