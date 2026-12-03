// Private registered own PS582 finite source-order material leaf.
// requires: qcm_ps582_own_emission
// Native PS582 source-order UV formulas with explicit unsupported feature branches.
// Original native runtime/descriptor/quad and final RT remain unverified.

struct qcm_ps582_uv_RawInput {
    uint word148;
    uint word152;
    uint word156;
    uint word200;
    uint word208;
    uint word212;
    uint word216;
    uint word236;
    uint word284;
    qcm_ps582_e_Gate gate;
};
qcm_ps582_uv_RawInput qcm_ps582_uv_RawInput_make(uint word148, uint word152, uint word156, uint word200, uint word208, uint word212, uint word216, uint word236, uint word284, qcm_ps582_e_Gate gate) { qcm_ps582_uv_RawInput result_struct = {word148, word152, word156, word200, word208, word212, word216, word236, word284, gate}; return result_struct; }
struct qcm_ps582_uv_Raw {
    uint issues; uint computed;
    uint flags140; uint exec144;
    uint runtime_count663; uint layer703;
    qcm_ps582_uv_RawInput words;
};
struct qcm_ps582_uv_Offsets {
    uint issues; uint computed;
    // %855/%857 -> %962/%raw152 963; since selected EXEC mask67108864 is clear.
    float2 offsets962_963;
    // %969 conversion executes before the select, even when its result is not selected.
    float signed_index969;
    // %970 -> %exact 1156;selected EXEC mask4194304 bypasses the intervening prepass.
    float frame1156;
};
struct qcm_ps582_uv_Result {
    uint issues; uint computed;
    float2 uv1385_1386;
    // Preserve decoded, executed values even though the selected branches don't use them.
    float2 atlas_cells1246_1247;
    float frame_speed1259;
    float frame_start1264;
    float warp_scale1274;
};

qcm_ps582_uv_Raw qcm_ps582_uv_raw(qcm_ps582_e_ProfileInput p, qcm_ps582_uv_RawInput x,
    qcm_ps582_e_Word runtime_count663, qcm_ps582_e_Word layer703) {
    qcm_ps582_uv_Raw r = (qcm_ps582_uv_Raw)0;
    qcm_ps582_e_Profile own = qcm_ps582_e_profile(p);
    r.issues = own.issues | qcm_ps582_e_gate(x.gate)
        | qcm_ps582_e_gate(runtime_count663.gate) | qcm_ps582_e_gate(layer703.gate);
    if ((own.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    // File layout count1 cannot establish the independently loaded runtime count.
    // This leaf supports only the first active slot, without imposing an upper list cap.
    if ((runtime_count663.value == 0u || layer703.value != 0u)) {
        r.issues = qcm_ps582_e_PROFILE;
        return r;
    }
    // Current packed source words. Supported UV feature/atlas branches and
    // half domains are checked by offsets/produce below; no material tuple selects them.
    r.flags140 = p.flags_exec.x;
    r.exec144 = p.flags_exec.y;
    r.runtime_count663 = runtime_count663.value;
    r.layer703 = layer703.value;
    r.words = x;
    r.computed = 1u;
    return r;
}

qcm_ps582_uv_Offsets qcm_ps582_uv_offsets(qcm_ps582_uv_Raw x,
    qcm_ps582_e_Word scope_flags862, qcm_ps582_e_Word scope_frame966) {
    qcm_ps582_uv_Offsets r = (qcm_ps582_uv_Offsets)0;
    r.issues = x.issues;
    if ((x.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    // F1238..1242 %853..857. These original half conversions precede the t8 scope reloads.
    uint low854 = x.words.word152 & 65535u;
    uint high856 = x.words.word152 >> 16u;
    r.issues = qcm_ps582_e_half_issues(low854) | qcm_ps582_e_half_issues(high856);
    if ((r.issues != 0u)) { return r; }
    precise float offset855 = qcm_ps582_e_half2(low854).x;
    precise float offset857 = qcm_ps582_e_half2(high856).x;
    // F1245..1247 %860..862 and F1365..1371 %964..970: two independent t8/space1
    // structured instance buffer endpoints at byte192 + 4*layer and byte20 + 24*layer.
    // Actual pure implementation has layer0 qualification; caller performs these original loads.
    r.issues = qcm_ps582_e_gate(scope_flags862.gate) | qcm_ps582_e_gate(scope_frame966.gate);
    if ((r.issues != 0u)) { return r; }
    if (((x.exec144 & 67108864u) != 0u || (x.exec144 & 4194304u) != 0u)) {
        // Out-of-profile overlay/prepass needs independent original producers, not neutral values.
        r.issues = qcm_ps582_e_UNSUPPORTED;
        return r;
    }
    // Original signed int -> float conversion; every int is finite, with normal F32 rounding.
    precise float index969 = float(asint(scope_frame966.value));
    precise float selected970 = select((scope_flags862.value & 32u) != 0u, index969, -1.0);
    r.offsets962_963 = float2(offset855, offset857);
    r.signed_index969 = index969;
    r.frame1156 = selected970;
    r.computed = 1u;
    return r;
}

qcm_ps582_uv_Result qcm_ps582_uv_produce(qcm_ps582_uv_Raw x, qcm_ps582_uv_Offsets offsets,
    qcm_ps582_e_Vec2 texcoords0_xy, qcm_ps582_e_Scalar scene504_w) {
    qcm_ps582_uv_Result r = (qcm_ps582_uv_Result)0;
    r.issues = x.issues | offsets.issues;
    if ((x.computed != 1u || offsets.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    // %1160 is FLAGS@140; %1176 is EXEC@144. They are different loads and domains.
    // Exact selected FLAGS mask2097152 clear selects %93/%94 (TEXCOORDS0.xy).
    // Exact selected EXEC mask64 clear skips %1179..1209 (word220/224 optional transform).
    // Exact selected EXEC mask4194304 clear selects packed148 scale, not literal scale1.
    // Exact selected EXEC mask256 clear skips %1294..1331 projection warp.
    if (((x.flags140 & 2097152u) != 0u
        || (x.exec144 & (64u | 4194304u | 256u | 1073741824u)) != 0u)) {
        r.issues = qcm_ps582_e_UNSUPPORTED;
        return r;
    }
    r.issues = qcm_ps582_e_gate(texcoords0_xy.gate);
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite2(texcoords0_xy.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // %1173/%1174 then %1211/%1212: optional transform not selected.
    precise float u1173 = texcoords0_xy.value.x;
    precise float v1174 = texcoords0_xy.value.y;

    // F1658..1665 %1217..1224 and F1671..1675 %1228..1232: preserve separate reload
    // purposes and the exact shift/mask, including the original bounded nuw/nsw <<5.
    uint3 packed_scale = qcm_ps582_e_packed_halfwords(x.words.word148);
    r.issues = qcm_ps582_e_half_issues(packed_scale.x) | qcm_ps582_e_half_issues(packed_scale.y);
    if ((r.issues != 0u)) { return r; }
    precise float u1221 = qcm_ps582_e_half2(packed_scale.x).x;
    precise float v1224 = qcm_ps582_e_half2(packed_scale.y).x;
    r.issues = qcm_ps582_e_half_issues(packed_scale.z);
    if ((r.issues != 0u)) { return r; }
    precise float angle1232 = qcm_ps582_e_half2(packed_scale.z).x;

    // F1676..1682 %1233..1239: raw216 both halves.
    uint scale_low1236 = x.words.word216 & 65535u;
    uint scale_high1238 = x.words.word216 >> 16u;
    r.issues = qcm_ps582_e_half_issues(scale_low1236) | qcm_ps582_e_half_issues(scale_high1238);
    if ((r.issues != 0u)) { return r; }
    precise float u1237 = qcm_ps582_e_half2(scale_low1236).x;
    precise float v1239 = qcm_ps582_e_half2(scale_high1238).x;
    // F1683..1690 %1240..1247: convert both atlas dimensions even when no subdivision follows.
    uint first1244 = (x.words.word156 >> 16u) & 255u;
    uint second1245 = x.words.word156 >> 24u;
    precise float cells1246 = float(first1244);
    precise float cells1247 = float(second1245);
    // F1691..1697 %1248..1254: packed scroll212.
    uint scroll_low1251 = x.words.word212 & 65535u;
    uint scroll_high1253 = x.words.word212 >> 16u;
    r.issues = qcm_ps582_e_half_issues(scroll_low1251) | qcm_ps582_e_half_issues(scroll_high1253);
    if ((r.issues != 0u)) { return r; }
    precise float u1252 = qcm_ps582_e_half2(scroll_low1251).x;
    precise float v1254 = qcm_ps582_e_half2(scroll_high1253).x;
    // F1698..1702 %1255..1259: frame speed200 high half executes before the atlas branch.
    uint speed_high1258 = x.words.word200 >> 16u;
    r.issues = qcm_ps582_e_half_issues(speed_high1258);
    if ((r.issues != 0u)) { return r; }
    precise float frame1259 = qcm_ps582_e_half2(speed_high1258).x;
    // F1703..1707 %1260..1264: frame start284 low half also executes unconditionally here.
    uint frame_low1263 = x.words.word284 & 65535u;
    r.issues = qcm_ps582_e_half_issues(frame_low1263);
    if ((r.issues != 0u)) { return r; }
    precise float start1264 = qcm_ps582_e_half2(frame_low1263).x;
    // F1708..1712 %1265..1269: angular speed208 high half.
    uint angle_high1268 = x.words.word208 >> 16u;
    r.issues = qcm_ps582_e_half_issues(angle_high1268);
    if ((r.issues != 0u)) { return r; }
    precise float angular1269 = qcm_ps582_e_half2(angle_high1268).x;
    // F1713..1717 %1270..1274: warp scale236 low half still decodes with mask256 clear.
    uint warp_low1273 = x.words.word236 & 65535u;
    r.issues = qcm_ps582_e_half_issues(warp_low1273);
    if ((r.issues != 0u)) { return r; }
    precise float warp1274 = qcm_ps582_e_half2(warp_low1273).x;

    // F1722..1736 %1279..1293. Never elide these products/frac/trig because actual speeds are0.
    r.issues = qcm_ps582_e_gate(scene504_w.gate);
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite(scene504_w.value) || !qcm_ps582_e_finite2(offsets.offsets962_963))) {
        r.issues = qcm_ps582_e_NONFINITE;
        return r;
    }
    precise float time1281 = scene504_w.value * u1252;
    if ((!qcm_ps582_e_finite(time1281))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float frac1282 = frac(time1281);
    precise float origin1283 = frac1282 + offsets.offsets962_963.x;
    if ((!qcm_ps582_e_finite(frac1282) || !qcm_ps582_e_finite(origin1283))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float time1284 = scene504_w.value * v1254;
    if ((!qcm_ps582_e_finite(time1284))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float frac1285 = frac(time1284);
    precise float origin1286 = frac1285 + offsets.offsets962_963.y;
    if ((!qcm_ps582_e_finite(frac1285) || !qcm_ps582_e_finite(origin1286))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float time1287 = scene504_w.value * angular1269;
    if ((!qcm_ps582_e_finite(time1287))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float frac1288 = frac(time1287);
    precise float turn1289 = frac1288 * asfloat(0x40c90fdbu); // Original 0x401921FB60000000.
    precise float angle1290 = turn1289 + angle1232;
    if ((!qcm_ps582_e_finite(frac1288) || !qcm_ps582_e_finite(turn1289) || !qcm_ps582_e_finite(angle1290))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float sin1291 = sin(angle1290);
    precise float cos1292 = cos(angle1290);
    precise float negsin1293 = asfloat(0x80000000u) - sin1291;
    if ((!qcm_ps582_e_finite(sin1291) || !qcm_ps582_e_finite(cos1292) || !qcm_ps582_e_finite(negsin1293))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }

    // F1784..1797 %1333..1346: mask256 clear selects the original %1173/%1174 values.
    precise float centre1335 = u1173 + (-0.5);
    precise float centre1336 = v1174 + (-0.5);
    if ((!qcm_ps582_e_finite2(float2(centre1335, centre1336)))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float prescale1337 = centre1335 * u1237;
    precise float prescale1338 = centre1336 * v1239;
    if ((!qcm_ps582_e_finite2(float2(prescale1337, prescale1338)))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float recentre1339 = prescale1337 + 0.5;
    precise float recentre1340 = prescale1338 + 0.5;
    if ((!qcm_ps582_e_finite2(float2(recentre1339, recentre1340)))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float scaled1341 = recentre1339 * u1221;
    precise float scaled1342 = recentre1340 * v1224;
    if ((!qcm_ps582_e_finite2(float2(scaled1341, scaled1342)))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float product1343 = scaled1341 * cos1292;
    if ((!qcm_ps582_e_finite(product1343))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float rotated1344 = mad(negsin1293, scaled1342, product1343);
    if ((!qcm_ps582_e_finite(rotated1344))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float product1345 = scaled1341 * sin1291;
    if ((!qcm_ps582_e_finite(product1345))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float rotated1346 = mad(cos1292, scaled1342, product1345);
    if ((!qcm_ps582_e_finite(rotated1346))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // F1798..1799 %1347/%1348; origin is added after rotation, not before.
    precise float final1347 = origin1283 + rotated1344;
    precise float final1348 = origin1286 + rotated1346;
    if ((!qcm_ps582_e_finite2(float2(final1347, final1348)))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // F1800..1803 %1349..1351: exact actual 1/1 cells do not select %1352..1377.
    // Do not accept a different packed record and invent a cap or substitute frame0.
    bool atlas1349 = cells1246 > 1.0;
    bool atlas1350 = cells1247 > 1.0;
    if ((atlas1349 || atlas1350)) { r.issues = qcm_ps582_e_UNSUPPORTED; return r; }
    // %1379/%1380 copy %1347/%1348; exact EXEC bit30 clear skips final Saturate.
    r.uv1385_1386 = float2(final1347, final1348);
    r.atlas_cells1246_1247 = float2(cells1246, cells1247);
    r.frame_speed1259 = frame1259;
    r.frame_start1264 = start1264;
    r.warp_scale1274 = warp1274;
    r.computed = 1u;
    return r;
}
