// Complete value records and forward-used function declarations.
struct qcm_F586ProbeTile {
    uint issues; uint computed; uint tile8011; uint depth_block8015;
};
struct qcm_F586ProbeRange {
    uint issues; uint computed; uint tile8011; uint first8071; uint last8073;
    uint lower8069; uint upper8070; uint stride71z; bool empty;
};
struct qcm_F586ProbeMaskRequest {
    uint issues; uint computed; uint block; uint t4_word_index;
    uint t6_word_index; bool excluded_required;
};
struct qcm_F586ProbeMask {
    uint issues; uint computed; uint block; uint remaining8126;
};
struct qcm_F586ProbeDescriptorRequest {
    uint issues; uint computed; bool present; uint index8131;
    uint transform_byte8146; qcm_F586ProbeMask rest;
};
struct qcm_F586ProbeCursor {
    uint issues; uint computed; uint block; bool finished;
};
struct qcm_F586ProbeSeed {
    uint issues; uint computed; bool direct7362; bool probes7969;
    uint flags3891; uint class501; float blend7350; float factor7965;
    float3 prefix7966; float mapped6736;
    qcm_SkinLightEnergy energy; float multiscatter7297;
};
struct qcm_F586ProbeEnergy {
    uint issues; uint computed; qcm_SkinLightEnergy energy;
    float multiscatter7297; float maximum7299;
};
struct qcm_F586ProbeEnergyPlan {
    uint issues; uint computed; float2 t31_uv; float2 t32_uv; bool h_required;
};
struct qcm_F586ProbeClassPlan {
    uint issues; uint computed; bool class_active; float2 projected_uv; float2 fragment_uv;
    float strength9476; float normal_alignment9481; float facing9490;
};
struct qcm_F586ProbeDepth {
    uint issues; uint computed; uint samples; float first_raw; float first_abs9553; float second_abs9566;
};
struct qcm_F586ProbeClassColourPlan {
    uint issues; uint computed; bool required; bool classifier_required; float lod9591;
};
struct qcm_F586ProbeClassSample {
    uint issues; uint computed; bool colour_ready; bool classifier_required;
    float3 rgb9652; float weight9655;
};
qcm_F586ProbeTile qcm_f586probe_tile(qcm_F586PVec2 screen123, qcm_F586PScalar depth112, qcm_F586PWord4 scene72xy, qcm_F586PVec2 scene69zw, qcm_F586PVec3 scene56xzw, qcm_F586PScalar scene44z, qcm_F586PWord scene44y, qcm_F586PWord4 scene70zw);
qcm_F586ProbeRange qcm_f586probe_range(qcm_F586ProbeTile tile, qcm_F586PWord scene71z, qcm_F586PWord t5_word8068);
qcm_F586ProbeMaskRequest qcm_f586probe_mask_request(qcm_F586ProbeRange range, uint block, qcm_F586PWord flags3891);
qcm_F586ProbeMask qcm_f586probe_mask(qcm_F586ProbeRange range, qcm_F586ProbeMaskRequest request, qcm_F586PWord t4_word8091, qcm_F586PWord t6_word8097);
qcm_F586ProbeDescriptorRequest qcm_f586probe_descriptor(qcm_F586ProbeMask mask);
qcm_F586ProbeCursor qcm_f586probe_cursor_begin(qcm_F586ProbeRange range);
qcm_F586ProbeCursor qcm_f586probe_cursor_next(qcm_F586ProbeRange range, qcm_F586ProbeCursor cursor, qcm_F586ProbeMask exhausted);
qcm_F586ProbeEnergyPlan qcm_f586probe_energy_plan(qcm_SkinLightMaterial material, qcm_F586PostSH sh, qcm_SkinLightView view);
qcm_F586ProbeEnergy qcm_f586probe_energy(qcm_SkinLightMaterial material, qcm_F586ProbeEnergyPlan plan, qcm_F586PVec4 t31_sample, qcm_F586PVec3 t32_rgb);
qcm_F586ProbeEnergy qcm_f586probe_sample_energy(qcm_SkinLightMaterial material, qcm_F586ProbeEnergyPlan plan, Texture2D<float4> t31, Texture2D<float4> t32, SamplerState s3, qcm_F586PGate t31_gate, qcm_F586PGate t32_gate);
qcm_F586ProbeSeed qcm_f586probe_seed(qcm_SkinLightMaterial material, qcm_F586PostSH sh, qcm_F586PostAttenuation attenuation, qcm_F586ProbeEnergy energy, qcm_F586PVec4 scene384, qcm_F586PVec2 scene383zw, qcm_F586PWord scene501);
qcm_F586ProbeClassPlan qcm_f586probe_class_plan(qcm_F586ProbeSeed seed, qcm_F586ProbeFold fold, qcm_F586PWord class501, qcm_F586PVec3 normal5678, qcm_F586PVec3 reflected6664, qcm_F586PScalar scene513z, qcm_F586PScalar scene502x, qcm_F586PVec3 scene136, qcm_F586PVec4 scene174, qcm_F586PVec4 scene175, qcm_F586PVec4 scene177, qcm_F586PVec3 scene198, qcm_F586PVec4 camera4, qcm_F586PVec2 camera8zw, qcm_F586PVec2 screen123);
qcm_F586ProbeDepth qcm_f586probe_depth_first(qcm_F586ProbeClassPlan plan, qcm_F586PScalar actual_r, qcm_F586PScalar scene35y);
qcm_F586ProbeDepth qcm_f586probe_depth_second(qcm_F586ProbeDepth first, qcm_F586PScalar actual_r, qcm_F586PScalar scene35y);
qcm_F586ProbeClassColourPlan qcm_f586probe_class_colour_plan(qcm_F586ProbeClassPlan plan, qcm_F586ProbeDepth depth, qcm_F586PScalar rough6417, qcm_F586PScalar depth112, qcm_F586PScalar scene133z);
qcm_F586ProbeClassSample qcm_f586probe_class_colour(qcm_F586ProbeClassColourPlan colour_plan, qcm_F586PVec3 actual_rgb, qcm_F586PVec2 scene30xz, qcm_F586PWord scene24x);
qcm_F586ProbeClassSample qcm_f586probe_class_finish(qcm_F586ProbeSeed seed, qcm_F586ProbeClassPlan plan, qcm_F586ProbeClassSample colour, qcm_F586PScalar actual_classifier_r, qcm_F586PScalar scene348x);
qcm_F586PostReflection qcm_f586probe_tail(qcm_F586ProbeSeed seed, qcm_F586PWord class501, qcm_F586ProbeClassSample class_sample, qcm_F586ProbeRGB probe_ssr9456, qcm_F586ProbeCursor cursor);
qcm_F586ProbeClassSample qcm_f586probe_sample_class(qcm_F586ProbeSeed seed, qcm_F586ProbeClassPlan plan, Texture2D<float4> t122, SamplerState s1, qcm_F586PGate t122_gate, Texture2D<float4> t1, SamplerState s5, qcm_F586PGate t1_gate, Texture2D<float4> t81, SamplerState s3, qcm_F586PGate t81_gate, qcm_F586PScalar scene35y, qcm_F586PScalar rough6417, qcm_F586PScalar depth112, qcm_F586PScalar scene133z, qcm_F586PVec2 scene30xz, qcm_F586PWord scene24x, qcm_F586PScalar scene348x);
// requires: qcm_skin_f586_probe, qcm_skin_f586_postloop
// Registered callable own-f586 source/spec continuation. Stage/resources/UI remain caller-owned.
// Same PS f586a61011d8aaf14f882caaf8cf9cec6dbd96d5080f800984cc209e3a4e70cc.
// Origin1: explicitly authored primitive scene/buffer/texture semantics.
// Original fast/native equivalence and native scene producers remain unverified.
// Returned computed packets are internal producers, never editable final inputs.






// F9311..9354. Raw CB words stay U32; only original uitofp is performed.
// width/height/count==0 is an excluded bounded reference layout, never defaulted.
qcm_F586ProbeTile qcm_f586probe_tile(qcm_F586PVec2 screen123, qcm_F586PScalar depth112, qcm_F586PWord4 scene72xy, qcm_F586PVec2 scene69zw, qcm_F586PVec3 scene56xzw, qcm_F586PScalar scene44z, qcm_F586PWord scene44y, qcm_F586PWord4 scene70zw) {
    qcm_F586ProbeTile r = (qcm_F586ProbeTile)0;
    r.issues=qcm_f586p_gate(screen123.gate)|qcm_f586p_gate(depth112.gate)|
        qcm_f586p_gate(scene72xy.gate)|qcm_f586p_gate(scene69zw.gate)|
        qcm_f586p_gate(scene56xzw.gate)|qcm_f586p_gate(scene44z.gate)|
        qcm_f586p_gate(scene44y.gate)|qcm_f586p_gate(scene70zw.gate);
    if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite2(screen123.value)||!qcm_f586p_finite(depth112.value)||
        !qcm_f586p_finite2(scene69zw.value)||!qcm_f586p_finite3(scene56xzw.value)||
        !qcm_f586p_finite(scene44z.value)) {r.issues=qcm_f586p_nonfinite;return r;}
    uint v7973 = scene72xy.value.x;uint v7974 = scene72xy.value.y;
    uint v8001 = scene44y.value;
    if (v7973==0u||v7974==0u||v8001==0u) {r.issues=qcm_f586p_domain;return r;}
    uint v7975 = v7973-1u;uint v7976 = v7974-1u;
    precise float v7980 = scene69zw.value.x*screen123.value.x;
    precise float v7981 = scene69zw.value.y*screen123.value.y;
    if (!qcm_f586p_finite(v7980)||!qcm_f586p_finite(v7981)) {r.issues=qcm_f586p_nonfinite;return r;}
    // Largest finite F32 below 2^32 is convertible; 2^32 itself is not.
    if (v7980<0.0||v7980>=4294967296.0||v7981<0.0||v7981>=4294967296.0) {
        r.issues=qcm_f586p_domain;return r;
    }
    uint v7982 = uint(v7980);uint v7983 = uint(v7981);
    uint v7984 = min(v7982,v7975);uint v7985 = min(v7983,v7976);
    precise float v7990 = depth112.value+-4.0;precise float v7991 = max(v7990,0.0);
    precise float v7992 = v7991+scene56xzw.value.x;precise float v7993 = v7992*scene56xzw.value.y;
    if (!qcm_f586p_finite(v7990)||!qcm_f586p_finite(v7992)||!qcm_f586p_finite(v7993)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    // Log-zero/nonpositive selector depth is not silently assigned a slice.
    if (v7993<=0.0) {r.issues=qcm_f586p_domain;return r;}
    precise float v7994 = log2(v7993);precise float v7995 = v7994*scene56xzw.value.z;
    precise float v7998 = v7995*scene44z.value;
    if (!qcm_f586p_finite(v7994)||!qcm_f586p_finite(v7995)||!qcm_f586p_finite(v7998)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    precise float v7999 = clamp(v7998,0.0,1.0);uint v8002 = v8001-1u;
    precise float v8003 = float(v8001);precise float v8004 = v8003*v7999;
    if (!qcm_f586p_finite(v8004)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (v8004<0.0||v8004>=4294967296.0) {r.issues=qcm_f586p_domain;return r;}
    uint v8005 = uint(v8004);uint v8006 = min(v8005,v8002);
    // Original UMad and shifts have wrapping U32 semantics, not nsw.
    uint v8010 = v7985*scene70zw.value.x+v7984;
    r.tile8011=v8006*scene70zw.value.y+v8010;
    precise float v8012 = max(depth112.value,0.0);
    if (v8012>=4294967296.0) {r.issues=qcm_f586p_domain;return r;}
    uint v8013 = uint(v8012);uint v8014 = v8013>>5u;
    r.depth_block8015=min(v8014,8191u);r.computed=1u;return r;
}
// F9405..9418. t5 word must be the real/authored raw word at depth_block8015.
// Address/owner/revision equality is caller-owned, not inferred from its value.
qcm_F586ProbeRange qcm_f586probe_range(qcm_F586ProbeTile tile, qcm_F586PWord scene71z, qcm_F586PWord t5_word8068) {
    qcm_F586ProbeRange r = (qcm_F586ProbeRange)0;r.issues=tile.issues|qcm_f586p_gate(scene71z.gate)|
        qcm_f586p_gate(t5_word8068.gate);
    if (tile.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    int v8063 = asint(scene71z.value);
    if (v8063==(-2147483647-1)) {r.issues=qcm_f586p_domain;return r;}
    int v8064 = v8063-1;uint v8065 = uint(max(v8064,0));
    uint v8068 = t5_word8068.value;
    r.lower8069=v8068>>16u;r.upper8070=v8068&65535u;
    r.first8071=v8068>>21u;uint v8072 = r.upper8070>>5u;
    r.last8073=min(v8072,v8065);r.empty=r.first8071>r.last8073;
    r.tile8011=tile.tile8011;r.stride71z=scene71z.value;
    r.computed=1u;return r;
}
// F9433..9448. Iterate all blocks first..last, including zero masks; no cutoff.
qcm_F586ProbeMaskRequest qcm_f586probe_mask_request(qcm_F586ProbeRange range, uint block, qcm_F586PWord flags3891) {
    qcm_F586ProbeMaskRequest r = (qcm_F586ProbeMaskRequest)0;r.issues=range.issues|qcm_f586p_gate(flags3891.gate);
    if (range.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if (range.empty||block<range.first8071||block>range.last8073) {r.issues=qcm_f586p_domain;return r;}
    r.block=block;r.t4_word_index=range.tile8011*range.stride71z+block;
    r.t6_word_index=block;r.excluded_required=(flags3891.value&256u)!=0u;
    r.computed=1u;return r;
}
qcm_F586ProbeMask qcm_f586probe_mask(qcm_F586ProbeRange range, qcm_F586ProbeMaskRequest request, qcm_F586PWord t4_word8091, qcm_F586PWord t6_word8097) {
    qcm_F586ProbeMask r = (qcm_F586ProbeMask)0;r.issues=range.issues|request.issues|qcm_f586p_gate(t4_word8091.gate);
    if (range.computed!=1u||request.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    uint v8101 = t4_word8091.value;
    if (request.excluded_required) {
        r.issues=qcm_f586p_gate(t6_word8097.gate);if (r.issues!=0u) {return r;}
        uint v8098 = ~t6_word8097.value;v8101=v8101&v8098;
    }
    uint v8102 = request.block<<5u;
    // block<=2047, endpoints<=65535 prove these three original nsw ops finite.
    int v8103 = int(range.lower8069)-int(v8102);
    int v8104 = max(v8103,0);int v8105 = min(v8104,31);
    int v8106 = 1-int(range.lower8069);
    int v8107 = v8106+int(range.upper8070);
    int v8108 = max(v8107,0);int v8109 = min(v8108,32);
    uint v8110 = uint(v8109)&31u;uint v8111 = 0xffffffffu<<v8110;
    uint v8112 = ~v8111;uint v8113 = uint(v8105)&31u;
    uint v8114 = v8112<<v8113;uint v8116 = select(v8109==32, 0xffffffffu, v8114);
    r.block=request.block;r.remaining8126=v8116&v8101;r.computed=1u;return r;
}
// F9485..9489. Never input an already selected descriptor as an authored success.
qcm_F586ProbeDescriptorRequest qcm_f586probe_descriptor(qcm_F586ProbeMask mask) {
    qcm_F586ProbeDescriptorRequest r = (qcm_F586ProbeDescriptorRequest)0;r.issues=mask.issues;
    if (mask.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    r.rest=mask;
    if (mask.remaining8126!=0u) {
        uint v8130 = uint(firstbitlow(mask.remaining8126));
        r.index8131=v8130+(mask.block<<5u);uint v8132 = v8130&31u;
        uint v8133 = 1u<<v8132;r.rest.remaining8126=v8133^mask.remaining8126;
        r.transform_byte8146=r.index8131*60u;r.present=true;
    }
    r.computed=1u;return r;
}
qcm_F586ProbeCursor qcm_f586probe_cursor_begin(qcm_F586ProbeRange range) {
    qcm_F586ProbeCursor r = (qcm_F586ProbeCursor)0;r.issues=range.issues;
    if (range.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    r.block=range.first8071;r.finished=range.empty;r.computed=1u;return r;
}
// F10926..10942. Every selected mask is exhausted, including rejected/skip rows.
// Source performs all blocks; residual RGB weight never terminates this cursor.
qcm_F586ProbeCursor qcm_f586probe_cursor_next(qcm_F586ProbeRange range, qcm_F586ProbeCursor cursor, qcm_F586ProbeMask exhausted) {
    qcm_F586ProbeCursor r = cursor;r.computed=0u;r.issues=range.issues|cursor.issues|exhausted.issues;
    if (range.computed!=1u||cursor.computed!=1u||exhausted.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if (cursor.finished||cursor.block!=exhausted.block||exhausted.remaining8126!=0u||
        cursor.block<range.first8071||cursor.block>range.last8073) {r.issues=qcm_f586p_domain;return r;}
    uint v9424 = cursor.block+1u;r.block=v9424;r.finished=v9424>range.last8073;
    r.computed=1u;return r;
}




qcm_F586ProbeEnergyPlan qcm_f586probe_energy_plan(qcm_SkinLightMaterial material, qcm_F586PostSH sh, qcm_SkinLightView view) {
    qcm_F586ProbeEnergyPlan r = (qcm_F586ProbeEnergyPlan)0;r.issues=material.issues|sh.issues|view.issues;
    if (sh.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if ((material.raw_r8.z&0x100000u)!=0u||material.film_amount!=0.0||(material.runtime_flags&1u)!=0u) {
        r.issues=qcm_f586p_unsupported;return r;
    }
    if (!qcm_f586p_finite3(sh.reflection7205)||!qcm_f586p_finite(view.nv)||
        !qcm_f586p_finite(material.roughness_filtered)||!qcm_f586p_finite(material.h_material)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    precise float v7248 = dot(sh.reflection7205,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float v6418 = 1.0-material.roughness_filtered;
    precise float v7251 = view.nv*0.984375;precise float v7252 = v6418*0.984375;
    r.t31_uv=float2(v7251+0.0078125, v7252+0.0078125);
    r.h_required=material.h_material>0.0;r.t32_uv=float2(material.h_material, view.nv);
    if (!qcm_f586p_finite(v7248)||!qcm_f586p_finite(v6418)||!qcm_f586p_finite2(r.t31_uv)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    r.computed=1u;return r;
}
// Actual original t31 sample, not a UI-completed specular/F0 packet. Called once
// before the original SSR request; seed and ambient reuse exactly this output.
qcm_F586ProbeEnergy qcm_f586probe_energy(qcm_SkinLightMaterial material, qcm_F586ProbeEnergyPlan plan, qcm_F586PVec4 t31_sample, qcm_F586PVec3 t32_rgb) {
    qcm_F586ProbeEnergy r = (qcm_F586ProbeEnergy)0;r.issues=material.issues|plan.issues|qcm_f586p_gate(t31_sample.gate);
    if (plan.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if ((material.raw_r8.z&0x100000u)!=0u||material.film_amount!=0.0||(material.runtime_flags&1u)!=0u) {
        r.issues=qcm_f586p_unsupported;return r;
    }
    // F8507..8515 consumes BA, not the unconsumed RG of this t31 request.
    if (!qcm_f586p_finite2(t31_sample.value.zw)||!qcm_f586p_finite3(material.f0)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    precise float3 v7258 = t31_sample.value.z*material.f0;
    r.energy.specular=v7258+((float3)(t31_sample.value.w));
    if (!qcm_f586p_finite3(v7258)||!qcm_f586p_finite3(r.energy.specular)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    precise float v7264 = t31_sample.value.z+t31_sample.value.w;
    if (!qcm_f586p_finite(v7264)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (v7264==0.0) {r.issues=qcm_f586p_domain;return r;}
    if (plan.h_required) {
        r.issues=qcm_f586p_gate(t32_rgb.gate);if (r.issues!=0u) {return r;}
        if (!qcm_f586p_finite3(t32_rgb.value)) {r.issues=qcm_f586p_nonfinite;return r;}
        precise float3 v7271 = t32_rgb.value-((float3)(0.5));
        precise float3 v7274 = ((float3)(1.0))-material.f0;
        precise float3 v7277 = material.f0*4.0;precise float3 v7278 = v7277*v7274;
        precise float3 v7279 = v7278*v7271;precise float3 v7286 = v7279+r.energy.specular;
        if (!qcm_f586p_finite3(v7271)||!qcm_f586p_finite3(v7274)||!qcm_f586p_finite3(v7277)||
            !qcm_f586p_finite3(v7278)||!qcm_f586p_finite3(v7279)||!qcm_f586p_finite3(v7286)) {
            r.issues=qcm_f586p_nonfinite;return r;
        }
        r.energy.specular=clamp(v7286,((float3)(0.0)),((float3)(1.0)));
    }
    precise float v7296 = 1.0/v7264;r.multiscatter7297=v7296+-1.0;
    precise float v7298 = max(r.energy.specular.y,r.energy.specular.z);
    r.maximum7299=max(r.energy.specular.x,v7298);
    precise float v7300 = 1.0-r.maximum7299;
    r.energy.remainder=v7300;
    if (!qcm_f586p_finite(v7296)||!qcm_f586p_finite(r.multiscatter7297)||
        !qcm_f586p_finite(v7300)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.computed=1u;return r;
}
qcm_F586ProbeEnergy qcm_f586probe_sample_energy(qcm_SkinLightMaterial material, qcm_F586ProbeEnergyPlan plan, Texture2D<float4> t31, Texture2D<float4> t32, SamplerState s3, qcm_F586PGate t31_gate, qcm_F586PGate t32_gate) {
    qcm_F586ProbeEnergy r = (qcm_F586ProbeEnergy)0;r.issues=material.issues|plan.issues;
    if (plan.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    r.issues=qcm_f586p_gate(t31_gate);if (r.issues!=0u) {return r;}
    precise float4 rgba = t31.SampleLevel(s3, plan.t31_uv, 0.0);
    qcm_F586PVec3 h_sample = (qcm_F586PVec3)0;
    if (plan.h_required) {
        r.issues=qcm_f586p_gate(t32_gate);if (r.issues!=0u) {return r;}
        precise float3 h_rgb = t32.SampleLevel(s3, plan.t32_uv, 0.0).xyz;
        h_sample=qcm_F586PVec3_make(t32_gate,h_rgb);
    }
    return qcm_f586probe_energy(material,plan,qcm_F586PVec4_make(t31_gate,rgba),h_sample);
}
// F8499..8646 and %7964 phi for true no-screen-correction predecessors.
// A real computed attenuation owns %6736; no final visibility UI input exists.
qcm_F586ProbeSeed qcm_f586probe_seed(qcm_SkinLightMaterial material, qcm_F586PostSH sh, qcm_F586PostAttenuation attenuation, qcm_F586ProbeEnergy energy, qcm_F586PVec4 scene384, qcm_F586PVec2 scene383zw, qcm_F586PWord scene501) {
    qcm_F586ProbeSeed r = (qcm_F586ProbeSeed)0;r.issues=material.issues|sh.issues|attenuation.issues|energy.issues|
        qcm_f586p_gate(scene384.gate)|qcm_f586p_gate(scene383zw.gate);
    if (sh.computed!=1u||attenuation.computed!=1u||energy.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if ((material.raw_r8.z&0x100000u)!=0u||material.film_amount!=0.0||(material.runtime_flags&1u)!=0u) {
        r.issues=qcm_f586p_unsupported;return r;
    }
    if (!qcm_f586p_finite3(sh.reflection7205)||!qcm_f586p_finite3(energy.energy.specular)||
        !qcm_f586p_finite4(scene384.value)||
        !qcm_f586p_finite2(scene383zw.value)||!qcm_f586p_finite(attenuation.mapped_visibility6736)||
        !qcm_f586p_finite(material.roughness_filtered)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v7299 = energy.maximum7299;precise float v6418 = 1.0-material.roughness_filtered;
    bool v7335 = (material.runtime_flags&64u)==0u;
    precise float v7336 = v7299*v6418;precise float v7337 = v7336+v6418;
    precise float v7343 = select(v7335, scene384.value.z, scene384.value.x);
    precise float v7344 = select(v7335, scene384.value.w, scene384.value.y);
    precise float v7348 = v7343*v6418;precise float v7349 = v7348+v7344;
    precise float v7350 = clamp(v7349,0.0,1.0);
    precise float v7351 = scene383zw.value.x*v7337;precise float v7352 = v7351+scene383zw.value.y;
    precise float v7353 = clamp(v7352,0.0,1.0);
    if (!qcm_f586p_finite(v6418)||!qcm_f586p_finite(v7336)||!qcm_f586p_finite(v7337)||
        !qcm_f586p_finite(v7348)||!qcm_f586p_finite(v7349)||!qcm_f586p_finite(v7351)||
        !qcm_f586p_finite(v7352)) {r.issues=qcm_f586p_nonfinite;return r;}
    bool v7363 = false;
    if (v7350<1.0) {uint v7354 = material.runtime_flags>>2u;v7363=((v7354&7u)!=2u)&&((v7354&3u)!=1u);}
    r.direct7362=!(v7353<1.0);
    if (!r.direct7362) {
        if (v7363) {
            r.issues=qcm_f586p_gate(scene501.gate);if (r.issues!=0u) {return r;}
            r.class501=scene501.value;
            if (scene501.value!=3u) {r.issues=qcm_f586p_unsupported;return r;}
            r.probes7969=true;
        } else {r.probes7969=true;}
    }
    r.flags3891=material.runtime_flags;r.blend7350=v7350;r.factor7965=v7353;
    r.prefix7966=sh.reflection7205;r.mapped6736=attenuation.mapped_visibility6736;
    r.energy=energy.energy;r.multiscatter7297=energy.multiscatter7297;r.computed=1u;return r;
}





// F10983..11065; strongest point must come from the real complete fold.
qcm_F586ProbeClassPlan qcm_f586probe_class_plan(qcm_F586ProbeSeed seed, qcm_F586ProbeFold fold, qcm_F586PWord class501, qcm_F586PVec3 normal5678, qcm_F586PVec3 reflected6664, qcm_F586PScalar scene513z, qcm_F586PScalar scene502x, qcm_F586PVec3 scene136, qcm_F586PVec4 scene174, qcm_F586PVec4 scene175, qcm_F586PVec4 scene177, qcm_F586PVec3 scene198, qcm_F586PVec4 camera4, qcm_F586PVec2 camera8zw, qcm_F586PVec2 screen123) {
    qcm_F586ProbeClassPlan r = (qcm_F586ProbeClassPlan)0;r.issues=seed.issues|qcm_f586p_gate(class501.gate);
    if (seed.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if (class501.value!=3u) {r.computed=1u;return r;}
    r.class_active=true;
    r.issues=fold.issues|qcm_f586p_gate(normal5678.gate)|qcm_f586p_gate(reflected6664.gate)|
        qcm_f586p_gate(scene513z.gate)|qcm_f586p_gate(scene502x.gate)|qcm_f586p_gate(scene136.gate)|
        qcm_f586p_gate(scene174.gate)|qcm_f586p_gate(scene175.gate)|qcm_f586p_gate(scene177.gate)|
        qcm_f586p_gate(scene198.gate)|qcm_f586p_gate(camera4.gate)|qcm_f586p_gate(camera8zw.gate)|
        qcm_f586p_gate(screen123.gate);
    if (fold.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite3(fold.strongest_point)||!qcm_f586p_finite3(normal5678.value)||
        !qcm_f586p_finite3(reflected6664.value)||!qcm_f586p_finite(scene513z.value)||
        !qcm_f586p_finite(scene502x.value)||!qcm_f586p_finite3(scene136.value)||
        !qcm_f586p_finite4(scene174.value)||!qcm_f586p_finite4(scene175.value)||
        !qcm_f586p_finite4(scene177.value)||!qcm_f586p_finite3(scene198.value)||
        !qcm_f586p_finite4(camera4.value)||!qcm_f586p_finite2(camera8zw.value)||
        !qcm_f586p_finite2(screen123.value)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v9473 = 1.0;
    if (scene513z.value!=0.0) {
        precise float v9467 = abs(normal5678.value.z);
        if (v9467<=0.0) {r.issues=qcm_f586p_domain;return r;}
        precise float v9468 = log2(v9467);precise float v9469 = v9468*scene513z.value;
        precise float v9470 = exp2(v9469);v9473=abs(v9470);
        if (!qcm_f586p_finite(v9468)||!qcm_f586p_finite(v9469)||!qcm_f586p_finite(v9470)) {
            r.issues=qcm_f586p_nonfinite;return r;
        }
    }
    precise float v9476 = scene502x.value*v9473;
    precise float v9477 = dot(normal5678.value,float3(0.0, 0.0, 1.0));
    precise float v9478 = abs(v9477);precise float v9479 = v9478*8.0;precise float v9480 = v9479+-6.0;
    precise float v9481 = clamp(v9480,0.0,1.0);
    precise float v9486 = dot(reflected6664.value,scene136.value);precise float v9487 = v9486*8.0;
    precise float v9488 = clamp(v9476,0.0,1.0);precise float v9489 = v9487*v9488;
    precise float v9490 = clamp(v9489,0.0,1.0);
    precise float3 delta = fold.strongest_point-scene198.value;
    precise float v9513 = delta.x*scene174.value.x;precise float v9514 = mad(delta.y,scene174.value.y,v9513);
    precise float v9515 = mad(delta.z,scene174.value.z,v9514);precise float v9516 = v9515+scene174.value.w;
    precise float v9517 = delta.x*scene175.value.x;precise float v9518 = mad(delta.y,scene175.value.y,v9517);
    precise float v9519 = mad(delta.z,scene175.value.z,v9518);precise float v9520 = v9519+scene175.value.w;
    precise float v9521 = delta.x*scene177.value.x;precise float v9522 = mad(delta.y,scene177.value.y,v9521);
    precise float v9523 = mad(delta.z,scene177.value.z,v9522);precise float v9524 = v9523+scene177.value.w;
    if (!qcm_f586p_finite(v9476)||!qcm_f586p_finite(v9477)||!qcm_f586p_finite(v9479)||
        !qcm_f586p_finite(v9480)||!qcm_f586p_finite(v9486)||!qcm_f586p_finite(v9487)||
        !qcm_f586p_finite(v9489)||!qcm_f586p_finite3(delta)||
        !qcm_f586p_finite(v9513)||!qcm_f586p_finite(v9514)||!qcm_f586p_finite(v9515)||
        !qcm_f586p_finite(v9516)||!qcm_f586p_finite(v9517)||!qcm_f586p_finite(v9518)||
        !qcm_f586p_finite(v9519)||!qcm_f586p_finite(v9520)||!qcm_f586p_finite(v9521)||
        !qcm_f586p_finite(v9522)||!qcm_f586p_finite(v9523)||!qcm_f586p_finite(v9524)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    if (v9524==0.0) {r.issues=qcm_f586p_domain;return r;}
    precise float v9525 = v9516/v9524;precise float v9526 = v9520/v9524;
    precise float v9530 = camera4.value.x*v9525;precise float v9531 = camera4.value.y*v9526;
    r.projected_uv=float2(v9530+camera4.value.z, v9531+camera4.value.w);
    r.fragment_uv=camera8zw.value*screen123.value;
    if (!qcm_f586p_finite(v9525)||!qcm_f586p_finite(v9526)||!qcm_f586p_finite(v9530)||
        !qcm_f586p_finite(v9531)||!qcm_f586p_finite2(r.projected_uv)||
        !qcm_f586p_finite2(r.fragment_uv)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.strength9476=v9476;r.normal_alignment9481=v9481;r.facing9490=v9490;
    r.computed=1u;return r;
}
// First depth decode executes before the second depth request. scene35.y is
// consumed only by its own >=-1 branch. No validity is assigned to unused GBA.
qcm_F586ProbeDepth qcm_f586probe_depth_first(qcm_F586ProbeClassPlan plan, qcm_F586PScalar actual_r, qcm_F586PScalar scene35y) {
    qcm_F586ProbeDepth r = (qcm_F586ProbeDepth)0;r.issues=plan.issues;
    if (plan.computed!=1u||!plan.class_active) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    r.issues=qcm_f586p_gate(actual_r.gate);if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite(actual_r.value)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v9542 = actual_r.value;precise float v9552 = 0.0;
    if (v9542< -1.0) {
        precise float v9549 = mad(v9542,asfloat(0xb77d7504u),asfloat(0x3c28a432u));
        if (!qcm_f586p_finite(v9549)) {r.issues=qcm_f586p_nonfinite;return r;}
        if (v9549==0.0) {r.issues=qcm_f586p_domain;return r;}
        v9552=1.0/v9549;
    } else {
        r.issues=qcm_f586p_gate(scene35y.gate);if (r.issues!=0u) {return r;}
        if (!qcm_f586p_finite(scene35y.value)) {r.issues=qcm_f586p_nonfinite;return r;}
        v9552=mad(v9542,scene35y.value,scene35y.value);
    }
    if (!qcm_f586p_finite(v9552)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.first_raw=v9542;r.first_abs9553=abs(v9552);r.samples=1u;r.computed=1u;return r;
}
qcm_F586ProbeDepth qcm_f586probe_depth_second(qcm_F586ProbeDepth first, qcm_F586PScalar actual_r, qcm_F586PScalar scene35y) {
    qcm_F586ProbeDepth r = first;r.issues=first.issues;
    r.computed=0u;
    if (first.computed!=1u||first.samples!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    r.issues=qcm_f586p_gate(actual_r.gate);if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite(actual_r.value)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v9555 = actual_r.value;precise float v9565 = 0.0;
    if (v9555< -1.0) {
        precise float v9562 = mad(v9555,asfloat(0xb77d7504u),asfloat(0x3c28a432u));
        if (!qcm_f586p_finite(v9562)) {r.issues=qcm_f586p_nonfinite;return r;}
        if (v9562==0.0) {r.issues=qcm_f586p_domain;return r;}
        v9565=1.0/v9562;
    } else {
        r.issues=qcm_f586p_gate(scene35y.gate);if (r.issues!=0u) {return r;}
        if (!qcm_f586p_finite(scene35y.value)) {r.issues=qcm_f586p_nonfinite;return r;}
        v9565=mad(v9555,scene35y.value,scene35y.value);
    }
    if (!qcm_f586p_finite(v9565)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.second_abs9566=abs(v9565);r.samples=2u;r.computed=1u;return r;
}
// F11104..11134. Rejected projection still consumed both preceding depths.
qcm_F586ProbeClassColourPlan qcm_f586probe_class_colour_plan(qcm_F586ProbeClassPlan plan, qcm_F586ProbeDepth depth, qcm_F586PScalar rough6417, qcm_F586PScalar depth112, qcm_F586PScalar scene133z) {
    qcm_F586ProbeClassColourPlan r = (qcm_F586ProbeClassColourPlan)0;r.issues=plan.issues|depth.issues;
    if (plan.computed!=1u||depth.computed!=1u||depth.samples!=2u||!plan.class_active) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    bool v9568 = (depth.first_raw< -1.0)||(depth.first_abs9553<depth.second_abs9566);
    if (v9568) {r.computed=1u;return r;}
    if (plan.projected_uv.x>1.0||plan.projected_uv.y>1.0) {r.computed=1u;return r;}
    if (plan.projected_uv.x<0.0||plan.projected_uv.y<0.0) {r.computed=1u;return r;}
    r.issues=qcm_f586p_gate(rough6417.gate)|qcm_f586p_gate(depth112.gate)|qcm_f586p_gate(scene133z.gate);
    if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite(rough6417.value)||!qcm_f586p_finite(depth112.value)||
        !qcm_f586p_finite(scene133z.value)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v9578 = rough6417.value*rough6417.value;
    precise float v9579 = depth.first_abs9553-depth112.value;precise float v9582 = scene133z.value*depth.first_abs9553;
    if (!qcm_f586p_finite(v9578)||!qcm_f586p_finite(v9579)||!qcm_f586p_finite(v9582)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    if (v9582==0.0) {r.issues=qcm_f586p_domain;return r;}
    precise float v9583 = 160.0/v9582;precise float v9584 = v9578*asfloat(0xbdad8bcbu);
    precise float v9585 = v9584*v9579;precise float v9586 = v9585*v9583;precise float v9587 = exp2(v9586);
    precise float v9588 = v9587*asfloat(0x3f82594bu);
    precise float v9589 = asfloat(0x3f82594bu)-v9588;
    if (!qcm_f586p_finite(v9583)||!qcm_f586p_finite(v9584)||!qcm_f586p_finite(v9585)||
        !qcm_f586p_finite(v9586)||!qcm_f586p_finite(v9587)||!qcm_f586p_finite(v9588)||
        !qcm_f586p_finite(v9589)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v9590 = clamp(v9589,0.0,1.0);r.lod9591=v9590*4.0;r.required=true;
    r.computed=1u;return r;
}
// F11135..11154; t1 RGB sample once, then the original classifier selector.
qcm_F586ProbeClassSample qcm_f586probe_class_colour(qcm_F586ProbeClassColourPlan colour_plan, qcm_F586PVec3 actual_rgb, qcm_F586PVec2 scene30xz, qcm_F586PWord scene24x) {
    qcm_F586ProbeClassSample r = (qcm_F586ProbeClassSample)0;r.issues=colour_plan.issues;
    if (colour_plan.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if (!colour_plan.required) {r.computed=1u;return r;}
    r.issues=qcm_f586p_gate(actual_rgb.gate)|qcm_f586p_gate(scene30xz.gate)|qcm_f586p_gate(scene24x.gate);
    if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite3(actual_rgb.value)||!qcm_f586p_finite2(scene30xz.value)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    precise float v9599 = scene30xz.value.x*0.96875;precise float v9600 = v9599*scene30xz.value.y;
    r.rgb9652=v9600*actual_rgb.value;
    if (!qcm_f586p_finite(v9599)||!qcm_f586p_finite(v9600)||!qcm_f586p_finite3(r.rgb9652)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    r.classifier_required=((scene24x.value&12u)==4u)&&((scene24x.value&3u)!=0u);
    r.colour_ready=true;r.computed=1u;return r;
}
// F11156..11204; conditional t81 R. No alpha/unconsumed-lane finite guard.
qcm_F586ProbeClassSample qcm_f586probe_class_finish(qcm_F586ProbeSeed seed, qcm_F586ProbeClassPlan plan, qcm_F586ProbeClassSample colour, qcm_F586PScalar actual_classifier_r, qcm_F586PScalar scene348x) {
    qcm_F586ProbeClassSample r = colour;r.computed=0u;r.issues=seed.issues|plan.issues|colour.issues;
    if (seed.computed!=1u||plan.computed!=1u||colour.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if (!colour.colour_ready) {r.computed=1u;return r;}
    bool v6655 = (seed.flags3891&1u)!=0u;precise float v9621 = plan.facing9490;
    if (colour.classifier_required) {
        r.issues=qcm_f586p_gate(actual_classifier_r.gate)|qcm_f586p_gate(scene348x.gate);
        if (r.issues!=0u) {return r;}
        if (!qcm_f586p_finite(actual_classifier_r.value)||!qcm_f586p_finite(scene348x.value)) {
            r.issues=qcm_f586p_nonfinite;return r;
        }
        precise float v9614 = 1.0-actual_classifier_r.value;
        if (!qcm_f586p_finite(v9614)) {r.issues=qcm_f586p_nonfinite;return r;}
        bool v9617 = v9614<scene348x.value;bool v9618 = v6655!=v9617;
        v9621=select(v9618, 0.0, plan.facing9490);
    }
    r.rgb9652.y=select(v6655, 0.0, colour.rgb9652.y);
    r.rgb9652.z=select(v6655, 0.0, colour.rgb9652.z);
    precise float v9624 = plan.projected_uv.x-plan.fragment_uv.x;
    precise float v9625 = plan.projected_uv.y-plan.fragment_uv.y;
    precise float v9626 = plan.projected_uv.x*2.0;precise float v9627 = plan.projected_uv.y*2.0;
    precise float v9628 = v9626+-1.0;precise float v9629 = v9627+-1.0;
    precise float v9631 = -0.0-v9628;precise float v9632 = select(v9624>0.0, v9628, v9631);
    precise float v9634 = -0.0-v9629;precise float v9635 = select(v9625>0.0, v9629, v9634);
    precise float v9636 = clamp(v9632,0.0,1.0);precise float v9637 = clamp(v9635,0.0,1.0);
    precise float v9638 = v9636*v9636;precise float v9639 = v9637*v9637;
    precise float v9640 = 1.0-v9638;precise float v9641 = clamp(v9640,0.0,1.0);
    precise float v9642 = 1.0-v9641;precise float v9643 = v9642*plan.normal_alignment9481;
    precise float v9644 = v9643+v9641;precise float v9645 = 1.0-v9639;
    precise float v9646 = clamp(v9645,0.0,1.0);precise float v9647 = v9646*plan.strength9476;
    precise float v9648 = v9647*v9644;precise float v9649 = clamp(v9648,0.0,1.0);
    r.weight9655=v9649*v9621;
    if (!qcm_f586p_finite(v9624)||!qcm_f586p_finite(v9625)||!qcm_f586p_finite(v9626)||
        !qcm_f586p_finite(v9627)||!qcm_f586p_finite(v9628)||!qcm_f586p_finite(v9629)||
        !qcm_f586p_finite(v9631)||!qcm_f586p_finite(v9634)||!qcm_f586p_finite(v9643)||
        !qcm_f586p_finite(v9644)||!qcm_f586p_finite(v9647)||!qcm_f586p_finite(v9648)||
        !qcm_f586p_finite(r.weight9655)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.computed=1u;return r;
}
// F11205..11258; always execute the source class-zero-path lerp. The negative
// factor is a source signal (not a free fade input), preserving -0 subtraction.
qcm_F586PostReflection qcm_f586probe_tail(qcm_F586ProbeSeed seed, qcm_F586PWord class501, qcm_F586ProbeClassSample class_sample, qcm_F586ProbeRGB probe_ssr9456, qcm_F586ProbeCursor cursor) {
    qcm_F586PostReflection r = (qcm_F586PostReflection)0;r.issues=seed.issues;
    if (seed.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    r.energy=seed.energy;r.multiscatter7297=seed.multiscatter7297;
    if (seed.direct7362) {r.radiance9699=seed.prefix7966;r.computed=1u;return r;}
    if (!seed.probes7969) {r.radiance9699=seed.prefix7966;r.computed=1u;return r;}
    r.issues=qcm_f586p_gate(class501.gate)|probe_ssr9456.issues|cursor.issues;
    if (probe_ssr9456.computed!=1u||cursor.computed!=1u||!cursor.finished) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite3(probe_ssr9456.value)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v9675 = seed.factor7965;precise float3 v9676 = seed.prefix7966;
    if (class501.value==3u) {
        r.issues=class_sample.issues;
        if (class_sample.computed!=1u) {r.issues|=qcm_f586p_missing;}
        if (r.issues!=0u) {return r;}
        precise float v9655 = class_sample.weight9655;
        precise float v9656 = v9655*seed.blend7350;precise float v9657 = v9655-v9656;
        precise float v9658 = 1.0-seed.factor7965;precise float v9659 = v9657*v9658;
        precise float v9660 = v9659+seed.factor7965;precise float v9661 = v9660-v9657;
        precise float v9662 = clamp(v9661,0.0,1.0);precise float v9663 = v9662*seed.mapped6736;
        precise float3 v9664 = v9663*seed.prefix7966;precise float3 v9668 = v9657*class_sample.rgb9652;
        v9675=-0.0-v9660;v9676=v9668+v9664;
        if (!qcm_f586p_finite(v9655)||!qcm_f586p_finite(v9656)||!qcm_f586p_finite(v9657)||
            !qcm_f586p_finite(v9658)||!qcm_f586p_finite(v9659)||!qcm_f586p_finite(v9660)||
            !qcm_f586p_finite(v9661)||!qcm_f586p_finite(v9663)||!qcm_f586p_finite3(v9664)||
            !qcm_f586p_finite3(v9668)||!qcm_f586p_finite3(v9676)) {r.issues=qcm_f586p_nonfinite;return r;}
    }
    precise float v9680 = abs(v9675);precise float3 v9686 = v9676;
    if (!(v9675<0.0)) {v9686=v9680*v9676;}
    precise float v9689 = 1.0-v9680;precise float v9690 = clamp(v9689,0.0,1.0);
    precise float v9691 = v9690*seed.mapped6736;precise float3 v9692 = v9691*probe_ssr9456.value;
    r.radiance9699=v9692+v9686;
    if (!qcm_f586p_finite(v9680)||!qcm_f586p_finite3(v9686)||!qcm_f586p_finite(v9689)||
        !qcm_f586p_finite(v9691)||!qcm_f586p_finite3(v9692)||!qcm_f586p_finite3(r.radiance9699)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    r.computed=1u;return r;
}
// Real explicit-LOD sampling adapter; no default texels, filled RGB or implicit
// derivatives. Texture gates qualify the actual bound/authored view+SamplerState;
// they are supplied by the material provider/caller, never editable ready flags.
qcm_F586ProbeClassSample qcm_f586probe_sample_class(qcm_F586ProbeSeed seed, qcm_F586ProbeClassPlan plan, Texture2D<float4> t122, SamplerState s1, qcm_F586PGate t122_gate, Texture2D<float4> t1, SamplerState s5, qcm_F586PGate t1_gate, Texture2D<float4> t81, SamplerState s3, qcm_F586PGate t81_gate, qcm_F586PScalar scene35y, qcm_F586PScalar rough6417, qcm_F586PScalar depth112, qcm_F586PScalar scene133z, qcm_F586PVec2 scene30xz, qcm_F586PWord scene24x, qcm_F586PScalar scene348x) {
    qcm_F586ProbeClassSample r = (qcm_F586ProbeClassSample)0;r.issues=seed.issues|plan.issues;
    if (seed.computed!=1u||plan.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if (!plan.class_active) {r.computed=1u;return r;}
    r.issues=qcm_f586p_gate(t122_gate);if (r.issues!=0u) {return r;}
    precise float actual_first = t122.SampleLevel(s1, plan.projected_uv, 0.0).x;
    qcm_F586ProbeDepth first = qcm_f586probe_depth_first(plan,qcm_F586PScalar_make(t122_gate,actual_first),scene35y);
    r.issues=first.issues;if (r.issues!=0u) {return r;}
    precise float actual_second = t122.SampleLevel(s1, plan.fragment_uv, 0.0).x;
    qcm_F586ProbeDepth depth = qcm_f586probe_depth_second(first,qcm_F586PScalar_make(t122_gate,actual_second),scene35y);
    qcm_F586ProbeClassColourPlan colour_plan = qcm_f586probe_class_colour_plan(plan,depth,rough6417,depth112,scene133z);
    r.issues=colour_plan.issues;if (r.issues!=0u) {return r;}
    if (!colour_plan.required) {r.computed=1u;return r;}
    r.issues=qcm_f586p_gate(t1_gate);if (r.issues!=0u) {return r;}
    precise float3 actual_rgb = t1.SampleLevel(s5, plan.projected_uv, colour_plan.lod9591).xyz;
    qcm_F586ProbeClassSample colour = qcm_f586probe_class_colour(colour_plan,qcm_F586PVec3_make(t1_gate,actual_rgb),scene30xz,scene24x);
    r.issues=colour.issues;if (r.issues!=0u) {return r;}
    qcm_F586PScalar classifier = (qcm_F586PScalar)0;
    if (colour.classifier_required) {
        r.issues=qcm_f586p_gate(t81_gate);if (r.issues!=0u) {return r;}
        precise float actual_r = t81.SampleLevel(s3, plan.projected_uv, 0.0).x;
        classifier=qcm_F586PScalar_make(t81_gate,actual_r);
    }
    return qcm_f586probe_class_finish(seed,plan,colour,classifier,scene348x);
}