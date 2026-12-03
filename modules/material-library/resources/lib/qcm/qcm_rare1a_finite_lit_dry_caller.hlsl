// Complete value records and forward-used function declarations.
struct qcm_Rare1aLitComputed {
    qcm_Rare1aFChain first;
    qcm_Rare1aPDryFinal dry;
    qcm_Rare1aPDryPlan dry_plan;
    qcm_Rare1aRoughness roughness;
    qcm_Rare1aSH sh;
    qcm_Rare1aSHPlan sh_plan;
    qcm_Rare1aVPrelude visibility;
    qcm_Rare1aMDistribution middle;
};
qcm_Rare1aLitComputed qcm_Rare1aLitComputed_make(qcm_Rare1aFChain first, qcm_Rare1aPDryFinal dry, qcm_Rare1aPDryPlan dry_plan, qcm_Rare1aRoughness roughness, qcm_Rare1aSH sh, qcm_Rare1aSHPlan sh_plan, qcm_Rare1aVPrelude visibility, qcm_Rare1aMDistribution middle);
qcm_Rare1aLTerminal qcm_rare1a_lit_finite_chain_dry(qcm_Rare1aLitComputed packets, qcm_Rare1aMainScene main_scene, qcm_Rare1aMainRecord main_record, qcm_Rare1aLLocalScene local_scene, qcm_Rare1aLLateScene late_scene, qcm_Rare1aLTerminalScene terminal_scene, qcm_Rare1aLAssets assets, qcm_Rare1aEGate energy_gate, qcm_Rare1aEGate film_gate, qcm_Rare1aEGate s3_gate, float actual_depth131, float actual_clip_w132, qcm_Rare1aEGate input_gate, Texture2D<float4> t31, Texture2D<float4> t32, Texture2DArray<float4> t46, Texture3D<float4> t43, Texture3D<float4> t42, Texture3D<float4> t97, SamplerState s3, SamplerState s5);
// UNREGISTERED Own1a finite terminal caller; whole ordinary Lit/display consumer pending.
// requires: qcm_rare1a_lit_dry_terminal
// Source-original functions and their guards remain in immutable main35/late42.
// These packets come from the current entry's actual calls, never material UI.

qcm_Rare1aLitComputed qcm_Rare1aLitComputed_make(qcm_Rare1aFChain first, qcm_Rare1aPDryFinal dry, qcm_Rare1aPDryPlan dry_plan, qcm_Rare1aRoughness roughness, qcm_Rare1aSH sh, qcm_Rare1aSHPlan sh_plan, qcm_Rare1aVPrelude visibility, qcm_Rare1aMDistribution middle) { qcm_Rare1aLitComputed result_struct = {first, dry, dry_plan, roughness, sh, sh_plan, visibility, middle}; return result_struct; }
// Call once after m_distribution and the existing mandatory coarse pair.
// Original scene/runtime rows are separately qualified raw primitives.
// Real texture handles and actual producer facts are required; no placeholder success.
// actual_depth131 / actual_clip_w132 are same-invocation fragment builtins,
// not authored values or normalized distance. input_gate qualifies that origin1 adapter.
qcm_Rare1aLTerminal qcm_rare1a_lit_finite_chain_dry(qcm_Rare1aLitComputed packets, qcm_Rare1aMainScene main_scene, qcm_Rare1aMainRecord main_record, qcm_Rare1aLLocalScene local_scene, qcm_Rare1aLLateScene late_scene, qcm_Rare1aLTerminalScene terminal_scene, qcm_Rare1aLAssets assets, qcm_Rare1aEGate energy_gate, qcm_Rare1aEGate film_gate, qcm_Rare1aEGate s3_gate, float actual_depth131, float actual_clip_w132, qcm_Rare1aEGate input_gate, Texture2D<float4> t31, Texture2D<float4> t32, Texture2DArray<float4> t46, Texture3D<float4> t43, Texture3D<float4> t42, Texture3D<float4> t97, SamplerState s3, SamplerState s5) {
    // Override only duplicate geometry transport with the real invocation source.
    // No scene primitive, gate check, computed value, issue or formula is fabricated.
    qcm_Rare1aLLateScene scene = late_scene;
    scene.depth131=actual_depth131;
    scene.clip_reciprocal_w132=actual_clip_w132;
    scene.geometry_gate=input_gate;
    qcm_Rare1aMain main_result = qcm_rare1a_main_direct(main_scene,main_record,
        packets.dry,packets.dry_plan,packets.first.geometry,packets.roughness,
        packets.sh,packets.visibility,packets.middle,packets.first,
        t31,t32,s3,energy_gate,film_gate,s3_gate);
    qcm_Rare1aLLocal local_result = qcm_rare1a_l_local_empty(local_scene,main_result);
    qcm_Rare1aLPrelude prelude = qcm_rare1a_l_prelude(scene,local_result,packets.first,
        packets.dry,packets.dry_plan,packets.sh,packets.sh_plan,packets.middle,main_result);
    qcm_Rare1aLVolume volume = qcm_rare1a_l_volume(scene,prelude,assets,packets.first.geometry,t46,t43,t42,s3,s5);
    qcm_Rare1aLLate colour = qcm_rare1a_l_colour(scene,prelude,volume,packets.first.geometry,packets.sh,packets.first);
    return qcm_rare1a_l_terminal_dry(terminal_scene,colour,packets.first.geometry,
        actual_clip_w132,input_gate,assets,t97,s5);
}