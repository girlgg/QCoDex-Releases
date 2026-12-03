// Complete value records and forward-used function declarations.
struct qcm_Rare1aLLocalScene {uint count71x;uint skip_x13348;qcm_Rare1aEGate count_gate;qcm_Rare1aEGate record_gate;};
struct qcm_Rare1aLLocal {float3 specular15910;float3 diffuse15913;uint computed;uint issues;};
struct qcm_Rare1aLLateScene {
    // Primitive t11/space1 row195 +4 exposure scalar and scene CB rows, not completed lighting.
    float exposure15917;float3 scene24_yzw;float3 scene23_yzw;float scene60w;
    uint scene693x;uint scene55x;float2 camera8zw;float3 scene56xzw;float scene44z;
    float3 scene472xyz;uint2 scene660xy;float2 scene661xy;
    uint scene24x;float3 scene26xyz;float3 scene25xyz;float camera10x;
    uint final_x18326;float depth131;float clip_reciprocal_w132;
    qcm_Rare1aEGate exposure_gate;qcm_Rare1aEGate scene_gate;qcm_Rare1aEGate geometry_gate;qcm_Rare1aEGate final_record_gate;
};
struct qcm_Rare1aLPrelude {
    float3 base15961;float3 base15919;float alpha15933;
    float v15951;float v15952;float v15955;bool class_bypass15975;bool class_15977;bool volume_requested15981;
    uint computed;uint issues;
};
struct qcm_Rare1aLVolume {
    float3 attenuation17764;float3 addition17767;float prior17605;
    uint computed;uint issues;
};
struct qcm_Rare1aLLate {
    float3 rgb18348;float alpha18351;bool volume_requested15981;bool discard_required;
    uint computed;uint issues;
};
struct qcm_Rare1aLTerminalScene {
    float3 scene452xyz;float2 scene79zw;uint scene451x;uint scene451w;uint terminal_z18449;
    qcm_Rare1aEGate scene_gate;qcm_Rare1aEGate record_gate;
};
struct qcm_Rare1aLAssets {
    qcm_Rare1aEGate t46;qcm_Rare1aEGate t43;qcm_Rare1aEGate t42;qcm_Rare1aEGate t97;qcm_Rare1aEGate t96;
    uint t46_origin;uint t43_origin;uint t42_origin;uint t97_origin;uint t96_origin;uint t46_layers;
    qcm_Rare1aEGate s3;qcm_Rare1aEGate s5;
};
struct qcm_Rare1aLTerminal {
    float4 target0;float3 target1;bool discard_required;uint computed;uint issues;
};
qcm_Rare1aLLocalScene qcm_Rare1aLLocalScene_make(uint count71x, uint skip_x13348, qcm_Rare1aEGate count_gate, qcm_Rare1aEGate record_gate);
qcm_Rare1aLLateScene qcm_Rare1aLLateScene_make(float exposure15917, float3 scene24_yzw, float3 scene23_yzw, float scene60w, uint scene693x, uint scene55x, float2 camera8zw, float3 scene56xzw, float scene44z, float3 scene472xyz, uint2 scene660xy, float2 scene661xy, uint scene24x, float3 scene26xyz, float3 scene25xyz, float camera10x, uint final_x18326, float depth131, float clip_reciprocal_w132, qcm_Rare1aEGate exposure_gate, qcm_Rare1aEGate scene_gate, qcm_Rare1aEGate geometry_gate, qcm_Rare1aEGate final_record_gate);
qcm_Rare1aLTerminalScene qcm_Rare1aLTerminalScene_make(float3 scene452xyz, float2 scene79zw, uint scene451x, uint scene451w, uint terminal_z18449, qcm_Rare1aEGate scene_gate, qcm_Rare1aEGate record_gate);
qcm_Rare1aLAssets qcm_Rare1aLAssets_make(qcm_Rare1aEGate t46, qcm_Rare1aEGate t43, qcm_Rare1aEGate t42, qcm_Rare1aEGate t97, qcm_Rare1aEGate t96, uint t46_origin, uint t43_origin, uint t42_origin, uint t97_origin, uint t96_origin, uint t46_layers, qcm_Rare1aEGate s3, qcm_Rare1aEGate s5);
qcm_Rare1aLLocal qcm_rare1a_l_local_empty(qcm_Rare1aLLocalScene scene, qcm_Rare1aMain main_light);
qcm_Rare1aLPrelude qcm_rare1a_l_prelude(qcm_Rare1aLLateScene scene, qcm_Rare1aLLocal local, qcm_Rare1aFChain first, qcm_Rare1aPDryFinal dry, qcm_Rare1aPDryPlan dry_plan, qcm_Rare1aSH sh, qcm_Rare1aSHPlan sh_plan, qcm_Rare1aMDistribution middle, qcm_Rare1aMain main_light);
qcm_Rare1aLVolume qcm_rare1a_l_volume(qcm_Rare1aLLateScene scene, qcm_Rare1aLPrelude p, qcm_Rare1aLAssets assets, qcm_Rare1aFGeometry geometry, Texture2DArray<float4> t46, Texture3D<float4> t43, Texture3D<float4> t42, SamplerState s3, SamplerState s5);
qcm_Rare1aLLate qcm_rare1a_l_colour(qcm_Rare1aLLateScene scene, qcm_Rare1aLPrelude p, qcm_Rare1aLVolume volume, qcm_Rare1aFGeometry geometry, qcm_Rare1aSH sh, qcm_Rare1aFChain first);
qcm_Rare1aLTerminal qcm_rare1a_l_terminal(qcm_Rare1aLTerminalScene scene, qcm_Rare1aLLate late, qcm_Rare1aFGeometry geometry, float clip_reciprocal_w132, qcm_Rare1aEGate geometry_gate, qcm_Rare1aLAssets assets, Texture3D<float4> t97, Texture2D<float4> t96, SamplerState s5, SamplerState s3);
// UNREGISTERED Own1a finite late/terminal source reference, not whole Lit acceptance.
// requires: qcm_rare1a_main_light
// Original computed packets remain private; no finished RGB/visibility/alpha material UI inputs.

qcm_Rare1aLLocalScene qcm_Rare1aLLocalScene_make(uint count71x, uint skip_x13348, qcm_Rare1aEGate count_gate, qcm_Rare1aEGate record_gate) { qcm_Rare1aLLocalScene result_struct = {count71x, skip_x13348, count_gate, record_gate}; return result_struct; }


qcm_Rare1aLLateScene qcm_Rare1aLLateScene_make(float exposure15917, float3 scene24_yzw, float3 scene23_yzw, float scene60w, uint scene693x, uint scene55x, float2 camera8zw, float3 scene56xzw, float scene44z, float3 scene472xyz, uint2 scene660xy, float2 scene661xy, uint scene24x, float3 scene26xyz, float3 scene25xyz, float camera10x, uint final_x18326, float depth131, float clip_reciprocal_w132, qcm_Rare1aEGate exposure_gate, qcm_Rare1aEGate scene_gate, qcm_Rare1aEGate geometry_gate, qcm_Rare1aEGate final_record_gate) { qcm_Rare1aLLateScene result_struct = {exposure15917, scene24_yzw, scene23_yzw, scene60w, scene693x, scene55x, camera8zw, scene56xzw, scene44z, scene472xyz, scene660xy, scene661xy, scene24x, scene26xyz, scene25xyz, camera10x, final_x18326, depth131, clip_reciprocal_w132, exposure_gate, scene_gate, geometry_gate, final_record_gate}; return result_struct; }




qcm_Rare1aLTerminalScene qcm_Rare1aLTerminalScene_make(float3 scene452xyz, float2 scene79zw, uint scene451x, uint scene451w, uint terminal_z18449, qcm_Rare1aEGate scene_gate, qcm_Rare1aEGate record_gate) { qcm_Rare1aLTerminalScene result_struct = {scene452xyz, scene79zw, scene451x, scene451w, terminal_z18449, scene_gate, record_gate}; return result_struct; }

qcm_Rare1aLAssets qcm_Rare1aLAssets_make(qcm_Rare1aEGate t46, qcm_Rare1aEGate t43, qcm_Rare1aEGate t42, qcm_Rare1aEGate t97, qcm_Rare1aEGate t96, uint t46_origin, uint t43_origin, uint t42_origin, uint t97_origin, uint t96_origin, uint t46_layers, qcm_Rare1aEGate s3, qcm_Rare1aEGate s5) { qcm_Rare1aLAssets result_struct = {t46, t43, t42, t97, t96, t46_origin, t43_origin, t42_origin, t97_origin, t96_origin, t46_layers, s3, s5}; return result_struct; }

// This original empty-local branch is a reference domain, not the active light-list implementation.
qcm_Rare1aLLocal qcm_rare1a_l_local_empty(qcm_Rare1aLLocalScene scene, qcm_Rare1aMain main_light) {
    qcm_Rare1aLLocal r = (qcm_Rare1aLLocal)0;r.issues=main_light.issues|qcm_rare1a_e_gate(scene.count_gate,1u);
    if (main_light.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    uint v13344 = scene.count71x; // F15397: original producer or primitive
    bool v13345 = v13344 == 0u; // F15398
    if (!v13345) {
        r.issues|=qcm_rare1a_e_gate(scene.record_gate,1u);if (r.issues!=0u) {return r;}
    uint v13348 = scene.skip_x13348; // F15403: original producer or primitive
    uint v13349 = v13348 & 268435456u; // F15404
    bool v13350 = v13349 == 0u; // F15405
        if (v13350) {r.issues=16u;return r;} // Original active tile/packed-record loop, not forced empty.
    }
    precise float v15399 = main_light.specular13337.x; // F17626: original count0 or bit28-set arm
    precise float v15400 = main_light.specular13337.y; // F17627: original count0 or bit28-set arm
    precise float v15401 = main_light.specular13337.z; // F17628: original count0 or bit28-set arm
    precise float v15402 = main_light.diffuse13340.x; // F17629: original count0 or bit28-set arm
    precise float v15403 = main_light.diffuse13340.y; // F17630: original count0 or bit28-set arm
    precise float v15404 = main_light.diffuse13340.z; // F17631: original count0 or bit28-set arm
    precise float v15405 = 0.0; // F17632: original count0 or bit28-set arm
    uint v15406 = 0u; // F17633: original count0 or bit28-set arm
    uint v15407 = 0u; // F17634: original count0 or bit28-set arm
    uint v15408 = 0u; // F17635: original count0 or bit28-set arm
    bool v15409 = v15405 > 0.000000e+00; // F17636
    if (v15409) {r.issues=16u;return r;} // Unreachable in declared empty-local source domain, never fabricated active result.
    precise float v15910 = v15399; // F18255: original %15398 arm
    precise float v15911 = v15400; // F18256: original %15398 arm
    precise float v15912 = v15401; // F18257: original %15398 arm
    precise float v15913 = v15402; // F18258: original %15398 arm
    precise float v15914 = v15403; // F18259: original %15398 arm
    precise float v15915 = v15404; // F18260: original %15398 arm
    r.specular15910=float3(v15910, v15911, v15912);r.diffuse15913=float3(v15913, v15914, v15915);
    r.computed=1u;return r;
}
qcm_Rare1aLPrelude qcm_rare1a_l_prelude(qcm_Rare1aLLateScene scene, qcm_Rare1aLLocal local, qcm_Rare1aFChain first, qcm_Rare1aPDryFinal dry, qcm_Rare1aPDryPlan dry_plan, qcm_Rare1aSH sh, qcm_Rare1aSHPlan sh_plan, qcm_Rare1aMDistribution middle, qcm_Rare1aMain main_light) {
    qcm_Rare1aLPrelude r = (qcm_Rare1aLPrelude)0;r.issues=local.issues|first.issues|dry.issues|dry_plan.issues|sh.issues|sh_plan.issues|middle.issues|main_light.issues
        |qcm_rare1a_e_gate(scene.exposure_gate,1u)|qcm_rare1a_e_gate(scene.scene_gate,1u)|qcm_rare1a_e_gate(scene.geometry_gate,1u);
    if (local.computed!=1u||first.computed!=1u||dry.computed!=1u||dry_plan.computed!=1u||sh.computed!=1u||sh_plan.computed!=1u
        ||middle.computed!=1u||main_light.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    if ((dry_plan.frame_word4145&229376u)!=0u||dry_plan.instance200!=65535u||dry_plan.field4266!=0.0) {r.issues=16u;return r;}
    precise float v15910 = local.specular15910.x; // F18255: original producer or primitive
    if (!qcm_rare1a_e_finite(v15910)) {r.issues=4u;return r;}
    precise float v15911 = local.specular15910.y; // F18256: original producer or primitive
    if (!qcm_rare1a_e_finite(v15911)) {r.issues=4u;return r;}
    precise float v15912 = local.specular15910.z; // F18257: original producer or primitive
    if (!qcm_rare1a_e_finite(v15912)) {r.issues=4u;return r;}
    precise float v15913 = local.diffuse15913.x; // F18258: original producer or primitive
    if (!qcm_rare1a_e_finite(v15913)) {r.issues=4u;return r;}
    precise float v15914 = local.diffuse15913.y; // F18259: original producer or primitive
    if (!qcm_rare1a_e_finite(v15914)) {r.issues=4u;return r;}
    precise float v15915 = local.diffuse15913.z; // F18260: original producer or primitive
    if (!qcm_rare1a_e_finite(v15915)) {r.issues=4u;return r;}
    precise float v15917 = scene.exposure15917; // F18262: original producer or primitive
    if (!qcm_rare1a_e_finite(v15917)) {r.issues=4u;return r;}
    precise float v10234 = middle.transport.tx_energy_coverage.x; // F11830: original producer or primitive
    if (!qcm_rare1a_e_finite(v10234)) {r.issues=4u;return r;}
    precise float v10235 = middle.transport.tx_energy_coverage.y; // F11831: original producer or primitive
    if (!qcm_rare1a_e_finite(v10235)) {r.issues=4u;return r;}
    precise float v10236 = middle.transport.tx_energy_coverage.z; // F11832: original producer or primitive
    if (!qcm_rare1a_e_finite(v10236)) {r.issues=4u;return r;}
    precise float v10237 = middle.transport.alpha_factor; // F11833: original producer or primitive
    if (!qcm_rare1a_e_finite(v10237)) {r.issues=4u;return r;}
    precise float v4015 = first.post.coverage4015; // F4937: original producer or primitive
    if (!qcm_rare1a_e_finite(v4015)) {r.issues=4u;return r;}
    precise float v6754 = sh.nv.value; // F8020: original producer or primitive
    if (!qcm_rare1a_e_finite(v6754)) {r.issues=4u;return r;}
    precise float v6719 = sh_plan.v6719; // F7985: original producer or primitive
    if (!qcm_rare1a_e_finite(v6719)) {r.issues=4u;return r;}
    precise float v4022 = first.post.opacity4022; // F4944: original producer or primitive
    if (!qcm_rare1a_e_finite(v4022)) {r.issues=4u;return r;}
    precise float v4024 = first.post.mask4024; // F4946: original producer or primitive
    if (!qcm_rare1a_e_finite(v4024)) {r.issues=4u;return r;}
    precise float v2982 = first.first.extinction2982; // F3768: original producer or primitive
    if (!qcm_rare1a_e_finite(v2982)) {r.issues=4u;return r;}
    precise float v13336 = main_light.visibility13336; // F15389: original producer or primitive
    if (!qcm_rare1a_e_finite(v13336)) {r.issues=4u;return r;}
    uint v4184 = dry_plan.class4184; // F5132: original producer or primitive
    precise float v132 = scene.clip_reciprocal_w132; // F460: original producer or primitive
    if (!qcm_rare1a_e_finite(v132)) {r.issues=4u;return r;}
    precise float v5971 = dry.cd5971.x; // F7184: original producer or primitive
    if (!qcm_rare1a_e_finite(v5971)) {r.issues=4u;return r;}
    precise float v5972 = dry.cd5971.y; // F7185: original producer or primitive
    if (!qcm_rare1a_e_finite(v5972)) {r.issues=4u;return r;}
    precise float v5973 = dry.cd5971.z; // F7186: original producer or primitive
    if (!qcm_rare1a_e_finite(v5973)) {r.issues=4u;return r;}
    precise float v15918 = v15917 * v15915; // F18263
    if (!qcm_rare1a_e_finite(v15918)) {r.issues=4u;return r;}
    precise float v15919 = v15917 * v15910; // F18264
    if (!qcm_rare1a_e_finite(v15919)) {r.issues=4u;return r;}
    precise float v15920 = v15917 * v15911; // F18265
    if (!qcm_rare1a_e_finite(v15920)) {r.issues=4u;return r;}
    precise float v15921 = v15917 * v15912; // F18266
    if (!qcm_rare1a_e_finite(v15921)) {r.issues=4u;return r;}
    precise float v15922 = v10234 + -1.000000e+00; // F18267
    if (!qcm_rare1a_e_finite(v15922)) {r.issues=4u;return r;}
    precise float v15923 = v10235 + -1.000000e+00; // F18268
    if (!qcm_rare1a_e_finite(v15923)) {r.issues=4u;return r;}
    precise float v15924 = v10236 + -1.000000e+00; // F18269
    if (!qcm_rare1a_e_finite(v15924)) {r.issues=4u;return r;}
    precise float v15925 = v15922 * v4015; // F18270
    if (!qcm_rare1a_e_finite(v15925)) {r.issues=4u;return r;}
    precise float v15926 = v15923 * v4015; // F18271
    if (!qcm_rare1a_e_finite(v15926)) {r.issues=4u;return r;}
    precise float v15927 = v15924 * v4015; // F18272
    if (!qcm_rare1a_e_finite(v15927)) {r.issues=4u;return r;}
    precise float v15928 = v15925 + 1.000000e+00; // F18273
    if (!qcm_rare1a_e_finite(v15928)) {r.issues=4u;return r;}
    precise float v15929 = v15926 + 1.000000e+00; // F18274
    if (!qcm_rare1a_e_finite(v15929)) {r.issues=4u;return r;}
    precise float v15930 = v15927 + 1.000000e+00; // F18275
    if (!qcm_rare1a_e_finite(v15930)) {r.issues=4u;return r;}
    precise float v15931 = dot(float3(v15928, v15929, v15930),float3(0.3333333432674408, 0.3333333432674408, 0.3333333432674408)); // F18276
    if (!qcm_rare1a_e_finite(v15931)) {r.issues=4u;return r;}
    precise float v15932 = v15931 * v10237; // F18277
    if (!qcm_rare1a_e_finite(v15932)) {r.issues=4u;return r;}
    precise float v15933 = 1.000000e+00 - v15932; // F18278
    if (!qcm_rare1a_e_finite(v15933)) {r.issues=4u;return r;}
    precise float v15934 = 1.000000e+00 - v6754; // F18279
    if (!qcm_rare1a_e_finite(v15934)) {r.issues=4u;return r;}
    precise float v15936 = scene.scene24_yzw.x; // F18281: original producer or primitive
    if (!qcm_rare1a_e_finite(v15936)) {r.issues=4u;return r;}
    precise float v15937 = 1.000000e+00 - v6719; // F18282
    if (!qcm_rare1a_e_finite(v15937)) {r.issues=4u;return r;}
    precise float v15938 = scene.scene24_yzw.y; // F18283: original producer or primitive
    if (!qcm_rare1a_e_finite(v15938)) {r.issues=4u;return r;}
    precise float v15939 = v15938 * v15937; // F18284
    if (!qcm_rare1a_e_finite(v15939)) {r.issues=4u;return r;}
    precise float v15941 = scene.scene23_yzw.z; // F18286: original producer or primitive
    if (!qcm_rare1a_e_finite(v15941)) {r.issues=4u;return r;}
    precise float v15942 = 1.000000e+00 - v4024; // F18287
    if (!qcm_rare1a_e_finite(v15942)) {r.issues=4u;return r;}
    precise float v15943 = clamp(v15942,0.0,1.0); // F18288
    if (!qcm_rare1a_e_finite(v15943)) {r.issues=4u;return r;}
    precise float v15944 = v15918 + v4022; // F18289
    if (!qcm_rare1a_e_finite(v15944)) {r.issues=4u;return r;}
    precise float v15945 = scene.scene24_yzw.z; // F18290: original producer or primitive
    if (!qcm_rare1a_e_finite(v15945)) {r.issues=4u;return r;}
    precise float v15946 = v15945 * v2982; // F18291
    if (!qcm_rare1a_e_finite(v15946)) {r.issues=4u;return r;}
    precise float v15947 = 1.000000e+00 - v13336; // F18292
    if (!qcm_rare1a_e_finite(v15947)) {r.issues=4u;return r;}
    precise float v15948 = clamp(v15947,0.0,1.0); // F18293
    if (!qcm_rare1a_e_finite(v15948)) {r.issues=4u;return r;}
    precise float v15949 = v15946 * v15948; // F18294
    if (!qcm_rare1a_e_finite(v15949)) {r.issues=4u;return r;}
    precise float v15950 = v15944 + v15949; // F18295
    if (!qcm_rare1a_e_finite(v15950)) {r.issues=4u;return r;}
    precise float v15951 = v15950 * v4024; // F18296
    if (!qcm_rare1a_e_finite(v15951)) {r.issues=4u;return r;}
    precise float v15952 = v15943 * v15941; // F18297
    if (!qcm_rare1a_e_finite(v15952)) {r.issues=4u;return r;}
    precise float v15953 = v15934 * v15936; // F18298
    if (!qcm_rare1a_e_finite(v15953)) {r.issues=4u;return r;}
    precise float v15954 = -0.000000e+00 - v15939; // F18299
    if (!qcm_rare1a_e_finite(v15954)) {r.issues=4u;return r;}
    precise float v15955 = v15954 - v15953; // F18300
    if (!qcm_rare1a_e_finite(v15955)) {r.issues=4u;return r;}
    precise float v15957 = scene.scene60w; // F18302: original producer or primitive
    if (!qcm_rare1a_e_finite(v15957)) {r.issues=4u;return r;}
    uint v15958 = v4184 >> 2u; // F18303
    uint v15959 = v15958 & 7u; // F18304
    precise float v15960 = v15913 * v5971; // F18305
    if (!qcm_rare1a_e_finite(v15960)) {r.issues=4u;return r;}
    precise float v15961 = v15960 * v15917; // F18306
    if (!qcm_rare1a_e_finite(v15961)) {r.issues=4u;return r;}
    precise float v15962 = v15914 * v5972; // F18307
    if (!qcm_rare1a_e_finite(v15962)) {r.issues=4u;return r;}
    precise float v15963 = v15962 * v15917; // F18308
    if (!qcm_rare1a_e_finite(v15963)) {r.issues=4u;return r;}
    precise float v15964 = v15918 * v5973; // F18309
    if (!qcm_rare1a_e_finite(v15964)) {r.issues=4u;return r;}
    bool v15965 = v15959 == 3u; // F18310
    precise float v4187 = 0.0; // F5135: original classifier-clear %4136 arm of qualified dry_plan
    bool v15975 = true;
    if (!v15965) {
    bool v15967 = v15959 == 1u; // F18314
    bool v15968 = v132 > v4187; // F18315
    bool v15969 = v15967 && v15968; // F18316
        if (!v15969) {
    bool v15971 = v15959 == 2u; // F18320
    bool v15972 = v132 <= v4187; // F18321
    bool v15973 = v15971 && v15972; // F18322
            v15975=v15973;
        }
    }
    uint v15976 = v15958 & 6u; // F18327
    bool v15977 = v15976 == 2u; // F18328
    if (v15959>7u) {r.issues=8u;return r;} // source preceding &7 proves signed subtraction domain
    uint v15978 = v15959 - 1u; // F18329
    bool v15979 = v15978 < 2u; // F18330
    bool v15980 = v132 > v4187; // F18331
    bool v15981 = v15979 && v15980; // F18332
    r.base15961=float3(v15961, v15963, v15964);r.base15919=float3(v15919, v15920, v15921);
    r.alpha15933=v15933;r.v15951=v15951;r.v15952=v15952;r.v15955=v15955;
    r.class_bypass15975=v15975;r.class_15977=v15977;r.volume_requested15981=v15981;r.computed=1u;return r;
}
// Executes both original t46 gathers even when the declared fog/field domains are inactive.
qcm_Rare1aLVolume qcm_rare1a_l_volume(qcm_Rare1aLLateScene scene, qcm_Rare1aLPrelude p, qcm_Rare1aLAssets assets, qcm_Rare1aFGeometry geometry, Texture2DArray<float4> t46, Texture3D<float4> t43, Texture3D<float4> t42, SamplerState s3, SamplerState s5) {
    qcm_Rare1aLVolume r = (qcm_Rare1aLVolume)0;r.issues=p.issues|qcm_rare1a_e_gate(scene.scene_gate,1u)|qcm_rare1a_e_gate(scene.geometry_gate,1u);
    if (p.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    bool v15981 = p.volume_requested15981;
    if (v15981) {r.issues=16u;return r;} // Original front volume/refraction F15982..16165 still pending.
    if (!p.class_bypass15975) {
    uint v16176 = scene.scene693x; // F18537: original producer or primitive
    bool v16177 = v16176 == 0u; // F18538
        if (v16177) {r.issues=16u;return r;} // Original analytic atmospheric volume F16178..17241.
    uint v17251 = scene.scene55x; // F19864: original producer or primitive
    bool v17252 = v17251 == 0u; // F19865
        if (!v17252) {r.issues=16u;return r;} // Original screen field F17253..17597.
    }
    precise float v17599 = p.base15961.x; // F20280: original class-bypass / scene693-nonzero + scene55zero arm
    precise float v17600 = p.base15961.y; // F20281: original class-bypass / scene693-nonzero + scene55zero arm
    precise float v17601 = p.base15961.z; // F20282: original class-bypass / scene693-nonzero + scene55zero arm
    precise float v17602 = p.base15919.x; // F20283: original class-bypass / scene693-nonzero + scene55zero arm
    precise float v17603 = p.base15919.y; // F20284: original class-bypass / scene693-nonzero + scene55zero arm
    precise float v17604 = p.base15919.z; // F20285: original class-bypass / scene693-nonzero + scene55zero arm
    precise float v17605 = 1.0; // F20286: original class-bypass / scene693-nonzero + scene55zero arm
    precise float v17607 = scene.camera8zw.x; // F20288: original producer or primitive
    if (!qcm_rare1a_e_finite(v17607)) {r.issues=4u;return r;}
    precise float v17608 = scene.camera8zw.y; // F20289: original producer or primitive
    if (!qcm_rare1a_e_finite(v17608)) {r.issues=4u;return r;}
    r.issues|=geometry.issues;if (geometry.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    precise float v151 = geometry.screen151.x; // F479: original producer or primitive
    if (!qcm_rare1a_e_finite(v151)) {r.issues=4u;return r;}
    precise float v152 = geometry.screen151.y; // F480: original producer or primitive
    if (!qcm_rare1a_e_finite(v152)) {r.issues=4u;return r;}
    bool v15977 = p.class_15977;
    precise float v17609 = v17607 * v151; // F20290
    if (!qcm_rare1a_e_finite(v17609)) {r.issues=4u;return r;}
    precise float v17610 = v17608 * v152; // F20291
    if (!qcm_rare1a_e_finite(v17610)) {r.issues=4u;return r;}
    precise float v17611 = clamp(v17609,0.0,1.0); // F20292
    if (!qcm_rare1a_e_finite(v17611)) {r.issues=4u;return r;}
    precise float v17612 = clamp(v17610,0.0,1.0); // F20293
    if (!qcm_rare1a_e_finite(v17612)) {r.issues=4u;return r;}
    uint v17613 = select(v15977, 2u, 0u); // F20294
    uint v17614 = v17613 | 1u; // F20295
    precise float v17615 = float(v17614); // F20296
    if (!qcm_rare1a_e_finite(v17615)) {r.issues=4u;return r;}
    r.issues|=qcm_rare1a_e_gate(assets.t46,assets.t46_origin)|qcm_rare1a_e_gate(assets.s3,1u);if (r.issues!=0u) {return r;}
    if (v17614>=assets.t46_layers) {r.issues=8u;return r;}
    precise float4 sample17616 = t46.GatherRed(s3, float3(float2(v17611, v17612), float(int(v17614)))); // F20297
    precise float v17617 = sample17616.x; // F20298: original producer or primitive
    if (!qcm_rare1a_e_finite(v17617)) {r.issues=4u;return r;}
    precise float v17618 = sample17616.y; // F20299: original producer or primitive
    if (!qcm_rare1a_e_finite(v17618)) {r.issues=4u;return r;}
    precise float v17619 = sample17616.z; // F20300: original producer or primitive
    if (!qcm_rare1a_e_finite(v17619)) {r.issues=4u;return r;}
    precise float v17620 = sample17616.w; // F20301: original producer or primitive
    if (!qcm_rare1a_e_finite(v17620)) {r.issues=4u;return r;}
    if (v17613!=0u&&v17613!=2u) {r.issues=8u;return r;} // source select proves exact no-overflow addition
    uint v17621 = v17613 + 2u; // F20302
    precise float v17622 = float(v17621); // F20303
    if (!qcm_rare1a_e_finite(v17622)) {r.issues=4u;return r;}
    if (v17621>=assets.t46_layers) {r.issues=8u;return r;}
    precise float4 sample17623 = t46.GatherRed(s3, float3(float2(v17611, v17612), float(int(v17621)))); // F20304
    precise float v17624 = sample17623.x; // F20305: original producer or primitive
    if (!qcm_rare1a_e_finite(v17624)) {r.issues=4u;return r;}
    precise float v17625 = sample17623.y; // F20306: original producer or primitive
    if (!qcm_rare1a_e_finite(v17625)) {r.issues=4u;return r;}
    precise float v17626 = sample17623.z; // F20307: original producer or primitive
    if (!qcm_rare1a_e_finite(v17626)) {r.issues=4u;return r;}
    precise float v17627 = sample17623.w; // F20308: original producer or primitive
    if (!qcm_rare1a_e_finite(v17627)) {r.issues=4u;return r;}
    precise float v17628 = max(v17618,v17619); // F20309
    if (!qcm_rare1a_e_finite(v17628)) {r.issues=4u;return r;}
    precise float v17629 = max(v17617,v17628); // F20310
    if (!qcm_rare1a_e_finite(v17629)) {r.issues=4u;return r;}
    precise float v17630 = max(v17629,v17620); // F20311
    if (!qcm_rare1a_e_finite(v17630)) {r.issues=4u;return r;}
    precise float v17631 = min(v17625,v17626); // F20312
    if (!qcm_rare1a_e_finite(v17631)) {r.issues=4u;return r;}
    precise float v17632 = min(v17624,v17631); // F20313
    if (!qcm_rare1a_e_finite(v17632)) {r.issues=4u;return r;}
    precise float v17633 = min(v17632,v17627); // F20314
    if (!qcm_rare1a_e_finite(v17633)) {r.issues=4u;return r;}
    precise float v17634 = v17630 * 2.550000e+02; // F20315
    if (!qcm_rare1a_e_finite(v17634)) {r.issues=4u;return r;}
    if (v17634<0.0||v17634>=4294967296.0) {r.issues=8u;return r;}
    uint v17635 = uint(v17634); // F20316
    precise float v17636 = v17633 * 2.550000e+02; // F20317
    if (!qcm_rare1a_e_finite(v17636)) {r.issues=4u;return r;}
    if (v17636<0.0||v17636>=4294967296.0) {r.issues=8u;return r;}
    uint v17637 = uint(v17636); // F20318
    bool v17638 = v17635 > v17637; // F20319
    precise float v17764 = 1.0;precise float v17765 = 1.0;precise float v17766 = 1.0;
    precise float v17767 = 0.0;precise float v17768 = 0.0;precise float v17769 = 0.0;
    if (!v17638) {
    precise float v4187 = 0.0; // F5135: qualified dry classifier-clear arm
    precise float v132 = scene.clip_reciprocal_w132; // F460: original producer or primitive
    if (!qcm_rare1a_e_finite(v132)) {r.issues=4u;return r;}
    precise float v131 = scene.depth131; // F459: original producer or primitive
    if (!qcm_rare1a_e_finite(v131)) {r.issues=4u;return r;}
    bool v6749 = v131 > 9.843750e-01; // F8015
    precise float v17640 = select(v15981, v4187, v132); // F20323
    if (!qcm_rare1a_e_finite(v17640)) {r.issues=4u;return r;}
    precise float v17641 = v17640 + -4.000000e+00; // F20324
    if (!qcm_rare1a_e_finite(v17641)) {r.issues=4u;return r;}
    precise float v17642 = select(v6749, -4.000000e+00, v17641); // F20325
    if (!qcm_rare1a_e_finite(v17642)) {r.issues=4u;return r;}
    precise float v17643 = max(v17642,0.000000e+00); // F20326
    if (!qcm_rare1a_e_finite(v17643)) {r.issues=4u;return r;}
    precise float v17645 = scene.scene56xzw.x; // F20328: original producer or primitive
    if (!qcm_rare1a_e_finite(v17645)) {r.issues=4u;return r;}
    precise float v17646 = v17645 + v17643; // F20329
    if (!qcm_rare1a_e_finite(v17646)) {r.issues=4u;return r;}
    precise float v17647 = scene.scene56xzw.y; // F20330: original producer or primitive
    if (!qcm_rare1a_e_finite(v17647)) {r.issues=4u;return r;}
    precise float v17648 = v17646 * v17647; // F20331
    if (!qcm_rare1a_e_finite(v17648)) {r.issues=4u;return r;}
    if (v17648<=0.0) {r.issues=8u;return r;}
    precise float v17649 = log2(v17648); // F20332
    if (!qcm_rare1a_e_finite(v17649)) {r.issues=4u;return r;}
    precise float v17650 = scene.scene56xzw.z; // F20333: original producer or primitive
    if (!qcm_rare1a_e_finite(v17650)) {r.issues=4u;return r;}
    precise float v17651 = v17650 * v17649; // F20334
    if (!qcm_rare1a_e_finite(v17651)) {r.issues=4u;return r;}
    precise float v17653 = scene.scene44z; // F20336: original producer or primitive
    if (!qcm_rare1a_e_finite(v17653)) {r.issues=4u;return r;}
    precise float v17654 = v17651 * v17653; // F20337
    if (!qcm_rare1a_e_finite(v17654)) {r.issues=4u;return r;}
    precise float v17655 = clamp(v17654,0.0,1.0); // F20338
    if (!qcm_rare1a_e_finite(v17655)) {r.issues=4u;return r;}
    precise float v17656 = float(v17635); // F20339
    if (!qcm_rare1a_e_finite(v17656)) {r.issues=4u;return r;}
    precise float v17657 = float(v17637); // F20340
    if (!qcm_rare1a_e_finite(v17657)) {r.issues=4u;return r;}
    precise float v17658 = v17656 + 5.000000e-01; // F20341
    if (!qcm_rare1a_e_finite(v17658)) {r.issues=4u;return r;}
    precise float v17659 = v17657 + 5.000000e-01; // F20342
    if (!qcm_rare1a_e_finite(v17659)) {r.issues=4u;return r;}
    precise float v17660 = v17653 * v17658; // F20343
    if (!qcm_rare1a_e_finite(v17660)) {r.issues=4u;return r;}
    precise float v17661 = v17653 * v17659; // F20344
    if (!qcm_rare1a_e_finite(v17661)) {r.issues=4u;return r;}
    precise float v17662 = max(v17655,v17660); // F20345
    if (!qcm_rare1a_e_finite(v17662)) {r.issues=4u;return r;}
    precise float v17663 = min(v17662,v17661); // F20346
    if (!qcm_rare1a_e_finite(v17663)) {r.issues=4u;return r;}
    precise float v17665 = scene.scene472xyz.y; // F20348: original producer or primitive
    if (!qcm_rare1a_e_finite(v17665)) {r.issues=4u;return r;}
    precise float v17666 = scene.scene472xyz.z; // F20349: original producer or primitive
    if (!qcm_rare1a_e_finite(v17666)) {r.issues=4u;return r;}
    precise float v17667 = scene.scene472xyz.x; // F20350: original producer or primitive
    if (!qcm_rare1a_e_finite(v17667)) {r.issues=4u;return r;}
    precise float v17668 = select(v15977, v17667, 0.000000e+00); // F20351
    if (!qcm_rare1a_e_finite(v17668)) {r.issues=4u;return r;}
    precise float v17669 = v17665 * v17663; // F20352
    if (!qcm_rare1a_e_finite(v17669)) {r.issues=4u;return r;}
    precise float v17670 = v17668 + v17669; // F20353
    if (!qcm_rare1a_e_finite(v17670)) {r.issues=4u;return r;}
    precise float v17671 = v17668 + v17666; // F20354
    if (!qcm_rare1a_e_finite(v17671)) {r.issues=4u;return r;}
    precise float v17672 = v17665 - v17666; // F20355
    if (!qcm_rare1a_e_finite(v17672)) {r.issues=4u;return r;}
    precise float v17673 = v17672 + v17668; // F20356
    if (!qcm_rare1a_e_finite(v17673)) {r.issues=4u;return r;}
    precise float v17674 = max(v17670,v17671); // F20357
    if (!qcm_rare1a_e_finite(v17674)) {r.issues=4u;return r;}
    precise float v17675 = min(v17674,v17673); // F20358
    if (!qcm_rare1a_e_finite(v17675)) {r.issues=4u;return r;}
    r.issues|=qcm_rare1a_e_gate(assets.t43,assets.t43_origin)|qcm_rare1a_e_gate(assets.s5,1u);if (r.issues!=0u) {return r;}
    precise float4 sample17676 = t43.SampleLevel(s5, float3(v17611, v17612, v17675), 0.0); // F20359
    precise float v17677 = sample17676.x; // F20360: original producer or primitive
    if (!qcm_rare1a_e_finite(v17677)) {r.issues=4u;return r;}
    precise float v17678 = sample17676.y; // F20361: original producer or primitive
    if (!qcm_rare1a_e_finite(v17678)) {r.issues=4u;return r;}
    precise float v17679 = sample17676.z; // F20362: original producer or primitive
    if (!qcm_rare1a_e_finite(v17679)) {r.issues=4u;return r;}
    uint v17681 = scene.scene660xy.x; // F20364: original producer or primitive
    uint v17682 = scene.scene660xy.y; // F20365: original producer or primitive
    precise float v17683 = float(v17681); // F20366
    if (!qcm_rare1a_e_finite(v17683)) {r.issues=4u;return r;}
    precise float v17684 = float(v17682); // F20367
    if (!qcm_rare1a_e_finite(v17684)) {r.issues=4u;return r;}
    precise float v17686 = scene.scene661xy.x; // F20369: original producer or primitive
    if (!qcm_rare1a_e_finite(v17686)) {r.issues=4u;return r;}
    precise float v17687 = scene.scene661xy.y; // F20370: original producer or primitive
    if (!qcm_rare1a_e_finite(v17687)) {r.issues=4u;return r;}
    precise float v17688 = v17683 * v17611; // F20371
    if (!qcm_rare1a_e_finite(v17688)) {r.issues=4u;return r;}
    precise float v17689 = v17684 * v17612; // F20372
    if (!qcm_rare1a_e_finite(v17689)) {r.issues=4u;return r;}
    precise float v17690 = v17688 + -5.000000e-01; // F20373
    if (!qcm_rare1a_e_finite(v17690)) {r.issues=4u;return r;}
    precise float v17691 = v17689 + -5.000000e-01; // F20374
    if (!qcm_rare1a_e_finite(v17691)) {r.issues=4u;return r;}
    precise float v17692 = frac(v17690); // F20375
    if (!qcm_rare1a_e_finite(v17692)) {r.issues=4u;return r;}
    precise float v17693 = frac(v17691); // F20376
    if (!qcm_rare1a_e_finite(v17693)) {r.issues=4u;return r;}
    precise float v17694 = v17692 * 0.23999999463558197; // F20377
    if (!qcm_rare1a_e_finite(v17694)) {r.issues=4u;return r;}
    precise float v17695 = v17694 + 0.5600000023841858; // F20378
    if (!qcm_rare1a_e_finite(v17695)) {r.issues=4u;return r;}
    precise float v17696 = v17695 * v17692; // F20379
    if (!qcm_rare1a_e_finite(v17696)) {r.issues=4u;return r;}
    precise float v17697 = v17696 + 0.20000000298023224; // F20380
    if (!qcm_rare1a_e_finite(v17697)) {r.issues=4u;return r;}
    precise float v17698 = v17694 + -1.0399999618530273; // F20381
    if (!qcm_rare1a_e_finite(v17698)) {r.issues=4u;return r;}
    precise float v17699 = v17698 * v17692; // F20382
    if (!qcm_rare1a_e_finite(v17699)) {r.issues=4u;return r;}
    precise float v17700 = v17699 + 1.0199999809265137; // F20383
    if (!qcm_rare1a_e_finite(v17700)) {r.issues=4u;return r;}
    precise float v17701 = v17692 * 0.699999988079071; // F20384
    if (!qcm_rare1a_e_finite(v17701)) {r.issues=4u;return r;}
    precise float v17702 = v17701 + 0.15000000596046448; // F20385
    if (!qcm_rare1a_e_finite(v17702)) {r.issues=4u;return r;}
    precise float v17703 = v17693 * 0.23999999463558197; // F20386
    if (!qcm_rare1a_e_finite(v17703)) {r.issues=4u;return r;}
    precise float v17704 = v17703 + 0.5600000023841858; // F20387
    if (!qcm_rare1a_e_finite(v17704)) {r.issues=4u;return r;}
    precise float v17705 = v17704 * v17693; // F20388
    if (!qcm_rare1a_e_finite(v17705)) {r.issues=4u;return r;}
    precise float v17706 = v17705 + 0.20000000298023224; // F20389
    if (!qcm_rare1a_e_finite(v17706)) {r.issues=4u;return r;}
    precise float v17707 = v17703 + -1.0399999618530273; // F20390
    if (!qcm_rare1a_e_finite(v17707)) {r.issues=4u;return r;}
    precise float v17708 = v17707 * v17693; // F20391
    if (!qcm_rare1a_e_finite(v17708)) {r.issues=4u;return r;}
    precise float v17709 = v17708 + 1.0199999809265137; // F20392
    if (!qcm_rare1a_e_finite(v17709)) {r.issues=4u;return r;}
    precise float v17710 = v17693 * 0.699999988079071; // F20393
    if (!qcm_rare1a_e_finite(v17710)) {r.issues=4u;return r;}
    precise float v17711 = 0.8500000238418579 - v17710; // F20394
    if (!qcm_rare1a_e_finite(v17711)) {r.issues=4u;return r;}
    precise float v17712 = v17697 * v17686; // F20395
    if (!qcm_rare1a_e_finite(v17712)) {r.issues=4u;return r;}
    precise float v17713 = v17611 - v17712; // F20396
    if (!qcm_rare1a_e_finite(v17713)) {r.issues=4u;return r;}
    precise float v17714 = v17700 * v17686; // F20397
    if (!qcm_rare1a_e_finite(v17714)) {r.issues=4u;return r;}
    precise float v17715 = v17714 + v17611; // F20398
    if (!qcm_rare1a_e_finite(v17715)) {r.issues=4u;return r;}
    precise float v17716 = v17706 * v17687; // F20399
    if (!qcm_rare1a_e_finite(v17716)) {r.issues=4u;return r;}
    precise float v17717 = v17612 - v17716; // F20400
    if (!qcm_rare1a_e_finite(v17717)) {r.issues=4u;return r;}
    precise float v17718 = v17709 * v17687; // F20401
    if (!qcm_rare1a_e_finite(v17718)) {r.issues=4u;return r;}
    precise float v17719 = v17718 + v17612; // F20402
    if (!qcm_rare1a_e_finite(v17719)) {r.issues=4u;return r;}
    r.issues|=qcm_rare1a_e_gate(assets.t42,assets.t42_origin)|qcm_rare1a_e_gate(assets.s5,1u);if (r.issues!=0u) {return r;}
    precise float4 sample17720 = t42.SampleLevel(s5, float3(v17713, v17719, v17675), 0.0); // F20403
    precise float v17721 = sample17720.x; // F20404: original producer or primitive
    if (!qcm_rare1a_e_finite(v17721)) {r.issues=4u;return r;}
    precise float v17722 = sample17720.y; // F20405: original producer or primitive
    if (!qcm_rare1a_e_finite(v17722)) {r.issues=4u;return r;}
    precise float v17723 = sample17720.z; // F20406: original producer or primitive
    if (!qcm_rare1a_e_finite(v17723)) {r.issues=4u;return r;}
    r.issues|=qcm_rare1a_e_gate(assets.t42,assets.t42_origin)|qcm_rare1a_e_gate(assets.s5,1u);if (r.issues!=0u) {return r;}
    precise float4 sample17724 = t42.SampleLevel(s5, float3(v17715, v17719, v17675), 0.0); // F20407
    precise float v17725 = sample17724.x; // F20408: original producer or primitive
    if (!qcm_rare1a_e_finite(v17725)) {r.issues=4u;return r;}
    precise float v17726 = sample17724.y; // F20409: original producer or primitive
    if (!qcm_rare1a_e_finite(v17726)) {r.issues=4u;return r;}
    precise float v17727 = sample17724.z; // F20410: original producer or primitive
    if (!qcm_rare1a_e_finite(v17727)) {r.issues=4u;return r;}
    r.issues|=qcm_rare1a_e_gate(assets.t42,assets.t42_origin)|qcm_rare1a_e_gate(assets.s5,1u);if (r.issues!=0u) {return r;}
    precise float4 sample17728 = t42.SampleLevel(s5, float3(v17713, v17717, v17675), 0.0); // F20411
    precise float v17729 = sample17728.x; // F20412: original producer or primitive
    if (!qcm_rare1a_e_finite(v17729)) {r.issues=4u;return r;}
    precise float v17730 = sample17728.y; // F20413: original producer or primitive
    if (!qcm_rare1a_e_finite(v17730)) {r.issues=4u;return r;}
    precise float v17731 = sample17728.z; // F20414: original producer or primitive
    if (!qcm_rare1a_e_finite(v17731)) {r.issues=4u;return r;}
    r.issues|=qcm_rare1a_e_gate(assets.t42,assets.t42_origin)|qcm_rare1a_e_gate(assets.s5,1u);if (r.issues!=0u) {return r;}
    precise float4 sample17732 = t42.SampleLevel(s5, float3(v17715, v17717, v17675), 0.0); // F20415
    precise float v17733 = sample17732.x; // F20416: original producer or primitive
    if (!qcm_rare1a_e_finite(v17733)) {r.issues=4u;return r;}
    precise float v17734 = sample17732.y; // F20417: original producer or primitive
    if (!qcm_rare1a_e_finite(v17734)) {r.issues=4u;return r;}
    precise float v17735 = sample17732.z; // F20418: original producer or primitive
    if (!qcm_rare1a_e_finite(v17735)) {r.issues=4u;return r;}
    precise float v17736 = v17733 - v17725; // F20419
    if (!qcm_rare1a_e_finite(v17736)) {r.issues=4u;return r;}
    precise float v17737 = v17734 - v17726; // F20420
    if (!qcm_rare1a_e_finite(v17737)) {r.issues=4u;return r;}
    precise float v17738 = v17735 - v17727; // F20421
    if (!qcm_rare1a_e_finite(v17738)) {r.issues=4u;return r;}
    precise float v17739 = v17736 * v17711; // F20422
    if (!qcm_rare1a_e_finite(v17739)) {r.issues=4u;return r;}
    precise float v17740 = v17737 * v17711; // F20423
    if (!qcm_rare1a_e_finite(v17740)) {r.issues=4u;return r;}
    precise float v17741 = v17738 * v17711; // F20424
    if (!qcm_rare1a_e_finite(v17741)) {r.issues=4u;return r;}
    precise float v17742 = v17729 - v17721; // F20425
    if (!qcm_rare1a_e_finite(v17742)) {r.issues=4u;return r;}
    precise float v17743 = v17730 - v17722; // F20426
    if (!qcm_rare1a_e_finite(v17743)) {r.issues=4u;return r;}
    precise float v17744 = v17731 - v17723; // F20427
    if (!qcm_rare1a_e_finite(v17744)) {r.issues=4u;return r;}
    precise float v17745 = v17742 * v17711; // F20428
    if (!qcm_rare1a_e_finite(v17745)) {r.issues=4u;return r;}
    precise float v17746 = v17743 * v17711; // F20429
    if (!qcm_rare1a_e_finite(v17746)) {r.issues=4u;return r;}
    precise float v17747 = v17744 * v17711; // F20430
    if (!qcm_rare1a_e_finite(v17747)) {r.issues=4u;return r;}
    precise float v17748 = v17745 + v17721; // F20431
    if (!qcm_rare1a_e_finite(v17748)) {r.issues=4u;return r;}
    precise float v17749 = v17746 + v17722; // F20432
    if (!qcm_rare1a_e_finite(v17749)) {r.issues=4u;return r;}
    precise float v17750 = v17747 + v17723; // F20433
    if (!qcm_rare1a_e_finite(v17750)) {r.issues=4u;return r;}
    precise float v17751 = v17725 - v17748; // F20434
    if (!qcm_rare1a_e_finite(v17751)) {r.issues=4u;return r;}
    precise float v17752 = v17751 + v17739; // F20435
    if (!qcm_rare1a_e_finite(v17752)) {r.issues=4u;return r;}
    precise float v17753 = v17726 - v17749; // F20436
    if (!qcm_rare1a_e_finite(v17753)) {r.issues=4u;return r;}
    precise float v17754 = v17753 + v17740; // F20437
    if (!qcm_rare1a_e_finite(v17754)) {r.issues=4u;return r;}
    precise float v17755 = v17727 - v17750; // F20438
    if (!qcm_rare1a_e_finite(v17755)) {r.issues=4u;return r;}
    precise float v17756 = v17755 + v17741; // F20439
    if (!qcm_rare1a_e_finite(v17756)) {r.issues=4u;return r;}
    precise float v17757 = v17752 * v17702; // F20440
    if (!qcm_rare1a_e_finite(v17757)) {r.issues=4u;return r;}
    precise float v17758 = v17754 * v17702; // F20441
    if (!qcm_rare1a_e_finite(v17758)) {r.issues=4u;return r;}
    precise float v17759 = v17756 * v17702; // F20442
    if (!qcm_rare1a_e_finite(v17759)) {r.issues=4u;return r;}
    precise float v17760 = v17757 + v17748; // F20443
    if (!qcm_rare1a_e_finite(v17760)) {r.issues=4u;return r;}
    precise float v17761 = v17758 + v17749; // F20444
    if (!qcm_rare1a_e_finite(v17761)) {r.issues=4u;return r;}
    precise float v17762 = v17759 + v17750; // F20445
    if (!qcm_rare1a_e_finite(v17762)) {r.issues=4u;return r;}
        v17764=v17677;v17765=v17678;v17766=v17679;
        v17767=v17760;v17768=v17761;v17769=v17762;
    }
    r.attenuation17764=float3(v17764, v17765, v17766);r.addition17767=float3(v17767, v17768, v17769);
    r.prior17605=v17605;r.computed=1u;return r;
}
qcm_Rare1aLLate qcm_rare1a_l_colour(qcm_Rare1aLLateScene scene, qcm_Rare1aLPrelude p, qcm_Rare1aLVolume volume, qcm_Rare1aFGeometry geometry, qcm_Rare1aSH sh, qcm_Rare1aFChain first) {
    qcm_Rare1aLLate r = (qcm_Rare1aLLate)0;r.issues=p.issues|volume.issues|geometry.issues|sh.issues|first.issues
        |qcm_rare1a_e_gate(scene.scene_gate,1u);
    if (p.computed!=1u||volume.computed!=1u||geometry.computed!=1u||sh.computed!=1u||first.computed!=1u) {r.issues|=1u;}
    if (r.issues!=0u) {return r;}
    precise float v17764 = volume.attenuation17764.x; // F20449: original producer or primitive
    if (!qcm_rare1a_e_finite(v17764)) {r.issues=4u;return r;}
    precise float v17765 = volume.attenuation17764.y; // F20450: original producer or primitive
    if (!qcm_rare1a_e_finite(v17765)) {r.issues=4u;return r;}
    precise float v17766 = volume.attenuation17764.z; // F20451: original producer or primitive
    if (!qcm_rare1a_e_finite(v17766)) {r.issues=4u;return r;}
    precise float v17767 = volume.addition17767.x; // F20452: original producer or primitive
    if (!qcm_rare1a_e_finite(v17767)) {r.issues=4u;return r;}
    precise float v17768 = volume.addition17767.y; // F20453: original producer or primitive
    if (!qcm_rare1a_e_finite(v17768)) {r.issues=4u;return r;}
    precise float v17769 = volume.addition17767.z; // F20454: original producer or primitive
    if (!qcm_rare1a_e_finite(v17769)) {r.issues=4u;return r;}
    precise float v17605 = volume.prior17605; // F20286: original producer or primitive
    if (!qcm_rare1a_e_finite(v17605)) {r.issues=4u;return r;}
    precise float v15933 = p.alpha15933; // F18278: original producer or primitive
    if (!qcm_rare1a_e_finite(v15933)) {r.issues=4u;return r;}
    bool v6751 = sh.class_selected6751; // F8017: original producer or primitive
    precise float v323 = geometry.position323.x; // F667: original producer or primitive
    if (!qcm_rare1a_e_finite(v323)) {r.issues=4u;return r;}
    precise float v324 = geometry.position323.y; // F668: original producer or primitive
    if (!qcm_rare1a_e_finite(v324)) {r.issues=4u;return r;}
    precise float v325 = geometry.position323.z; // F669: original producer or primitive
    if (!qcm_rare1a_e_finite(v325)) {r.issues=4u;return r;}
    precise float v17770 = v17767 * v15933; // F20455
    if (!qcm_rare1a_e_finite(v17770)) {r.issues=4u;return r;}
    precise float v17771 = v17768 * v15933; // F20456
    if (!qcm_rare1a_e_finite(v17771)) {r.issues=4u;return r;}
    precise float v17772 = v17769 * v15933; // F20457
    if (!qcm_rare1a_e_finite(v17772)) {r.issues=4u;return r;}
    precise float v17773 = v17764 * v17605; // F20458
    if (!qcm_rare1a_e_finite(v17773)) {r.issues=4u;return r;}
    precise float v17774 = dot(float3(v17764, v17765, v17766),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)); // F20459
    if (!qcm_rare1a_e_finite(v17774)) {r.issues=4u;return r;}
    precise float v17775 = dot(float3(v17770, v17771, v17772),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)); // F20460
    if (!qcm_rare1a_e_finite(v17775)) {r.issues=4u;return r;}
    precise float v17776 = select(v6751, v17774, v17764); // F20461
    if (!qcm_rare1a_e_finite(v17776)) {r.issues=4u;return r;}
    precise float v17777 = select(v6751, v17774, v17765); // F20462
    if (!qcm_rare1a_e_finite(v17777)) {r.issues=4u;return r;}
    precise float v17778 = select(v6751, 1.000000e+00, v17766); // F20463
    if (!qcm_rare1a_e_finite(v17778)) {r.issues=4u;return r;}
    precise float v17779 = select(v6751, v17775, v17770); // F20464
    if (!qcm_rare1a_e_finite(v17779)) {r.issues=4u;return r;}
    precise float v17780 = select(v6751, 0.000000e+00, v17771); // F20465
    if (!qcm_rare1a_e_finite(v17780)) {r.issues=4u;return r;}
    precise float v17781 = select(v6751, 0.000000e+00, v17772); // F20466
    if (!qcm_rare1a_e_finite(v17781)) {r.issues=4u;return r;}
    precise float v17782 = v17777 + v17778; // F20467
    if (!qcm_rare1a_e_finite(v17782)) {r.issues=4u;return r;}
    precise float v17783 = v17782 + v17776; // F20468
    if (!qcm_rare1a_e_finite(v17783)) {r.issues=4u;return r;}
    precise float v17784 = v17783 * 0.3333333432674408; // F20469
    if (!qcm_rare1a_e_finite(v17784)) {r.issues=4u;return r;}
    uint v17786 = scene.scene24x; // F20471: original producer or primitive
    uint v17787 = v17786 & 3u; // F20472
    bool v17788 = v17787 == 0u; // F20473
    precise float v17815 = v17773;
    if (!v17788) {
    precise float v17791 = scene.scene26xyz.z; // F20478: original producer or primitive
    if (!qcm_rare1a_e_finite(v17791)) {r.issues=4u;return r;}
    bool v17792 = v17791 > 0.000000e+00; // F20479
        if (v17792) {
    precise float v17794 = scene.scene26xyz.x; // F20483: original producer or primitive
    if (!qcm_rare1a_e_finite(v17794)) {r.issues=4u;return r;}
    precise float v17795 = scene.scene26xyz.y; // F20484: original producer or primitive
    if (!qcm_rare1a_e_finite(v17795)) {r.issues=4u;return r;}
    bool v17796 = v325 < v17794; // F20485
    if (v325==0.0) {r.issues=8u;return r;}
    precise float v17797 = v17794 / v325; // F20486
    if (!qcm_rare1a_e_finite(v17797)) {r.issues=4u;return r;}
    precise float v17798 = select(v17796, 1.000000e+00, v17797); // F20487
    if (!qcm_rare1a_e_finite(v17798)) {r.issues=4u;return r;}
    precise float v17799 = v17798 * v323; // F20488
    if (!qcm_rare1a_e_finite(v17799)) {r.issues=4u;return r;}
    precise float v17800 = v17798 * v324; // F20489
    if (!qcm_rare1a_e_finite(v17800)) {r.issues=4u;return r;}
    precise float v17801 = v17798 * v325; // F20490
    if (!qcm_rare1a_e_finite(v17801)) {r.issues=4u;return r;}
    precise float v17802 = v17799 * v17799; // F20491
    if (!qcm_rare1a_e_finite(v17802)) {r.issues=4u;return r;}
    precise float v17803 = v17800 * v17800; // F20492
    if (!qcm_rare1a_e_finite(v17803)) {r.issues=4u;return r;}
    precise float v17804 = v17802 + v17803; // F20493
    if (!qcm_rare1a_e_finite(v17804)) {r.issues=4u;return r;}
    precise float v17805 = v17801 * v17801; // F20494
    if (!qcm_rare1a_e_finite(v17805)) {r.issues=4u;return r;}
    precise float v17806 = v17804 + v17805; // F20495
    if (!qcm_rare1a_e_finite(v17806)) {r.issues=4u;return r;}
    if (v17806<0.0) {r.issues=8u;return r;}
    precise float v17807 = sqrt(v17806); // F20496
    if (!qcm_rare1a_e_finite(v17807)) {r.issues=4u;return r;}
    precise float v17808 = v17795 * -1.4426950216293335; // F20497
    if (!qcm_rare1a_e_finite(v17808)) {r.issues=4u;return r;}
    precise float v17809 = v17808 * v17807; // F20498
    if (!qcm_rare1a_e_finite(v17809)) {r.issues=4u;return r;}
    precise float v17810 = exp2(v17809); // F20499
    if (!qcm_rare1a_e_finite(v17810)) {r.issues=4u;return r;}
    precise float v17811 = v17810 - v17773; // F20500
    if (!qcm_rare1a_e_finite(v17811)) {r.issues=4u;return r;}
    precise float v17812 = v17811 * v17791; // F20501
    if (!qcm_rare1a_e_finite(v17812)) {r.issues=4u;return r;}
    precise float v17813 = v17812 + v17773; // F20502
    if (!qcm_rare1a_e_finite(v17813)) {r.issues=4u;return r;}
            v17815=v17813;
        }
    }
    precise float v17823 = v17815;
    if (v6751) {
    precise float v17818 = scene.scene25xyz.z; // F20511: original producer or primitive
    if (!qcm_rare1a_e_finite(v17818)) {r.issues=4u;return r;}
    precise float v17819 = v17815 + -1.000000e+00; // F20512
    if (!qcm_rare1a_e_finite(v17819)) {r.issues=4u;return r;}
    precise float v17820 = v17818 * v17819; // F20513
    if (!qcm_rare1a_e_finite(v17820)) {r.issues=4u;return r;}
    precise float v17821 = v17820 + 1.000000e+00; // F20514
    if (!qcm_rare1a_e_finite(v17821)) {r.issues=4u;return r;}
        v17823=v17821;
    }
    precise float v17599 = p.base15961.x; // F20280: original producer or primitive
    if (!qcm_rare1a_e_finite(v17599)) {r.issues=4u;return r;}
    precise float v17600 = p.base15961.y; // F20281: original producer or primitive
    if (!qcm_rare1a_e_finite(v17600)) {r.issues=4u;return r;}
    precise float v17601 = p.base15961.z; // F20282: original producer or primitive
    if (!qcm_rare1a_e_finite(v17601)) {r.issues=4u;return r;}
    precise float v17602 = p.base15919.x; // F20283: original producer or primitive
    if (!qcm_rare1a_e_finite(v17602)) {r.issues=4u;return r;}
    precise float v17603 = p.base15919.y; // F20284: original producer or primitive
    if (!qcm_rare1a_e_finite(v17603)) {r.issues=4u;return r;}
    precise float v17604 = p.base15919.z; // F20285: original producer or primitive
    if (!qcm_rare1a_e_finite(v17604)) {r.issues=4u;return r;}
    precise float v17824 = v17602 + v17599; // F20519
    if (!qcm_rare1a_e_finite(v17824)) {r.issues=4u;return r;}
    precise float v17825 = v17776 * v17824; // F20520
    if (!qcm_rare1a_e_finite(v17825)) {r.issues=4u;return r;}
    precise float v17826 = v17825 + v17779; // F20521
    if (!qcm_rare1a_e_finite(v17826)) {r.issues=4u;return r;}
    precise float v17827 = v17603 + v17600; // F20522
    if (!qcm_rare1a_e_finite(v17827)) {r.issues=4u;return r;}
    precise float v17828 = v17777 * v17827; // F20523
    if (!qcm_rare1a_e_finite(v17828)) {r.issues=4u;return r;}
    precise float v17829 = v17828 + v17780; // F20524
    if (!qcm_rare1a_e_finite(v17829)) {r.issues=4u;return r;}
    precise float v17830 = v17604 + v17601; // F20525
    if (!qcm_rare1a_e_finite(v17830)) {r.issues=4u;return r;}
    precise float v17831 = v17778 * v17830; // F20526
    if (!qcm_rare1a_e_finite(v17831)) {r.issues=4u;return r;}
    precise float v17832 = v17781 + v17831; // F20527
    if (!qcm_rare1a_e_finite(v17832)) {r.issues=4u;return r;}
    precise float v17834 = scene.camera10x; // F20529: original producer or primitive
    if (!qcm_rare1a_e_finite(v17834)) {r.issues=4u;return r;}
    bool v17835 = v17834 == 1.000000e+00; // F20530
    if (v17835) {r.issues=16u;return r;} // Original late field/filter branch F17836..18306 remains pending.
    precise float v18308 = v17826; // F21032: original %17822 arm
    precise float v18309 = v17829; // F21033: original %17822 arm
    precise float v18310 = v17832; // F21034: original %17822 arm
    precise float v18348 = v18308;precise float v18349 = v18309;precise float v18350 = v18310;precise float v18351 = v15933;
    if (v6751) {
    precise float v18312 = v18309 + v18308; // F21038
    if (!qcm_rare1a_e_finite(v18312)) {r.issues=4u;return r;}
    precise float v18314 = scene.scene25xyz.x; // F21040: original producer or primitive
    if (!qcm_rare1a_e_finite(v18314)) {r.issues=4u;return r;}
    precise float v18315 = scene.scene23_yzw.x; // F21041: original producer or primitive
    if (!qcm_rare1a_e_finite(v18315)) {r.issues=4u;return r;}
    precise float v15955 = p.v15955; // F18300: original producer or primitive
    if (!qcm_rare1a_e_finite(v15955)) {r.issues=4u;return r;}
    precise float v15952 = p.v15952; // F18297: original producer or primitive
    if (!qcm_rare1a_e_finite(v15952)) {r.issues=4u;return r;}
    precise float v15951 = p.v15951; // F18296: original producer or primitive
    if (!qcm_rare1a_e_finite(v15951)) {r.issues=4u;return r;}
    precise float v18316 = v15955 - v18315; // F21042
    if (!qcm_rare1a_e_finite(v18316)) {r.issues=4u;return r;}
    precise float v18317 = v18316 + v15952; // F21043
    if (!qcm_rare1a_e_finite(v18317)) {r.issues=4u;return r;}
    precise float v18318 = v18317 + v15951; // F21044
    if (!qcm_rare1a_e_finite(v18318)) {r.issues=4u;return r;}
    precise float v18319 = scene.scene23_yzw.y; // F21045: original producer or primitive
    if (!qcm_rare1a_e_finite(v18319)) {r.issues=4u;return r;}
    precise float v18320 = v18318 * v18319; // F21046
    if (!qcm_rare1a_e_finite(v18320)) {r.issues=4u;return r;}
    precise float v18321 = max(v18320,0.000000e+00); // F21047
    if (!qcm_rare1a_e_finite(v18321)) {r.issues=4u;return r;}
    precise float v18322 = v18321 - v18314; // F21048
    if (!qcm_rare1a_e_finite(v18322)) {r.issues=4u;return r;}
    precise float v18323 = v18322 * v17823; // F21049
    if (!qcm_rare1a_e_finite(v18323)) {r.issues=4u;return r;}
    precise float v18324 = v18323 + v18314; // F21050
    if (!qcm_rare1a_e_finite(v18324)) {r.issues=4u;return r;}
        r.issues|=qcm_rare1a_e_gate(scene.final_record_gate,1u);if (r.issues!=0u) {return r;}
    uint v18326 = scene.final_x18326; // F21052: original producer or primitive
    uint v18327 = v18326 >> 7u; // F21053
    uint v18328 = v18327 & 7u; // F21054
    precise float v4023 = first.post.other4023; // F4945: original producer or primitive
    if (!qcm_rare1a_e_finite(v4023)) {r.issues=4u;return r;}
        precise float v18332 = v4023;
        switch (v18328) {case 1u:{v18332=1.0; break; }case 2u:{v18332=0.0; break; }default:{ break; }}
    precise float v18333 = scene.scene25xyz.y; // F21068: original producer or primitive
    if (!qcm_rare1a_e_finite(v18333)) {r.issues=4u;return r;}
    precise float v18334 = v18324 - v18333; // F21069
    if (!qcm_rare1a_e_finite(v18334)) {r.issues=4u;return r;}
    precise float v18335 = v18334 * 1.000000e+01; // F21070
    if (!qcm_rare1a_e_finite(v18335)) {r.issues=4u;return r;}
    precise float v18336 = clamp(v18335,0.0,1.0); // F21071
    if (!qcm_rare1a_e_finite(v18336)) {r.issues=4u;return r;}
    precise float v18337 = v18332 - v15933; // F21072
    if (!qcm_rare1a_e_finite(v18337)) {r.issues=4u;return r;}
    precise float v18338 = v18336 * v18337; // F21073
    if (!qcm_rare1a_e_finite(v18338)) {r.issues=4u;return r;}
    precise float v18339 = v18338 + v15933; // F21074
    if (!qcm_rare1a_e_finite(v18339)) {r.issues=4u;return r;}
    precise float v18340 = v18339 * v18324; // F21075
    if (!qcm_rare1a_e_finite(v18340)) {r.issues=4u;return r;}
        v18348=v18312;v18349=v18340;v18350=0.0;v18351=v18339;
    } else {
    precise float v18342 = max(v18309,v18310); // F21079
    if (!qcm_rare1a_e_finite(v18342)) {r.issues=4u;return r;}
    precise float v18343 = max(v18308,v18342); // F21080
    if (!qcm_rare1a_e_finite(v18343)) {r.issues=4u;return r;}
    precise float v18344 = max(v18343,v15933); // F21081
    if (!qcm_rare1a_e_finite(v18344)) {r.issues=4u;return r;}
    bool v18345 = v18344 > 6.103515625e-05; // F21082
        r.discard_required=!v18345; // Original F21086 Discard, not a change to opacity/coverage.
    }
    r.rgb18348=float3(v18348, v18349, v18350);r.alpha18351=v18351;r.volume_requested15981=p.volume_requested15981;
    r.computed=1u;return r;
}
// Original mandatory terminal samples and dual-RT math. Target1 is three scalars, not diffuse RGB.
qcm_Rare1aLTerminal qcm_rare1a_l_terminal(qcm_Rare1aLTerminalScene scene, qcm_Rare1aLLate late, qcm_Rare1aFGeometry geometry, float clip_reciprocal_w132, qcm_Rare1aEGate geometry_gate, qcm_Rare1aLAssets assets, Texture3D<float4> t97, Texture2D<float4> t96, SamplerState s5, SamplerState s3) {
    qcm_Rare1aLTerminal r = (qcm_Rare1aLTerminal)0;r.discard_required=late.discard_required;
    r.issues=late.issues|geometry.issues|qcm_rare1a_e_gate(scene.scene_gate,1u)|qcm_rare1a_e_gate(geometry_gate,1u);
    if (late.computed!=1u||geometry.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    precise float v18348 = late.rgb18348.x; // F21090: original producer or primitive
    if (!qcm_rare1a_e_finite(v18348)) {r.issues=4u;return r;}
    precise float v18349 = late.rgb18348.y; // F21091: original producer or primitive
    if (!qcm_rare1a_e_finite(v18349)) {r.issues=4u;return r;}
    precise float v18350 = late.rgb18348.z; // F21092: original producer or primitive
    if (!qcm_rare1a_e_finite(v18350)) {r.issues=4u;return r;}
    precise float v18351 = late.alpha18351; // F21093: original producer or primitive
    if (!qcm_rare1a_e_finite(v18351)) {r.issues=4u;return r;}
    precise float v132 = clip_reciprocal_w132; // F460: original producer or primitive
    if (!qcm_rare1a_e_finite(v132)) {r.issues=4u;return r;}
    precise float v151 = geometry.screen151.x; // F479: original producer or primitive
    if (!qcm_rare1a_e_finite(v151)) {r.issues=4u;return r;}
    precise float v152 = geometry.screen151.y; // F480: original producer or primitive
    if (!qcm_rare1a_e_finite(v152)) {r.issues=4u;return r;}
    precise float v18353 = scene.scene452xyz.x; // F21095: original producer or primitive
    if (!qcm_rare1a_e_finite(v18353)) {r.issues=4u;return r;}
    precise float v18355 = scene.scene452xyz.y; // F21097: original producer or primitive
    if (!qcm_rare1a_e_finite(v18355)) {r.issues=4u;return r;}
    precise float v18358 = scene.scene452xyz.z; // F21100: original producer or primitive
    if (!qcm_rare1a_e_finite(v18358)) {r.issues=4u;return r;}
    precise float v18368 = scene.scene79zw.x; // F21110: original producer or primitive
    if (!qcm_rare1a_e_finite(v18368)) {r.issues=4u;return r;}
    precise float v18369 = scene.scene79zw.y; // F21111: original producer or primitive
    if (!qcm_rare1a_e_finite(v18369)) {r.issues=4u;return r;}
    uint v18373 = scene.scene451w; // F21115: original producer or primitive
    uint v18411 = scene.scene451x; // F21153: original producer or primitive
    precise float v18354 = v18353 * v132; // F21096
    if (!qcm_rare1a_e_finite(v18354)) {r.issues=4u;return r;}
    precise float v18356 = v18354 + v18355; // F21098
    if (!qcm_rare1a_e_finite(v18356)) {r.issues=4u;return r;}
    if (v18356<=0.0) {r.issues=8u;return r;}
    precise float v18357 = log2(v18356); // F21099
    if (!qcm_rare1a_e_finite(v18357)) {r.issues=4u;return r;}
    precise float v18359 = v18358 * v18357; // F21101
    if (!qcm_rare1a_e_finite(v18359)) {r.issues=4u;return r;}
    precise float v18360 = clamp(v18359,0.0,1.0); // F21102
    if (!qcm_rare1a_e_finite(v18360)) {r.issues=4u;return r;}
    if (v151<0.0||v151>=4294967296.0) {r.issues=8u;return r;}
    uint v18361 = uint(v151); // F21103
    if (v152<0.0||v152>=4294967296.0) {r.issues=8u;return r;}
    uint v18362 = uint(v152); // F21104
    precise float v18363 = float(v18361); // F21105
    if (!qcm_rare1a_e_finite(v18363)) {r.issues=4u;return r;}
    precise float v18364 = float(v18362); // F21106
    if (!qcm_rare1a_e_finite(v18364)) {r.issues=4u;return r;}
    precise float v18365 = v18363 + 5.000000e-01; // F21107
    if (!qcm_rare1a_e_finite(v18365)) {r.issues=4u;return r;}
    precise float v18366 = v18364 + 5.000000e-01; // F21108
    if (!qcm_rare1a_e_finite(v18366)) {r.issues=4u;return r;}
    precise float v18370 = v18368 * v18365; // F21112
    if (!qcm_rare1a_e_finite(v18370)) {r.issues=4u;return r;}
    precise float v18371 = v18369 * v18366; // F21113
    if (!qcm_rare1a_e_finite(v18371)) {r.issues=4u;return r;}
    precise float v18374 = float(v18373); // F21116
    if (!qcm_rare1a_e_finite(v18374)) {r.issues=4u;return r;}
    if (v18374==0.0) {r.issues=8u;return r;}
    precise float v18375 = 1.500000e+00 / v18374; // F21117
    if (!qcm_rare1a_e_finite(v18375)) {r.issues=4u;return r;}
    precise float v18376 = v18360 - v18375; // F21118
    if (!qcm_rare1a_e_finite(v18376)) {r.issues=4u;return r;}
    r.issues|=qcm_rare1a_e_gate(assets.t97,assets.t97_origin)|qcm_rare1a_e_gate(assets.s5,1u);if (r.issues!=0u) {return r;}
    precise float4 sample18377 = t97.SampleLevel(s5, float3(v18370, v18371, v18376), 0.0); // F21119
    precise float v18378 = sample18377.x; // F21120: original producer or primitive
    if (!qcm_rare1a_e_finite(v18378)) {r.issues=4u;return r;}
    precise float v18379 = sample18377.y; // F21121: original producer or primitive
    if (!qcm_rare1a_e_finite(v18379)) {r.issues=4u;return r;}
    precise float v18380 = sample18377.z; // F21122: original producer or primitive
    if (!qcm_rare1a_e_finite(v18380)) {r.issues=4u;return r;}
    precise float v18381 = v18378 * -7.994353294372559; // F21123
    if (!qcm_rare1a_e_finite(v18381)) {r.issues=4u;return r;}
    precise float v18382 = exp2(v18381); // F21124
    if (!qcm_rare1a_e_finite(v18382)) {r.issues=4u;return r;}
    precise float v18383 = v18382 + -0.003921568859368563; // F21125
    if (!qcm_rare1a_e_finite(v18383)) {r.issues=4u;return r;}
    precise float v18384 = v18383 * 1.003937005996704; // F21126
    if (!qcm_rare1a_e_finite(v18384)) {r.issues=4u;return r;}
    precise float v18385 = clamp(v18384,0.0,1.0); // F21127
    if (!qcm_rare1a_e_finite(v18385)) {r.issues=4u;return r;}
    precise float v18386 = v18379 * -7.994353294372559; // F21128
    if (!qcm_rare1a_e_finite(v18386)) {r.issues=4u;return r;}
    precise float v18387 = exp2(v18386); // F21129
    if (!qcm_rare1a_e_finite(v18387)) {r.issues=4u;return r;}
    precise float v18388 = v18387 + -0.003921568859368563; // F21130
    if (!qcm_rare1a_e_finite(v18388)) {r.issues=4u;return r;}
    precise float v18389 = v18388 * 1.003937005996704; // F21131
    if (!qcm_rare1a_e_finite(v18389)) {r.issues=4u;return r;}
    precise float v18390 = clamp(v18389,0.0,1.0); // F21132
    if (!qcm_rare1a_e_finite(v18390)) {r.issues=4u;return r;}
    precise float v18391 = v18380 * -7.994353294372559; // F21133
    if (!qcm_rare1a_e_finite(v18391)) {r.issues=4u;return r;}
    precise float v18392 = exp2(v18391); // F21134
    if (!qcm_rare1a_e_finite(v18392)) {r.issues=4u;return r;}
    precise float v18393 = v18392 + -0.003921568859368563; // F21135
    if (!qcm_rare1a_e_finite(v18393)) {r.issues=4u;return r;}
    precise float v18394 = v18393 * 1.003937005996704; // F21136
    if (!qcm_rare1a_e_finite(v18394)) {r.issues=4u;return r;}
    precise float v18395 = clamp(v18394,0.0,1.0); // F21137
    if (!qcm_rare1a_e_finite(v18395)) {r.issues=4u;return r;}
    precise float v18396 = v18374 * v18376; // F21138
    if (!qcm_rare1a_e_finite(v18396)) {r.issues=4u;return r;}
    precise float v18397 = v18396 + -2.500000e-01; // F21139
    if (!qcm_rare1a_e_finite(v18397)) {r.issues=4u;return r;}
    precise float v18398 = -0.000000e+00 - v18397; // F21140
    if (!qcm_rare1a_e_finite(v18398)) {r.issues=4u;return r;}
    precise float v18399 = clamp(v18398,0.0,1.0); // F21141
    if (!qcm_rare1a_e_finite(v18399)) {r.issues=4u;return r;}
    precise float v18400 = v18399 * 4.000000e+00; // F21142
    if (!qcm_rare1a_e_finite(v18400)) {r.issues=4u;return r;}
    precise float v18401 = clamp(v18400,0.0,1.0); // F21143
    if (!qcm_rare1a_e_finite(v18401)) {r.issues=4u;return r;}
    precise float v18402 = 1.000000e+00 - v18385; // F21144
    if (!qcm_rare1a_e_finite(v18402)) {r.issues=4u;return r;}
    precise float v18403 = 1.000000e+00 - v18390; // F21145
    if (!qcm_rare1a_e_finite(v18403)) {r.issues=4u;return r;}
    precise float v18404 = 1.000000e+00 - v18395; // F21146
    if (!qcm_rare1a_e_finite(v18404)) {r.issues=4u;return r;}
    precise float v18405 = v18401 * v18402; // F21147
    if (!qcm_rare1a_e_finite(v18405)) {r.issues=4u;return r;}
    precise float v18406 = v18401 * v18403; // F21148
    if (!qcm_rare1a_e_finite(v18406)) {r.issues=4u;return r;}
    precise float v18407 = v18401 * v18404; // F21149
    if (!qcm_rare1a_e_finite(v18407)) {r.issues=4u;return r;}
    precise float v18408 = v18405 + v18385; // F21150
    if (!qcm_rare1a_e_finite(v18408)) {r.issues=4u;return r;}
    precise float v18409 = v18406 + v18390; // F21151
    if (!qcm_rare1a_e_finite(v18409)) {r.issues=4u;return r;}
    precise float v18410 = v18407 + v18395; // F21152
    if (!qcm_rare1a_e_finite(v18410)) {r.issues=4u;return r;}
    uint v18412 = v18411 & 192u; // F21154
    bool v18413 = v18412 != 0u; // F21155
    bool v15981 = late.volume_requested15981;
    bool v18414 = v15981 && v18413; // F21156
    precise float v18423 = v18408;precise float v18424 = v18409;precise float v18425 = v18410;
    if (v18414) {
    r.issues|=qcm_rare1a_e_gate(assets.t96,assets.t96_origin)|qcm_rare1a_e_gate(assets.s3,1u);if (r.issues!=0u) {return r;}
    precise float4 sample18416 = t96.SampleLevel(s3, float2(v18370, v18371), 0.0); // F21160
    precise float v18417 = sample18416.x; // F21161: original producer or primitive
    if (!qcm_rare1a_e_finite(v18417)) {r.issues=4u;return r;}
    precise float v18418 = 1.000000e+00 - v18417; // F21162
    if (!qcm_rare1a_e_finite(v18418)) {r.issues=4u;return r;}
    precise float v18419 = v18418 * v18408; // F21163
    if (!qcm_rare1a_e_finite(v18419)) {r.issues=4u;return r;}
    precise float v18420 = v18418 * v18409; // F21164
    if (!qcm_rare1a_e_finite(v18420)) {r.issues=4u;return r;}
    precise float v18421 = v18418 * v18410; // F21165
    if (!qcm_rare1a_e_finite(v18421)) {r.issues=4u;return r;}
        v18423=v18419;v18424=v18420;v18425=v18421;
    }
    uint v18426 = v18411 & 32u; // F21172
    bool v18427 = v18426 != 0u; // F21173
    precise float v18428 = select(v18427, v18424, v18423); // F21174
    if (!qcm_rare1a_e_finite(v18428)) {r.issues=4u;return r;}
    precise float v18429 = select(v18427, v18425, v18423); // F21175
    if (!qcm_rare1a_e_finite(v18429)) {r.issues=4u;return r;}
    precise float v18430 = v18423 * v18348; // F21176
    if (!qcm_rare1a_e_finite(v18430)) {r.issues=4u;return r;}
    precise float v18431 = v18428 * v18349; // F21177
    if (!qcm_rare1a_e_finite(v18431)) {r.issues=4u;return r;}
    precise float v18432 = v18429 * v18350; // F21178
    if (!qcm_rare1a_e_finite(v18432)) {r.issues=4u;return r;}
    bool v18433 = v18351 > 6.103515625e-05; // F21179
    precise float v18437 = 0.0;
    if (!v18433) {
    precise float v18435 = dot(float3(v18430, v18431, v18432),float3(0.29899999499320984, 0.5870000123977661, 0.11400000005960464)); // F21183
    if (!qcm_rare1a_e_finite(v18435)) {r.issues=4u;return r;}
        v18437=v18435;
    }
    precise float v18438 = v18351 * 0.99993896484375; // F21188
    if (!qcm_rare1a_e_finite(v18438)) {r.issues=4u;return r;}
    precise float v18439 = 1.000000e+00 - v18438; // F21189
    if (!qcm_rare1a_e_finite(v18439)) {r.issues=4u;return r;}
    if (v18439<=0.0) {r.issues=8u;return r;}
    precise float v18440 = log2(v18439); // F21190
    if (!qcm_rare1a_e_finite(v18440)) {r.issues=4u;return r;}
    precise float v18441 = v18440 * -0.6931471824645996; // F21191
    if (!qcm_rare1a_e_finite(v18441)) {r.issues=4u;return r;}
    precise float v18442 = dot(float3(v18423, v18428, v18429),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)); // F21192
    if (!qcm_rare1a_e_finite(v18442)) {r.issues=4u;return r;}
    precise float v18443 = v18442 * v18351; // F21193
    if (!qcm_rare1a_e_finite(v18443)) {r.issues=4u;return r;}
    precise float v18444 = min(v18430,3.225500e+04); // F21194
    if (!qcm_rare1a_e_finite(v18444)) {r.issues=4u;return r;}
    precise float v18445 = min(v18431,3.225500e+04); // F21195
    if (!qcm_rare1a_e_finite(v18445)) {r.issues=4u;return r;}
    precise float v18446 = min(v18432,3.225500e+04); // F21196
    if (!qcm_rare1a_e_finite(v18446)) {r.issues=4u;return r;}
    precise float v18447 = min(v18351,3.225500e+04); // F21197
    if (!qcm_rare1a_e_finite(v18447)) {r.issues=4u;return r;}
    r.issues|=qcm_rare1a_e_gate(scene.record_gate,1u);if (r.issues!=0u) {return r;}
    uint v18449 = scene.terminal_z18449; // F21199: original producer or primitive
    uint v18450 = v18449 & 8192u; // F21200
    bool v18451 = v18450 != 0u; // F21201
    precise float v18452 = select(v18451, 0.000000e+00, v18444); // F21202
    if (!qcm_rare1a_e_finite(v18452)) {r.issues=4u;return r;}
    precise float v18453 = select(v18451, 0.000000e+00, v18445); // F21203
    if (!qcm_rare1a_e_finite(v18453)) {r.issues=4u;return r;}
    precise float v18454 = select(v18451, 0.000000e+00, v18446); // F21204
    if (!qcm_rare1a_e_finite(v18454)) {r.issues=4u;return r;}
    r.target0=float4(v18452, v18453, v18454, v18447);r.target1=float3(v18443, v18441, v18437);
    r.computed=1u;return r;
}