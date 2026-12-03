// requires: qcm_character_2e05_frame
struct qcm_Character2e05WeatherNormal { float3 value;float3 signed_n198;float3 t2083;float3 b2086;uint computed;uint issues; };
qcm_Character2e05WeatherNormal qcm_Character2e05WeatherNormal_make(float3 value, float3 signed_n198, float3 t2083, float3 b2086, uint computed, uint issues) { qcm_Character2e05WeatherNormal result_struct = {value, signed_n198, t2083, b2086, computed, issues}; return result_struct; }
qcm_Character2e05WeatherNormal qcm_character_2e05_weather_normal_frame(float3 raw_n, float3 raw_t, float tw,
    bool front, uint prefix_y, float2 xy) {
    if (!qcm_character_finite3(raw_n) || !qcm_character_finite3(raw_t)
        || !qcm_character_finite(tw) || !qcm_character_finite2(xy)) {
        return qcm_Character2e05WeatherNormal_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    precise float face_sign = select(front, 1.0, -1.0);
    precise float3 signed_n = raw_n*face_sign;
    precise float3 raw_b = cross(raw_n,raw_t)*tw;
    precise float xy2 = dot(xy,xy);
    precise float z_term = xy2*asfloat(0x3f19999au);
    precise float z = 1.0-z_term;
    precise float3 local = float3(xy, z);
    precise float local_length2 = dot(local,local);
    if (!qcm_character_finite3(signed_n) || !qcm_character_finite3(raw_b)
        || !qcm_character_finite(xy2) || !qcm_character_finite(z_term)
        || !qcm_character_finite(z) || !qcm_character_finite(local_length2)) {
        return qcm_Character2e05WeatherNormal_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    if (local_length2<=0.0) { return qcm_Character2e05WeatherNormal_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0u,qcm_character_DOMAIN); }
    precise float local_inverse = rsqrt(local_length2);
    precise float3 local_n = local*local_inverse;
    precise float tb_sign = select(!front && ((prefix_y&4096u)!=0u), -1.0, 1.0);
    precise float3 t = raw_t*tb_sign;
    precise float3 b = raw_b*tb_sign;
    precise float3 n_term = local_n.z*signed_n;
    precise float3 t_term = local_n.x*t;
    precise float3 nt = t_term+n_term;
    precise float3 b_term = local_n.y*b;
    precise float3 composed = nt+b_term;
    precise float composed_length2 = dot(composed,composed);
    if (!qcm_character_finite(local_inverse) || !qcm_character_finite3(local_n)
        || !qcm_character_finite3(t) || !qcm_character_finite3(b)
        || !qcm_character_finite3(n_term) || !qcm_character_finite3(t_term)
        || !qcm_character_finite3(nt) || !qcm_character_finite3(b_term)
        || !qcm_character_finite3(composed) || !qcm_character_finite(composed_length2)) {
        return qcm_Character2e05WeatherNormal_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    if (composed_length2<=0.0) { return qcm_Character2e05WeatherNormal_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0u,qcm_character_DOMAIN); }
    precise float composed_inverse = rsqrt(composed_length2);
    precise float3 result = composed*composed_inverse;
    if (!qcm_character_finite(composed_inverse) || !qcm_character_finite3(result)) {
        return qcm_Character2e05WeatherNormal_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    return qcm_Character2e05WeatherNormal_make(result,signed_n,t,b,1u,0u);
}

// Own PS2e05 SSA4362..4672. Strict normative Log-zero reference, not fast/native.
// No textures here. Plans carry coordinates/gradients and actual caller samples
// are consumed exactly once by their matching successful source plan.
struct qcm_Character2e05WeatherScalar { float value; uint tag; uint computed; uint issues; };
qcm_Character2e05WeatherScalar qcm_Character2e05WeatherScalar_make(float value, uint tag, uint computed, uint issues) { qcm_Character2e05WeatherScalar result_struct = {value, tag, computed, issues}; return result_struct; }
// tag0 finite, tag1 negative infinity SEMANTIC LABEL. No nonfinite float packet.
qcm_Character2e05WeatherScalar qcm_character_2e05_weather_log(float x) {
    if (!qcm_character_finite(x)) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_NONFINITE); }
    if (x<0.0) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_DOMAIN); }
    if (x==0.0) { return qcm_Character2e05WeatherScalar_make(0.0,1u,1u,0u); }
    precise float v = log2(x);
    if (!qcm_character_finite(v)) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_NONFINITE); }
    return qcm_Character2e05WeatherScalar_make(v,0u,1u,0u);
}
qcm_Character2e05WeatherScalar qcm_character_2e05_weather_log_scale(qcm_Character2e05WeatherScalar x,
    float scale) {
    if (x.computed!=1u || x.issues!=0u) { return x; }
    if (!qcm_character_finite(scale)) {
        return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_NONFINITE);
    }
    if (x.tag==1u) {
        if (scale<=0.0) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_DOMAIN); }
        return qcm_Character2e05WeatherScalar_make(0.0,1u,1u,0u);
    }
    if (x.tag!=0u) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_DOMAIN); }
    precise float value = x.value*scale;
    if (!qcm_character_finite(value)) {
        return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_NONFINITE);
    }
    return qcm_Character2e05WeatherScalar_make(value,0u,1u,0u);
}
qcm_Character2e05WeatherScalar qcm_character_2e05_weather_log_add(qcm_Character2e05WeatherScalar x,
    float bias) {
    if (x.computed!=1u || x.issues!=0u) { return x; }
    if (!qcm_character_finite(bias)) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_NONFINITE); }
    if (x.tag==1u) { return qcm_Character2e05WeatherScalar_make(0.0,1u,1u,0u); }
    if (x.tag!=0u) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_DOMAIN); }
    precise float value = x.value+bias;
    if (!qcm_character_finite(value)) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_NONFINITE); }
    return qcm_Character2e05WeatherScalar_make(value,0u,1u,0u);
}
bool qcm_character_2e05_weather_log_less(qcm_Character2e05WeatherScalar x,float y) {
    return x.tag==1u || x.value<y;
}
bool qcm_character_2e05_weather_log_greater(qcm_Character2e05WeatherScalar x,float y) {
    return x.tag==0u && x.value>y;
}
// Own4449->4450->4451. Zero exponent at Log-zero is indeterminate, not pow(0,0)=1.
qcm_Character2e05WeatherScalar qcm_character_2e05_weather_power(float x,float e) {
    qcm_Character2e05WeatherScalar logarithm = qcm_character_2e05_weather_log(x);
    if (logarithm.computed!=1u || logarithm.issues!=0u) { return logarithm; }
    if (!qcm_character_finite(e)) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_NONFINITE); }
    if (logarithm.tag==1u) {
        if (e==0.0) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_DOMAIN); }
        if (e<0.0) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_NONFINITE); }
        return qcm_Character2e05WeatherScalar_make(0.0,0u,1u,0u);
    }
    precise float multiplied = logarithm.value*e;
    if (!qcm_character_finite(multiplied)) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_NONFINITE); }
    precise float v = exp2(multiplied);
    if (!qcm_character_finite(v)) { return qcm_Character2e05WeatherScalar_make(0.0,0u,0u,qcm_character_NONFINITE); }
    return qcm_Character2e05WeatherScalar_make(v,0u,1u,0u);
}
struct qcm_Character2e05WeatherProjection {
    float2 uv; float gradient4393; bool choose_x; bool choose_xy;
    uint computed;uint issues;
};
qcm_Character2e05WeatherProjection qcm_Character2e05WeatherProjection_make(float2 uv, float gradient4393, bool choose_x, bool choose_xy, uint computed, uint issues) { qcm_Character2e05WeatherProjection result_struct = {uv, gradient4393, choose_x, choose_xy, computed, issues}; return result_struct; }
qcm_Character2e05WeatherProjection qcm_character_2e05_weather_projection(float3 position4259,float3 n4262,
    float noise342,float2 scene621,uint3 gate) {
    uint q = qcm_character_2e05_frame_gate(gate);
    if (q!=0u) { return qcm_Character2e05WeatherProjection_make(((float2)(0.0)),0.0,false,false,0u,q); }
    if (!qcm_character_finite3(position4259) || !qcm_character_finite3(n4262)
        || !qcm_character_finite(noise342) || !qcm_character_finite2(scene621)) {
        return qcm_Character2e05WeatherProjection_make(((float2)(0.0)),0.0,false,false,0u,qcm_character_NONFINITE);
    }
    precise float3 v4363 = position4259*asfloat(0x3e19999au);
    precise float3 v4366 = n4262*n4262;
    precise float3 v4369 = v4366*v4366;
    precise float v4372 = v4369.y+v4369.x;
    precise float v4373 = v4372+v4369.z;
    if (!qcm_character_finite3(v4363) || !qcm_character_finite3(v4366)
        || !qcm_character_finite3(v4369) || !qcm_character_finite(v4372)
        || !qcm_character_finite(v4373)) { return qcm_Character2e05WeatherProjection_make(((float2)(0.0)),0.0,false,false,0u,qcm_character_NONFINITE); }
    if (v4373<=0.0) { return qcm_Character2e05WeatherProjection_make(((float2)(0.0)),0.0,false,false,0u,qcm_character_DOMAIN); }
    precise float v4374 = 1.0/v4373;
    precise float v4375 = v4374*v4369.x;
    precise float v4378 = scene621.x*noise342;
    precise float v4380 = v4378+scene621.y;
    bool v4381 = v4380<=v4375;
    precise float v4382 = v4374*v4372;
    bool v4383 = v4380<=v4382;
    bool v4384 = !v4383;
    bool v4385 = v4381 || v4384;
    precise float v4386 = select(v4381, v4363.y, v4363.x);
    precise float v4387 = select(v4381, v4363.z, v4363.y);
    precise float v4388 = position4259.x*asfloat(0xbe19999au);
    precise float v4389 = select(v4385, v4386, v4388);
    precise float v4390 = select(v4385, v4387, v4363.z);
    bool v4391 = v4381 || v4383;
    precise float v4392 = select(v4381, 0.0, asfloat(0x80000000u));
    precise float v4393 = select(v4391, v4392, 0.0);
    if (!qcm_character_finite4(float4(v4374, v4375, v4378, v4380))
        || !qcm_character_finite4(float4(v4382, v4386, v4387, v4388))
        || !qcm_character_finite2(float2(v4389, v4390))) {
        return qcm_Character2e05WeatherProjection_make(((float2)(0.0)),0.0,false,false,0u,qcm_character_NONFINITE);
    }
    return qcm_Character2e05WeatherProjection_make(float2(v4389, v4390),v4393,v4381,v4383,1u,0u);
}
struct qcm_Character2e05DropletPlan {
    float2 uv;float2 gradient;float3 rotation;float noise4402;
    qcm_Character2e05WeatherScalar log4419;qcm_Character2e05WeatherScalar log4420;
    uint required;uint computed;uint issues;
};
qcm_Character2e05DropletPlan qcm_Character2e05DropletPlan_make(float2 uv, float2 gradient, float3 rotation, float noise4402, qcm_Character2e05WeatherScalar log4419, qcm_Character2e05WeatherScalar log4420, uint required, uint computed, uint issues) { qcm_Character2e05DropletPlan result_struct = {uv, gradient, rotation, noise4402, log4419, log4420, required, computed, issues}; return result_struct; }
qcm_Character2e05DropletPlan qcm_character_2e05_droplet_failure(uint i) {
    qcm_Character2e05WeatherScalar missing = qcm_Character2e05WeatherScalar_make(0.0,0u,0u,i);
    return qcm_Character2e05DropletPlan_make(((float2)(0.0)),((float2)(0.0)),((float3)(0.0)),0.0,missing,missing,0u,0u,i);
}
qcm_Character2e05DropletPlan qcm_character_2e05_droplet_plan(qcm_Character2e05WeatherProjection p,
    uint mask619,float scene649_y) {
    if (p.computed!=1u || p.issues!=0u) { return qcm_character_2e05_droplet_failure(p.issues|qcm_character_MISSING); }
    qcm_Character2e05DropletPlan r = qcm_character_2e05_droplet_failure(0u); r.computed=1u;
    if ((mask619&2u)==0u) { return r; }
    if (!qcm_character_finite(scene649_y)) { return qcm_character_2e05_droplet_failure(qcm_character_NONFINITE); }
    precise float v4397 = floor(p.uv.x);
    precise float v4398 = floor(p.uv.y);
    precise float v4399 = dot(float2(v4397, v4398),float2(asfloat(0x3d897143u), asfloat(0x3bbf4590u)));
    precise float v4400 = frac(v4399);
    precise float v4401 = v4400*asfloat(0x4253ee82u);
    precise float v4402 = frac(v4401);
    precise float v4403 = v4402*4.0;
    precise float quotient = v4403/4.0;
    precise float truncated = trunc(quotient);
    precise float v4404 = v4403-truncated*4.0; // original frem retained
    if (!qcm_character_finite4(float4(v4397, v4398, v4399, v4400))
        || !qcm_character_finite4(float4(v4401, v4402, v4403, quotient))
        || !qcm_character_finite(truncated) || !qcm_character_finite(v4404)) {
        return qcm_character_2e05_droplet_failure(qcm_character_NONFINITE);
    }
    if (v4404<0.0 || v4404>=4.0) { return qcm_character_2e05_droplet_failure(qcm_character_DOMAIN); }
    int v4405 = int(v4404);
    precise float v4411 = 0.0; precise float v4412 = 0.0;
    switch (v4405) {
        case 0: { v4411=0.0; v4412=1.0;  break; }
        case 1: { v4411=1.0; v4412=0.0;  break; }
        case 2: { v4411=0.0; v4412=-1.0;  break; }
        case 3: { v4411=-1.0; v4412=0.0;  break; }
        default: { break; }
    }
    precise float v4413 = asfloat(0x80000000u)-v4411;
    precise float v4415 = p.gradient4393*scene649_y;
    precise float v4416 = dot(float2(v4415, 0.0),float2(v4415, 0.0));
    precise float v4417 = max(v4416,v4416);
    qcm_Character2e05WeatherScalar v4418 = qcm_character_2e05_weather_log(v4417);
    qcm_Character2e05WeatherScalar v4419 = qcm_character_2e05_weather_log_scale(v4418,0.5);
    qcm_Character2e05WeatherScalar v4420 = qcm_character_2e05_weather_log_add(v4419,9.0);
    if (!qcm_character_finite3(float3(v4415, v4416, v4417))) { return qcm_character_2e05_droplet_failure(qcm_character_NONFINITE); }
    if (v4420.computed!=1u || v4420.issues!=0u) { return qcm_character_2e05_droplet_failure(v4420.issues); }
    r.log4419=v4419; r.log4420=v4420;
    if (!qcm_character_2e05_weather_log_less(v4420,2.0)) { return r; }
    precise float v4423 = p.uv.x*v4413;
    precise float v4424 = mad(p.uv.y,v4412,v4423);
    precise float v4425 = v4412*p.uv.x;
    precise float v4426 = mad(p.uv.y,v4411,v4425);
    precise float v4427 = frac(v4426);
    precise float v4428 = frac(v4424);
    if (!qcm_character_finite4(float4(v4423, v4424, v4425, v4426))
        || !qcm_character_finite2(float2(v4427, v4428))) { return qcm_character_2e05_droplet_failure(qcm_character_NONFINITE); }
    r.uv=float2(v4427, v4428);r.gradient=float2(v4415, 0.0);
    r.rotation=float3(v4411, v4412, v4413);r.noise4402=v4402;r.required=1u;return r;
}
struct qcm_Character2e05WeatherLobe { float amount;float3 normal;uint computed;uint issues; };
qcm_Character2e05WeatherLobe qcm_Character2e05WeatherLobe_make(float amount, float3 normal, uint computed, uint issues) { qcm_Character2e05WeatherLobe result_struct = {amount, normal, computed, issues}; return result_struct; }
qcm_Character2e05WeatherLobe qcm_character_2e05_weather_lobe_failure(uint i) {
    return qcm_Character2e05WeatherLobe_make(0.0,((float3)(0.0)),0u,i);
}
qcm_Character2e05WeatherLobe qcm_character_2e05_droplet_finish(qcm_Character2e05WeatherProjection p,
    qcm_Character2e05DropletPlan d,float4 sample4429,float3 n4262,
    float maximum4341,float2 scene646_zw) {
    if (p.computed!=1u || p.issues!=0u || d.computed!=1u || d.issues!=0u) {
        return qcm_character_2e05_weather_lobe_failure(p.issues|d.issues|qcm_character_MISSING);
    }
    if (d.required==0u) { return qcm_Character2e05WeatherLobe_make(0.0,((float3)(0.0)),1u,0u); }
    if (!qcm_character_finite4(sample4429) || !qcm_character_finite3(n4262)
        || !qcm_character_finite(maximum4341) || !qcm_character_finite2(scene646_zw)) {
        return qcm_character_2e05_weather_lobe_failure(qcm_character_NONFINITE);
    }
    if (maximum4341<=0.0) { return qcm_character_2e05_weather_lobe_failure(qcm_character_DOMAIN); }
    precise float v4436 = scene646_zw.y+sample4429.a;
    precise float v4437 = frac(v4436);
    bool v4438 = v4437<d.noise4402;
    precise float v4439 = v4437+1.0;
    precise float v4440 = select(v4438, v4439, v4437);
    precise float v4441 = v4440-d.noise4402;
    precise float v4442 = v4441/maximum4341;
    precise float v4443 = clamp(v4442,0.0,1.0);
    precise float v4444 = v4443*2.0;
    precise float v4445 = 3.0-v4444;
    precise float v4446 = v4443*v4443;
    precise float v4447 = v4446*v4445;
    if (!qcm_character_finite4(float4(v4436, v4437, v4439, v4440))
        || !qcm_character_finite4(float4(v4441, v4442, v4443, v4444))
        || !qcm_character_finite3(float3(v4445, v4446, v4447))) {
        return qcm_character_2e05_weather_lobe_failure(qcm_character_NONFINITE);
    }
    qcm_Character2e05WeatherScalar power = qcm_character_2e05_weather_power(v4447,scene646_zw.x);
    if (power.computed!=1u || power.issues!=0u) { return qcm_character_2e05_weather_lobe_failure(power.issues); }
    precise float v4451 = power.value;
    precise float v4452 = 1.0-v4451;
    precise float v4453 = v4452*sample4429.b;
    precise float v4454 = sample4429.r*2.0;
    precise float v4455 = sample4429.g*2.0;
    precise float v4456 = v4454+-1.0;
    precise float v4457 = v4455+-1.0;
    precise float v4458 = dot(float2(v4456, v4457),float2(v4456, v4457));
    precise float v4459 = 1.0-v4458;
    precise float v4460 = clamp(v4459,0.0,1.0);
    precise float v4461 = sqrt(v4460);
    precise float v4468 = v4453;
    if (qcm_character_2e05_weather_log_greater(d.log4420,1.0)) {
        qcm_Character2e05WeatherScalar v4464 = qcm_character_2e05_weather_log_add(d.log4419,8.0);
        if (v4464.computed!=1u || v4464.issues!=0u || v4464.tag!=0u) {
            return qcm_character_2e05_weather_lobe_failure(qcm_character_DOMAIN);
        }
        precise float v4465 = v4453*v4464.value;
        precise float v4466 = v4453-v4465;
        if (!qcm_character_finite(v4465) || !qcm_character_finite(v4466)) { return qcm_character_2e05_weather_lobe_failure(qcm_character_NONFINITE); }
        v4468=v4466;
    }
    precise float v4469 = v4456*d.rotation.y;
    precise float v4470 = mad(d.rotation.z,v4457,v4469);
    precise float v4471 = v4456*d.rotation.x;
    precise float v4472 = mad(d.rotation.y,v4457,v4471);
    precise float v4473 = abs(v4461);
    precise float3 n = ((float3)(0.0));
    if (p.choose_x) { n=float3(v4473*n4262.x, v4470+n4262.y, v4472+n4262.z); }
    else if (p.choose_xy) { n=float3(n4262.x-v4470, v4473*n4262.y, v4472+n4262.z); }
    else { n=float3(v4470+n4262.x, v4472+n4262.y, v4473*n4262.z); }
    if (!qcm_character_finite4(float4(v4452, v4453, v4454, v4455))
        || !qcm_character_finite4(float4(v4456, v4457, v4458, v4459))
        || !qcm_character_finite4(float4(v4460, v4461, v4468, v4469))
        || !qcm_character_finite4(float4(v4470, v4471, v4472, v4473))
        || !qcm_character_finite3(n)) { return qcm_character_2e05_weather_lobe_failure(qcm_character_NONFINITE); }
    return qcm_Character2e05WeatherLobe_make(v4468,n,1u,0u);
}

// Original Round_ne4516. Exact finite F32 ties-to-even via value word fields.
// No shader numeric cases were run; the bit partition proof is in the contract.
float qcm_character_2e05_weather_round_even(float x) {
    uint word = asuint(x);uint sign = word&0x80000000u;uint magnitude = word&0x7fffffffu;
    uint exponent = magnitude>>23u;
    if (exponent>=150u) { return x; }
    if (exponent<126u) { return asfloat(sign); }
    if (exponent==126u) { return asfloat(sign|select(magnitude==0x3f000000u, 0u, 0x3f800000u)); }
    uint shift = 150u-exponent;uint unit = 1u<<shift;uint mask = unit-1u;
    uint remainder = magnitude&mask;uint base = magnitude&~mask;uint half_unit = unit>>1u;
    bool increment = remainder>half_unit || (remainder==half_unit && ((base>>shift)&1u)!=0u);
    return asfloat(sign|(base+select(increment, unit, 0u)));
}
struct qcm_Character2e05StreamPlan { float2 uv;float2 gradient;float orientation4497;uint required;uint computed;uint issues; };
qcm_Character2e05StreamPlan qcm_Character2e05StreamPlan_make(float2 uv, float2 gradient, float orientation4497, uint required, uint computed, uint issues) { qcm_Character2e05StreamPlan result_struct = {uv, gradient, orientation4497, required, computed, issues}; return result_struct; }
qcm_Character2e05StreamPlan qcm_character_2e05_stream_plan(qcm_Character2e05WeatherProjection p,
    uint mask619,float orientation4275) {
    qcm_Character2e05StreamPlan r = qcm_Character2e05StreamPlan_make(((float2)(0.0)),((float2)(0.0)),0.0,0u,0u,0u);
    if (p.computed!=1u || p.issues!=0u) { r.issues=p.issues|qcm_character_MISSING;return r; }
    r.computed=1u;
    if ((mask619&4u)==0u) { return r; }
    if (!qcm_character_finite(orientation4275)) { r.computed=0u;r.issues=qcm_character_NONFINITE;return r; }
    precise float v4495 = orientation4275*5.0;
    precise float v4496 = 3.5-v4495;
    precise float v4497 = clamp(v4496,0.0,1.0);
    if (!qcm_character_finite3(float3(v4495, v4496, v4497))) { r.computed=0u;r.issues=qcm_character_NONFINITE;return r; }
    r.orientation4497=v4497;
    if (!(v4497>0.0)) { return r; }
    r.uv=frac(p.uv);r.gradient=float2(p.gradient4393, 0.0);r.required=1u;return r;
}
static const uint qcm_CHARACTER_2E05_RIVULET_OFFSETS[20] = {
    0x3ea66666u,0x3f4e978du,0x3f2f9db2u,0x3e8a3d71u,0x3f77ced9u,
    0x3f10624eu,0x3e4ccccdu,0x3f33b646u,0x3ed0e560u,0x3f5fbe77u,
    0x3f05e354u,0x3e147ae1u,0x3f224dd3u,0x3f7e76c9u,0x3edcac08u,
    0x3df3b646u,0x3f2dd2f2u,0x3eb6c8b4u,0x3f589375u,0x3f14fdf4u};
qcm_Character2e05WeatherLobe qcm_character_2e05_stream_finish(qcm_Character2e05WeatherProjection p,
    qcm_Character2e05StreamPlan stream,float3 sample4502,float3 n4262,
    float position_z4261,float strength4315,float scene647_z,float scene647_y_reload) {
    if (p.computed!=1u || p.issues!=0u || stream.computed!=1u || stream.issues!=0u) {
        return qcm_character_2e05_weather_lobe_failure(p.issues|stream.issues|qcm_character_MISSING);
    }
    if (stream.required==0u) { return qcm_Character2e05WeatherLobe_make(0.0,((float3)(0.0)),1u,0u); }
    if (!qcm_character_finite3(sample4502) || !qcm_character_finite3(n4262)
        || !qcm_character_finite4(float4(position_z4261, strength4315, scene647_z, scene647_y_reload))) {
        return qcm_character_2e05_weather_lobe_failure(qcm_character_NONFINITE);
    }
    precise float v4506 = sample4502.r*2.0;precise float v4507 = sample4502.g*2.0;
    precise float v4508 = v4506+-1.0;precise float v4509 = v4507+-1.0;
    precise float v4510 = dot(float2(v4508, v4509),float2(v4508, v4509));
    precise float v4511 = 1.0-v4510;precise float v4512 = clamp(v4511,0.0,1.0);precise float v4513 = sqrt(v4512);
    precise float v4516 = qcm_character_2e05_weather_round_even(sample4502.b);
    precise float v4517 = sample4502.b-v4516;precise float v4518 = v4517*strength4315;
    precise float v4519 = strength4315*asfloat(0x3e2e147bu);
    precise float v4520 = strength4315*asfloat(0x3f3ccccdu);
    precise float v4521 = v4518+v4516;precise float v4522 = asfloat(0x3e4ccccdu)-v4519;
    precise float v4523 = 0.75-v4520;precise float v4524 = p.uv.x*0.25;precise float v4525 = v4524+1.0;
    precise float v4526 = frac(v4525);precise float v4527 = v4526*20.0;
    if (!qcm_character_finite4(float4(v4506, v4507, v4508, v4509))
        || !qcm_character_finite4(float4(v4510, v4511, v4512, v4513))
        || !qcm_character_finite4(float4(v4516, v4517, v4518, v4519))
        || !qcm_character_finite4(float4(v4520, v4521, v4522, v4523))
        || !qcm_character_finite4(float4(v4524, v4525, v4526, v4527))) {
        return qcm_character_2e05_weather_lobe_failure(qcm_character_NONFINITE);
    }
    if (v4527<0.0 || v4527>=20.0) { return qcm_character_2e05_weather_lobe_failure(qcm_character_DOMAIN); }
    uint v4528 = uint(v4527);precise float v4530 = asfloat(qcm_CHARACTER_2E05_RIVULET_OFFSETS[v4528]);
    precise float v4531 = v4523-v4522;precise float v4532 = v4530*v4531;precise float v4533 = v4532+v4522;
    precise float v4534 = position_z4261*asfloat(0x3ccccccdu);
    precise float v4535 = v4534*scene647_z;precise float v4536 = v4535*v4530;precise float v4537 = v4536*v4533;
    precise float v4540 = v4537+scene647_y_reload;precise float v4541 = frac(v4540);
    precise float v4542 = v4541*asfloat(0x4e04ba5au);
    precise float v4543 = asfloat(0x4e7dfc4au)-v4542;
    if (!qcm_character_finite4(float4(v4531, v4532, v4533, v4534))
        || !qcm_character_finite4(float4(v4535, v4536, v4537, v4540))
        || !qcm_character_finite3(float3(v4541, v4542, v4543))) {
        return qcm_character_2e05_weather_lobe_failure(qcm_character_NONFINITE);
    }
    if (v4543< -2147483648.0 || v4543>=2147483648.0) { return qcm_character_2e05_weather_lobe_failure(qcm_character_DOMAIN); }
    int v4544 = int(v4543);precise float v4545 = asfloat(v4544);precise float v4546 = 1.0-v4545;
    precise float v4547 = v4541*asfloat(0x4d250b58u);
    precise float v4548 = asfloat(0x4e7dfc4au)-v4547;
    if (!qcm_character_finite4(float4(v4545, v4546, v4547, v4548))) {
        return qcm_character_2e05_weather_lobe_failure(qcm_character_NONFINITE);
    }
    if (v4548< -2147483648.0 || v4548>=2147483648.0) { return qcm_character_2e05_weather_lobe_failure(qcm_character_DOMAIN); }
    int v4549 = int(v4548);precise float v4550 = asfloat(v4549);
    precise float v4551 = v4550*asfloat(0x40047ae1u);precise float v4552 = v4551*v4546;
    precise float v4553 = max(v4552,0.0);precise float v4554 = min(v4553,1.0);precise float v4555 = abs(v4513);
    precise float3 n = ((float3)(0.0));
    if (p.choose_x) { n=float3(v4555*n4262.x, v4508+n4262.y, v4509+n4262.z); }
    else if (p.choose_xy) { n=float3(n4262.x-v4508, v4555*n4262.y, v4509+n4262.z); }
    else { n=float3(v4508+n4262.x, v4509+n4262.y, v4555*n4262.z); }
    precise float v4573 = v4521*stream.orientation4497;precise float v4574 = v4573*v4554;
    if (!qcm_character_finite4(float4(v4550, v4551, v4552, v4553))
        || !qcm_character_finite3(float3(v4554, v4555, v4573))
        || !qcm_character_finite(v4574) || !qcm_character_finite3(n)) {
        return qcm_character_2e05_weather_lobe_failure(qcm_character_NONFINITE);
    }
    return qcm_Character2e05WeatherLobe_make(v4574,n,1u,0u);
}
struct qcm_Character2e05Weather { float blend4601;float3 world4668;uint computed;uint issues; };
qcm_Character2e05Weather qcm_Character2e05Weather_make(float blend4601, float3 world4668, uint computed, uint issues) { qcm_Character2e05Weather result_struct = {blend4601, world4668, computed, issues}; return result_struct; }
qcm_Character2e05Weather qcm_character_2e05_weather_finish(qcm_Character2e05WeatherLobe d,
    qcm_Character2e05WeatherLobe stream,float minimum4360,float2 scene651_zw,
    float3 n4262,float3 object_t61,float3 object_b285,
    float3 world_n198,float3 world_t2083,float3 world_b2086) {
    if (d.computed!=1u || d.issues!=0u || stream.computed!=1u || stream.issues!=0u) {
        return qcm_Character2e05Weather_make(0.0,((float3)(0.0)),0u,d.issues|stream.issues|qcm_character_MISSING);
    }
    if (!qcm_character_finite(minimum4360) || !qcm_character_finite2(scene651_zw)
        || !qcm_character_finite3(n4262) || !qcm_character_finite3(object_t61)
        || !qcm_character_finite3(object_b285) || !qcm_character_finite3(world_n198)
        || !qcm_character_finite3(world_t2083) || !qcm_character_finite3(world_b2086)) {
        return qcm_Character2e05Weather_make(0.0,((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    precise float v4583 = scene651_zw.x*stream.amount;precise float v4584 = v4583+scene651_zw.y;
    precise float v4585 = clamp(v4584,0.0,1.0);precise float v4586 = v4585*v4585;precise float v4587 = v4585*2.0;
    precise float v4588 = 3.0-v4587;precise float v4589 = v4586*v4588;
    precise float v4590 = stream.amount-d.amount;precise float v4591 = v4589*v4590;precise float v4592 = v4591+d.amount;
    precise float3 v4593 = stream.normal-d.normal;precise float3 v4596 = v4589*v4593;
    precise float v4599 = clamp(v4592,0.0,1.0);precise float v4600 = v4599*minimum4360;precise float v4601 = clamp(v4600,0.0,1.0);
    // Preserve X subtract/add then Y then Z, and RGB multiply/add groups.
    precise float v4602 = d.normal.x-n4262.x;precise float v4603 = v4602+v4596.x;
    precise float v4604 = d.normal.y-n4262.y;precise float v4605 = v4604+v4596.y;
    precise float v4606 = d.normal.z-n4262.z;precise float v4607 = v4606+v4596.z;
    precise float3 v4608 = float3(v4603, v4605, v4607)*v4601;
    precise float3 v4611 = v4608+n4262;precise float v4614 = dot(v4611,v4611);
    if (!qcm_character_finite4(float4(v4583, v4584, v4585, v4586))
        || !qcm_character_finite4(float4(v4587, v4588, v4589, v4590))
        || !qcm_character_finite4(float4(v4591, v4592, v4599, v4600))
        || !qcm_character_finite(v4601) || !qcm_character_finite3(v4593)
        || !qcm_character_finite3(v4596) || !qcm_character_finite3(float3(v4602, v4604, v4606))
        || !qcm_character_finite3(float3(v4603, v4605, v4607)) || !qcm_character_finite3(v4608)
        || !qcm_character_finite3(v4611) || !qcm_character_finite(v4614)) {
        return qcm_Character2e05Weather_make(0.0,((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    if (v4614<=0.0) { return qcm_Character2e05Weather_make(0.0,((float3)(0.0)),0u,qcm_character_DOMAIN); }
    precise float v4615 = rsqrt(v4614);precise float3 v4616 = v4611*v4615;
    // No-global phi4265..4268 literal zeros, but all original quaternion math executes.
    precise float v4619 = v4616.z*0.0;precise float v4620 = v4616.y*0.0;precise float v4621 = v4619-v4620;
    precise float v4622 = v4616.x*0.0;precise float v4623 = v4616.z*0.0;precise float v4624 = v4622-v4623;
    precise float v4625 = v4616.y*0.0;precise float v4626 = v4616.x*0.0;precise float v4627 = v4625-v4626;
    precise float3 v4628 = float3(v4621, v4624, v4627)*2.0;
    precise float3 v4631 = v4628*0.0;precise float3 v4634 = v4616-v4631;
    precise float v4637 = v4628.z*0.0;precise float v4638 = v4628.y*0.0;precise float v4639 = v4637-v4638;
    precise float v4640 = v4628.x*0.0;precise float v4641 = v4628.z*0.0;precise float v4642 = v4640-v4641;
    precise float v4643 = v4628.y*0.0;precise float v4644 = v4628.x*0.0;precise float v4645 = v4643-v4644;
    precise float3 v4646 = v4634+float3(v4639, v4642, v4645);
    precise float v4649 = v4646.x*object_t61.x;
    precise float v4650 = mad(object_t61.y,v4646.y,v4649);
    precise float v4651 = mad(object_t61.z,v4646.z,v4650);
    precise float v4652 = v4646.x*object_b285.x;
    precise float v4653 = mad(object_b285.y,v4646.y,v4652);
    precise float v4654 = mad(object_b285.z,v4646.z,v4653);
    precise float v4655 = v4646.x*n4262.x;
    precise float v4656 = mad(n4262.y,v4646.y,v4655);
    precise float v4657 = mad(n4262.z,v4646.z,v4656);
    precise float3 v4658 = v4657*world_n198;precise float3 v4661 = v4651*world_t2083;precise float3 v4664 = v4654*world_b2086;
    precise float v4667 = v4664.x+v4661.x;precise float v4668 = v4667+v4658.x;
    precise float v4669 = v4664.y+v4661.y;precise float v4670 = v4669+v4658.y;
    precise float v4671 = v4664.z+v4661.z;precise float v4672 = v4671+v4658.z;
    if (!qcm_character_finite(v4615) || !qcm_character_finite3(v4616)
        || !qcm_character_finite3(float3(v4619, v4620, v4621))
        || !qcm_character_finite3(float3(v4622, v4623, v4624))
        || !qcm_character_finite3(float3(v4625, v4626, v4627)) || !qcm_character_finite3(v4628)
        || !qcm_character_finite3(v4631) || !qcm_character_finite3(v4634)
        || !qcm_character_finite3(float3(v4637, v4638, v4639))
        || !qcm_character_finite3(float3(v4640, v4641, v4642))
        || !qcm_character_finite3(float3(v4643, v4644, v4645)) || !qcm_character_finite3(v4646)
        || !qcm_character_finite4(float4(v4649, v4650, v4651, v4652))
        || !qcm_character_finite4(float4(v4653, v4654, v4655, v4656))
        || !qcm_character_finite(v4657) || !qcm_character_finite3(v4658)
        || !qcm_character_finite3(v4661) || !qcm_character_finite3(v4664)
        || !qcm_character_finite4(float4(v4667, v4668, v4669, v4670))
        || !qcm_character_finite2(float2(v4671, v4672))) {
        return qcm_Character2e05Weather_make(0.0,((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    return qcm_Character2e05Weather_make(v4601,float3(v4668, v4670, v4672),1u,0u);
}
