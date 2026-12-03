// Complete value records and forward-used function declarations.
struct qcm_F586ProbeHit {
    uint issues; uint computed; float3 point8856; float3 direction8853;
    bool sentinel8304;
};
struct qcm_F586ProbeArrayPlan {
    uint issues; uint computed; float2 coords[4]; uint layer; uint flags12;
    float lod; float weight_x8994; float weight_y9003; float3 point8856;
};
struct qcm_F586ProbeRGB { uint issues; uint computed; float3 value; };
struct qcm_F586ProbeScalar { uint issues; uint computed; float value; };
struct qcm_F586ProbePoint { uint issues; uint computed; float3 value; };
struct qcm_F586ProbeSGView { uint issues; uint computed; float3 view8352; };
struct qcm_F586ProbeSGGeometry {
    uint issues; uint computed; float distance8429; float point_y8432; float product_z8431;
};
struct qcm_F586ProbeSGPlan {
    uint issues; uint computed; float2 rough_uv; float3 angular_uvw[6];
    float3 view8352; float nv8435; float rough_squared8433;
};
struct qcm_F586ProbeSSRPlan { uint issues; uint computed; bool required; uint3 coord; };
struct qcm_F586ProbeSSR { uint issues; uint computed; float3 rgb7330; uint state7333; };
struct qcm_F586ProbeFold {
    uint issues; uint computed; float3 radiance; float remaining;
    float strongest_weight; float3 strongest_point;
};
struct qcm_F586ProbeRow {
    uint issues; uint computed; bool accepted; float weight8279;
    float3 position8282;
};
bool qcm_f586probe_finite4(float4 x);
qcm_F586ProbeScalar qcm_f586probe_layer_gain(qcm_F586PWord flags3891, qcm_F586PWord word3974, qcm_F586PScalar relative_z285);
qcm_F586ProbePoint qcm_f586probe_direction(qcm_F586ProbeScalar layer_gain, qcm_F586PVec3 reflected6664);
qcm_F586ProbeRow qcm_f586probe_row(qcm_F586PWord representation160, qcm_F586PWord flags12, qcm_F586ProbeScalar layer_gain, qcm_F586ProbeFold prior, qcm_F586PVec3 relative281, qcm_F586PVec3 camera6, qcm_F586PVec3 transform_xyz, float3 basis[3], qcm_F586PGate basis_gate, qcm_F586PVec3 size48, qcm_F586PVec3 positive16, qcm_F586PVec3 negative32, qcm_F586PScalar signed_scale28, qcm_F586PScalar amplitude44, qcm_F586PScalar scene240y, qcm_F586PVec3 normal6379);
qcm_F586ProbeHit qcm_f586probe_hit(qcm_F586PGate reach, qcm_F586PWord row_word0, qcm_F586PVec3 position8282, qcm_F586PVec3 direction8059, qcm_F586PVec3 center8298, float4 planes[6], qcm_F586PGate plane_gate);
qcm_F586ProbeArrayPlan qcm_f586probe_array_plan(qcm_F586ProbeHit hit, qcm_F586PGate selected_row, qcm_F586PWord representation160, qcm_F586PWord sg172, qcm_F586PWord scene408x, qcm_F586PWord row_flags12, qcm_F586PScalar smooth6418, qcm_F586PVec3 position8282, qcm_F586PVec3 center8298, qcm_F586PVec4 quaternion48, qcm_F586PVec4 scene240);
qcm_F586ProbeRGB qcm_f586probe_array_finish(qcm_F586ProbeArrayPlan plan, qcm_F586PGate same_plan_samples, float4 texels[4], qcm_F586PScalar signed_scale28, qcm_F586PScalar limit7212, qcm_F586PScalar scene30x);
qcm_F586ProbeSGView qcm_f586probe_sg_view(qcm_F586ProbeScalar scale, qcm_F586PVec3 relative281);
qcm_F586ProbeSGGeometry qcm_f586probe_sg_geometry(qcm_F586ProbeScalar gain, qcm_F586PGate reach, qcm_F586PVec3 position8282, qcm_F586PVec3 direction8059, float4 planes[6], qcm_F586PGate plane_gate);
qcm_F586ProbeSGPlan qcm_f586probe_sg_plan(qcm_F586ProbeSGView view, qcm_F586ProbeSGGeometry geometry, qcm_F586PVec3 normal5678, qcm_F586PScalar rough6417);
qcm_F586ProbePoint qcm_f586probe_sg_point(qcm_F586ProbeSGGeometry geometry, qcm_F586ProbeRGB base6, qcm_F586PVec3 position8282, qcm_F586PVec3 direction8059);
qcm_F586ProbeRGB qcm_f586probe_sg_begin(qcm_F586ProbeSGPlan plan);
qcm_F586ProbeRGB qcm_f586probe_sg_base_step(qcm_F586ProbeSGPlan plan, qcm_F586PWord axis, qcm_F586PGate same_plan_samples, float4 rough_coeff, float4 angular_coeff, qcm_F586PWord4 packed176, qcm_F586ProbeRGB prior);
qcm_F586ProbeScalar qcm_f586probe_sg_scale(qcm_F586PWord flags12, qcm_F586PScalar scale28, qcm_F586PScalar limit7212);
qcm_F586ProbeScalar qcm_f586probe_sg_gain(qcm_F586ProbeScalar scale, qcm_F586ProbeSGView view, qcm_F586PScalar scene30x);
qcm_F586ProbeRGB qcm_f586probe_sg_finish(qcm_F586ProbeSGPlan plan, qcm_F586ProbeRGB base6, qcm_F586ProbePoint point_value, qcm_F586ProbeScalar gain, qcm_F586PVec3 normal5678, qcm_F586PVec3 relative281, qcm_F586PVec3 descriptor0, qcm_F586PWord sentinel_word0, qcm_F586PGate same_row, uint2 packed_direction[4], uint2 packed_rgb[4]);
qcm_F586ProbeSSRPlan qcm_f586probe_ssr_plan(qcm_F586PScalar scene235y, qcm_F586PWord flags3891, qcm_F586PWord scene234x, qcm_F586PWord screen6641, qcm_F586PWord screen6642, qcm_F586PWord layer113);
qcm_F586ProbeSSR qcm_f586probe_ssr_load(qcm_F586ProbeSSRPlan plan, qcm_F586PGate same_plan_load, float4 texel, qcm_F586PWord flags3891);
qcm_F586ProbeFold qcm_f586probe_fold_begin(qcm_F586PGate list_start);
qcm_F586ProbeFold qcm_f586probe_fold(qcm_F586ProbeFold prior, qcm_F586ProbeRGB row_rgb, qcm_F586ProbeRow row, qcm_F586PVec3 point9347);
qcm_F586ProbeRGB qcm_f586probe_ssr_mix(qcm_F586ProbeFold fold, qcm_F586PWord flags3891, qcm_F586ProbeSSR ssr, qcm_F586PVec2 scene235xy, qcm_F586PScalar rough6417);
// requires: qcm_skin_f586_prefix
// Registered bounded own f586 probe source/spec leaves. Resource and stage callers stay separate.
// PS f586a61011d8aaf14f882caaf8cf9cec6dbd96d5080f800984cc209e3a4e70cc.
// Original fast/native equivalence, descriptor selection and final R remain unverified.
// Gate origin1 is explicit authored primitive semantics; origin2 requires real input provenance.












bool qcm_f586probe_finite4(float4 x) { return qcm_f586p_finite4(x); }

// Original F9355..9361; half3974 is the original earlier packet word, not a free row weight.
qcm_F586ProbeScalar qcm_f586probe_layer_gain(qcm_F586PWord flags3891, qcm_F586PWord word3974, qcm_F586PScalar relative_z285) {
    qcm_F586ProbeScalar r = (qcm_F586ProbeScalar)0;
    r.issues=qcm_f586p_gate(flags3891.gate)|qcm_f586p_gate(word3974.gate)|qcm_f586p_gate(relative_z285.gate);
    if (r.issues!=0u) { return r; }
    if (!qcm_f586p_finite(relative_z285.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    uint h = word3974.value&65535u; r.issues=qcm_f586p_half_issues(h);
    if (r.issues!=0u) { return r; }
    precise float v8017 = float2(f16tof32((h) & 65535u), f16tof32((h) >> 16u)).x; precise float v8018 = v8017-relative_z285.value;
    if (!qcm_f586p_finite(v8018)) { r.issues=qcm_f586p_nonfinite; return r; }
    precise float v8019 = clamp(v8018,0.0,1.0); bool v8021 = (flags3891.value&28u)==12u;
    r.value=select(v8021, v8019, 0.0); r.computed=1u; return r;
}
// Original F9362..9404. reflected6664 is the existing own reflection producer result.
// This mandatory pre-list phi is not an independently editable finished direction.
qcm_F586ProbePoint qcm_f586probe_direction(qcm_F586ProbeScalar layer_gain, qcm_F586PVec3 reflected6664) {
    qcm_F586ProbePoint r = (qcm_F586ProbePoint)0;
    r.issues=layer_gain.issues|qcm_f586p_gate(reflected6664.gate);
    if (layer_gain.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    precise float3 d = reflected6664.value;
    if (!qcm_f586p_finite3(d)||!qcm_f586p_finite(layer_gain.value)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    r.value=d;
    if (layer_gain.value>0.0&&d.z>0.0) {
        precise float v8027 = dot(d,float3(0.0, 0.0, -1.0));
        precise float v8028 = max(v8027,-1.0); precise float v8029 = min(v8028,1.0);
        precise float v8030 = v8029*v8029; precise float v8031 = 1.0-v8030;
        precise float v8032 = v8031*asfloat(0x3fe37118u); precise float v8033 = 1.0-v8032;
        if (!qcm_f586p_finite(v8033)) { r.issues=qcm_f586p_nonfinite; return r; }
        int v8034 = asint(v8033); int v8035 = v8034>>1u;
        int v8036 = v8035+532487669; precise float v8037 = asfloat(v8036);
        precise float v8038 = 1.0-v8037; precise float v8039 = v8038*v8038;
        bool v8040 = v8033>0.0; precise float v8041 = v8038*asfloat(0x3f7ac8d3u);
        precise float v8042 = v8039*v8039; precise float v8043 = v8042*v8041;
        precise float v8044 = v8043+asfloat(0x3ca6e5aau); precise float v8045 = select(v8040, v8044, 1.0);
        if (!qcm_f586p_finite(v8037)||!qcm_f586p_finite(v8038)||!qcm_f586p_finite(v8039)||
            !qcm_f586p_finite(v8041)||!qcm_f586p_finite(v8042)||!qcm_f586p_finite(v8043)||
            !qcm_f586p_finite(v8044)) { r.issues=qcm_f586p_nonfinite; return r; }
        bool v8046 = v8045<1.0; precise float v8047 = v8027*2.0; precise float v8048 = v8047+d.z;
        precise float v8049 = select(v8046, d.z, v8048); precise float v8050 = v8049-d.z;
        precise float v8051 = v8050*layer_gain.value; precise float v8052 = v8051+d.z;
        precise float v8053 = dot(float3(d.xy, v8052),float3(d.xy, v8052));
        if (!qcm_f586p_finite(v8048)||!qcm_f586p_finite(v8050)||!qcm_f586p_finite(v8051)||
            !qcm_f586p_finite(v8052)||!qcm_f586p_finite(v8053)) { r.issues=qcm_f586p_nonfinite; return r; }
        if (v8053<=0.0) { r.issues=qcm_f586p_domain; return r; }
        precise float v8054 = rsqrt(v8053);
        r.value=float3(v8054*d.x, v8054*d.y, v8052*v8054);
        if (!qcm_f586p_finite3(r.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    }
    r.computed=1u; return r;
}
// Original F9508..9649 selected-row material weight; descriptor/tile selection stays caller-owned.
// transform_xyz/basis/size are exact primitive values of t3 byte record60*selected index.
qcm_F586ProbeRow qcm_f586probe_row(qcm_F586PWord representation160, qcm_F586PWord flags12, qcm_F586ProbeScalar layer_gain, qcm_F586ProbeFold prior, qcm_F586PVec3 relative281, qcm_F586PVec3 camera6, qcm_F586PVec3 transform_xyz, float3 basis[3], qcm_F586PGate basis_gate, qcm_F586PVec3 size48, qcm_F586PVec3 positive16, qcm_F586PVec3 negative32, qcm_F586PScalar signed_scale28, qcm_F586PScalar amplitude44, qcm_F586PScalar scene240y, qcm_F586PVec3 normal6379) {
    qcm_F586ProbeRow r = (qcm_F586ProbeRow)0;
    r.issues=qcm_f586p_gate(representation160.gate)|qcm_f586p_gate(flags12.gate);
    if (r.issues!=0u) { return r; }
    if (representation160.value==255u) { r.computed=1u; return r; }
    r.issues=layer_gain.issues|prior.issues|qcm_f586p_gate(relative281.gate)|
        qcm_f586p_gate(camera6.gate)|qcm_f586p_gate(transform_xyz.gate)|qcm_f586p_gate(basis_gate)|
        qcm_f586p_gate(size48.gate)|qcm_f586p_gate(positive16.gate)|qcm_f586p_gate(negative32.gate)|
        qcm_f586p_gate(signed_scale28.gate)|qcm_f586p_gate(amplitude44.gate);
    if (layer_gain.computed!=1u||prior.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    precise float3 p = relative281.value; precise float3 camera = camera6.value; precise float3 transform = transform_xyz.value;
    precise float3 size = size48.value; precise float3 positive = positive16.value; precise float3 negative = negative32.value;
    if (!qcm_f586p_finite3(p)||!qcm_f586p_finite3(camera)||!qcm_f586p_finite3(transform)||
        !qcm_f586p_finite3(size)||!qcm_f586p_finite3(positive)||!qcm_f586p_finite3(negative)||
        !qcm_f586p_finite(signed_scale28.value)||!qcm_f586p_finite(amplitude44.value)||
        !qcm_f586p_finite(prior.remaining)) { r.issues=qcm_f586p_nonfinite; return r; }
    precise float v8168 = transform.z-camera.z; precise float v8171 = transform.y-camera.y; precise float v8174 = transform.x-camera.x;
    precise float v8184 = p.x-v8174; precise float v8185 = p.y-v8171; precise float v8186 = p.z-v8168;
    precise float3 delta = float3(v8184, v8185, v8186);
    for(uint k = 0u;k<3u;k=k+1u) {
        if (!qcm_f586p_finite3(basis[k])) { r.issues=qcm_f586p_nonfinite; return r; }
    }
    precise float v8191 = dot(delta,basis[0]); precise float v8197 = dot(delta,basis[1]); precise float v8203 = dot(delta,basis[2]);
    precise float v8207 = size.x-abs(v8191); precise float v8208 = size.y-abs(v8197); precise float v8209 = size.z-abs(v8203);
    int v8223 = select(v8191<0.0, -1, 0)+1+select(v8191>0.0, 1, 0);
    int v8225 = select(v8197<0.0, -1, 0)+1+select(v8197>0.0, 1, 0);
    int v8227 = select(v8203<0.0, -1, 0)+1+select(v8203>0.0, 1, 0);
    precise float v8231 = positive.x-negative.x; precise float v8232 = positive.y-negative.y; precise float v8233 = positive.z-negative.z;
    precise float v8234 = v8231*0.5; precise float v8235 = v8234*float(v8223);
    precise float v8236 = v8232*0.5; precise float v8237 = v8236*float(v8225);
    precise float v8238 = v8233*0.5; precise float v8239 = v8238*float(v8227);
    precise float v8240 = v8235+negative.x; precise float v8241 = v8237+negative.y; precise float v8242 = v8239+negative.z;
    precise float v8243 = v8240*v8207; precise float v8244 = v8241*v8208; precise float v8245 = v8242*v8209;
    precise float v8246 = min(v8244,v8245); precise float v8247 = min(v8243,v8246); precise float v8248 = clamp(v8247,0.0,1.0);
    if (!qcm_f586p_finite3(delta)||!qcm_f586p_finite(v8191)||!qcm_f586p_finite(v8197)||
        !qcm_f586p_finite(v8203)||!qcm_f586p_finite(v8243)||!qcm_f586p_finite(v8244)||
        !qcm_f586p_finite(v8245)) { r.issues=qcm_f586p_nonfinite; return r; }
    precise float v8273 = v8248;
    if (signed_scale28.value<0.0) {
        r.issues=qcm_f586p_gate(scene240y.gate)|qcm_f586p_gate(normal6379.gate);
        if (r.issues!=0u) { return r; }
        if (!qcm_f586p_finite(scene240y.value)||!qcm_f586p_finite3(normal6379.value)) {
            r.issues=qcm_f586p_nonfinite; return r;
        }
        precise float v8252 = scene240y.value*v8207; precise float v8253 = scene240y.value*v8208;
        precise float v8254 = scene240y.value*v8209; precise float v8255 = min(v8253,v8254); precise float v8256 = min(v8252,v8255);
        precise float v8257 = clamp(v8256,0.0,1.0); precise float v8258 = dot(delta,delta);
        if (!qcm_f586p_finite(v8252)||!qcm_f586p_finite(v8253)||!qcm_f586p_finite(v8254)||
            !qcm_f586p_finite(v8258)) { r.issues=qcm_f586p_nonfinite; return r; }
        if (v8258<=0.0) { r.issues=qcm_f586p_domain; return r; }
        precise float v8259 = rsqrt(v8258); precise float3 normalized = delta*v8259;
        precise float v8263 = dot(normal6379.value,normalized); precise float v8264 = v8263*2.5; precise float v8265 = 1.5-v8264;
        if (!qcm_f586p_finite(v8265)) { r.issues=qcm_f586p_nonfinite; return r; }
        precise float v8266 = clamp(v8265,0.0,1.0); bool v8269 = scene240y.value>0.0&&v8257<1.0;
        precise float v8270 = select(v8269, v8266, 1.0); v8273=v8270*v8248;
    }
    precise float v8274 = v8273*amplitude44.value; precise float v8275 = min(prior.remaining,v8274);
    precise float v8276 = select((flags12.value&32768u)!=0u, 1.0, 0.0);
    precise float v8277 = layer_gain.value+1.0; precise float v8278 = v8277-v8276; precise float v8279 = v8275*v8278;
    if (!qcm_f586p_finite(v8274)||!qcm_f586p_finite(v8279)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.weight8279=v8279; r.accepted=v8279>0.0;
    if (r.accepted) {
        r.position8282=float3(camera.x+p.x, camera.y+p.y, camera.z+p.z);
        if (!qcm_f586p_finite3(r.position8282)) { r.issues=qcm_f586p_nonfinite; return r; }
    }
    r.computed=1u; return r;
}

// Original F10176..10309: non-SG path, six ordered planes or word-sentinel bypass.
// position8282 is camera6+original relative position281, not a mesh/object coordinate.
// center8298 is descriptor0+camera6 and is consumed only when sentinel is false.
qcm_F586ProbeHit qcm_f586probe_hit(qcm_F586PGate reach, qcm_F586PWord row_word0, qcm_F586PVec3 position8282, qcm_F586PVec3 direction8059, qcm_F586PVec3 center8298, float4 planes[6], qcm_F586PGate plane_gate) {
    qcm_F586ProbeHit r = (qcm_F586ProbeHit)0;
    r.issues=qcm_f586p_gate(reach)|qcm_f586p_gate(row_word0.gate)|
        qcm_f586p_gate(position8282.gate)|qcm_f586p_gate(direction8059.gate);
    if (r.issues!=0u) { return r; }
    if (!qcm_f586p_finite3(position8282.value)||!qcm_f586p_finite3(direction8059.value)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    r.sentinel8304=row_word0.value==0xffffffffu;
    precise float3 p = position8282.value; precise float3 d = direction8059.value;
    if (r.sentinel8304) {
        precise float v8846 = d.x*131072.0; precise float v8847 = d.y*131072.0; precise float v8848 = d.z*131072.0;
        r.point8856=float3(p.x+v8846, p.y+v8847, p.z+v8848);
        r.direction8853=d;
    } else {
        r.issues=qcm_f586p_gate(center8298.gate)|qcm_f586p_gate(plane_gate);
        if (r.issues!=0u) { return r; }
        if (!qcm_f586p_finite3(center8298.value)) { r.issues=qcm_f586p_nonfinite; return r; }
        precise float distance = 131072.0;
        // Fixed six plane iterations preserve the source order and each branch-only divide.
        for(uint k = 0u;k<6u;k=k+1u) {
            precise float4 plane = planes[k];
            if (!qcm_f586probe_finite4(plane)) { r.issues=qcm_f586p_nonfinite; return r; }
            precise float denominator = dot(d,plane.xyz);
            if (!qcm_f586p_finite(denominator)) { r.issues=qcm_f586p_nonfinite; return r; }
            if (!(denominator<asfloat(0x33d6bf95u))) {
                precise float projection = dot(p,plane.xyz); precise float difference = projection-plane.w;
                precise float numerator = max(abs(difference),0.0); precise float quotient = numerator/denominator;
                if (!qcm_f586p_finite(projection)||!qcm_f586p_finite(difference)||!qcm_f586p_finite(quotient)) {
                    r.issues=qcm_f586p_nonfinite; return r;
                }
                distance=min(distance,abs(quotient));
            }
        }
        precise float v8831 = distance*d.x; precise float v8832 = distance*d.y; precise float v8833 = distance*d.z;
        r.point8856=float3(v8831+p.x, v8832+p.y, v8833+p.z);
        precise float3 relative = r.point8856-center8298.value;
        precise float norm = dot(relative,relative);
        if (!qcm_f586p_finite3(relative)||!qcm_f586p_finite(norm)) { r.issues=qcm_f586p_nonfinite; return r; }
        if (norm<=0.0) { r.issues=qcm_f586p_domain; return r; }
        precise float reciprocal = rsqrt(norm);
        r.direction8853=relative*reciprocal;
    }
    if (!qcm_f586p_finite3(r.point8856)||!qcm_f586p_finite3(r.direction8853)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    r.computed=1u; return r;
}

// Original F10311..10490, selected descriptor representation160==0 and SG selector false.
// row_flags12 contains low14 array index and independent bit14 scale selection.
qcm_F586ProbeArrayPlan qcm_f586probe_array_plan(qcm_F586ProbeHit hit, qcm_F586PGate selected_row, qcm_F586PWord representation160, qcm_F586PWord sg172, qcm_F586PWord scene408x, qcm_F586PWord row_flags12, qcm_F586PScalar smooth6418, qcm_F586PVec3 position8282, qcm_F586PVec3 center8298, qcm_F586PVec4 quaternion48, qcm_F586PVec4 scene240) {
    qcm_F586ProbeArrayPlan r = (qcm_F586ProbeArrayPlan)0;
    r.issues=hit.issues|qcm_f586p_gate(selected_row)|qcm_f586p_gate(representation160.gate)|
        qcm_f586p_gate(sg172.gate)|qcm_f586p_gate(scene408x.gate)|qcm_f586p_gate(row_flags12.gate)|
        qcm_f586p_gate(smooth6418.gate)|qcm_f586p_gate(quaternion48.gate)|qcm_f586p_gate(scene240.gate);
    if (hit.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    if (representation160.value!=0u || (sg172.value!=0u && scene408x.value!=0u)) {
        r.issues=qcm_f586p_unsupported; return r;
    }
    precise float g = smooth6418.value; precise float4 q = quaternion48.value; precise float4 scene = scene240.value;
    if (!qcm_f586p_finite(g)||!qcm_f586p_finite(q.w)||
        !qcm_f586p_finite(scene.x)||!qcm_f586p_finite(scene.z)||!qcm_f586p_finite(scene.w)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    precise float v8893 = g;
    if (!hit.sentinel8304) {
        r.issues=qcm_f586p_gate(position8282.gate)|qcm_f586p_gate(center8298.gate);
        if (r.issues!=0u) { return r; }
        if (!qcm_f586p_finite3(position8282.value)||!qcm_f586p_finite3(center8298.value)) {
            r.issues=qcm_f586p_nonfinite; return r;
        }
        precise float v8862 = g*asfloat(0x400c3e42u); precise float v8863 = v8862+asfloat(0xc077e109u);
        precise float v8864 = v8863*g; precise float v8865 = v8864+asfloat(0x3f2e8b1au);
        precise float v8866 = v8865*g; precise float v8867 = v8866+1.0; precise float v8868 = clamp(v8867,0.0,1.0);
        precise float3 relative_origin = hit.point8856-position8282.value;
        precise float3 relative_center = hit.point8856-center8298.value;
        precise float v8875 = dot(relative_origin,relative_origin); precise float v8876 = dot(relative_center,relative_center);
        precise float v8877 = v8876+asfloat(0x3727c5acu);
        if (!qcm_f586p_finite(v8862)||!qcm_f586p_finite(v8863)||!qcm_f586p_finite(v8864)||
            !qcm_f586p_finite(v8865)||!qcm_f586p_finite(v8866)||!qcm_f586p_finite(v8867)||
            !qcm_f586p_finite3(relative_origin)||!qcm_f586p_finite3(relative_center)||
            !qcm_f586p_finite(v8875)||!qcm_f586p_finite(v8877)) {
            r.issues=qcm_f586p_nonfinite; return r;
        }
        if (v8877<=0.0) { r.issues=qcm_f586p_domain; return r; }
        precise float v8878 = v8875/v8877;
        if (!qcm_f586p_finite(v8878)) { r.issues=qcm_f586p_nonfinite; return r; }
        if (v8878<0.0) { r.issues=qcm_f586p_domain; return r; }
        // For ANY U32 bit pattern, signed ASHR1 is in [-2^30,2^30-1].
        // Adding532487669 stays inside I32, preserving the original nsw obligation.
        int v8879 = asint(v8878); int v8880 = v8879>>1u;
        int v8881 = v8880+532487669; precise float v8882 = asfloat(v8881);
        precise float v8883 = v8882*v8868; precise float v8884 = clamp(v8883,0.0,1.0);
        precise float v8885 = v8884*asfloat(0x404cc0d7u); precise float v8886 = asfloat(0x4088ddecu)-v8885;
        precise float v8887 = v8886*v8884; precise float v8888 = v8887+asfloat(0xc004fb01u);
        precise float v8889 = v8888*v8884; precise float v8890 = v8889+1.0;
        if (!qcm_f586p_finite(v8882)||!qcm_f586p_finite(v8883)||!qcm_f586p_finite(v8890)) {
            r.issues=qcm_f586p_nonfinite; return r;
        }
        v8893=clamp(v8890,0.0,1.0);
    }
    precise float v8894 = v8893*5.0; precise float v8895 = 5.0-v8894;
    precise float3 d = hit.direction8853;
    if (q.w<1.0) {
        if (!qcm_f586p_finite3(q.xyz)) { r.issues=qcm_f586p_nonfinite; return r; }
        precise float v8898 = d.z*q.y; precise float v8899 = d.y*q.z; precise float v8900 = v8898-v8899;
        precise float v8901 = d.x*q.z; precise float v8902 = d.z*q.x; precise float v8903 = v8901-v8902;
        precise float v8904 = d.y*q.x; precise float v8905 = d.x*q.y; precise float v8906 = v8904-v8905;
        precise float v8907 = v8900*2.0; precise float v8908 = v8903*2.0; precise float v8909 = v8906*2.0;
        precise float v8910 = v8907*q.w; precise float v8911 = v8908*q.w; precise float v8912 = v8909*q.w;
        precise float v8913 = v8909*q.y; precise float v8914 = v8908*q.z; precise float v8915 = v8907*q.z;
        precise float v8916 = v8909*q.x; precise float v8917 = v8908*q.x; precise float v8918 = v8907*q.y;
        precise float v8919 = v8913+d.x; precise float v8920 = v8919+v8910; precise float v8921 = v8920-v8914;
        precise float v8922 = d.y-v8916; precise float v8923 = v8922+v8911; precise float v8924 = v8923+v8915;
        precise float v8925 = v8912+d.z; precise float v8926 = v8925-v8918; precise float v8927 = v8926+v8917;
        d=float3(v8921, v8924, v8927);
        if (!qcm_f586p_finite3(d)) { r.issues=qcm_f586p_nonfinite; return r; }
    }
    precise float v8934 = v8895+scene.x; precise float v8935 = max(0.0,v8934);
    precise float v8936 = abs(d.x); precise float v8937 = abs(d.y); precise float v8938 = v8937+v8936;
    precise float v8939 = abs(d.z); precise float v8940 = v8938+v8939;
    if (!qcm_f586p_finite(v8894)||!qcm_f586p_finite(v8934)||!qcm_f586p_finite(v8940)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    if (v8940<=0.0) { r.issues=qcm_f586p_domain; return r; }
    precise float3 oct = d/v8940; precise float2 uv = oct.xy;
    if (oct.z<0.0) {
        precise float v8948 = 1.0-abs(oct.y); precise float v8949 = 1.0-abs(oct.x);
        precise float v8951 = select(oct.x>=0.0, 1.0, -1.0); precise float v8953 = select(oct.y>=0.0, 1.0, -1.0);
        uv=float2(v8948*v8951, v8949*v8953);
    }
    precise float v8961 = uv.x*0.5+0.5; precise float v8962 = uv.y*0.5+0.5;
    precise float v8965 = min(v8935,3.0); precise float v8966 = v8965+2.0; precise float v8967 = exp2(v8966);
    precise float v8969 = v8967*scene.w; precise float v8970 = v8969*2.0; precise float v8971 = 1.0-v8970;
    precise float v8972 = v8971*v8961; precise float v8973 = v8971*v8962;
    precise float v8974 = v8972+v8969; precise float v8975 = v8973+v8969;
    precise float v8976 = -0.0-v8935; precise float v8977 = exp2(v8976); precise float v8978 = v8977*scene.z;
    if (!qcm_f586p_finite(v8969)||!qcm_f586p_finite(v8974)||!qcm_f586p_finite(v8975)||
        !qcm_f586p_finite(v8978)) { r.issues=qcm_f586p_nonfinite; return r; }
    if (v8978==0.0) { r.issues=qcm_f586p_domain; return r; }
    precise float v8979 = 1.0/v8978; precise float v8980 = v8974*v8978; precise float v8981 = v8975*v8978;
    precise float v8982 = v8980-0.5; precise float v8983 = v8981-0.5;
    if (!qcm_f586p_finite(v8979)||!qcm_f586p_finite(v8982)||!qcm_f586p_finite(v8983)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    precise float v8984 = frac(v8982); precise float v8985 = frac(v8983);
    precise float v8986 = v8984*asfloat(0x3e75c28fu); precise float v8987 = v8986+asfloat(0x3f0f5c29u);
    precise float v8988 = v8987*v8984; precise float v8989 = v8988+asfloat(0x3e4ccccdu);
    precise float v8990 = v8986+asfloat(0xbf851eb8u); precise float v8991 = v8990*v8984;
    precise float v8992 = v8991+asfloat(0x3f828f5cu); precise float v8993 = v8984*asfloat(0x3f333333u);
    precise float v8994 = v8993+asfloat(0x3e19999au);
    precise float v8995 = v8985*asfloat(0x3e75c28fu); precise float v8996 = v8995+asfloat(0x3f0f5c29u);
    precise float v8997 = v8996*v8985; precise float v8998 = v8997+asfloat(0x3e4ccccdu);
    precise float v8999 = v8995+asfloat(0xbf851eb8u); precise float v9000 = v8999*v8985;
    precise float v9001 = v9000+asfloat(0x3f828f5cu); precise float v9002 = v8985*asfloat(0x3f333333u);
    precise float v9003 = asfloat(0x3f59999au)-v9002;
    precise float v9004 = v8989*v8979; precise float v9005 = v8974-v9004;
    precise float v9006 = v8992*v8979; precise float v9007 = v9006+v8974;
    precise float v9008 = v8998*v8979; precise float v9009 = v8975-v9008;
    precise float v9010 = v9001*v8979; precise float v9011 = v9010+v8975;
    r.coords[0] = float2(v9005, v9011); r.coords[1] = float2(v9007, v9011); r.coords[2] = float2(v9005, v9009); r.coords[3] = float2(v9007, v9009);
    for(uint k = 0u;k<4u;k=k+1u) {
        if (!qcm_f586p_finite2(r.coords[k])) { r.issues=qcm_f586p_nonfinite; return r; }
    }
    r.layer=row_flags12.value&16383u; r.flags12=row_flags12.value; r.lod=v8935;
    r.weight_x8994=v8994; r.weight_y9003=v9003; r.point8856=hit.point8856;
    r.computed=1u; return r;
}

// Four actual t33-space2/s5 SampleLevel results in source order9012,9016,9020,9024.
// RGB only is consumed. No sRGB/gamma reinterpretation or alpha guard.
qcm_F586ProbeRGB qcm_f586probe_array_finish(qcm_F586ProbeArrayPlan plan, qcm_F586PGate same_plan_samples, float4 texels[4], qcm_F586PScalar signed_scale28, qcm_F586PScalar limit7212, qcm_F586PScalar scene30x) {
    qcm_F586ProbeRGB r = (qcm_F586ProbeRGB)0;
    r.issues=plan.issues|qcm_f586p_gate(same_plan_samples)|
        qcm_f586p_gate(signed_scale28.gate)|qcm_f586p_gate(scene30x.gate);
    if (plan.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    for(uint k = 0u;k<4u;k=k+1u) {
        if (!qcm_f586p_finite3(texels[k].xyz)) { r.issues=qcm_f586p_nonfinite; return r; }
    }
    precise float3 a = texels[0].xyz; precise float3 b = texels[1].xyz; precise float3 c = texels[2].xyz; precise float3 d = texels[3].xyz;
    precise float3 v9028 = d-b; precise float3 v9031 = v9028*plan.weight_y9003;
    precise float3 v9034 = c-a; precise float3 v9037 = v9034*plan.weight_y9003; precise float3 v9040 = v9037+a;
    precise float3 v9043 = b-v9040; precise float3 v9044 = v9043+v9031;
    precise float3 v9049 = v9044*plan.weight_x8994; precise float3 v9052 = v9049+v9040;
    precise float scale = signed_scale28.value;
    if (!qcm_f586p_finite(scale)||!qcm_f586p_finite(scene30x.value)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    precise float v9058 = abs(scale);
    if ((plan.flags12&16384u)!=0u) {
        r.issues=qcm_f586p_gate(limit7212.gate);
        if (r.issues!=0u) { return r; }
        if (!qcm_f586p_finite(limit7212.value)) { r.issues=qcm_f586p_nonfinite; return r; }
        v9058=min(limit7212.value,v9058);
    }
    precise float v9061 = scene30x.value*v9058; r.value=v9061*v9052;
    if (!qcm_f586p_finite3(v9031)||!qcm_f586p_finite3(v9037)||!qcm_f586p_finite3(v9040)||
        !qcm_f586p_finite3(v9044)||!qcm_f586p_finite3(v9052)||!qcm_f586p_finite(v9061)||
        !qcm_f586p_finite3(r.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.computed=1u; return r;
}

// Original F9718..9725, before scene30 gain and the six plane intersections.
qcm_F586ProbeSGView qcm_f586probe_sg_view(qcm_F586ProbeScalar scale, qcm_F586PVec3 relative281) {
    qcm_F586ProbeSGView r = (qcm_F586ProbeSGView)0; r.issues=scale.issues|qcm_f586p_gate(relative281.gate);
    if (scale.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    precise float3 p = relative281.value;
    if (!qcm_f586p_finite3(p)) { r.issues=qcm_f586p_nonfinite; return r; }
    precise float3 negative = float3(-0.0-p.x, -0.0-p.y, -0.0-p.z); precise float norm = dot(negative,negative);
    if (!qcm_f586p_finite(norm)) { r.issues=qcm_f586p_nonfinite; return r; }
    if (norm<=0.0) { r.issues=qcm_f586p_domain; return r; }
    precise float reciprocal = rsqrt(norm); r.view8352=reciprocal*negative;
    if (!qcm_f586p_finite3(r.view8352)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.computed=1u; return r;
}
// Original F9729..9827: SG ALWAYS executes the six planes, including word-sentinel rows.
qcm_F586ProbeSGGeometry qcm_f586probe_sg_geometry(qcm_F586ProbeScalar gain, qcm_F586PGate reach, qcm_F586PVec3 position8282, qcm_F586PVec3 direction8059, float4 planes[6], qcm_F586PGate plane_gate) {
    qcm_F586ProbeSGGeometry r = (qcm_F586ProbeSGGeometry)0;
    r.issues=gain.issues|qcm_f586p_gate(reach)|qcm_f586p_gate(position8282.gate)|
        qcm_f586p_gate(direction8059.gate)|qcm_f586p_gate(plane_gate);
    if (gain.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    precise float3 p = position8282.value; precise float3 d = direction8059.value;
    if (!qcm_f586p_finite3(p)||!qcm_f586p_finite3(d)) { r.issues=qcm_f586p_nonfinite; return r; }
    precise float distance = 131072.0;
    for(uint k = 0u;k<6u;k=k+1u) {
        precise float4 plane = planes[k];
        if (!qcm_f586p_finite4(plane)) { r.issues=qcm_f586p_nonfinite; return r; }
        precise float denominator = dot(d,plane.xyz);
        if (!qcm_f586p_finite(denominator)) { r.issues=qcm_f586p_nonfinite; return r; }
        if (!(denominator<asfloat(0x33d6bf95u))) {
            precise float projection = dot(p,plane.xyz); precise float difference = projection-plane.w;
            precise float numerator = max(abs(difference),0.0); precise float quotient = numerator/denominator;
            if (!qcm_f586p_finite(projection)||!qcm_f586p_finite(difference)||!qcm_f586p_finite(quotient)) {
                r.issues=qcm_f586p_nonfinite; return r;
            }
            distance=min(distance,abs(quotient));
        }
    }
    precise float v8430 = distance*d.y; precise float v8431 = distance*d.z;
    r.distance8429=distance; r.point_y8432=v8430+p.y; r.product_z8431=v8431;
    if (!qcm_f586p_finite(v8431)||!qcm_f586p_finite(r.point_y8432)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    r.computed=1u; return r;
}
// Original F9828..9863. Geometry must be an actual preceding sg_geometry result.
qcm_F586ProbeSGPlan qcm_f586probe_sg_plan(qcm_F586ProbeSGView view, qcm_F586ProbeSGGeometry geometry, qcm_F586PVec3 normal5678, qcm_F586PScalar rough6417) {
    qcm_F586ProbeSGPlan r = (qcm_F586ProbeSGPlan)0;
    r.issues=view.issues|geometry.issues|qcm_f586p_gate(normal5678.gate)|qcm_f586p_gate(rough6417.gate);
    if (view.computed!=1u||geometry.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    precise float3 n = normal5678.value; precise float3 v = view.view8352; precise float rough = rough6417.value;
    if (!qcm_f586p_finite3(n)||!qcm_f586p_finite3(v)||!qcm_f586p_finite(rough)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    precise float v8433 = rough*rough; precise float v8434 = dot(n,v); precise float v8435 = clamp(v8434,0.0,1.0);
    if (!qcm_f586p_finite3(v)||!qcm_f586p_finite(v8433)||!qcm_f586p_finite(v8434)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    r.rough_uv=float2(clamp(v8433,0.0,1.0), 0.5);
    float3 dirs[6] = {float3(1.0, 0.0, 0.0), float3(-1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, -1.0, 0.0), float3(0.0, 0.0, 1.0), float3(0.0, 0.0, -1.0)};
    for(uint k = 0u;k<6u;k=k+1u) {
        precise float v8459 = dot(n,dirs[k]); precise float v8460 = dot(v,dirs[k]);
        precise float v8461 = v8459*0.5; precise float v8462 = v8461+0.5;
        precise float v8463 = v8460*0.5; precise float v8464 = v8463+0.5;
        r.angular_uvw[k]=float3(v8462, v8464, clamp(v8435,0.0,1.0));
        if (!qcm_f586p_finite3(r.angular_uvw[k])) { r.issues=qcm_f586p_nonfinite; return r; }
    }
    r.view8352=v; r.nv8435=v8435; r.rough_squared8433=v8433;
    r.computed=1u; return r;
}
// Original F9892..9894, after the six ordered base terms and before analytical lobes.
qcm_F586ProbePoint qcm_f586probe_sg_point(qcm_F586ProbeSGGeometry geometry, qcm_F586ProbeRGB base6, qcm_F586PVec3 position8282, qcm_F586PVec3 direction8059) {
    qcm_F586ProbePoint r = (qcm_F586ProbePoint)0;
    r.issues=geometry.issues|base6.issues|qcm_f586p_gate(position8282.gate)|qcm_f586p_gate(direction8059.gate);
    if (geometry.computed!=1u||base6.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    precise float3 d = direction8059.value; precise float3 p = position8282.value;
    precise float v8493 = geometry.distance8429*d.x; precise float v8494 = v8493+p.x;
    precise float v8495 = geometry.product_z8431+p.z;
    r.value=float3(v8494, geometry.point_y8432, v8495);
    if (!qcm_f586p_finite3(r.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.computed=1u; return r;
}

// Original F9839..9843 initial accumulator, available only after an actual valid plan.
qcm_F586ProbeRGB qcm_f586probe_sg_begin(qcm_F586ProbeSGPlan plan) {
    qcm_F586ProbeRGB r = (qcm_F586ProbeRGB)0; r.issues=plan.issues;
    if (plan.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    r.value=((float3)(0.0)); r.computed=1u; return r;
}
// One ordered original SG LUT/packed-RGB accumulation step, F9863..9886.
// Caller executes k0..5 in order; this returned value is NOT complete R or complete SG.
qcm_F586ProbeRGB qcm_f586probe_sg_base_step(qcm_F586ProbeSGPlan plan, qcm_F586PWord axis, qcm_F586PGate same_plan_samples, float4 rough_coeff, float4 angular_coeff, qcm_F586PWord4 packed176, qcm_F586ProbeRGB prior) {
    qcm_F586ProbeRGB r = (qcm_F586ProbeRGB)0;
    r.issues=plan.issues|prior.issues|qcm_f586p_gate(axis.gate)|
        qcm_f586p_gate(same_plan_samples)|qcm_f586p_gate(packed176.gate);
    if (plan.computed!=1u||prior.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    if (axis.value>=6u) { r.issues=qcm_f586p_unsupported; return r; }
    if (!qcm_f586p_finite4(rough_coeff)||!qcm_f586p_finite4(angular_coeff)||
        !qcm_f586p_finite3(prior.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    precise float v8471 = dot(angular_coeff,rough_coeff); precise float v8472 = max(v8471,0.0);
    uint h0 = packed176.value.x&65535u; uint h1 = packed176.value.x>>16u;
    uint h2 = packed176.value.y&65535u;
    r.issues=qcm_f586p_half_issues(h0)|qcm_f586p_half_issues(h1)|qcm_f586p_half_issues(h2);
    if (r.issues!=0u) { return r; }
    precise float2 c01 = float2(f16tof32((packed176.value.x) & 65535u), f16tof32((packed176.value.x) >> 16u)); precise float2 c23 = float2(f16tof32((packed176.value.y) & 65535u), f16tof32((packed176.value.y) >> 16u));
    precise float v8484 = c01.x*v8472; precise float v8485 = c01.y*v8472; precise float v8486 = c23.x*v8472;
    r.value=float3(v8484+prior.value.x, v8485+prior.value.y, v8486+prior.value.z);
    if (!qcm_f586p_finite(v8471)||!qcm_f586p_finite3(r.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.computed=1u; return r;
}

// Original F9710..9717, selected scale before view. Abs8301 is an earlier raw-prelude obligation.
qcm_F586ProbeScalar qcm_f586probe_sg_scale(qcm_F586PWord flags12, qcm_F586PScalar scale28, qcm_F586PScalar limit7212) {
    qcm_F586ProbeScalar r = (qcm_F586ProbeScalar)0;
    r.issues=qcm_f586p_gate(flags12.gate)|qcm_f586p_gate(scale28.gate);
    if (r.issues!=0u) { return r; }
    if (!qcm_f586p_finite(scale28.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    precise float v8346 = abs(scale28.value);
    if ((flags12.value&16384u)!=0u) {
        r.issues=qcm_f586p_gate(limit7212.gate);
        if (r.issues!=0u) { return r; }
        if (!qcm_f586p_finite(limit7212.value)) { r.issues=qcm_f586p_nonfinite; return r; }
        v8346=min(limit7212.value,v8346);
    }
    r.value=v8346; r.computed=1u; return r;
}
// Original F9726..9728 after the original view producer, before all six planes.
qcm_F586ProbeScalar qcm_f586probe_sg_gain(qcm_F586ProbeScalar scale, qcm_F586ProbeSGView view, qcm_F586PScalar scene30x) {
    qcm_F586ProbeScalar r = (qcm_F586ProbeScalar)0;
    r.issues=scale.issues|view.issues|qcm_f586p_gate(scene30x.gate);
    if (scale.computed!=1u||view.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    if (!qcm_f586p_finite(scene30x.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.value=scene30x.value*scale.value;
    if (!qcm_f586p_finite(r.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.computed=1u; return r;
}

// Original F9891..10174: reflected frame, four mandatory analytical lobes and both visibility terms.
// packed_direction[j] is descriptor bytes176+8*(6+j); packed_rgb[j] is208+8*(6+j).
// gain must be the actual earlier sg_gain result. Returned RGB is row8754, not final9699.
qcm_F586ProbeRGB qcm_f586probe_sg_finish(qcm_F586ProbeSGPlan plan, qcm_F586ProbeRGB base6, qcm_F586ProbePoint point_value, qcm_F586ProbeScalar gain, qcm_F586PVec3 normal5678, qcm_F586PVec3 relative281, qcm_F586PVec3 descriptor0, qcm_F586PWord sentinel_word0, qcm_F586PGate same_row, uint2 packed_direction[4], uint2 packed_rgb[4]) {
    qcm_F586ProbeRGB r = (qcm_F586ProbeRGB)0;
    r.issues=plan.issues|base6.issues|point_value.issues|gain.issues|qcm_f586p_gate(normal5678.gate)|
        qcm_f586p_gate(relative281.gate)|qcm_f586p_gate(sentinel_word0.gate)|qcm_f586p_gate(same_row);
    if (plan.computed!=1u||base6.computed!=1u||point_value.computed!=1u||gain.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    precise float3 n = normal5678.value; precise float3 v = plan.view8352;
    bool sentinel = sentinel_word0.value==0xffffffffu;
    if (!qcm_f586p_finite3(n)||!qcm_f586p_finite3(relative281.value)||!qcm_f586p_finite3(base6.value)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    if (!sentinel) {
        r.issues=qcm_f586p_gate(descriptor0.gate);
        if (r.issues!=0u) { return r; }
        if (!qcm_f586p_finite3(descriptor0.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    }
    precise float v8496 = plan.rough_squared8433*plan.rough_squared8433;
    precise float v8497 = max(v8496,asfloat(0x3727c5acu)); precise float v8498 = 2.0/v8497;
    precise float v8499 = -0.0-v.x; precise float v8500 = -0.0-v.y; precise float v8501 = -0.0-v.z;
    precise float v8502 = dot(float3(v8499, v8500, v8501),n); precise float v8503 = v8502*2.0;
    precise float v8504 = v8503*n.x; precise float v8505 = v8503*n.y; precise float v8506 = v8503*n.z;
    precise float v8507 = v8499-v8504; precise float v8508 = v8500-v8505; precise float v8509 = v8501-v8506;
    precise float3 reflected = float3(v8507, v8508, v8509); precise float v8510 = dot(reflected,reflected);
    if (!qcm_f586p_finite(v8496)||!qcm_f586p_finite(v8498)||!qcm_f586p_finite(v8510)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    if (v8510<=0.0) { r.issues=qcm_f586p_domain; return r; }
    precise float v8511 = rsqrt(v8510); precise float3 direction = reflected*v8511;
    precise float v8517 = direction.z*n.y-direction.y*n.z;
    precise float v8520 = direction.x*n.z-direction.z*n.x;
    precise float v8523 = direction.y*n.x-direction.x*n.y;
    precise float3 tangent_raw = float3(v8517, v8520, v8523);
    precise float v8524 = dot(tangent_raw,tangent_raw);
    if (!qcm_f586p_finite(v8524)) { r.issues=qcm_f586p_nonfinite; return r; }
    if (v8524<asfloat(0x358637bdu)) {
        bool v8528 = abs(direction.z)<asfloat(0x3f7fbe77u);
        precise float v8529 = select(v8528, 0.0, 1.0); precise float v8530 = select(v8528, 1.0, 0.0);
        precise float v8531 = v8529*direction.z; precise float v8532 = v8530*direction.y;
        precise float v8533 = v8531-v8532; precise float v8534 = v8530*direction.x;
        precise float v8535 = direction.x*v8529; precise float v8536 = -0.0-v8535;
        tangent_raw=float3(v8533, v8534, v8536);
    }
    precise float v8541 = dot(tangent_raw,tangent_raw);
    if (!qcm_f586p_finite(v8541)) { r.issues=qcm_f586p_nonfinite; return r; }
    if (v8541<=0.0) { r.issues=qcm_f586p_domain; return r; }
    precise float v8542 = rsqrt(v8541); precise float3 tangent = v8542*tangent_raw;
    precise float v8548 = tangent.z*direction.y-tangent.y*direction.z;
    precise float v8551 = tangent.x*direction.z-tangent.z*direction.x;
    precise float v8554 = tangent.y*direction.x-tangent.x*direction.y;
    precise float3 bitangent_raw = float3(v8548, v8551, v8554); precise float v8555 = dot(bitangent_raw,bitangent_raw);
    if (!qcm_f586p_finite(v8555)) { r.issues=qcm_f586p_nonfinite; return r; }
    if (v8555<=0.0) { r.issues=qcm_f586p_domain; return r; }
    precise float v8556 = rsqrt(v8555); precise float3 bitangent = bitangent_raw*v8556;
    precise float v8560 = dot(v,n); precise float v8561 = max(v8560,asfloat(0x38d1b717u));
    precise float v8562 = v8561*v8561; precise float v8563 = v8562*8.0; precise float v8564 = v8498/v8563;
    precise float v8565 = v8498*0.125; precise float v8566 = asfloat(0x3eb04983u)/v8497;
    if (!qcm_f586p_finite(v8560)||!qcm_f586p_finite(v8562)||!qcm_f586p_finite(v8563)||
        !qcm_f586p_finite(v8564)||!qcm_f586p_finite(v8565)||!qcm_f586p_finite(v8566)) {
        r.issues=qcm_f586p_nonfinite; return r;
    }
    precise float3 accum = base6.value;
    for(uint j = 0u;j<4u;j=j+1u) {
        uint2 a = packed_direction[j]; uint2 b = packed_rgb[j];
        r.issues=qcm_f586p_half_issues(a.x&65535u)|qcm_f586p_half_issues(a.x>>16u)|
            qcm_f586p_half_issues(a.y&65535u)|qcm_f586p_half_issues(a.y>>16u)|
            qcm_f586p_half_issues(b.x&65535u)|qcm_f586p_half_issues(b.x>>16u)|
            qcm_f586p_half_issues(b.y&65535u)|qcm_f586p_half_issues(b.y>>16u);
        if (r.issues!=0u) { return r; }
        precise float2 a01 = float2(f16tof32((a.x) & 65535u), f16tof32((a.x) >> 16u)); precise float2 a23 = float2(f16tof32((a.y) & 65535u), f16tof32((a.y) >> 16u));
        precise float2 b01 = float2(f16tof32((b.x) & 65535u), f16tof32((b.x) >> 16u)); precise float2 b23 = float2(f16tof32((b.y) & 65535u), f16tof32((b.y) >> 16u));
        precise float3 original_direction = float3(a01, a23.x); precise float original_shape = a23.y;
        precise float3 rgb = float3(b01, b23.x); precise float distance = b23.y;
        precise float3 lobe_direction = original_direction; precise float shape = original_shape;
        if (!sentinel) {
            precise float v8598 = original_direction.x*distance; precise float v8599 = original_direction.y*distance;
            precise float v8600 = original_direction.z*distance;
            precise float v8601 = descriptor0.value.x-relative281.value.x; precise float v8602 = v8601+v8598;
            precise float v8603 = descriptor0.value.y-relative281.value.y; precise float v8604 = v8603+v8599;
            precise float v8605 = descriptor0.value.z-relative281.value.z; precise float v8606 = v8605+v8600;
            precise float3 corrected = float3(v8602, v8604, v8606); precise float v8607 = dot(corrected,corrected);
            if (!qcm_f586p_finite(v8607)) { r.issues=qcm_f586p_nonfinite; return r; }
            if (v8607<=0.0) { r.issues=qcm_f586p_domain; return r; }
            precise float v8608 = rsqrt(v8607); precise float3 normalized = corrected*v8608;
            precise float v8612 = original_shape+(-4.0); precise float v8613 = v8612*asfloat(0x3c042108u);
            precise float v8614 = clamp(v8613,0.0,1.0); precise float v8615 = v8614*asfloat(0x3eccccccu);
            precise float v8616 = v8615+0.5; precise float3 difference = normalized-original_direction;
            precise float3 interpolation = v8616*difference; precise float3 mixed = interpolation+original_direction;
            precise float v8626 = dot(mixed,mixed);
            if (!qcm_f586p_finite(v8626)) { r.issues=qcm_f586p_nonfinite; return r; }
            if (v8626<=0.0) { r.issues=qcm_f586p_domain; return r; }
            precise float v8627 = rsqrt(v8626); lobe_direction=mixed*v8627;
            precise float v8631 = v8598*v8598; precise float v8632 = v8599*v8599; precise float v8633 = v8632+v8631;
            precise float v8634 = v8600*v8600; precise float v8635 = v8633+v8634;
            if (!qcm_f586p_finite(v8635)) { r.issues=qcm_f586p_nonfinite; return r; }
            if (v8635<0.0) { r.issues=qcm_f586p_domain; return r; }
            precise float v8636 = sqrt(v8635);
            precise float v8637 = max(v8636,asfloat(0x3a83126fu));
            precise float v8638 = v8602*v8602; precise float v8639 = v8604*v8604; precise float v8640 = v8639+v8638;
            precise float v8641 = v8606*v8606; precise float v8642 = v8640+v8641;
            if (!qcm_f586p_finite(v8642)) { r.issues=qcm_f586p_nonfinite; return r; }
            if (v8642<0.0) { r.issues=qcm_f586p_domain; return r; }
            precise float v8643 = sqrt(v8642);
            precise float v8644 = max(v8643,asfloat(0x3a83126fu)); precise float v8646 = v8644*v8644;
            precise float v8647 = v8637*v8637; precise float v8648 = v8646/v8647;
            precise float v8654 = max(v8648,1.0);
            if (original_shape>4.0) { v8654=max(v8648,asfloat(0x3a83126fu)); }
            precise float v8655 = min(v8654,4.0); shape=v8655*original_shape;
            if (!qcm_f586p_finite(v8648)||!qcm_f586p_finite3(lobe_direction)||!qcm_f586p_finite(shape)) {
                r.issues=qcm_f586p_nonfinite; return r;
            }
        }
        precise float v8662 = lobe_direction.x*shape; precise float v8663 = lobe_direction.y*shape; precise float v8664 = lobe_direction.z*shape;
        precise float v8665 = n.x*asfloat(0x40088312u); precise float v8666 = n.y*asfloat(0x40088312u);
        precise float v8667 = n.z*asfloat(0x40088312u);
        precise float v8668 = v8662+v8665; precise float v8669 = v8663+v8666; precise float v8670 = v8664+v8667;
        precise float v8671 = v8668*v8668; precise float v8672 = v8669*v8669; precise float v8673 = v8672+v8671;
        precise float v8674 = v8670*v8670; precise float v8675 = v8673+v8674;
        if (!qcm_f586p_finite(v8675)) { r.issues=qcm_f586p_nonfinite; return r; }
        if (v8675<0.0) { r.issues=qcm_f586p_domain; return r; }
        precise float v8676 = sqrt(v8675);
        precise float v8677 = max(v8676,asfloat(0x358637bdu));
        precise float3 aligned = float3(v8668/v8677, v8669/v8677, v8670/v8677);
        precise float v8681 = asfloat(0xc0088312u)-shape; precise float v8682 = v8681+v8676;
        precise float v8683 = v8682*asfloat(0x3fb8aa3bu); precise float v8684 = exp2(v8683);
        precise float v8685 = v8676*0.5; precise float v8686 = v8685*v8564; precise float v8687 = v8685+v8564;
        precise float v8688 = max(v8687,asfloat(0x358637bdu)); precise float v8689 = v8686/v8688;
        precise float v8690 = v8685*v8565; precise float v8691 = v8685+v8565;
        precise float v8692 = max(v8691,asfloat(0x358637bdu)); precise float v8693 = v8690/v8692;
        precise float v8694 = v8687*v8691; precise float v8695 = max(v8694,asfloat(0x322bcc77u));
        if (!qcm_f586p_finite(v8694)) { r.issues=qcm_f586p_nonfinite; return r; }
        if (v8695<=0.0) { r.issues=qcm_f586p_domain; return r; }
        precise float v8696 = sqrt(v8695); precise float v8697 = asfloat(0x40490fdbu)/v8696;
        precise float v8698 = dot(direction,aligned); precise float v8699 = clamp(v8698,0.0,1.0);
        precise float v8700 = dot(aligned,tangent); precise float v8701 = dot(aligned,bitangent);
        precise float v8702 = v8701*v8701; precise float v8703 = v8702*v8693;
        precise float v8704 = v8700*v8700; precise float v8705 = v8704*v8689; precise float v8706 = -0.0-v8705;
        precise float v8707 = v8706-v8703; precise float v8708 = v8707*asfloat(0x3fb8aa3bu); precise float v8709 = exp2(v8708);
        precise float v8710 = v8684*v8566;
        precise float v8711 = v8710*rgb.x; precise float v8712 = v8711*v8697; precise float v8713 = v8712*v8699; precise float v8714 = v8713*v8709;
        precise float v8715 = v8710*rgb.y; precise float v8716 = v8715*v8697; precise float v8717 = v8716*v8699; precise float v8718 = v8717*v8709;
        precise float v8719 = v8710*rgb.z; precise float v8720 = v8719*v8697; precise float v8721 = v8720*v8699; precise float v8722 = v8721*v8709;
        accum=float3(v8714+accum.x, v8718+accum.y, v8722+accum.z);
        if (!qcm_f586p_finite(v8675)||!qcm_f586p_finite(v8683)||!qcm_f586p_finite(v8684)||
            !qcm_f586p_finite(v8687)||!qcm_f586p_finite(v8691)||!qcm_f586p_finite(v8694)||
            !qcm_f586p_finite(v8697)||!qcm_f586p_finite3(aligned)||!qcm_f586p_finite(v8708)||
            !qcm_f586p_finite(v8710)||!qcm_f586p_finite3(accum)) { r.issues=qcm_f586p_nonfinite; return r; }
    }
    precise float v8729 = max(v8496,asfloat(0x3caaaaabu)); precise float v8730 = dot(n,direction);
    precise float v8731 = clamp(v8730,0.0,1.0); precise float v8732 = 1.0-v8729; precise float v8733 = v8731*v8731;
    precise float v8734 = v8733*v8732; precise float v8735 = v8734+v8729;
    if (!qcm_f586p_finite(v8735)) { r.issues=qcm_f586p_nonfinite; return r; }
    if (v8735<0.0) { r.issues=qcm_f586p_domain; return r; }
    precise float v8736 = sqrt(v8735); precise float v8737 = v8736+v8731; precise float v8738 = max(v8737,asfloat(0x3a83126fu));
    precise float v8739 = 1.0/v8738; precise float v8740 = plan.nv8435*plan.nv8435;
    precise float v8741 = v8740*v8732; precise float v8742 = v8741+v8729;
    if (!qcm_f586p_finite(v8742)) { r.issues=qcm_f586p_nonfinite; return r; }
    if (v8742<0.0) { r.issues=qcm_f586p_domain; return r; }
    precise float v8743 = sqrt(v8742); precise float v8744 = v8743+plan.nv8435; precise float v8745 = max(v8744,asfloat(0x3a83126fu));
    precise float v8746 = 1.0/v8745; precise float v8747 = v8746*v8739;
    precise float3 raw = v8747*accum; precise float3 nonnegative = max(raw,((float3)(0.0))); r.value=nonnegative*gain.value;
    if (!qcm_f586p_finite(v8735)||!qcm_f586p_finite(v8742)||!qcm_f586p_finite(v8747)||
        !qcm_f586p_finite3(raw)||!qcm_f586p_finite3(r.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.computed=1u; return r;
}

// Original scene235.y/flags3891/scene234.x branch, F8556..8579.
// Coordinates must already be original validated unsigned screen6641/6642 and layer113.
qcm_F586ProbeSSRPlan qcm_f586probe_ssr_plan(qcm_F586PScalar scene235y, qcm_F586PWord flags3891, qcm_F586PWord scene234x, qcm_F586PWord screen6641, qcm_F586PWord screen6642, qcm_F586PWord layer113) {
    qcm_F586ProbeSSRPlan r = (qcm_F586ProbeSSRPlan)0;
    r.issues=qcm_f586p_gate(scene235y.gate)|qcm_f586p_gate(flags3891.gate)|qcm_f586p_gate(scene234x.gate);
    if (r.issues!=0u) { return r; }
    if (!qcm_f586p_finite(scene235y.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.required=scene235y.value<1.0&&((flags3891.value&64u)==0u||(scene234x.value&1024u)!=0u);
    if (r.required) {
        r.issues=qcm_f586p_gate(screen6641.gate)|qcm_f586p_gate(screen6642.gate)|qcm_f586p_gate(layer113.gate);
        if (r.issues!=0u) { return r; }
        r.coord=uint3(screen6641.value>>1u, screen6642.value>>1u, layer113.value);
    }
    r.computed=1u; return r;
}
// Original F8580..8596 only; SSR values are not linear-radiance RGB by this carrier alone.
qcm_F586ProbeSSR qcm_f586probe_ssr_load(qcm_F586ProbeSSRPlan plan, qcm_F586PGate same_plan_load, float4 texel, qcm_F586PWord flags3891) {
    qcm_F586ProbeSSR r = (qcm_F586ProbeSSR)0;
    r.issues=plan.issues|qcm_f586p_gate(flags3891.gate);
    if (plan.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    if (plan.required) {
        r.issues=qcm_f586p_gate(same_plan_load);
        if (r.issues!=0u) { return r; }
        if (!qcm_f586p_finite3(texel.xyz)) { r.issues=qcm_f586p_nonfinite; return r; }
        r.rgb7330=texel.xyz;
        uint shifted = flags3891.value>>2u;
        r.state7333=select((shifted&7u)!=2u&&(shifted&3u)!=1u, 1u, 0u);
    } else { r.rgb7330=float3(1.0, 0.0, 1.0); r.state7333=0u; }
    r.computed=1u; return r;
}

// Original F9424..9432 start values, only for a qualified real or declared authored list start.
qcm_F586ProbeFold qcm_f586probe_fold_begin(qcm_F586PGate list_start) {
    qcm_F586ProbeFold r = (qcm_F586ProbeFold)0; r.issues=qcm_f586p_gate(list_start);
    if (r.issues!=0u) { return r; }
    r.radiance=((float3)(0.0)); r.remaining=1.0; r.strongest_weight=0.0;
    r.strongest_point=((float3)(0.0)); r.computed=1u; return r;
}
// One accepted selected-row update F10849..10867; no fabricated descriptor population.
qcm_F586ProbeFold qcm_f586probe_fold(qcm_F586ProbeFold prior, qcm_F586ProbeRGB row_rgb, qcm_F586ProbeRow row, qcm_F586PVec3 point9347) {
    qcm_F586ProbeFold r = prior;
    r.issues=prior.issues|row.issues;
    if (prior.computed!=1u||row.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { r.computed=0u; return r; }
    if (!row.accepted) { return r; }
    r.issues=row_rgb.issues|qcm_f586p_gate(point9347.gate);
    if (row_rgb.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { r.computed=0u; return r; }
    precise float weight = row.weight8279;
    if (!qcm_f586p_finite(weight)||!qcm_f586p_finite(prior.remaining)||
        !qcm_f586p_finite(prior.strongest_weight)||!qcm_f586p_finite3(prior.radiance)||
        !qcm_f586p_finite3(row_rgb.value)||!qcm_f586p_finite3(point9347.value)) {
        r.issues=qcm_f586p_nonfinite; r.computed=0u; return r;
    }
    if (weight<=0.0) { r.issues=qcm_f586p_domain; r.computed=0u; return r; }
    precise float3 weighted = row_rgb.value*weight; r.radiance=weighted+prior.radiance;
    if (weight>=prior.strongest_weight) { r.strongest_weight=weight; r.strongest_point=point9347.value; }
    r.remaining=prior.remaining-weight;
    if (!qcm_f586p_finite3(weighted)||!qcm_f586p_finite3(r.radiance)||!qcm_f586p_finite(r.remaining)) {
        r.issues=qcm_f586p_nonfinite; r.computed=0u; return r;
    }
    r.computed=1u; return r;
}

// Original F10949..10977. The following class501==3 branch is NOT handled here.
qcm_F586ProbeRGB qcm_f586probe_ssr_mix(qcm_F586ProbeFold fold, qcm_F586PWord flags3891, qcm_F586ProbeSSR ssr, qcm_F586PVec2 scene235xy, qcm_F586PScalar rough6417) {
    qcm_F586ProbeRGB r = (qcm_F586ProbeRGB)0;
    r.issues=fold.issues|ssr.issues|qcm_f586p_gate(flags3891.gate);
    if (fold.computed!=1u||ssr.computed!=1u) { r.issues=r.issues|qcm_f586p_missing; }
    if (r.issues!=0u) { return r; }
    precise float3 rgb = fold.radiance;
    if (!qcm_f586p_finite3(rgb)) { r.issues=qcm_f586p_nonfinite; return r; }
    precise float v9434 = dot(rgb,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    bool grayscale = (flags3891.value&1u)!=0u;
    precise float3 selected = float3(select(grayscale, 0.0, rgb.x), select(grayscale, v9434, rgb.y), select(grayscale, 0.0, rgb.z));
    if (!qcm_f586p_finite(v9434)) { r.issues=qcm_f586p_nonfinite; return r; }
    if (ssr.state7333!=0u) {
        r.issues=qcm_f586p_gate(scene235xy.gate)|qcm_f586p_gate(rough6417.gate);
        if (r.issues!=0u) { return r; }
        if (!qcm_f586p_finite2(scene235xy.value)||!qcm_f586p_finite(rough6417.value)||
            !qcm_f586p_finite3(ssr.rgb7330)) { r.issues=qcm_f586p_nonfinite; return r; }
        precise float v9442 = scene235xy.value.x*rough6417.value; precise float v9444 = v9442+scene235xy.value.y;
        if (!qcm_f586p_finite(v9442)||!qcm_f586p_finite(v9444)) { r.issues=qcm_f586p_nonfinite; return r; }
        precise float v9445 = clamp(v9444,0.0,1.0); precise float3 difference = selected-ssr.rgb7330;
        precise float3 weighted = v9445*difference; selected=weighted+ssr.rgb7330;
        if (!qcm_f586p_finite3(difference)||!qcm_f586p_finite3(weighted)) { r.issues=qcm_f586p_nonfinite; return r; }
    }
    r.value=selected;
    if (!qcm_f586p_finite3(r.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.computed=1u; return r;
}