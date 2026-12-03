// Complete value records and forward-used function declarations.
struct qcm_Rare1aFRaw { uint4 r8; uint4 prefix36; uint4 prefix77; uint layer[51]; uint layer_count; qcm_Rare1aEGate gate; };
struct qcm_Rare1aFPrimitive { uint4 packed225; uint control211; uint select208; uint subindex197;
    bool enabled232; bool simple239; float ramp245; float reciprocal251; uint computed; uint issues; };
struct qcm_Rare1aFUV { float2 uv1615; float3 emission_coeff1150; float3 color_tint1174; uint computed; uint issues; };
struct qcm_Rare1aFColor { float3 c2157; float s2160; float luminance2161; float scalar2165; uint computed; uint issues; };
struct qcm_Rare1aFNormal { float2 xy2248; float g2247; float scalar2250; uint computed; uint issues; };
struct qcm_Rare1aFFirst { qcm_Rare1aPFirstLayer first; float2 xy2816; float noise850[4];float3 loop_c2818;float3 loop_e2824;float weight2834;float scalar2843;float3 color_side2830;float side_thickness2837;float amount_scale2839;float extinction2982;uint material_word2846;float prior_coverage2847; uint computed; uint issues; };
struct qcm_Rare1aFPacket { qcm_Rare1aFFirst first; qcm_Rare1aPFirstNormal normal; qcm_Rare1aPostLayer post; qcm_Rare1aPResponse response; uint computed; uint issues; };
struct qcm_Rare1aFDecode {float v1767;float v1771;float v1775;float v1777;float v1782;float v1786;float v1790;float v1792;float v1797;float v1799;float v1803;float v1808;float v1811;float v1821;float v1833;float v1837;float v1839;float v1858;float v1861;float v1864;float v1870;float v1875;float v1877;float v1882;float v1888;float v1894;float v1897;float v1900;uint computed;uint issues;};
struct qcm_Rare1aFColorSide { float3 value2312;uint computed;uint issues; };
struct qcm_Rare1aFNoisePlan { int3 coord;uint computed;uint issues; };
struct qcm_Rare1aFWeight { float value;uint computed;uint issues; };
struct qcm_Rare1aFGeometry {
    float2 screen151;float3 position323;float3 raw_front253;float3 bitangent265;
    float3 selfvis_direction287;float sh_magnitude269;float3 negative_view895;float3 positive_view894;float nv900;float front252;uint computed;uint issues;
};
qcm_Rare1aFRaw qcm_Rare1aFRaw_make(uint4 r8, uint4 prefix36, uint4 prefix77, uint layer[51], uint layer_count, qcm_Rare1aEGate gate);
qcm_Rare1aFPrimitive qcm_rare1a_f_primitive(uint4 packed225, uint control211, uint select208, uint subindex197, qcm_Rare1aEGate gate);
qcm_Rare1aFUV qcm_rare1a_f_uv(qcm_Rare1aFRaw raw, qcm_Rare1aFPrimitive primitive, float2 uv119, float time504w, float scene30x, uint scope_flags1092, uint scope_frame1196, qcm_Rare1aEGate primitive_gate);
qcm_Rare1aFDecode qcm_rare1a_f_decode(qcm_Rare1aFRaw raw);
qcm_Rare1aFColorSide qcm_rare1a_f_color_side(qcm_Rare1aFColor color, qcm_Rare1aFDecode decoded);
qcm_Rare1aSide qcm_rare1a_f_side(uint4 words0, uint4 words1, uint4 words2, float4 sampled, qcm_Rare1aFDecode decoded);
qcm_Rare1aFColor qcm_rare1a_f_color(qcm_Rare1aFRaw raw, qcm_Rare1aFDecode decoded, qcm_Rare1aFUV uv, float4 c2022, qcm_Rare1aEGate gate);
qcm_Rare1aFNormal qcm_rare1a_f_normal(qcm_Rare1aFRaw raw, float4 n2195, qcm_Rare1aEGate gate);
qcm_Rare1aFFirst qcm_rare1a_f_finish(qcm_Rare1aFRaw raw, qcm_Rare1aFPrimitive primitive, qcm_Rare1aFUV uv, qcm_Rare1aFColor color, qcm_Rare1aFNormal normal, qcm_Rare1aSide side, qcm_Rare1aFColorSide color_side, qcm_Rare1aBeer beer, float weight1747, float r5_sample, float scene23x, float noise850[4], qcm_Rare1aEGate sample_gate);
qcm_Rare1aFNoisePlan qcm_rare1a_f_noise_plan(float2 screen151, float scene39z, uint k831, qcm_Rare1aEGate gate);
int3 qcm_rare1a_f_load_coord(qcm_Rare1aFNoisePlan plan, uint3 extent);
qcm_Rare1aFWeight qcm_rare1a_f_weight(float r81r, float color121, float r74r, uint flags, qcm_Rare1aEGate sample_gate);
qcm_Rare1aFGeometry qcm_rare1a_f_geometry(float2 screen129, float clip_reciprocal_w132, float camera9x, float2 camera8zw, float3 scene134, float3 scene135, float3 scene136, float3 raw_normal116, float4 raw_tangent112, float3 selfvis97, float sh_red108, bool front_facing, qcm_Rare1aEGate gate);
qcm_Rare1aFGeometry qcm_rare1a_f_loop_view(qcm_Rare1aFGeometry geometry);
qcm_Rare1aPFirstNormal qcm_rare1a_f_world_normal(float2 xy2816, qcm_Rare1aFGeometry geometry, float4 raw_tangent112, uint raw_r8y, qcm_Rare1aEGate geometry_gate, qcm_Rare1aEGate local_normal_gate, qcm_Rare1aEGate raw_gate);
// requires: qcm_rare1a_energy_transport, qcm_rare1a_side_beer, qcm_rare1a_post_layer
// Private bounded Own1a actual38 first-layer source/real-sampling caller candidate.
// Depends on exact energy_transport, side_beer and post_layer source APIs.
// No entry, resource binding, completed carrier UI or original/native equivalence claim.

qcm_Rare1aFRaw qcm_Rare1aFRaw_make(uint4 r8, uint4 prefix36, uint4 prefix77, uint layer[51], uint layer_count, qcm_Rare1aEGate gate) { qcm_Rare1aFRaw result_struct = (qcm_Rare1aFRaw)0; result_struct.r8 = r8; result_struct.prefix36 = prefix36; result_struct.prefix77 = prefix77; for(uint element=0u;element<51u;++element) result_struct.layer[element] = layer[element]; result_struct.layer_count = layer_count; result_struct.gate = gate; return result_struct; }






// t24 source selected record words, not finished C/coverage/E.
qcm_Rare1aFPrimitive qcm_rare1a_f_primitive(uint4 packed225, uint control211, uint select208, uint subindex197, qcm_Rare1aEGate gate) {
    qcm_Rare1aFPrimitive r = (qcm_Rare1aFPrimitive)0;r.packed225=packed225;r.control211=control211;r.select208=select208;r.subindex197=subindex197;
    r.issues=qcm_rare1a_e_gate(gate,1u);if (r.issues!=0u) {return r;}
    uint v197 = subindex197;uint v208 = select208;uint v211 = control211;
    uint v229 = v197 & 31u; // F569
    uint v230 = 1u << v229; // F570
    uint v231 = v208 & v230; // F571
    bool v232 = v231 != 0u; // F572
    uint v233 = v211 & 255u; // F573
    precise float v234 = float(v233); // F574
    if (!qcm_rare1a_e_finite(v234)) {r.issues=4u;return r;}
    if (v234<0.0||v234>=4294967296.0) {r.issues=8u;return r;}
    uint v235 = uint(v234); // F575
    uint v236 = v235 & 2u; // F576
    bool v237 = v236 != 0u; // F577
    uint v238 = v235 & 1u; // F578
    bool v239 = v238 == 0u; // F579
    uint v240 = v211 >> 8u; // F580
    uint v241 = v240 & 255u; // F581
    precise float v242 = float(v241); // F582
    if (!qcm_rare1a_e_finite(v242)) {r.issues=4u;return r;}
    if (v242<0.0||v242>=4294967296.0) {r.issues=8u;return r;}
    uint v243 = uint(v242); // F583
    precise float v244 = float(v243); // F584
    if (!qcm_rare1a_e_finite(v244)) {r.issues=4u;return r;}
    precise float v245 = v244 * 0.003921568859368563; // F585
    if (!qcm_rare1a_e_finite(v245)) {r.issues=4u;return r;}
    uint v246 = v211 >> 16u; // F586
    uint v247 = v246 & 255u; // F587
    precise float v248 = float(v247); // F588
    if (!qcm_rare1a_e_finite(v248)) {r.issues=4u;return r;}
    if (v248<0.0||v248>=4294967296.0) {r.issues=8u;return r;}
    uint v249 = uint(v248); // F589
    precise float v250 = float(v249); // F590
    if (!qcm_rare1a_e_finite(v250)) {r.issues=4u;return r;}
    if (v250==0.0) {r.issues=8u;return r;}
    precise float v251 = 254.99998474121094 / v250; // F591
    if (!qcm_rare1a_e_finite(v251)) {r.issues=4u;return r;}

    if ((v235&6u)==6u) {r.issues=16u;return r;} // original F693 prefix modifier/discard producer is not replaced by completed RGB.
    r.enabled232=v232;r.simple239=v239;r.ramp245=v245;r.reciprocal251=v251;r.computed=1u;return r;
}
// Actual38 EXEC2000 and all original raw reloads are immutable CPU inputs; unsupported profiles fail.
qcm_Rare1aFUV qcm_rare1a_f_uv(qcm_Rare1aFRaw raw, qcm_Rare1aFPrimitive primitive, float2 uv119, float time504w, float scene30x, uint scope_flags1092, uint scope_frame1196, qcm_Rare1aEGate primitive_gate) {
    qcm_Rare1aFUV r = (qcm_Rare1aFUV)0;r.issues=primitive.issues|qcm_rare1a_e_gate(raw.gate,2u)|qcm_rare1a_e_gate(primitive_gate,1u);
    if (primitive.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    if (raw.layer_count!=1u||raw.layer[1u]!=8192u||(raw.layer[0u]&0xf0201a00u)!=0u
        ||(raw.layer[0u]&128u)==0u||(raw.layer[0u]&8192u)==0u||((raw.layer[0u]>>4u)&7u)!=4u) {r.issues=16u;return r;}
    if (!qcm_rare1a_e_finite2(uv119)||!qcm_rare1a_e_finite(time504w)||!qcm_rare1a_e_finite(scene30x)) {r.issues=4u;return r;}
    precise float v119 = uv119.x;precise float v120 = uv119.y;precise float v1038 = scene30x;
    bool v232 = primitive.enabled232;uint v1092 = scope_flags1092;uint v1196 = scope_frame1196;
    uint v1027 = raw.layer[9u]; // raw own byte176
    uint v1028 = v1027 << 4u; // F1462
    uint v1029 = v1028 & 32752u; // F1463
    precise float v1030 = float2(f16tof32((v1029) & 65535u), f16tof32((v1029) >> 16u)).x; // F1464
    if (!qcm_rare1a_e_finite(v1030)) {r.issues=4u;return r;}
    uint v1031 = v1027 >> 7u; // F1465
    uint v1032 = v1031 & 32752u; // F1466
    precise float v1033 = float2(f16tof32((v1032) & 65535u), f16tof32((v1032) >> 16u)).x; // F1467
    if (!qcm_rare1a_e_finite(v1033)) {r.issues=4u;return r;}
    uint v1034 = v1027 >> 22u; // F1468
    uint v1035 = v1034 << 5u; // F1469
    precise float v1036 = float2(f16tof32((v1035) & 65535u), f16tof32((v1035) >> 16u)).x; // F1470
    if (!qcm_rare1a_e_finite(v1036)) {r.issues=4u;return r;}
    precise float v1039 = v1038 * v1030; // F1473
    if (!qcm_rare1a_e_finite(v1039)) {r.issues=4u;return r;}
    precise float v1040 = v1038 * v1033; // F1474
    if (!qcm_rare1a_e_finite(v1040)) {r.issues=4u;return r;}
    precise float v1041 = v1038 * v1036; // F1475
    if (!qcm_rare1a_e_finite(v1041)) {r.issues=4u;return r;}

    precise float v1064 = v1039;precise float v1065 = v1040;precise float v1066 = v1041;
    if (v232) {
        precise float v228 = asfloat(primitive.packed225.w);
    uint v1043 = asuint(v228); // F1479
    uint v1044 = v1043 & 65535u; // F1480
    precise float v1045 = float2(f16tof32((v1044) & 65535u), f16tof32((v1044) >> 16u)).x; // F1481
    if (!qcm_rare1a_e_finite(v1045)) {r.issues=4u;return r;}

        precise float v1049 = asfloat(raw.prefix77.w);
        if (!qcm_rare1a_e_finite(v1049)) {r.issues=4u;return r;}
    precise float v1050 = v1049 * v1045; // F1486
    if (!qcm_rare1a_e_finite(v1050)) {r.issues=4u;return r;}

        precise float v1054 = asfloat(raw.prefix77.x);precise float v1055 = asfloat(raw.prefix77.y);precise float v1056 = asfloat(raw.prefix77.z);
        if (!qcm_rare1a_e_finite3(float3(v1054, v1055, v1056))) {r.issues=4u;return r;}
    precise float v1057 = v1050 * v1054; // F1493
    if (!qcm_rare1a_e_finite(v1057)) {r.issues=4u;return r;}
    precise float v1058 = v1050 * v1055; // F1494
    if (!qcm_rare1a_e_finite(v1058)) {r.issues=4u;return r;}
    precise float v1059 = v1050 * v1056; // F1495
    if (!qcm_rare1a_e_finite(v1059)) {r.issues=4u;return r;}
    precise float v1060 = v1057 + v1039; // F1496
    if (!qcm_rare1a_e_finite(v1060)) {r.issues=4u;return r;}
    precise float v1061 = v1058 + v1040; // F1497
    if (!qcm_rare1a_e_finite(v1061)) {r.issues=4u;return r;}
    precise float v1062 = v1059 + v1041; // F1498
    if (!qcm_rare1a_e_finite(v1062)) {r.issues=4u;return r;}
        v1064=v1060;v1065=v1061;v1066=v1062;
    }
    // EXEC24=0 source tint override absent; source t8 flags is still read independently.
    precise float v1125 = v1064;precise float v1126 = v1065;precise float v1127 = v1066;
    precise float v1150 = v1125;precise float v1151 = v1126;precise float v1152 = v1127;
    if (v232) {
        precise float v228 = asfloat(primitive.packed225.w);
    uint v1129 = asuint(v228); // F1573
    uint v1130 = v1129 & 65535u; // F1574
    precise float v1131 = float2(f16tof32((v1130) & 65535u), f16tof32((v1130) >> 16u)).x; // F1575
    if (!qcm_rare1a_e_finite(v1131)) {r.issues=4u;return r;}

        precise float v1135 = asfloat(raw.prefix77.w);
    precise float v1136 = v1135 * v1131; // F1580
    if (!qcm_rare1a_e_finite(v1136)) {r.issues=4u;return r;}

        precise float v1140 = asfloat(raw.prefix77.x);precise float v1141 = asfloat(raw.prefix77.y);precise float v1142 = asfloat(raw.prefix77.z);
    precise float v1143 = v1136 * v1140; // F1587
    if (!qcm_rare1a_e_finite(v1143)) {r.issues=4u;return r;}
    precise float v1144 = v1136 * v1141; // F1588
    if (!qcm_rare1a_e_finite(v1144)) {r.issues=4u;return r;}
    precise float v1145 = v1136 * v1142; // F1589
    if (!qcm_rare1a_e_finite(v1145)) {r.issues=4u;return r;}
    precise float v1146 = v1143 + v1125; // F1590
    if (!qcm_rare1a_e_finite(v1146)) {r.issues=4u;return r;}
    precise float v1147 = v1144 + v1126; // F1591
    if (!qcm_rare1a_e_finite(v1147)) {r.issues=4u;return r;}
    precise float v1148 = v1145 + v1127; // F1592
    if (!qcm_rare1a_e_finite(v1148)) {r.issues=4u;return r;}
        v1150=v1146;v1151=v1147;v1152=v1148;
    }
    uint v1069 = raw.layer[12u]; // raw own byte188
    uint v1070 = v1069 & 255u; // F1508
    precise float v1071 = float(v1070); // F1509
    if (!qcm_rare1a_e_finite(v1071)) {r.issues=4u;return r;}
    precise float v1072 = v1071 * 0.003921568859368563; // F1510
    if (!qcm_rare1a_e_finite(v1072)) {r.issues=4u;return r;}
    uint v1073 = v1069 >> 8u; // F1511
    uint v1074 = v1073 & 255u; // F1512
    precise float v1075 = float(v1074); // F1513
    if (!qcm_rare1a_e_finite(v1075)) {r.issues=4u;return r;}
    precise float v1076 = v1075 * 0.003921568859368563; // F1514
    if (!qcm_rare1a_e_finite(v1076)) {r.issues=4u;return r;}
    uint v1077 = v1069 >> 16u; // F1515
    uint v1078 = v1077 & 255u; // F1516
    precise float v1079 = float(v1078); // F1517
    if (!qcm_rare1a_e_finite(v1079)) {r.issues=4u;return r;}
    precise float v1080 = v1079 * 0.003921568859368563; // F1518
    if (!qcm_rare1a_e_finite(v1080)) {r.issues=4u;return r;}

    precise float v1174 = v1072;precise float v1175 = v1076;precise float v1176 = v1080; // EXEC25=0.
    uint v1083 = raw.layer[3u]; // raw own byte152
    uint v1084 = v1083 & 65535u; // F1522
    precise float v1085 = float2(f16tof32((v1084) & 65535u), f16tof32((v1084) >> 16u)).x; // F1523
    if (!qcm_rare1a_e_finite(v1085)) {r.issues=4u;return r;}
    uint v1086 = v1083 >> 16u; // F1524
    precise float v1087 = float2(f16tof32((v1086) & 65535u), f16tof32((v1086) >> 16u)).x; // F1525
    if (!qcm_rare1a_e_finite(v1087)) {r.issues=4u;return r;}

    precise float v1192 = v1085;precise float v1193 = v1087;
    uint v1197 = v1092 & 32u; // F1651
    bool v1198 = v1197 != 0u; // F1652
    precise float v1199 = float(asint(v1196)); // F1653
    if (!qcm_rare1a_e_finite(v1199)) {r.issues=4u;return r;}
    precise float v1200 = select(v1198, v1199, -1.000000e+00); // F1654
    if (!qcm_rare1a_e_finite(v1200)) {r.issues=4u;return r;}

    precise float v1386 = v1200; // EXEC22=0 original incoming1191.
    precise float v1403 = v119;precise float v1404 = v120; // actual FLAGS21=0.
    precise float v1441 = v1403;precise float v1442 = v1404; // EXEC6=0.
    uint v1448 = raw.layer[2u]; // raw own byte148
    uint v1449 = v1448 << 4u; // F1943
    uint v1450 = v1449 & 32752u; // F1944
    precise float v1451 = float2(f16tof32((v1450) & 65535u), f16tof32((v1450) >> 16u)).x; // F1945
    if (!qcm_rare1a_e_finite(v1451)) {r.issues=4u;return r;}
    uint v1452 = v1448 >> 7u; // F1946
    uint v1453 = v1452 & 32752u; // F1947
    precise float v1454 = float2(f16tof32((v1453) & 65535u), f16tof32((v1453) >> 16u)).x; // F1948
    if (!qcm_rare1a_e_finite(v1454)) {r.issues=4u;return r;}

    precise float v1456 = v1451;precise float v1457 = v1454;uint v1459 = raw.layer[2u];
    uint v1460 = v1459 >> 22u; // F1956
    uint v1461 = v1460 << 5u; // F1957
    precise float v1462 = float2(f16tof32((v1461) & 65535u), f16tof32((v1461) >> 16u)).x; // F1958
    if (!qcm_rare1a_e_finite(v1462)) {r.issues=4u;return r;}
    uint v1465 = raw.layer[19u]; // raw own byte216
    uint v1466 = v1465 & 65535u; // F1962
    precise float v1467 = float2(f16tof32((v1466) & 65535u), f16tof32((v1466) >> 16u)).x; // F1963
    if (!qcm_rare1a_e_finite(v1467)) {r.issues=4u;return r;}
    uint v1468 = v1465 >> 16u; // F1964
    precise float v1469 = float2(f16tof32((v1468) & 65535u), f16tof32((v1468) >> 16u)).x; // F1965
    if (!qcm_rare1a_e_finite(v1469)) {r.issues=4u;return r;}
    uint v1472 = raw.layer[4u]; // raw own byte156
    uint v1473 = v1472 >> 16u; // F1969
    uint v1474 = v1473 & 255u; // F1970
    uint v1475 = v1472 >> 24u; // F1971
    precise float v1476 = float(v1474); // F1972
    if (!qcm_rare1a_e_finite(v1476)) {r.issues=4u;return r;}
    precise float v1477 = float(v1475); // F1973
    if (!qcm_rare1a_e_finite(v1477)) {r.issues=4u;return r;}
    uint v1480 = raw.layer[18u]; // raw own byte212
    uint v1481 = v1480 & 65535u; // F1977
    precise float v1482 = float2(f16tof32((v1481) & 65535u), f16tof32((v1481) >> 16u)).x; // F1978
    if (!qcm_rare1a_e_finite(v1482)) {r.issues=4u;return r;}
    uint v1483 = v1480 >> 16u; // F1979
    precise float v1484 = float2(f16tof32((v1483) & 65535u), f16tof32((v1483) >> 16u)).x; // F1980
    if (!qcm_rare1a_e_finite(v1484)) {r.issues=4u;return r;}
    uint v1487 = raw.layer[15u]; // raw own byte200
    uint v1488 = v1487 >> 16u; // F1984
    precise float v1489 = float2(f16tof32((v1488) & 65535u), f16tof32((v1488) >> 16u)).x; // F1985
    if (!qcm_rare1a_e_finite(v1489)) {r.issues=4u;return r;}
    uint v1492 = raw.layer[36u]; // raw own byte284
    uint v1493 = v1492 & 65535u; // F1989
    precise float v1494 = float2(f16tof32((v1493) & 65535u), f16tof32((v1493) >> 16u)).x; // F1990
    if (!qcm_rare1a_e_finite(v1494)) {r.issues=4u;return r;}
    uint v1497 = raw.layer[17u]; // raw own byte208
    uint v1498 = v1497 >> 16u; // F1994
    precise float v1499 = float2(f16tof32((v1498) & 65535u), f16tof32((v1498) >> 16u)).x; // F1995
    if (!qcm_rare1a_e_finite(v1499)) {r.issues=4u;return r;}
    uint v1502 = raw.layer[24u]; // raw own byte236
    uint v1503 = v1502 & 65535u; // F1999
    precise float v1504 = float2(f16tof32((v1503) & 65535u), f16tof32((v1503) >> 16u)).x; // F2000
    if (!qcm_rare1a_e_finite(v1504)) {r.issues=4u;return r;}

    precise float v1510 = time504w;
    precise float v1511 = v1510 * v1482; // F2007
    if (!qcm_rare1a_e_finite(v1511)) {r.issues=4u;return r;}
    precise float v1512 = frac(v1511); // F2008
    if (!qcm_rare1a_e_finite(v1512)) {r.issues=4u;return r;}
    precise float v1513 = v1512 + v1192; // F2009
    if (!qcm_rare1a_e_finite(v1513)) {r.issues=4u;return r;}
    precise float v1514 = v1510 * v1484; // F2010
    if (!qcm_rare1a_e_finite(v1514)) {r.issues=4u;return r;}
    precise float v1515 = frac(v1514); // F2011
    if (!qcm_rare1a_e_finite(v1515)) {r.issues=4u;return r;}
    precise float v1516 = v1515 + v1193; // F2012
    if (!qcm_rare1a_e_finite(v1516)) {r.issues=4u;return r;}
    precise float v1517 = v1510 * v1499; // F2013
    if (!qcm_rare1a_e_finite(v1517)) {r.issues=4u;return r;}
    precise float v1518 = frac(v1517); // F2014
    if (!qcm_rare1a_e_finite(v1518)) {r.issues=4u;return r;}
    precise float v1519 = v1518 * 6.2831854820251465; // F2015
    if (!qcm_rare1a_e_finite(v1519)) {r.issues=4u;return r;}
    precise float v1520 = v1519 + v1462; // F2016
    if (!qcm_rare1a_e_finite(v1520)) {r.issues=4u;return r;}
    precise float v1521 = sin(v1520); // F2017
    if (!qcm_rare1a_e_finite(v1521)) {r.issues=4u;return r;}
    precise float v1522 = cos(v1520); // F2018
    if (!qcm_rare1a_e_finite(v1522)) {r.issues=4u;return r;}
    precise float v1523 = -0.000000e+00 - v1521; // F2019
    if (!qcm_rare1a_e_finite(v1523)) {r.issues=4u;return r;}

    precise float v1563 = v1403;precise float v1564 = v1404; // EXEC8=0, original parallax arm absent.
    precise float v1565 = v1563 + -5.000000e-01; // F2069
    if (!qcm_rare1a_e_finite(v1565)) {r.issues=4u;return r;}
    precise float v1566 = v1564 + -5.000000e-01; // F2070
    if (!qcm_rare1a_e_finite(v1566)) {r.issues=4u;return r;}
    precise float v1567 = v1565 * v1467; // F2071
    if (!qcm_rare1a_e_finite(v1567)) {r.issues=4u;return r;}
    precise float v1568 = v1566 * v1469; // F2072
    if (!qcm_rare1a_e_finite(v1568)) {r.issues=4u;return r;}
    precise float v1569 = v1567 + 5.000000e-01; // F2073
    if (!qcm_rare1a_e_finite(v1569)) {r.issues=4u;return r;}
    precise float v1570 = v1568 + 5.000000e-01; // F2074
    if (!qcm_rare1a_e_finite(v1570)) {r.issues=4u;return r;}
    precise float v1571 = v1569 * v1456; // F2075
    if (!qcm_rare1a_e_finite(v1571)) {r.issues=4u;return r;}
    precise float v1572 = v1570 * v1457; // F2076
    if (!qcm_rare1a_e_finite(v1572)) {r.issues=4u;return r;}
    precise float v1573 = v1571 * v1522; // F2077
    if (!qcm_rare1a_e_finite(v1573)) {r.issues=4u;return r;}
    precise float v1574 = mad(v1523,v1572,v1573); // F2078
    if (!qcm_rare1a_e_finite(v1574)) {r.issues=4u;return r;}
    precise float v1575 = v1571 * v1521; // F2079
    if (!qcm_rare1a_e_finite(v1575)) {r.issues=4u;return r;}
    precise float v1576 = mad(v1522,v1572,v1575); // F2080
    if (!qcm_rare1a_e_finite(v1576)) {r.issues=4u;return r;}
    precise float v1577 = v1513 + v1574; // F2081
    if (!qcm_rare1a_e_finite(v1577)) {r.issues=4u;return r;}
    precise float v1578 = v1516 + v1576; // F2082
    if (!qcm_rare1a_e_finite(v1578)) {r.issues=4u;return r;}
    bool v1579 = v1476 > 1.000000e+00; // F2083
    bool v1580 = v1477 > 1.000000e+00; // F2084
    bool v1581 = v1580 || v1579; // F2085

    if (v1581) {r.issues=16u;return r;} // all38 byte dimensions are 1x1; full atlas frame arm remains unsupported, not guessed.
    precise float v1609 = v1577;precise float v1610 = v1578; // original incoming1562.
    precise float v1615 = v1609;precise float v1616 = v1610; // EXEC30=0, no SAT.
    r.uv1615=float2(v1615, v1616);r.emission_coeff1150=float3(v1150, v1151, v1152);
    r.color_tint1174=float3(v1174, v1175, v1176);r.computed=1u;return r;
}

qcm_Rare1aFDecode qcm_rare1a_f_decode(qcm_Rare1aFRaw raw) {
    qcm_Rare1aFDecode r = (qcm_Rare1aFDecode)0;r.issues=qcm_rare1a_e_gate(raw.gate,2u);if (r.issues!=0u) {return r;}
    uint v1764 = raw.layer[13u]; // raw own byte192
    uint v1765 = v1764 & 255u; // F2323
    precise float v1766 = float(v1765); // F2324
    if (!qcm_rare1a_e_finite(v1766)) {r.issues=4u;return r;}
    precise float v1767 = v1766 * 0.003921568859368563; // F2325
    if (!qcm_rare1a_e_finite(v1767)) {r.issues=4u;return r;}
    uint v1768 = v1764 >> 8u; // F2326
    uint v1769 = v1768 & 255u; // F2327
    precise float v1770 = float(v1769); // F2328
    if (!qcm_rare1a_e_finite(v1770)) {r.issues=4u;return r;}
    precise float v1771 = v1770 * 0.003921568859368563; // F2329
    if (!qcm_rare1a_e_finite(v1771)) {r.issues=4u;return r;}
    uint v1772 = v1764 >> 16u; // F2330
    uint v1773 = v1772 & 255u; // F2331
    precise float v1774 = float(v1773); // F2332
    if (!qcm_rare1a_e_finite(v1774)) {r.issues=4u;return r;}
    precise float v1775 = v1774 * 0.003921568859368563; // F2333
    if (!qcm_rare1a_e_finite(v1775)) {r.issues=4u;return r;}
    uint v1776 = v1764 >> 24u; // F2334
    precise float v1777 = float(v1776); // F2335
    if (!qcm_rare1a_e_finite(v1777)) {r.issues=4u;return r;}
    uint v1779 = raw.layer[12u]; // raw own byte188
    uint v1780 = v1779 & 255u; // F2338
    precise float v1781 = float(v1780); // F2339
    if (!qcm_rare1a_e_finite(v1781)) {r.issues=4u;return r;}
    precise float v1782 = v1781 * 0.003921568859368563; // F2340
    if (!qcm_rare1a_e_finite(v1782)) {r.issues=4u;return r;}
    uint v1783 = v1779 >> 8u; // F2341
    uint v1784 = v1783 & 255u; // F2342
    precise float v1785 = float(v1784); // F2343
    if (!qcm_rare1a_e_finite(v1785)) {r.issues=4u;return r;}
    precise float v1786 = v1785 * 0.003921568859368563; // F2344
    if (!qcm_rare1a_e_finite(v1786)) {r.issues=4u;return r;}
    uint v1787 = v1779 >> 16u; // F2345
    uint v1788 = v1787 & 255u; // F2346
    precise float v1789 = float(v1788); // F2347
    if (!qcm_rare1a_e_finite(v1789)) {r.issues=4u;return r;}
    precise float v1790 = v1789 * 0.003921568859368563; // F2348
    if (!qcm_rare1a_e_finite(v1790)) {r.issues=4u;return r;}
    uint v1791 = v1779 >> 24u; // F2349
    precise float v1792 = float(v1791); // F2350
    if (!qcm_rare1a_e_finite(v1792)) {r.issues=4u;return r;}
    uint v1795 = raw.layer[14u]; // raw own byte196
    uint v1796 = v1795 & 65535u; // F2354
    precise float v1797 = float2(f16tof32((v1796) & 65535u), f16tof32((v1796) >> 16u)).x; // F2355
    if (!qcm_rare1a_e_finite(v1797)) {r.issues=4u;return r;}
    uint v1798 = v1795 >> 16u; // F2356
    precise float v1799 = float2(f16tof32((v1798) & 65535u), f16tof32((v1798) >> 16u)).x; // F2357
    if (!qcm_rare1a_e_finite(v1799)) {r.issues=4u;return r;}
    uint v1801 = raw.layer[15u]; // raw own byte200
    uint v1802 = v1801 & 65535u; // F2360
    precise float v1803 = float2(f16tof32((v1802) & 65535u), f16tof32((v1802) >> 16u)).x; // F2361
    if (!qcm_rare1a_e_finite(v1803)) {r.issues=4u;return r;}
    uint v1806 = raw.layer[6u]; // raw own byte164
    uint v1807 = v1806 & 255u; // F2365
    precise float v1808 = float(v1807); // F2366
    if (!qcm_rare1a_e_finite(v1808)) {r.issues=4u;return r;}
    uint v1809 = v1806 >> 8u; // F2367
    uint v1810 = v1809 & 255u; // F2368
    precise float v1811 = float(v1810); // F2369
    if (!qcm_rare1a_e_finite(v1811)) {r.issues=4u;return r;}
    uint v1818 = raw.layer[10u]; // raw own byte180
    uint v1819 = v1818 >> 22u; // F2377
    uint v1820 = v1819 << 5u; // F2378
    precise float v1821 = float2(f16tof32((v1820) & 65535u), f16tof32((v1820) >> 16u)).x; // F2379
    if (!qcm_rare1a_e_finite(v1821)) {r.issues=4u;return r;}
    uint v1831 = raw.layer[16u]; // raw own byte204
    uint v1832 = v1831 >> 16u; // F2390
    precise float v1833 = float2(f16tof32((v1832) & 65535u), f16tof32((v1832) >> 16u)).x; // F2391
    if (!qcm_rare1a_e_finite(v1833)) {r.issues=4u;return r;}
    uint v1835 = raw.layer[17u]; // raw own byte208
    uint v1836 = v1835 & 65535u; // F2394
    precise float v1837 = float2(f16tof32((v1836) & 65535u), f16tof32((v1836) >> 16u)).x; // F2395
    if (!qcm_rare1a_e_finite(v1837)) {r.issues=4u;return r;}
    uint v1838 = v1831 & 65535u; // F2396
    precise float v1839 = float2(f16tof32((v1838) & 65535u), f16tof32((v1838) >> 16u)).x; // F2397
    if (!qcm_rare1a_e_finite(v1839)) {r.issues=4u;return r;}
    uint v1856 = v1806 >> 16u; // F2414
    uint v1857 = v1856 & 255u; // F2415
    precise float v1858 = float(v1857); // F2416
    if (!qcm_rare1a_e_finite(v1858)) {r.issues=4u;return r;}
    uint v1859 = v1818 << 4u; // F2417
    uint v1860 = v1859 & 32752u; // F2418
    precise float v1861 = float2(f16tof32((v1860) & 65535u), f16tof32((v1860) >> 16u)).x; // F2419
    if (!qcm_rare1a_e_finite(v1861)) {r.issues=4u;return r;}
    uint v1862 = v1806 >> 24u; // F2420
    precise float v1863 = float(v1862); // F2421
    if (!qcm_rare1a_e_finite(v1863)) {r.issues=4u;return r;}
    precise float v1864 = v1863 * 0.003921568859368563; // F2422
    if (!qcm_rare1a_e_finite(v1864)) {r.issues=4u;return r;}
    uint v1867 = raw.layer[7u]; // raw own byte168
    uint v1868 = v1867 >> 22u; // F2426
    uint v1869 = v1868 << 5u; // F2427
    precise float v1870 = float2(f16tof32((v1869) & 65535u), f16tof32((v1869) >> 16u)).x; // F2428
    if (!qcm_rare1a_e_finite(v1870)) {r.issues=4u;return r;}
    uint v1873 = raw.layer[11u]; // raw own byte184
    uint v1874 = v1873 & 65535u; // F2432
    precise float v1875 = float2(f16tof32((v1874) & 65535u), f16tof32((v1874) >> 16u)).x; // F2433
    if (!qcm_rare1a_e_finite(v1875)) {r.issues=4u;return r;}
    uint v1876 = v1873 >> 16u; // F2434
    precise float v1877 = float2(f16tof32((v1876) & 65535u), f16tof32((v1876) >> 16u)).x; // F2435
    if (!qcm_rare1a_e_finite(v1877)) {r.issues=4u;return r;}
    uint v1880 = raw.layer[23u]; // raw own byte232
    uint v1881 = v1880 & 65535u; // F2439
    precise float v1882 = float2(f16tof32((v1881) & 65535u), f16tof32((v1881) >> 16u)).x; // F2440
    if (!qcm_rare1a_e_finite(v1882)) {r.issues=4u;return r;}
    uint v1885 = raw.layer[8u]; // raw own byte172
    uint v1886 = v1885 >> 24u; // F2444
    precise float v1887 = float(v1886); // F2445
    if (!qcm_rare1a_e_finite(v1887)) {r.issues=4u;return r;}
    precise float v1888 = v1887 * 0.003921568859368563; // F2446
    if (!qcm_rare1a_e_finite(v1888)) {r.issues=4u;return r;}
    uint v1891 = raw.layer[33u]; // raw own byte272
    uint v1892 = v1891 << 4u; // F2450
    uint v1893 = v1892 & 32752u; // F2451
    precise float v1894 = float2(f16tof32((v1893) & 65535u), f16tof32((v1893) >> 16u)).x; // F2452
    if (!qcm_rare1a_e_finite(v1894)) {r.issues=4u;return r;}
    uint v1895 = v1891 >> 7u; // F2453
    uint v1896 = v1895 & 32752u; // F2454
    precise float v1897 = float2(f16tof32((v1896) & 65535u), f16tof32((v1896) >> 16u)).x; // F2455
    if (!qcm_rare1a_e_finite(v1897)) {r.issues=4u;return r;}
    uint v1898 = v1891 >> 22u; // F2456
    uint v1899 = v1898 << 5u; // F2457
    precise float v1900 = float2(f16tof32((v1899) & 65535u), f16tof32((v1899) >> 16u)).x; // F2458
    if (!qcm_rare1a_e_finite(v1900)) {r.issues=4u;return r;}
    r.v1767=v1767;
    r.v1771=v1771;
    r.v1775=v1775;
    r.v1777=v1777;
    r.v1782=v1782;
    r.v1786=v1786;
    r.v1790=v1790;
    r.v1792=v1792;
    r.v1797=v1797;
    r.v1799=v1799;
    r.v1803=v1803;
    r.v1808=v1808;
    r.v1811=v1811;
    r.v1821=v1821;
    r.v1833=v1833;
    r.v1837=v1837;
    r.v1839=v1839;
    r.v1858=v1858;
    r.v1861=v1861;
    r.v1864=v1864;
    r.v1870=v1870;
    r.v1875=v1875;
    r.v1877=v1877;
    r.v1882=v1882;
    r.v1888=v1888;
    r.v1894=v1894;
    r.v1897=v1897;
    r.v1900=v1900;
    r.computed=1u;return r;
}

qcm_Rare1aFColorSide qcm_rare1a_f_color_side(qcm_Rare1aFColor color, qcm_Rare1aFDecode decoded) {
    qcm_Rare1aFColorSide r = (qcm_Rare1aFColorSide)0;r.issues=color.issues|decoded.issues;
    if (color.computed!=1u||decoded.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    precise float v2157 = color.c2157.x;precise float v2158 = color.c2157.y;precise float v2159 = color.c2157.z;precise float v2161 = color.luminance2161;
    bool v2293 = v2161 > 1.1899999918796311e-07; // F2965

    precise float v2303 = 1.0;precise float v2304 = 1.0;precise float v2305 = 1.0;
    if (v2293) {
    if (v2161==0.0) {r.issues=8u;return r;}
    precise float v2295 = 1.000000e+00 / v2161; // F2969
    if (!qcm_rare1a_e_finite(v2295)) {r.issues=4u;return r;}
    precise float v2296 = v2295 * v2157; // F2970
    if (!qcm_rare1a_e_finite(v2296)) {r.issues=4u;return r;}
    precise float v2297 = v2295 * v2158; // F2971
    if (!qcm_rare1a_e_finite(v2297)) {r.issues=4u;return r;}
    precise float v2298 = v2295 * v2159; // F2972
    if (!qcm_rare1a_e_finite(v2298)) {r.issues=4u;return r;}
    precise float v2299 = clamp(v2296,0.0,1.0); // F2973
    if (!qcm_rare1a_e_finite(v2299)) {r.issues=4u;return r;}
    precise float v2300 = clamp(v2297,0.0,1.0); // F2974
    if (!qcm_rare1a_e_finite(v2300)) {r.issues=4u;return r;}
    precise float v2301 = clamp(v2298,0.0,1.0); // F2975
    if (!qcm_rare1a_e_finite(v2301)) {r.issues=4u;return r;}
        v2303=v2299;v2304=v2300;v2305=v2301;
    }
    precise float v1894 = decoded.v1894;precise float v1897 = decoded.v1897;precise float v1900 = decoded.v1900;precise float v1888 = decoded.v1888;
    precise float v2306 = v2303 - v1894; // F2982
    if (!qcm_rare1a_e_finite(v2306)) {r.issues=4u;return r;}
    precise float v2307 = v2304 - v1897; // F2983
    if (!qcm_rare1a_e_finite(v2307)) {r.issues=4u;return r;}
    precise float v2308 = v2305 - v1900; // F2984
    if (!qcm_rare1a_e_finite(v2308)) {r.issues=4u;return r;}
    precise float v2309 = v2306 * v1888; // F2985
    if (!qcm_rare1a_e_finite(v2309)) {r.issues=4u;return r;}
    precise float v2310 = v2307 * v1888; // F2986
    if (!qcm_rare1a_e_finite(v2310)) {r.issues=4u;return r;}
    precise float v2311 = v2308 * v1888; // F2987
    if (!qcm_rare1a_e_finite(v2311)) {r.issues=4u;return r;}
    precise float v2312 = v2309 + v1894; // F2988
    if (!qcm_rare1a_e_finite(v2312)) {r.issues=4u;return r;}
    precise float v2313 = v2310 + v1897; // F2989
    if (!qcm_rare1a_e_finite(v2313)) {r.issues=4u;return r;}
    precise float v2314 = v2311 + v1900; // F2990
    if (!qcm_rare1a_e_finite(v2314)) {r.issues=4u;return r;}

    r.value2312=float3(v2312, v2313, v2314);r.computed=1u;return r;
}
qcm_Rare1aSide qcm_rare1a_f_side(uint4 words0, uint4 words1, uint4 words2, float4 sampled, qcm_Rare1aFDecode decoded) {
    qcm_Rare1aSide r = qcm_Rare1aSide_make(0.0,((float3)(0.0)),0.0,0.0,0.0,0.0,0u,0u);
    if (decoded.computed!=1u||decoded.issues!=0u) {r.issues=decoded.issues|1u;return r;}
    // FLAGS507904 admits the original Side sample. All own38 are in this domain.
    if ((words0.x&507904u)==0u) {r.issues=8u;return r;}
    if (!qcm_rare1a_finite3(sampled.rgb)||!qcm_rare1a_optical_finite(sampled.a)) {r.issues=4u;return r;}
    bool v1851 = (words0.x&16777216u)!=0u;
    precise float v2259 = select(v1851, 1.0, sampled.r);
    precise float v2260 = select(v1851, 1.0, sampled.b);
    if ((words0.x&65536u)!=0u) {
        precise float v1858 = decoded.v1858;
        precise float v2262 = select(v1851, sampled.b, sampled.g);
        precise float v2263 = select(v1851, sampled.r, sampled.g);
        precise float v2264 = v1858*0.007843137718737125;
        precise float v2265 = v2263*v2264;
        precise float v2266 = sampled.g*v2264;
        precise float v2267 = v2262*v2264;
        r.mfp=float3(v2265, v2266, v2267);
    }
    r.thickness=0.003921568859368563;
    if ((words0.x&16384u)!=0u) {
        precise float v1861 = decoded.v1861;
        if (!qcm_rare1a_optical_finite(v1861)) {r.issues=4u;return r;}
        precise float v2273 = sampled.a*v1861;
        if (!qcm_rare1a_optical_finite(v2273)) {r.issues=4u;return r;}
        r.thickness=max(v2273,0.003921568859368563);
    }
    if ((words0.x&131072u)!=0u) {
        precise float v1864 = decoded.v1864;
        precise float v1882 = decoded.v1882;
        precise float v2278 = v1864*v2259;
        precise float v2279 = v2260*v1882;
        precise float v2280 = select((words0.y&2097152u)!=0u, v2279, v1882);
        if (!qcm_rare1a_optical_finite(v1882)||!qcm_rare1a_optical_finite(v2279)) {r.issues=4u;return r;}
        r.amount=v2278;r.amount_scale=v2280;
    }
    // Original v2284 is evaluated before its independent select, even when bit18=0.
    precise float v1870 = decoded.v1870;
    precise float v2284 = v2260*v1870;
    if (!qcm_rare1a_optical_finite(v1870)||!qcm_rare1a_optical_finite(v2284)) {r.issues=4u;return r;}
    r.rho=select((words0.x&262144u)!=0u, v2284, 0.0);
    if ((words0.x&32768u)!=0u) {
        precise float v1875 = decoded.v1875;
        precise float v1877 = decoded.v1877;
        bool v2287 = v2260>0.0;
        precise float v2288 = v2260*v1875;
        precise float v2289 = v2288+v1877;
        if (!qcm_rare1a_optical_finite(v1875)||!qcm_rare1a_optical_finite(v1877)
            ||!qcm_rare1a_optical_finite(v2288)||!qcm_rare1a_optical_finite(v2289)) {r.issues=4u;return r;}
        r.film=select(v2287, v2289, 0.0);
    }
    if (!qcm_rare1a_finite3(r.mfp)||!qcm_rare1a_optical_finite(r.amount)||!qcm_rare1a_optical_finite(r.amount_scale)
        ||!qcm_rare1a_optical_finite(r.film)||!qcm_rare1a_optical_finite(r.rho)) {r.issues=4u;return r;}
    r.computed=1u;return r;
}
// C uses its own actual s9 sample, not generic decoded albedo. Actual FLAGS29/31 are both clear.
qcm_Rare1aFColor qcm_rare1a_f_color(qcm_Rare1aFRaw raw, qcm_Rare1aFDecode decoded, qcm_Rare1aFUV uv, float4 c2022, qcm_Rare1aEGate gate) {
    qcm_Rare1aFColor r = (qcm_Rare1aFColor)0;r.issues=decoded.issues|uv.issues|qcm_rare1a_e_gate(raw.gate,2u)|qcm_rare1a_e_gate(gate,1u);if (r.issues!=0u) {return r;}
    if (decoded.computed!=1u||uv.computed!=1u) {r.issues|=1u;return r;}
    if (!qcm_rare1a_e_finite3(c2022.rgb)||!qcm_rare1a_e_finite(c2022.a)) {r.issues=4u;return r;}
    precise float v2028 = c2022.r;precise float v2029 = c2022.g;precise float v2030 = c2022.b;precise float v2031 = c2022.a;
    uint v1756 = raw.layer[4u]; // raw own byte156
    uint v2038 = v1756 & 255u; // F2666
    precise float v2039 = float(v2038); // F2667
    if (!qcm_rare1a_e_finite(v2039)) {r.issues=4u;return r;}
    uint v2040 = v1756 >> 8u; // F2668
    uint v2041 = v2040 & 255u; // F2669
    precise float v2042 = float(v2041); // F2670
    if (!qcm_rare1a_e_finite(v2042)) {r.issues=4u;return r;}
    precise float v2043 = v2031 * v2039; // F2671
    if (!qcm_rare1a_e_finite(v2043)) {r.issues=4u;return r;}
    precise float v2044 = v2043 + v2042; // F2672
    if (!qcm_rare1a_e_finite(v2044)) {r.issues=4u;return r;}
    precise float v2045 = v2044 * 0.003921568393707275; // F2673
    if (!qcm_rare1a_e_finite(v2045)) {r.issues=4u;return r;}

    precise float v1174 = uv.color_tint1174.x;precise float v1175 = uv.color_tint1174.y;precise float v1176 = uv.color_tint1174.z;
    precise float v2036 = 1.0; // FLAGS12=0, R76 is not read on any actual38 row.
    precise float v2141 = v1174 * v1174; // F2777
    if (!qcm_rare1a_e_finite(v2141)) {r.issues=4u;return r;}
    precise float v2142 = v1175 * v1175; // F2778
    if (!qcm_rare1a_e_finite(v2142)) {r.issues=4u;return r;}
    precise float v2143 = v1176 * v1176; // F2779
    if (!qcm_rare1a_e_finite(v2143)) {r.issues=4u;return r;}
    precise float v2144 = v2141 + -1.000000e+00; // F2780
    if (!qcm_rare1a_e_finite(v2144)) {r.issues=4u;return r;}
    precise float v2145 = v2142 + -1.000000e+00; // F2781
    if (!qcm_rare1a_e_finite(v2145)) {r.issues=4u;return r;}
    precise float v2146 = v2143 + -1.000000e+00; // F2782
    if (!qcm_rare1a_e_finite(v2146)) {r.issues=4u;return r;}
    precise float v2147 = v2036 * v2144; // F2783
    if (!qcm_rare1a_e_finite(v2147)) {r.issues=4u;return r;}
    precise float v2148 = v2036 * v2145; // F2784
    if (!qcm_rare1a_e_finite(v2148)) {r.issues=4u;return r;}
    precise float v2149 = v2036 * v2146; // F2785
    if (!qcm_rare1a_e_finite(v2149)) {r.issues=4u;return r;}
    precise float v2150 = v2147 + 1.000000e+00; // F2786
    if (!qcm_rare1a_e_finite(v2150)) {r.issues=4u;return r;}
    precise float v2151 = v2148 + 1.000000e+00; // F2787
    if (!qcm_rare1a_e_finite(v2151)) {r.issues=4u;return r;}
    precise float v2152 = v2149 + 1.000000e+00; // F2788
    if (!qcm_rare1a_e_finite(v2152)) {r.issues=4u;return r;}
    precise float v2153 = v2150 * v2028; // F2789
    if (!qcm_rare1a_e_finite(v2153)) {r.issues=4u;return r;}
    precise float v2154 = v2151 * v2029; // F2790
    if (!qcm_rare1a_e_finite(v2154)) {r.issues=4u;return r;}
    precise float v2155 = v2152 * v2030; // F2791
    if (!qcm_rare1a_e_finite(v2155)) {r.issues=4u;return r;}

    precise float v2157 = v2153;precise float v2158 = v2154;precise float v2159 = v2155;precise float v2160 = v2045;
    precise float v2161 = dot(float3(v2157, v2158, v2159),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)); // F2799
    if (!qcm_rare1a_e_finite(v2161)) {r.issues=4u;return r;}
    precise float v1808 = decoded.v1808;precise float v1811 = decoded.v1811;
    precise float v2162 = v2161 * v1811; // F2800
    if (!qcm_rare1a_e_finite(v2162)) {r.issues=4u;return r;}
    precise float v2163 = v2162 + v1808; // F2801
    if (!qcm_rare1a_e_finite(v2163)) {r.issues=4u;return r;}
    precise float v2164 = v2163 * 0.003921568859368563; // F2802
    if (!qcm_rare1a_e_finite(v2164)) {r.issues=4u;return r;}
    precise float v2165 = clamp(v2164,0.0,1.0); // F2803
    if (!qcm_rare1a_e_finite(v2165)) {r.issues=4u;return r;}

    r.c2157=float3(v2157, v2158, v2159);r.s2160=v2160;r.luminance2161=v2161;r.scalar2165=v2165;r.computed=1u;return r;
}
qcm_Rare1aFNormal qcm_rare1a_f_normal(qcm_Rare1aFRaw raw, float4 n2195, qcm_Rare1aEGate gate) {
    qcm_Rare1aFNormal r = (qcm_Rare1aFNormal)0;r.issues=qcm_rare1a_e_gate(raw.gate,2u);if (r.issues!=0u) {return r;}
    if ((raw.layer[0u]&256u)==0u) {r.g2247=0.3499999940395355;r.scalar2250=1.0;r.computed=1u;return r;} // original2190 phi.
    r.issues|=qcm_rare1a_e_gate(gate,1u);if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite3(n2195.rgb)||!qcm_rare1a_e_finite(n2195.a)) {r.issues=4u;return r;}
    precise float v2196 = n2195.r;precise float v2197 = n2195.g;precise float v2198 = n2195.b;precise float v2199 = n2195.a;
    uint v1826 = raw.layer[5u]; // raw own byte160
    uint v2200 = v1826 & 255u; // F2848
    precise float v2201 = float(v2200); // F2849
    if (!qcm_rare1a_e_finite(v2201)) {r.issues=4u;return r;}
    uint v2202 = v1826 >> 8u; // F2850
    uint v2203 = v2202 & 255u; // F2851
    precise float v2204 = float(v2203); // F2852
    if (!qcm_rare1a_e_finite(v2204)) {r.issues=4u;return r;}
    uint v2205 = v1826 >> 16u; // F2853
    uint v2206 = v2205 & 255u; // F2854
    precise float v2207 = float(v2206); // F2855
    if (!qcm_rare1a_e_finite(v2207)) {r.issues=4u;return r;}
    precise float v2208 = v2207 * 0.003921568393707275; // F2856
    if (!qcm_rare1a_e_finite(v2208)) {r.issues=4u;return r;}
    precise float v2209 = v2196 * v2201; // F2857
    if (!qcm_rare1a_e_finite(v2209)) {r.issues=4u;return r;}
    precise float v2210 = v2209 + v2204; // F2858
    if (!qcm_rare1a_e_finite(v2210)) {r.issues=4u;return r;}
    precise float v2211 = v2210 * 0.003921568393707275; // F2859
    if (!qcm_rare1a_e_finite(v2211)) {r.issues=4u;return r;}
    precise float v2212 = v2197 + -5.000000e-01; // F2860
    if (!qcm_rare1a_e_finite(v2212)) {r.issues=4u;return r;}
    precise float v2213 = v2199 + -5.000000e-01; // F2861
    if (!qcm_rare1a_e_finite(v2213)) {r.issues=4u;return r;}
    precise float v2214 = v2212 * v2208; // F2862
    if (!qcm_rare1a_e_finite(v2214)) {r.issues=4u;return r;}
    precise float v2215 = v2213 * v2208; // F2863
    if (!qcm_rare1a_e_finite(v2215)) {r.issues=4u;return r;}
    precise float v2216 = v2214 + 5.000000e-01; // F2864
    if (!qcm_rare1a_e_finite(v2216)) {r.issues=4u;return r;}
    precise float v2217 = v2215 + 5.000000e-01; // F2865
    if (!qcm_rare1a_e_finite(v2217)) {r.issues=4u;return r;}
    precise float v2218 = v2216 * 2.000000e+00; // F2866
    if (!qcm_rare1a_e_finite(v2218)) {r.issues=4u;return r;}
    precise float v2219 = v2218 + -1.000000e+00; // F2867
    if (!qcm_rare1a_e_finite(v2219)) {r.issues=4u;return r;}
    precise float v2220 = v2217 * 2.000000e+00; // F2868
    if (!qcm_rare1a_e_finite(v2220)) {r.issues=4u;return r;}
    precise float v2221 = v2220 + -1.000000e+00; // F2869
    if (!qcm_rare1a_e_finite(v2221)) {r.issues=4u;return r;}
    precise float v2222 = v2219 + v2221; // F2870
    if (!qcm_rare1a_e_finite(v2222)) {r.issues=4u;return r;}
    precise float v2223 = v2222 * 5.000000e-01; // F2871
    if (!qcm_rare1a_e_finite(v2223)) {r.issues=4u;return r;}
    precise float v2224 = v2219 - v2221; // F2872
    if (!qcm_rare1a_e_finite(v2224)) {r.issues=4u;return r;}
    precise float v2225 = v2224 * 5.000000e-01; // F2873
    if (!qcm_rare1a_e_finite(v2225)) {r.issues=4u;return r;}
    precise float v2226 = abs(v2223); // F2874
    if (!qcm_rare1a_e_finite(v2226)) {r.issues=4u;return r;}
    precise float v2227 = 1.000000e+00 - v2226; // F2875
    if (!qcm_rare1a_e_finite(v2227)) {r.issues=4u;return r;}
    precise float v2228 = abs(v2225); // F2876
    if (!qcm_rare1a_e_finite(v2228)) {r.issues=4u;return r;}
    precise float v2229 = v2227 - v2228; // F2877
    if (!qcm_rare1a_e_finite(v2229)) {r.issues=4u;return r;}
    precise float v2230 = dot(float3(v2223, v2225, v2229),float3(v2223, v2225, v2229)); // F2878
    if (!qcm_rare1a_e_finite(v2230)) {r.issues=4u;return r;}
    if (v2230<=0.0) {r.issues=8u;return r;}
    precise float v2231 = rsqrt(v2230); // F2879
    if (!qcm_rare1a_e_finite(v2231)) {r.issues=4u;return r;}
    precise float v2232 = v2223 * v2231; // F2880
    if (!qcm_rare1a_e_finite(v2232)) {r.issues=4u;return r;}
    precise float v2233 = v2225 * v2231; // F2881
    if (!qcm_rare1a_e_finite(v2233)) {r.issues=4u;return r;}

    precise float v2243 = v2211; // FLAGS30=0; original remap2234 is absent.
    precise float v1399 = 1.0;precise float v1400 = 0.0;precise float v1401 = 0.0;precise float v1402 = 1.0; // actual FLAGS21=0 source identity matrix.
    precise float v2244 = dot(float2(v2232, v2233),float2(v1399, v1400)); // F2896
    if (!qcm_rare1a_e_finite(v2244)) {r.issues=4u;return r;}
    precise float v2245 = dot(float2(v2232, v2233),float2(v1401, v1402)); // F2897
    if (!qcm_rare1a_e_finite(v2245)) {r.issues=4u;return r;}

    r.xy2248=float2(v2244, v2245);r.g2247=v2243;r.scalar2250=v2198;r.computed=1u;return r;
}
// Actual Side is required; existing Side/Beer leaves retain their original optical operators.
qcm_Rare1aFFirst qcm_rare1a_f_finish(qcm_Rare1aFRaw raw, qcm_Rare1aFPrimitive primitive, qcm_Rare1aFUV uv, qcm_Rare1aFColor color, qcm_Rare1aFNormal normal, qcm_Rare1aSide side, qcm_Rare1aFColorSide color_side, qcm_Rare1aBeer beer, float weight1747, float r5_sample, float scene23x, float noise850[4], qcm_Rare1aEGate sample_gate) {
    qcm_Rare1aFFirst r = (qcm_Rare1aFFirst)0;r.noise850=noise850;r.issues=primitive.issues|uv.issues|color.issues|normal.issues|side.issues|color_side.issues|beer.issues
        |qcm_rare1a_e_gate(raw.gate,2u)|qcm_rare1a_e_gate(sample_gate,1u);
    if (primitive.computed!=1u||uv.computed!=1u||color.computed!=1u||normal.computed!=1u||side.computed!=1u||color_side.computed!=1u||beer.computed!=1u) {r.issues|=1u;}
    if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite(weight1747)||!qcm_rare1a_e_finite(r5_sample)||!qcm_rare1a_e_finite(scene23x)) {r.issues=4u;return r;}
    precise float v2157 = color.c2157.x;precise float v2158 = color.c2157.y;precise float v2159 = color.c2157.z;
    precise float v2312 = color_side.value2312.x;precise float v2313 = color_side.value2312.y;precise float v2314 = color_side.value2312.z;
    // First layer %944 is true: complete original incoming2379, no later-layer fold substitution.
    precise float v2816 = normal.xy2248.x;precise float v2817 = normal.xy2248.y;
    precise float v2818 = v2157;precise float v2819 = v2158;precise float v2820 = v2159;
    precise float v2821 = side.mfp.x;precise float v2822 = side.mfp.y;precise float v2823 = side.mfp.z;
    precise float v2824 = 0.0;precise float v2825 = 0.0;precise float v2826 = 0.0; // FLAGS9=0, original no-E source phi.
    precise float v2827 = beer.value.x;precise float v2828 = beer.value.y;precise float v2829 = beer.value.z;
    precise float v2830 = v2312;precise float v2831 = v2313;precise float v2832 = v2314;
    precise float v2833 = color.s2160;precise float v2834 = weight1747;precise float v2835 = normal.g2247;precise float v2836 = normal.scalar2250;
    precise float v2837 = side.thickness;precise float v2838 = side.film;precise float v2839 = side.amount_scale;precise float v2840 = side.amount;
    precise float v2841 = 0.0; // EXEC17=0 source2410.
    precise float v2842 = side.rho;precise float v2843 = color.scalar2165;precise float v2844 = 0.0;precise float v2845 = 0.0;
    precise float v2879 = 0.0; // R8.x sign clear, original no R3 sample.
    precise float v2912 = v2843; // R8.y bit0 clear, no R4 sample.
    precise float v2950 = r5_sample; // actual R8.y bit2/bit1 set, original R5/+112 sample.
    precise float v2952 = scene23x;
    precise float v2957 = asfloat(raw.prefix36.x);precise float v2958 = asfloat(raw.prefix36.y);
    if (!qcm_rare1a_e_finite(v2957)||!qcm_rare1a_e_finite(v2958)) {r.issues=4u;return r;}
    bool v2959 = v2957 >= 0.000000e+00; // F3739
    precise float v2960 = select(v2959, v2957, v2952); // F3740
    if (!qcm_rare1a_e_finite(v2960)) {r.issues=4u;return r;}

    precise float v2972 = v2960;precise float v2973 = v2958;precise float v2974 = 1.0; // actual R8.z bit28 clear.
    precise float v2975 = 1.000000e+00 - v2974; // F3759
    if (!qcm_rare1a_e_finite(v2975)) {r.issues=4u;return r;}
    precise float v2976 = clamp(v2975,0.0,1.0); // F3760
    if (!qcm_rare1a_e_finite(v2976)) {r.issues=4u;return r;}
    precise float v2977 = v2973 * v2950; // F3761
    if (!qcm_rare1a_e_finite(v2977)) {r.issues=4u;return r;}
    precise float v2978 = v2977 + v2972; // F3762
    if (!qcm_rare1a_e_finite(v2978)) {r.issues=4u;return r;}

    precise float v2980 = v2950;precise float v2981 = v2978;precise float v2982 = v2976;
    uint v2986 = (raw.r8.x>>7u)&7u;
    precise float v2991 = 1.0;
    if (v2986==2u) {v2991=0.0;}else if (v2986==3u) {v2991=v2834;}else if (v2986==4u) {v2991=v2980;}
    precise float v3028 = v2818;precise float v3029 = v2819;precise float v3030 = v2820; // primitive control &6 !=6, source no-prefix-modifier arm.
    precise float v3031 = v2824;precise float v3032 = v2825;precise float v3033 = v2826;
    uint v3034 = primitive.packed225.x;uint v3035 = primitive.packed225.y;
    uint v3036 = v3034 & 65535u; // F3844
    precise float v3037 = float2(f16tof32((v3036) & 65535u), f16tof32((v3036) >> 16u)).x; // F3845
    if (!qcm_rare1a_e_finite(v3037)) {r.issues=4u;return r;}
    uint v3038 = v3034 >> 16u; // F3846
    precise float v3039 = float2(f16tof32((v3038) & 65535u), f16tof32((v3038) >> 16u)).x; // F3847
    if (!qcm_rare1a_e_finite(v3039)) {r.issues=4u;return r;}
    uint v3040 = v3035 & 65535u; // F3848
    precise float v3041 = float2(f16tof32((v3040) & 65535u), f16tof32((v3040) >> 16u)).x; // F3849
    if (!qcm_rare1a_e_finite(v3041)) {r.issues=4u;return r;}
    uint v3042 = v3035 >> 16u; // F3850
    precise float v3043 = float2(f16tof32((v3042) & 65535u), f16tof32((v3042) >> 16u)).x; // F3851
    if (!qcm_rare1a_e_finite(v3043)) {r.issues=4u;return r;}

    uint v3044 = primitive.packed225.z;
    uint v3045 = v3044 << 4u; // F3853
    uint v3046 = v3045 & 32752u; // F3854
    precise float v3047 = float2(f16tof32((v3046) & 65535u), f16tof32((v3046) >> 16u)).x; // F3855
    if (!qcm_rare1a_e_finite(v3047)) {r.issues=4u;return r;}
    uint v3048 = v3044 >> 7u; // F3856
    uint v3049 = v3048 & 32752u; // F3857
    precise float v3050 = float2(f16tof32((v3049) & 65535u), f16tof32((v3049) >> 16u)).x; // F3858
    if (!qcm_rare1a_e_finite(v3050)) {r.issues=4u;return r;}
    uint v3051 = v3044 >> 22u; // F3859
    uint v3052 = v3051 << 5u; // F3860
    precise float v3053 = float2(f16tof32((v3052) & 65535u), f16tof32((v3052) >> 16u)).x; // F3861
    if (!qcm_rare1a_e_finite(v3053)) {r.issues=4u;return r;}

    uint v3054 = primitive.packed225.w;
    uint v3055 = v3054 & 65535u; // F3863
    precise float v3056 = float2(f16tof32((v3055) & 65535u), f16tof32((v3055) >> 16u)).x; // F3864
    if (!qcm_rare1a_e_finite(v3056)) {r.issues=4u;return r;}
    precise float v3057 = v3037 * v3028; // F3865
    if (!qcm_rare1a_e_finite(v3057)) {r.issues=4u;return r;}
    precise float v3058 = v3039 * v3029; // F3866
    if (!qcm_rare1a_e_finite(v3058)) {r.issues=4u;return r;}
    precise float v3059 = v3041 * v3030; // F3867
    if (!qcm_rare1a_e_finite(v3059)) {r.issues=4u;return r;}

    bool v239 = primitive.simple239;precise float v245 = primitive.ramp245;precise float v251 = primitive.reciprocal251;
    precise float v3083 = 0.0;
    if (!v239) {
    precise float v3061 = v245 + 1.000000e+00; // F3871
    if (!qcm_rare1a_e_finite(v3061)) {r.issues=4u;return r;}
    precise float v3062 = v3043 * v3061; // F3872
    if (!qcm_rare1a_e_finite(v3062)) {r.issues=4u;return r;}
    precise float v3063 = v3062 - v245; // F3873
    if (!qcm_rare1a_e_finite(v3063)) {r.issues=4u;return r;}
    precise float v3064 = clamp(v3063,0.0,1.0); // F3874
    if (!qcm_rare1a_e_finite(v3064)) {r.issues=4u;return r;}
    precise float v3065 = v2834 * v251; // F3875
    if (!qcm_rare1a_e_finite(v3065)) {r.issues=4u;return r;}
    precise float v3066 = clamp(v3065,0.0,1.0); // F3876
    if (!qcm_rare1a_e_finite(v3066)) {r.issues=4u;return r;}
    precise float v3067 = v3061 - v3064; // F3877
    if (!qcm_rare1a_e_finite(v3067)) {r.issues=4u;return r;}
    precise float v3068 = clamp(v3067,0.0,1.0); // F3878
    if (!qcm_rare1a_e_finite(v3068)) {r.issues=4u;return r;}
    precise float v3069 = 1.000000e+00 - v245; // F3879
    if (!qcm_rare1a_e_finite(v3069)) {r.issues=4u;return r;}
    precise float v3070 = v3069 - v3064; // F3880
    if (!qcm_rare1a_e_finite(v3070)) {r.issues=4u;return r;}
    precise float v3071 = clamp(v3070,0.0,1.0); // F3881
    if (!qcm_rare1a_e_finite(v3071)) {r.issues=4u;return r;}
    precise float v3072 = v3068 - v3071; // F3882
    if (!qcm_rare1a_e_finite(v3072)) {r.issues=4u;return r;}
    precise float v3073 = v3066 - v3071; // F3883
    if (!qcm_rare1a_e_finite(v3073)) {r.issues=4u;return r;}
    if (v3072==0.0) {r.issues=8u;return r;}
    precise float v3074 = v3073 / v3072; // F3884
    if (!qcm_rare1a_e_finite(v3074)) {r.issues=4u;return r;}
    precise float v3075 = clamp(v3074,0.0,1.0); // F3885
    if (!qcm_rare1a_e_finite(v3075)) {r.issues=4u;return r;}
    precise float v3076 = v3075 * 2.000000e+00; // F3886
    if (!qcm_rare1a_e_finite(v3076)) {r.issues=4u;return r;}
    precise float v3077 = 3.000000e+00 - v3076; // F3887
    if (!qcm_rare1a_e_finite(v3077)) {r.issues=4u;return r;}
    precise float v3078 = v3075 * v3075; // F3888
    if (!qcm_rare1a_e_finite(v3078)) {r.issues=4u;return r;}
    precise float v3079 = v3078 * v3077; // F3889
    if (!qcm_rare1a_e_finite(v3079)) {r.issues=4u;return r;}
        v3083=v3079;
    }else{
    precise float v3081 = v3043 * v2834; // F3893
    if (!qcm_rare1a_e_finite(v3081)) {r.issues=4u;return r;}
        v3083=v3081;
    }
    precise float v3098 = v3031;precise float v3099 = v3032;precise float v3100 = v3033;
    bool v232 = primitive.enabled232;
    if (v232) {
        precise float v3088 = asfloat(raw.prefix77.w);
    bool v3089 = v3088 != 0.000000e+00; // F3905
        if (!v3089) {
    precise float v3091 = v3047 * v3031; // F3909
    if (!qcm_rare1a_e_finite(v3091)) {r.issues=4u;return r;}
    precise float v3092 = v3091 * v3056; // F3910
    if (!qcm_rare1a_e_finite(v3092)) {r.issues=4u;return r;}
    precise float v3093 = v3050 * v3032; // F3911
    if (!qcm_rare1a_e_finite(v3093)) {r.issues=4u;return r;}
    precise float v3094 = v3093 * v3056; // F3912
    if (!qcm_rare1a_e_finite(v3094)) {r.issues=4u;return r;}
    precise float v3095 = v3053 * v3033; // F3913
    if (!qcm_rare1a_e_finite(v3095)) {r.issues=4u;return r;}
    precise float v3096 = v3095 * v3056; // F3914
    if (!qcm_rare1a_e_finite(v3096)) {r.issues=4u;return r;}
            v3098=v3092;v3099=v3094;v3100=v3096;
        }
    }
    r.xy2816=float2(v2816, v2817);r.color_side2830=float3(v2830, v2831, v2832);
    r.loop_c2818=float3(v2818, v2819, v2820);r.loop_e2824=float3(v2824, v2825, v2826);
    r.weight2834=v2834;r.scalar2843=v2843;r.side_thickness2837=v2837;r.amount_scale2839=v2839;
    r.material_word2846=raw.layer[31u]; // original252.w == own byte264; original934 initial0 + select2778.
    r.prior_coverage2847=0.0; // EXEC22=0 ->1387 incoming935 initial0; distinct from layer weight2834.

    r.first.c3057=float3(v3057, v3058, v3059);r.first.additive3098=float3(v3098, v3099, v3100);
    r.first.mfp2821=float3(v2821, v2822, v2823);r.first.tx2827=float3(v2827, v2828, v2829);
    r.first.s2833=v2833;r.first.coverage3083=v3083;r.first.g2835=v2835;r.first.thickness2836=v2836;
    r.first.film2838=v2838;r.first.amount2840=v2840;r.first.modifier2841=v2841;r.first.extra2842=v2842;
    r.extinction2982=v2982;r.first.opacity2981=v2981;r.first.other2991=v2991;r.first.mask2912=v2912;
    r.first.extra2879=v2879;r.first.other2844=v2844;r.first.other2845=v2845;
    r.first.computed=1u;r.computed=1u;return r;
}


qcm_Rare1aFNoisePlan qcm_rare1a_f_noise_plan(float2 screen151, float scene39z, uint k831, qcm_Rare1aEGate gate) {
    qcm_Rare1aFNoisePlan r = (qcm_Rare1aFNoisePlan)0;r.issues=qcm_rare1a_e_gate(gate,1u);if (r.issues!=0u) {return r;}
    if (k831>=4u) {r.issues=16u;return r;}
    if (!qcm_rare1a_e_finite2(screen151)||!qcm_rare1a_e_finite(scene39z)) {r.issues=4u;return r;}
    if (any(screen151<((float2)(-2147483648.0)))||any(screen151>=((float2)(2147483648.0)))) {r.issues=8u;return r;}
    int v832 = int(screen151.x);int v833 = int(screen151.y); // F1227..1228 original fptosi.
    precise float v834 = float(v832);precise float v835 = float(v833);uint v831 = k831;
    precise float v836 = float(asint(v831)); // F1231
    if (!qcm_rare1a_e_finite(v836)) {r.issues=4u;return r;}
    precise float v837 = v836 * 96.62434387207031; // F1232
    if (!qcm_rare1a_e_finite(v837)) {r.issues=4u;return r;}
    precise float v838 = v836 * 72.93955993652344; // F1233
    if (!qcm_rare1a_e_finite(v838)) {r.issues=4u;return r;}
    precise float v839 = v837 + v834; // F1234
    if (!qcm_rare1a_e_finite(v839)) {r.issues=4u;return r;}
    precise float v840 = v838 + v835; // F1235
    if (!qcm_rare1a_e_finite(v840)) {r.issues=4u;return r;}

    precise float v841 = v839%128.0;precise float v842 = v840%128.0; // F1236..1237 signed floating remainder, not frac.
    if (!qcm_rare1a_e_finite(v839)||!qcm_rare1a_e_finite(v840)||!qcm_rare1a_e_finite(v841)||!qcm_rare1a_e_finite(v842)) {r.issues=4u;return r;}
    if (v841<(-2147483648.0)||v841>=2147483648.0||v842<(-2147483648.0)||v842>=2147483648.0) {r.issues=8u;return r;}
    int v843 = int(v841);int v844 = int(v842); // F1238..1239
    precise float v847 = scene39z%64.0; // F1242
    if (!qcm_rare1a_e_finite(v847)) {r.issues=4u;return r;}
    if (v847<0.0||v847>=4294967296.0) {r.issues=8u;return r;}
    uint v848 = uint(v847);r.coord=int3(v843, v844, int(v848));r.computed=1u;return r;
}
int3 qcm_rare1a_f_load_coord(qcm_Rare1aFNoisePlan plan, uint3 extent) {
    // Invalid address carrier only; caller retains failure and never qualifies this zero.
    return select(plan.computed==1u&&plan.issues==0u&&all(plan.coord>=((int3)(0)))&&all(((uint3)(plan.coord))<extent), plan.coord, ((int3)(0)));
}
qcm_Rare1aFWeight qcm_rare1a_f_weight(float r81r, float color121, float r74r, uint flags, qcm_Rare1aEGate sample_gate) {
    qcm_Rare1aFWeight r = (qcm_Rare1aFWeight)0;r.issues=qcm_rare1a_e_gate(sample_gate,1u);if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite(r81r)||!qcm_rare1a_e_finite(color121)) {r.issues=4u;return r;}
    precise float v988 = r81r*color121; // F1416 selector0 reads inputSigId2 COLOR.x (%121), not UV.z or finished weight.
    bool v1018 = 0.0>=1.0;precise float v1019 = select(v1018, 0.0, v988); // F1452..1453 original first-iteration935=0.
    precise float v1706 = v1019; // FLAGS28/11 clear and EXEC22=0.
    precise float value1747 = v1706;
    if ((flags&1024u)!=0u) {
        if (!qcm_rare1a_e_finite(r74r)) {r.issues=4u;return r;}
        precise float v1737 = r74r;bool v1741 = (flags&8388608u)!=0u;
    bool v1742 = v1737 > 0.501960813999176; // F2296
    precise float v1743 = select(v1742, 1.000000e+00, 0.000000e+00); // F2297
    if (!qcm_rare1a_e_finite(v1743)) {r.issues=4u;return r;}
    precise float v1744 = select(v1741, v1743, v1737); // F2298
    if (!qcm_rare1a_e_finite(v1744)) {r.issues=4u;return r;}
    precise float v1745 = v1744 * v1706; // F2299
    if (!qcm_rare1a_e_finite(v1745)) {r.issues=4u;return r;}
        value1747=v1745;
    }
    if (!qcm_rare1a_e_finite(v988)||!qcm_rare1a_e_finite(value1747)) {r.issues=4u;return r;}
    r.value=value1747;r.computed=1u;return r;
}

qcm_Rare1aFGeometry qcm_rare1a_f_geometry(float2 screen129, float clip_reciprocal_w132, float camera9x, float2 camera8zw, float3 scene134, float3 scene135, float3 scene136, float3 raw_normal116, float4 raw_tangent112, float3 selfvis97, float sh_red108, bool front_facing, qcm_Rare1aEGate gate) {
    qcm_Rare1aFGeometry r = (qcm_Rare1aFGeometry)0;r.issues=qcm_rare1a_e_gate(gate,1u);if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite2(screen129)||!qcm_rare1a_e_finite(clip_reciprocal_w132)||!qcm_rare1a_e_finite(camera9x)
        ||!qcm_rare1a_e_finite2(camera8zw)||!qcm_rare1a_e_finite3(scene134)||!qcm_rare1a_e_finite3(scene135)
        ||!qcm_rare1a_e_finite3(scene136)||!qcm_rare1a_e_finite3(raw_normal116)||!qcm_rare1a_e_finite3(raw_tangent112.xyz)
        ||!qcm_rare1a_e_finite(raw_tangent112.w)||!qcm_rare1a_e_finite3(selfvis97)||!qcm_rare1a_e_finite(sh_red108)) {r.issues=4u;return r;}
    precise float v129 = screen129.x;precise float v130 = screen129.y;precise float v132 = clip_reciprocal_w132;precise float v150 = camera9x;
    precise float v112 = raw_tangent112.x;precise float v113 = raw_tangent112.y;precise float v114 = raw_tangent112.z;precise float v115 = raw_tangent112.w;
    precise float v116 = raw_normal116.x;precise float v117 = raw_normal116.y;precise float v118 = raw_normal116.z;precise float v97 = selfvis97.x;precise float v98 = selfvis97.y;precise float v99 = selfvis97.z;precise float v108 = sh_red108;
    precise float v252 = select(front_facing, 1.0, -1.0);
    precise float v151 = v150 * v129; // F479
    if (!qcm_rare1a_e_finite(v151)) {r.issues=4u;return r;}
    precise float v152 = v150 * v130; // F480
    if (!qcm_rare1a_e_finite(v152)) {r.issues=4u;return r;}
    precise float v253 = v116 * v252; // F593
    if (!qcm_rare1a_e_finite(v253)) {r.issues=4u;return r;}
    precise float v254 = v117 * v252; // F594
    if (!qcm_rare1a_e_finite(v254)) {r.issues=4u;return r;}
    precise float v255 = v118 * v252; // F595
    if (!qcm_rare1a_e_finite(v255)) {r.issues=4u;return r;}
    precise float v256 = v117 * v114; // F596
    if (!qcm_rare1a_e_finite(v256)) {r.issues=4u;return r;}
    precise float v257 = v118 * v113; // F597
    if (!qcm_rare1a_e_finite(v257)) {r.issues=4u;return r;}
    precise float v258 = v256 - v257; // F598
    if (!qcm_rare1a_e_finite(v258)) {r.issues=4u;return r;}
    precise float v259 = v118 * v112; // F599
    if (!qcm_rare1a_e_finite(v259)) {r.issues=4u;return r;}
    precise float v260 = v116 * v114; // F600
    if (!qcm_rare1a_e_finite(v260)) {r.issues=4u;return r;}
    precise float v261 = v259 - v260; // F601
    if (!qcm_rare1a_e_finite(v261)) {r.issues=4u;return r;}
    precise float v262 = v116 * v113; // F602
    if (!qcm_rare1a_e_finite(v262)) {r.issues=4u;return r;}
    precise float v263 = v117 * v112; // F603
    if (!qcm_rare1a_e_finite(v263)) {r.issues=4u;return r;}
    precise float v264 = v262 - v263; // F604
    if (!qcm_rare1a_e_finite(v264)) {r.issues=4u;return r;}
    precise float v265 = v258 * v115; // F605
    if (!qcm_rare1a_e_finite(v265)) {r.issues=4u;return r;}
    precise float v266 = v261 * v115; // F606
    if (!qcm_rare1a_e_finite(v266)) {r.issues=4u;return r;}
    precise float v267 = v264 * v115; // F607
    if (!qcm_rare1a_e_finite(v267)) {r.issues=4u;return r;}
    precise float v269 = abs(v108); // F609
    if (!qcm_rare1a_e_finite(v269)) {r.issues=4u;return r;}
    precise float v270 = v97 * v252; // F610
    if (!qcm_rare1a_e_finite(v270)) {r.issues=4u;return r;}
    precise float v271 = v98 * v252; // F611
    if (!qcm_rare1a_e_finite(v271)) {r.issues=4u;return r;}
    precise float v272 = v99 * v252; // F612
    if (!qcm_rare1a_e_finite(v272)) {r.issues=4u;return r;}
    precise float v273 = v270 * v270; // F613
    if (!qcm_rare1a_e_finite(v273)) {r.issues=4u;return r;}
    precise float v274 = v271 * v271; // F614
    if (!qcm_rare1a_e_finite(v274)) {r.issues=4u;return r;}
    precise float v275 = v274 + v273; // F615
    if (!qcm_rare1a_e_finite(v275)) {r.issues=4u;return r;}
    precise float v276 = v272 * v272; // F616
    if (!qcm_rare1a_e_finite(v276)) {r.issues=4u;return r;}
    precise float v277 = v275 + v276; // F617
    if (!qcm_rare1a_e_finite(v277)) {r.issues=4u;return r;}
    if (v277<0.0) {r.issues=8u;return r;}
    precise float v278 = sqrt(v277); // F618
    if (!qcm_rare1a_e_finite(v278)) {r.issues=4u;return r;}
    bool v279 = v278 != 0.000000e+00; // F619

    precise float v287 = 0.0;precise float v288 = 0.0;precise float v289 = 0.0;
    if (v279) {
    precise float v281 = dot(float3(v270, v271, v272),float3(v270, v271, v272)); // F623
    if (!qcm_rare1a_e_finite(v281)) {r.issues=4u;return r;}
    if (v281<=0.0) {r.issues=8u;return r;}
    precise float v282 = rsqrt(v281); // F624
    if (!qcm_rare1a_e_finite(v282)) {r.issues=4u;return r;}
    precise float v283 = v282 * v270; // F625
    if (!qcm_rare1a_e_finite(v283)) {r.issues=4u;return r;}
    precise float v284 = v282 * v271; // F626
    if (!qcm_rare1a_e_finite(v284)) {r.issues=4u;return r;}
    precise float v285 = v282 * v272; // F627
    if (!qcm_rare1a_e_finite(v285)) {r.issues=4u;return r;}
        v287=v283;v288=v284;v289=v285;
    }
    precise float v291 = camera8zw.x;precise float v292 = camera8zw.y;
    precise float v293 = v151 * 2.000000e+00; // F637
    if (!qcm_rare1a_e_finite(v293)) {r.issues=4u;return r;}
    precise float v294 = v291 * v293; // F638
    if (!qcm_rare1a_e_finite(v294)) {r.issues=4u;return r;}
    precise float v295 = v152 * 2.000000e+00; // F639
    if (!qcm_rare1a_e_finite(v295)) {r.issues=4u;return r;}
    precise float v296 = v292 * v295; // F640
    if (!qcm_rare1a_e_finite(v296)) {r.issues=4u;return r;}
    precise float v297 = 1.000000e+00 - v294; // F641
    if (!qcm_rare1a_e_finite(v297)) {r.issues=4u;return r;}
    precise float v298 = 1.000000e+00 - v296; // F642
    if (!qcm_rare1a_e_finite(v298)) {r.issues=4u;return r;}

    precise float v300 = scene134.x;precise float v301 = scene134.y;precise float v302 = scene134.z;
    precise float v303 = v297 * v300; // F647
    if (!qcm_rare1a_e_finite(v303)) {r.issues=4u;return r;}
    precise float v304 = v297 * v301; // F648
    if (!qcm_rare1a_e_finite(v304)) {r.issues=4u;return r;}
    precise float v305 = v297 * v302; // F649
    if (!qcm_rare1a_e_finite(v305)) {r.issues=4u;return r;}

    precise float v307 = scene135.x;precise float v308 = scene135.y;precise float v309 = scene135.z;
    precise float v310 = v298 * v307; // F654
    if (!qcm_rare1a_e_finite(v310)) {r.issues=4u;return r;}
    precise float v311 = v298 * v308; // F655
    if (!qcm_rare1a_e_finite(v311)) {r.issues=4u;return r;}
    precise float v312 = v298 * v309; // F656
    if (!qcm_rare1a_e_finite(v312)) {r.issues=4u;return r;}

    precise float v314 = scene136.x;precise float v315 = scene136.y;precise float v316 = scene136.z;
    precise float v317 = v310 + v314; // F661
    if (!qcm_rare1a_e_finite(v317)) {r.issues=4u;return r;}
    precise float v318 = v317 + v303; // F662
    if (!qcm_rare1a_e_finite(v318)) {r.issues=4u;return r;}
    precise float v319 = v311 + v315; // F663
    if (!qcm_rare1a_e_finite(v319)) {r.issues=4u;return r;}
    precise float v320 = v319 + v304; // F664
    if (!qcm_rare1a_e_finite(v320)) {r.issues=4u;return r;}
    precise float v321 = v312 + v316; // F665
    if (!qcm_rare1a_e_finite(v321)) {r.issues=4u;return r;}
    precise float v322 = v321 + v305; // F666
    if (!qcm_rare1a_e_finite(v322)) {r.issues=4u;return r;}
    precise float v323 = v318 * v132; // F667
    if (!qcm_rare1a_e_finite(v323)) {r.issues=4u;return r;}
    precise float v324 = v320 * v132; // F668
    if (!qcm_rare1a_e_finite(v324)) {r.issues=4u;return r;}
    precise float v325 = v322 * v132; // F669
    if (!qcm_rare1a_e_finite(v325)) {r.issues=4u;return r;}

    r.screen151=float2(v151, v152);r.position323=float3(v323, v324, v325);
    r.raw_front253=float3(v253, v254, v255);r.bitangent265=float3(v265, v266, v267);r.front252=v252;
    r.selfvis_direction287=float3(v287, v288, v289);r.sh_magnitude269=v269;r.computed=1u;return r;
}
qcm_Rare1aFGeometry qcm_rare1a_f_loop_view(qcm_Rare1aFGeometry geometry) {
    qcm_Rare1aFGeometry r = geometry;if (r.computed!=1u||r.issues!=0u) {r.issues|=1u;return r;}
    precise float v323 = r.position323.x;precise float v324 = r.position323.y;precise float v325 = r.position323.z;
    precise float v253 = r.raw_front253.x;precise float v254 = r.raw_front253.y;precise float v255 = r.raw_front253.z;
    precise float v892 = dot(float3(v323, v324, v325),float3(v323, v324, v325)); // F1296
    if (!qcm_rare1a_e_finite(v892)) {r.issues=4u;return r;}
    if (v892<=0.0) {r.issues=8u;return r;}
    precise float v893 = rsqrt(v892); // F1297
    if (!qcm_rare1a_e_finite(v893)) {r.issues=4u;return r;}
    precise float v894 = v893 * v323; // F1298
    if (!qcm_rare1a_e_finite(v894)) {r.issues=4u;return r;}
    precise float v895 = -0.000000e+00 - v894; // F1299
    if (!qcm_rare1a_e_finite(v895)) {r.issues=4u;return r;}
    precise float v896 = v893 * v324; // F1300
    if (!qcm_rare1a_e_finite(v896)) {r.issues=4u;return r;}
    precise float v897 = -0.000000e+00 - v896; // F1301
    if (!qcm_rare1a_e_finite(v897)) {r.issues=4u;return r;}
    precise float v898 = v893 * v325; // F1302
    if (!qcm_rare1a_e_finite(v898)) {r.issues=4u;return r;}
    precise float v899 = -0.000000e+00 - v898; // F1303
    if (!qcm_rare1a_e_finite(v899)) {r.issues=4u;return r;}
    precise float v900 = dot(float3(v895, v897, v899),float3(v253, v254, v255)); // F1304
    if (!qcm_rare1a_e_finite(v900)) {r.issues=4u;return r;}
    r.negative_view895=float3(v895, v897, v899);r.positive_view894=float3(v894, v896, v898);r.nv900=v900;return r;
}
qcm_Rare1aPFirstNormal qcm_rare1a_f_world_normal(float2 xy2816, qcm_Rare1aFGeometry geometry, float4 raw_tangent112, uint raw_r8y, qcm_Rare1aEGate geometry_gate, qcm_Rare1aEGate local_normal_gate, qcm_Rare1aEGate raw_gate) {
    qcm_Rare1aPFirstNormal r = (qcm_Rare1aPFirstNormal)0;
    r.issues=qcm_rare1a_e_gate(geometry_gate,1u)|qcm_rare1a_e_gate(local_normal_gate,1u)|qcm_rare1a_e_gate(raw_gate,2u);
    if (r.issues!=0u) {return r;}
    r.issues|=geometry.issues;if (geometry.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite2(xy2816)||!qcm_rare1a_e_finite3(raw_tangent112.xyz)||!qcm_rare1a_e_finite(raw_tangent112.w)) {r.issues=4u;return r;}
    precise float v112 = raw_tangent112.x;precise float v113 = raw_tangent112.y;precise float v114 = raw_tangent112.z;
    precise float v252 = geometry.front252;precise float v253 = geometry.raw_front253.x;precise float v254 = geometry.raw_front253.y;precise float v255 = geometry.raw_front253.z;
    precise float v265 = geometry.bitangent265.x;precise float v266 = geometry.bitangent265.y;precise float v267 = geometry.bitangent265.z;
    precise float v2816 = xy2816.x;precise float v2817 = xy2816.y;
    precise float v3101 = dot(float2(v2816, v2817),float2(v2816, v2817)); // F3921
    precise float v3102 = v3101 * 0.6000000238418579; // F3922
    precise float v3103 = 1.0 - v3102; // F3923
    precise float v3104 = dot(float3(v2816, v2817, v3103),float3(v2816, v2817, v3103)); // F3924
    if (!qcm_rare1a_e_finite(v3101)||!qcm_rare1a_e_finite(v3102)||!qcm_rare1a_e_finite(v3103)||!qcm_rare1a_e_finite(v3104)
        ||!qcm_rare1a_e_finite3(float3(v253, v254, v255))||!qcm_rare1a_e_finite3(float3(v265, v266, v267))) {r.issues=4u;return r;}
    if (v3104<=0.0) {r.issues=8u;return r;}
    precise float v3105 = rsqrt(v3104); // F3925
    precise float v3106 = v3105 * v2816;precise float v3107 = v3105 * v2817;precise float v3108 = v3103 * v3105; // F3926..3928
    uint v3109 = raw_r8y & 4096u;bool v3110 = v3109 != 0u;bool v3111 = v252 < 0.0;bool v3112 = v3111 && v3110; // F3929..3932
    precise float v3113 = select(v3112, -1.0, 1.0); // F3933
    precise float v3114 = v3113 * v112;precise float v3115 = v3113 * v113;precise float v3116 = v3113 * v114; // F3934..3936
    precise float v3117 = v3113 * v265;precise float v3118 = v3113 * v266;precise float v3119 = v3113 * v267; // F3937..3939
    precise float v3120 = v3108 * v253;precise float v3121 = v3108 * v254;precise float v3122 = v3108 * v255; // F3940..3942
    precise float v3123 = v3106 * v3114;precise float v3124 = v3106 * v3115;precise float v3125 = v3106 * v3116; // F3943..3945
    precise float v3126 = v3123 + v3120;precise float v3127 = v3124 + v3121;precise float v3128 = v3125 + v3122; // F3946..3948
    precise float v3129 = v3107 * v3117;precise float v3130 = v3107 * v3118;precise float v3131 = v3107 * v3119; // F3949..3951
    precise float v3132 = v3126 + v3129;precise float v3133 = v3127 + v3130;precise float v3134 = v3128 + v3131; // F3952..3954
    precise float v3135 = dot(float3(v3132, v3133, v3134),float3(v3132, v3133, v3134)); // F3955
    if (!qcm_rare1a_e_finite(v3105)||!qcm_rare1a_e_finite3(float3(v3106, v3107, v3108))
        ||!qcm_rare1a_e_finite3(float3(v3114, v3115, v3116))||!qcm_rare1a_e_finite3(float3(v3117, v3118, v3119))
        ||!qcm_rare1a_e_finite3(float3(v3120, v3121, v3122))||!qcm_rare1a_e_finite3(float3(v3123, v3124, v3125))
        ||!qcm_rare1a_e_finite3(float3(v3126, v3127, v3128))||!qcm_rare1a_e_finite3(float3(v3129, v3130, v3131))
        ||!qcm_rare1a_e_finite3(float3(v3132, v3133, v3134))||!qcm_rare1a_e_finite(v3135)) {r.issues=4u;return r;}
    if (v3135<=0.0) {r.issues=8u;return r;}
    precise float v3136 = rsqrt(v3135); // F3956
    precise float v3137 = v3132 * v3136;precise float v3138 = v3133 * v3136;precise float v3139 = v3134 * v3136; // F3957..3959
    if (!qcm_rare1a_e_finite(v3136)||!qcm_rare1a_e_finite3(float3(v3137, v3138, v3139))) {r.issues=4u;return r;}
    r.normal3137=float3(v3137, v3138, v3139);r.raw_front253=float3(v253, v254, v255);
    r.bitangent265=float3(v265, v266, v267);r.computed=1u;return r;
}