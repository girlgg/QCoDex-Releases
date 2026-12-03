// Complete value records and forward-used function declarations.

float3 qcm_ps87_b001_reference_burley(float3 diffuse, float3 mfp, float thickness);
float3 qcm_ps87_b001_reference_mfp_remap(float3 diffuse, float3 mfp, uint4 prefix);
SurfaceLitAttributes qcm_ps87_b001_reference_attributes(Surface s, qcm_ps87_reference_carrier c, uint4 prefix);
float3 qcm_ps87_b001_reference_shade(Surface s, SurfaceLitAttributes a, uint4 prefix);
// Native PS87/b001 program and supported branch contract.
// requires: qcm_ps87_reference
// Shared local-layer operations read the current packet. The clear22
// Burley output and paired depth preparation remain this program interface.
float3 qcm_ps87_b001_reference_burley(float3 diffuse, float3 mfp, float thickness) {
    // Own3236..3279: preserve two multiplies d2/d4 and exponent operands.
    precise float3 d = diffuse+((float3)(asfloat(0xbea8f5c3u)));
    precise float3 d2 = d*d;
    precise float3 d4 = d2*d2;
    precise float3 numerator = d4*100.0+((float3)(3.5));
    precise float3 denominator = max(mfp,((float3)(asfloat(0x38800000u))));
    precise float3 ratio = numerator/denominator;
    precise float3 short_argument = ratio*(thickness*asfloat(0xbfb8aa3bu));
    precise float3 short_term = exp2(short_argument)*0.25;
    precise float3 long_argument = ratio*(thickness*asfloat(0xbef6384fu));
    precise float3 long_term = exp2(long_argument)*0.75;
    return long_term+short_term;
}

float3 qcm_ps87_b001_reference_mfp_remap(float3 diffuse, float3 mfp, uint4 prefix) {
    if (!qcm_map_layer_bit(prefix.x,17u)) {return mfp;}
    // Native3213=max(G,B),3214=max(R,3213),3215>0. Do not substitute
    // a floating reciprocal or max-epsilon; the exact bit-hack is source.
    precise float max_cd = max(diffuse.r,max(diffuse.g,diffuse.b));
    precise float inverse = 0.0;
    if (max_cd>0.0) {
        int raw_cd = asint(max_cd);
        inverse=asfloat(2129859010-raw_cd);
    }
    precise float3 multiplied = diffuse*mfp;
    return multiplied*inverse;
}

SurfaceLitAttributes qcm_ps87_b001_reference_attributes(Surface s, qcm_ps87_reference_carrier c, uint4 prefix) {
    // Clear22 consumes MFP/thickness; ready RGB is absent from this output.
    precise float metal = saturate(c.surface.s+asfloat(0xbdcccccdu))*asfloat(0x3f8e38e4u);
    precise float3 diffuse = saturate(saturate(1.0-metal)*c.surface.rgb);
    precise float3 f0 = saturate(metal*c.surface.rgb+((float3)(min(c.surface.s,asfloat(0x3dcccccdu)))));
    // Own3213..3227: two actualsources enable this ordered three-lane
    // Cd/MFP remap. Native sub nsw is bounded by saturate(Cd) in [0,1].
    precise float3 mfp = qcm_ps87_b001_reference_mfp_remap(diffuse,c.mfp,prefix);
    precise float3 burley = qcm_ps87_b001_reference_burley(diffuse,mfp,c.thickness);
    precise float z = 1.0-0.6000000238418579*dot(c.surface.xy,c.surface.xy);
    precise float3 normal = qcm_map_layer_world_normal(s,c.surface.xy,z,1u,prefix);
    if (!qcm_ps87_reference_finite3(burley)) {return qcm_ps87_reference_invalid(s);}
    // Own direct14029/14302 and area15480 consume literal BurleyRGB with
    // no extra Cd/F0 factor. Engine analytic direct_back is a declared light
    // approximation; native env/area/LUT coefficients remain unknown.
    // NoScreen does not remove this living carrier. Never use MFP-w1 here.
    return SurfaceLitAttributes_make(c.surface.rgb,c.surface.s,c.surface.g,normal,true,c.surface.o,c.surface.e,
        1.0,((float3)(0.0)),1.0,((float3)(0.0)),((float3)(0.0)),
        burley,((float4)(0.0)),float4(f0, 1.0),c.side);
}

// Own clear22 IBL fix. Native %13837..13915 multiplies Burley RGB by
// LUT energy and an independent incoming-back RGB. It is not dead under
// NoScreen. The exact neutral opaque/Side-amount0 cut gives T*E*incoming.
// E_native=1-max(LUT.z*RGBF0+LUT.w), H55/S69 sampleLevel0. This private
// preview declares E_reference=1-max(actual RGBF0), not native LUT equality.
// SH(-normal)*frame.environment.y explicitly replaces native backward
// spatial/volume/cloud illumination and CB30 exposure. No extra Cd or AO
// factor is manufactured; native source visibility remains unparsed.
float3 qcm_ps87_b001_reference_shade(Surface s, SurfaceLitAttributes a, uint4 prefix) {
    // One shared analytic direct/area/front-environment evaluation only.
    // It does not read direct_back_transmission in its environment branch.
    precise float3 shaded = engine_shade(s,a,false);
    if (qcm_map_layer_bit(prefix.y,22u)||frame.environment.y<=0.0) {return shaded;}
    // This is the exact opaque clear22 single-layer carrier, not a scene
    // composite. Reject misuse rather than divide by Cd/F0/AO endpoints.
    if (a.opacity!=1.0||a.coverage!=1.0||a.side.amount!=0.0
        ||any(a.transmittance!=((float3)(0.0)))
        ||any(a.scatter_transmittance!=((float3)(0.0)))
        ||any(a.thin_back_transmission!=((float3)(0.0)))
        ||a.mfp_back_lobe.w!=0.0||a.f0_override.w!=1.0) {
        return float3(1.0, 0.0, 1.0);
    }
    precise float3 f0 = surface_lit_f0(a);
    precise float energy = 1.0-max(f0.r,max(f0.g,f0.b));
    precise float3 n = normalize(a.normal);
    precise float3 incoming_back = sh_irradiance(-n);
    precise float3 transmitted = a.direct_back_transmission*energy;
    precise float3 back_environment = transmitted*incoming_back;
    // Owncount1 finalweight=1 and sideAmount=0. Retain true T72.B
    // occlusion in front attributes; backward incoming illumination and
    // native LUT/visibility are explicitly replaced by this preview policy.
    // Coverage/transmission are not reused as environment composition.
    // This adds only the missing backward environment term, in HDR before
    // selection highlight/tone mapping. Existing direct/area are not added
    // again, and shared scatter/thin channels remain zero.
    return shaded+back_environment*frame.environment.y;
}