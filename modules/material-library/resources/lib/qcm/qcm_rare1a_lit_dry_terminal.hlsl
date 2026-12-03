// Complete value records and forward-used function declarations.

qcm_Rare1aLTerminal qcm_rare1a_l_terminal_dry(qcm_Rare1aLTerminalScene scene, qcm_Rare1aLLate late, qcm_Rare1aFGeometry geometry, float clip_reciprocal_w132, qcm_Rare1aEGate geometry_gate, qcm_Rare1aLAssets assets, Texture3D<float4> t97, SamplerState s5);
// UNREGISTERED bounded Own1a dry terminal; no new material formula.
// requires: qcm_rare1a_late_terminal
// Exact original clone except private name, resource signature and explicit unsupported t96 request.
qcm_Rare1aLTerminal qcm_rare1a_l_terminal_dry(qcm_Rare1aLTerminalScene scene, qcm_Rare1aLLate late, qcm_Rare1aFGeometry geometry, float clip_reciprocal_w132, qcm_Rare1aEGate geometry_gate, qcm_Rare1aLAssets assets, Texture3D<float4> t97, SamplerState s5) {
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
    // The successful first/p_class/dry_plan source domain proves v15981=false.
    // Preserve the exact request point; an out-of-domain request has no bound t96.
    if (v18414) { r.issues=16u;return r; }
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