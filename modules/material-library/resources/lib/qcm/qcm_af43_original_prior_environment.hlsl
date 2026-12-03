// requires: qcm_af43_original_first_light, qcm_af43_side_material, qcm_af43_uv
// Complete value records and forward-used function declarations.
struct qcm_af43_PriorAAPair {
    float rough6152; qcm_af43_WordScalar aa6153; uint computed; uint issues;
};
struct qcm_af43_PriorInterpolants {
    float3 irradz84; float3 highlight81; float3 selfvis78;
    float selfvis76; float selfvis77; float front_sign204;
    uint3 source_tags;
};
struct qcm_af43_PriorAO {
    float scalar6231; float4 components6232; float3 additional6264;
    uint computed; uint issues;
};
struct qcm_af43_PriorBaseScene {
    float mode42_y; float intensity30_x; float additional30_y; int exponent30_w;
    uint scene724_x; float scene724_w; uint3 source_tags;
};
struct qcm_af43_PriorBase {
    float3 specular6679; float3 reflected6693; float visibility6471;
    uint computed; uint issues;
};
struct qcm_af43_PriorPolicy {
    uint scene234_x; float scene235_y; float2 scene383_zw; float4 scene384;
    uint2 screen6376; uint sample107; uint3 source_tags; uint3 texture52_tags;
};
struct qcm_af43_PriorRadiance {
    float3 rgb9142; float bound6796; float complement6743; uint computed; uint issues;
};
struct qcm_af43_PriorEntity {
    // t11 space1 GfxEntityDynamicData, own selected instance161, byte8/12/16.
    float3 entity08; uint entity20_index;
    float4 entity32; float4 entity48;
    // t9 space1 GfxEntityBoneData selected by original entity20_index; byte0/16.
    float4 bone0; uint2 bone16;
    uint3 source_tags;
};
struct qcm_af43_PriorSeedScene {
    float3 camera_relative275; float3 scene196; float4 scene8; float3 scene7;
    // These are the actual two coarse derivatives of vf.ndv_sat, computed once before varying rejection.
    float ndv_dx9254; float ndv_dy9255;
    uint3 runtime_tags; uint3 quad_tags;
};
struct qcm_af43_PriorSeed {
    qcm_af43_OriginalAccumulator seed9439; qcm_af43_SpectralResult spectral9445;
    uint computed; uint issues;
};
struct qcm_af43_PriorFirst {
    qcm_af43_PriorSeed seed; qcm_af43_FirstAccumulated first;
    uint computed; uint issues;
};
struct qcm_af43_PriorSelfvis { float3 value239; uint computed; uint issues; };
qcm_af43_PriorAAPair qcm_af43_PriorAAPair_make(float rough6152, qcm_af43_WordScalar aa6153, uint computed, uint issues);
qcm_af43_PriorInterpolants qcm_af43_PriorInterpolants_make(float3 irradz84, float3 highlight81, float3 selfvis78, float selfvis76, float selfvis77, float front_sign204, uint3 source_tags);
qcm_af43_PriorAO qcm_af43_PriorAO_make(float scalar6231, float4 components6232, float3 additional6264, uint computed, uint issues);
qcm_af43_PriorBaseScene qcm_af43_PriorBaseScene_make(float mode42_y, float intensity30_x, float additional30_y, int exponent30_w, uint scene724_x, float scene724_w, uint3 source_tags);
qcm_af43_PriorBase qcm_af43_PriorBase_make(float3 specular6679, float3 reflected6693, float visibility6471, uint computed, uint issues);
qcm_af43_PriorPolicy qcm_af43_PriorPolicy_make(uint scene234_x, float scene235_y, float2 scene383_zw, float4 scene384, uint2 screen6376, uint sample107, uint3 source_tags, uint3 texture52_tags);
qcm_af43_PriorRadiance qcm_af43_PriorRadiance_make(float3 rgb9142, float bound6796, float complement6743, uint computed, uint issues);
qcm_af43_PriorEntity qcm_af43_PriorEntity_make(float3 entity08, uint entity20_index, float4 entity32, float4 entity48, float4 bone0, uint2 bone16, uint3 source_tags);
qcm_af43_PriorSeedScene qcm_af43_PriorSeedScene_make(float3 camera_relative275, float3 scene196, float4 scene8, float3 scene7, float ndv_dx9254, float ndv_dy9255, uint3 runtime_tags, uint3 quad_tags);
qcm_af43_PriorSeed qcm_af43_PriorSeed_make(qcm_af43_OriginalAccumulator seed9439, qcm_af43_SpectralResult spectral9445, uint computed, uint issues);
bool qcm_af43_prior_finite4(float4 v);
qcm_af43_PriorAO qcm_af43_prior_ao(float mode42_y, uint2 screen_xy, Texture2DArray<uint4> t47, Texture2DArray<uint4> t48, float3 face_normal6114, float v6155, uint3 runtime_tags, uint3 t47_tags, uint3 t48_tags);
qcm_af43_PriorBase qcm_af43_prior_base(qcm_af43_ProcessedMaterial m, qcm_af43_ViewFrame vf, float3 cd5414, float3 face_normal6114, float v6155, qcm_af43_PriorInterpolants s, qcm_af43_PriorSelfvis selfvis, qcm_af43_PriorAO ao, qcm_af43_PriorBaseScene scene);
qcm_af43_PriorRadiance qcm_af43_prior_radiance_closed(qcm_af43_ProcessedMaterial m, qcm_af43_PriorBase base, qcm_af43_SpectralResult spectral, qcm_af43_PriorPolicy p, Texture2DArray<float4> t52);
qcm_af43_PriorSeed qcm_af43_prior_seed_finish(qcm_af43_ProcessedMaterial m, float3 cd5414, float3 emissive3538, float3 face_normal6114, qcm_af43_ViewFrame vf, qcm_af43_PriorAAPair aa, qcm_af43_PriorBase base, qcm_af43_PriorRadiance rad, qcm_af43_SpectralResult spectral, qcm_af43_PriorEntity e, qcm_af43_PriorSeedScene s);
qcm_af43_PriorAAPair qcm_af43_prior_aa_pair(float3 raw_unit_normal6114, float3 coarse_dx6118, float3 coarse_dy6124, float pixel_scale5428, float smoothness5420, uint3 derivative_tags);
qcm_af43_PriorFirst qcm_af43_PriorFirst_make(qcm_af43_PriorSeed seed, qcm_af43_FirstAccumulated first, uint computed, uint issues);
qcm_af43_PriorSeed qcm_af43_prior_environment_seed(uint r8_z_reload, qcm_af43_ProcessedMaterial m, qcm_af43_PriorAAPair aa, float3 cd5414, float3 emissive3538, float3 face_normal6114, qcm_af43_ViewFrame vf, qcm_af43_PriorInterpolants interpolants, qcm_af43_PriorBaseScene base_scene, qcm_af43_PriorPolicy policy, qcm_af43_PriorEntity entity, qcm_af43_PriorSeedScene seed_scene, Texture2DArray<uint4> t47, Texture2DArray<uint4> t48, Texture2DArray<float4> t52, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 runtime_tags, uint3 t47_tags, uint3 t48_tags, uint3 lut_assets, uint3 sampler_tags);
qcm_af43_PriorFirst qcm_af43_prior_first_material(uint r8_z_reload, uint r8_y_reload, qcm_af43_ProcessedMaterial m, qcm_af43_PriorAAPair aa, float3 cd5414, float3 emissive3538, float3 face_normal6114, qcm_af43_ViewFrame vf, float3 negative_view, qcm_af43_PriorInterpolants interpolants, qcm_af43_PriorBaseScene base_scene, qcm_af43_PriorPolicy policy, qcm_af43_PriorEntity entity, qcm_af43_PriorSeedScene seed_scene, Texture2DArray<uint4> t47, Texture2DArray<uint4> t48, Texture2DArray<float4> t52, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 runtime_tags, uint3 t47_tags, uint3 t48_tags, uint3 lut_assets, uint3 sampler_tags, qcm_af43_FirstLightFields light, qcm_af43_ShadowFields shadow_fields, Texture2DArray<float4> shadow_map, uint3 material_tags, uint3 scene_tags);
qcm_af43_PriorSelfvis qcm_af43_PriorSelfvis_make(float3 value239, uint computed, uint issues);
qcm_af43_PriorSelfvis qcm_af43_prior_selfvis(qcm_af43_PriorInterpolants s);
uint4 qcm_af43_prior_image_info(Texture2DArray<float4> image,uint mip) { uint w,h,layers,levels; image.GetDimensions(mip,w,h,layers,levels); return uint4(w,h,layers,levels); }
uint4 qcm_af43_prior_image_info(Texture2DArray<uint4> image,uint mip) { uint w,h,layers,levels; image.GetDimensions(mip,w,h,layers,levels); return uint4(w,h,layers,levels); }
// UNREGISTERED own af43 prior-environment finite source continuation.
// Depends on sealed qcm_af43_original_first_light and live qcm_af43_side_material/qcm_af43_uv.
// This module never accepts an authored final seed or processed BRDF.
// The admitted original branch is bit20clear and derived6796==1; other reflection paths remain pending.

qcm_af43_PriorAAPair qcm_af43_PriorAAPair_make(float rough6152, qcm_af43_WordScalar aa6153, uint computed, uint issues) { qcm_af43_PriorAAPair result_struct = {rough6152, aa6153, computed, issues}; return result_struct; }

qcm_af43_PriorInterpolants qcm_af43_PriorInterpolants_make(float3 irradz84, float3 highlight81, float3 selfvis78, float selfvis76, float selfvis77, float front_sign204, uint3 source_tags) { qcm_af43_PriorInterpolants result_struct = {irradz84, highlight81, selfvis78, selfvis76, selfvis77, front_sign204, source_tags}; return result_struct; }

qcm_af43_PriorAO qcm_af43_PriorAO_make(float scalar6231, float4 components6232, float3 additional6264, uint computed, uint issues) { qcm_af43_PriorAO result_struct = {scalar6231, components6232, additional6264, computed, issues}; return result_struct; }

qcm_af43_PriorBaseScene qcm_af43_PriorBaseScene_make(float mode42_y, float intensity30_x, float additional30_y, int exponent30_w, uint scene724_x, float scene724_w, uint3 source_tags) { qcm_af43_PriorBaseScene result_struct = {mode42_y, intensity30_x, additional30_y, exponent30_w, scene724_x, scene724_w, source_tags}; return result_struct; }

qcm_af43_PriorBase qcm_af43_PriorBase_make(float3 specular6679, float3 reflected6693, float visibility6471, uint computed, uint issues) { qcm_af43_PriorBase result_struct = {specular6679, reflected6693, visibility6471, computed, issues}; return result_struct; }

qcm_af43_PriorPolicy qcm_af43_PriorPolicy_make(uint scene234_x, float scene235_y, float2 scene383_zw, float4 scene384, uint2 screen6376, uint sample107, uint3 source_tags, uint3 texture52_tags) { qcm_af43_PriorPolicy result_struct = {scene234_x, scene235_y, scene383_zw, scene384, screen6376, sample107, source_tags, texture52_tags}; return result_struct; }

qcm_af43_PriorRadiance qcm_af43_PriorRadiance_make(float3 rgb9142, float bound6796, float complement6743, uint computed, uint issues) { qcm_af43_PriorRadiance result_struct = {rgb9142, bound6796, complement6743, computed, issues}; return result_struct; }

qcm_af43_PriorEntity qcm_af43_PriorEntity_make(float3 entity08, uint entity20_index, float4 entity32, float4 entity48, float4 bone0, uint2 bone16, uint3 source_tags) { qcm_af43_PriorEntity result_struct = {entity08, entity20_index, entity32, entity48, bone0, bone16, source_tags}; return result_struct; }

qcm_af43_PriorSeedScene qcm_af43_PriorSeedScene_make(float3 camera_relative275, float3 scene196, float4 scene8, float3 scene7, float ndv_dx9254, float ndv_dy9255, uint3 runtime_tags, uint3 quad_tags) { qcm_af43_PriorSeedScene result_struct = {camera_relative275, scene196, scene8, scene7, ndv_dx9254, ndv_dy9255, runtime_tags, quad_tags}; return result_struct; }

qcm_af43_PriorSeed qcm_af43_PriorSeed_make(qcm_af43_OriginalAccumulator seed9439, qcm_af43_SpectralResult spectral9445, uint computed, uint issues) { qcm_af43_PriorSeed result_struct = {seed9439, spectral9445, computed, issues}; return result_struct; }

bool qcm_af43_prior_finite4(float4 v) { return qcm_af43_finite3(v.xyz) && qcm_af43_finite(v.w); }

// PS A7333..7451. The selector still decides which original resources are actually loaded.
qcm_af43_PriorAO qcm_af43_prior_ao(float mode42_y, uint2 screen_xy, Texture2DArray<uint4> t47, Texture2DArray<uint4> t48, float3 face_normal6114, float v6155, uint3 runtime_tags, uint3 t47_tags, uint3 t48_tags) {
    qcm_af43_PriorAO r = qcm_af43_PriorAO_make(1.0,((float4)(0.0)),((float3)(0.0)),0u,0u);
    r.issues=qcm_af43_gate(runtime_tags,1u);
    if (r.issues!=0u) { return r; }
    if (!qcm_af43_finite(mode42_y) || !qcm_af43_finite3(face_normal6114)) {r.issues=4u;return r;}
    uint2 xy = screen_xy>>((uint2)(1u));
    uint layer = (screen_xy.x&1u)|((screen_xy.y<<1u)&2u);
    if (mode42_y>=1.0) {
        r.issues=qcm_af43_gate(t47_tags,2u); if (r.issues!=0u) {return r;}
        uint2 size = qcm_af43_prior_image_info(t47, 0).xy; uint layers = qcm_af43_prior_image_info(t47, 0u).z;
        if (any(xy>=size) || layer>=layers || any(xy>((uint2)(2147483647u)))) {r.issues=8u;return r;}
        uint word = t47.Load(int4(((int2)(xy)), int(layer), 0)).r;
        precise float v6175 = float(word&255u)*asfloat(0x3b808081u);
        precise float v6178 = float((word>>8u)&255u);
        precise float v6186 = float((word>>16u)&255u)*asfloat(0x3c008081u)-1.0;
        precise float v6187 = float(word>>24u)*asfloat(0x3c008081u)-1.0;
        precise float v6188 = abs(v6186); precise float v6189 = 1.0-v6188;
        precise float v6190 = abs(v6187); precise float v6191 = v6189-v6190;
        precise float v6192 = -v6191; precise float v6193 = max(v6192,0.0); precise float v6195 = -v6193;
        precise float v6196 = select(v6186>0.0, v6195, v6193); precise float v6197 = v6196+v6186;
        precise float v6199 = select(v6187>0.0, v6195, v6193); precise float v6200 = v6199+v6187;
        precise float v6201 = dot(float3(v6197, v6200, v6191),float3(v6197, v6200, v6191));
        if (!qcm_af43_finite(v6201) || v6201<=0.0) {r.issues=8u;return r;}
        precise float v6202 = rsqrt(v6201); precise float3 decoded = float3(v6197, v6200, v6191)*v6202;
        precise float v6206 = min(1.0,v6175); r.scalar6231=v6206;
        if (mode42_y>=2.0) {
            precise float v6209 = dot(decoded,face_normal6114); precise float v6215 = 0.0;
            if (v6209>0.0) {precise float v6212 = v6175/v6209;
                if (!qcm_af43_finite(v6212)) {r.issues=4u;return r;}
                v6215=clamp(v6212,0.0,1.0);}
            precise float3 v6216 = v6215*decoded;
            precise float v6219 = v6178*asfloat(0x3c008081u); precise float v6220 = v6155-v6219;
            r.components6232=float4(v6220, face_normal6114-v6216);
        } else {
            precise float v6225 = 1.0-v6206;
            r.components6232=float4(v6225*v6155, v6225*face_normal6114);
        }
    }
    if (mode42_y>=3.0) {
        r.issues=qcm_af43_gate(t48_tags,2u); if (r.issues!=0u) {return r;}
        uint2 size = qcm_af43_prior_image_info(t48, 0).xy; uint layers = qcm_af43_prior_image_info(t48, 0u).z;
        if (any(xy>=size) || layer>=layers || any(xy>((uint2)(2147483647u)))) {r.issues=8u;return r;}
        uint word = t48.Load(int4(((int2)(xy)), int(layer), 0)).r;
        uint v6248 = word>>27u; uint v6249 = v6248<<23u; uint v6250 = v6249+864026624u;
        precise float v6251 = asfloat(v6250);
        r.additional6264=v6251*float3(float(word&511u), float((word>>9u)&511u), float((word>>18u)&511u));
    }
    if (!qcm_af43_finite(r.scalar6231) || !qcm_af43_prior_finite4(r.components6232)
        || !qcm_af43_finite3(r.additional6264)) {r.issues=4u;return r;}
    r.computed=1u;return r;
}

// PS A530..553, A7452..7506 and A7583..7884.
// IRRADZ/HIGHLIGHT_DIR_VIS/SELFVIS are source interpolants, not editable finished colour/seed.
qcm_af43_PriorBase qcm_af43_prior_base(qcm_af43_ProcessedMaterial m, qcm_af43_ViewFrame vf, float3 cd5414, float3 face_normal6114, float v6155, qcm_af43_PriorInterpolants s, qcm_af43_PriorSelfvis selfvis, qcm_af43_PriorAO ao, qcm_af43_PriorBaseScene scene) {
    qcm_af43_PriorBase r = qcm_af43_PriorBase_make(((float3)(0.0)),((float3)(0.0)),0.0,0u,0u);
    r.issues=qcm_af43_gate(s.source_tags,1u)|qcm_af43_gate(scene.source_tags,1u);
    if (r.issues!=0u) {return r;}
    if (m.computed!=1u || m.issues!=0u || vf.computed!=1u || vf.issues!=0u || ao.computed!=1u || ao.issues!=0u
        || selfvis.computed!=1u || selfvis.issues!=0u) {
        r.issues=m.issues|vf.issues|ao.issues|selfvis.issues|32u;return r;
    }
    if (!qcm_af43_finite3(cd5414) || !qcm_af43_finite3(face_normal6114) || !qcm_af43_finite3(s.irradz84)
        || !qcm_af43_finite3(s.highlight81) || !qcm_af43_finite3(s.selfvis78)
        || !qcm_af43_finite(s.selfvis76) || !qcm_af43_finite(s.selfvis77)
        || !qcm_af43_finite(s.front_sign204) || (s.front_sign204!=1.0 && s.front_sign204!= -1.0)
        || !qcm_af43_finite(scene.mode42_y) || !qcm_af43_finite(scene.intensity30_x)
        || !qcm_af43_finite(scene.additional30_y) || !qcm_af43_finite(scene.scene724_w)) {r.issues=4u;return r;}
    precise float3 self239 = selfvis.value239;
    precise float v6267 = 1.0-s.selfvis76; precise float v6268 = v6267*2.0;
    precise float v6269 = s.selfvis76*s.selfvis76; precise float v6270 = 1.0-v6269;
    precise float v6271 = v6268*s.selfvis77; precise float v6272 = v6270*s.selfvis77;
    precise float3 v6273 = self239*v6272;
    precise float v6276 = dot(v6273,face_normal6114);
    if (!qcm_af43_finite(v6276)) {r.issues=4u;return r;}
    precise float v6277 = clamp(v6276,0.0,1.0);
    precise float v6278 = min(ao.scalar6231,v6277);
    precise float v6283 = (v6155-v6271)+ao.components6232.x;
    precise float3 v6284 = (face_normal6114-v6273)+ao.components6232.yzw;
    precise float v6287 = 1.0-v6278; precise float v6288 = 2.0-ao.scalar6231; precise float v6289 = v6288-v6277;
    if (v6289==0.0) {r.issues=8u;return r;}
    precise float v6290 = v6287/v6289;
    if (!qcm_af43_finite(v6290)) {r.issues=4u;return r;}
    precise float v6291 = clamp(v6290,0.0,1.0);
    precise float v6292 = v6291*v6283; precise float3 v6293 = v6291*v6284;
    precise float v6296 = v6155-v6292; precise float3 v6297 = face_normal6114-v6293;
    precise float v6300 = dot(face_normal6114,v6297); precise float v6301 = v6296*2.0; precise float v6302 = v6300*3.0;
    precise float v6303 = v6301-v6302; precise float v6304 = v6300*6.0; precise float v6305 = v6296*3.0;
    precise float v6306 = v6304-v6305; precise float3 v6307 = v6306*face_normal6114;
    precise float3 v6310 = v6300*face_normal6114; precise float3 v6313 = v6297-v6310;
    precise float3 v6316 = v6313*1.5; precise float3 v6319 = v6307+v6316;
    precise float v6402 = dot(face_normal6114,v6319); precise float v6403 = min(m.scalar5421,v6278);
    precise float v6450 = v6303; precise float3 v6451 = v6319;
    if (m.scalar5421<v6278) {
        precise float v6406 = v6402*asfloat(0x3f2aaaabu);
        precise float3 v6415 = (v6319-v6402*face_normal6114)*asfloat(0x3f2aaaabu);
        precise float v6416 = m.scalar5421-v6278; precise float v6417 = v6303+v6416;
        precise float v6418 = v6417*2.0; precise float v6419 = v6402+v6418; precise float v6420 = v6417+v6406;
        precise float3 v6422 = v6420*face_normal6114+v6415;
        precise float v6427 = dot(face_normal6114,v6422); precise float v6428 = v6419*2.0; precise float v6429 = v6427*3.0;
        v6450=v6428-v6429;
        precise float v6431 = v6427*6.0; precise float v6432 = v6419*3.0; precise float v6433 = v6431-v6432;
        precise float3 v6434 = v6433*face_normal6114; precise float3 v6437 = v6427*face_normal6114;
        precise float3 v6440 = v6422-v6437; precise float3 v6443 = v6440*1.5; v6451=v6434+v6443;
    }
    precise float v6454 = dot(v6451,face_normal6114); precise float v6455 = v6450*0.5;
    precise float v6456 = v6454*asfloat(0x3e371555u); precise float v6457 = v6456+v6455;
    precise float v6458 = v6454*asfloat(0x3d838000u); precise float v6459 = v6458+v6455;
    precise float3 v6460 = v6459*face_normal6114; precise float3 v6463 = v6451*asfloat(0x3ed8eaabu);
    precise float3 v6466 = v6460+v6463; precise float v6469 = dot(v6466,m.normal5417); precise float v6470 = v6457+v6469;
    if (!qcm_af43_finite(v6470)) {r.issues=4u;return r;}
    precise float v6471 = clamp(v6470,0.0,1.0);
    // Original 127-exponent signed subtraction and wrapping shifts retained within proven nsw domain.
    if (scene.exponent30_w< -2147483520) {r.issues=8u;return r;}
    int v6476 = 127-scene.exponent30_w; uint v6477 = asuint(v6476)<<23u;
    precise float v6478 = asfloat(v6477); precise float v6479 = v6478*scene.additional30_y;
    precise float3 v6480 = v6479*ao.additional6264;

    precise float3 v6483 = max(cd5414,m.f0_6391);
    precise float v6486 = v6454+v6450;
    if (!qcm_af43_finite(v6486)) {r.issues=4u;return r;}
    precise float v6487 = clamp(v6486,0.0,1.0);
    precise float3 v6488 = ((float3)(asfloat(0x3e3851ecu)))-v6483;
    precise float3 v6491 = v6487*v6488; precise float3 v6494 = v6491+v6483;
    precise float v6499 = dot(m.normal5417,face_normal6114); precise float v6500 = v6499*0.5;
    precise float v6501 = v6500+0.5;
    if (!qcm_af43_finite(v6501)) {r.issues=4u;return r;}
    precise float v6502 = clamp(v6501,0.0,1.0);
    precise float v6503 = dot(vf.reflection,face_normal6114); precise float v6504 = v6503*0.5;
    precise float v6505 = v6504+0.5;
    if (!qcm_af43_finite(v6505)) {r.issues=4u;return r;}
    precise float v6506 = clamp(v6505,0.0,1.0);
    precise float v6532 = 0.0;
    precise float3 v6533 = ((float3)(0.0)); precise float3 v6536 = ((float3)(0.0));
    if (scene.mode42_y<3.0) {
        precise float v6511 = -v6469; precise float3 v6512 = v6494+((float3)(v6403)); precise float3 v6513 = v6512*v6494;
        precise float v6518 = v6511-v6457; precise float v6519 = v6518+v6502;
        if (!qcm_af43_finite(v6519)) {r.issues=4u;return r;}
        precise float v6520 = clamp(v6519,0.0,1.0);
        v6533=v6513*v6520;
        precise float v6524 = dot(v6466,vf.reflection); v6532=v6524;
        precise float v6525 = v6506-v6457; precise float v6526 = v6525-v6524; if (!qcm_af43_finite(v6526)) {r.issues=4u;return r;}
        precise float v6527 = clamp(v6526,0.0,1.0);
        v6536=v6527*v6483;
    } else {
        precise float v6509 = dot(v6466,vf.reflection); v6532=v6509;
    }
    precise float v6539 = 1.0-v6502; precise float v6540 = clamp(v6539,0.0,1.0);
    precise float3 v6541 = v6540*v6483; precise float3 v6544 = v6541+v6533;
    precise float v6547 = 1.0-v6506; precise float v6548 = clamp(v6547,0.0,1.0);
    precise float3 v6549 = v6548*v6483; precise float3 v6552 = v6549+v6536;
    precise float v6555 = 1.0-v6403; precise float3 v6590 = ((float3)(0.0)); precise float3 v6593 = ((float3)(0.0));
    if (scene.mode42_y>=3.0) {
        precise float3 v6557 = v6544*v6480; precise float3 v6560 = v6552*v6480;
        // The division executes before source select even when its result is not selected.
        if (v6555==0.0) {r.issues=8u;return r;}
        precise float v6564 = 1.0/v6555; precise float v6565 = select(v6555>0.0, v6564, 1.0);
        precise float3 v6566 = v6565*v6480;
        precise float v6569 = 0.5-v6455; precise float v6570 = v6569-v6456; precise float v6571 = v6570-v6469;
        precise float v6572 = v6571+v6500;
        if (!qcm_af43_finite(v6572)) {r.issues=4u;return r;}
        precise float v6573 = clamp(v6572,0.0,1.0);
        precise float3 v6574 = v6566*v6573; v6593=v6574+v6557;
        precise float v6580 = v6504+v6570; precise float v6581 = v6580-v6532; if (!qcm_af43_finite(v6581)) {r.issues=4u;return r;}
        precise float v6582 = clamp(v6581,0.0,1.0);
        precise float3 v6583 = v6582*v6566; v6590=v6583+v6560;
    }
    precise float v6596 = dot(face_normal6114,s.highlight81);
    if (!qcm_af43_finite(v6596)) {r.issues=4u;return r;}
    precise float v6597 = clamp(v6596,0.0,1.0);
    precise float v6598 = v6597-v6596; precise float3 v6599 = v6598*face_normal6114; precise float3 v6602 = v6599+s.highlight81;
    precise float v6605 = 1.0-v6597; precise float v6606 = dot(m.normal5417,v6602); precise float v6607 = max(v6606,0.0);
    precise float v6608 = v6605*v6471; precise float v6609 = dot(v6602,v6602);
    if (!qcm_af43_finite(v6609) || v6609<=0.0) {r.issues=8u;return r;}
    precise float v6610 = rsqrt(v6609); precise float3 v6611 = v6610*v6602;
    precise float v6614 = dot(v6451,v6611); precise float v6615 = v6614+v6450;
    if (!qcm_af43_finite(v6615)) {r.issues=4u;return r;}
    precise float v6616 = clamp(v6615,0.0,1.0);
    precise float v6617 = v6605*v6555; precise float v6618 = v6617+v6403; precise float v6619 = min(v6616,v6618);
    precise float v6620 = v6619*v6607; precise float v6621 = v6620+v6608;
    precise float v6622 = dot(vf.reflection,v6602); precise float v6623 = max(v6622,0.0);
    precise float v6624 = v6532+v6457;
    if (!qcm_af43_finite(v6624)) {r.issues=4u;return r;}
    precise float v6625 = clamp(v6624,0.0,1.0); precise float v6626 = v6625*v6605;
    precise float v6627 = v6623*v6619; precise float v6628 = v6626+v6627;
    precise float3 irrad = float3(abs(s.irradz84.x), s.irradz84.y, s.irradz84.z);
    precise float v6629 = dot(irrad,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float3 v6630 = ((float3)(v6621))+v6544; precise float3 v6631 = v6630*irrad;
    precise float3 v6636 = ((float3)(v6628))+v6552; precise float3 v6637 = v6636*irrad;
    precise float3 v6642 = v6631+v6593; precise float3 v6645 = v6637+v6590;
    uint v6648 = asuint(scene.exponent30_w)<<23u;
    uint v6649 = v6648+1065353216u; precise float v6650 = asfloat(v6649);
    precise float v6652 = v6650*scene.intensity30_x;
    precise float3 v6653 = v6642*v6652; precise float3 v6656 = v6645*v6652; precise float v6659 = v6629*v6650;
    precise float3 v6675 = v6653;
    if (scene.scene724_x!=0u && m.lobe6111!=1.0) {
        precise float v6668 = m.lobe6111-1.0; precise float v6669 = scene.scene724_w*v6668;
        precise float v6670 = v6669+1.0; v6675=v6670*v6653;
        if (!qcm_af43_finite(v6670)) {r.issues=4u;return r;}
    }
    bool mono = (m.class_word3649&1u)!=0u;
    precise float v6678 = dot(v6675,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    r.specular6679=select(mono, float3(0.0, v6678, 0.0), v6675);
    precise float v6691 = dot(v6656,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    r.reflected6693=select(mono, float3(0.0, v6691, 0.0), float3(v6656.x, v6656.y, v6656.z));
    r.visibility6471=v6471;
    if (!qcm_af43_finite(v6290) || !qcm_af43_finite(v6478) || !qcm_af43_finite(v6479)
        || !qcm_af43_finite(v6650) || !qcm_af43_finite(v6652) || !qcm_af43_finite(v6659)
        || !qcm_af43_finite3(v6451) || !qcm_af43_finite3(v6466) || !qcm_af43_finite3(v6480)
        || !qcm_af43_finite3(v6544) || !qcm_af43_finite3(v6552) || !qcm_af43_finite3(v6590)
        || !qcm_af43_finite3(v6593) || !qcm_af43_finite3(v6642) || !qcm_af43_finite3(v6645)
        || !qcm_af43_finite3(v6653) || !qcm_af43_finite3(v6656) || !qcm_af43_finite3(v6675)
        || !qcm_af43_finite3(r.specular6679) || !qcm_af43_finite3(r.reflected6693)) {r.issues=4u;return r;}
    r.computed=1u;return r;
}

// PS A7960..8065 and A10662..10665. Derived6796, not a new "no-environment" mode, admits this finite cut.
qcm_af43_PriorRadiance qcm_af43_prior_radiance_closed(qcm_af43_ProcessedMaterial m, qcm_af43_PriorBase base, qcm_af43_SpectralResult spectral, qcm_af43_PriorPolicy p, Texture2DArray<float4> t52) {
    qcm_af43_PriorRadiance r = qcm_af43_PriorRadiance_make(((float3)(0.0)),0.0,0.0,0u,0u);
    r.issues=qcm_af43_gate(p.source_tags,1u); if (r.issues!=0u) {return r;}
    if (m.computed!=1u || m.issues!=0u || base.computed!=1u || base.issues!=0u
        || spectral.computed!=1u || spectral.issues!=0u) {
        r.issues=m.issues|base.issues|spectral.issues|32u;return r;
    }
    if (!qcm_af43_finite(p.scene235_y) || !qcm_af43_finite2(p.scene383_zw)
        || !qcm_af43_prior_finite4(p.scene384)) {r.issues=4u;return r;}
    precise float v6741 = max(spectral.rgb.y,spectral.rgb.z); precise float v6742 = max(spectral.rgb.x,v6741);
    precise float v6743 = 1.0-v6742; r.complement6743=v6743;
    bool v6756 = false;
    if (p.scene235_y<1.0) {
        v6756=(m.class_word3649&64u)==0u || (p.scene234_x&1024u)!=0u;
    }
    // Preserve the earlier load even though the closed branch does not later select its value.
    if (v6756) {
        r.issues=qcm_af43_gate(p.texture52_tags,2u); if (r.issues!=0u) {return r;}
        uint2 xy = p.screen6376>>((uint2)(1u));
        uint2 size = qcm_af43_prior_image_info(t52, 0).xy; uint layers = qcm_af43_prior_image_info(t52, 0u).z;
        if (any(xy>=size) || p.sample107>=layers || any(xy>((uint2)(2147483647u)))) {r.issues=8u;return r;}
        precise float3 sample6761 = t52.Load(int4(((int2)(xy)), int(p.sample107), 0)).rgb;
        if (!qcm_af43_finite3(sample6761)) {r.issues=4u;return r;}
        // Original class predicates %6766..6771 are still evaluated at the load boundary.
        uint v6766 = (m.class_word3649>>2u)&7u; uint v6767 = v6766&3u;
        bool v6768 = v6767!=1u; bool v6769 = v6766!=2u; bool v6770 = v6768&&v6769;
        // These produced values are unused solely under the proved 6796==1 phi.
    }
    bool v6778 = (m.class_word3649&64u)==0u;
    precise float v6779 = v6742*m.aa6153.value; precise float v6780 = v6779+m.aa6153.value;
    precise float v6786 = select(v6778, p.scene384.z, p.scene384.x);
    precise float v6787 = select(v6778, p.scene384.w, p.scene384.y);
    precise float v6791 = v6786*m.aa6153.value; precise float v6792 = v6791+v6787; precise float v6793 = clamp(v6792,0.0,1.0);
    precise float v6794 = p.scene383_zw.x*v6780; precise float v6795 = v6794+p.scene383_zw.y;
    precise float v6796 = clamp(v6795,0.0,1.0);
    if (!qcm_af43_finite(v6742) || !qcm_af43_finite(v6779) || !qcm_af43_finite(v6780)
        || !qcm_af43_finite(v6791) || !qcm_af43_finite(v6792)
        || !qcm_af43_finite(v6794) || !qcm_af43_finite(v6795)) {r.issues=4u;return r;}
    // Source computes the %6793 class admission predicates before testing %6796.
    if (v6793<1.0) {
        uint v6799 = (m.class_word3649>>2u)&7u; uint v6800 = v6799&3u;
        bool v6801 = v6800!=1u; bool v6802 = v6799!=2u; bool v6803 = v6801&&v6802;
    }
    r.bound6796=v6796;
    if (v6796<1.0) {r.issues=64u;return r;}
    // %9142/%9143/%9144 predecessor %6805: exactly %6693/%6692/%6690.
    r.rgb9142=base.reflected6693; r.computed=1u;return r;
}

// PS A10666..10976, including source entity/bone unpack, two derivatives, word operations and every Side operation.
qcm_af43_PriorSeed qcm_af43_prior_seed_finish(qcm_af43_ProcessedMaterial m, float3 cd5414, float3 emissive3538, float3 face_normal6114, qcm_af43_ViewFrame vf, qcm_af43_PriorAAPair aa, qcm_af43_PriorBase base, qcm_af43_PriorRadiance rad, qcm_af43_SpectralResult spectral, qcm_af43_PriorEntity e, qcm_af43_PriorSeedScene s) {
    qcm_af43_PriorSeed r = qcm_af43_PriorSeed_make(qcm_af43_OriginalAccumulator_make(((float3)(0.0)),((float3)(0.0)),0u,0u),
        qcm_af43_SpectralResult_make(((float3)(0.0)),0.0,0u,0u),0u,0u);
    r.issues=qcm_af43_gate(e.source_tags,1u)|qcm_af43_gate(s.runtime_tags,1u)|qcm_af43_gate(s.quad_tags,1u);
    if (r.issues!=0u) {return r;}
    if (m.computed!=1u || m.issues!=0u || vf.computed!=1u || vf.issues!=0u
        || aa.computed!=1u || aa.issues!=0u || aa.aa6153.computed!=1u || aa.aa6153.issues!=0u || base.computed!=1u || base.issues!=0u || rad.computed!=1u || rad.issues!=0u
        || spectral.computed!=1u || spectral.issues!=0u) {
        r.issues=m.issues|vf.issues|aa.issues|aa.aa6153.issues|base.issues|rad.issues|spectral.issues|32u;return r;
    }
    if (!qcm_af43_finite3(cd5414) || !qcm_af43_finite3(emissive3538) || !qcm_af43_finite3(face_normal6114)
        || !qcm_af43_finite3(e.entity08) || !qcm_af43_prior_finite4(e.entity32) || !qcm_af43_prior_finite4(e.entity48)
        || !qcm_af43_prior_finite4(e.bone0) || !qcm_af43_finite3(s.camera_relative275)
        || !qcm_af43_finite3(s.scene196) || !qcm_af43_prior_finite4(s.scene8) || !qcm_af43_finite3(s.scene7)
        || !qcm_af43_finite(s.ndv_dx9254) || !qcm_af43_finite(s.ndv_dy9255)) {r.issues=4u;return r;}
    if (!qcm_af43_finite(aa.rough6152) || !qcm_af43_finite(aa.aa6153.value)
        || !qcm_af43_finite(vf.ndv_sat)) {r.issues=4u;return r;}
    if (vf.ndv_sat<0.0 || vf.ndv_sat>1.0
        || asuint(m.aa6153.value)!=asuint(aa.aa6153.value)) {r.issues=8u;return r;}
    uint v9171 = e.bone16.x&2097151u; precise float v9172 = float(v9171);
    uint v9173 = e.bone16.x>>21u; uint v9174 = e.bone16.y<<11u; uint v9175 = v9174&2095104u;
    uint v9176 = v9175|v9173; precise float v9177 = float(v9176);
    uint v9178 = e.bone16.y>>10u; uint v9179 = v9178&2097151u; precise float v9180 = float(v9179);
    precise float3 v9181 = float3(v9172, v9177, v9180)/2097151.0;
    precise float3 v9184 = v9181*2.0; precise float3 v9187 = v9184-((float3)(1.0));
    precise float3 v9190 = e.bone0.w*v9187; precise float3 v9193 = e.bone0.xyz+v9190;
    precise float3 v9200 = v9193-s.scene196; precise float3 v9203 = v9200-s.camera_relative275;
    precise float v9206 = v9203.x*v9203.x; precise float v9207 = v9203.y*v9203.y; precise float v9208 = v9207+v9206;
    precise float v9209 = v9203.z*v9203.z; precise float v9210 = v9208+v9209;
    precise float v9211 = sqrt(v9210); precise float v9212 = e.bone0.w*2.0;
    if (v9212==0.0) {r.issues=8u;return r;}
    precise float v9213 = v9211/v9212; precise float v9214 = 1.0-v9213;
    if (!qcm_af43_finite(v9213) || !qcm_af43_finite(v9214)) {r.issues=4u;return r;}
    precise float v9215 = clamp(v9214,0.0,1.0);
    precise float v9218 = s.scene8.x*v9215; precise float v9220 = v9218+s.scene8.y;
    if (!qcm_af43_finite(v9220)) {r.issues=4u;return r;}
    precise float v9221 = clamp(v9220,0.0,1.0);
    precise float v9222 = dot(float3(0.0, 0.0, 1.0),face_normal6114);
    precise float v9224 = v9222*s.scene8.z; precise float v9226 = v9224+s.scene8.w;
    if (!qcm_af43_finite(v9226)) {r.issues=4u;return r;}
    precise float v9227 = clamp(v9226,0.0,1.0);
    precise float v9228 = v9227*v9221; precise float v9229 = v9228*e.entity08.x; precise float v9230 = v9228*e.entity08.z;
    precise float v9231 = dot(cd5414,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (!qcm_af43_finite(v9231)) {r.issues=4u;return r;}
    precise float3 v9242 = ((float3)(1.0));
    if (v9231>asfloat(0x33ff8cf1u)) {
        precise float v9234 = 1.0/v9231; precise float3 v9235 = v9234*cd5414;
        if (!qcm_af43_finite(v9234) || !qcm_af43_finite3(v9235)) {r.issues=4u;return r;}
        v9242=clamp(v9235,((float3)(0.0)),((float3)(1.0)));
    }
    precise float3 v9245 = e.entity32.xyz-v9242; precise float3 v9248 = v9245*e.entity32.w; precise float3 v9251 = v9248+v9242;
    precise float v9256 = s.ndv_dx9254*s.ndv_dx9254; precise float v9257 = s.ndv_dy9255*s.ndv_dy9255;
    precise float v9258 = v9257+v9256; precise float v9259 = sqrt(v9258); precise float v9260 = max(v9259,e.entity08.y);
    precise float v9261 = clamp(v9260,0.0,1.0);
    precise float v9265 = s.scene7.z-s.scene7.y; precise float v9266 = v9265*v9261; precise float v9267 = v9266+s.scene7.y;
    precise float v9268 = v9267*4.0; precise float v9269 = 5.0-v9268; precise float v9270 = 1.0-vf.ndv_sat;
    precise float v9271 = v9267*asfloat(0x4f7dfc4au); precise float v9272 = v9271+asfloat(0xcf7dfc4au);
    int v9273 = asint(v9270); precise float v9274 = float(v9273);
    precise float v9275 = v9269*v9274; precise float v9276 = v9272+v9275;
    if (!qcm_af43_finite(v9276) || v9276< -2147483648.0 || v9276>=2147483648.0) {r.issues=8u;return r;}
    int v9277 = int(v9276); precise float v9278 = asfloat(v9277);
    if (!qcm_af43_finite(v9278)) {r.issues=4u;return r;}
    precise float v9279 = clamp(v9278,0.0,1.0);
    precise float v9280 = s.scene7.x; precise float3 v9281 = ((float3)(1.0))-base.specular6679;
    precise float3 v9284 = v9280*v9281; precise float3 v9287 = v9284+base.specular6679;
    precise float v9290 = v9229*v9279; precise float3 v9291 = v9290*v9251; precise float3 v9292 = v9291*v9287;
    precise float3 v9297 = v9292+emissive3538;
    precise float v9300 = vf.ndv_sat*0.5; precise float v9301 = v9300+0.5;
    // Actual %6152 is retained beside %6153 from their one original producer; no inverse subtraction.
    precise float rough6152 = aa.rough6152; precise float rough_squared = rough6152*rough6152;
    if (!qcm_af43_finite(rough_squared)) {r.issues=4u;return r;}
    int v9303 = asint(v9301); int v9304 = v9303>>1;
    if (v9304>2147483647-532487669) {r.issues=8u;return r;}
    int v9305 = v9304+532487669; precise float v9306 = asfloat(v9305);
    precise float v9307 = rough6152*asfloat(0x3fcccccdu);
    precise float v9308 = 1.25-v9307; precise float v9309 = rough6152*asfloat(0x3e4ccccdu);
    precise float v9310 = asfloat(0x3f0ccccdu)-v9309; precise float v9311 = max(v9310,v9308);
    precise float v9312 = rough_squared*4.0;
    if (!qcm_af43_finite(v9312)) {r.issues=4u;return r;}
    precise float v9313 = min(v9312,1.0); precise float v9314 = v9313+v9306;
    precise float v9315 = v9314*v9311; precise float v9316 = v9306+asfloat(0x3ccccccdu);
    if (v9316==0.0) {r.issues=8u;return r;}
    precise float v9317 = v9315/v9316; precise float v9318 = v9317*v9301;
    precise float v9319 = v9274*5.0; precise float v9320 = v9319+asfloat(0xcf7dfc4au);
    if (!qcm_af43_finite(v9320) || v9320< -2147483648.0 || v9320>=2147483648.0) {r.issues=8u;return r;}
    int v9321 = int(v9320); precise float v9322 = asfloat(v9321);
    if (!qcm_af43_finite(v9322)) {r.issues=4u;return r;}
    precise float v9323 = clamp(v9322,0.0,1.0); precise float v9324 = 1.0-v9323;
    precise float v9325 = v9324*asfloat(0x3f866666u); precise float v9326 = v9318-v9325;
    precise float v9327 = v9326*rough6152; precise float v9328 = rough_squared*asfloat(0x3ec28f5cu);
    precise float v9329 = v9325+v9328; precise float v9330 = v9329+v9327; precise float v9331 = 1.0-v9330;
    precise float v9332 = v9331*m.extra5424; precise float v9333 = v9332+v9330;
    precise float v9342 = 0.0;
    if (m.coat4849>0.0) {
        precise float v9336 = vf.ndv_sat*asfloat(0x3f630ea2u); precise float v9337 = v9336+asfloat(0x3d090258u);
        precise float v9338 = v9337*vf.ndv_sat; precise float v9339 = v9338+asfloat(0x3c98a28eu);
        v9342=v9339*m.coat4849;
    }
    precise float3 v9343 = e.entity48.xyz-((float3)(1.0)); precise float3 v9346 = v9343*e.entity48.w;
    precise float3 v9349 = v9346+((float3)(1.0)); precise float v9352 = v9230+1.0; precise float3 v9353 = v9352*v9349;
    precise float3 v9356 = ((float3)(1.0))-v9353; precise float3 v9359 = v9280*v9356; precise float3 v9362 = v9359+v9353;
    precise float v9365 = v9280*v9230; precise float3 v9366 = v9365*v9349;
    precise float3 v9369 = base.specular6679-rad.rgb9142; precise float3 v9372 = v9369*m.coefficient2429;
    precise float3 v9375 = v9372+rad.rgb9142; precise float v9378 = m.coefficient2429*4.0; precise float v9379 = 5.0-v9378;
    precise float v9380 = m.coefficient2429*asfloat(0x4f7dfc4au); precise float v9381 = v9380+asfloat(0xcf7dfc4au);
    precise float v9382 = v9274*v9379; precise float v9383 = v9381+v9382;
    if (!qcm_af43_finite(v9383) || v9383< -2147483648.0 || v9383>=2147483648.0) {r.issues=8u;return r;}
    int v9384 = int(v9383); precise float v9385 = asfloat(v9384);
    if (!qcm_af43_finite(v9385)) {r.issues=4u;return r;}
    precise float v9386 = clamp(v9385,0.0,1.0); precise float v9387 = v9386*m.rho5423;
    precise float3 v9388 = v9375*m.relative2421; precise float3 v9389 = v9388*v9387; precise float v9394 = 1.0-v9387;
    precise float v6743 = rad.complement6743;
    precise float v9395 = v9394*v6743; precise float3 v9396 = v9333*v9362; precise float3 v9399 = ((float3)(v9342))+v9396;
    precise float3 v9402 = v9399*base.specular6679; precise float3 v9405 = v9402*v9395; precise float3 v9408 = v9405+v9366;
    precise float3 v9411 = rad.rgb9142*spectral.rgb; precise float3 v9412 = v9411*v9394; precise float3 v9417 = v9412+v9389;
    precise float3 v9420 = spectral.energy_gain*m.f0_6391; precise float3 v9423 = v9420+((float3)(1.0));
    precise float3 v9426 = v9417*v9423; precise float3 v9429 = v9297+v9426; precise float3 v9430 = v9429*m.coverage3545;
    precise float3 v9435 = v9408*m.coverage3545;
    if (!qcm_af43_finite3(v9193) || !qcm_af43_finite(v9210) || !qcm_af43_finite(v9212)
        || !qcm_af43_finite(v9213) || !qcm_af43_finite(v9220) || !qcm_af43_finite(v9226)
        || !qcm_af43_finite3(v9251) || !qcm_af43_finite(v9258) || !qcm_af43_finite(v9267)
        || !qcm_af43_finite(v9271) || !qcm_af43_finite(v9272) || !qcm_af43_finite(v9275)
        || !qcm_af43_finite(v9306) || !qcm_af43_finite(v9317) || !qcm_af43_finite(v9333)
        || !qcm_af43_finite(v9342) || !qcm_af43_finite3(v9362) || !qcm_af43_finite3(v9366)
        || !qcm_af43_finite(v9387) || !qcm_af43_finite3(v9389) || !qcm_af43_finite3(v9399)
        || !qcm_af43_finite3(v9430) || !qcm_af43_finite3(v9435)) {r.issues=4u;return r;}
    r.seed9439=qcm_af43_OriginalAccumulator_make(v9430,v9435,1u,0u);
    r.spectral9445=spectral; r.computed=1u;return r;
}

// Retain both original AA outputs without recalculation. Full inverse restores the exact admitted-domain Side helper.
qcm_af43_PriorAAPair qcm_af43_prior_aa_pair(float3 raw_unit_normal6114, float3 coarse_dx6118, float3 coarse_dy6124, float pixel_scale5428, float smoothness5420, uint3 derivative_tags) {
    qcm_af43_PriorAAPair r = qcm_af43_PriorAAPair_make(0.0,qcm_af43_WordScalar_make(0.0,0u,0u),0u,0u);
    uint gate = qcm_af43_gate(derivative_tags,1u);
    if (gate!=0u) { r.issues=gate; return r; }
    if (!qcm_af43_finite3(raw_unit_normal6114) || !qcm_af43_finite3(coarse_dx6118)
        || !qcm_af43_finite3(coarse_dy6124) || !qcm_af43_finite(pixel_scale5428)
        || !qcm_af43_finite(smoothness5420)) { r.issues=4u; return r; }
    precise float v5459 = 1.0-smoothness5420;
    precise float v5460 = max(v5459,asfloat(0x3cf5c28fu));
    precise float v5461 = v5460*v5460;
    precise float v6117 = pixel_scale5428*asfloat(0x3eb504f3u);
    precise float3 v6130 = abs(coarse_dy6124)+abs(coarse_dx6118);
    precise float3 v6133 = v6130*v6117;
    precise float3 v6136 = v6133+raw_unit_normal6114;
    precise float v6139 = dot(v6136,v6136);
    if (!qcm_af43_finite(v6139) || v6139<=0.0) { r.issues=8u; return r; }
    precise float v6140 = rsqrt(v6139);
    precise float3 v6141 = v6140*v6136;
    precise float v6144 = dot(v6141,raw_unit_normal6114);
    precise float v6145 = v6144-1.0;
    precise float v6146 = v5461*v5461;
    precise float v6147 = v6145*asfloat(0x3c5e5bd8u);
    precise float v6148 = v6146-v6147;
    precise float v6149 = max(v6148,0.0);
    if (!qcm_af43_finite(v6149)) { r.issues=4u; return r; }
    if (v6149<=0.0) { r.issues=8u; return r; }
    precise float v6150 = log2(v6149);
    precise float v6151 = v6150*0.25;
    precise float v6152 = exp2(v6151);
    precise float v6153 = 1.0-v6152;
    if (!qcm_af43_finite(v5459) || !qcm_af43_finite(v5461)
        || !qcm_af43_finite(v6117) || !qcm_af43_finite3(v6130)
        || !qcm_af43_finite3(v6133) || !qcm_af43_finite3(v6136)
        || !qcm_af43_finite3(v6141) || !qcm_af43_finite(v6144)
        || !qcm_af43_finite(v6146) || !qcm_af43_finite(v6147)
        || !qcm_af43_finite(v6150) || !qcm_af43_finite(v6152)
        || !qcm_af43_finite(v6153)) { r.issues=4u; return r; }
    r.rough6152=v6152; r.aa6153=qcm_af43_WordScalar_make(v6153,1u,0u); r.computed=1u; return r;
}


qcm_af43_PriorFirst qcm_af43_PriorFirst_make(qcm_af43_PriorSeed seed, qcm_af43_FirstAccumulated first, uint computed, uint issues) { qcm_af43_PriorFirst result_struct = {seed, first, computed, issues}; return result_struct; }

// Complete original source producer for the finite %6805 predecessor of %9141.
// Every sample has its original conditional selector. Unsupported probe/SSR is not a zero seed.
qcm_af43_PriorSeed qcm_af43_prior_environment_seed(uint r8_z_reload, qcm_af43_ProcessedMaterial m, qcm_af43_PriorAAPair aa, float3 cd5414, float3 emissive3538, float3 face_normal6114, qcm_af43_ViewFrame vf, qcm_af43_PriorInterpolants interpolants, qcm_af43_PriorBaseScene base_scene, qcm_af43_PriorPolicy policy, qcm_af43_PriorEntity entity, qcm_af43_PriorSeedScene seed_scene, Texture2DArray<uint4> t47, Texture2DArray<uint4> t48, Texture2DArray<float4> t52, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 runtime_tags, uint3 t47_tags, uint3 t48_tags, uint3 lut_assets, uint3 sampler_tags) {
    qcm_af43_PriorSeed r = qcm_af43_PriorSeed_make(qcm_af43_OriginalAccumulator_make(((float3)(0.0)),((float3)(0.0)),0u,0u),
        qcm_af43_SpectralResult_make(((float3)(0.0)),0.0,0u,0u),0u,0u);
    // %239 is produced from its own interpolant before the AO texture loads.
    qcm_af43_PriorSelfvis selfvis = qcm_af43_prior_selfvis(interpolants);
    if (selfvis.computed!=1u || selfvis.issues!=0u) {r.issues=selfvis.issues|32u;return r;}
    // Original %6154/%6155 is produced once and transported into both AO/base consumers.
    precise float v6154 = dot(face_normal6114,((float3)(0.0))); precise float v6155 = v6154+2.0;
    if (!qcm_af43_finite(v6155)) {r.issues=4u;return r;}
    // %6230/%6263/%6674 execute before the original raw bit20 branch.
    qcm_af43_PriorAO ao = qcm_af43_prior_ao(base_scene.mode42_y,policy.screen6376,t47,t48,face_normal6114,v6155,
        runtime_tags,t47_tags,t48_tags);
    if (ao.computed!=1u || ao.issues!=0u) {r.issues=ao.issues|32u;return r;}
    qcm_af43_PriorBase base = qcm_af43_prior_base(m,vf,cd5414,face_normal6114,v6155,interpolants,selfvis,ao,base_scene);
    if (base.computed!=1u || base.issues!=0u) {r.issues=base.issues|32u;return r;}
    if (!qcm_af43_finite3(emissive3538) || !qcm_af43_finite(m.coverage3545)) {r.issues=4u;return r;}
    // %6682..6684 precede the branch even when the non-skipped predecessor is selected.
    precise float3 emission6682 = m.coverage3545*emissive3538;
    if (!qcm_af43_finite3(emission6682)) {r.issues=4u;return r;}
    if ((r8_z_reload&1048576u)!=0u) {
        // Exact %6674 phi, not an authored zero replacement for the active bit20clear route.
        r.seed9439=qcm_af43_OriginalAccumulator_make(emission6682,((float3)(0.0)),1u,0u);
        r.spectral9445=qcm_af43_SpectralResult_make(((float3)(0.0)),0.0,1u,0u);
        r.computed=1u;return r;
    }
    qcm_af43_SpectralResult spectral = qcm_af43_prior_lut_energy(r8_z_reload,vf,m.f0_6391,m.aa6153,m.thin5422,
        brdf,film,lut_sampler,lut_assets,sampler_tags);
    if (spectral.computed!=1u || spectral.issues!=0u) {r.issues=spectral.issues|32u;return r;}
    qcm_af43_PriorRadiance radiance = qcm_af43_prior_radiance_closed(m,base,spectral,policy,t52);
    if (radiance.computed!=1u || radiance.issues!=0u) {r.issues=radiance.issues|32u;return r;}
    return qcm_af43_prior_seed_finish(m,cd5414,emissive3538,face_normal6114,vf,aa,
        base,radiance,spectral,entity,seed_scene);
}

// Actual seed producer is called once, then the immutable original first-light caller once.
// This return is %9881/%9884, not the post-local-light %10982 or a final RT payload.
qcm_af43_PriorFirst qcm_af43_prior_first_material(uint r8_z_reload, uint r8_y_reload, qcm_af43_ProcessedMaterial m, qcm_af43_PriorAAPair aa, float3 cd5414, float3 emissive3538, float3 face_normal6114, qcm_af43_ViewFrame vf, float3 negative_view, qcm_af43_PriorInterpolants interpolants, qcm_af43_PriorBaseScene base_scene, qcm_af43_PriorPolicy policy, qcm_af43_PriorEntity entity, qcm_af43_PriorSeedScene seed_scene, Texture2DArray<uint4> t47, Texture2DArray<uint4> t48, Texture2DArray<float4> t52, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 runtime_tags, uint3 t47_tags, uint3 t48_tags, uint3 lut_assets, uint3 sampler_tags, qcm_af43_FirstLightFields light, qcm_af43_ShadowFields shadow_fields, Texture2DArray<float4> shadow_map, uint3 material_tags, uint3 scene_tags) {
    qcm_af43_PriorSeed seed = qcm_af43_prior_environment_seed(r8_z_reload,m,aa,cd5414,emissive3538,
        face_normal6114,vf,interpolants,base_scene,policy,entity,seed_scene,
        t47,t48,t52,brdf,film,lut_sampler,runtime_tags,t47_tags,t48_tags,lut_assets,sampler_tags);
    qcm_af43_PriorFirst r = qcm_af43_PriorFirst_make(seed,qcm_af43_FirstAccumulated_make(((float3)(0.0)),((float3)(0.0)),0.0,0u,0u),0u,0u);
    if (seed.computed!=1u || seed.issues!=0u) {r.issues=seed.issues|32u;return r;}
    qcm_af43_FirstAccumulated first = qcm_af43_first_accumulate(seed.seed9439,m,vf,negative_view,light,r8_y_reload,
        seed.spectral9445,shadow_fields,shadow_map,brdf,film,lut_sampler,
        lut_assets,sampler_tags,material_tags,scene_tags);
    r.first=first;
    if (first.computed!=1u || first.issues!=0u) {r.issues=first.issues|32u;return r;}
    r.computed=1u;return r;
}


qcm_af43_PriorSelfvis qcm_af43_PriorSelfvis_make(float3 value239, uint computed, uint issues) { qcm_af43_PriorSelfvis result_struct = {value239, computed, issues}; return result_struct; }
// PS A530..553. Produced once before the prior AO samples; zero length retains the original zero phi.
qcm_af43_PriorSelfvis qcm_af43_prior_selfvis(qcm_af43_PriorInterpolants s) {
    qcm_af43_PriorSelfvis r = qcm_af43_PriorSelfvis_make(((float3)(0.0)),0u,0u);
    r.issues=qcm_af43_gate(s.source_tags,1u); if (r.issues!=0u) {return r;}
    if (!qcm_af43_finite3(s.selfvis78) || !qcm_af43_finite(s.front_sign204)) {r.issues=4u;return r;}
    if (s.front_sign204!=1.0 && s.front_sign204!= -1.0) {r.issues=8u;return r;}
    precise float3 signed_self = s.selfvis78*s.front_sign204;
    precise float v225 = signed_self.x*signed_self.x; precise float v226 = signed_self.y*signed_self.y;
    precise float v227 = v226+v225; precise float v228 = signed_self.z*signed_self.z; precise float v229 = v227+v228;
    if (!qcm_af43_finite(v229)) {r.issues=4u;return r;}
    precise float v230 = sqrt(v229);
    if (v230!=0.0) {
        precise float v233 = dot(signed_self,signed_self);
        if (!qcm_af43_finite(v233) || v233<=0.0) {r.issues=8u;return r;}
        precise float v234 = rsqrt(v233); precise float3 v235 = v234*signed_self;
        if (!qcm_af43_finite(v234) || !qcm_af43_finite3(v235)) {r.issues=4u;return r;}
        r.value239=v235;
    }
    r.computed=1u;return r;
}