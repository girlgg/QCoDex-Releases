// Complete value records and forward-used function declarations.
struct qcm_F586ProbeRawRow { qcm_F586PGate gate; uint words[72]; };
struct qcm_F586ProbeRawTransform { qcm_F586PGate gate; uint words[15]; };
struct qcm_F586ProbePreload {
    uint issues; uint computed; uint index; qcm_F586PGate gate;
    uint flags12; float3 positive16; float3 negative32; float amplitude44;
    uint representation160; float3 transform; float3 size48;
};
struct qcm_F586ProbeGeometryRow {
    uint issues; uint computed; qcm_F586PGate gate;
    float scale28; float3 basis[3];
};
struct qcm_F586ProbeAcceptedRow {
    uint issues; uint computed; qcm_F586PGate gate; uint word0;
    float3 origin0; float4 quaternion48; uint child164; uint sg172;
    float4 planes[6];
};
struct qcm_F586ProbeSGActual { uint issues; qcm_F586ProbeRGB rgb; qcm_F586ProbePoint point_value; };
qcm_F586ProbePreload qcm_f586probe_preload(qcm_F586ProbeDescriptorRequest request, qcm_F586ProbeRawRow raw, qcm_F586ProbeRawTransform transform, qcm_F586PWord population, qcm_F586PWord row_index);
qcm_F586ProbeGeometryRow qcm_f586probe_geometry_row(qcm_F586ProbePreload preload, qcm_F586ProbeRawRow raw, qcm_F586ProbeRawTransform transform);
qcm_F586ProbeAcceptedRow qcm_f586probe_accepted_row(qcm_F586ProbeRow row, qcm_F586ProbeRawRow raw);
qcm_F586ProbeRGB qcm_f586probe_sample_array(qcm_F586ProbeArrayPlan plan, Texture2DArray<float4> actual_t33, SamplerState s5, uint4 view, qcm_F586PGate texture_gate, qcm_F586PScalar scale28, qcm_F586PScalar limit7212, qcm_F586PScalar scene30x);
qcm_F586ProbeSGActual qcm_f586probe_sample_sg(qcm_F586ProbeRawRow raw, qcm_F586ProbeAcceptedRow accepted, qcm_F586PVec3 position8282, qcm_F586PVec3 direction8059, qcm_F586PVec3 relative281, qcm_F586PVec3 normal5678, qcm_F586PScalar rough6417, qcm_F586PScalar scale28, qcm_F586PScalar limit7212, qcm_F586PScalar scene30x, Texture3D<float4> actual_t40, Texture2D<float4> actual_t41, SamplerState s5, qcm_F586PGate angular_gate, qcm_F586PGate roughness_gate);
// requires: qcm_skin_f586_probe_selection
// Registered own f586 descriptor transport when this candidate is applied.
// Raw t2 structured rows are 288 bytes; t3 transforms are 60 bytes.
// The caller declares its complete authored population and does not supply a
// successful selected descriptor, processed probe colour, or final weight.





// F9483..9507. All these original loads precede representation255 skip.
// Population/index provenance is checked independently, not from field values.
qcm_F586ProbePreload qcm_f586probe_preload(qcm_F586ProbeDescriptorRequest request, qcm_F586ProbeRawRow raw, qcm_F586ProbeRawTransform transform, qcm_F586PWord population, qcm_F586PWord row_index) {
    qcm_F586ProbePreload r = (qcm_F586ProbePreload)0;
    r.issues=request.issues|qcm_f586p_gate(raw.gate)|qcm_f586p_gate(transform.gate)|
        qcm_f586p_gate(population.gate)|qcm_f586p_gate(row_index.gate);
    if (request.computed!=1u||!request.present) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if (request.index8131>=population.value||row_index.value!=request.index8131) {
        r.issues=qcm_f586p_domain;return r;
    }
    r.flags12=raw.words[3];
    r.positive16=asfloat(uint3(raw.words[4], raw.words[5], raw.words[6]));
    r.negative32=asfloat(uint3(raw.words[8], raw.words[9], raw.words[10]));
    r.amplitude44=asfloat(raw.words[11]);r.representation160=raw.words[40];
    r.transform=asfloat(uint3(transform.words[0], transform.words[1], transform.words[2]));
    r.size48=asfloat(uint3(transform.words[12], transform.words[13], transform.words[14]));
    r.gate=raw.gate;r.index=request.index8131;r.computed=1u;return r;
}
// F9508..9526; only after the representation255 predecessor was excluded.
qcm_F586ProbeGeometryRow qcm_f586probe_geometry_row(qcm_F586ProbePreload preload, qcm_F586ProbeRawRow raw, qcm_F586ProbeRawTransform transform) {
    qcm_F586ProbeGeometryRow r = (qcm_F586ProbeGeometryRow)0;r.issues=preload.issues|
        qcm_f586p_gate(raw.gate)|qcm_f586p_gate(transform.gate);
    if (preload.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if (preload.representation160==255u) {r.issues=qcm_f586p_domain;return r;}
    r.scale28=asfloat(raw.words[7]);
    r.basis[0]=asfloat(uint3(transform.words[3], transform.words[4], transform.words[5]));
    r.basis[1]=asfloat(uint3(transform.words[6], transform.words[7], transform.words[8]));
    r.basis[2]=asfloat(uint3(transform.words[9], transform.words[10], transform.words[11]));
    r.gate=raw.gate;r.computed=1u;return r;
}
// F9650..9707; only an accepted row reaches these original loads.
// Sentinel word0 is exact U32. Its float reinterpretation can be NaN and is
// never declared finite merely because the sentinel bypass does not use it.
qcm_F586ProbeAcceptedRow qcm_f586probe_accepted_row(qcm_F586ProbeRow row, qcm_F586ProbeRawRow raw) {
    qcm_F586ProbeAcceptedRow r = (qcm_F586ProbeAcceptedRow)0;r.issues=row.issues|qcm_f586p_gate(raw.gate);
    if (row.computed!=1u||!row.accepted) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    r.word0=raw.words[0];
    r.origin0=asfloat(uint3(raw.words[0], raw.words[1], raw.words[2]));
    r.quaternion48=asfloat(uint4(raw.words[12], raw.words[13], raw.words[14], raw.words[15]));
    r.child164=raw.words[41];r.sg172=raw.words[43];
    r.planes[0]=asfloat(uint4(raw.words[16], raw.words[17], raw.words[18], raw.words[19]));
    r.planes[1]=asfloat(uint4(raw.words[20], raw.words[21], raw.words[22], raw.words[23]));
    r.planes[2]=asfloat(uint4(raw.words[24], raw.words[25], raw.words[26], raw.words[27]));
    r.planes[3]=asfloat(uint4(raw.words[28], raw.words[29], raw.words[30], raw.words[31]));
    r.planes[4]=asfloat(uint4(raw.words[32], raw.words[33], raw.words[34], raw.words[35]));
    r.planes[5]=asfloat(uint4(raw.words[36], raw.words[37], raw.words[38], raw.words[39]));
    r.gate=raw.gate;r.computed=1u;return r;
}
// F10449/53/57/61: four actual t33-space2/s5 requests in original order.
// Complete actual view metadata is supplied by the bound-resource service.
// No textureNumLayers backend query, phantom alpha validation or filled texel.
qcm_F586ProbeRGB qcm_f586probe_sample_array(qcm_F586ProbeArrayPlan plan, Texture2DArray<float4> actual_t33, SamplerState s5, uint4 view, qcm_F586PGate texture_gate, qcm_F586PScalar scale28, qcm_F586PScalar limit7212, qcm_F586PScalar scene30x) {
    qcm_F586ProbeRGB r = (qcm_F586ProbeRGB)0;r.issues=plan.issues|qcm_f586p_gate(texture_gate);
    if (plan.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if (view.x==0u||view.y==0u||view.z==0u||view.w==0u||plan.layer>=view.z||plan.layer>2147483647u) {
        r.issues=qcm_f586p_domain;return r;
    }
    precise float4 first = actual_t33.SampleLevel(s5, float3(plan.coords[0], float(int(plan.layer))), plan.lod);
    precise float4 second = actual_t33.SampleLevel(s5, float3(plan.coords[1], float(int(plan.layer))), plan.lod);
    precise float4 third = actual_t33.SampleLevel(s5, float3(plan.coords[2], float(int(plan.layer))), plan.lod);
    precise float4 fourth = actual_t33.SampleLevel(s5, float3(plan.coords[3], float(int(plan.layer))), plan.lod);
    float4 actual_texels[4] = {first,second,third,fourth};
    return qcm_f586probe_array_finish(plan,texture_gate,actual_texels,scale28,limit7212,scene30x);
}

// Original SG branch F9710..10174. Actual t41 once, then ordered t40 axes
// k0..5; raw packed scene coefficients remain typed U32, not completed RGB.

qcm_F586ProbeSGActual qcm_f586probe_sample_sg(qcm_F586ProbeRawRow raw, qcm_F586ProbeAcceptedRow accepted, qcm_F586PVec3 position8282, qcm_F586PVec3 direction8059, qcm_F586PVec3 relative281, qcm_F586PVec3 normal5678, qcm_F586PScalar rough6417, qcm_F586PScalar scale28, qcm_F586PScalar limit7212, qcm_F586PScalar scene30x, Texture3D<float4> actual_t40, Texture2D<float4> actual_t41, SamplerState s5, qcm_F586PGate angular_gate, qcm_F586PGate roughness_gate) {
    qcm_F586ProbeSGActual r = (qcm_F586ProbeSGActual)0;
    r.issues=accepted.issues|qcm_f586p_gate(raw.gate);
    if (accepted.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    qcm_F586ProbeScalar scale = qcm_f586probe_sg_scale(qcm_F586PWord_make(raw.gate,raw.words[3]),scale28,limit7212);
    qcm_F586ProbeSGView view = qcm_f586probe_sg_view(scale,relative281);
    qcm_F586ProbeScalar gain = qcm_f586probe_sg_gain(scale,view,scene30x);
    qcm_F586ProbeSGGeometry geometry = qcm_f586probe_sg_geometry(gain,raw.gate,position8282,direction8059,accepted.planes,accepted.gate);
    qcm_F586ProbeSGPlan plan = qcm_f586probe_sg_plan(view,geometry,normal5678,rough6417);
    r.issues=scale.issues|view.issues|gain.issues|geometry.issues|plan.issues|
        qcm_f586p_gate(angular_gate)|qcm_f586p_gate(roughness_gate);
    if (plan.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    // Original source F9831..9838 precedes the six angular requests.
    precise float4 rough = actual_t41.SampleLevel(s5, plan.rough_uv, 0.0);
    qcm_F586ProbeRGB base = qcm_f586probe_sg_begin(plan);
    {
        precise float4 angular = actual_t40.SampleLevel(s5, plan.angular_uvw[0], 0.0);
        qcm_F586PWord4 packed = qcm_F586PWord4_make(raw.gate,uint4(raw.words[44], raw.words[45], raw.words[46], raw.words[47]));
        base=qcm_f586probe_sg_base_step(plan,qcm_F586PWord_make(raw.gate,0u),angular_gate,rough,angular,packed,base);
        if (base.issues!=0u||base.computed!=1u) {r.issues=base.issues|select(base.computed!=1u, qcm_f586p_missing, 0u);return r;}
    }
    {
        precise float4 angular = actual_t40.SampleLevel(s5, plan.angular_uvw[1], 0.0);
        qcm_F586PWord4 packed = qcm_F586PWord4_make(raw.gate,uint4(raw.words[46], raw.words[47], raw.words[48], raw.words[49]));
        base=qcm_f586probe_sg_base_step(plan,qcm_F586PWord_make(raw.gate,1u),angular_gate,rough,angular,packed,base);
        if (base.issues!=0u||base.computed!=1u) {r.issues=base.issues|select(base.computed!=1u, qcm_f586p_missing, 0u);return r;}
    }
    {
        precise float4 angular = actual_t40.SampleLevel(s5, plan.angular_uvw[2], 0.0);
        qcm_F586PWord4 packed = qcm_F586PWord4_make(raw.gate,uint4(raw.words[48], raw.words[49], raw.words[50], raw.words[51]));
        base=qcm_f586probe_sg_base_step(plan,qcm_F586PWord_make(raw.gate,2u),angular_gate,rough,angular,packed,base);
        if (base.issues!=0u||base.computed!=1u) {r.issues=base.issues|select(base.computed!=1u, qcm_f586p_missing, 0u);return r;}
    }
    {
        precise float4 angular = actual_t40.SampleLevel(s5, plan.angular_uvw[3], 0.0);
        qcm_F586PWord4 packed = qcm_F586PWord4_make(raw.gate,uint4(raw.words[50], raw.words[51], raw.words[52], raw.words[53]));
        base=qcm_f586probe_sg_base_step(plan,qcm_F586PWord_make(raw.gate,3u),angular_gate,rough,angular,packed,base);
        if (base.issues!=0u||base.computed!=1u) {r.issues=base.issues|select(base.computed!=1u, qcm_f586p_missing, 0u);return r;}
    }
    {
        precise float4 angular = actual_t40.SampleLevel(s5, plan.angular_uvw[4], 0.0);
        qcm_F586PWord4 packed = qcm_F586PWord4_make(raw.gate,uint4(raw.words[52], raw.words[53], raw.words[54], raw.words[55]));
        base=qcm_f586probe_sg_base_step(plan,qcm_F586PWord_make(raw.gate,4u),angular_gate,rough,angular,packed,base);
        if (base.issues!=0u||base.computed!=1u) {r.issues=base.issues|select(base.computed!=1u, qcm_f586p_missing, 0u);return r;}
    }
    {
        precise float4 angular = actual_t40.SampleLevel(s5, plan.angular_uvw[5], 0.0);
        qcm_F586PWord4 packed = qcm_F586PWord4_make(raw.gate,uint4(raw.words[54], raw.words[55], raw.words[56], raw.words[57]));
        base=qcm_f586probe_sg_base_step(plan,qcm_F586PWord_make(raw.gate,5u),angular_gate,rough,angular,packed,base);
        if (base.issues!=0u||base.computed!=1u) {r.issues=base.issues|select(base.computed!=1u, qcm_f586p_missing, 0u);return r;}
    }
    r.point_value=qcm_f586probe_sg_point(geometry,base,position8282,direction8059);
    uint2 packed_direction[4] = {(uint2)0, (uint2)0, (uint2)0, (uint2)0};uint2 packed_rgb[4] = {(uint2)0, (uint2)0, (uint2)0, (uint2)0};
    packed_direction[0]=uint2(raw.words[56], raw.words[57]);
    packed_rgb[0]=uint2(raw.words[64], raw.words[65]);
    packed_direction[1]=uint2(raw.words[58], raw.words[59]);
    packed_rgb[1]=uint2(raw.words[66], raw.words[67]);
    packed_direction[2]=uint2(raw.words[60], raw.words[61]);
    packed_rgb[2]=uint2(raw.words[68], raw.words[69]);
    packed_direction[3]=uint2(raw.words[62], raw.words[63]);
    packed_rgb[3]=uint2(raw.words[70], raw.words[71]);
    r.rgb=qcm_f586probe_sg_finish(plan,base,r.point_value,gain,normal5678,relative281,
        qcm_F586PVec3_make(accepted.gate,accepted.origin0),qcm_F586PWord_make(accepted.gate,accepted.word0),raw.gate,
        packed_direction,packed_rgb);
    r.issues=r.point_value.issues|r.rgb.issues;
    if (r.rgb.computed!=1u) {r.issues|=qcm_f586p_missing;}
    return r;
}