// requires: qcm_character_2e05_directional_runtime
// Own PS2e05 finite-source visibility and CLASS-bit0 terminal reference.
// Source reference used by the explicit light caller. Depends on the character,
// 2e05 surface/frame/wet/weather/directional-runtime libraries.
// No free terminal RGB, original visibility-texture readiness or native claim.
struct qcm_Character2e05VisibilityGeometry {
    float3 signed198; float inverse5520; qcm_CharacterNormal normal;
    uint context; uint issues;
};
// Same original light geometry producer, with its actual inverse retained.
// Future caller replaces its one old light_geometry call, rather than repeating it.
qcm_Character2e05VisibilityGeometry qcm_character_2e05_visibility_geometry(float3 n198, uint context, uint3 gate) {
    qcm_Character2e05VisibilityGeometry r = (qcm_Character2e05VisibilityGeometry)0;
    if (context==0u||gate.x!=1u||gate.y!=1u||(gate.z!=1u&&gate.z!=2u)) {
        r.issues=qcm_character_MISSING;r.normal.issues=r.issues;return r;
    }
    if (!qcm_character_finite3(n198)) {r.issues=qcm_character_NONFINITE;r.normal.issues=r.issues;return r;}
    precise float l5519 = dot(n198,n198);
    if (!qcm_character_finite(l5519)) {r.issues=qcm_character_NONFINITE;r.normal.issues=r.issues;return r;}
    if (l5519<=0.0) {r.issues=qcm_character_DOMAIN;r.normal.issues=r.issues;return r;}
    precise float inverse5520 = rsqrt(l5519);precise float3 unit5521 = inverse5520*n198;
    if (!qcm_character_finite(inverse5520)||!qcm_character_finite3(unit5521)) {
        r.issues=qcm_character_NONFINITE;r.normal.issues=r.issues;return r;
    }
    r.signed198=n198;r.inverse5520=inverse5520;
    r.normal=qcm_CharacterNormal_make(unit5521,1u,0u);r.context=context;return r;
}
struct qcm_Character2e05SelfVisibility {
    float scalar77;float scalar78;float3 normal232;uint context;uint computed;uint issues;
};
// Own F524..547. SELFVIS0 inputSig8 xyz and SELFVIS1/3 scalar inputs are
// independent endpoints. They are not mesh normal, UV0 xy, or light radiance.
qcm_Character2e05SelfVisibility qcm_character_2e05_self_visibility(float3 raw79, float raw78, float raw77, bool front_facing, uint context, uint3 gate0, uint3 gate1, uint3 gate3) {
    qcm_Character2e05SelfVisibility r = (qcm_Character2e05SelfVisibility)0;
    if (context==0u||gate0.x!=1u||gate0.y!=1u||(gate0.z!=1u&&gate0.z!=2u)
        ||gate1.x!=1u||gate1.y!=1u||(gate1.z!=1u&&gate1.z!=2u)
        ||gate3.x!=1u||gate3.y!=1u||(gate3.z!=1u&&gate3.z!=2u)) {
        r.issues=qcm_character_MISSING;return r;
    }
    if (!qcm_character_finite3(raw79)||!qcm_character_finite(raw78)||!qcm_character_finite(raw77)) {
        r.issues=qcm_character_NONFINITE;return r;
    }
    // F506 / %197 (the same original FrontFace sign endpoint).
    precise float v197 = select(front_facing, 1.0, -1.0);
    // F524..532 / %215..223. Preserve the explicit square/add order.
    precise float v215 = raw79.x*v197;precise float v216 = raw79.y*v197;precise float v217 = raw79.z*v197;
    precise float v218 = v215*v215;precise float v219 = v216*v216;precise float v220 = v219+v218;
    precise float v221 = v217*v217;precise float v222 = v220+v221;
    if (!qcm_character_finite(v215)||!qcm_character_finite(v216)||!qcm_character_finite(v217)
        ||!qcm_character_finite(v218)||!qcm_character_finite(v219)||!qcm_character_finite(v220)
        ||!qcm_character_finite(v221)||!qcm_character_finite(v222)) {
        r.issues=qcm_character_NONFINITE;return r;
    }
    if (v222<0.0) {r.issues=qcm_character_DOMAIN;return r;}
    precise float v223 = sqrt(v222);
    if (!qcm_character_finite(v223)) {r.issues=qcm_character_NONFINITE;return r;}
    precise float3 value232 = ((float3)(0.0)); // Only the original length==0 phi.
    if (v223!=0.0) {
        // F537..541 / %226..230: distinct original dot/Rsqrt, not 1/length223.
        precise float v226 = dot(float3(v215, v216, v217),float3(v215, v216, v217));
        if (!qcm_character_finite(v226)) {r.issues=qcm_character_NONFINITE;return r;}
        if (v226<=0.0) {r.issues=qcm_character_DOMAIN;return r;}
        precise float v227 = rsqrt(v226);
        precise float v228 = v227*v215;precise float v229 = v227*v216;precise float v230 = v227*v217;
        if (!qcm_character_finite(v227)||!qcm_character_finite(v228)
            ||!qcm_character_finite(v229)||!qcm_character_finite(v230)) {
            r.issues=qcm_character_NONFINITE;return r;
        }
        value232=float3(v228, v229, v230);
    }
    r.scalar77=raw77;r.scalar78=raw78;r.normal232=value232;
    r.context=context;r.computed=1u;return r;
}
struct qcm_Character2e05Visibility {
    float horizon5694;float polynomial5710;float3 direction5726;
    uint context;uint computed;uint issues;
};
qcm_Character2e05Visibility qcm_Character2e05Visibility_make(float horizon5694, float polynomial5710, float3 direction5726, uint context, uint computed, uint issues) { qcm_Character2e05Visibility result_struct = {horizon5694, polynomial5710, direction5726, context, computed, issues}; return result_struct; }
qcm_Character2e05Visibility qcm_character_2e05_visibility_failure(uint i) {
    qcm_Character2e05Visibility r = (qcm_Character2e05Visibility)0;r.issues=i;return r;
}
// Own F6663..6846. Supported source branch is finite scene42.y<1.
// t47/t48 packed per-sample loads remain explicitly unsupported at their request.
// The mandatory geometry/SELFVIS/division/polynomial still executes on this branch.
qcm_Character2e05Visibility qcm_character_2e05_visibility(qcm_Character2e05VisibilityGeometry geometry, qcm_Character2e05SelfVisibility selfvis, float scene42_y, uint3 gate) {
    if (geometry.normal.computed!=1u||geometry.normal.issues!=0u||geometry.issues!=0u
        ||selfvis.computed!=1u||selfvis.issues!=0u||geometry.context==0u
        ||selfvis.context!=geometry.context||gate.x!=1u||gate.y!=1u||(gate.z!=1u&&gate.z!=2u)) {
        return qcm_character_2e05_visibility_failure(geometry.issues|selfvis.issues|qcm_character_MISSING);
    }
    precise float3 unit5521 = geometry.normal.value;
    // F6663..6667 / %5561..5565: do not replace mandatory dot/multiply with constants.
    precise float v5561 = dot(unit5521,((float3)(0.0)));precise float v5562 = v5561+2.0;
    precise float v5563 = geometry.inverse5520*geometry.signed198.x;
    precise float v5564 = geometry.inverse5520*geometry.signed198.y;
    precise float v5565 = geometry.inverse5520*geometry.signed198.z;
    if (!qcm_character_finite(scene42_y)||!qcm_character_finite(v5561)||!qcm_character_finite(v5562)
        ||!qcm_character_finite(v5563)||!qcm_character_finite(v5564)||!qcm_character_finite(v5565)) {
        return qcm_character_2e05_visibility_failure(qcm_character_NONFINITE);
    }
    // F6670..6671: this return is at the first original packed t47 request.
    if (!(scene42_y<1.0)) {return qcm_character_2e05_visibility_failure(qcm_character_UNSUPPORTED);}
    // F6752..6756 and F6789..6791: original inactive-source phis, not input defaults.
    precise float v5638 = 1.0;precise float v5639 = 0.0;precise float v5640 = 0.0;precise float v5641 = 0.0;precise float v5642 = 0.0;
    precise float v5671 = 0.0;precise float v5672 = 0.0;precise float v5673 = 0.0;
    // F6792..6803 / %5674..5685.
    precise float v5674 = 1.0-selfvis.scalar77;precise float v5675 = v5674*2.0;
    precise float v5676 = selfvis.scalar77*selfvis.scalar77;precise float v5677 = 1.0-v5676;
    precise float v5678 = v5675*selfvis.scalar78;precise float v5679 = v5677*selfvis.scalar78;
    precise float v5680 = selfvis.normal232.x*v5679;precise float v5681 = selfvis.normal232.y*v5679;
    precise float v5682 = selfvis.normal232.z*v5679;
    precise float v5683 = dot(float3(v5680, v5681, v5682),unit5521);
    precise float v5684 = clamp(v5683,0.0,1.0);precise float v5685 = min(v5638,v5684);
    // F6804..6814 / %5686..5696.
    precise float v5686 = v5562-v5678;precise float v5687 = v5563-v5680;
    precise float v5688 = v5564-v5681;precise float v5689 = v5565-v5682;
    precise float v5690 = v5686+v5639;precise float v5691 = v5687+v5640;
    precise float v5692 = v5688+v5641;precise float v5693 = v5689+v5642;
    precise float v5694 = 1.0-v5685;precise float v5695 = 2.0-v5638;precise float v5696 = v5695-v5684;
    if (!qcm_character_finite(v5674)||!qcm_character_finite(v5675)||!qcm_character_finite(v5676)
        ||!qcm_character_finite(v5677)||!qcm_character_finite(v5678)||!qcm_character_finite(v5679)
        ||!qcm_character_finite(v5680)||!qcm_character_finite(v5681)||!qcm_character_finite(v5682)
        ||!qcm_character_finite(v5683)||!qcm_character_finite(v5684)||!qcm_character_finite(v5685)
        ||!qcm_character_finite(v5686)||!qcm_character_finite(v5687)||!qcm_character_finite(v5688)
        ||!qcm_character_finite(v5689)||!qcm_character_finite(v5690)||!qcm_character_finite(v5691)
        ||!qcm_character_finite(v5692)||!qcm_character_finite(v5693)||!qcm_character_finite(v5694)
        ||!qcm_character_finite(v5695)||!qcm_character_finite(v5696)) {
        return qcm_character_2e05_visibility_failure(qcm_character_NONFINITE);
    }
    if (v5696==0.0) {return qcm_character_2e05_visibility_failure(qcm_character_DOMAIN);}
    // F6815..6846 / %5697..5728. The original denominator is never regularized.
    precise float v5697 = v5694/v5696;precise float v5698 = clamp(v5697,0.0,1.0);
    precise float v5699 = v5698*v5690;precise float v5700 = v5698*v5691;
    precise float v5701 = v5698*v5692;precise float v5702 = v5698*v5693;
    precise float v5703 = v5562-v5699;precise float v5704 = v5563-v5700;
    precise float v5705 = v5564-v5701;precise float v5706 = v5565-v5702;
    precise float v5707 = dot(unit5521,float3(v5704, v5705, v5706));
    precise float v5708 = v5703*2.0;precise float v5709 = v5707*3.0;precise float v5710 = v5708-v5709;
    precise float v5711 = v5707*6.0;precise float v5712 = v5703*3.0;precise float v5713 = v5711-v5712;
    precise float v5714 = v5713*unit5521.x;precise float v5715 = v5713*unit5521.y;precise float v5716 = v5713*unit5521.z;
    precise float v5717 = v5707*unit5521.x;precise float v5718 = v5707*unit5521.y;precise float v5719 = v5707*unit5521.z;
    precise float v5720 = v5704-v5717;precise float v5721 = v5705-v5718;precise float v5722 = v5706-v5719;
    precise float v5723 = v5720*1.5;precise float v5724 = v5721*1.5;precise float v5725 = v5722*1.5;
    precise float v5726 = v5714+v5723;precise float v5727 = v5715+v5724;precise float v5728 = v5716+v5725;
    if (!qcm_character_finite(v5697)||!qcm_character_finite(v5698)||!qcm_character_finite(v5699)
        ||!qcm_character_finite(v5700)||!qcm_character_finite(v5701)||!qcm_character_finite(v5702)
        ||!qcm_character_finite(v5703)||!qcm_character_finite(v5704)||!qcm_character_finite(v5705)
        ||!qcm_character_finite(v5706)||!qcm_character_finite(v5707)||!qcm_character_finite(v5708)
        ||!qcm_character_finite(v5709)||!qcm_character_finite(v5710)||!qcm_character_finite(v5711)
        ||!qcm_character_finite(v5712)||!qcm_character_finite(v5713)||!qcm_character_finite(v5714)
        ||!qcm_character_finite(v5715)||!qcm_character_finite(v5716)||!qcm_character_finite(v5717)
        ||!qcm_character_finite(v5718)||!qcm_character_finite(v5719)||!qcm_character_finite(v5720)
        ||!qcm_character_finite(v5721)||!qcm_character_finite(v5722)||!qcm_character_finite(v5723)
        ||!qcm_character_finite(v5724)||!qcm_character_finite(v5725)||!qcm_character_finite(v5726)
        ||!qcm_character_finite(v5727)||!qcm_character_finite(v5728)) {
        return qcm_character_2e05_visibility_failure(qcm_character_NONFINITE);
    }
    return qcm_Character2e05Visibility_make(v5694,v5710,float3(v5726, v5727, v5728),geometry.context,1u,0u);
}
struct qcm_Character2e05SpecialPrefix {
    float value2959;float selector2960;float control2961;float remainder1981;
    uint context;uint computed;uint issues;
};
// Explicit original no-extra-layer predecessor %2156. The current first/prefix
// producer is reused. No dynamic remap list is truncated or replaced by input RGB.
qcm_Character2e05SpecialPrefix qcm_character_2e05_special_first_prefix(qcm_Character2e05First first, qcm_Character2e05PrefixScalars prefix, uint prefix40_y1911, uint context, uint3 gate) {
    qcm_Character2e05SpecialPrefix r = (qcm_Character2e05SpecialPrefix)0;
    if (first.computed!=1u||first.issues!=0u||prefix.issues!=0u||context==0u
        ||gate.x!=1u||gate.y!=1u||(gate.z!=1u&&gate.z!=2u)) {
        r.issues=first.issues|prefix.issues|qcm_character_MISSING;return r;
    }
    // F2493..2495: only the actual no-descriptor-source predecessor is implemented.
    if ((prefix40_y1911&1u)!=0u) {r.issues=qcm_character_UNSUPPORTED;return r;}
    if (!qcm_character_finite(first.luma1843)||!qcm_character_finite(prefix.value1980)
        ||!qcm_character_finite(prefix.selector1990)||!qcm_character_finite(prefix.remainder1981)) {
        r.issues=qcm_character_NONFINITE;return r;
    }
    // F2539 + F3727..3729: first-layer carry phis, not final RGB/free strength.
    r.value2959=prefix.value1980;r.selector2960=prefix.selector1990;
    r.control2961=first.luma1843;r.remainder1981=prefix.remainder1981;
    r.context=context;r.computed=1u;return r;
}
struct qcm_Character2e05SpecialScene {
    float3 scene23_yzw;float3 scene24_yzw;float scene25_y;
    uint prefix40_x10416;uint context;uint3 gate;uint3 prefix_reload_gate;
};
qcm_Character2e05SpecialScene qcm_Character2e05SpecialScene_make(float3 scene23_yzw, float3 scene24_yzw, float scene25_y, uint prefix40_x10416, uint context, uint3 gate, uint3 prefix_reload_gate) { qcm_Character2e05SpecialScene result_struct = {scene23_yzw, scene24_yzw, scene25_y, prefix40_x10416, context, gate, prefix_reload_gate}; return result_struct; }

// Complete terminal; ordinary-path original expressions remain byte-identical.
qcm_Character2e05OrdinaryOutput qcm_character_2e05_terminal_output(qcm_Character2e05LightingPair pair, qcm_Character2e05Wet wet, qcm_Character2e05First first, float entity10373, uint scene71_x, uint derived3056, uint prefix40_z, uint3 gate, qcm_Character2e05Aux auxiliary, qcm_Character2e05LightPrelude pre, qcm_Character2e05Visibility visibility, qcm_Character2e05SpecialPrefix prefix, qcm_Character2e05SpecialScene scene) {
    if (pair.computed!=1u||pair.issues!=0u||wet.computed!=1u||wet.issues!=0u||first.computed!=1u||first.issues!=0u
        ||gate.x!=1u||gate.y!=1u||(gate.z!=1u&&gate.z!=2u)||pair.context==0u) {
        return qcm_character_2e05_output_failure(pair.issues|wet.issues|first.issues|qcm_character_MISSING);
    }
    if (scene71_x!=0u) {return qcm_character_2e05_output_failure(qcm_character_UNSUPPORTED);}
    if (!qcm_character_finite(entity10373)||!qcm_character_finite(first.coverage1846)||!qcm_character_finite3(wet.cd4818)
        ||!qcm_character_finite3(pair.main)||!qcm_character_finite3(pair.independent)) {return qcm_character_2e05_output_failure(qcm_character_NONFINITE);}

    // F11989 / %10366
    precise float v10366 = pair.main.r;
    // F11990 / %10367
    precise float v10367 = pair.main.g;
    // F11991 / %10368
    precise float v10368 = pair.main.b;
    // F11992 / %10369
    precise float v10369 = pair.independent.r;
    // F11993 / %10370
    precise float v10370 = pair.independent.g;
    // F11994 / %10371
    precise float v10371 = pair.independent.b;
    // F11996 / %10373
    precise float v10373 = entity10373;
    // F5867 / %4818
    precise float v4818 = wet.cd4818.r;
    // F5868 / %4819
    precise float v4819 = wet.cd4818.g;
    // F5869 / %4820
    precise float v4820 = wet.cd4818.b;
    // F11997 / %10374
    precise float v10374 = v10373 * v10369;
    if (!qcm_character_finite(v10374)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F11998 / %10375
    precise float v10375 = v10373 * v10370;
    if (!qcm_character_finite(v10375)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F11999 / %10376
    precise float v10376 = v10373 * v10371;
    if (!qcm_character_finite(v10376)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12000 / %10377
    precise float v10377 = v10373 * v10367;
    if (!qcm_character_finite(v10377)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12001 / %10378
    precise float v10378 = v10373 * v10368;
    if (!qcm_character_finite(v10378)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    if (v4818 < 0.0) { return qcm_character_2e05_output_failure(qcm_character_DOMAIN); }
    // F12002 / %10379
    precise float v10379 = sqrt(v4818);
    if (!qcm_character_finite(v10379)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    if (v4819 < 0.0) { return qcm_character_2e05_output_failure(qcm_character_DOMAIN); }
    // F12003 / %10380
    precise float v10380 = sqrt(v4819);
    if (!qcm_character_finite(v10380)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    if (v4820 < 0.0) { return qcm_character_2e05_output_failure(qcm_character_DOMAIN); }
    // F12004 / %10381
    precise float v10381 = sqrt(v4820);
    if (!qcm_character_finite(v10381)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12005 / %10382
    precise float v10382 = v10374 * v10379;
    if (!qcm_character_finite(v10382)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12006 / %10383
    precise float v10383 = v10375 * v10380;
    if (!qcm_character_finite(v10383)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12007 / %10384
    precise float v10384 = v10381 * v10376;
    if (!qcm_character_finite(v10384)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F6925 / %5797 and F12008: exact original class selection, not a UI bypass.
    bool v5797 = (derived3056&1u)!=0u;
    precise float v10433 = v10382;precise float v10434 = v10383;precise float v10435 = v10384;
    if (v5797) {
        if (pre.computed!=1u||pre.view_computed!=1u||pre.issues!=0u||pre.context!=pair.context
            ||visibility.computed!=1u||visibility.issues!=0u||visibility.context!=pair.context
            ||prefix.computed!=1u||prefix.issues!=0u||prefix.context!=pair.context
            ||scene.context!=pair.context||scene.gate.x!=1u||scene.gate.y!=1u
            ||(scene.gate.z!=1u&&scene.gate.z!=2u)
            ||scene.prefix_reload_gate.x!=1u||scene.prefix_reload_gate.y!=1u
            ||(scene.prefix_reload_gate.z!=1u&&scene.prefix_reload_gate.z!=2u)) {
            return qcm_character_2e05_output_failure(pre.issues|visibility.issues|prefix.issues|qcm_character_MISSING);
        }
        if (!qcm_character_finite3(scene.scene23_yzw)||!qcm_character_finite3(scene.scene24_yzw)
            ||!qcm_character_finite(scene.scene25_y)||!qcm_character_finite(pair.minimum9287)
            ||!qcm_character_finite(pre.nv5800)||!qcm_character_finite(visibility.horizon5694)
            ||!qcm_character_finite(prefix.value2959)||!qcm_character_finite(prefix.remainder1981)
            ||!qcm_character_finite(prefix.control2961)||!qcm_character_finite(prefix.selector2960)) {
            return qcm_character_2e05_output_failure(qcm_character_NONFINITE);
        }
        // F12011 / %10386
        precise float v10386 = v10376+prefix.value2959;
        // F12013..12021 / %10388..10396: own scene24.w/prefix remainder/minimum.
        precise float v10388 = scene.scene24_yzw.z;
        precise float v10389 = v10388*prefix.remainder1981;
        precise float v10390 = 1.0-pair.minimum9287;
        precise float v10391 = clamp(v10390,0.0,1.0);
        precise float v10392 = v10389*v10391;
        precise float v10393 = v10386+v10392;
        precise float v10394 = v10393*prefix.control2961;
        precise float v10395 = 1.0-prefix.control2961;
        precise float v10396 = clamp(v10395,0.0,1.0);
        // F12023..12039 / %10398..10414.
        precise float v10398 = scene.scene23_yzw.z;
        precise float v10399 = v10398*v10396;
        precise float v10400 = 1.0-pre.nv5800;
        precise float v10401 = scene.scene24_yzw.x;
        precise float v10402 = v10401*v10400;
        precise float v10403 = scene.scene24_yzw.y;
        precise float v10404 = v10403*visibility.horizon5694;
        precise float v10405 = v10383+v10382;
        precise float v10406 = scene.scene23_yzw.x;
        precise float v10407 = asfloat(0x80000000u)-v10402;
        precise float v10408 = v10407-v10404;
        precise float v10409 = v10408-v10406;
        precise float v10410 = v10409+v10399;
        precise float v10411 = v10410+v10394;
        precise float v10412 = scene.scene23_yzw.y;
        precise float v10413 = v10411*v10412;
        precise float v10414 = max(v10413,0.0);
        // F12040..12056 / %10416..10422. Independent original t42+40 lane0 reload.
        uint v10416 = scene.prefix40_x10416;
        uint v10417 = v10416>>7u;uint v10418 = v10417&7u;
        precise float v10422 = prefix.selector2960;
        switch (v10418) {
            case 1u: {v10422=1.0; break; }
            case 2u: {v10422=0.0; break; }
            default: { break; }
        }
        // F12058..12065 / %10424..10431. Preserve add(-1) and add(1).
        precise float v10424 = scene.scene25_y;
        precise float v10425 = v10414-v10424;
        precise float v10426 = v10425*10.0;
        precise float v10427 = clamp(v10426,0.0,1.0);
        precise float v10428 = v10422+(-1.0);
        precise float v10429 = v10427*v10428;
        precise float v10430 = v10429+1.0;
        precise float v10431 = v10430*v10414;
        if (!qcm_character_finite(v10386)||!qcm_character_finite(v10389)||!qcm_character_finite(v10390)
            ||!qcm_character_finite(v10391)||!qcm_character_finite(v10392)||!qcm_character_finite(v10393)
            ||!qcm_character_finite(v10394)||!qcm_character_finite(v10395)||!qcm_character_finite(v10396)
            ||!qcm_character_finite(v10399)||!qcm_character_finite(v10400)||!qcm_character_finite(v10402)
            ||!qcm_character_finite(v10404)||!qcm_character_finite(v10405)||!qcm_character_finite(v10407)
            ||!qcm_character_finite(v10408)||!qcm_character_finite(v10409)||!qcm_character_finite(v10410)
            ||!qcm_character_finite(v10411)||!qcm_character_finite(v10413)||!qcm_character_finite(v10414)
            ||!qcm_character_finite(v10422)||!qcm_character_finite(v10425)||!qcm_character_finite(v10426)
            ||!qcm_character_finite(v10427)||!qcm_character_finite(v10428)||!qcm_character_finite(v10429)
            ||!qcm_character_finite(v10430)||!qcm_character_finite(v10431)) {
            return qcm_character_2e05_output_failure(qcm_character_NONFINITE);
        }
        // F12069..12071 / %10433..10435: exact selected terminal phis.
        v10433=v10405;v10434=v10431;v10435=v10430;
    }
    // F12072 / %10436
    precise float v10436 = v10367 + v10366;
    if (!qcm_character_finite(v10436)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12073 / %10437
    precise float v10437 = select(v5797, v10436, v10366);
    if (!qcm_character_finite(v10437)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12074 / %10438
    precise float v10438 = v10437 * v10373;
    if (!qcm_character_finite(v10438)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12075 / %10439
    precise float v10439 = select(v5797, 0.000000e+00, v10377);
    if (!qcm_character_finite(v10439)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12076 / %10440
    precise float v10440 = select(v5797, 0.000000e+00, v10378);
    if (!qcm_character_finite(v10440)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12077 / %10441
    precise float v10441 = min(v10433,3.225500e+04);
    if (!qcm_character_finite(v10441)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12078 / %10442
    precise float v10442 = min(v10434,3.225500e+04);
    if (!qcm_character_finite(v10442)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12079 / %10443
    precise float v10443 = min(v10435,3.225500e+04);
    if (!qcm_character_finite(v10443)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12080 / %10444
    precise float v10444 = min(v10438,3.225500e+04);
    if (!qcm_character_finite(v10444)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12081 / %10445
    precise float v10445 = min(v10439,3.225500e+04);
    if (!qcm_character_finite(v10445)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12082 / %10446
    precise float v10446 = min(v10440,3.225500e+04);
    if (!qcm_character_finite(v10446)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F6885 / %5767
    bool v5767 = first.coverage1846>=1.0;
    // mark5782 derives from the AUX/MFP producer5768, not Cd or fileflag.
    if (auxiliary.computed!=1u||auxiliary.issues!=0u||auxiliary.context!=pair.context) {return qcm_character_2e05_output_failure(qcm_character_MISSING);}
    if (auxiliary.mark5782!=0u&&auxiliary.mark5782!=128u) {return qcm_character_2e05_output_failure(qcm_character_UNSUPPORTED);}
    bool branch10449 = ((derived3056&128u)|auxiliary.mark5782)==0u;
    precise float3 target0 = float3(v10444, v10445, v10446);
    if (branch10449) {
    // F12089 / %10451
    precise float v10451 = v10441 * v10379;
    if (!qcm_character_finite(v10451)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12090 / %10452
    precise float v10452 = v10442 * v10380;
    if (!qcm_character_finite(v10452)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12091 / %10453
    precise float v10453 = v10443 * v10381;
    if (!qcm_character_finite(v10453)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12092 / %10454
    precise float v10454 = v10444 + v10451;
    if (!qcm_character_finite(v10454)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12093 / %10455
    precise float v10455 = v10445 + v10452;
    if (!qcm_character_finite(v10455)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12094 / %10456
    precise float v10456 = v10446 + v10453;
    if (!qcm_character_finite(v10456)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
        target0=float3(v10454, v10455, v10456);
    }
    // F12101..12102 / %10461..10462: special G/B select is AFTER 128-clear composition.
    precise float v10461 = select(v5797, v10442, target0.g);
    precise float v10462 = select(v5797, v10443, target0.b);
    target0=float3(target0.r, v10461, v10462);
    precise float3 target1 = select(v5767, ((float3)(0.0)), float3(v10441, v10442, v10443));
    precise float3 gated0 = select((prefix40_z&8192u)!=0u, ((float3)(0.0)), target0);
    return qcm_Character2e05OrdinaryOutput_make(gated0,target1,pair.context,1u,0u);
}