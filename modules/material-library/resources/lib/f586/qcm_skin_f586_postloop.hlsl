// Complete value records and forward-used function declarations.
struct qcm_F586PostBasis {
    uint issues; uint computed; float3 signed_normal; float3 tangent;
    float3 bitangent; float3 selfvis;
};
struct qcm_F586PostNormal { uint issues; uint computed; float3 local; float3 world; float3 geometric; float geometric_reciprocal; };
struct qcm_F586PostSurface {
    uint issues; uint computed; qcm_F586MCarry carry; float3 world_normal;
    float3 diffuse; float3 f0; float3 mfp; float3 transmission;
    float ordinary_g; float second_g; uint class_flags; float class_weight2623;
    float affine2725; float affine2726; float selected2656;
};
struct qcm_F586PostEnvironment {
    uint issues; uint computed; uint flags3891; float coverage3892; uint class3893;
    float wet3972; uint field3973; uint height3974; float3 relative3979;
};
struct qcm_F586PostVisibility { uint issues; uint computed; float fade5716; float weight5718; float visibility6376; };
struct qcm_F586PostAttenuation {
    uint issues; uint computed; float packet6568; float3 packet6584;
    float limited_occlusion6668; float packet6715; float3 packet6716;
    float irradiance_bias6722; float3 irradiance_direction6731; float mapped_visibility6736;
    float bound6752; float3 reflectance6759;
    float3 scaled_packet6745; float3 front_filter6806; float3 reflection_filter6814;
    float packet_dot6719;
};
struct qcm_F586PostSH {
    uint issues; uint computed; float3 front7232; float3 back7236;
    float3 reflection7205; float probe_limit7212;
};
struct qcm_F586PostReflection {
    uint issues; uint computed; float3 radiance9699;
    qcm_SkinLightEnergy energy; float multiscatter7297;
};
struct qcm_F586PostReflectionPlan {
    uint issues;uint computed;bool h_required;float2 h_uv;
    float3 prefix7250;qcm_SkinLightEnergy energy;float ba_sum7264;
};
struct qcm_F586PostSingleGeometry { uint issues;uint computed;float3 signed_normal;float3 normal;float reciprocal; };
struct qcm_F586PostSingleVector { uint issues;uint computed;float3 value; };
qcm_SkinLightView qcm_f586_post_view(qcm_F586PGate gate, qcm_F586PostSurface surface, float3 away673, float3 negative674);
qcm_F586PostBasis qcm_f586_post_basis(qcm_F586PGate geometry, float3 raw_n, float4 raw_t, bool front_facing, qcm_F586PFrame frame);
qcm_F586PostNormal qcm_f586_post_normal(qcm_F586MResult source, qcm_F586PWord4 raw8, qcm_F586PostBasis basis, bool front_facing);
qcm_F586PostSurface qcm_f586_post_surface(qcm_F586MResult source, qcm_F586PWord4 raw8, qcm_F586PInstance instanced, qcm_F586PostNormal normal, qcm_F586POverlayPlan overlay, qcm_F586PClass classification, qcm_F586PWord scene24x, qcm_F586PAffine affine, qcm_F586PScalar selected2656);
qcm_F586PostEnvironment qcm_f586_post_environment(qcm_F586PostSurface surface, qcm_F586PWord features3866, qcm_F586PVec3 camera6, qcm_F586PFrame reconstructed);
qcm_F586PostVisibility qcm_f586_post_visibility(qcm_F586PScope scope, qcm_F586PostEnvironment environment, qcm_F586MResult source, qcm_F586PFrame reconstructed, qcm_F586PostSurface surface, qcm_F586PVec2 scene726, qcm_F586PWord scene724x);
qcm_F586PostAttenuation qcm_f586_post_attenuation(qcm_F586PostSurface surface, qcm_F586PostNormal normal, qcm_F586PostBasis basis, qcm_F586PScalar scene42y, qcm_F586PScalar selfvis_w76, qcm_F586PScalar scalar77, qcm_SkinLightView reflection, qcm_F586PScalar scene30_y, qcm_F586PWord scene30_w);
qcm_SkinLightMaterial qcm_f586_post_material(qcm_F586PWord4 raw8, qcm_F586PostSurface surface, qcm_F586PostEnvironment environment, qcm_F586PostAttenuation attenuation, qcm_SkinLightScalar filtered);
qcm_F586PostSH qcm_f586_post_sh(qcm_F586PostSurface surface, qcm_F586PostNormal normal, qcm_F586PostAttenuation attenuation, qcm_SkinLightView view, qcm_F586PostVisibility visibility, qcm_F586PostEnvironment environment, qcm_F586PVec4 red, qcm_F586PVec4 green, qcm_F586PVec4 blue, qcm_F586PScalar scene30_x, qcm_F586PWord scene30_w, qcm_F586PWord scene724_x, qcm_F586PScalar scene724_w);
qcm_F586PostReflectionPlan qcm_f586_post_reflection_plan(qcm_SkinLightMaterial material, qcm_F586PostSH sh, float nv, bool sample_provided, float4 sample_rgba);
qcm_F586PostReflection qcm_f586_post_reflection_direct(qcm_SkinLightMaterial material, qcm_F586PostReflectionPlan plan, bool h_sample_provided, float3 h_rgb, qcm_F586PWord scene234_x, qcm_F586PScalar scene235_y, qcm_F586PVec4 scene384, qcm_F586PVec2 scene383_zw);
qcm_SkinLightAmbient qcm_f586_post_ambient_reflection(qcm_SkinLightMaterial material, float nv, qcm_SkinLightAmbientInputs input, qcm_F586PostReflection reflection);
qcm_F586PostSingleGeometry qcm_f586_post_single_geometry(qcm_F586PGate gate, float3 raw_n, bool front_facing);
qcm_F586PostSingleVector qcm_f586_post_single_selfvis(qcm_F586PGate gate, float3 value, bool front_facing);
qcm_F586PostVisibility qcm_f586_post_single_visibility(qcm_F586PGate gate, uint material_list172, uint features3866, float3 position, float slot711, float g5684, qcm_F586PVec2 scene726, qcm_F586PWord scene724x);
qcm_F586PostSH qcm_f586_post_single_sh(qcm_F586PGate gate, qcm_SkinLightMaterial material, qcm_F586PostSingleGeometry geometric, float3 selfvis0, bool front_facing, float3 position, qcm_SkinLightView view, uint features3866, uint material_list172, float2 scene726, float scene42y, float selfvis_w76, float scalar77, float g5684, float2 scene30xy, uint scene30w, uint scene724x, float4 red, float4 green, float4 blue);
// requires: qcm_skin_f586_prefix, qcm_skin_f586_multilayer, qcm_skin_f586_continuation, qcm_skin_surface
// Own f586 post-loop source/spec reference. No resource or stage declarations.
// Original PS f586a61011d8aaf14f882caaf8cf9cec6dbd96d5080f800984cc209e3a4e70cc;
// complete text 7510f68685cb6c42aa7777bbd515712c050cf6f99fb2d54f856e419a61f60cb2.
// Registered only with the successor material caller. Original fast/native
// execution remains unverified; origin1 is explicitly authored preview semantics.
// Source absence branches require their own qualified words, never file counts.







// F1024..1032 already evaluated this positive-length reciprocal in the caller.
// F7893..7900 consumes those same %673..678 values, not a second normalizer.
qcm_SkinLightView qcm_f586_post_view(qcm_F586PGate gate, qcm_F586PostSurface surface, float3 away673, float3 negative674) {
    qcm_SkinLightView r = (qcm_SkinLightView)0;r.issues=surface.issues|qcm_f586p_gate(gate);
    if (surface.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite3(away673)||!qcm_f586p_finite3(negative674)) {r.issues=qcm_skin_lighting_issue_nonfinite;return r;}
    r.away=away673;r.nv_raw=dot(surface.world_normal,negative674);
    precise float projection = dot(away673,surface.world_normal);precise float twice = projection*2.0;
    precise float3 product = twice*surface.world_normal;r.reflection=away673-product;
    if (!qcm_f586p_finite(r.nv_raw)||!qcm_f586p_finite(projection)||!qcm_f586p_finite(twice)||
        !qcm_f586p_finite3(product)||!qcm_f586p_finite3(r.reflection)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    r.nv=clamp(r.nv_raw,0.0,1.0);return r;
}

// F520..535: RAW_NORMAL97..99 and TANGENT93..96 share the caller's labelled
// preview frame. SELFVIS245 is transported from the already evaluated original
// F538..561 producer in qcm_f586p_frame; it is not normalized a second time.
qcm_F586PostBasis qcm_f586_post_basis(qcm_F586PGate geometry, float3 raw_n, float4 raw_t, bool front_facing, qcm_F586PFrame frame) {
    qcm_F586PostBasis r = (qcm_F586PostBasis)0;
    r.issues=qcm_f586p_gate(geometry)|frame.issues;
    if (frame.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite3(raw_n)||!qcm_f586p_finite4(raw_t)||!qcm_f586p_finite3(frame.selfvis245)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v210 = select(front_facing, 1.0, -1.0);
    r.signed_normal=raw_n*v210;r.tangent=raw_t.xyz;
    precise float v214 = raw_n.y*raw_t.z;precise float v215 = raw_n.z*raw_t.y;precise float v216 = v214-v215;
    precise float v217 = raw_n.z*raw_t.x;precise float v218 = raw_n.x*raw_t.z;precise float v219 = v217-v218;
    precise float v220 = raw_n.x*raw_t.y;precise float v221 = raw_n.y*raw_t.x;precise float v222 = v220-v221;
    r.bitangent=float3(v216, v219, v222)*raw_t.w;
    if (!qcm_f586p_finite3(r.signed_normal)||!qcm_f586p_finite3(r.bitangent)||
        !qcm_f586p_finite(v214)||!qcm_f586p_finite(v215)||
        !qcm_f586p_finite(v216)||!qcm_f586p_finite(v217)||!qcm_f586p_finite(v218)||
        !qcm_f586p_finite(v219)||!qcm_f586p_finite(v220)||!qcm_f586p_finite(v221)||
        !qcm_f586p_finite(v222)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.selfvis=frame.selfvis245;
    r.computed=1u;return r;
}

// F3582..3620, then F7584..7588. Material N and normalized signed geometric N
// are separate outputs. This function performs each original norm only once.
qcm_F586PostNormal qcm_f586_post_normal(qcm_F586MResult source, qcm_F586PWord4 raw8, qcm_F586PostBasis basis, bool front_facing) {
    qcm_F586PostNormal r = (qcm_F586PostNormal)0;r.issues=source.issues|basis.issues|qcm_f586p_gate(raw8.gate);
    if (source.computed!=1u||basis.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    precise float2 xy = source.carry.normal_xy;
    if (!qcm_f586m_finite2(xy)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v2819 = dot(xy,xy);precise float v2820 = v2819*asfloat(0x3f19999au);precise float v2821 = 1.0-v2820;
    precise float v2822 = dot(float3(xy, v2821),float3(xy, v2821));
    if (!qcm_f586p_finite(v2819)||!qcm_f586p_finite(v2820)||!qcm_f586p_finite(v2821)||!qcm_f586p_finite(v2822)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (v2822<=0.0) {r.issues=qcm_f586p_domain;return r;}
    precise float v2823 = rsqrt(v2822);r.local=float3(v2823*xy.x, v2823*xy.y, v2821*v2823);
    precise float v2831 = select(!front_facing&&(raw8.value.y&4096u)!=0u, -1.0, 1.0);
    precise float3 tangent = v2831*basis.tangent;precise float3 bitangent = v2831*basis.bitangent;
    precise float3 normal_term = r.local.z*basis.signed_normal;
    precise float3 tangent_term = r.local.x*tangent;precise float3 first = tangent_term+normal_term;
    precise float3 bitangent_term = r.local.y*bitangent;precise float3 world_source = first+bitangent_term;
    precise float v2853 = dot(world_source,world_source);
    if (!qcm_f586p_finite(v2823)||!qcm_f586p_finite3(r.local)||!qcm_f586p_finite3(tangent)||
        !qcm_f586p_finite3(bitangent)||!qcm_f586p_finite3(normal_term)||!qcm_f586p_finite3(tangent_term)||
        !qcm_f586p_finite3(first)||!qcm_f586p_finite3(bitangent_term)||!qcm_f586p_finite3(world_source)||!qcm_f586p_finite(v2853)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (v2853<=0.0) {r.issues=qcm_f586p_domain;return r;}
    precise float v2854 = rsqrt(v2853);r.world=world_source*v2854;
    precise float v6377 = dot(basis.signed_normal,basis.signed_normal);
    if (!qcm_f586p_finite(v6377)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (v6377<=0.0) {r.issues=qcm_f586p_domain;return r;}
    precise float v6378 = rsqrt(v6377);r.geometric_reciprocal=v6378;r.geometric=v6378*basis.signed_normal;
    if (!qcm_f586p_finite(v2854)||!qcm_f586p_finite(v6378)||!qcm_f586p_finite3(r.world)||!qcm_f586p_finite3(r.geometric)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.computed=1u;return r;
}

// F4581..4745 in the actual no-grid branch. The bit31 +104 sample is distinct
// from R5(+112); selected raw profiles prove bit31 clear. Other profiles fail.
// Independent class607/scene24x selectors remain real source decisions.
qcm_F586PostSurface qcm_f586_post_surface(qcm_F586MResult source, qcm_F586PWord4 raw8, qcm_F586PInstance instanced, qcm_F586PostNormal normal, qcm_F586POverlayPlan overlay, qcm_F586PClass classification, qcm_F586PWord scene24x, qcm_F586PAffine affine, qcm_F586PScalar selected2656) {
    qcm_F586PostSurface r = (qcm_F586PostSurface)0;
    r.issues=source.issues|instanced.issues|normal.issues|overlay.issues|classification.issues|
        affine.issues|qcm_f586p_gate(raw8.gate)|qcm_f586p_gate(scene24x.gate)|qcm_f586p_gate(selected2656.gate);
    if (source.computed!=1u||instanced.computed!=1u||normal.computed!=1u||overlay.computed!=1u||classification.computed!=1u||affine.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    if (raw8.gate.origin!=2u) {r.issues=qcm_f586p_qualification;return r;}
    if (overlay.needs_grid||(raw8.value.x&0x80000000u)!=0u||(raw8.value.y&1u)!=0u) {r.issues=qcm_f586p_unsupported;return r;}
    r.carry=source.carry;r.carry.colour=instanced.color2799;r.carry.emission=instanced.emission2816;
    r.world_normal=normal.world;r.affine2725=affine.scalar2725;r.affine2726=affine.weight2726;r.selected2656=selected2656.value;
    precise float3 c = r.carry.colour;precise float s = r.carry.s;
    if (!qcm_f586p_finite3(c)||!qcm_f586p_finite(s)||!qcm_f586p_finite(r.carry.g)||
        !qcm_f586p_finite3(r.carry.mfp)||!qcm_f586p_finite3(r.carry.transmission)||
        !qcm_f586p_finite(r.carry.thickness)||!qcm_f586p_finite(r.selected2656)) {r.issues=qcm_f586p_nonfinite;return r;}
    qcm_skin_DiffuseF0Node surface_node = qcm_skin_diffuse_f0_node(c,s);
    precise float v3743 = surface_node.shifted_s;
    if (!qcm_f586p_finite(v3743)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v3745 = surface_node.rgb_weight;
    precise float v3746 = surface_node.scalar_f0;precise float v3747 = surface_node.remaining_weight;
    if (!qcm_f586p_finite(v3745)||!qcm_f586p_finite(v3746)||!qcm_f586p_finite(v3747)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float3 v3749 = surface_node.diffuse_source;
    precise float3 v3755 = surface_node.rgb_f0;precise float3 v3758 = surface_node.f0_source;
    if (!qcm_f586p_finite3(v3749)||!qcm_f586p_finite3(v3755)||!qcm_f586p_finite3(v3758)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float3 diffuse = surface_node.diffuse;r.f0=surface_node.f0;
    precise float v3764 = clamp(r.carry.g,0.0,1.0);
    qcm_F586cMfp mfp = qcm_f586c_mfp(true,raw8.value.x,diffuse,r.carry.mfp);
    if (mfp.issues!=0u) {
        r.issues=select((mfp.issues&qcm_skin_lighting_issue_nonfinite)!=0u, qcm_f586p_nonfinite, qcm_f586p_domain);return r;
    }
    r.transmission=r.carry.transmission;
    if ((raw8.value.y&4194304u)==0u) {
        precise float3 v3793 = diffuse+((float3)(asfloat(0xbea8f5c3u)));
        precise float3 v3796 = v3793*v3793;precise float3 v3799 = v3796*v3796;precise float3 v3800 = v3799*100.0;
        precise float3 v3805 = v3800+((float3)(3.5));
        precise float3 v3808 = max(mfp.value,((float3)(asfloat(0x38800000u))));precise float3 v3811 = v3805/v3808;
        precise float v3814 = r.carry.thickness*asfloat(0xbfb8aa3bu);
        precise float3 v3815 = v3811*v3814;precise float v3818 = r.carry.thickness*asfloat(0xbef6384fu);
        precise float3 v3819 = v3811*v3818;
        if (!qcm_f586p_finite3(v3793)||!qcm_f586p_finite3(v3796)||!qcm_f586p_finite3(v3799)||
            !qcm_f586p_finite3(v3800)||!qcm_f586p_finite3(v3805)||!qcm_f586p_finite3(v3808)||
            !qcm_f586p_finite3(v3811)||!qcm_f586p_finite(v3814)||!qcm_f586p_finite3(v3815)||
            !qcm_f586p_finite(v3818)||!qcm_f586p_finite3(v3819)) {r.issues=qcm_f586p_nonfinite;return r;}
        precise float3 first = exp2(v3815)*0.25;precise float3 second = exp2(v3819)*0.75;r.transmission=second+first;
        if (!qcm_f586p_finite3(first)||!qcm_f586p_finite3(second)||!qcm_f586p_finite3(r.transmission)) {r.issues=qcm_f586p_nonfinite;return r;}
    }
    r.class_weight2623=0.0;precise float v3841 = c.x+r.class_weight2623;
    precise float3 luma = float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u));
    precise float v3842 = dot(diffuse,luma);precise float v3858 = dot(mfp.value,luma);
    if (!qcm_f586p_finite(v3841)||!qcm_f586p_finite(v3842)||!qcm_f586p_finite(v3858)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.diffuse=select(classification.classified607, float3(v3841, v3842, 1.0), diffuse);
    if ((scene24x.value&16u)!=0u) {r.diffuse=max(diffuse,((float3)(v3841)));}
    r.mfp=select(classification.classified607, ((float3)(v3858)), mfp.value);
    r.ordinary_g=v3764*asfloat(0x3f4ccccdu);
    precise float v3863 = v3764*asfloat(0x3fbae148u);
    if (!qcm_f586p_finite(v3863)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.second_g=clamp(v3863,0.0,1.0);r.class_flags=classification.flags634;
    r.computed=1u;return r;
}

// F4746..4877: independent authored original t0[0] word. The bounded initial
// caller supports actual no-MS/no-field requests, not an invented dry switch.
// F4878..4884 camera6 additions execute even in this legal absence branch.
// The separate material_list172 sentinel is checked after mandatory derivatives.
qcm_F586PostEnvironment qcm_f586_post_environment(qcm_F586PostSurface surface, qcm_F586PWord features3866, qcm_F586PVec3 camera6, qcm_F586PFrame reconstructed) {
    qcm_F586PostEnvironment r = (qcm_F586PostEnvironment)0;r.issues=surface.issues|reconstructed.issues|
        qcm_f586p_gate(features3866.gate)|qcm_f586p_gate(camera6.gate);
    if (surface.computed!=1u||reconstructed.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    if ((features3866.value&229376u)!=0u||(features3866.value&237632u)!=0u) {r.issues=qcm_f586p_unsupported;return r;}
    if (!qcm_f586p_finite3(camera6.value)||!qcm_f586p_finite3(reconstructed.position281_283_285)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.flags3891=surface.class_flags;r.coverage3892=0.0;r.class3893=0u;
    r.wet3972=r.coverage3892;r.field3973=0u;r.height3974=64504u;
    r.relative3979=camera6.value+reconstructed.position281_283_285;
    if (!qcm_f586p_finite3(r.relative3979)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.computed=1u;return r;
}

// F6854..6881: scene726 remains an actual independently qualified source field.
// Active scene724 visibility requests are not replaced by an arbitrary result.
qcm_F586PostVisibility qcm_f586_post_visibility(qcm_F586PScope scope, qcm_F586PostEnvironment environment, qcm_F586MResult source, qcm_F586PFrame reconstructed, qcm_F586PostSurface surface, qcm_F586PVec2 scene726, qcm_F586PWord scene724x) {
    qcm_F586PostVisibility r = (qcm_F586PostVisibility)0;
    r.issues=scope.issues|environment.issues|source.issues|reconstructed.issues|surface.issues|
        qcm_f586p_gate(scene726.gate)|qcm_f586p_gate(scene724x.gate);
    if (scope.computed!=1u||environment.computed!=1u||source.computed!=1u||reconstructed.computed!=1u||surface.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    if (scope.material_list172!=65535u) {r.issues=qcm_f586p_unsupported;return r;}
    if (environment.wet3972!=0.0) {r.issues=qcm_f586p_unsupported;return r;}
    if (!qcm_f586p_finite2(scene726.value)||!qcm_f586p_finite(source.carry.slot711)||!qcm_f586p_finite(surface.ordinary_g)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (scene726.value.x>0.0) {
        precise float3 p = reconstructed.position281_283_285;
        precise float v5704 = p.x*p.x;precise float v5705 = p.y*p.y;precise float v5706 = v5704+v5705;
        precise float v5707 = p.z*p.z;precise float v5708 = v5706+v5707;
        if (!qcm_f586p_finite(v5704)||!qcm_f586p_finite(v5705)||!qcm_f586p_finite(v5706)||!qcm_f586p_finite(v5707)||!qcm_f586p_finite(v5708)) {r.issues=qcm_f586p_nonfinite;return r;}
        if (v5708<0.0) {r.issues=qcm_f586p_domain;return r;}
        precise float v5709 = sqrt(v5708);precise float v5710 = v5709-scene726.value.x;
        precise float v5712 = max(scene726.value.y,asfloat(0x3727c5acu));precise float v5713 = v5710/v5712;
        if (!qcm_f586p_finite(v5709)||!qcm_f586p_finite(v5710)||!qcm_f586p_finite(v5712)||!qcm_f586p_finite(v5713)) {r.issues=qcm_f586p_nonfinite;return r;}
        r.fade5716=clamp(v5713,0.0,1.0);
    }
    precise float v5717 = 1.0-r.fade5716;r.weight5718=v5717*source.carry.slot711;
    if (!qcm_f586p_finite(v5717)||!qcm_f586p_finite(r.weight5718)) {r.issues=qcm_f586p_nonfinite;return r;}
    bool v5721 = scene724x.value!=0u;bool v5722 = r.weight5718>0.0;bool v5723 = v5721&&v5722;
    // Original F6882..6884 execute on both original visibility predecessors.
    // In this caller no-grid/no-wet domain, %5684 is surface.ordinary_g.
    precise float v5724 = 1.0-surface.ordinary_g;
    precise float v5725 = max(v5724,asfloat(0x3cf5c28fu));
    precise float v5726 = v5725*v5725;
    if (!qcm_f586p_finite(v5724)||!qcm_f586p_finite(v5725)||!qcm_f586p_finite(v5726)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (v5723) {r.issues=qcm_f586p_unsupported;return r;}
    r.visibility6376=1.0;r.computed=1u;return r;
}

// F7626..7634/F7714..7721/F7755..7973/F7985..7998, selected scene42.y<1.
// No native packet7/6 request occurs in this explicit domain. SELFVIS attenuation
// and the lower-occlusion branch are still computed, not hidden by an irradiance cut.
qcm_F586PostAttenuation qcm_f586_post_attenuation(qcm_F586PostSurface surface, qcm_F586PostNormal normal, qcm_F586PostBasis basis, qcm_F586PScalar scene42y, qcm_F586PScalar selfvis_w76, qcm_F586PScalar scalar77, qcm_SkinLightView reflection, qcm_F586PScalar scene30_y, qcm_F586PWord scene30_w) {
    qcm_F586PostAttenuation r = (qcm_F586PostAttenuation)0;
    r.issues=surface.issues|normal.issues|basis.issues|qcm_f586p_gate(scene42y.gate)|
        qcm_f586p_gate(selfvis_w76.gate)|qcm_f586p_gate(scalar77.gate)|reflection.issues|
        qcm_f586p_gate(scene30_y.gate)|qcm_f586p_gate(scene30_w.gate);
    if (surface.computed!=1u||normal.computed!=1u||basis.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite(scene42y.value)||!qcm_f586p_finite(selfvis_w76.value)||!qcm_f586p_finite(scalar77.value)||!qcm_f586p_finite(surface.carry.o)||!qcm_f586p_finite(scene30_y.value)||!qcm_f586p_finite3(reflection.reflection)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (!(scene42y.value<1.0)) {r.issues=qcm_f586p_unsupported;return r;}
    precise float3 n = normal.geometric;precise float v6419 = dot(n,((float3)(0.0)));precise float v6420 = v6419+2.0;
    // F7628..7630 repeats the products of the existing reciprocal; do not
    // call the normalizer again or silently replace the source arithmetic.
    precise float3 v6421 = normal.geometric_reciprocal*basis.signed_normal;
    precise float v6496 = 1.0;precise float v6497 = 0.0;precise float3 v6498 = ((float3)(0.0));
    precise float v6532 = 1.0-selfvis_w76.value;precise float v6533 = v6532*2.0;
    precise float v6534 = selfvis_w76.value*selfvis_w76.value;precise float v6535 = 1.0-v6534;
    precise float v6536 = v6533*scalar77.value;precise float v6537 = v6535*scalar77.value;
    precise float3 v6538 = basis.selfvis*v6537;precise float v6541 = dot(v6538,n);
    if (!qcm_f586p_finite(v6419)||!qcm_f586p_finite(v6420)||!qcm_f586p_finite(v6532)||
        !qcm_f586p_finite(v6533)||!qcm_f586p_finite(v6534)||!qcm_f586p_finite(v6535)||
        !qcm_f586p_finite(v6536)||!qcm_f586p_finite(v6537)||!qcm_f586p_finite3(v6538)||!qcm_f586p_finite(v6541)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v6542 = clamp(v6541,0.0,1.0);precise float v6543 = min(v6496,v6542);
    precise float v6544 = v6420-v6536;precise float3 v6545 = v6421-v6538;
    precise float v6548 = v6544+v6497;precise float3 v6549 = v6545+v6498;
    precise float v6552 = 1.0-v6543;precise float v6553 = 2.0-v6496;precise float v6554 = v6553-v6542;
    if (!qcm_f586p_finite(v6544)||!qcm_f586p_finite3(v6545)||!qcm_f586p_finite(v6548)||
        !qcm_f586p_finite3(v6549)||!qcm_f586p_finite(v6552)||!qcm_f586p_finite(v6553)||!qcm_f586p_finite(v6554)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (v6554==0.0) {r.issues=qcm_f586p_domain;return r;}
    precise float v6555 = v6552/v6554;
    if (!qcm_f586p_finite(v6555)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v6556 = clamp(v6555,0.0,1.0);precise float v6557 = v6556*v6548;precise float3 v6558 = v6556*v6549;
    precise float v6561 = v6420-v6557;precise float3 v6562 = v6421-v6558;
    precise float v6565 = dot(n,v6562);precise float v6566 = v6561*2.0;precise float v6567 = v6565*3.0;
    r.packet6568=v6566-v6567;precise float v6569 = v6565*6.0;precise float v6570 = v6561*3.0;precise float v6571 = v6569-v6570;
    precise float3 v6572 = v6571*n;precise float3 v6575 = v6565*n;precise float3 v6578 = v6562-v6575;
    precise float3 v6581 = v6578*1.5;r.packet6584=v6572+v6581;
    precise float v6667 = dot(n,r.packet6584);r.limited_occlusion6668=min(surface.carry.o,v6543);
    if (!qcm_f586p_finite(v6557)||!qcm_f586p_finite3(v6558)||!qcm_f586p_finite(v6561)||
        !qcm_f586p_finite3(v6562)||!qcm_f586p_finite(v6565)||!qcm_f586p_finite(v6566)||
        !qcm_f586p_finite(v6567)||!qcm_f586p_finite(r.packet6568)||!qcm_f586p_finite(v6569)||
        !qcm_f586p_finite(v6570)||!qcm_f586p_finite(v6571)||!qcm_f586p_finite3(v6572)||
        !qcm_f586p_finite3(v6575)||!qcm_f586p_finite3(v6578)||!qcm_f586p_finite3(v6581)||
        !qcm_f586p_finite3(r.packet6584)||!qcm_f586p_finite(v6667)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.packet6715=r.packet6568;r.packet6716=r.packet6584;
    if (surface.carry.o<v6543) {
        precise float v6671 = v6667*asfloat(0x3f2aaaabu);
        precise float v6674 = (r.packet6584.z-v6667*n.z)*asfloat(0x3f2aaaabu);
        precise float v6677 = (r.packet6584.y-v6667*n.y)*asfloat(0x3f2aaaabu);
        precise float v6680 = (r.packet6584.x-v6667*n.x)*asfloat(0x3f2aaaabu);
        precise float v6681 = surface.carry.o-v6543;precise float v6682 = r.packet6568+v6681;precise float v6683 = v6682*2.0;
        precise float v6684 = v6667+v6683;precise float v6685 = v6682+v6671;
        precise float3 v6686 = v6685*n;precise float3 v6687 = v6686+float3(v6680, v6677, v6674);
        precise float v6692 = dot(n,v6687);precise float v6693 = v6684*2.0;precise float v6694 = v6692*3.0;
        r.packet6715=v6693-v6694;precise float v6696 = v6692*6.0;precise float v6697 = v6684*3.0;precise float v6698 = v6696-v6697;
        precise float3 v6699 = v6698*n;precise float3 v6702 = v6692*n;precise float3 v6705 = v6687-v6702;
        precise float3 v6708 = v6705*1.5;r.packet6716=v6699+v6708;
        if (!qcm_f586p_finite(v6671)||!qcm_f586p_finite(v6674)||!qcm_f586p_finite(v6677)||
            !qcm_f586p_finite(v6680)||!qcm_f586p_finite(v6681)||!qcm_f586p_finite(v6682)||
            !qcm_f586p_finite(v6683)||!qcm_f586p_finite(v6684)||!qcm_f586p_finite(v6685)||
            !qcm_f586p_finite3(v6686)||!qcm_f586p_finite3(v6687)||!qcm_f586p_finite(v6692)||
            !qcm_f586p_finite(v6693)||!qcm_f586p_finite(v6694)||!qcm_f586p_finite(v6696)||
            !qcm_f586p_finite(v6697)||!qcm_f586p_finite(v6698)||!qcm_f586p_finite3(v6699)||
            !qcm_f586p_finite3(v6702)||!qcm_f586p_finite3(v6705)||!qcm_f586p_finite3(v6708)) {r.issues=qcm_f586p_nonfinite;return r;}
    }
    precise float v6719 = dot(r.packet6716,n);r.packet_dot6719=v6719;precise float v6720 = r.packet6715*0.5;
    precise float v6721 = v6719*asfloat(0x3e371555u);r.irradiance_bias6722=v6721+v6720;
    precise float v6723 = v6719*asfloat(0x3d838000u);precise float v6724 = v6723+v6720;
    precise float3 v6725 = v6724*n;precise float3 v6728 = r.packet6716*asfloat(0x3ed8eaabu);
    r.irradiance_direction6731=v6725+v6728;
    precise float v6734 = dot(r.irradiance_direction6731,surface.world_normal);precise float v6735 = r.irradiance_bias6722+v6734;
    precise float3 v6748 = max(surface.diffuse,surface.f0);precise float v6751 = v6719+r.packet6715;
    if (!qcm_f586p_finite(r.packet6715)||!qcm_f586p_finite3(r.packet6716)||!qcm_f586p_finite(v6719)||
        !qcm_f586p_finite(v6720)||!qcm_f586p_finite(v6721)||!qcm_f586p_finite(r.irradiance_bias6722)||
        !qcm_f586p_finite(v6723)||!qcm_f586p_finite(v6724)||!qcm_f586p_finite3(v6725)||
        !qcm_f586p_finite3(v6728)||!qcm_f586p_finite3(r.irradiance_direction6731)||
        !qcm_f586p_finite(v6734)||!qcm_f586p_finite(v6735)||!qcm_f586p_finite3(v6748)||!qcm_f586p_finite(v6751)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.mapped_visibility6736=clamp(v6735,0.0,1.0);r.bound6752=clamp(v6751,0.0,1.0);
    precise float3 v6753 = ((float3)(asfloat(0x3e3851ecu)))-v6748;
    precise float3 v6756 = r.bound6752*v6753;r.reflectance6759=v6756+v6748;
    if (!qcm_f586p_finite3(v6753)||!qcm_f586p_finite3(v6756)||!qcm_f586p_finite3(r.reflectance6759)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F7976..7984: original sub nsw(127,scene30.w), then wrapping shl23
    // and bitcast. No floating conversion or inferred scene word is used.
    int v6738 = asint(scene30_w.value);
    if (v6738 < -2147483520) {r.issues=qcm_f586p_domain;return r;}
    int v6741 = 127-v6738;uint v6742 = uint(v6741)<<23u;precise float v6743 = asfloat(v6742);
    precise float v6744 = v6743*scene30_y.value;r.scaled_packet6745=v6744*((float3)(0.0));
    if (!qcm_f586p_finite(v6743)||!qcm_f586p_finite(v6744)||!qcm_f586p_finite3(r.scaled_packet6745)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8010..8078. scene42.y<1 implies the original <3 branch, but its
    // front/reflection coefficients are still actually evaluated and retained.
    precise float v6764 = dot(surface.world_normal,n);precise float v6765 = v6764*0.5;precise float v6766 = v6765+0.5;
    precise float v6768 = dot(reflection.reflection,n);precise float v6769 = v6768*0.5;precise float v6770 = v6769+0.5;
    if (!qcm_f586p_finite(v6764)||!qcm_f586p_finite(v6765)||!qcm_f586p_finite(v6766)||!qcm_f586p_finite(v6768)||!qcm_f586p_finite(v6769)||!qcm_f586p_finite(v6770)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v6767 = clamp(v6766,0.0,1.0);precise float v6771 = clamp(v6770,0.0,1.0);
    precise float v6774 = -0.0-v6734;precise float v6775 = r.reflectance6759.z+r.limited_occlusion6668;precise float v6776 = v6775*r.reflectance6759.z;
    precise float v6777 = r.reflectance6759.y+r.limited_occlusion6668;precise float v6778 = v6777*r.reflectance6759.y;
    precise float v6779 = r.reflectance6759.x+r.limited_occlusion6668;precise float v6780 = v6779*r.reflectance6759.x;
    precise float v6781 = v6774-r.irradiance_bias6722;precise float v6782 = v6781+v6767;
    precise float v6787 = dot(r.irradiance_direction6731,reflection.reflection);
    precise float v6788 = v6771-r.irradiance_bias6722;precise float v6789 = v6788-v6787;
    if (!qcm_f586p_finite(v6774)||!qcm_f586p_finite(v6775)||!qcm_f586p_finite(v6776)||!qcm_f586p_finite(v6777)||!qcm_f586p_finite(v6778)||!qcm_f586p_finite(v6779)||!qcm_f586p_finite(v6780)||!qcm_f586p_finite(v6781)||!qcm_f586p_finite(v6782)||!qcm_f586p_finite(v6787)||!qcm_f586p_finite(v6788)||!qcm_f586p_finite(v6789)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v6783 = clamp(v6782,0.0,1.0);precise float v6784 = v6780*v6783;precise float v6785 = v6778*v6783;precise float v6786 = v6776*v6783;
    precise float v6790 = clamp(v6789,0.0,1.0);precise float3 v6791 = v6790*v6748;
    precise float v6801 = 1.0-v6767;precise float v6802 = clamp(v6801,0.0,1.0);precise float3 v6803 = v6802*v6748;
    r.front_filter6806=v6803+float3(v6784, v6785, v6786);
    precise float v6809 = 1.0-v6771;precise float v6810 = clamp(v6809,0.0,1.0);precise float3 v6811 = v6810*v6748;
    r.reflection_filter6814=v6811+v6791;
    if (!qcm_f586p_finite(v6784)||!qcm_f586p_finite(v6785)||!qcm_f586p_finite(v6786)||!qcm_f586p_finite3(v6791)||!qcm_f586p_finite(v6801)||!qcm_f586p_finite3(v6803)||!qcm_f586p_finite3(r.front_filter6806)||!qcm_f586p_finite(v6809)||!qcm_f586p_finite3(v6811)||!qcm_f586p_finite3(r.reflection_filter6814)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.computed=1u;return r;
}

// Own post-loop qualification after actual producers and coarse derivatives.
// The old9 and four single-Side17 matchers/constructors are unchanged. This
// constructor does not accept editable completed material attributes: all fields
// below are outputs of the original local/fold/post-loop producers above.
// Ordinary class, zero film and zero extra are a declared initial lighting domain;
// unsupported original requests retain failure rather than a substituted result.
qcm_SkinLightMaterial qcm_f586_post_material(qcm_F586PWord4 raw8, qcm_F586PostSurface surface, qcm_F586PostEnvironment environment, qcm_F586PostAttenuation attenuation, qcm_SkinLightScalar filtered) {
    qcm_SkinLightMaterial r = (qcm_SkinLightMaterial)0;
    uint gate_issue = qcm_f586p_gate(raw8.gate)|surface.issues|environment.issues|attenuation.issues;
    r.issues=gate_issue;
    if (surface.computed!=1u||environment.computed!=1u||attenuation.computed!=1u) {r.issues|=qcm_skin_lighting_issue_missing_input;}
    if (r.issues!=0u) {return r;}
    r.issues=filtered.issues;
    if (r.issues!=0u) {return r;}
    if (raw8.gate.origin!=2u||(environment.flags3891&1u)!=0u) {
        r.issues=qcm_skin_lighting_issue_classification;return r;
    }
    qcm_F586MCarry q = surface.carry;
    if (q.film!=0.0||q.extra!=0.0) {
        r.issues=qcm_skin_lighting_issue_material_branch;return r;
    }
    if (!qcm_f586p_finite3(surface.diffuse)||!qcm_f586p_finite3(surface.f0)||
        !qcm_f586p_finite3(surface.world_normal)||!qcm_f586p_finite3(surface.transmission)||
        !qcm_f586p_finite3(q.emission)||!qcm_f586p_finite(q.slot701)||
        !qcm_f586p_finite(q.execution17)||!qcm_f586p_finite(q.h_amount)||
        !qcm_f586p_finite(q.h_material)||!qcm_f586p_finite3(q.h_rgb)||
        !qcm_f586p_finite(attenuation.limited_occlusion6668)||!qcm_f586p_finite(filtered.value)||
        !qcm_f586p_finite(surface.second_g)) {r.issues=qcm_skin_lighting_issue_nonfinite;return r;}
    // These are explicit downstream lighting/UNORM/sqrt consumer domains, not
    // clamps added to the original surface producer or claims about every input.
    if (any(surface.diffuse<((float3)(0.0)))||any(surface.diffuse>((float3)(1.0)))||
        any(surface.f0<((float3)(0.0)))||any(surface.f0>((float3)(1.0)))||
        q.slot701<0.0||q.slot701>1.0||attenuation.limited_occlusion6668<0.0||
        attenuation.limited_occlusion6668>1.0||filtered.value<=0.0||
        surface.second_g<0.0||surface.second_g>1.0||q.h_amount<0.0||q.h_amount>1.0||
        q.h_material<0.0||q.h_material>1.0) {r.issues=qcm_skin_lighting_issue_range;return r;}
    r.raw_r8=raw8.value;r.runtime_flags=environment.flags3891;
    r.diffuse=surface.diffuse;r.f0=surface.f0;r.normal=surface.world_normal;
    r.occlusion=attenuation.limited_occlusion6668;r.coverage=q.slot701;
    r.roughness_filtered=filtered.value;r.smoothness_second=surface.second_g;
    r.back_transmission=surface.transmission;r.emission=q.emission;
    r.aux_diffuse=q.execution17;r.extra_diffuse=q.extra;r.film_amount=q.film;
    r.h_amount=q.h_amount;r.h_material=q.h_material;r.h_rgb=q.h_rgb;
    return r;
}


// F8104..8487, ordinary-classification/scene42.y<1 source reference.
// Primitive SH_RED/GREEN/BLUE coefficients are explicit authored PS-semantic
// endpoints, not finished irradiance or recovered original VS/spatial probes.
// Existing attenuation computed the exact packet/filters; do not recompute them.

qcm_F586PostSH qcm_f586_post_sh(qcm_F586PostSurface surface, qcm_F586PostNormal normal, qcm_F586PostAttenuation attenuation, qcm_SkinLightView view, qcm_F586PostVisibility visibility, qcm_F586PostEnvironment environment, qcm_F586PVec4 red, qcm_F586PVec4 green, qcm_F586PVec4 blue, qcm_F586PScalar scene30_x, qcm_F586PWord scene30_w, qcm_F586PWord scene724_x, qcm_F586PScalar scene724_w) {
    qcm_F586PostSH r = (qcm_F586PostSH)0;
    r.issues=surface.issues|normal.issues|attenuation.issues|view.issues|visibility.issues|environment.issues|
        qcm_f586p_gate(red.gate)|qcm_f586p_gate(green.gate)|qcm_f586p_gate(blue.gate)|
        qcm_f586p_gate(scene30_x.gate)|qcm_f586p_gate(scene30_w.gate)|qcm_f586p_gate(scene724_x.gate);
    if (surface.computed!=1u||normal.computed!=1u||attenuation.computed!=1u||visibility.computed!=1u||environment.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    if (red.gate.origin!=1u||green.gate.origin!=1u||blue.gate.origin!=1u) {
        r.issues=qcm_f586p_unsupported;return r;
    }
    if ((environment.flags3891&1u)!=0u) {r.issues=qcm_f586p_unsupported;return r;}
    if (!qcm_f586p_finite4(red.value)||!qcm_f586p_finite4(green.value)||!qcm_f586p_finite4(blue.value)||
        !qcm_f586p_finite(scene30_x.value)||!qcm_f586p_finite(attenuation.packet_dot6719)||
        !qcm_f586p_finite(attenuation.packet6715)||!qcm_f586p_finite3(attenuation.packet6716)||!qcm_f586p_finite3(normal.geometric)||
        !qcm_f586p_finite3(surface.world_normal)||!qcm_f586p_finite3(view.reflection)||
        !qcm_f586p_finite3(attenuation.front_filter6806)||!qcm_f586p_finite3(attenuation.reflection_filter6814)||
        !qcm_f586p_finite(visibility.visibility6376)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v227 = abs(red.value.x);precise float v85 = green.value.x;precise float v81 = blue.value.x;
    precise float v90 = red.value.y;precise float v91 = red.value.z;precise float v92 = red.value.w;
    precise float v86 = green.value.y;precise float v87 = green.value.z;precise float v88 = green.value.w;
    precise float v82 = blue.value.y;precise float v83 = blue.value.z;precise float v84 = blue.value.w;
    precise float v6379 = normal.geometric.x;precise float v6380 = normal.geometric.y;precise float v6381 = normal.geometric.z;
    precise float v6715 = attenuation.packet6715;precise float v6719 = attenuation.packet_dot6719;
    precise float v6716 = attenuation.packet6716.x;precise float v6717 = attenuation.packet6716.y;precise float v6718 = attenuation.packet6716.z;
    precise float v5678 = surface.world_normal.x;precise float v5679 = surface.world_normal.y;precise float v5680 = surface.world_normal.z;
    precise float v6664 = view.reflection.x;precise float v6665 = view.reflection.y;precise float v6666 = view.reflection.z;
    precise float v6806 = attenuation.front_filter6806.x;precise float v6807 = attenuation.front_filter6806.y;precise float v6808 = attenuation.front_filter6806.z;
    precise float v6814 = attenuation.reflection_filter6814.x;precise float v6815 = attenuation.reflection_filter6814.y;precise float v6816 = attenuation.reflection_filter6814.z;
    // Original F8098..8103 phis: scene42.y<1 implies the <3 predecessor.
    precise float v6853 = 0.0;precise float v6854 = 0.0;precise float v6855 = 0.0;
    precise float v6856 = 0.0;precise float v6857 = 0.0;precise float v6858 = 0.0;
    // F8104 %6859
    float v6859 = dot(float3(v227, v85, v81),float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (!qcm_f586p_finite(v6859)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8105 %6860
    if (v227==0.0) {r.issues=qcm_f586p_domain;return r;}
    float v6860 = asfloat(0x3f13cd3au) / v227;
    if (!qcm_f586p_finite(v6860)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8106 %6861
    if (v85==0.0) {r.issues=qcm_f586p_domain;return r;}
    float v6861 = asfloat(0x3f13cd3au) / v85;
    if (!qcm_f586p_finite(v6861)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8107 %6862
    if (v81==0.0) {r.issues=qcm_f586p_domain;return r;}
    float v6862 = asfloat(0x3f13cd3au) / v81;
    if (!qcm_f586p_finite(v6862)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8108 %6863
    float v6863 = v6860 * v90;
    if (!qcm_f586p_finite(v6863)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8109 %6864
    float v6864 = v6860 * v91;
    if (!qcm_f586p_finite(v6864)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8110 %6865
    float v6865 = v6860 * v92;
    if (!qcm_f586p_finite(v6865)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8111 %6866
    float v6866 = v6861 * v86;
    if (!qcm_f586p_finite(v6866)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8112 %6867
    float v6867 = v6861 * v87;
    if (!qcm_f586p_finite(v6867)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8113 %6868
    float v6868 = v6861 * v88;
    if (!qcm_f586p_finite(v6868)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8114 %6869
    float v6869 = v6862 * v82;
    if (!qcm_f586p_finite(v6869)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8115 %6870
    float v6870 = v6862 * v83;
    if (!qcm_f586p_finite(v6870)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8116 %6871
    float v6871 = v6862 * v84;
    if (!qcm_f586p_finite(v6871)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8117 %6872
    float v6872 = max(v6863, -1.0);
    if (!qcm_f586p_finite(v6872)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8118 %6873
    float v6873 = max(v6864, -1.0);
    if (!qcm_f586p_finite(v6873)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8119 %6874
    float v6874 = max(v6865, -1.0);
    if (!qcm_f586p_finite(v6874)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8120 %6875
    float v6875 = min(v6872, 1.0);
    if (!qcm_f586p_finite(v6875)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8121 %6876
    float v6876 = min(v6873, 1.0);
    if (!qcm_f586p_finite(v6876)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8122 %6877
    float v6877 = min(v6874, 1.0);
    if (!qcm_f586p_finite(v6877)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8123 %6878
    float v6878 = max(v6866, -1.0);
    if (!qcm_f586p_finite(v6878)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8124 %6879
    float v6879 = max(v6867, -1.0);
    if (!qcm_f586p_finite(v6879)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8125 %6880
    float v6880 = max(v6868, -1.0);
    if (!qcm_f586p_finite(v6880)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8126 %6881
    float v6881 = min(v6878, 1.0);
    if (!qcm_f586p_finite(v6881)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8127 %6882
    float v6882 = min(v6879, 1.0);
    if (!qcm_f586p_finite(v6882)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8128 %6883
    float v6883 = min(v6880, 1.0);
    if (!qcm_f586p_finite(v6883)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8129 %6884
    float v6884 = max(v6869, -1.0);
    if (!qcm_f586p_finite(v6884)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8130 %6885
    float v6885 = max(v6870, -1.0);
    if (!qcm_f586p_finite(v6885)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8131 %6886
    float v6886 = max(v6871, -1.0);
    if (!qcm_f586p_finite(v6886)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8132 %6887
    float v6887 = min(v6884, 1.0);
    if (!qcm_f586p_finite(v6887)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8133 %6888
    float v6888 = min(v6885, 1.0);
    if (!qcm_f586p_finite(v6888)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8134 %6889
    float v6889 = min(v6886, 1.0);
    if (!qcm_f586p_finite(v6889)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8135 %6890
    float v6890 = -0.0 - v6877;
    if (!qcm_f586p_finite(v6890)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8136 %6891
    float v6891 = -0.0 - v6883;
    if (!qcm_f586p_finite(v6891)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8137 %6892
    float v6892 = -0.0 - v6889;
    if (!qcm_f586p_finite(v6892)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8138 %6893
    float v6893 = -0.0 - v6875;
    if (!qcm_f586p_finite(v6893)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8139 %6894
    float v6894 = -0.0 - v6881;
    if (!qcm_f586p_finite(v6894)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8140 %6895
    float v6895 = -0.0 - v6887;
    if (!qcm_f586p_finite(v6895)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8141 %6896
    float v6896 = v6379 * v6890;
    if (!qcm_f586p_finite(v6896)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8142 %6897
    float v6897 = v6379 * v6891;
    if (!qcm_f586p_finite(v6897)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8143 %6898
    float v6898 = v6379 * v6892;
    if (!qcm_f586p_finite(v6898)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8144 %6899
    float v6899 = v6380 * v6893;
    if (!qcm_f586p_finite(v6899)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8145 %6900
    float v6900 = v6380 * v6894;
    if (!qcm_f586p_finite(v6900)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8146 %6901
    float v6901 = v6380 * v6895;
    if (!qcm_f586p_finite(v6901)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8147 %6902
    float v6902 = v6876 * v6381;
    if (!qcm_f586p_finite(v6902)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8148 %6903
    float v6903 = v6882 * v6381;
    if (!qcm_f586p_finite(v6903)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8149 %6904
    float v6904 = v6888 * v6381;
    if (!qcm_f586p_finite(v6904)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8150 %6905
    float v6905 = v6902 + v6899;
    if (!qcm_f586p_finite(v6905)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8151 %6906
    float v6906 = v6905 + v6896;
    if (!qcm_f586p_finite(v6906)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8152 %6907
    float v6907 = v6903 + v6900;
    if (!qcm_f586p_finite(v6907)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8153 %6908
    float v6908 = v6907 + v6897;
    if (!qcm_f586p_finite(v6908)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8154 %6909
    float v6909 = v6904 + v6901;
    if (!qcm_f586p_finite(v6909)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8155 %6910
    float v6910 = v6909 + v6898;
    if (!qcm_f586p_finite(v6910)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8156 %6911
    float v6911 = v6906 * v6379;
    if (!qcm_f586p_finite(v6911)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8157 %6912
    float v6912 = v6908 * v6379;
    if (!qcm_f586p_finite(v6912)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8158 %6913
    float v6913 = v6910 * v6379;
    if (!qcm_f586p_finite(v6913)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8159 %6914
    float v6914 = v6890 - v6911;
    if (!qcm_f586p_finite(v6914)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8160 %6915
    float v6915 = v6891 - v6912;
    if (!qcm_f586p_finite(v6915)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8161 %6916
    float v6916 = v6892 - v6913;
    if (!qcm_f586p_finite(v6916)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8162 %6917
    float v6917 = v6906 * v6380;
    if (!qcm_f586p_finite(v6917)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8163 %6918
    float v6918 = v6908 * v6380;
    if (!qcm_f586p_finite(v6918)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8164 %6919
    float v6919 = v6910 * v6380;
    if (!qcm_f586p_finite(v6919)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8165 %6920
    float v6920 = v6893 - v6917;
    if (!qcm_f586p_finite(v6920)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8166 %6921
    float v6921 = v6894 - v6918;
    if (!qcm_f586p_finite(v6921)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8167 %6922
    float v6922 = v6895 - v6919;
    if (!qcm_f586p_finite(v6922)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8168 %6923
    float v6923 = v6906 * v6381;
    if (!qcm_f586p_finite(v6923)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8169 %6924
    float v6924 = v6908 * v6381;
    if (!qcm_f586p_finite(v6924)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8170 %6925
    float v6925 = v6910 * v6381;
    if (!qcm_f586p_finite(v6925)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8171 %6926
    float v6926 = v6876 - v6923;
    if (!qcm_f586p_finite(v6926)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8172 %6927
    float v6927 = v6882 - v6924;
    if (!qcm_f586p_finite(v6927)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8173 %6928
    float v6928 = v6888 - v6925;
    if (!qcm_f586p_finite(v6928)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8174 %6929
    float v6929 = v6715 * asfloat(0x3e106ebbu);
    if (!qcm_f586p_finite(v6929)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8175 %6930
    float v6930 = v6715 * asfloat(0x3e1af0c9u);
    if (!qcm_f586p_finite(v6930)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8176 %6931
    float v6931 = v6715 * asfloat(0x3d8d4ba1u);
    if (!qcm_f586p_finite(v6931)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8177 %6932
    float v6932 = v6715 * asfloat(0x3eb792bcu);
    if (!qcm_f586p_finite(v6932)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8178 %6933
    float v6933 = v6715 * asfloat(0x3f2686d9u);
    if (!qcm_f586p_finite(v6933)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8179 %6934
    float v6934 = v6715 * asfloat(0x3ed36511u);
    if (!qcm_f586p_finite(v6934)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8180 %6935
    float v6935 = v6715 * asfloat(0x3e6820d1u);
    if (!qcm_f586p_finite(v6935)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8181 %6936
    float v6936 = v6719 * asfloat(0x3d4e9661u);
    if (!qcm_f586p_finite(v6936)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8182 %6937
    float v6937 = v6936 + v6929;
    if (!qcm_f586p_finite(v6937)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8183 %6938
    float v6938 = v6719 * asfloat(0x3da27c92u);
    if (!qcm_f586p_finite(v6938)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8184 %6939
    float v6939 = v6938 + v6930;
    if (!qcm_f586p_finite(v6939)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8185 %6940
    float v6940 = v6719 * asfloat(0xba9635e3u);
    if (!qcm_f586p_finite(v6940)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8186 %6941
    float v6941 = v6940 - v6931;
    if (!qcm_f586p_finite(v6941)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8187 %6942
    float v6942 = v6719 * asfloat(0x3e14f230u);
    if (!qcm_f586p_finite(v6942)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8188 %6943
    float v6943 = v6942 + v6932;
    if (!qcm_f586p_finite(v6943)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8189 %6944
    float v6944 = v6719 * asfloat(0x3eb8c5acu);
    if (!qcm_f586p_finite(v6944)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8190 %6945
    float v6945 = v6944 + v6933;
    if (!qcm_f586p_finite(v6945)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8191 %6946
    float v6946 = v6719 * asfloat(0x3e0cee0bu);
    if (!qcm_f586p_finite(v6946)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8192 %6947
    float v6947 = v6946 + v6929;
    if (!qcm_f586p_finite(v6947)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8193 %6948
    float v6948 = v6719 * asfloat(0x3eb006f3u);
    if (!qcm_f586p_finite(v6948)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8194 %6949
    float v6949 = v6948 + v6934;
    if (!qcm_f586p_finite(v6949)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8195 %6950
    float v6950 = v6719 * asfloat(0x3e2d6b5cu);
    if (!qcm_f586p_finite(v6950)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8196 %6951
    float v6951 = v6950 + v6935;
    if (!qcm_f586p_finite(v6951)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8197 %6952
    float v6952 = v6906 * v6945;
    if (!qcm_f586p_finite(v6952)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8198 %6953
    float v6953 = v6908 * v6945;
    if (!qcm_f586p_finite(v6953)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8199 %6954
    float v6954 = v6910 * v6945;
    if (!qcm_f586p_finite(v6954)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8200 %6955
    float v6955 = v6952 + v6943;
    if (!qcm_f586p_finite(v6955)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8201 %6956
    float v6956 = v6953 + v6943;
    if (!qcm_f586p_finite(v6956)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8202 %6957
    float v6957 = v6954 + v6943;
    if (!qcm_f586p_finite(v6957)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8203 %6958
    float v6958 = v6955 * v6914;
    if (!qcm_f586p_finite(v6958)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8204 %6959
    float v6959 = v6956 * v6915;
    if (!qcm_f586p_finite(v6959)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8205 %6960
    float v6960 = v6957 * v6916;
    if (!qcm_f586p_finite(v6960)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8206 %6961
    float v6961 = v6955 * v6920;
    if (!qcm_f586p_finite(v6961)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8207 %6962
    float v6962 = v6956 * v6921;
    if (!qcm_f586p_finite(v6962)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8208 %6963
    float v6963 = v6957 * v6922;
    if (!qcm_f586p_finite(v6963)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8209 %6964
    float v6964 = v6955 * v6926;
    if (!qcm_f586p_finite(v6964)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8210 %6965
    float v6965 = v6956 * v6927;
    if (!qcm_f586p_finite(v6965)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8211 %6966
    float v6966 = v6957 * v6928;
    if (!qcm_f586p_finite(v6966)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8212 %6967
    float v6967 = v6719 * v6379;
    if (!qcm_f586p_finite(v6967)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8213 %6968
    float v6968 = v6719 * v6380;
    if (!qcm_f586p_finite(v6968)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8214 %6969
    float v6969 = v6719 * v6381;
    if (!qcm_f586p_finite(v6969)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8215 %6970
    float v6970 = v6716 - v6967;
    if (!qcm_f586p_finite(v6970)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8216 %6971
    float v6971 = v6717 - v6968;
    if (!qcm_f586p_finite(v6971)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8217 %6972
    float v6972 = v6718 - v6969;
    if (!qcm_f586p_finite(v6972)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8218 %6973
    float v6973 = v6914 * v6970;
    if (!qcm_f586p_finite(v6973)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8219 %6974
    float v6974 = v6915 * v6970;
    if (!qcm_f586p_finite(v6974)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8220 %6975
    float v6975 = v6916 * v6970;
    if (!qcm_f586p_finite(v6975)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8221 %6976
    float v6976 = v6920 * v6971;
    if (!qcm_f586p_finite(v6976)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8222 %6977
    float v6977 = v6921 * v6971;
    if (!qcm_f586p_finite(v6977)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8223 %6978
    float v6978 = v6922 * v6971;
    if (!qcm_f586p_finite(v6978)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8224 %6979
    float v6979 = v6973 + v6976;
    if (!qcm_f586p_finite(v6979)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8225 %6980
    float v6980 = v6974 + v6977;
    if (!qcm_f586p_finite(v6980)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8226 %6981
    float v6981 = v6975 + v6978;
    if (!qcm_f586p_finite(v6981)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8227 %6982
    float v6982 = v6926 * v6972;
    if (!qcm_f586p_finite(v6982)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8228 %6983
    float v6983 = v6927 * v6972;
    if (!qcm_f586p_finite(v6983)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8229 %6984
    float v6984 = v6928 * v6972;
    if (!qcm_f586p_finite(v6984)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8230 %6985
    float v6985 = v6979 + v6982;
    if (!qcm_f586p_finite(v6985)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8231 %6986
    float v6986 = v6980 + v6983;
    if (!qcm_f586p_finite(v6986)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8232 %6987
    float v6987 = v6981 + v6984;
    if (!qcm_f586p_finite(v6987)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8233 %6988
    float v6988 = v6906 * asfloat(0x3e69519cu);
    if (!qcm_f586p_finite(v6988)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8234 %6989
    float v6989 = v6908 * asfloat(0x3e69519cu);
    if (!qcm_f586p_finite(v6989)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8235 %6990
    float v6990 = v6910 * asfloat(0x3e69519cu);
    if (!qcm_f586p_finite(v6990)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8236 %6991
    float v6991 = v6988 + asfloat(0x3e3006f3u);
    if (!qcm_f586p_finite(v6991)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8237 %6992
    float v6992 = v6989 + asfloat(0x3e3006f3u);
    if (!qcm_f586p_finite(v6992)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8238 %6993
    float v6993 = v6990 + asfloat(0x3e3006f3u);
    if (!qcm_f586p_finite(v6993)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8239 %6994
    float v6994 = v6985 * v6991;
    if (!qcm_f586p_finite(v6994)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8240 %6995
    float v6995 = v6986 * v6992;
    if (!qcm_f586p_finite(v6995)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8241 %6996
    float v6996 = v6987 * v6993;
    if (!qcm_f586p_finite(v6996)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8242 %6997
    float v6997 = v6914 * v6914;
    if (!qcm_f586p_finite(v6997)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8243 %6998
    float v6998 = v6915 * v6915;
    if (!qcm_f586p_finite(v6998)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8244 %6999
    float v6999 = v6916 * v6916;
    if (!qcm_f586p_finite(v6999)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8245 %7000
    float v7000 = v6920 * v6920;
    if (!qcm_f586p_finite(v7000)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8246 %7001
    float v7001 = v6921 * v6921;
    if (!qcm_f586p_finite(v7001)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8247 %7002
    float v7002 = v6922 * v6922;
    if (!qcm_f586p_finite(v7002)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8248 %7003
    float v7003 = v6926 * v6926;
    if (!qcm_f586p_finite(v7003)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8249 %7004
    float v7004 = v6927 * v6927;
    if (!qcm_f586p_finite(v7004)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8250 %7005
    float v7005 = v6928 * v6928;
    if (!qcm_f586p_finite(v7005)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8251 %7006
    float v7006 = v6906 * v6906;
    if (!qcm_f586p_finite(v7006)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8252 %7007
    float v7007 = v7006 * 2.0;
    if (!qcm_f586p_finite(v7007)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8253 %7008
    float v7008 = v6908 * v6908;
    if (!qcm_f586p_finite(v7008)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8254 %7009
    float v7009 = v7008 * 2.0;
    if (!qcm_f586p_finite(v7009)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8255 %7010
    float v7010 = v6910 * v6910;
    if (!qcm_f586p_finite(v7010)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8256 %7011
    float v7011 = v7010 * 2.0;
    if (!qcm_f586p_finite(v7011)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8257 %7012
    float v7012 = v7007 - v7000;
    if (!qcm_f586p_finite(v7012)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8258 %7013
    float v7013 = v7012 - v6997;
    if (!qcm_f586p_finite(v7013)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8259 %7014
    float v7014 = v7013 - v7003;
    if (!qcm_f586p_finite(v7014)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8260 %7015
    float v7015 = v7009 - v7001;
    if (!qcm_f586p_finite(v7015)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8261 %7016
    float v7016 = v7015 - v6998;
    if (!qcm_f586p_finite(v7016)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8262 %7017
    float v7017 = v7016 - v7004;
    if (!qcm_f586p_finite(v7017)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8263 %7018
    float v7018 = v7011 - v7002;
    if (!qcm_f586p_finite(v7018)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8264 %7019
    float v7019 = v7018 - v6999;
    if (!qcm_f586p_finite(v7019)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8265 %7020
    float v7020 = v7019 - v7005;
    if (!qcm_f586p_finite(v7020)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8266 %7021
    float v7021 = v6906 * v6939;
    if (!qcm_f586p_finite(v7021)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8267 %7022
    float v7022 = v6908 * v6939;
    if (!qcm_f586p_finite(v7022)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8268 %7023
    float v7023 = v6910 * v6939;
    if (!qcm_f586p_finite(v7023)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8269 %7024
    float v7024 = v7014 * v6941;
    if (!qcm_f586p_finite(v7024)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8270 %7025
    float v7025 = v7017 * v6941;
    if (!qcm_f586p_finite(v7025)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8271 %7026
    float v7026 = v7020 * v6941;
    if (!qcm_f586p_finite(v7026)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8272 %7027
    float v7027 = v7021 + v6937;
    if (!qcm_f586p_finite(v7027)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8273 %7028
    float v7028 = v7027 + v6994;
    if (!qcm_f586p_finite(v7028)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8274 %7029
    float v7029 = v7028 + v7024;
    if (!qcm_f586p_finite(v7029)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8275 %7030
    float v7030 = v7022 + v6937;
    if (!qcm_f586p_finite(v7030)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8276 %7031
    float v7031 = v7030 + v6995;
    if (!qcm_f586p_finite(v7031)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8277 %7032
    float v7032 = v7031 + v7025;
    if (!qcm_f586p_finite(v7032)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8278 %7033
    float v7033 = v7023 + v6937;
    if (!qcm_f586p_finite(v7033)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8279 %7034
    float v7034 = v7033 + v6996;
    if (!qcm_f586p_finite(v7034)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8280 %7035
    float v7035 = v7034 + v7026;
    if (!qcm_f586p_finite(v7035)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8281 %7036
    float v7036 = v6906 * asfloat(0x3e8db599u);
    if (!qcm_f586p_finite(v7036)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8282 %7037
    float v7037 = v6908 * asfloat(0x3e8db599u);
    if (!qcm_f586p_finite(v7037)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8283 %7038
    float v7038 = v6910 * asfloat(0x3e8db599u);
    if (!qcm_f586p_finite(v7038)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8284 %7039
    float v7039 = v7036 + asfloat(0x3d227c92u);
    if (!qcm_f586p_finite(v7039)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8285 %7040
    float v7040 = v7037 + asfloat(0x3d227c92u);
    if (!qcm_f586p_finite(v7040)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8286 %7041
    float v7041 = v7038 + asfloat(0x3d227c92u);
    if (!qcm_f586p_finite(v7041)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8287 %7042
    float v7042 = v6985 * v7039;
    if (!qcm_f586p_finite(v7042)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8288 %7043
    float v7043 = v6986 * v7040;
    if (!qcm_f586p_finite(v7043)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8289 %7044
    float v7044 = v6987 * v7041;
    if (!qcm_f586p_finite(v7044)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8290 %7045
    float v7045 = v6906 * v6949;
    if (!qcm_f586p_finite(v7045)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8291 %7046
    float v7046 = v6908 * v6949;
    if (!qcm_f586p_finite(v7046)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8292 %7047
    float v7047 = v6910 * v6949;
    if (!qcm_f586p_finite(v7047)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8293 %7048
    float v7048 = v7014 * v6951;
    if (!qcm_f586p_finite(v7048)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8294 %7049
    float v7049 = v7017 * v6951;
    if (!qcm_f586p_finite(v7049)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8295 %7050
    float v7050 = v7020 * v6951;
    if (!qcm_f586p_finite(v7050)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8296 %7051
    float v7051 = v7045 + v6947;
    if (!qcm_f586p_finite(v7051)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8297 %7052
    float v7052 = v7051 + v7042;
    if (!qcm_f586p_finite(v7052)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8298 %7053
    float v7053 = v7052 + v7048;
    if (!qcm_f586p_finite(v7053)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8299 %7054
    float v7054 = v7046 + v6947;
    if (!qcm_f586p_finite(v7054)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8300 %7055
    float v7055 = v7054 + v7043;
    if (!qcm_f586p_finite(v7055)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8301 %7056
    float v7056 = v7055 + v7049;
    if (!qcm_f586p_finite(v7056)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8302 %7057
    float v7057 = v7047 + v6947;
    if (!qcm_f586p_finite(v7057)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8303 %7058
    float v7058 = v7057 + v7044;
    if (!qcm_f586p_finite(v7058)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8304 %7059
    float v7059 = v7058 + v7050;
    if (!qcm_f586p_finite(v7059)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8305 %7060
    float v7060 = v7053 * v6379;
    if (!qcm_f586p_finite(v7060)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8306 %7061
    float v7061 = v7056 * v6379;
    if (!qcm_f586p_finite(v7061)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8307 %7062
    float v7062 = v7059 * v6379;
    if (!qcm_f586p_finite(v7062)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8308 %7063
    float v7063 = v7053 * v6380;
    if (!qcm_f586p_finite(v7063)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8309 %7064
    float v7064 = v7056 * v6380;
    if (!qcm_f586p_finite(v7064)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8310 %7065
    float v7065 = v7059 * v6380;
    if (!qcm_f586p_finite(v7065)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8311 %7066
    float v7066 = v7053 * v6381;
    if (!qcm_f586p_finite(v7066)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8312 %7067
    float v7067 = v7056 * v6381;
    if (!qcm_f586p_finite(v7067)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8313 %7068
    float v7068 = v7059 * v6381;
    if (!qcm_f586p_finite(v7068)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8314 %7069
    float v7069 = v7053 + v7029;
    if (!qcm_f586p_finite(v7069)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8315 %7070
    float v7070 = v7056 + v7032;
    if (!qcm_f586p_finite(v7070)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8316 %7071
    float v7071 = v7059 + v7035;
    if (!qcm_f586p_finite(v7071)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8317 %7072
    float v7072 = v6939 + v6949;
    if (!qcm_f586p_finite(v7072)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8318 %7073
    float v7073 = v7072 * 2.0;
    if (!qcm_f586p_finite(v7073)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8319 %7074
    float v7074 = v6906 * v7073;
    if (!qcm_f586p_finite(v7074)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8320 %7075
    float v7075 = v6908 * v7073;
    if (!qcm_f586p_finite(v7075)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8321 %7076
    float v7076 = v6910 * v7073;
    if (!qcm_f586p_finite(v7076)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8322 %7077
    float v7077 = v7069 - v7074;
    if (!qcm_f586p_finite(v7077)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8323 %7078
    float v7078 = v7070 - v7075;
    if (!qcm_f586p_finite(v7078)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8324 %7079
    float v7079 = v7071 - v7076;
    if (!qcm_f586p_finite(v7079)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8325 %7080
    float v7080 = v6906 * asfloat(0x3e14f230u);
    if (!qcm_f586p_finite(v7080)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8326 %7081
    float v7081 = v6908 * asfloat(0x3e14f230u);
    if (!qcm_f586p_finite(v7081)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8327 %7082
    float v7082 = v6910 * asfloat(0x3e14f230u);
    if (!qcm_f586p_finite(v7082)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8328 %7083
    float v7083 = v7080 + asfloat(0x3df4c3a6u);
    if (!qcm_f586p_finite(v7083)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8329 %7084
    float v7084 = v7081 + asfloat(0x3df4c3a6u);
    if (!qcm_f586p_finite(v7084)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8330 %7085
    float v7085 = v7082 + asfloat(0x3df4c3a6u);
    if (!qcm_f586p_finite(v7085)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8331 %7086
    float v7086 = v7014 * asfloat(0x3d31c3e4u);
    if (!qcm_f586p_finite(v7086)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8332 %7087
    float v7087 = v7017 * asfloat(0x3d31c3e4u);
    if (!qcm_f586p_finite(v7087)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8333 %7088
    float v7088 = v7020 * asfloat(0x3d31c3e4u);
    if (!qcm_f586p_finite(v7088)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8334 %7089
    float v7089 = v7083 - v7086;
    if (!qcm_f586p_finite(v7089)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8335 %7090
    float v7090 = v7084 - v7087;
    if (!qcm_f586p_finite(v7090)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8336 %7091
    float v7091 = v7085 - v7088;
    if (!qcm_f586p_finite(v7091)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8337 %7092
    float v7092 = v7089 * v6970;
    if (!qcm_f586p_finite(v7092)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8338 %7093
    float v7093 = v7090 * v6970;
    if (!qcm_f586p_finite(v7093)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8339 %7094
    float v7094 = v7091 * v6970;
    if (!qcm_f586p_finite(v7094)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8340 %7095
    float v7095 = v7092 + v6958;
    if (!qcm_f586p_finite(v7095)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8341 %7096
    float v7096 = v7095 + v7060;
    if (!qcm_f586p_finite(v7096)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8342 %7097
    float v7097 = v7093 + v6959;
    if (!qcm_f586p_finite(v7097)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8343 %7098
    float v7098 = v7097 + v7061;
    if (!qcm_f586p_finite(v7098)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8344 %7099
    float v7099 = v7094 + v6960;
    if (!qcm_f586p_finite(v7099)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8345 %7100
    float v7100 = v7099 + v7062;
    if (!qcm_f586p_finite(v7100)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8346 %7101
    float v7101 = v7089 * v6971;
    if (!qcm_f586p_finite(v7101)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8347 %7102
    float v7102 = v7090 * v6971;
    if (!qcm_f586p_finite(v7102)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8348 %7103
    float v7103 = v7091 * v6971;
    if (!qcm_f586p_finite(v7103)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8349 %7104
    float v7104 = v7101 + v6961;
    if (!qcm_f586p_finite(v7104)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8350 %7105
    float v7105 = v7104 + v7063;
    if (!qcm_f586p_finite(v7105)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8351 %7106
    float v7106 = v7102 + v6962;
    if (!qcm_f586p_finite(v7106)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8352 %7107
    float v7107 = v7106 + v7064;
    if (!qcm_f586p_finite(v7107)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8353 %7108
    float v7108 = v7103 + v6963;
    if (!qcm_f586p_finite(v7108)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8354 %7109
    float v7109 = v7108 + v7065;
    if (!qcm_f586p_finite(v7109)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8355 %7110
    float v7110 = v7089 * v6972;
    if (!qcm_f586p_finite(v7110)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8356 %7111
    float v7111 = v7090 * v6972;
    if (!qcm_f586p_finite(v7111)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8357 %7112
    float v7112 = v7091 * v6972;
    if (!qcm_f586p_finite(v7112)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8358 %7113
    float v7113 = v7110 + v6964;
    if (!qcm_f586p_finite(v7113)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8359 %7114
    float v7114 = v7113 + v7066;
    if (!qcm_f586p_finite(v7114)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8360 %7115
    float v7115 = v7111 + v6965;
    if (!qcm_f586p_finite(v7115)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8361 %7116
    float v7116 = v7115 + v7067;
    if (!qcm_f586p_finite(v7116)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8362 %7117
    float v7117 = v7112 + v6966;
    if (!qcm_f586p_finite(v7117)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8363 %7118
    float v7118 = v7117 + v7068;
    if (!qcm_f586p_finite(v7118)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8364 %7119
    float v7119 = v7096 * v5678;
    if (!qcm_f586p_finite(v7119)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8365 %7120
    float v7120 = v7098 * v5678;
    if (!qcm_f586p_finite(v7120)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8366 %7121
    float v7121 = v7100 * v5678;
    if (!qcm_f586p_finite(v7121)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8367 %7122
    float v7122 = v7119 + v7029;
    if (!qcm_f586p_finite(v7122)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8368 %7123
    float v7123 = v7120 + v7032;
    if (!qcm_f586p_finite(v7123)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8369 %7124
    float v7124 = v7121 + v7035;
    if (!qcm_f586p_finite(v7124)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8370 %7125
    float v7125 = v7105 * v5679;
    if (!qcm_f586p_finite(v7125)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8371 %7126
    float v7126 = v7107 * v5679;
    if (!qcm_f586p_finite(v7126)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8372 %7127
    float v7127 = v7109 * v5679;
    if (!qcm_f586p_finite(v7127)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8373 %7128
    float v7128 = v7122 + v7125;
    if (!qcm_f586p_finite(v7128)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8374 %7129
    float v7129 = v7123 + v7126;
    if (!qcm_f586p_finite(v7129)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8375 %7130
    float v7130 = v7124 + v7127;
    if (!qcm_f586p_finite(v7130)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8376 %7131
    float v7131 = v7114 * v5680;
    if (!qcm_f586p_finite(v7131)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8377 %7132
    float v7132 = v7116 * v5680;
    if (!qcm_f586p_finite(v7132)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8378 %7133
    float v7133 = v7118 * v5680;
    if (!qcm_f586p_finite(v7133)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8379 %7134
    float v7134 = v7128 + v7131;
    if (!qcm_f586p_finite(v7134)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8380 %7135
    float v7135 = v7129 + v7132;
    if (!qcm_f586p_finite(v7135)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8381 %7136
    float v7136 = v7130 + v7133;
    if (!qcm_f586p_finite(v7136)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8382 %7137
    float v7137 = v7134 * v227;
    if (!qcm_f586p_finite(v7137)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8383 %7138
    float v7138 = v7135 * v85;
    if (!qcm_f586p_finite(v7138)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8384 %7139
    float v7139 = v7136 * v81;
    if (!qcm_f586p_finite(v7139)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8385 %7140
    float v7140 = v7096 * v6664;
    if (!qcm_f586p_finite(v7140)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8386 %7141
    float v7141 = v7098 * v6664;
    if (!qcm_f586p_finite(v7141)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8387 %7142
    float v7142 = v7100 * v6664;
    if (!qcm_f586p_finite(v7142)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8388 %7143
    float v7143 = v7140 + v7029;
    if (!qcm_f586p_finite(v7143)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8389 %7144
    float v7144 = v7141 + v7032;
    if (!qcm_f586p_finite(v7144)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8390 %7145
    float v7145 = v7142 + v7035;
    if (!qcm_f586p_finite(v7145)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8391 %7146
    float v7146 = v7105 * v6665;
    if (!qcm_f586p_finite(v7146)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8392 %7147
    float v7147 = v7107 * v6665;
    if (!qcm_f586p_finite(v7147)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8393 %7148
    float v7148 = v7109 * v6665;
    if (!qcm_f586p_finite(v7148)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8394 %7149
    float v7149 = v7143 + v7146;
    if (!qcm_f586p_finite(v7149)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8395 %7150
    float v7150 = v7144 + v7147;
    if (!qcm_f586p_finite(v7150)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8396 %7151
    float v7151 = v7145 + v7148;
    if (!qcm_f586p_finite(v7151)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8397 %7152
    float v7152 = v7114 * v6666;
    if (!qcm_f586p_finite(v7152)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8398 %7153
    float v7153 = v7116 * v6666;
    if (!qcm_f586p_finite(v7153)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8399 %7154
    float v7154 = v7118 * v6666;
    if (!qcm_f586p_finite(v7154)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8400 %7155
    float v7155 = v7149 + v7152;
    if (!qcm_f586p_finite(v7155)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8401 %7156
    float v7156 = v7150 + v7153;
    if (!qcm_f586p_finite(v7156)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8402 %7157
    float v7157 = v7151 + v7154;
    if (!qcm_f586p_finite(v7157)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8403 %7158
    float v7158 = v7155 * v227;
    if (!qcm_f586p_finite(v7158)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8404 %7159
    float v7159 = v7156 * v85;
    if (!qcm_f586p_finite(v7159)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8405 %7160
    float v7160 = v7157 * v81;
    if (!qcm_f586p_finite(v7160)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8406 %7161
    float v7161 = max(v7137, 0.0);
    if (!qcm_f586p_finite(v7161)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8407 %7162
    float v7162 = max(v7138, 0.0);
    if (!qcm_f586p_finite(v7162)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8408 %7163
    float v7163 = max(v7139, 0.0);
    if (!qcm_f586p_finite(v7163)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8409 %7164
    float v7164 = max(v7158, 0.0);
    if (!qcm_f586p_finite(v7164)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8410 %7165
    float v7165 = max(v7159, 0.0);
    if (!qcm_f586p_finite(v7165)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8411 %7166
    float v7166 = max(v7160, 0.0);
    if (!qcm_f586p_finite(v7166)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8412 %7167
    float v7167 = v7069 * v227;
    if (!qcm_f586p_finite(v7167)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8413 %7168
    float v7168 = v7070 * v85;
    if (!qcm_f586p_finite(v7168)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8414 %7169
    float v7169 = v7071 * v81;
    if (!qcm_f586p_finite(v7169)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8415 %7170
    float v7170 = max(v7167, 0.0);
    if (!qcm_f586p_finite(v7170)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8416 %7171
    float v7171 = max(v7168, 0.0);
    if (!qcm_f586p_finite(v7171)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8417 %7172
    float v7172 = max(v7169, 0.0);
    if (!qcm_f586p_finite(v7172)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8418 %7173
    float v7173 = v7077 * v227;
    if (!qcm_f586p_finite(v7173)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8419 %7174
    float v7174 = v7078 * v85;
    if (!qcm_f586p_finite(v7174)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8420 %7175
    float v7175 = v7079 * v81;
    if (!qcm_f586p_finite(v7175)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8421 %7176
    float v7176 = max(v7173, 0.0);
    if (!qcm_f586p_finite(v7176)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8422 %7177
    float v7177 = max(v7174, 0.0);
    if (!qcm_f586p_finite(v7177)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8423 %7178
    float v7178 = max(v7175, 0.0);
    if (!qcm_f586p_finite(v7178)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8424 %7179
    float v7179 = v7170 * v6806;
    if (!qcm_f586p_finite(v7179)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8425 %7180
    float v7180 = v7171 * v6807;
    if (!qcm_f586p_finite(v7180)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8426 %7181
    float v7181 = v7172 * v6808;
    if (!qcm_f586p_finite(v7181)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8427 %7182
    float v7182 = v7170 * v6814;
    if (!qcm_f586p_finite(v7182)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8428 %7183
    float v7183 = v7171 * v6815;
    if (!qcm_f586p_finite(v7183)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8429 %7184
    float v7184 = v7172 * v6816;
    if (!qcm_f586p_finite(v7184)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8430 %7185
    float v7185 = v7161 + v6856;
    if (!qcm_f586p_finite(v7185)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8431 %7186
    float v7186 = v7185 + v7179;
    if (!qcm_f586p_finite(v7186)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8432 %7187
    float v7187 = v7162 + v6857;
    if (!qcm_f586p_finite(v7187)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8433 %7188
    float v7188 = v7187 + v7180;
    if (!qcm_f586p_finite(v7188)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8434 %7189
    float v7189 = v7163 + v6858;
    if (!qcm_f586p_finite(v7189)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8435 %7190
    float v7190 = v7189 + v7181;
    if (!qcm_f586p_finite(v7190)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8436 %7191
    float v7191 = v7164 + v6853;
    if (!qcm_f586p_finite(v7191)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8437 %7192
    float v7192 = v7191 + v7182;
    if (!qcm_f586p_finite(v7192)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8438 %7193
    float v7193 = v7165 + v6854;
    if (!qcm_f586p_finite(v7193)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8439 %7194
    float v7194 = v7193 + v7183;
    if (!qcm_f586p_finite(v7194)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8440 %7195
    float v7195 = v7166 + v6855;
    if (!qcm_f586p_finite(v7195)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8441 %7196
    float v7196 = v7195 + v7184;
    if (!qcm_f586p_finite(v7196)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8442..8445: original wrapping word shift/add, not exp2(scene30.w).
    uint v6738 = scene30_w.value;
    uint v7197 = v6738<<23u;
    uint v7198 = v7197+1065353216u;
    precise float v7199 = asfloat(v7198);
    if (!qcm_f586p_finite(v7199)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v7200 = scene30_x.value;
    // F8446 %7201
    float v7201 = v7199 * v7200;
    if (!qcm_f586p_finite(v7201)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8447 %7202
    float v7202 = v7186 * v7201;
    if (!qcm_f586p_finite(v7202)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8448 %7203
    float v7203 = v7188 * v7201;
    if (!qcm_f586p_finite(v7203)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8449 %7204
    float v7204 = v7190 * v7201;
    if (!qcm_f586p_finite(v7204)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8450 %7205
    float v7205 = v7192 * v7201;
    if (!qcm_f586p_finite(v7205)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8451 %7206
    float v7206 = v7194 * v7201;
    if (!qcm_f586p_finite(v7206)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8452 %7207
    float v7207 = v7196 * v7201;
    if (!qcm_f586p_finite(v7207)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8453 %7208
    float v7208 = v7176 * v7201;
    if (!qcm_f586p_finite(v7208)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8454 %7209
    float v7209 = v7177 * v7201;
    if (!qcm_f586p_finite(v7209)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8455 %7210
    float v7210 = v7178 * v7201;
    if (!qcm_f586p_finite(v7210)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8456 %7211
    float v7211 = v7199 * asfloat(0x3e906ebbu);
    if (!qcm_f586p_finite(v7211)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8457 %7212
    float v7212 = v7211 * v6859;
    if (!qcm_f586p_finite(v7212)) {r.issues=qcm_f586p_nonfinite;return r;}
    // F8458..8479: actual scene724.x and SELFVIS predicate. No final visibility
    // replacement; consume scene724.w only when the original branch requires it.
    precise float v7228 = v7202;precise float v7229 = v7203;precise float v7230 = v7204;
    if (visibility.visibility6376!=1.0&&scene724_x.value!=0u) {
        r.issues=qcm_f586p_gate(scene724_w.gate);if (r.issues!=0u) {return r;}
        if (!qcm_f586p_finite(scene724_w.value)) {r.issues=qcm_f586p_nonfinite;return r;}
        precise float v7221 = visibility.visibility6376 + -1.0;
        if (!qcm_f586p_finite(v7221)) {r.issues=qcm_f586p_nonfinite;return r;}
        precise float v7222 = scene724_w.value*v7221;
        if (!qcm_f586p_finite(v7222)) {r.issues=qcm_f586p_nonfinite;return r;}
        precise float v7223 = v7222+1.0;
        if (!qcm_f586p_finite(v7223)) {r.issues=qcm_f586p_nonfinite;return r;}
        precise float v7224 = v7223*v7202;precise float v7225 = v7223*v7203;precise float v7226 = v7223*v7204;
        if (!qcm_f586p_finite(v7224)||!qcm_f586p_finite(v7225)||!qcm_f586p_finite(v7226)) {r.issues=qcm_f586p_nonfinite;return r;}
        v7228=v7224;v7229=v7225;v7230=v7226;
    }
    // F8480 and F8484 remain mandatory even though ordinary classification
    // selects each RGB lane rather than their luminance-only classified form.
    precise float v7231 = dot(float3(v7228, v7229, v7230),float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float v7235 = dot(float3(v7208, v7209, v7210),float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (!qcm_f586p_finite(v7231)||!qcm_f586p_finite(v7235)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.front7232=float3(v7228, v7229, v7230);
    r.back7236=float3(v7208, v7209, v7210);
    r.reflection7205=float3(v7205, v7206, v7207);
    r.probe_limit7212=v7212;r.computed=1u;return r;
}

// Same-own F8498..8632/11255..11258, direct SH reflection predecessor.
// No nonempty probe, SSR/AO load, film or classified channel is invented.
// Scene coefficients below are authored primitive controls, not final RGB.

// F8499..8518: original mandatory luminance, real t31 B/A energy and
// H request predicate. The caller samples real t32 only after this producer.

qcm_F586PostReflectionPlan qcm_f586_post_reflection_plan(qcm_SkinLightMaterial material, qcm_F586PostSH sh, float nv, bool sample_provided, float4 sample_rgba) {
    qcm_F586PostReflectionPlan r = (qcm_F586PostReflectionPlan)0;r.issues=material.issues|sh.issues;
    if (sh.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    if ((material.raw_r8.z&0x100000u)!=0u||material.film_amount!=0.0||
        (material.runtime_flags&1u)!=0u) {r.issues=qcm_f586p_unsupported;return r;}
    if (!qcm_f586p_finite3(sh.reflection7205)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v7248 = dot(sh.reflection7205,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (!qcm_f586p_finite(v7248)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    r.prefix7250=sh.reflection7205;
    if (!sample_provided) {r.issues=qcm_skin_lighting_issue_missing_input;return r;}
    if (!qcm_f586p_finite(nv)||!qcm_f586p_finite(material.h_material)||
        !qcm_f586p_finite3(material.f0)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (nv<0.0||nv>1.0) {r.issues=qcm_f586p_domain;return r;}
    r.h_required=material.h_material>0.0;
    if (r.h_required) {
        // F8507..8515 consumes B/A only; R/G are not read by this producer.
        if (!qcm_f586p_finite(sample_rgba.z)||!qcm_f586p_finite(sample_rgba.w)) {r.issues=qcm_f586p_nonfinite;return r;}
        precise float v7258 = sample_rgba.z*material.f0.x;
        precise float v7259 = sample_rgba.z*material.f0.y;
        precise float v7260 = sample_rgba.z*material.f0.z;
        precise float v7261 = v7258+sample_rgba.w;
        precise float v7262 = v7259+sample_rgba.w;
        precise float v7263 = v7260+sample_rgba.w;
        if (!qcm_f586p_finite3(float3(v7258, v7259, v7260))||
            !qcm_f586p_finite3(float3(v7261, v7262, v7263))) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        r.energy.specular=float3(v7261, v7262, v7263);
    } else {
        // Preserve the existing ordinary/H-inactive helper and its checks.
        r.energy=qcm_skin_lighting_energy(sample_provided,sample_rgba,material.f0);
        r.issues=r.energy.issues;if (r.issues!=0u) {return r;}
    }
    r.ba_sum7264=sample_rgba.z+sample_rgba.w;
    if (!qcm_f586p_finite(r.ba_sum7264)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    r.h_uv=float2(material.h_material, nv);
    r.computed=1u;return r;
}

qcm_F586PostReflection qcm_f586_post_reflection_direct(qcm_SkinLightMaterial material, qcm_F586PostReflectionPlan plan, bool h_sample_provided, float3 h_rgb, qcm_F586PWord scene234_x, qcm_F586PScalar scene235_y, qcm_F586PVec4 scene384, qcm_F586PVec2 scene383_zw) {
    qcm_F586PostReflection r = (qcm_F586PostReflection)0;r.issues=material.issues|plan.issues;
    if (plan.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    precise float v7250 = plan.prefix7250.x;precise float v7249 = plan.prefix7250.y;precise float v7247 = plan.prefix7250.z;
    r.energy=plan.energy;
    if (plan.h_required) {
        if (!h_sample_provided) {r.issues=qcm_skin_lighting_issue_missing_input;return r;}
        if (!qcm_f586p_finite3(h_rgb)) {r.issues=qcm_f586p_nonfinite;return r;}
        // F8524..8550: source lane order, original four-times-F0 product,
        // actual t32 RGB minus .5, SAT, then the three original energy phis.
        precise float v7271 = h_rgb.x+-0.5;precise float v7272 = h_rgb.y+-0.5;precise float v7273 = h_rgb.z+-0.5;
        precise float v7274 = 1.0-material.f0.x;precise float v7275 = 1.0-material.f0.y;precise float v7276 = 1.0-material.f0.z;
        precise float v7277 = material.f0.x*4.0;precise float v7278 = v7277*v7274;precise float v7279 = v7278*v7271;
        precise float v7280 = material.f0.y*4.0;precise float v7281 = v7280*v7275;precise float v7282 = v7281*v7272;
        precise float v7283 = material.f0.z*4.0;precise float v7284 = v7283*v7276;precise float v7285 = v7284*v7273;
        precise float v7286 = v7279+plan.energy.specular.x;
        precise float v7287 = v7282+plan.energy.specular.y;
        precise float v7288 = v7285+plan.energy.specular.z;
        if (!qcm_f586p_finite3(float3(v7271, v7272, v7273))||
            !qcm_f586p_finite3(float3(v7274, v7275, v7276))||
            !qcm_f586p_finite3(float3(v7277, v7278, v7279))||
            !qcm_f586p_finite3(float3(v7280, v7281, v7282))||
            !qcm_f586p_finite3(float3(v7283, v7284, v7285))||
            !qcm_f586p_finite3(float3(v7286, v7287, v7288))) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        precise float v7289 = clamp(v7286,0.0,1.0);precise float v7290 = clamp(v7287,0.0,1.0);precise float v7291 = clamp(v7288,0.0,1.0);
        r.energy.specular=float3(v7289, v7290, v7291);
    }
    precise float v7264 = plan.ba_sum7264;
    if (!qcm_f586p_finite(v7264)||v7264==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v7296 = 1.0/v7264;
    if (!qcm_f586p_finite(v7296)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v7297 = v7296+-1.0;
    if (!qcm_f586p_finite(v7297)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v7298 = max(r.energy.specular.y,r.energy.specular.z);
    precise float v7299 = max(r.energy.specular.x,v7298);
    precise float v7300 = 1.0-v7299;
    r.energy.remainder=v7300;
    if (!qcm_f586p_finite(v7298)||!qcm_f586p_finite(v7299)||!qcm_f586p_finite(v7300)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F8556..8574: original screen-space texture request condition. An actual
    // requested t52/space2 Load is unsupported here, never replaced by 1/0/1.
    r.issues=qcm_f586p_gate(scene234_x.gate)|qcm_f586p_gate(scene235_y.gate);
    if (r.issues!=0u) {return r;}
    if (scene234_x.gate.origin!=1u||scene235_y.gate.origin!=1u) {r.issues=qcm_f586p_unsupported;return r;}
    if (!qcm_f586p_finite(scene235_y.value)) {r.issues=qcm_f586p_nonfinite;return r;}
    bool v7305 = scene235_y.value<1.0;
    bool v7313 = false;
    if (v7305) {
        uint v7307 = material.runtime_flags&64u;uint v7308 = scene234_x.value&1024u;
        bool v7309 = v7308!=0u;bool v7310 = v7307==0u;
        bool v7311 = v7310||v7309;v7313=v7311;
    }
    if (v7313) {r.issues=qcm_f586p_unsupported;return r;}
    // The no-read predecessor has real %7330=1,%7331=0,%7332=1,%7333=0.
    // These phis are not needed by the direct %7362 -> %9698 successor.
    r.issues=qcm_f586p_gate(scene384.gate)|qcm_f586p_gate(scene383_zw.gate);
    if (r.issues!=0u) {return r;}
    if (scene384.gate.origin!=1u||scene383_zw.gate.origin!=1u) {r.issues=qcm_f586p_unsupported;return r;}
    if (!qcm_f586p_finite4(scene384.value)||!qcm_f586p_finite2(scene383_zw.value)||
        !qcm_f586p_finite(material.roughness_filtered)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v6418 = 1.0-material.roughness_filtered;
    uint v7334 = material.runtime_flags&64u;bool v7335 = v7334==0u;
    precise float v7336 = v7299*v6418;
    if (!qcm_f586p_finite(v6418)||!qcm_f586p_finite(v7336)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v7337 = v7336+v6418;
    if (!qcm_f586p_finite(v7337)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v7343 = select(v7335, scene384.value.z, scene384.value.x);
    precise float v7344 = select(v7335, scene384.value.w, scene384.value.y);
    precise float v7348 = v7343*v6418;
    if (!qcm_f586p_finite(v7348)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v7349 = v7348+v7344;
    if (!qcm_f586p_finite(v7349)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v7350 = clamp(v7349,0.0,1.0);
    precise float v7351 = scene383_zw.value.x*v7337;
    if (!qcm_f586p_finite(v7351)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v7352 = v7351+scene383_zw.value.y;
    if (!qcm_f586p_finite(v7352)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v7353 = clamp(v7352,0.0,1.0);
    // F8617..8632 preserves the original conditional classification test and
    // final branch. A probe/SSR successor is not falsely called computed.
    uint v7354 = material.runtime_flags>>2u;bool v7355 = v7350<1.0;
    bool v7363 = false;
    if (v7355) {
        uint v7357 = v7354&3u;uint v7358 = v7354&7u;
        bool v7359 = v7357!=1u;bool v7360 = v7358!=2u;
        bool v7361 = v7360&&v7359;v7363=v7361;
    }
    bool v7364 = v7353<1.0;
    if (v7364) {r.issues=qcm_f586p_unsupported;return r;}
    // Original %9698 predecessor %7362 selects these exact original channels.
    r.radiance9699=float3(v7250, v7249, v7247);
    r.multiscatter7297=v7297;r.computed=1u;return r;
}

// Full original ambient body with only cached energy/BA transport replacements.
qcm_SkinLightAmbient qcm_f586_post_ambient_reflection(qcm_SkinLightMaterial material, float nv, qcm_SkinLightAmbientInputs input, qcm_F586PostReflection reflection) {
    qcm_SkinLightAmbient result = (qcm_SkinLightAmbient)0;
    result.issues = material.issues;
    if (result.issues != 0u) { return result; }
    if ((material.raw_r8.z & 0x100000u) != 0u) {
        result.specular = material.coverage * material.emission;
        if (!qcm_skin_lighting_finite3(result.specular)) { result.issues = qcm_skin_lighting_issue_numeric_domain; }
        return result; //original ambient skip: D0/m0, not a missing-input fallback
    }
    if (!input.provided) { result.issues = qcm_skin_lighting_issue_missing_input; return result; }
    result.issues = input.entity.issues;
    if (!qcm_skin_lighting_finite3(input.front_irradiance) || !qcm_skin_lighting_finite3(input.back_irradiance) ||
        !qcm_skin_lighting_finite3(input.reflection_radiance)) { result.issues |= qcm_skin_lighting_issue_nonfinite; }
    if (result.issues != 0u) { return result; }
    result.issues=reflection.issues;
    if (reflection.computed!=1u) {result.issues|=qcm_f586p_qualification;}
    if (result.issues!=0u) {return result;}
    qcm_SkinLightEnergy energy = reflection.energy;
    qcm_SkinLightScalar cd = qcm_skin_lighting_ambient_cd(nv, material.roughness_filtered, material.aux_diffuse);
    result.issues = energy.issues | cd.issues;
    // F11452..11464: original %5127>0 branch and phi %9899 (otherwise +0).
    // Original NV is saturated %6658. No positive branch operand is sampled or
    // synthesized here; extra_diffuse is the caller's original material carry.
    if (!qcm_skin_lighting_finite(material.extra_diffuse)) {
        result.issues |= qcm_skin_lighting_issue_nonfinite; return result;
    }
    precise float v9899 = 0.0;
    if (material.extra_diffuse > 0.0) {
        precise float v9893 = nv * asfloat(0x3f630ea2u);
        if (!qcm_skin_lighting_finite(v9893)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v9894 = v9893 + asfloat(0x3d090258u);
        if (!qcm_skin_lighting_finite(v9894)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v9895 = v9894 * nv;
        if (!qcm_skin_lighting_finite(v9895)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v9896 = v9895 + asfloat(0x3c98a28eu);
        if (!qcm_skin_lighting_finite(v9896)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v9897 = v9896 * material.extra_diffuse;
        if (!qcm_skin_lighting_finite(v9897)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        v9899 = v9897;
    }
    // Original BA sum/reciprocal were already executed by reflection continuation.
    if (result.issues != 0u) { return result; }
    result.multiscatter = reflection.multiscatter7297;
    qcm_SkinCachedNumericResult h_kernel = qcm_skin_cached_fresnel_word(asuint(1.0 - nv), asuint(material.h_material));
    if (h_kernel.issues != 0u) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
    precise float h = asfloat(h_kernel.value_word) * material.h_amount;
    precise float remain = 1.0 - h;
    precise float ee = remain * energy.remainder;
    precise float3 interpolation = (input.front_irradiance - input.reflection_radiance) * material.h_material + input.reflection_radiance;
    precise float3 c_spec = (interpolation * material.h_rgb) * h;
    // F11518..11523: extra is added AFTER Cd times each entity correction.
    precise float3 c_front = ((float3)(v9899)) + cd.value * input.entity.front_correction;
    precise float3 front = ((c_front * input.front_irradiance) * ee) + input.entity.front_add;
    precise float3 front_d = front * material.coverage;
    precise float3 back_base = ((material.back_transmission * ee - ((float3)(1.0))) * material.coverage) + ((float3)(1.0));
    precise float3 env = ((input.reflection_radiance * energy.specular) * remain) + c_spec;
    precise float3 compensated = env * (result.multiscatter * material.f0 + ((float3)(1.0)));
    result.specular = (input.entity.other + compensated) * material.coverage;
    precise float back_coverage = 1.0 * material.coverage; //actual bit22-clear %10057
    precise float3 back_d = (back_base * input.back_irradiance) * back_coverage;
    result.diffuse = back_d + front_d;
    result.specular = ((float3)(0.0)) + result.specular; //actual %10068+%10025
    result.light_active = true;
    if (!qcm_skin_lighting_finite3(result.diffuse) || !qcm_skin_lighting_finite3(result.specular) ||
        !qcm_skin_lighting_finite(result.multiscatter)) { result.issues = qcm_skin_lighting_issue_numeric_domain; }
    return result;
}

// Same F6377/6378 normalized signed RAW_NORMAL source, with its once-evaluated reciprocal transported.
// The caller's existing raw/local identity is independent of the M/S predicates.

qcm_F586PostSingleGeometry qcm_f586_post_single_geometry(qcm_F586PGate gate, float3 raw_n, bool front_facing) {
    qcm_F586PostSingleGeometry r = (qcm_F586PostSingleGeometry)0;r.issues=qcm_f586p_gate(gate);
    if (r.issues!=0u) {return r;}
    if (gate.origin!=1u) {r.issues=qcm_f586p_unsupported;return r;}
    if (!qcm_f586p_finite3(raw_n)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float front_sign = select(front_facing, 1.0, -1.0);
    precise float3 signed_n = raw_n * front_sign;
    precise float norm = dot(signed_n,signed_n);
    if (!qcm_f586p_finite3(signed_n)||!qcm_f586p_finite(norm)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (norm<=0.0) {r.issues=qcm_f586p_domain;return r;}
    precise float inv_geometric = rsqrt(norm);
    precise float3 geometric = inv_geometric * signed_n;
    if (!qcm_f586p_finite(inv_geometric)||!qcm_f586p_finite3(geometric)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.signed_normal=signed_n;r.normal=geometric;r.reciprocal=inv_geometric;r.computed=1u;return r;
}


qcm_F586PostSingleVector qcm_f586_post_single_selfvis(qcm_F586PGate gate, float3 value, bool front_facing) {
    qcm_F586PostSingleVector r = (qcm_F586PostSingleVector)0;r.issues=qcm_f586p_gate(gate);
    if (r.issues!=0u) {return r;}
    if (gate.origin!=1u) {r.issues=qcm_f586p_unsupported;return r;}
    if (!qcm_f586p_finite3(value)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v210 = select(front_facing, 1.0, -1.0);
    precise float v228 = value.x*v210;precise float v229 = value.y*v210;precise float v230 = value.z*v210;
    precise float v231 = v228*v228;precise float v232 = v229*v229;precise float v233 = v232+v231;
    precise float v234 = v230*v230;precise float v235 = v233+v234;
    if (!qcm_f586p_finite(v231)||!qcm_f586p_finite(v232)||
        !qcm_f586p_finite(v233)||!qcm_f586p_finite(v234)||!qcm_f586p_finite(v235)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v236 = sqrt(v235);
    if (!qcm_f586p_finite(v236)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (v236!=0.0) {
        precise float v239 = dot(float3(v228, v229, v230),float3(v228, v229, v230));
        if (!qcm_f586p_finite(v239)) {r.issues=qcm_f586p_nonfinite;return r;}
        if (v239<=0.0) {r.issues=qcm_f586p_domain;return r;}
        precise float v240 = rsqrt(v239);
        precise float v241 = v240*v228;precise float v242 = v240*v229;precise float v243 = v240*v230;
        if (!qcm_f586p_finite(v240)||!qcm_f586p_finite3(float3(v241, v242, v243))) {r.issues=qcm_f586p_nonfinite;return r;}
        r.value=float3(v241, v242, v243);
    }
    r.computed=1u;return r;
}

// Original F6854..6881 on the explicit material-list sentinel/dry domain.
// position is this caller's labelled camera-relative preview point, not a recovered VS position.
qcm_F586PostVisibility qcm_f586_post_single_visibility(qcm_F586PGate gate, uint material_list172, uint features3866, float3 position, float slot711, float g5684, qcm_F586PVec2 scene726, qcm_F586PWord scene724x) {
    qcm_F586PostVisibility r = (qcm_F586PostVisibility)0;r.issues=qcm_f586p_gate(gate)|qcm_f586p_gate(scene726.gate)|qcm_f586p_gate(scene724x.gate);
    if (r.issues!=0u) {return r;}
    if (gate.origin!=1u) {r.issues=qcm_f586p_unsupported;return r;}
    if (material_list172!=65535u||(features3866&229376u)!=0u||(features3866&237632u)!=0u) {r.issues=qcm_f586p_unsupported;return r;}
    if (!qcm_f586p_finite2(scene726.value)||!qcm_f586p_finite(slot711)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (scene726.value.x>0.0) {
        precise float3 p = position;
        precise float v5704 = p.x*p.x;precise float v5705 = p.y*p.y;precise float v5706 = v5704+v5705;
        precise float v5707 = p.z*p.z;precise float v5708 = v5706+v5707;
        if (!qcm_f586p_finite(v5704)||!qcm_f586p_finite(v5705)||!qcm_f586p_finite(v5706)||!qcm_f586p_finite(v5707)||!qcm_f586p_finite(v5708)) {r.issues=qcm_f586p_nonfinite;return r;}
        if (v5708<0.0) {r.issues=qcm_f586p_domain;return r;}
        precise float v5709 = sqrt(v5708);precise float v5710 = v5709-scene726.value.x;
        precise float v5712 = max(scene726.value.y,asfloat(0x3727c5acu));precise float v5713 = v5710/v5712;
        if (!qcm_f586p_finite(v5709)||!qcm_f586p_finite(v5710)||!qcm_f586p_finite(v5712)||!qcm_f586p_finite(v5713)) {r.issues=qcm_f586p_nonfinite;return r;}
        r.fade5716=clamp(v5713,0.0,1.0);
    }
    precise float v5717 = 1.0-r.fade5716;r.weight5718=v5717*slot711;
    if (!qcm_f586p_finite(v5717)||!qcm_f586p_finite(r.weight5718)) {r.issues=qcm_f586p_nonfinite;return r;}
    // Original F6882..6884 remain mandatory before the branch, even when slot711 is original +0.
    precise float v5724 = 1.0-g5684;precise float v5725 = max(v5724,asfloat(0x3cf5c28fu));precise float v5726 = v5725*v5725;
    if (!qcm_f586p_finite(g5684)||!qcm_f586p_finite(v5724)||!qcm_f586p_finite(v5725)||!qcm_f586p_finite(v5726)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (scene724x.value!=0u && r.weight5718>0.0) {r.issues=qcm_f586p_unsupported;return r;}
    r.visibility6376=1.0;r.computed=1u;return r;
}

// Private consumption-only bridge. All sampled/derived material fields come
// from this old9/four-h caller, never a M/S identity or editable completed packet.
// The local adapters are not exported as complete material/normal/environment outputs.
qcm_F586PostSH qcm_f586_post_single_sh(qcm_F586PGate gate, qcm_SkinLightMaterial material, qcm_F586PostSingleGeometry geometric, float3 selfvis0, bool front_facing, float3 position, qcm_SkinLightView view, uint features3866, uint material_list172, float2 scene726, float scene42y, float selfvis_w76, float scalar77, float g5684, float2 scene30xy, uint scene30w, uint scene724x, float4 red, float4 green, float4 blue) {
    qcm_F586PostSH r = (qcm_F586PostSH)0;r.issues=qcm_f586p_gate(gate)|material.issues|geometric.issues|view.issues;
    if (geometric.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    if (gate.origin!=1u||(material.runtime_flags&~128u)!=0u||material.coverage!=1.0) {r.issues=qcm_f586p_unsupported;return r;}
    if (!qcm_f586p_finite3(material.normal)||!qcm_f586p_finite3(material.diffuse)||!qcm_f586p_finite3(material.f0)||
        !qcm_f586p_finite(material.occlusion)||!qcm_f586p_finite3(position)||!qcm_f586p_finite3(geometric.normal)||
        !qcm_f586p_finite3(geometric.signed_normal)||!qcm_f586p_finite(geometric.reciprocal)) {r.issues=qcm_f586p_nonfinite;return r;}
    qcm_F586PostSingleVector selfvis = qcm_f586_post_single_selfvis(gate,selfvis0,front_facing);
    r.issues|=selfvis.issues;if (selfvis.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    qcm_F586PostVisibility visibility = qcm_f586_post_single_visibility(gate,material_list172,features3866,position,0.0,g5684,
        qcm_F586PVec2_make(gate,scene726),qcm_F586PWord_make(gate,scene724x));
    r.issues|=visibility.issues;if (visibility.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    // Exact consumed projection of valid local material outputs. Success
    // marks this private projection only; it does not approve absent carry fields.
    qcm_F586PostSurface surface = (qcm_F586PostSurface)0;
    surface.world_normal=material.normal;surface.diffuse=material.diffuse;surface.f0=material.f0;
    surface.carry.o=material.occlusion;surface.computed=1u;
    qcm_F586PostNormal normal = (qcm_F586PostNormal)0;
    normal.geometric=geometric.normal;normal.geometric_reciprocal=geometric.reciprocal;normal.computed=1u;
    qcm_F586PostBasis basis = (qcm_F586PostBasis)0;
    basis.signed_normal=geometric.signed_normal;basis.selfvis=selfvis.value;basis.computed=1u;
    qcm_F586PostEnvironment environment = (qcm_F586PostEnvironment)0;
    environment.flags3891=material.runtime_flags;environment.computed=1u;
    qcm_F586PostAttenuation attenuation = qcm_f586_post_attenuation(surface,normal,basis,qcm_F586PScalar_make(gate,scene42y),
        qcm_F586PScalar_make(gate,selfvis_w76),qcm_F586PScalar_make(gate,scalar77),view,
        qcm_F586PScalar_make(gate,scene30xy.y),qcm_F586PWord_make(gate,scene30w));
    r.issues|=attenuation.issues;if (attenuation.computed!=1u) {r.issues|=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    return qcm_f586_post_sh(surface,normal,attenuation,view,visibility,environment,
        qcm_F586PVec4_make(gate,red),qcm_F586PVec4_make(gate,green),qcm_F586PVec4_make(gate,blue),
        qcm_F586PScalar_make(gate,scene30xy.x),qcm_F586PWord_make(gate,scene30w),
        qcm_F586PWord_make(gate,scene724x),qcm_F586PScalar_make(gate,0.0));
}