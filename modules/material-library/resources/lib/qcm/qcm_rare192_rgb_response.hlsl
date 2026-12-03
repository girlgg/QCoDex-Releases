// Complete value records and forward-used function declarations.
struct qcm_Rare192RgbResponse { float3 cd; float3 f0; uint computed; uint issues; };
struct qcm_Rare192Frame { float3 normal; uint computed; uint issues; };
struct qcm_Rare192PPUV { float2 value; uint issues; };
struct qcm_Rare192PPAddress { float2 screen; float2 uv; uint layer; uint issues; };
struct qcm_Rare192PPCoverage {uint mask;float minimum;uint issues;};
qcm_Rare192RgbResponse qcm_Rare192RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues);
bool qcm_rare192_rgb_finite(float x);
qcm_Rare192RgbResponse qcm_rare192_rgb_response(float3 c, float s);
qcm_Rare192Frame qcm_Rare192Frame_make(float3 normal, uint computed, uint issues);
qcm_Rare192Frame qcm_rare192_frame(float2 xy, float3 n, float4 t, bool front, uint word);
qcm_Rare192PPUV qcm_Rare192PPUV_make(float2 value, uint issues);
qcm_Rare192PPAddress qcm_Rare192PPAddress_make(float2 screen, float2 uv, uint layer, uint issues);
bool qcm_rare192pp_finite(float x);
bool qcm_rare192pp_finite2(float2 x);
bool qcm_rare192pp_finite4(float4 x);
bool qcm_rare192pp_i32(float x);
bool qcm_rare192pp_u32(float x);
bool qcm_rare192pp_gate(uint3 x);
qcm_Rare192PPUV qcm_rare192pp_vertex_uv(float2 mesh_uv, uint scale_word, uint offset_word);
qcm_Rare192PPUV qcm_rare192pp_uv(float2 texcoord, uint4 r85, uint4 r86, uint4 r89, float time);
qcm_Rare192PPAddress qcm_rare192pp_address(float3 ip, float4 camera6, float camera7x, float scene39z);
float2 qcm_rare192pp_tap(float2 uv, float2 dx, float2 dy, uint packed, uint i);
float4 qcm_rare192pp_thresholds(float4 gather, float gate);
float qcm_rare192pp_scalar(uint word8x, uint flags, float preview_alpha);
qcm_Rare192PPCoverage qcm_Rare192PPCoverage_make(uint mask, float minimum, uint issues);
qcm_Rare192PPCoverage qcm_rare192pp_fold(qcm_Rare192PPCoverage previous, float sample_r, float scalar, float threshold, uint tap);
// Own PS19217c3f RGB response; exact own F4217--4237 / SSA3407..3427.
// C/S are this caller's existing sampled preview carriers (origin1), not native post-weather values.
// All material-specific Log, MFP, amount, film, lights and RT consumers remain outside this bounded leaf.

qcm_Rare192RgbResponse qcm_Rare192RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues) { qcm_Rare192RgbResponse result_struct = {cd, f0, computed, issues}; return result_struct; }
bool qcm_rare192_rgb_finite(float x) { return (asuint(x)&0x7fffffffu)<0x7f800000u; }
qcm_Rare192RgbResponse qcm_rare192_rgb_response(float3 c, float s) {
    if (!qcm_rare192_rgb_finite(c.x)||!qcm_rare192_rgb_finite(c.y)
        ||!qcm_rare192_rgb_finite(c.z)||!qcm_rare192_rgb_finite(s)) {
        return qcm_Rare192RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    precise float v3407 = s + -0.10000000149011612;
    precise float v3408 = clamp(v3407,0.0,1.0);
    precise float v3409 = v3408 * 1.1111111640930176;
    precise float v3410 = min(s,0.10000000149011612);
    precise float v3411 = 1.0 - v3409;
    precise float v3412 = clamp(v3411,0.0,1.0);
    precise float v3413 = v3412 * c.x;
    precise float v3414 = v3412 * c.y;
    precise float v3415 = v3412 * c.z;
    precise float v3416 = clamp(v3413,0.0,1.0);
    precise float v3417 = clamp(v3414,0.0,1.0);
    precise float v3418 = clamp(v3415,0.0,1.0);
    precise float v3419 = v3409 * c.x;
    precise float v3420 = v3409 * c.y;
    precise float v3421 = v3409 * c.z;
    precise float v3422 = v3419 + v3410;
    precise float v3423 = v3420 + v3410;
    precise float v3424 = v3421 + v3410;
    precise float v3425 = clamp(v3422,0.0,1.0);
    precise float v3426 = clamp(v3423,0.0,1.0);
    precise float v3427 = clamp(v3424,0.0,1.0);
    // Reject nonfinite pre-saturation carriers; never consume failed zero storage.
    if (!qcm_rare192_rgb_finite(v3419)||!qcm_rare192_rgb_finite(v3420)
        ||!qcm_rare192_rgb_finite(v3421)||!qcm_rare192_rgb_finite(v3422)
        ||!qcm_rare192_rgb_finite(v3423)||!qcm_rare192_rgb_finite(v3424)) {
        return qcm_Rare192RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    return qcm_Rare192RgbResponse_make(float3(v3416, v3417, v3418),float3(v3425, v3426, v3427),1u,0u);
}

// Own PS19217c3f F353/F464..479 and F3232..3270, finite reference.
// XY is the retained sampled preview fold; geometry/front_face are origin1.

qcm_Rare192Frame qcm_Rare192Frame_make(float3 normal, uint computed, uint issues) { qcm_Rare192Frame result_struct = {normal, computed, issues}; return result_struct; }qcm_Rare192Frame qcm_rare192_frame(float2 xy, float3 n, float4 t, bool front, uint word) {
    if (!qcm_rare192_rgb_finite(xy.x)||!qcm_rare192_rgb_finite(xy.y)
        ||!qcm_rare192_rgb_finite(n.x)||!qcm_rare192_rgb_finite(n.y)||!qcm_rare192_rgb_finite(n.z)
        ||!qcm_rare192_rgb_finite(t.x)||!qcm_rare192_rgb_finite(t.y)||!qcm_rare192_rgb_finite(t.z)||!qcm_rare192_rgb_finite(t.w)) {
        return qcm_Rare192Frame_make(((float3)(0.0)),0u,4u);
    }
    precise float face_sign = select(front, 1.0, -1.0);
    precise float normal_x = n.x*face_sign;precise float normal_y = n.y*face_sign;precise float normal_z = n.z*face_sign;
    precise float bx_first = n.y*t.z;precise float bx_second = n.z*t.y;precise float bx_difference = bx_first-bx_second;
    precise float by_first = n.z*t.x;precise float by_second = n.x*t.z;precise float by_difference = by_first-by_second;
    precise float bz_first = n.x*t.y;precise float bz_second = n.y*t.x;precise float bz_difference = bz_first-bz_second;
    precise float bitangent_x = bx_difference*t.w;precise float bitangent_y = by_difference*t.w;precise float bitangent_z = bz_difference*t.w;
    precise float length_xy = dot(xy,xy);precise float z_product = length_xy*asfloat(0x3f19999au);
    precise float local_z = 1.0-z_product;precise float length_local = dot(float3(xy, local_z),float3(xy, local_z));
    if (!qcm_rare192_rgb_finite(length_local)||!qcm_rare192_rgb_finite(bitangent_x)
        ||!qcm_rare192_rgb_finite(bitangent_y)||!qcm_rare192_rgb_finite(bitangent_z)) {
        return qcm_Rare192Frame_make(((float3)(0.0)),0u,4u);
    }
    if (!(length_local>0.0)) {return qcm_Rare192Frame_make(((float3)(0.0)),0u,8u);}
    precise float local_rsqrt = rsqrt(length_local);
    precise float local_x = local_rsqrt*xy.x;precise float local_y = local_rsqrt*xy.y;precise float local_nz = local_z*local_rsqrt;
    bool back_flip = face_sign<0.0&&(word&4096u)!=0u;precise float tangent_sign = select(back_flip, -1.0, 1.0);
    precise float tangent_x = tangent_sign*t.x;precise float tangent_y = tangent_sign*t.y;precise float tangent_z = tangent_sign*t.z;
    precise float flipped_bx = tangent_sign*bitangent_x;precise float flipped_by = tangent_sign*bitangent_y;precise float flipped_bz = tangent_sign*bitangent_z;
    precise float normal_product_x = local_nz*normal_x;precise float normal_product_y = local_nz*normal_y;precise float normal_product_z = local_nz*normal_z;
    precise float tangent_product_x = local_x*tangent_x;precise float tangent_product_y = local_x*tangent_y;precise float tangent_product_z = local_x*tangent_z;
    precise float first_sum_x = tangent_product_x+normal_product_x;precise float first_sum_y = tangent_product_y+normal_product_y;precise float first_sum_z = tangent_product_z+normal_product_z;
    precise float bitangent_product_x = local_y*flipped_bx;precise float bitangent_product_y = local_y*flipped_by;precise float bitangent_product_z = local_y*flipped_bz;
    precise float world_sum_x = first_sum_x+bitangent_product_x;precise float world_sum_y = first_sum_y+bitangent_product_y;precise float world_sum_z = first_sum_z+bitangent_product_z;
    precise float3 world_sum = float3(world_sum_x, world_sum_y, world_sum_z);precise float world_length = dot(world_sum,world_sum);
    if (!qcm_rare192_rgb_finite(local_rsqrt)||!qcm_rare192_rgb_finite(world_length)) {
        return qcm_Rare192Frame_make(((float3)(0.0)),0u,4u);
    }
    if (!(world_length>0.0)) {return qcm_Rare192Frame_make(((float3)(0.0)),0u,8u);}
    precise float world_rsqrt = rsqrt(world_length);precise float3 result = world_sum*world_rsqrt;
    if (!qcm_rare192_rgb_finite(world_rsqrt)||!qcm_rare192_rgb_finite(result.x)
        ||!qcm_rare192_rgb_finite(result.y)||!qcm_rare192_rgb_finite(result.z)) {
        return qcm_Rare192Frame_make(((float3)(0.0)),0u,4u);
    }
    return qcm_Rare192Frame_make(result,1u,0u);
}

// Own compact0 PS3a643f6f and PSb588 F508..762; both original
// coverage slices are independently pinned and byte-identical.
static const uint qcm_rare192pp_nonfinite =4u;
static const uint qcm_rare192pp_integer =8u;
static const uint qcm_rare192pp_domain =16u;
static const uint qcm_rare192pp_unsupported =32u;

qcm_Rare192PPUV qcm_Rare192PPUV_make(float2 value, uint issues) { qcm_Rare192PPUV result_struct = {value, issues}; return result_struct; }
qcm_Rare192PPAddress qcm_Rare192PPAddress_make(float2 screen, float2 uv, uint layer, uint issues) { qcm_Rare192PPAddress result_struct = {screen, uv, layer, issues}; return result_struct; }bool qcm_rare192pp_finite(float x) {return x==x&&abs(x)<=asfloat(0x7f7fffffu);}
bool qcm_rare192pp_finite2(float2 x) {return qcm_rare192pp_finite(x.x)&&qcm_rare192pp_finite(x.y);}
bool qcm_rare192pp_finite4(float4 x) {return qcm_rare192pp_finite2(x.xy)&&qcm_rare192pp_finite2(x.zw);}
bool qcm_rare192pp_i32(float x) {return qcm_rare192pp_finite(x)&&x>=asfloat(0xcf000000u)&&x<asfloat(0x4f000000u);}
bool qcm_rare192pp_u32(float x) {return qcm_rare192pp_finite(x)&&x>=0.0&&x<asfloat(0x4f800000u);}
bool qcm_rare192pp_gate(uint3 x) {return all(x==((uint3)(1u)));}
// Own prepass VSf66d F757..795, current mesh UV in place of uncaptured page.
qcm_Rare192PPUV qcm_rare192pp_vertex_uv(float2 mesh_uv, uint scale_word, uint offset_word) {
    precise float scale_x = float2(f16tof32(((scale_word<<4u)&32752u) & 65535u), f16tof32(((scale_word<<4u)&32752u) >> 16u)).x;
    precise float scale_y = float2(f16tof32(((scale_word>>7u)&32752u) & 65535u), f16tof32(((scale_word>>7u)&32752u) >> 16u)).x;
    precise float2 offsets = float2(f16tof32((offset_word) & 65535u), f16tof32((offset_word) >> 16u));
    precise float angle = float2(f16tof32(((scale_word>>22u)<<5u) & 65535u), f16tof32(((scale_word>>22u)<<5u) >> 16u)).x;
    precise float sine = sin(angle);precise float cosine = cos(angle);precise float negative_sine = -sine;
    precise float x = scale_x*mesh_uv.x;precise float y = scale_y*mesh_uv.y;
    precise float first_x = cosine*x;precise float rotated_x = mad(negative_sine,y,first_x);
    precise float first_y = sine*x;precise float rotated_y = mad(cosine,y,first_y);
    precise float2 value = float2(rotated_x+offsets.x, rotated_y+offsets.y);
    uint issues = 0u;if (!qcm_rare192pp_finite2(mesh_uv)||!qcm_rare192pp_finite2(value)
        ||!qcm_rare192pp_finite2(offsets)||!qcm_rare192pp_finite(angle)) {issues=qcm_rare192pp_nonfinite;}
    return qcm_Rare192PPUV_make(value,issues);
}

qcm_Rare192PPUV qcm_rare192pp_uv(float2 texcoord, uint4 r85, uint4 r86, uint4 r89, float time) {
    precise float2 scales = float2(f16tof32((r89.w) & 65535u), f16tof32((r89.w) >> 16u));
    precise float p319 = float((r86.x>>16u)&255u);precise float p320 = float(r86.x>>24u);
    precise float2 scroll = float2(f16tof32((r89.z) & 65535u), f16tof32((r89.z) >> 16u));
    precise float spin = float2(f16tof32((r89.y) & 65535u), f16tof32((r89.y) >> 16u)).y;
    precise float p340 = time*scroll.x;precise float p341 = frac(p340);
    precise float p342 = time*scroll.y;precise float p343 = frac(p342);
    precise float p344 = time*spin;precise float p345 = frac(p344);
    precise float p346 = p345*asfloat(0x40c90fdbu);
    precise float p347 = sin(p346);precise float p348 = cos(p346);precise float p349 = -p347;
    precise float p350 = texcoord.x-0.5;precise float p351 = texcoord.y-0.5;
    precise float p352 = scales.x*p350;precise float p353 = scales.y*p351;
    precise float p354 = p352+0.5;precise float p355 = p353+0.5;
    precise float p356 = p348*p354;precise float p357 = mad(p349,p355,p356);
    precise float p358 = p347*p354;precise float p359 = mad(p348,p355,p358);
    precise float p360 = p357+p341;precise float p361 = p359+p343;
    precise float2 uv = float2(p360, p361);
    if ((r85.y&1073741824u)!=0u) {uv=clamp(uv,((float2)(0.0)),((float2)(1.0)));}
    uint issues = 0u;
    if (p319!=1.0||p320!=1.0) {issues|=qcm_rare192pp_unsupported;}
    if (!qcm_rare192pp_finite2(texcoord)||!qcm_rare192pp_finite(time)||!qcm_rare192pp_finite2(scales)
        ||!qcm_rare192pp_finite2(scroll)||!qcm_rare192pp_finite(spin)||!qcm_rare192pp_finite2(uv)) {issues|=qcm_rare192pp_nonfinite;}
    return qcm_Rare192PPUV_make(uv,issues);
}

qcm_Rare192PPAddress qcm_rare192pp_address(float3 ip, float4 camera6, float camera7x, float scene39z) {
    precise float p26 = ip.x/ip.z;precise float p27 = ip.y/ip.z;
    precise float p28 = p26+1.0;precise float p29 = 1.0-p27;precise float p35 = camera7x*0.5;
    precise float p36 = camera6.x*p28;precise float p37 = p36*p35;
    precise float p38 = camera6.y*p29;precise float p39 = p38*p35;
    precise float p434 = ip.z*32.0;
    int p435 = int(p434);int p436 = int(p37);int p437 = int(p39);
    precise float p438 = float(p436);precise float p439 = float(p437);precise float p440 = float(p435);
    precise float p441 = p440*asfloat(0x42c13faau);precise float p442 = p440*asfloat(0x4291e10eu);
    precise float p443 = p438+p441;precise float p444 = p439+p442;
    precise float p445 = p443%128.0;precise float p446 = p444%128.0;precise float p451 = scene39z%64.0;
    int p447 = int(p445);int p448 = int(p446);uint p452 = uint(p451);
    precise float p453 = float(p447);precise float p454 = float(p448);
    precise float p455 = p453+0.5;precise float p456 = p454+0.5;
    precise float p457 = p455*0.0078125;precise float p458 = p456*0.0078125;
    uint issues = 0u;
    if (!qcm_rare192pp_finite2(ip.xy)||!qcm_rare192pp_finite(ip.z)||!qcm_rare192pp_finite2(camera6.xy)
        ||!qcm_rare192pp_finite(camera7x)||!qcm_rare192pp_finite(scene39z)) {issues|=qcm_rare192pp_nonfinite;}
    if (ip.z==0.0) {issues|=qcm_rare192pp_domain;}
    if (!qcm_rare192pp_i32(p434)||!qcm_rare192pp_i32(p37)||!qcm_rare192pp_i32(p39)
        ||!qcm_rare192pp_i32(p445)||!qcm_rare192pp_i32(p446)||!qcm_rare192pp_u32(p451)) {issues|=qcm_rare192pp_integer;}
    return qcm_Rare192PPAddress_make(float2(p37, p39),float2(p457, p458),p452,issues);
}

float2 qcm_rare192pp_tap(float2 uv, float2 dx, float2 dy, uint packed, uint i) {
    uint shift = i<<2u;precise float x = float(int((packed>>shift)&3u)-1);
    precise float y = float(int((packed>>(shift|2u))&3u)-1);
    precise float a = x*dx.x;precise float b = x*dx.y;precise float c = a+uv.x;precise float d = b+uv.y;
    precise float e = y*dy.x;precise float f = y*dy.y;return float2(c+e, d+f);
}

float4 qcm_rare192pp_thresholds(float4 gather, float gate) {
    if (gate>0.0) {
        precise float lo = asfloat(0x3b808081u);precise float hi = asfloat(0x3f7efeffu);
        precise float p468 = max(gather.x,lo);precise float p469 = max(gather.y,lo);
        precise float p470 = max(gather.z,lo);precise float p471 = max(gather.w,lo);
        return float4(min(p468,hi), min(p469,hi), min(p470,hi), min(p471,hi));
    }
    return ((float4)(asfloat(0x3f008081u)));
}

// All four original PS array lanes receive VS scalar545. Current center alpha
// is a geometry-derived origin1 producer; native optional page is unobserved.
float qcm_rare192pp_scalar(uint word8x, uint flags, float preview_alpha) {
    precise float page_scalar = preview_alpha;
    precise float selected = select((word8x&134217728u)!=0u, 1.0, page_scalar);
    precise float scalar = 1.0*selected;
    uint selector = (flags>>4u)&7u;
    if (selector==5u) {return 1.0;}return scalar;
}

qcm_Rare192PPCoverage qcm_Rare192PPCoverage_make(uint mask, float minimum, uint issues) { qcm_Rare192PPCoverage result_struct = {mask, minimum, issues}; return result_struct; }qcm_Rare192PPCoverage qcm_rare192pp_fold(qcm_Rare192PPCoverage previous, float sample_r, float scalar, float threshold, uint tap) {
    precise float value = sample_r*scalar;precise float minimum = min(value,previous.minimum);
    uint bit = select(value>threshold, 1u<<tap, 0u);uint mask = bit|previous.mask;
    uint issues = previous.issues;
    if (!qcm_rare192pp_finite(sample_r)||!qcm_rare192pp_finite(scalar)
        ||!qcm_rare192pp_finite(threshold)||!qcm_rare192pp_finite(value)) {issues|=qcm_rare192pp_nonfinite;}
    return qcm_Rare192PPCoverage_make(mask,minimum,issues);
}