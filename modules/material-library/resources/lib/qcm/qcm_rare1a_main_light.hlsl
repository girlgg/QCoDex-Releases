// Complete value records and forward-used function declarations.
struct qcm_Rare1aMainScene {
    float4 direction_and_shadow82; float3 radiance83; float4 alternate_and_cone84;
    float radiance_scale30x; uint selector85x; float roughness_scale85z; uint flags392z; uint flags724x;
    qcm_Rare1aEGate gate;
};
struct qcm_Rare1aMainRecord {
    uint main_y10244; uint back_y13031; uint tx_y13157;
    qcm_Rare1aEGate main_gate; qcm_Rare1aEGate back_gate; qcm_Rare1aEGate tx_gate;
};
struct qcm_Rare1aMain {
    float3 specular13337; float3 diffuse13340; float visibility13336;
    uint computed; uint issues;
};
qcm_Rare1aMainScene qcm_Rare1aMainScene_make(float4 direction_and_shadow82, float3 radiance83, float4 alternate_and_cone84, float radiance_scale30x, uint selector85x, float roughness_scale85z, uint flags392z, uint flags724x, qcm_Rare1aEGate gate);
qcm_Rare1aMainRecord qcm_Rare1aMainRecord_make(uint main_y10244, uint back_y13031, uint tx_y13157, qcm_Rare1aEGate main_gate, qcm_Rare1aEGate back_gate, qcm_Rare1aEGate tx_gate);
qcm_Rare1aMain qcm_rare1a_main_direct(qcm_Rare1aMainScene scene, qcm_Rare1aMainRecord record, qcm_Rare1aPDryFinal d, qcm_Rare1aPDryPlan dry_plan, qcm_Rare1aFGeometry g, qcm_Rare1aRoughness roughness, qcm_Rare1aSH sh, qcm_Rare1aVPrelude visibility, qcm_Rare1aMDistribution middle, qcm_Rare1aFChain first, Texture2D<float4> t31, Texture2D<float4> t32, SamplerState s3, qcm_Rare1aEGate energy_gate, qcm_Rare1aEGate film_gate, qcm_Rare1aEGate sampler_gate);
// Unregistered Own1a finite main-light reference. Original F11835..15394.
// requires: qcm_rare1a_first_caller, qcm_rare1a_preview_prelighting
// Material-only original consumer, no generic lighting or completed-lighting UI input.

qcm_Rare1aMainScene qcm_Rare1aMainScene_make(float4 direction_and_shadow82, float3 radiance83, float4 alternate_and_cone84, float radiance_scale30x, uint selector85x, float roughness_scale85z, uint flags392z, uint flags724x, qcm_Rare1aEGate gate) { qcm_Rare1aMainScene result_struct = {direction_and_shadow82, radiance83, alternate_and_cone84, radiance_scale30x, selector85x, roughness_scale85z, flags392z, flags724x, gate}; return result_struct; }
// Three original t42/space1 byte-buffer reads at base instance125+40.
// These independently qualified semantic snapshots are NOT raw R8.y and NOT a captured native frame.

qcm_Rare1aMainRecord qcm_Rare1aMainRecord_make(uint main_y10244, uint back_y13031, uint tx_y13157, qcm_Rare1aEGate main_gate, qcm_Rare1aEGate back_gate, qcm_Rare1aEGate tx_gate) { qcm_Rare1aMainRecord result_struct = {main_y10244, back_y13031, tx_y13157, main_gate, back_gate, tx_gate}; return result_struct; }

// Negative-shadow sentinel domain is an original branch, not an authored finished visibility.
// All material/scene operands and each actual sample remain qualified separately.
qcm_Rare1aMain qcm_rare1a_main_direct(qcm_Rare1aMainScene scene, qcm_Rare1aMainRecord record, qcm_Rare1aPDryFinal d, qcm_Rare1aPDryPlan dry_plan, qcm_Rare1aFGeometry g, qcm_Rare1aRoughness roughness, qcm_Rare1aSH sh, qcm_Rare1aVPrelude visibility, qcm_Rare1aMDistribution middle, qcm_Rare1aFChain first, Texture2D<float4> t31, Texture2D<float4> t32, SamplerState s3, qcm_Rare1aEGate energy_gate, qcm_Rare1aEGate film_gate, qcm_Rare1aEGate sampler_gate) {
    qcm_Rare1aMain r = (qcm_Rare1aMain)0;
    r.issues=d.issues|dry_plan.issues|g.issues|roughness.issues|sh.issues|visibility.issues|middle.issues|first.issues
        |qcm_rare1a_e_gate(scene.gate,1u);
    if (d.computed!=1u||dry_plan.computed!=1u||g.computed!=1u||roughness.computed!=1u||sh.computed!=1u
        ||visibility.computed!=1u||middle.computed!=1u||first.computed!=1u) {r.issues|=1u;}
    if (r.issues!=0u) {return r;}
    // Original main inactive phi arms retain incoming material packets exactly.
    r.specular13337=middle.reflection10228;r.diffuse13340=middle.diffuse10231;
    if (!qcm_rare1a_e_finite(scene.direction_and_shadow82.w)) {r.issues=4u;return r;}
    precise float v10240 = scene.direction_and_shadow82.w; // F11836: qualified actual producer/primitive
    bool v10241 = v10240 < -1.000000e+00; // F11837
    if (v10241) {r.computed=1u;return r;}
    r.issues|=qcm_rare1a_e_gate(record.main_gate,1u);if (r.issues!=0u) {return r;}
    uint v10244 = record.main_y10244; // F11842: qualified actual producer/primitive
    uint v10245 = v10244 & 262144u; // F11843
    bool v10246 = v10245 == 0u; // F11844
    if (!v10246) {r.computed=1u;return r;}
    if (!qcm_rare1a_e_finite3(scene.direction_and_shadow82.xyz)||!qcm_rare1a_e_finite3(scene.radiance83)
        ||!qcm_rare1a_e_finite3(scene.alternate_and_cone84.xyz)||!qcm_rare1a_e_finite(scene.alternate_and_cone84.w)
        ||!qcm_rare1a_e_finite(scene.radiance_scale30x)||!qcm_rare1a_e_finite(scene.roughness_scale85z)) {r.issues=4u;return r;}
    uint v10249 = scene.flags392z; // F11849: qualified actual producer/primitive
    uint v10250 = v10249 & 16777216u; // F11850
    bool v10251 = v10250 == 0u; // F11851
    precise float v10252 = scene.direction_and_shadow82.x; // F11852: qualified actual producer/primitive
    precise float v10253 = scene.direction_and_shadow82.y; // F11853: qualified actual producer/primitive
    precise float v10254 = scene.direction_and_shadow82.z; // F11854: qualified actual producer/primitive
    precise float v10256 = scene.radiance83.x; // F11856: qualified actual producer/primitive
    precise float v10257 = scene.radiance83.y; // F11857: qualified actual producer/primitive
    precise float v10258 = scene.radiance83.z; // F11858: qualified actual producer/primitive
    precise float v10260 = scene.alternate_and_cone84.x; // F11860: qualified actual producer/primitive
    precise float v10261 = scene.alternate_and_cone84.y; // F11861: qualified actual producer/primitive
    bool v6751 = sh.class_selected6751;
    precise float v10262 = dot(float3(v10256, v10257, v10258),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)); // F11862
    if (!qcm_rare1a_e_finite(v10262)) {r.issues=4u;return r;}
    precise float v10263 = select(v6751, v10260, v10256); // F11863
    if (!qcm_rare1a_e_finite(v10263)) {r.issues=4u;return r;}
    precise float v10264 = select(v6751, v10262, v10257); // F11864
    if (!qcm_rare1a_e_finite(v10264)) {r.issues=4u;return r;}
    precise float v10265 = select(v6751, v10261, v10258); // F11865
    if (!qcm_rare1a_e_finite(v10265)) {r.issues=4u;return r;}
    precise float v10267 = scene.radiance_scale30x; // F11867: qualified actual producer/primitive
    precise float v10268 = v10267 * v10263; // F11868
    if (!qcm_rare1a_e_finite(v10268)) {r.issues=4u;return r;}
    precise float v10269 = v10267 * v10264; // F11869
    if (!qcm_rare1a_e_finite(v10269)) {r.issues=4u;return r;}
    precise float v10270 = v10267 * v10265; // F11870
    if (!qcm_rare1a_e_finite(v10270)) {r.issues=4u;return r;}
    precise float v10271 = scene.alternate_and_cone84.z; // F11871: qualified actual producer/primitive
    precise float v10272 = scene.alternate_and_cone84.w; // F11872: qualified actual producer/primitive
    precise float v10273 = abs(v10240); // F11873
    if (!qcm_rare1a_e_finite(v10273)) {r.issues=4u;return r;}
    precise float v10275 = scene.roughness_scale85z; // F11875: qualified actual producer/primitive
    uint v10277 = scene.selector85x; // F11877: qualified actual producer/primitive
    bool v10278 = v10277 == 1u; // F11878
    precise float v10279 = select(v10278, 1.000000e+00, v10275); // F11879
    if (!qcm_rare1a_e_finite(v10279)) {r.issues=4u;return r;}
    bool v10280 = v10240 < 0.000000e+00; // F11880
    if (!v10280) {r.issues=16u;return r;} // Original nonnegative-shadow service not implemented here.
    precise float v12510 = 1.0; // F14493: exact %10247 arm
    precise float v12511 = min(v12510,v12510); // F14494
    if (!qcm_rare1a_e_finite(v12511)) {r.issues=4u;return r;}
    precise float v12512 = min(v12510,v12511); // F14495
    if (!qcm_rare1a_e_finite(v12512)) {r.issues=4u;return r;}
    bool v12513 = v12512 < 6.103515625e-05; // F14496
    if (v12513) {r.computed=1u;return r;} // Source inactive phi keeps incoming packets.
    uint v4268 = dry_plan.field_words4267.y; // F5234: qualified actual producer/primitive
    uint v12515 = v4268 & 65535u; // F14500
    bool v12516 = v12515 == 64504u; // F14501
    if (!v12516) {r.issues=16u;return r;} // Actual wet/field attenuation service, not forced sentinel.
    precise float v12769 = v12510;precise float v12770 = v12510;precise float v12771 = v12510; // F14774..76 chosen %12514 arms
    precise float v6707 = roughness.value6707; // F7973: qualified actual producer/primitive
    precise float v5968 = d.normal5968.x; // F7181: qualified actual producer/primitive
    precise float v5969 = d.normal5968.y; // F7182: qualified actual producer/primitive
    precise float v5970 = d.normal5968.z; // F7183: qualified actual producer/primitive
    precise float v5975 = d.thickness5975; // F7188: qualified actual producer/primitive
    precise float v5976 = d.film5976; // F7189: qualified actual producer/primitive
    precise float v5977 = d.amount5977; // F7190: qualified actual producer/primitive
    precise float v5978 = d.modifier5978; // F7191: qualified actual producer/primitive
    precise float v5403 = d.extra5403; // F6541: qualified actual producer/primitive
    precise float v5394 = d.mfp5394.x; // F6532: qualified actual producer/primitive
    precise float v5395 = d.mfp5394.y; // F6533: qualified actual producer/primitive
    precise float v5396 = d.mfp5394.z; // F6534: qualified actual producer/primitive
    precise float v5397 = d.tx5397.x; // F6535: qualified actual producer/primitive
    precise float v5398 = d.tx5397.y; // F6536: qualified actual producer/primitive
    precise float v5399 = d.tx5397.z; // F6537: qualified actual producer/primitive
    precise float v5965 = sh.f0_selected.x; // F7178: qualified actual producer/primitive
    precise float v5966 = sh.f0_selected.y; // F7179: qualified actual producer/primitive
    precise float v6752 = sh.f0_selected.z; // F8018: qualified actual producer/primitive
    precise float v894 = g.positive_view894.x; // F1298: qualified actual producer/primitive
    precise float v896 = g.positive_view894.y; // F1300: qualified actual producer/primitive
    precise float v898 = g.positive_view894.z; // F1302: qualified actual producer/primitive
    precise float v895 = g.negative_view895.x; // F1299: qualified actual producer/primitive
    precise float v897 = g.negative_view895.y; // F1301: qualified actual producer/primitive
    precise float v899 = g.negative_view895.z; // F1303: qualified actual producer/primitive
    precise float v6665 = visibility.visibility6665; // F7931: qualified actual producer/primitive
    precise float v10238 = middle.reciprocal_gain10238; // F11834: qualified actual producer/primitive
    precise float v4015 = first.post.coverage4015; // F4937: qualified actual producer/primitive
    precise float v2839 = first.first.amount_scale2839; // F3569: qualified actual producer/primitive
    precise float v2830 = first.first.color_side2830.x; // F3560: qualified actual producer/primitive
    precise float v2831 = first.first.color_side2830.y; // F3561: qualified actual producer/primitive
    precise float v2832 = first.first.color_side2830.z; // F3562: qualified actual producer/primitive
    precise float v10228 = middle.reflection10228.x; // F11824: qualified actual producer/primitive
    precise float v10229 = middle.reflection10228.y; // F11825: qualified actual producer/primitive
    precise float v10230 = middle.reflection10228.z; // F11826: qualified actual producer/primitive
    precise float v10231 = middle.diffuse10231.x; // F11827: qualified actual producer/primitive
    precise float v10232 = middle.diffuse10231.y; // F11828: qualified actual producer/primitive
    precise float v10233 = middle.diffuse10231.z; // F11829: qualified actual producer/primitive
    if (!qcm_rare1a_e_finite(v6707)||!qcm_rare1a_e_finite(v5968)||!qcm_rare1a_e_finite(v5969)||!qcm_rare1a_e_finite(v5970)||!qcm_rare1a_e_finite(v5975)||!qcm_rare1a_e_finite(v5976)||!qcm_rare1a_e_finite(v5977)||!qcm_rare1a_e_finite(v5978)||!qcm_rare1a_e_finite(v5403)||!qcm_rare1a_e_finite(v5394)||!qcm_rare1a_e_finite(v5395)||!qcm_rare1a_e_finite(v5396)||!qcm_rare1a_e_finite(v5397)||!qcm_rare1a_e_finite(v5398)||!qcm_rare1a_e_finite(v5399)||!qcm_rare1a_e_finite(v5965)||!qcm_rare1a_e_finite(v5966)||!qcm_rare1a_e_finite(v6752)||!qcm_rare1a_e_finite(v894)||!qcm_rare1a_e_finite(v896)||!qcm_rare1a_e_finite(v898)||!qcm_rare1a_e_finite(v895)||!qcm_rare1a_e_finite(v897)||!qcm_rare1a_e_finite(v899)||!qcm_rare1a_e_finite(v6665)||!qcm_rare1a_e_finite(v10238)||!qcm_rare1a_e_finite(v4015)||!qcm_rare1a_e_finite(v2839)||!qcm_rare1a_e_finite(v2830)||!qcm_rare1a_e_finite(v2831)||!qcm_rare1a_e_finite(v2832)||!qcm_rare1a_e_finite(v10228)||!qcm_rare1a_e_finite(v10229)||!qcm_rare1a_e_finite(v10230)||!qcm_rare1a_e_finite(v10231)||!qcm_rare1a_e_finite(v10232)||!qcm_rare1a_e_finite(v10233)) {r.issues=4u;return r;}
    precise float v6753 = sh.raw_nv6753;precise float v6754 = sh.nv.value;
    precise float v6760 = sh.reflected_view6760.x;precise float v6761 = sh.reflected_view6760.y;precise float v6762 = sh.reflected_view6760.z;
    bool v7251 = sh.visibility_used7251;
    precise float v12772 = v10279 * v6707; // F14777
    if (!qcm_rare1a_e_finite(v12772)) {r.issues=4u;return r;}
    precise float v12773 = v10252 - v894; // F14778
    if (!qcm_rare1a_e_finite(v12773)) {r.issues=4u;return r;}
    precise float v12774 = v10253 - v896; // F14779
    if (!qcm_rare1a_e_finite(v12774)) {r.issues=4u;return r;}
    precise float v12775 = v10254 - v898; // F14780
    if (!qcm_rare1a_e_finite(v12775)) {r.issues=4u;return r;}
    precise float v12776 = dot(float3(v12773, v12774, v12775),float3(v12773, v12774, v12775)); // F14781
    if (!qcm_rare1a_e_finite(v12776)) {r.issues=4u;return r;}
    if (v12776<=0.0) {r.issues=8u;return r;}
    precise float v12777 = rsqrt(v12776); // F14782
    if (!qcm_rare1a_e_finite(v12777)) {r.issues=4u;return r;}
    precise float v12778 = v12777 * v12773; // F14783
    if (!qcm_rare1a_e_finite(v12778)) {r.issues=4u;return r;}
    precise float v12779 = v12777 * v12774; // F14784
    if (!qcm_rare1a_e_finite(v12779)) {r.issues=4u;return r;}
    precise float v12780 = v12777 * v12775; // F14785
    if (!qcm_rare1a_e_finite(v12780)) {r.issues=4u;return r;}
    precise float v12781 = dot(float3(v895, v897, v899),float3(v12778, v12779, v12780)); // F14786
    if (!qcm_rare1a_e_finite(v12781)) {r.issues=4u;return r;}
    precise float v12782 = dot(float3(v10252, v10253, v10254),float3(v5968, v5969, v5970)); // F14787
    if (!qcm_rare1a_e_finite(v12782)) {r.issues=4u;return r;}
    precise float v12783 = clamp(v12782,0.0,1.0); // F14788
    if (!qcm_rare1a_e_finite(v12783)) {r.issues=4u;return r;}
    precise float v12784 = -0.000000e+00 - v12782; // F14789
    if (!qcm_rare1a_e_finite(v12784)) {r.issues=4u;return r;}
    precise float v12785 = clamp(v12784,0.0,1.0); // F14790
    if (!qcm_rare1a_e_finite(v12785)) {r.issues=4u;return r;}
    precise float v12786 = 1.000000e+00 - v5975; // F14791
    if (!qcm_rare1a_e_finite(v12786)) {r.issues=4u;return r;}
    uint v12787 = asuint(v12786); // F14792
    if (asint(v12787) < -17624637) {r.issues=8u;return r;}
    uint v12788 = 2129859010u - v12787; // F14793
    precise float v12789 = asfloat(v12788); // F14794
    if (!qcm_rare1a_e_finite(v12789)) {r.issues=4u;return r;}
    precise float v12790 = v12783 * v12783; // F14795
    if (!qcm_rare1a_e_finite(v12790)) {r.issues=4u;return r;}
    precise float v12791 = v12790 * v12789; // F14796
    if (!qcm_rare1a_e_finite(v12791)) {r.issues=4u;return r;}
    precise float v12792 = clamp(v12791,0.0,1.0); // F14797
    if (!qcm_rare1a_e_finite(v12792)) {r.issues=4u;return r;}
    precise float v12793 = v12792 * v12783; // F14798
    if (!qcm_rare1a_e_finite(v12793)) {r.issues=4u;return r;}
    precise float v12794 = abs(v6753); // F14799
    if (!qcm_rare1a_e_finite(v12794)) {r.issues=4u;return r;}
    precise float v12795 = dot(float3(v5968, v5969, v5970),float3(v12778, v12779, v12780)); // F14800
    if (!qcm_rare1a_e_finite(v12795)) {r.issues=4u;return r;}
    precise float v12796 = abs(v12795); // F14801
    if (!qcm_rare1a_e_finite(v12796)) {r.issues=4u;return r;}
    precise float v12797 = 1.000000e+00 - v12772; // F14802
    if (!qcm_rare1a_e_finite(v12797)) {r.issues=4u;return r;}
    precise float v12798 = v12797 * v12797; // F14803
    if (!qcm_rare1a_e_finite(v12798)) {r.issues=4u;return r;}
    precise float v12799 = v12797 * 1.600000023841858; // F14804
    if (!qcm_rare1a_e_finite(v12799)) {r.issues=4u;return r;}
    precise float v12800 = 1.250000e+00 - v12799; // F14805
    if (!qcm_rare1a_e_finite(v12800)) {r.issues=4u;return r;}
    precise float v12801 = v12797 * 0.20000000298023224; // F14806
    if (!qcm_rare1a_e_finite(v12801)) {r.issues=4u;return r;}
    precise float v12802 = 0.550000011920929 - v12801; // F14807
    if (!qcm_rare1a_e_finite(v12802)) {r.issues=4u;return r;}
    precise float v12803 = max(v12802,v12800); // F14808
    if (!qcm_rare1a_e_finite(v12803)) {r.issues=4u;return r;}
    precise float v12804 = v12798 * 4.000000e+00; // F14809
    if (!qcm_rare1a_e_finite(v12804)) {r.issues=4u;return r;}
    precise float v12805 = min(v12804,1.000000e+00); // F14810
    if (!qcm_rare1a_e_finite(v12805)) {r.issues=4u;return r;}
    precise float v12806 = v12805 + v12796; // F14811
    if (!qcm_rare1a_e_finite(v12806)) {r.issues=4u;return r;}
    precise float v12807 = v12806 * v12803; // F14812
    if (!qcm_rare1a_e_finite(v12807)) {r.issues=4u;return r;}
    precise float v12808 = v12796 + 0.02500000037252903; // F14813
    if (!qcm_rare1a_e_finite(v12808)) {r.issues=4u;return r;}
    if (v12808==0.0) {r.issues=8u;return r;}
    precise float v12809 = v12807 / v12808; // F14814
    if (!qcm_rare1a_e_finite(v12809)) {r.issues=4u;return r;}
    precise float v12810 = v12781 * v12781; // F14815
    if (!qcm_rare1a_e_finite(v12810)) {r.issues=4u;return r;}
    precise float v12811 = v12810 * v12809; // F14816
    if (!qcm_rare1a_e_finite(v12811)) {r.issues=4u;return r;}
    precise float v12812 = 1.000000e+00 - v12782; // F14817
    if (!qcm_rare1a_e_finite(v12812)) {r.issues=4u;return r;}
    uint v12813 = asuint(v12812); // F14818
    precise float v12814 = float(asint(v12813)); // F14819
    if (!qcm_rare1a_e_finite(v12814)) {r.issues=4u;return r;}
    precise float v12815 = v12814 * 5.000000e+00; // F14820
    if (!qcm_rare1a_e_finite(v12815)) {r.issues=4u;return r;}
    precise float v12816 = v12815 + -4261169664.0; // F14821
    if (!qcm_rare1a_e_finite(v12816)) {r.issues=4u;return r;}
    if (!qcm_rare1a_e_finite(v12816)) {r.issues=4u;return r;}
    if (v12816 < -2147483648.0||v12816 >= 2147483648.0) {r.issues=8u;return r;}
    uint v12817 = asuint(int(v12816)); // F14822
    precise float v12818 = asfloat(v12817); // F14823
    if (!qcm_rare1a_e_finite(v12818)) {r.issues=4u;return r;}
    precise float v12819 = clamp(v12818,0.0,1.0); // F14824
    if (!qcm_rare1a_e_finite(v12819)) {r.issues=4u;return r;}
    precise float v12820 = 1.000000e+00 - v12819; // F14825
    if (!qcm_rare1a_e_finite(v12820)) {r.issues=4u;return r;}
    precise float v12821 = v12820 * 1.0499999523162842; // F14826
    if (!qcm_rare1a_e_finite(v12821)) {r.issues=4u;return r;}
    precise float v12822 = 0.9999899864196777 - v12794; // F14827
    if (!qcm_rare1a_e_finite(v12822)) {r.issues=4u;return r;}
    uint v12823 = asuint(v12822); // F14828
    precise float v12824 = float(asint(v12823)); // F14829
    if (!qcm_rare1a_e_finite(v12824)) {r.issues=4u;return r;}
    precise float v12825 = v12824 * 5.000000e+00; // F14830
    if (!qcm_rare1a_e_finite(v12825)) {r.issues=4u;return r;}
    precise float v12826 = v12825 + -4261169664.0; // F14831
    if (!qcm_rare1a_e_finite(v12826)) {r.issues=4u;return r;}
    if (!qcm_rare1a_e_finite(v12826)) {r.issues=4u;return r;}
    if (v12826 < -2147483648.0||v12826 >= 2147483648.0) {r.issues=8u;return r;}
    uint v12827 = asuint(int(v12826)); // F14832
    precise float v12828 = asfloat(v12827); // F14833
    if (!qcm_rare1a_e_finite(v12828)) {r.issues=4u;return r;}
    precise float v12829 = clamp(v12828,0.0,1.0); // F14834
    if (!qcm_rare1a_e_finite(v12829)) {r.issues=4u;return r;}
    precise float v12830 = 1.000000e+00 - v12829; // F14835
    if (!qcm_rare1a_e_finite(v12830)) {r.issues=4u;return r;}
    precise float v12831 = v12821 * v12830; // F14836
    if (!qcm_rare1a_e_finite(v12831)) {r.issues=4u;return r;}
    precise float v12832 = v12811 - v12831; // F14837
    if (!qcm_rare1a_e_finite(v12832)) {r.issues=4u;return r;}
    precise float v12833 = v12832 * v12797; // F14838
    if (!qcm_rare1a_e_finite(v12833)) {r.issues=4u;return r;}
    precise float v12834 = v12798 * 0.3799999952316284; // F14839
    if (!qcm_rare1a_e_finite(v12834)) {r.issues=4u;return r;}
    precise float v12835 = v12831 + v12834; // F14840
    if (!qcm_rare1a_e_finite(v12835)) {r.issues=4u;return r;}
    precise float v12836 = v12835 + v12833; // F14841
    if (!qcm_rare1a_e_finite(v12836)) {r.issues=4u;return r;}
    precise float v12837 = 1.000000e+00 - v12836; // F14842
    if (!qcm_rare1a_e_finite(v12837)) {r.issues=4u;return r;}
    precise float v12838 = v12837 * v5978; // F14843
    if (!qcm_rare1a_e_finite(v12838)) {r.issues=4u;return r;}
    precise float v12839 = v12838 + v12836; // F14844
    if (!qcm_rare1a_e_finite(v12839)) {r.issues=4u;return r;}
    bool v12840 = v5403 > 0.000000e+00; // F14845
    precise float v12859 = v12839;
    if (v12840) {
    precise float v12842 = v10252 + v6760; // F14849
    if (!qcm_rare1a_e_finite(v12842)) {r.issues=4u;return r;}
    precise float v12843 = v10253 + v6761; // F14850
    if (!qcm_rare1a_e_finite(v12843)) {r.issues=4u;return r;}
    precise float v12844 = v10254 + v6762; // F14851
    if (!qcm_rare1a_e_finite(v12844)) {r.issues=4u;return r;}
    precise float v12845 = dot(float3(v12842, v12843, v12844),float3(v12842, v12843, v12844)); // F14852
    if (!qcm_rare1a_e_finite(v12845)) {r.issues=4u;return r;}
    if (v12845<=0.0) {r.issues=8u;return r;}
    precise float v12846 = rsqrt(v12845); // F14853
    if (!qcm_rare1a_e_finite(v12846)) {r.issues=4u;return r;}
    precise float v12847 = v12846 * v12842; // F14854
    if (!qcm_rare1a_e_finite(v12847)) {r.issues=4u;return r;}
    precise float v12848 = v12846 * v12843; // F14855
    if (!qcm_rare1a_e_finite(v12848)) {r.issues=4u;return r;}
    precise float v12849 = v12846 * v12844; // F14856
    if (!qcm_rare1a_e_finite(v12849)) {r.issues=4u;return r;}
    precise float v12850 = dot(float3(v5968, v5969, v5970),float3(v12847, v12848, v12849)); // F14857
    if (!qcm_rare1a_e_finite(v12850)) {r.issues=4u;return r;}
    precise float v12851 = v12850 * v12850; // F14858
    if (!qcm_rare1a_e_finite(v12851)) {r.issues=4u;return r;}
    precise float v12852 = v12851 * 0.9919000267982483; // F14859
    if (!qcm_rare1a_e_finite(v12852)) {r.issues=4u;return r;}
    precise float v12853 = 1.000000e+00 - v12852; // F14860
    if (!qcm_rare1a_e_finite(v12853)) {r.issues=4u;return r;}
    precise float v12854 = v12853 * v12853; // F14861
    if (!qcm_rare1a_e_finite(v12854)) {r.issues=4u;return r;}
    if (v12854==0.0) {r.issues=8u;return r;}
    precise float v12855 = 0.002025000052526593 / v12854; // F14862
    if (!qcm_rare1a_e_finite(v12855)) {r.issues=4u;return r;}
    precise float v12856 = v12855 * v5403; // F14863
    if (!qcm_rare1a_e_finite(v12856)) {r.issues=4u;return r;}
    precise float v12857 = v12856 + v12839; // F14864
    if (!qcm_rare1a_e_finite(v12857)) {r.issues=4u;return r;}
        v12859=v12857;
    }
    precise float v12860 = dot(float3(v10252, v10253, v10254),float3(v6760, v6761, v6762)); // F14869
    if (!qcm_rare1a_e_finite(v12860)) {r.issues=4u;return r;}
    bool v12861 = v12860 > v10272; // F14870
    precise float v12894 = v6760;precise float v12895 = v6761;precise float v12896 = v6762;
    if (!v12861) {
    precise float v12863 = v10272 * v10252; // F14874
    if (!qcm_rare1a_e_finite(v12863)) {r.issues=4u;return r;}
    precise float v12864 = v10272 * v10253; // F14875
    if (!qcm_rare1a_e_finite(v12864)) {r.issues=4u;return r;}
    precise float v12865 = v10272 * v10254; // F14876
    if (!qcm_rare1a_e_finite(v12865)) {r.issues=4u;return r;}
    precise float v12866 = v10254 * v6761; // F14877
    if (!qcm_rare1a_e_finite(v12866)) {r.issues=4u;return r;}
    precise float v12867 = v10253 * v6762; // F14878
    if (!qcm_rare1a_e_finite(v12867)) {r.issues=4u;return r;}
    precise float v12868 = v12866 - v12867; // F14879
    if (!qcm_rare1a_e_finite(v12868)) {r.issues=4u;return r;}
    precise float v12869 = v10252 * v6762; // F14880
    if (!qcm_rare1a_e_finite(v12869)) {r.issues=4u;return r;}
    precise float v12870 = v10254 * v6760; // F14881
    if (!qcm_rare1a_e_finite(v12870)) {r.issues=4u;return r;}
    precise float v12871 = v12869 - v12870; // F14882
    if (!qcm_rare1a_e_finite(v12871)) {r.issues=4u;return r;}
    precise float v12872 = v10253 * v6760; // F14883
    if (!qcm_rare1a_e_finite(v12872)) {r.issues=4u;return r;}
    precise float v12873 = v10252 * v6761; // F14884
    if (!qcm_rare1a_e_finite(v12873)) {r.issues=4u;return r;}
    precise float v12874 = v12872 - v12873; // F14885
    if (!qcm_rare1a_e_finite(v12874)) {r.issues=4u;return r;}
    precise float v12875 = v12874 * v10253; // F14886
    if (!qcm_rare1a_e_finite(v12875)) {r.issues=4u;return r;}
    precise float v12876 = v12871 * v10254; // F14887
    if (!qcm_rare1a_e_finite(v12876)) {r.issues=4u;return r;}
    precise float v12877 = v12875 - v12876; // F14888
    if (!qcm_rare1a_e_finite(v12877)) {r.issues=4u;return r;}
    precise float v12878 = v12868 * v10254; // F14889
    if (!qcm_rare1a_e_finite(v12878)) {r.issues=4u;return r;}
    precise float v12879 = v12874 * v10252; // F14890
    if (!qcm_rare1a_e_finite(v12879)) {r.issues=4u;return r;}
    precise float v12880 = v12878 - v12879; // F14891
    if (!qcm_rare1a_e_finite(v12880)) {r.issues=4u;return r;}
    precise float v12881 = v12871 * v10252; // F14892
    if (!qcm_rare1a_e_finite(v12881)) {r.issues=4u;return r;}
    precise float v12882 = v12868 * v10253; // F14893
    if (!qcm_rare1a_e_finite(v12882)) {r.issues=4u;return r;}
    precise float v12883 = v12881 - v12882; // F14894
    if (!qcm_rare1a_e_finite(v12883)) {r.issues=4u;return r;}
    precise float v12884 = dot(float3(v12877, v12880, v12883),float3(v12877, v12880, v12883)); // F14895
    if (!qcm_rare1a_e_finite(v12884)) {r.issues=4u;return r;}
    if (v12884<=0.0) {r.issues=8u;return r;}
    precise float v12885 = rsqrt(v12884); // F14896
    if (!qcm_rare1a_e_finite(v12885)) {r.issues=4u;return r;}
    precise float v12886 = v12885 * v10273; // F14897
    if (!qcm_rare1a_e_finite(v12886)) {r.issues=4u;return r;}
    precise float v12887 = v12886 * v12877; // F14898
    if (!qcm_rare1a_e_finite(v12887)) {r.issues=4u;return r;}
    precise float v12888 = v12886 * v12880; // F14899
    if (!qcm_rare1a_e_finite(v12888)) {r.issues=4u;return r;}
    precise float v12889 = v12886 * v12883; // F14900
    if (!qcm_rare1a_e_finite(v12889)) {r.issues=4u;return r;}
    precise float v12890 = v12887 + v12863; // F14901
    if (!qcm_rare1a_e_finite(v12890)) {r.issues=4u;return r;}
    precise float v12891 = v12888 + v12864; // F14902
    if (!qcm_rare1a_e_finite(v12891)) {r.issues=4u;return r;}
    precise float v12892 = v12889 + v12865; // F14903
    if (!qcm_rare1a_e_finite(v12892)) {r.issues=4u;return r;}
        v12894=v12890;v12895=v12891;v12896=v12892;
    }
    precise float v12897 = v12894 - v894; // F14910
    if (!qcm_rare1a_e_finite(v12897)) {r.issues=4u;return r;}
    precise float v12898 = v12895 - v896; // F14911
    if (!qcm_rare1a_e_finite(v12898)) {r.issues=4u;return r;}
    precise float v12899 = v12896 - v898; // F14912
    if (!qcm_rare1a_e_finite(v12899)) {r.issues=4u;return r;}
    precise float v12900 = dot(float3(v5968, v5969, v5970),float3(v5968, v5969, v5970)); // F14913
    if (!qcm_rare1a_e_finite(v12900)) {r.issues=4u;return r;}
    if (v12900<=0.0) {r.issues=8u;return r;}
    precise float v12901 = rsqrt(v12900); // F14914
    if (!qcm_rare1a_e_finite(v12901)) {r.issues=4u;return r;}
    precise float v12902 = v12901 * v5968; // F14915
    if (!qcm_rare1a_e_finite(v12902)) {r.issues=4u;return r;}
    precise float v12903 = v12901 * v5969; // F14916
    if (!qcm_rare1a_e_finite(v12903)) {r.issues=4u;return r;}
    precise float v12904 = v12901 * v5970; // F14917
    if (!qcm_rare1a_e_finite(v12904)) {r.issues=4u;return r;}
    precise float v12905 = dot(float3(v12897, v12898, v12899),float3(v12897, v12898, v12899)); // F14918
    if (!qcm_rare1a_e_finite(v12905)) {r.issues=4u;return r;}
    if (v12905<=0.0) {r.issues=8u;return r;}
    precise float v12906 = rsqrt(v12905); // F14919
    if (!qcm_rare1a_e_finite(v12906)) {r.issues=4u;return r;}
    precise float v12907 = v12906 * v12897; // F14920
    if (!qcm_rare1a_e_finite(v12907)) {r.issues=4u;return r;}
    precise float v12908 = v12906 * v12898; // F14921
    if (!qcm_rare1a_e_finite(v12908)) {r.issues=4u;return r;}
    precise float v12909 = v12906 * v12899; // F14922
    if (!qcm_rare1a_e_finite(v12909)) {r.issues=4u;return r;}
    precise float v12910 = dot(float3(v12902, v12903, v12904),float3(v12907, v12908, v12909)); // F14923
    if (!qcm_rare1a_e_finite(v12910)) {r.issues=4u;return r;}
    precise float v12911 = v12910 * v12910; // F14924
    if (!qcm_rare1a_e_finite(v12911)) {r.issues=4u;return r;}
    precise float v12912 = abs(v12782); // F14925
    if (!qcm_rare1a_e_finite(v12912)) {r.issues=4u;return r;}
    precise float v12913 = max(v12797,0.029999999329447746); // F14926
    if (!qcm_rare1a_e_finite(v12913)) {r.issues=4u;return r;}
    precise float v12914 = v12913 * v12913; // F14927
    if (!qcm_rare1a_e_finite(v12914)) {r.issues=4u;return r;}
    precise float v12915 = v12914 * v12914; // F14928
    if (!qcm_rare1a_e_finite(v12915)) {r.issues=4u;return r;}
    uint v12917 = scene.flags724x; // F14930: qualified actual producer/primitive
    bool v12918 = v12917 != 0u; // F14931
    bool v12919 = v7251 && v12918; // F14932
    precise float v12920 = v12915 * v12911; // F14933
    if (!qcm_rare1a_e_finite(v12920)) {r.issues=4u;return r;}
    precise float v12921 = 1.000000e+00 - v12911; // F14934
    if (!qcm_rare1a_e_finite(v12921)) {r.issues=4u;return r;}
    precise float v12922 = v12920 + v12921; // F14935
    if (!qcm_rare1a_e_finite(v12922)) {r.issues=4u;return r;}
    precise float v12923 = 1.000000e+00 - v12915; // F14936
    if (!qcm_rare1a_e_finite(v12923)) {r.issues=4u;return r;}
    precise float v12924 = v6754 * v6754; // F14937
    if (!qcm_rare1a_e_finite(v12924)) {r.issues=4u;return r;}
    precise float v12925 = v12924 * v12923; // F14938
    if (!qcm_rare1a_e_finite(v12925)) {r.issues=4u;return r;}
    precise float v12926 = v12925 + v12915; // F14939
    if (!qcm_rare1a_e_finite(v12926)) {r.issues=4u;return r;}
    uint v12927 = asuint(v12926); // F14940
    uint v12928 = asuint(asint(v12927) >> 1u); // F14941
    if (asint(v12928)>1614995978) {r.issues=8u;return r;}
    uint v12929 = v12928 + 532487669u; // F14942
    precise float v12930 = asfloat(v12929); // F14943
    if (!qcm_rare1a_e_finite(v12930)) {r.issues=4u;return r;}
    precise float v12931 = v12930 * v12912; // F14944
    if (!qcm_rare1a_e_finite(v12931)) {r.issues=4u;return r;}
    precise float v12932 = v12912 * v12912; // F14945
    if (!qcm_rare1a_e_finite(v12932)) {r.issues=4u;return r;}
    precise float v12933 = v12932 * v12923; // F14946
    if (!qcm_rare1a_e_finite(v12933)) {r.issues=4u;return r;}
    precise float v12934 = v12933 + v12915; // F14947
    if (!qcm_rare1a_e_finite(v12934)) {r.issues=4u;return r;}
    uint v12935 = asuint(v12934); // F14948
    uint v12936 = asuint(asint(v12935) >> 1u); // F14949
    if (asint(v12936)>1614995978) {r.issues=8u;return r;}
    uint v12937 = v12936 + 532487669u; // F14950
    precise float v12938 = asfloat(v12937); // F14951
    if (!qcm_rare1a_e_finite(v12938)) {r.issues=4u;return r;}
    precise float v12939 = v12938 * v6754; // F14952
    if (!qcm_rare1a_e_finite(v12939)) {r.issues=4u;return r;}
    precise float v12940 = v12931 + v12939; // F14953
    if (!qcm_rare1a_e_finite(v12940)) {r.issues=4u;return r;}
    precise float v12941 = v12922 * v12922; // F14954
    if (!qcm_rare1a_e_finite(v12941)) {r.issues=4u;return r;}
    precise float v13261 = 0.0;
    if (v12919) {
    precise float v13253 = v12940 * 2.000000e+00; // F15296
    if (!qcm_rare1a_e_finite(v13253)) {r.issues=4u;return r;}
    if (v12941==0.0) {r.issues=8u;return r;}
    precise float v13254 = 1.000000e+00 / v12941; // F15297
    if (!qcm_rare1a_e_finite(v13254)) {r.issues=4u;return r;}
    precise float v13255 = max(v13253,1.1899999918796311e-07); // F15298
    if (!qcm_rare1a_e_finite(v13255)) {r.issues=4u;return r;}
    if (v13255==0.0) {r.issues=8u;return r;}
    precise float v13256 = 1.000000e+00 / v13255; // F15299
    if (!qcm_rare1a_e_finite(v13256)) {r.issues=4u;return r;}
    precise float v13257 = v12915 * v6665; // F15300
    if (!qcm_rare1a_e_finite(v13257)) {r.issues=4u;return r;}
    precise float v13258 = v13257 * v13254; // F15301
    if (!qcm_rare1a_e_finite(v13258)) {r.issues=4u;return r;}
    precise float v13259 = v13258 * v13256; // F15302
    if (!qcm_rare1a_e_finite(v13259)) {r.issues=4u;return r;}
        v13261=v13259;
    } else {
    precise float v13247 = v12940 * 2.000000e+00; // F15288
    if (!qcm_rare1a_e_finite(v13247)) {r.issues=4u;return r;}
    precise float v13248 = v13247 * v12941; // F15289
    if (!qcm_rare1a_e_finite(v13248)) {r.issues=4u;return r;}
    precise float v13249 = max(v13248,1.1754943508222875e-38); // F15290
    if (!qcm_rare1a_e_finite(v13249)) {r.issues=4u;return r;}
    if (v13249==0.0) {r.issues=8u;return r;}
    precise float v13250 = 1.000000e+00 / v13249; // F15291
    if (!qcm_rare1a_e_finite(v13250)) {r.issues=4u;return r;}
    precise float v13251 = v13250 * v12915; // F15292
    if (!qcm_rare1a_e_finite(v13251)) {r.issues=4u;return r;}
        v13261=v13251;
    }
    uint v13262 = asuint(v12915); // F15307
    precise float v13263 = float(asint(v13262)); // F15308
    if (!qcm_rare1a_e_finite(v13263)) {r.issues=4u;return r;}
    precise float v13264 = v13263 * 0.748924970626831; // F15309
    if (!qcm_rare1a_e_finite(v13264)) {r.issues=4u;return r;}
    precise float v13265 = v13264 + 267468320.0; // F15310
    if (!qcm_rare1a_e_finite(v13265)) {r.issues=4u;return r;}
    if (!qcm_rare1a_e_finite(v13265)) {r.issues=4u;return r;}
    if (v13265 < -2147483648.0||v13265 >= 2147483648.0) {r.issues=8u;return r;}
    uint v13266 = asuint(int(v13265)); // F15311
    precise float v13267 = asfloat(v13266); // F15312
    if (!qcm_rare1a_e_finite(v13267)) {r.issues=4u;return r;}
    precise float v13268 = v10271 * 0.3758920133113861; // F15313
    if (!qcm_rare1a_e_finite(v13268)) {r.issues=4u;return r;}
    precise float v13269 = v13267 + v13268; // F15314
    if (!qcm_rare1a_e_finite(v13269)) {r.issues=4u;return r;}
    uint v13270 = asuint(v13269); // F15315
    if (asint(v13270) < -17624637) {r.issues=8u;return r;}
    uint v13271 = 2129859010u - v13270; // F15316
    precise float v13272 = asfloat(v13271); // F15317
    if (!qcm_rare1a_e_finite(v13272)) {r.issues=4u;return r;}
    precise float v13273 = v13267 * v13272; // F15318
    if (!qcm_rare1a_e_finite(v13273)) {r.issues=4u;return r;}
    precise float v13274 = v13273 * v13261; // F15319
    if (!qcm_rare1a_e_finite(v13274)) {r.issues=4u;return r;}
    precise float v13275 = abs(v12781); // F15320
    if (!qcm_rare1a_e_finite(v13275)) {r.issues=4u;return r;}
    precise float v13276 = 1.000000e+00 - v13275; // F15321
    if (!qcm_rare1a_e_finite(v13276)) {r.issues=4u;return r;}
    uint v13277 = asuint(v13276); // F15322
    precise float v13278 = float(asint(v13277)); // F15323
    if (!qcm_rare1a_e_finite(v13278)) {r.issues=4u;return r;}
    precise float v13279 = v13278 * 3.4000000953674316; // F15324
    if (!qcm_rare1a_e_finite(v13279)) {r.issues=4u;return r;}
    precise float v13280 = v13279 + -2556701952.0; // F15325
    if (!qcm_rare1a_e_finite(v13280)) {r.issues=4u;return r;}
    if (!qcm_rare1a_e_finite(v13280)) {r.issues=4u;return r;}
    if (v13280 < -2147483648.0||v13280 >= 2147483648.0) {r.issues=8u;return r;}
    uint v13281 = asuint(int(v13280)); // F15326
    precise float v13282 = asfloat(v13281); // F15327
    if (!qcm_rare1a_e_finite(v13282)) {r.issues=4u;return r;}
    precise float v13283 = clamp(v13282,0.0,1.0); // F15328
    if (!qcm_rare1a_e_finite(v13283)) {r.issues=4u;return r;}
    precise float v13284 = 1.000000e+00 - v5965; // F15329
    if (!qcm_rare1a_e_finite(v13284)) {r.issues=4u;return r;}
    precise float v13285 = 1.000000e+00 - v5966; // F15330
    if (!qcm_rare1a_e_finite(v13285)) {r.issues=4u;return r;}
    precise float v13286 = 1.000000e+00 - v6752; // F15331
    if (!qcm_rare1a_e_finite(v13286)) {r.issues=4u;return r;}
    precise float v13287 = v13283 * v13284; // F15332
    if (!qcm_rare1a_e_finite(v13287)) {r.issues=4u;return r;}
    precise float v13288 = v13283 * v13285; // F15333
    if (!qcm_rare1a_e_finite(v13288)) {r.issues=4u;return r;}
    precise float v13289 = v13283 * v13286; // F15334
    if (!qcm_rare1a_e_finite(v13289)) {r.issues=4u;return r;}
    precise float v13290 = v13287 + v5965; // F15335
    if (!qcm_rare1a_e_finite(v13290)) {r.issues=4u;return r;}
    precise float v13291 = v13288 + v5966; // F15336
    if (!qcm_rare1a_e_finite(v13291)) {r.issues=4u;return r;}
    precise float v13292 = v13289 + v6752; // F15337
    if (!qcm_rare1a_e_finite(v13292)) {r.issues=4u;return r;}
    bool v13293 = v5976 > 0.000000e+00; // F15338
    precise float v12966 = v13290;precise float v12967 = v13291;precise float v12968 = v13292;
    if (v13293) {
    r.issues|=qcm_rare1a_e_gate(film_gate,2u)|qcm_rare1a_e_gate(sampler_gate,1u);if (r.issues!=0u) {return r;}
    precise float4 sample12943 = t32.SampleLevel(s3, float2(v5976, v13275), 0.0); // F14958
    precise float v12944 = sample12943.x; // F14959: qualified actual producer/primitive
    precise float v12945 = sample12943.y; // F14960: qualified actual producer/primitive
    precise float v12946 = sample12943.z; // F14961: qualified actual producer/primitive
    if (!qcm_rare1a_e_finite(v12944)||!qcm_rare1a_e_finite(v12945)||!qcm_rare1a_e_finite(v12946)) {r.issues=4u;return r;}
    precise float v12947 = v12944 + -5.000000e-01; // F14962
    if (!qcm_rare1a_e_finite(v12947)) {r.issues=4u;return r;}
    precise float v12948 = v12945 + -5.000000e-01; // F14963
    if (!qcm_rare1a_e_finite(v12948)) {r.issues=4u;return r;}
    precise float v12949 = v12946 + -5.000000e-01; // F14964
    if (!qcm_rare1a_e_finite(v12949)) {r.issues=4u;return r;}
    precise float v12950 = v5965 * 4.000000e+00; // F14965
    if (!qcm_rare1a_e_finite(v12950)) {r.issues=4u;return r;}
    precise float v12951 = v12950 * v13284; // F14966
    if (!qcm_rare1a_e_finite(v12951)) {r.issues=4u;return r;}
    precise float v12952 = v12951 * v12947; // F14967
    if (!qcm_rare1a_e_finite(v12952)) {r.issues=4u;return r;}
    precise float v12953 = v5966 * 4.000000e+00; // F14968
    if (!qcm_rare1a_e_finite(v12953)) {r.issues=4u;return r;}
    precise float v12954 = v12953 * v13285; // F14969
    if (!qcm_rare1a_e_finite(v12954)) {r.issues=4u;return r;}
    precise float v12955 = v12954 * v12948; // F14970
    if (!qcm_rare1a_e_finite(v12955)) {r.issues=4u;return r;}
    precise float v12956 = v6752 * 4.000000e+00; // F14971
    if (!qcm_rare1a_e_finite(v12956)) {r.issues=4u;return r;}
    precise float v12957 = v12956 * v13286; // F14972
    if (!qcm_rare1a_e_finite(v12957)) {r.issues=4u;return r;}
    precise float v12958 = v12957 * v12949; // F14973
    if (!qcm_rare1a_e_finite(v12958)) {r.issues=4u;return r;}
    precise float v12959 = v12952 + v13290; // F14974
    if (!qcm_rare1a_e_finite(v12959)) {r.issues=4u;return r;}
    precise float v12960 = v12955 + v13291; // F14975
    if (!qcm_rare1a_e_finite(v12960)) {r.issues=4u;return r;}
    precise float v12961 = v12958 + v13292; // F14976
    if (!qcm_rare1a_e_finite(v12961)) {r.issues=4u;return r;}
    precise float v12962 = clamp(v12959,0.0,1.0); // F14977
    if (!qcm_rare1a_e_finite(v12962)) {r.issues=4u;return r;}
    precise float v12963 = clamp(v12960,0.0,1.0); // F14978
    if (!qcm_rare1a_e_finite(v12963)) {r.issues=4u;return r;}
    precise float v12964 = clamp(v12961,0.0,1.0); // F14979
    if (!qcm_rare1a_e_finite(v12964)) {r.issues=4u;return r;}
        v12966=v12962;v12967=v12963;v12968=v12964;
    }
    precise float v12969 = v12782 * 9.843750e-01; // F14986
    if (!qcm_rare1a_e_finite(v12969)) {r.issues=4u;return r;}
    precise float v12970 = v12772 * 9.843750e-01; // F14987
    if (!qcm_rare1a_e_finite(v12970)) {r.issues=4u;return r;}
    precise float v12971 = v12969 + 7.812500e-03; // F14988
    if (!qcm_rare1a_e_finite(v12971)) {r.issues=4u;return r;}
    precise float v12972 = v12970 + 7.812500e-03; // F14989
    if (!qcm_rare1a_e_finite(v12972)) {r.issues=4u;return r;}
    r.issues|=qcm_rare1a_e_gate(energy_gate,2u)|qcm_rare1a_e_gate(sampler_gate,1u);if (r.issues!=0u) {return r;}
    precise float4 sample12973 = t31.SampleLevel(s3, float2(v12971, v12972), 0.0); // F14990
    precise float v12974 = sample12973.x; // F14991: qualified actual producer/primitive
    precise float v12975 = sample12973.y; // F14992: qualified actual producer/primitive
    if (!qcm_rare1a_e_finite(v12974)||!qcm_rare1a_e_finite(v12975)) {r.issues=4u;return r;}
    precise float v12976 = v12974 * v5965; // F14993
    if (!qcm_rare1a_e_finite(v12976)) {r.issues=4u;return r;}
    precise float v12977 = v12974 * v5966; // F14994
    if (!qcm_rare1a_e_finite(v12977)) {r.issues=4u;return r;}
    precise float v12978 = v12974 * v6752; // F14995
    if (!qcm_rare1a_e_finite(v12978)) {r.issues=4u;return r;}
    precise float v12979 = v12976 + v12975; // F14996
    if (!qcm_rare1a_e_finite(v12979)) {r.issues=4u;return r;}
    precise float v12980 = v12977 + v12975; // F14997
    if (!qcm_rare1a_e_finite(v12980)) {r.issues=4u;return r;}
    precise float v12981 = v12978 + v12975; // F14998
    if (!qcm_rare1a_e_finite(v12981)) {r.issues=4u;return r;}
    precise float v13006 = v12979;precise float v13007 = v12980;precise float v13008 = v12981;
    if (v13293) {
    r.issues|=qcm_rare1a_e_gate(film_gate,2u)|qcm_rare1a_e_gate(sampler_gate,1u);if (r.issues!=0u) {return r;}
    precise float4 sample12983 = t32.SampleLevel(s3, float2(v5976, v12782), 0.0); // F15002
    precise float v12984 = sample12983.x; // F15003: qualified actual producer/primitive
    precise float v12985 = sample12983.y; // F15004: qualified actual producer/primitive
    precise float v12986 = sample12983.z; // F15005: qualified actual producer/primitive
    if (!qcm_rare1a_e_finite(v12984)||!qcm_rare1a_e_finite(v12985)||!qcm_rare1a_e_finite(v12986)) {r.issues=4u;return r;}
    precise float v12987 = v12984 + -5.000000e-01; // F15006
    if (!qcm_rare1a_e_finite(v12987)) {r.issues=4u;return r;}
    precise float v12988 = v12985 + -5.000000e-01; // F15007
    if (!qcm_rare1a_e_finite(v12988)) {r.issues=4u;return r;}
    precise float v12989 = v12986 + -5.000000e-01; // F15008
    if (!qcm_rare1a_e_finite(v12989)) {r.issues=4u;return r;}
    precise float v12990 = v5965 * 4.000000e+00; // F15009
    if (!qcm_rare1a_e_finite(v12990)) {r.issues=4u;return r;}
    precise float v12991 = v12990 * v13284; // F15010
    if (!qcm_rare1a_e_finite(v12991)) {r.issues=4u;return r;}
    precise float v12992 = v12991 * v12987; // F15011
    if (!qcm_rare1a_e_finite(v12992)) {r.issues=4u;return r;}
    precise float v12993 = v5966 * 4.000000e+00; // F15012
    if (!qcm_rare1a_e_finite(v12993)) {r.issues=4u;return r;}
    precise float v12994 = v12993 * v13285; // F15013
    if (!qcm_rare1a_e_finite(v12994)) {r.issues=4u;return r;}
    precise float v12995 = v12994 * v12988; // F15014
    if (!qcm_rare1a_e_finite(v12995)) {r.issues=4u;return r;}
    precise float v12996 = v6752 * 4.000000e+00; // F15015
    if (!qcm_rare1a_e_finite(v12996)) {r.issues=4u;return r;}
    precise float v12997 = v12996 * v13286; // F15016
    if (!qcm_rare1a_e_finite(v12997)) {r.issues=4u;return r;}
    precise float v12998 = v12997 * v12989; // F15017
    if (!qcm_rare1a_e_finite(v12998)) {r.issues=4u;return r;}
    precise float v12999 = v12992 + v12979; // F15018
    if (!qcm_rare1a_e_finite(v12999)) {r.issues=4u;return r;}
    precise float v13000 = v12995 + v12980; // F15019
    if (!qcm_rare1a_e_finite(v13000)) {r.issues=4u;return r;}
    precise float v13001 = v12998 + v12981; // F15020
    if (!qcm_rare1a_e_finite(v13001)) {r.issues=4u;return r;}
    precise float v13002 = clamp(v12999,0.0,1.0); // F15021
    if (!qcm_rare1a_e_finite(v13002)) {r.issues=4u;return r;}
    precise float v13003 = clamp(v13000,0.0,1.0); // F15022
    if (!qcm_rare1a_e_finite(v13003)) {r.issues=4u;return r;}
    precise float v13004 = clamp(v13001,0.0,1.0); // F15023
    if (!qcm_rare1a_e_finite(v13004)) {r.issues=4u;return r;}
        v13006=v13002;v13007=v13003;v13008=v13004;
    }
    precise float v13009 = max(v13007,v13008); // F15030
    if (!qcm_rare1a_e_finite(v13009)) {r.issues=4u;return r;}
    precise float v13010 = max(v13006,v13009); // F15031
    if (!qcm_rare1a_e_finite(v13010)) {r.issues=4u;return r;}
    precise float v13011 = 1.000000e+00 - v13010; // F15032
    if (!qcm_rare1a_e_finite(v13011)) {r.issues=4u;return r;}
    precise float v13012 = v2839 * 4.000000e+00; // F15033
    if (!qcm_rare1a_e_finite(v13012)) {r.issues=4u;return r;}
    precise float v13013 = 5.000000e+00 - v13012; // F15034
    if (!qcm_rare1a_e_finite(v13013)) {r.issues=4u;return r;}
    precise float v13014 = 1.000000e+00 - v12781; // F15035
    if (!qcm_rare1a_e_finite(v13014)) {r.issues=4u;return r;}
    precise float v13015 = v2839 * 4261169664.0; // F15036
    if (!qcm_rare1a_e_finite(v13015)) {r.issues=4u;return r;}
    precise float v13016 = v13015 + -4261169664.0; // F15037
    if (!qcm_rare1a_e_finite(v13016)) {r.issues=4u;return r;}
    uint v13017 = asuint(v13014); // F15038
    precise float v13018 = float(asint(v13017)); // F15039
    if (!qcm_rare1a_e_finite(v13018)) {r.issues=4u;return r;}
    precise float v13019 = v13018 * v13013; // F15040
    if (!qcm_rare1a_e_finite(v13019)) {r.issues=4u;return r;}
    precise float v13020 = v13016 + v13019; // F15041
    if (!qcm_rare1a_e_finite(v13020)) {r.issues=4u;return r;}
    if (!qcm_rare1a_e_finite(v13020)) {r.issues=4u;return r;}
    if (v13020 < -2147483648.0||v13020 >= 2147483648.0) {r.issues=8u;return r;}
    uint v13021 = asuint(int(v13020)); // F15042
    precise float v13022 = asfloat(v13021); // F15043
    if (!qcm_rare1a_e_finite(v13022)) {r.issues=4u;return r;}
    precise float v13023 = clamp(v13022,0.0,1.0); // F15044
    if (!qcm_rare1a_e_finite(v13023)) {r.issues=4u;return r;}
    precise float v13024 = v13023 * v5977; // F15045
    if (!qcm_rare1a_e_finite(v13024)) {r.issues=4u;return r;}
    precise float v13025 = v13024 * v2830; // F15046
    if (!qcm_rare1a_e_finite(v13025)) {r.issues=4u;return r;}
    precise float v13026 = v13024 * v2831; // F15047
    if (!qcm_rare1a_e_finite(v13026)) {r.issues=4u;return r;}
    precise float v13027 = v13024 * v2832; // F15048
    if (!qcm_rare1a_e_finite(v13027)) {r.issues=4u;return r;}
    precise float v13028 = 1.000000e+00 - v13024; // F15049
    if (!qcm_rare1a_e_finite(v13028)) {r.issues=4u;return r;}
    precise float v13153 = 1.0;precise float v13154 = 0.0;precise float v13155 = 1.0;
    if (v10251) {
        r.issues|=qcm_rare1a_e_gate(record.back_gate,1u);if (r.issues!=0u) {return r;}
    uint v13031 = record.back_y13031; // F15054: qualified actual producer/primitive
    uint v13032 = v13031 & 4194304u; // F15055
    bool v13033 = v13032 == 0u; // F15056
        if (!v13033) {
    precise float v13035 = -0.000000e+00 - v5968; // F15060
    if (!qcm_rare1a_e_finite(v13035)) {r.issues=4u;return r;}
    precise float v13036 = -0.000000e+00 - v5969; // F15061
    if (!qcm_rare1a_e_finite(v13036)) {r.issues=4u;return r;}
    precise float v13037 = -0.000000e+00 - v5970; // F15062
    if (!qcm_rare1a_e_finite(v13037)) {r.issues=4u;return r;}
    precise float v13038 = dot(float3(v5394, v5395, v5396),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)); // F15063
    if (!qcm_rare1a_e_finite(v13038)) {r.issues=4u;return r;}
    precise float v13039 = v5966 * 4.7037506103515625; // F15064
    if (!qcm_rare1a_e_finite(v13039)) {r.issues=4u;return r;}
    precise float v13040 = v13039 + 0.427946001291275; // F15065
    if (!qcm_rare1a_e_finite(v13040)) {r.issues=4u;return r;}
    precise float v13041 = v12797 * v13040; // F15066
    if (!qcm_rare1a_e_finite(v13041)) {r.issues=4u;return r;}
    precise float v13042 = v13038 + v13041; // F15067
    if (!qcm_rare1a_e_finite(v13042)) {r.issues=4u;return r;}
    precise float v13043 = clamp(v13042,0.0,1.0); // F15068
    if (!qcm_rare1a_e_finite(v13043)) {r.issues=4u;return r;}
    precise float v13044 = 1.000000e+00 - v13043; // F15069
    if (!qcm_rare1a_e_finite(v13044)) {r.issues=4u;return r;}
    precise float v13045 = dot(float3(v10252, v10253, v10254),float3(v894, v896, v898)); // F15070
    if (!qcm_rare1a_e_finite(v13045)) {r.issues=4u;return r;}
    bool v13046 = v13045 > v10272; // F15071
            precise float v13079 = v894;precise float v13080 = v896;precise float v13081 = v898;
            if (!v13046) {
    precise float v13048 = v10272 * v10252; // F15075
    if (!qcm_rare1a_e_finite(v13048)) {r.issues=4u;return r;}
    precise float v13049 = v10272 * v10253; // F15076
    if (!qcm_rare1a_e_finite(v13049)) {r.issues=4u;return r;}
    precise float v13050 = v10272 * v10254; // F15077
    if (!qcm_rare1a_e_finite(v13050)) {r.issues=4u;return r;}
    precise float v13051 = v10254 * v896; // F15078
    if (!qcm_rare1a_e_finite(v13051)) {r.issues=4u;return r;}
    precise float v13052 = v10253 * v898; // F15079
    if (!qcm_rare1a_e_finite(v13052)) {r.issues=4u;return r;}
    precise float v13053 = v13051 - v13052; // F15080
    if (!qcm_rare1a_e_finite(v13053)) {r.issues=4u;return r;}
    precise float v13054 = v10252 * v898; // F15081
    if (!qcm_rare1a_e_finite(v13054)) {r.issues=4u;return r;}
    precise float v13055 = v10254 * v894; // F15082
    if (!qcm_rare1a_e_finite(v13055)) {r.issues=4u;return r;}
    precise float v13056 = v13054 - v13055; // F15083
    if (!qcm_rare1a_e_finite(v13056)) {r.issues=4u;return r;}
    precise float v13057 = v10253 * v894; // F15084
    if (!qcm_rare1a_e_finite(v13057)) {r.issues=4u;return r;}
    precise float v13058 = v10252 * v896; // F15085
    if (!qcm_rare1a_e_finite(v13058)) {r.issues=4u;return r;}
    precise float v13059 = v13057 - v13058; // F15086
    if (!qcm_rare1a_e_finite(v13059)) {r.issues=4u;return r;}
    precise float v13060 = v13059 * v10253; // F15087
    if (!qcm_rare1a_e_finite(v13060)) {r.issues=4u;return r;}
    precise float v13061 = v13056 * v10254; // F15088
    if (!qcm_rare1a_e_finite(v13061)) {r.issues=4u;return r;}
    precise float v13062 = v13060 - v13061; // F15089
    if (!qcm_rare1a_e_finite(v13062)) {r.issues=4u;return r;}
    precise float v13063 = v13053 * v10254; // F15090
    if (!qcm_rare1a_e_finite(v13063)) {r.issues=4u;return r;}
    precise float v13064 = v13059 * v10252; // F15091
    if (!qcm_rare1a_e_finite(v13064)) {r.issues=4u;return r;}
    precise float v13065 = v13063 - v13064; // F15092
    if (!qcm_rare1a_e_finite(v13065)) {r.issues=4u;return r;}
    precise float v13066 = v13056 * v10252; // F15093
    if (!qcm_rare1a_e_finite(v13066)) {r.issues=4u;return r;}
    precise float v13067 = v13053 * v10253; // F15094
    if (!qcm_rare1a_e_finite(v13067)) {r.issues=4u;return r;}
    precise float v13068 = v13066 - v13067; // F15095
    if (!qcm_rare1a_e_finite(v13068)) {r.issues=4u;return r;}
    precise float v13069 = dot(float3(v13062, v13065, v13068),float3(v13062, v13065, v13068)); // F15096
    if (!qcm_rare1a_e_finite(v13069)) {r.issues=4u;return r;}
    if (v13069<=0.0) {r.issues=8u;return r;}
    precise float v13070 = rsqrt(v13069); // F15097
    if (!qcm_rare1a_e_finite(v13070)) {r.issues=4u;return r;}
    precise float v13071 = v13070 * v10273; // F15098
    if (!qcm_rare1a_e_finite(v13071)) {r.issues=4u;return r;}
    precise float v13072 = v13071 * v13062; // F15099
    if (!qcm_rare1a_e_finite(v13072)) {r.issues=4u;return r;}
    precise float v13073 = v13071 * v13065; // F15100
    if (!qcm_rare1a_e_finite(v13073)) {r.issues=4u;return r;}
    precise float v13074 = v13071 * v13068; // F15101
    if (!qcm_rare1a_e_finite(v13074)) {r.issues=4u;return r;}
    precise float v13075 = v13072 + v13048; // F15102
    if (!qcm_rare1a_e_finite(v13075)) {r.issues=4u;return r;}
    precise float v13076 = v13073 + v13049; // F15103
    if (!qcm_rare1a_e_finite(v13076)) {r.issues=4u;return r;}
    precise float v13077 = v13074 + v13050; // F15104
    if (!qcm_rare1a_e_finite(v13077)) {r.issues=4u;return r;}
                v13079=v13075;v13080=v13076;v13081=v13077;
            }
    precise float v13082 = v13079 - v6760; // F15111
    if (!qcm_rare1a_e_finite(v13082)) {r.issues=4u;return r;}
    precise float v13083 = v13080 - v6761; // F15112
    if (!qcm_rare1a_e_finite(v13083)) {r.issues=4u;return r;}
    precise float v13084 = v13081 - v6762; // F15113
    if (!qcm_rare1a_e_finite(v13084)) {r.issues=4u;return r;}
    precise float v13085 = dot(float3(v13035, v13036, v13037),float3(v13035, v13036, v13037)); // F15114
    if (!qcm_rare1a_e_finite(v13085)) {r.issues=4u;return r;}
    if (v13085<=0.0) {r.issues=8u;return r;}
    precise float v13086 = rsqrt(v13085); // F15115
    if (!qcm_rare1a_e_finite(v13086)) {r.issues=4u;return r;}
    precise float v13087 = v13086 * v13035; // F15116
    if (!qcm_rare1a_e_finite(v13087)) {r.issues=4u;return r;}
    precise float v13088 = v13086 * v13036; // F15117
    if (!qcm_rare1a_e_finite(v13088)) {r.issues=4u;return r;}
    precise float v13089 = v13086 * v13037; // F15118
    if (!qcm_rare1a_e_finite(v13089)) {r.issues=4u;return r;}
    precise float v13090 = dot(float3(v13082, v13083, v13084),float3(v13082, v13083, v13084)); // F15119
    if (!qcm_rare1a_e_finite(v13090)) {r.issues=4u;return r;}
    if (v13090<=0.0) {r.issues=8u;return r;}
    precise float v13091 = rsqrt(v13090); // F15120
    if (!qcm_rare1a_e_finite(v13091)) {r.issues=4u;return r;}
    precise float v13092 = v13091 * v13082; // F15121
    if (!qcm_rare1a_e_finite(v13092)) {r.issues=4u;return r;}
    precise float v13093 = v13091 * v13083; // F15122
    if (!qcm_rare1a_e_finite(v13093)) {r.issues=4u;return r;}
    precise float v13094 = v13091 * v13084; // F15123
    if (!qcm_rare1a_e_finite(v13094)) {r.issues=4u;return r;}
    precise float v13095 = dot(float3(v13087, v13088, v13089),float3(v13092, v13093, v13094)); // F15124
    if (!qcm_rare1a_e_finite(v13095)) {r.issues=4u;return r;}
    precise float v13096 = v13095 * v13095; // F15125
    if (!qcm_rare1a_e_finite(v13096)) {r.issues=4u;return r;}
    precise float v13097 = abs(v12785); // F15126
    if (!qcm_rare1a_e_finite(v13097)) {r.issues=4u;return r;}
    precise float v13098 = max(v13043,0.029999999329447746); // F15127
    if (!qcm_rare1a_e_finite(v13098)) {r.issues=4u;return r;}
    precise float v13099 = v13098 * v13098; // F15128
    if (!qcm_rare1a_e_finite(v13099)) {r.issues=4u;return r;}
    precise float v13100 = v13099 * v13099; // F15129
    if (!qcm_rare1a_e_finite(v13100)) {r.issues=4u;return r;}
    precise float v13101 = v13100 * v13096; // F15130
    if (!qcm_rare1a_e_finite(v13101)) {r.issues=4u;return r;}
    precise float v13102 = 1.000000e+00 - v13096; // F15131
    if (!qcm_rare1a_e_finite(v13102)) {r.issues=4u;return r;}
    precise float v13103 = v13101 + v13102; // F15132
    if (!qcm_rare1a_e_finite(v13103)) {r.issues=4u;return r;}
    precise float v13104 = 1.000000e+00 - v13100; // F15133
    if (!qcm_rare1a_e_finite(v13104)) {r.issues=4u;return r;}
    precise float v13105 = v12924 * v13104; // F15134
    if (!qcm_rare1a_e_finite(v13105)) {r.issues=4u;return r;}
    precise float v13106 = v13105 + v13100; // F15135
    if (!qcm_rare1a_e_finite(v13106)) {r.issues=4u;return r;}
    uint v13107 = asuint(v13106); // F15136
    uint v13108 = asuint(asint(v13107) >> 1u); // F15137
    if (asint(v13108)>1614995978) {r.issues=8u;return r;}
    uint v13109 = v13108 + 532487669u; // F15138
    precise float v13110 = asfloat(v13109); // F15139
    if (!qcm_rare1a_e_finite(v13110)) {r.issues=4u;return r;}
    precise float v13111 = v13110 * v13097; // F15140
    if (!qcm_rare1a_e_finite(v13111)) {r.issues=4u;return r;}
    precise float v13112 = v13097 * v13097; // F15141
    if (!qcm_rare1a_e_finite(v13112)) {r.issues=4u;return r;}
    precise float v13113 = v13112 * v13104; // F15142
    if (!qcm_rare1a_e_finite(v13113)) {r.issues=4u;return r;}
    precise float v13114 = v13113 + v13100; // F15143
    if (!qcm_rare1a_e_finite(v13114)) {r.issues=4u;return r;}
    uint v13115 = asuint(v13114); // F15144
    uint v13116 = asuint(asint(v13115) >> 1u); // F15145
    if (asint(v13116)>1614995978) {r.issues=8u;return r;}
    uint v13117 = v13116 + 532487669u; // F15146
    precise float v13118 = asfloat(v13117); // F15147
    if (!qcm_rare1a_e_finite(v13118)) {r.issues=4u;return r;}
    precise float v13119 = v13118 * v6754; // F15148
    if (!qcm_rare1a_e_finite(v13119)) {r.issues=4u;return r;}
    precise float v13120 = v13111 + v13119; // F15149
    if (!qcm_rare1a_e_finite(v13120)) {r.issues=4u;return r;}
    precise float v13121 = v13103 * v13103; // F15150
    if (!qcm_rare1a_e_finite(v13121)) {r.issues=4u;return r;}
            precise float v13309 = 0.0;
            if (v12919) {
    precise float v13301 = v13120 * 2.000000e+00; // F15350
    if (!qcm_rare1a_e_finite(v13301)) {r.issues=4u;return r;}
    if (v13121==0.0) {r.issues=8u;return r;}
    precise float v13302 = 1.000000e+00 / v13121; // F15351
    if (!qcm_rare1a_e_finite(v13302)) {r.issues=4u;return r;}
    precise float v13303 = max(v13301,1.1899999918796311e-07); // F15352
    if (!qcm_rare1a_e_finite(v13303)) {r.issues=4u;return r;}
    if (v13303==0.0) {r.issues=8u;return r;}
    precise float v13304 = 1.000000e+00 / v13303; // F15353
    if (!qcm_rare1a_e_finite(v13304)) {r.issues=4u;return r;}
    precise float v13305 = v13100 * v6665; // F15354
    if (!qcm_rare1a_e_finite(v13305)) {r.issues=4u;return r;}
    precise float v13306 = v13305 * v13302; // F15355
    if (!qcm_rare1a_e_finite(v13306)) {r.issues=4u;return r;}
    precise float v13307 = v13306 * v13304; // F15356
    if (!qcm_rare1a_e_finite(v13307)) {r.issues=4u;return r;}
                v13309=v13307;
            } else {
    precise float v13295 = v13120 * 2.000000e+00; // F15342
    if (!qcm_rare1a_e_finite(v13295)) {r.issues=4u;return r;}
    precise float v13296 = v13295 * v13121; // F15343
    if (!qcm_rare1a_e_finite(v13296)) {r.issues=4u;return r;}
    precise float v13297 = max(v13296,1.1754943508222875e-38); // F15344
    if (!qcm_rare1a_e_finite(v13297)) {r.issues=4u;return r;}
    if (v13297==0.0) {r.issues=8u;return r;}
    precise float v13298 = 1.000000e+00 / v13297; // F15345
    if (!qcm_rare1a_e_finite(v13298)) {r.issues=4u;return r;}
    precise float v13299 = v13298 * v13100; // F15346
    if (!qcm_rare1a_e_finite(v13299)) {r.issues=4u;return r;}
                v13309=v13299;
            }
    uint v13310 = asuint(v13100); // F15361
    precise float v13311 = float(asint(v13310)); // F15362
    if (!qcm_rare1a_e_finite(v13311)) {r.issues=4u;return r;}
    precise float v13312 = v13311 * 0.748924970626831; // F15363
    if (!qcm_rare1a_e_finite(v13312)) {r.issues=4u;return r;}
    precise float v13313 = v13312 + 267468320.0; // F15364
    if (!qcm_rare1a_e_finite(v13313)) {r.issues=4u;return r;}
    if (!qcm_rare1a_e_finite(v13313)) {r.issues=4u;return r;}
    if (v13313 < -2147483648.0||v13313 >= 2147483648.0) {r.issues=8u;return r;}
    uint v13314 = asuint(int(v13313)); // F15365
    precise float v13315 = asfloat(v13314); // F15366
    if (!qcm_rare1a_e_finite(v13315)) {r.issues=4u;return r;}
    precise float v13316 = v13315 + v13268; // F15367
    if (!qcm_rare1a_e_finite(v13316)) {r.issues=4u;return r;}
    uint v13317 = asuint(v13316); // F15368
    if (asint(v13317) < -17624637) {r.issues=8u;return r;}
    uint v13318 = 2129859010u - v13317; // F15369
    precise float v13319 = asfloat(v13318); // F15370
    if (!qcm_rare1a_e_finite(v13319)) {r.issues=4u;return r;}
    precise float v13320 = v13319 * v13315; // F15371
    if (!qcm_rare1a_e_finite(v13320)) {r.issues=4u;return r;}
    precise float v13321 = v13320 * v13309; // F15372
    if (!qcm_rare1a_e_finite(v13321)) {r.issues=4u;return r;}
    precise float v13322 = v12785 * 9.843750e-01; // F15373
    if (!qcm_rare1a_e_finite(v13322)) {r.issues=4u;return r;}
    precise float v13323 = v13044 * 9.843750e-01; // F15374
    if (!qcm_rare1a_e_finite(v13323)) {r.issues=4u;return r;}
    precise float v13324 = v13322 + 7.812500e-03; // F15375
    if (!qcm_rare1a_e_finite(v13324)) {r.issues=4u;return r;}
    precise float v13325 = v13323 + 7.812500e-03; // F15376
    if (!qcm_rare1a_e_finite(v13325)) {r.issues=4u;return r;}
    r.issues|=qcm_rare1a_e_gate(energy_gate,2u)|qcm_rare1a_e_gate(sampler_gate,1u);if (r.issues!=0u) {return r;}
    precise float4 sample13326 = t31.SampleLevel(s3, float2(v13324, v13325), 0.0); // F15377
    precise float v13327 = sample13326.x; // F15378: qualified actual producer/primitive
    precise float v13328 = sample13326.y; // F15379: qualified actual producer/primitive
    if (!qcm_rare1a_e_finite(v13327)||!qcm_rare1a_e_finite(v13328)) {r.issues=4u;return r;}
    precise float v13329 = v13327 * v5965; // F15380
    if (!qcm_rare1a_e_finite(v13329)) {r.issues=4u;return r;}
    precise float v13330 = v13327 * v5966; // F15381
    if (!qcm_rare1a_e_finite(v13330)) {r.issues=4u;return r;}
    precise float v13331 = v13327 * v6752; // F15382
    if (!qcm_rare1a_e_finite(v13331)) {r.issues=4u;return r;}
    precise float v13332 = v13329 + v13328; // F15383
    if (!qcm_rare1a_e_finite(v13332)) {r.issues=4u;return r;}
    precise float v13333 = v13330 + v13328; // F15384
    if (!qcm_rare1a_e_finite(v13333)) {r.issues=4u;return r;}
    precise float v13334 = v13331 + v13328; // F15385
    if (!qcm_rare1a_e_finite(v13334)) {r.issues=4u;return r;}
            precise float v13146 = v13332;precise float v13147 = v13333;precise float v13148 = v13334;
            if (v13293) {
    r.issues|=qcm_rare1a_e_gate(film_gate,2u)|qcm_rare1a_e_gate(sampler_gate,1u);if (r.issues!=0u) {return r;}
    precise float4 sample13123 = t32.SampleLevel(s3, float2(v5976, v12785), 0.0); // F15154
    precise float v13124 = sample13123.x; // F15155: qualified actual producer/primitive
    precise float v13125 = sample13123.y; // F15156: qualified actual producer/primitive
    precise float v13126 = sample13123.z; // F15157: qualified actual producer/primitive
    if (!qcm_rare1a_e_finite(v13124)||!qcm_rare1a_e_finite(v13125)||!qcm_rare1a_e_finite(v13126)) {r.issues=4u;return r;}
    precise float v13127 = v13124 + -5.000000e-01; // F15158
    if (!qcm_rare1a_e_finite(v13127)) {r.issues=4u;return r;}
    precise float v13128 = v13125 + -5.000000e-01; // F15159
    if (!qcm_rare1a_e_finite(v13128)) {r.issues=4u;return r;}
    precise float v13129 = v13126 + -5.000000e-01; // F15160
    if (!qcm_rare1a_e_finite(v13129)) {r.issues=4u;return r;}
    precise float v13130 = v5965 * 4.000000e+00; // F15161
    if (!qcm_rare1a_e_finite(v13130)) {r.issues=4u;return r;}
    precise float v13131 = v13130 * v13284; // F15162
    if (!qcm_rare1a_e_finite(v13131)) {r.issues=4u;return r;}
    precise float v13132 = v13131 * v13127; // F15163
    if (!qcm_rare1a_e_finite(v13132)) {r.issues=4u;return r;}
    precise float v13133 = v5966 * 4.000000e+00; // F15164
    if (!qcm_rare1a_e_finite(v13133)) {r.issues=4u;return r;}
    precise float v13134 = v13133 * v13285; // F15165
    if (!qcm_rare1a_e_finite(v13134)) {r.issues=4u;return r;}
    precise float v13135 = v13134 * v13128; // F15166
    if (!qcm_rare1a_e_finite(v13135)) {r.issues=4u;return r;}
    precise float v13136 = v6752 * 4.000000e+00; // F15167
    if (!qcm_rare1a_e_finite(v13136)) {r.issues=4u;return r;}
    precise float v13137 = v13136 * v13286; // F15168
    if (!qcm_rare1a_e_finite(v13137)) {r.issues=4u;return r;}
    precise float v13138 = v13137 * v13129; // F15169
    if (!qcm_rare1a_e_finite(v13138)) {r.issues=4u;return r;}
    precise float v13139 = v13132 + v13332; // F15170
    if (!qcm_rare1a_e_finite(v13139)) {r.issues=4u;return r;}
    precise float v13140 = v13135 + v13333; // F15171
    if (!qcm_rare1a_e_finite(v13140)) {r.issues=4u;return r;}
    precise float v13141 = v13138 + v13334; // F15172
    if (!qcm_rare1a_e_finite(v13141)) {r.issues=4u;return r;}
    precise float v13142 = clamp(v13139,0.0,1.0); // F15173
    if (!qcm_rare1a_e_finite(v13142)) {r.issues=4u;return r;}
    precise float v13143 = clamp(v13140,0.0,1.0); // F15174
    if (!qcm_rare1a_e_finite(v13143)) {r.issues=4u;return r;}
    precise float v13144 = clamp(v13141,0.0,1.0); // F15175
    if (!qcm_rare1a_e_finite(v13144)) {r.issues=4u;return r;}
                v13146=v13142;v13147=v13143;v13148=v13144;
            }
    precise float v13149 = max(v13147,v13148); // F15182
    if (!qcm_rare1a_e_finite(v13149)) {r.issues=4u;return r;}
    precise float v13150 = max(v13146,v13149); // F15183
    if (!qcm_rare1a_e_finite(v13150)) {r.issues=4u;return r;}
    precise float v13151 = 1.000000e+00 - v13150; // F15184
    if (!qcm_rare1a_e_finite(v13151)) {r.issues=4u;return r;}
            v13153=0.0;v13154=v13321;v13155=v13151;
        }
    }
    r.issues|=qcm_rare1a_e_gate(record.tx_gate,1u);if (r.issues!=0u) {return r;}
    uint v13157 = record.tx_y13157; // F15192: qualified actual producer/primitive
    uint v13158 = v13157 & 4194304u; // F15193
    bool v13159 = v13158 == 0u; // F15194
    precise float v13176 = v5397;precise float v13177 = v5398;precise float v13178 = v5399;
    if (!v13159) {
    precise float v13161 = max(v12912,0.0010000000474974513); // F15198
    if (!qcm_rare1a_e_finite(v13161)) {r.issues=4u;return r;}
    if (v13161==0.0) {r.issues=8u;return r;}
    precise float v13162 = 1.000000e+00 / v13161; // F15199
    if (!qcm_rare1a_e_finite(v13162)) {r.issues=4u;return r;}
    if (v5397<=0.0) {r.issues=8u;return r;}
    precise float v13163 = log2(v5397); // F15200
    if (!qcm_rare1a_e_finite(v13163)) {r.issues=4u;return r;}
    if (v5398<=0.0) {r.issues=8u;return r;}
    precise float v13164 = log2(v5398); // F15201
    if (!qcm_rare1a_e_finite(v13164)) {r.issues=4u;return r;}
    if (v5399<=0.0) {r.issues=8u;return r;}
    precise float v13165 = log2(v5399); // F15202
    if (!qcm_rare1a_e_finite(v13165)) {r.issues=4u;return r;}
    precise float v13166 = v13163 * v13162; // F15203
    if (!qcm_rare1a_e_finite(v13166)) {r.issues=4u;return r;}
    precise float v13167 = v13164 * v13162; // F15204
    if (!qcm_rare1a_e_finite(v13167)) {r.issues=4u;return r;}
    precise float v13168 = v13165 * v13162; // F15205
    if (!qcm_rare1a_e_finite(v13168)) {r.issues=4u;return r;}
    precise float v13169 = exp2(v13166); // F15206
    if (!qcm_rare1a_e_finite(v13169)) {r.issues=4u;return r;}
    precise float v13170 = exp2(v13167); // F15207
    if (!qcm_rare1a_e_finite(v13170)) {r.issues=4u;return r;}
    precise float v13171 = exp2(v13168); // F15208
    if (!qcm_rare1a_e_finite(v13171)) {r.issues=4u;return r;}
    precise float v13172 = max(v13169,0.000000e+00); // F15209
    if (!qcm_rare1a_e_finite(v13172)) {r.issues=4u;return r;}
    precise float v13173 = max(v13170,0.000000e+00); // F15210
    if (!qcm_rare1a_e_finite(v13173)) {r.issues=4u;return r;}
    precise float v13174 = max(v13171,0.000000e+00); // F15211
    if (!qcm_rare1a_e_finite(v13174)) {r.issues=4u;return r;}
        v13176=v13172;v13177=v13173;v13178=v13174;
    }
    precise float v13179 = v13155 * v12785; // F15218
    if (!qcm_rare1a_e_finite(v13179)) {r.issues=4u;return r;}
    precise float v13180 = v13176 * v13179; // F15219
    if (!qcm_rare1a_e_finite(v13180)) {r.issues=4u;return r;}
    precise float v13181 = v13177 * v13179; // F15220
    if (!qcm_rare1a_e_finite(v13181)) {r.issues=4u;return r;}
    precise float v13182 = v13178 * v13179; // F15221
    if (!qcm_rare1a_e_finite(v13182)) {r.issues=4u;return r;}
    precise float v13183 = v13180 * v13153; // F15222
    if (!qcm_rare1a_e_finite(v13183)) {r.issues=4u;return r;}
    precise float v13184 = v13181 * v13153; // F15223
    if (!qcm_rare1a_e_finite(v13184)) {r.issues=4u;return r;}
    precise float v13185 = v13182 * v13153; // F15224
    if (!qcm_rare1a_e_finite(v13185)) {r.issues=4u;return r;}
    precise float v13186 = v13180 * v13154; // F15225
    if (!qcm_rare1a_e_finite(v13186)) {r.issues=4u;return r;}
    precise float v13187 = v13181 * v13154; // F15226
    if (!qcm_rare1a_e_finite(v13187)) {r.issues=4u;return r;}
    precise float v13188 = v13182 * v13154; // F15227
    if (!qcm_rare1a_e_finite(v13188)) {r.issues=4u;return r;}
    precise float v13189 = v13011 * v12793; // F15228
    if (!qcm_rare1a_e_finite(v13189)) {r.issues=4u;return r;}
    precise float v13190 = v13189 * v13028; // F15229
    if (!qcm_rare1a_e_finite(v13190)) {r.issues=4u;return r;}
    precise float v13191 = v13190 * v12859; // F15230
    if (!qcm_rare1a_e_finite(v13191)) {r.issues=4u;return r;}
    precise float v13192 = v13190 * v12859; // F15231
    if (!qcm_rare1a_e_finite(v13192)) {r.issues=4u;return r;}
    precise float v13193 = v13190 * v12859; // F15232
    if (!qcm_rare1a_e_finite(v13193)) {r.issues=4u;return r;}
    precise float v13194 = v13183 + v13191; // F15233
    if (!qcm_rare1a_e_finite(v13194)) {r.issues=4u;return r;}
    precise float v13195 = v13184 + v13192; // F15234
    if (!qcm_rare1a_e_finite(v13195)) {r.issues=4u;return r;}
    precise float v13196 = v13185 + v13193; // F15235
    if (!qcm_rare1a_e_finite(v13196)) {r.issues=4u;return r;}
    precise float v13197 = v13274 * v13028; // F15236
    if (!qcm_rare1a_e_finite(v13197)) {r.issues=4u;return r;}
    precise float v13198 = v13197 * v12966; // F15237
    if (!qcm_rare1a_e_finite(v13198)) {r.issues=4u;return r;}
    precise float v13199 = v13197 * v12967; // F15238
    if (!qcm_rare1a_e_finite(v13199)) {r.issues=4u;return r;}
    precise float v13200 = v13197 * v12968; // F15239
    if (!qcm_rare1a_e_finite(v13200)) {r.issues=4u;return r;}
    precise float v13201 = v10238 * v5965; // F15240
    if (!qcm_rare1a_e_finite(v13201)) {r.issues=4u;return r;}
    precise float v13202 = v13201 * v13198; // F15241
    if (!qcm_rare1a_e_finite(v13202)) {r.issues=4u;return r;}
    precise float v13203 = v10238 * v5966; // F15242
    if (!qcm_rare1a_e_finite(v13203)) {r.issues=4u;return r;}
    precise float v13204 = v13203 * v13199; // F15243
    if (!qcm_rare1a_e_finite(v13204)) {r.issues=4u;return r;}
    precise float v13205 = v10238 * v6752; // F15244
    if (!qcm_rare1a_e_finite(v13205)) {r.issues=4u;return r;}
    precise float v13206 = v13205 * v13200; // F15245
    if (!qcm_rare1a_e_finite(v13206)) {r.issues=4u;return r;}
    precise float v13207 = v13198 + v13025; // F15246
    if (!qcm_rare1a_e_finite(v13207)) {r.issues=4u;return r;}
    precise float v13208 = v13207 + v13202; // F15247
    if (!qcm_rare1a_e_finite(v13208)) {r.issues=4u;return r;}
    precise float v13209 = v13199 + v13026; // F15248
    if (!qcm_rare1a_e_finite(v13209)) {r.issues=4u;return r;}
    precise float v13210 = v13209 + v13204; // F15249
    if (!qcm_rare1a_e_finite(v13210)) {r.issues=4u;return r;}
    precise float v13211 = v13200 + v13027; // F15250
    if (!qcm_rare1a_e_finite(v13211)) {r.issues=4u;return r;}
    precise float v13212 = v13211 + v13206; // F15251
    if (!qcm_rare1a_e_finite(v13212)) {r.issues=4u;return r;}
    precise float v13213 = v13208 * v12793; // F15252
    if (!qcm_rare1a_e_finite(v13213)) {r.issues=4u;return r;}
    precise float v13214 = v13210 * v12793; // F15253
    if (!qcm_rare1a_e_finite(v13214)) {r.issues=4u;return r;}
    precise float v13215 = v13212 * v12793; // F15254
    if (!qcm_rare1a_e_finite(v13215)) {r.issues=4u;return r;}
    precise float v13216 = v13186 + v13213; // F15255
    if (!qcm_rare1a_e_finite(v13216)) {r.issues=4u;return r;}
    precise float v13217 = v13187 + v13214; // F15256
    if (!qcm_rare1a_e_finite(v13217)) {r.issues=4u;return r;}
    precise float v13218 = v13188 + v13215; // F15257
    if (!qcm_rare1a_e_finite(v13218)) {r.issues=4u;return r;}
    precise float v13219 = v10268 * v12769; // F15258
    if (!qcm_rare1a_e_finite(v13219)) {r.issues=4u;return r;}
    precise float v13220 = v10269 * v12770; // F15259
    if (!qcm_rare1a_e_finite(v13220)) {r.issues=4u;return r;}
    precise float v13221 = v10270 * v12771; // F15260
    if (!qcm_rare1a_e_finite(v13221)) {r.issues=4u;return r;}
    precise float v13222 = v13194 * v13219; // F15261
    if (!qcm_rare1a_e_finite(v13222)) {r.issues=4u;return r;}
    precise float v13223 = v13195 * v13220; // F15262
    if (!qcm_rare1a_e_finite(v13223)) {r.issues=4u;return r;}
    precise float v13224 = v13196 * v13221; // F15263
    if (!qcm_rare1a_e_finite(v13224)) {r.issues=4u;return r;}
    precise float v13225 = min(v13222,3.225500e+04); // F15264
    if (!qcm_rare1a_e_finite(v13225)) {r.issues=4u;return r;}
    precise float v13226 = min(v13223,3.225500e+04); // F15265
    if (!qcm_rare1a_e_finite(v13226)) {r.issues=4u;return r;}
    precise float v13227 = min(v13224,3.225500e+04); // F15266
    if (!qcm_rare1a_e_finite(v13227)) {r.issues=4u;return r;}
    precise float v13228 = v13216 * v13219; // F15267
    if (!qcm_rare1a_e_finite(v13228)) {r.issues=4u;return r;}
    precise float v13229 = v13217 * v13220; // F15268
    if (!qcm_rare1a_e_finite(v13229)) {r.issues=4u;return r;}
    precise float v13230 = v13218 * v13221; // F15269
    if (!qcm_rare1a_e_finite(v13230)) {r.issues=4u;return r;}
    precise float v13231 = min(v13228,3.225500e+04); // F15270
    if (!qcm_rare1a_e_finite(v13231)) {r.issues=4u;return r;}
    precise float v13232 = min(v13229,3.225500e+04); // F15271
    if (!qcm_rare1a_e_finite(v13232)) {r.issues=4u;return r;}
    precise float v13233 = min(v13230,3.225500e+04); // F15272
    if (!qcm_rare1a_e_finite(v13233)) {r.issues=4u;return r;}
    precise float v13234 = v13225 * v4015; // F15273
    if (!qcm_rare1a_e_finite(v13234)) {r.issues=4u;return r;}
    precise float v13235 = v13226 * v4015; // F15274
    if (!qcm_rare1a_e_finite(v13235)) {r.issues=4u;return r;}
    precise float v13236 = v13227 * v4015; // F15275
    if (!qcm_rare1a_e_finite(v13236)) {r.issues=4u;return r;}
    precise float v13237 = v13234 + v10231; // F15276
    if (!qcm_rare1a_e_finite(v13237)) {r.issues=4u;return r;}
    precise float v13238 = v13235 + v10232; // F15277
    if (!qcm_rare1a_e_finite(v13238)) {r.issues=4u;return r;}
    precise float v13239 = v13236 + v10233; // F15278
    if (!qcm_rare1a_e_finite(v13239)) {r.issues=4u;return r;}
    precise float v13240 = v13231 * v4015; // F15279
    if (!qcm_rare1a_e_finite(v13240)) {r.issues=4u;return r;}
    precise float v13241 = v13232 * v4015; // F15280
    if (!qcm_rare1a_e_finite(v13241)) {r.issues=4u;return r;}
    precise float v13242 = v13233 * v4015; // F15281
    if (!qcm_rare1a_e_finite(v13242)) {r.issues=4u;return r;}
    precise float v13243 = v13240 + v10228; // F15282
    if (!qcm_rare1a_e_finite(v13243)) {r.issues=4u;return r;}
    precise float v13244 = v13241 + v10229; // F15283
    if (!qcm_rare1a_e_finite(v13244)) {r.issues=4u;return r;}
    precise float v13245 = v13242 + v10230; // F15284
    if (!qcm_rare1a_e_finite(v13245)) {r.issues=4u;return r;}
    r.specular13337=float3(v13243, v13244, v13245);r.diffuse13340=float3(v13237, v13238, v13239);
    r.visibility13336=v12512;r.computed=1u;return r;
}