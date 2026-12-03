// Complete value records and forward-used function declarations.
struct qcm_940147_raw { uint4 w[13]; };
struct qcm_940147_local { float v[30]; float season; float season_complement; float mode; };
struct qcm_940147_buckets { float3 diffuse; float3 specular; };
struct qcm_940147_qframe { float3 normal; float3 tangent; float handedness; };
qcm_940147_raw qcm_940147_raw_make(uint4 w[13]);
qcm_940147_local qcm_940147_local_make(float v[30], float season, float season_complement, float mode);
qcm_940147_buckets qcm_940147_buckets_make(float3 diffuse, float3 specular);
qcm_940147_qframe qcm_940147_qframe_make(float3 normal, float3 tangent, float handedness);
float qcm_940147_sat(float x);
float3 qcm_940147_pack3(uint w);
float2 qcm_940147_uv(float2 uv, qcm_940147_raw r);
qcm_940147_local qcm_940147_apply_layer(qcm_940147_raw r, float4 samples[6], float actual_a, float season, float season_complement);
float3 qcm_940147_rgb(qcm_940147_local c);
float3 qcm_940147_mfp(qcm_940147_local c);
float3 qcm_940147_emission(qcm_940147_local c);
float3 qcm_940147_latent(qcm_940147_local c);
float3 qcm_940147_tint(qcm_940147_local c);
float3 qcm_940147_diffuse(qcm_940147_local c);
float3 qcm_940147_f0(qcm_940147_local c);
float3 qcm_940147_incoming_tint(qcm_940147_local c, float cosine);
qcm_940147_buckets qcm_940147_capped(qcm_940147_local c, qcm_940147_buckets b);
qcm_940147_qframe qcm_940147_qframe_decode(uint word);
// Own PS940147 material-local DAG; every admitted word/nullable joint is exact-gated by the own Rust predicate.
// DirectMappedNativeBanks and named finite services replace descriptor/writer contexts; no donor shader semantics.

qcm_940147_raw qcm_940147_raw_make(uint4 w[13]) { qcm_940147_raw result_struct = (qcm_940147_raw)0; for(uint element=0u;element<13u;++element) result_struct.w[element] = w[element]; return result_struct; }

qcm_940147_local qcm_940147_local_make(float v[30], float season, float season_complement, float mode) { qcm_940147_local result_struct = (qcm_940147_local)0; for(uint element=0u;element<30u;++element) result_struct.v[element] = v[element]; result_struct.season = season; result_struct.season_complement = season_complement; result_struct.mode = mode; return result_struct; }

qcm_940147_buckets qcm_940147_buckets_make(float3 diffuse, float3 specular) { qcm_940147_buckets result_struct = {diffuse, specular}; return result_struct; }

qcm_940147_qframe qcm_940147_qframe_make(float3 normal, float3 tangent, float handedness) { qcm_940147_qframe result_struct = {normal, tangent, handedness}; return result_struct; }
float qcm_940147_sat(float x) {return clamp(x,0.0,1.0);}
float3 qcm_940147_pack3(uint w) {
 return float3(float2(f16tof32(((w<<4u)&0x7ff0u) & 65535u), f16tof32(((w<<4u)&0x7ff0u) >> 16u)).x, float2(f16tof32(((w>>7u)&0x7ff0u) & 65535u), f16tof32(((w>>7u)&0x7ff0u) >> 16u)).x, float2(f16tof32(((w>>22u)<<5u) & 65535u), f16tof32(((w>>22u)<<5u) >> 16u)).x);
}
float2 qcm_940147_uv(float2 uv, qcm_940147_raw r) {
 // Own %764..813: alternate/parallax/secondary/clamp clear; tile counts1x1 dominate atlas speed1 dead.
 // Keep centered zoom and unwrapped coordinates, including UV>1; no unconditional frac/clamp shortcut.
 precise float2 zoom = float2(f16tof32((r.w[7].w) & 65535u), f16tof32((r.w[7].w) >> 16u));precise float2 centered = uv-((float2)(0.5));precise float2 zoomed = centered*zoom;
 precise float2 recentered = zoomed+((float2)(0.5));precise float2 scale = qcm_940147_pack3(r.w[3].z).xy;
 precise float angle = qcm_940147_pack3(r.w[3].z).z;precise float cosine = cos(angle);precise float sine = sin(angle);
 precise float2 scaled = recentered*scale;
 precise float x = scaled.x*cosine-scaled.y*sine;precise float y = scaled.x*sine+scaled.y*cosine;
 return float2(x, y)+float2(f16tof32((r.w[3].w) & 65535u), f16tof32((r.w[3].w) >> 16u));
}
qcm_940147_local qcm_940147_apply_layer(qcm_940147_raw r, float4 samples[6], float actual_a, float season, float season_complement) {
 precise float eager = samples[0].r*actual_a;
 precise float3 emission = ((float3)(0.0));
 if ((r.w[3].x&512u)!=0u) { emission=qcm_940147_pack3(r.w[5].y)*samples[5].rgb; }
 // CB3[30].x=1 and exposure CB3[4].x=1 are explicit finite leaves, not original frame observations.
 float s_1252 = samples[1u][0u];
 uint s_1276 = asuint(s_1252);
 uint s_1277 = asuint(asint(s_1276) >> (1u & 31u));
 uint s_1278 = (1597463174u - s_1277);
 float s_1279 = asfloat(s_1278);
 float s_1281 = (s_1279 * 0.5);
 float s_1280 = (s_1279 * s_1252);
 float s_1282 = (s_1281 * s_1280);
 float s_1283 = (1.5 - s_1282);
 float s_1284 = (s_1283 * s_1280);
 uint s_1002 = r.w[6u][1u];
 uint s_1003 = (s_1002 & 255u);
 float s_1004 = float(s_1003);
 float s_1005 = (s_1004 * asfloat(0x3b808081u));
 float s_1303 = (s_1284 - s_1005);
 uint s_1033 = r.w[6u][2u];
 uint s_1034 = (s_1033 & 65535u);
 float s_1035 = float2(f16tof32((s_1034) & 65535u), f16tof32((s_1034) >> 16u)).x;
 float s_1306 = (s_1303 * s_1035);
 uint s_1017 = r.w[6u][0u];
 uint s_1018 = (s_1017 & 255u);
 float s_1019 = float(s_1018);
 float s_1020 = (s_1019 * asfloat(0x3b808081u));
 float s_1309 = (s_1306 + s_1020);
 float s_1312 = clamp(s_1309, 0.0, 1.0);
 float s_1315 = (s_1312 * s_1312);
 float s_1318 = (s_1315 - s_1252);
 float s_1321 = (s_1318 * 1.0);
 float s_1324 = (s_1321 + s_1252);
 float s_1253 = samples[1u][1u];
 uint s_1285 = asuint(s_1253);
 uint s_1286 = asuint(asint(s_1285) >> (1u & 31u));
 uint s_1287 = (1597463174u - s_1286);
 float s_1288 = asfloat(s_1287);
 float s_1290 = (s_1288 * 0.5);
 float s_1289 = (s_1288 * s_1253);
 float s_1291 = (s_1290 * s_1289);
 float s_1292 = (1.5 - s_1291);
 float s_1293 = (s_1292 * s_1289);
 uint s_1006 = (s_1002 >> 8u);
 uint s_1007 = (s_1006 & 255u);
 float s_1008 = float(s_1007);
 float s_1009 = (s_1008 * asfloat(0x3b808081u));
 float s_1304 = (s_1293 - s_1009);
 uint s_1036 = (s_1033 >> 16u);
 float s_1037 = float2(f16tof32((s_1036) & 65535u), f16tof32((s_1036) >> 16u)).x;
 float s_1307 = (s_1304 * s_1037);
 uint s_1021 = (s_1017 >> 8u);
 uint s_1022 = (s_1021 & 255u);
 float s_1023 = float(s_1022);
 float s_1024 = (s_1023 * asfloat(0x3b808081u));
 float s_1310 = (s_1307 + s_1024);
 float s_1313 = clamp(s_1310, 0.0, 1.0);
 float s_1316 = (s_1313 * s_1313);
 float s_1319 = (s_1316 - s_1253);
 float s_1322 = (s_1319 * 1.0);
 float s_1325 = (s_1322 + s_1253);
 float s_1254 = samples[1u][2u];
 uint s_1294 = asuint(s_1254);
 uint s_1295 = asuint(asint(s_1294) >> (1u & 31u));
 uint s_1296 = (1597463174u - s_1295);
 float s_1297 = asfloat(s_1296);
 float s_1299 = (s_1297 * 0.5);
 float s_1298 = (s_1297 * s_1254);
 float s_1300 = (s_1299 * s_1298);
 float s_1301 = (1.5 - s_1300);
 float s_1302 = (s_1301 * s_1298);
 uint s_1010 = (s_1002 >> 16u);
 uint s_1011 = (s_1010 & 255u);
 float s_1012 = float(s_1011);
 float s_1013 = (s_1012 * asfloat(0x3b808081u));
 float s_1305 = (s_1302 - s_1013);
 uint s_1039 = r.w[6u][3u];
 uint s_1040 = (s_1039 & 65535u);
 float s_1041 = float2(f16tof32((s_1040) & 65535u), f16tof32((s_1040) >> 16u)).x;
 float s_1308 = (s_1305 * s_1041);
 uint s_1025 = (s_1017 >> 16u);
 uint s_1026 = (s_1025 & 255u);
 float s_1027 = float(s_1026);
 float s_1028 = (s_1027 * asfloat(0x3b808081u));
 float s_1311 = (s_1308 + s_1028);
 float s_1314 = clamp(s_1311, 0.0, 1.0);
 float s_1317 = (s_1314 * s_1314);
 float s_1320 = (s_1317 - s_1254);
 float s_1323 = (s_1320 * 1.0);
 float s_1326 = (s_1323 + s_1254);
 float s_1390 = ((s_1324 * asfloat(0x3e59b3d0u)) + (s_1325 * asfloat(0x3f371759u)) + (s_1326 * asfloat(0x3d93dd98u)));
 precise float3 normalized_cd = ((float3)(1.0));
 if (s_1390>asfloat(0x33ff8cf1u)) { precise float inverse = 1.0/s_1390;normalized_cd=clamp(float3(s_1324, s_1325, s_1326)*inverse,((float3)(0.0)),((float3)(1.0))); }
 float s_1426 = samples[2u][1u];
 float s_1441 = (s_1426 + -0.5);
 uint s_1064 = r.w[4u][1u];
 uint s_1434 = (s_1064 >> 16u);
 uint s_1435 = (s_1434 & 255u);
 float s_1436 = float(s_1435);
 float s_1437 = (s_1436 * asfloat(0x3b808080u));
 float s_1443 = (s_1441 * s_1437);
 float s_1445 = (s_1443 + 0.5);
 float s_1447 = (s_1445 * 2.0);
 float s_1448 = (s_1447 + -1.0);
 float s_1428 = samples[2u][3u];
 float s_1442 = (s_1428 + -0.5);
 float s_1444 = (s_1442 * s_1437);
 float s_1446 = (s_1444 + 0.5);
 float s_1449 = (s_1446 * 2.0);
 float s_1450 = (s_1449 + -1.0);
 float s_1451 = (s_1448 + s_1450);
 float s_1452 = (s_1451 * 0.5);
 float s_1453 = (s_1448 - s_1450);
 float s_1454 = (s_1453 * 0.5);
 float s_1455 = abs(s_1452);
 float s_1456 = (1.0 - s_1455);
 float s_1457 = abs(s_1454);
 float s_1458 = (s_1456 - s_1457);
 float s_1459 = ((s_1452 * s_1452) + (s_1454 * s_1454) + (s_1458 * s_1458));
 float s_1460 = rsqrt(s_1459);
 float s_1461 = (s_1452 * s_1460);
 float s_1462 = (s_1454 * s_1460);
 float s_1473 = ((s_1461 * 1.0) + (s_1462 * 0.0));
 float s_1474 = ((s_1461 * 0.0) + (s_1462 * 1.0));
 uint s_1120 = r.w[11u][1u];
 uint s_1121 = (s_1120 << 4u);
 uint s_1122 = (s_1121 & 32752u);
 float s_1123 = float2(f16tof32((s_1122) & 65535u), f16tof32((s_1122) >> 16u)).x;
 float s_1528 = (normalized_cd.x - s_1123);
 uint s_1114 = r.w[5u][0u];
 uint s_1115 = (s_1114 >> 24u);
 float s_1116 = float(s_1115);
 float s_1117 = (s_1116 * asfloat(0x3b808081u));
 float s_1531 = (s_1528 * s_1117);
 float s_1534 = (s_1531 + s_1123);
 uint s_1124 = (s_1120 >> 7u);
 uint s_1125 = (s_1124 & 32752u);
 float s_1126 = float2(f16tof32((s_1125) & 65535u), f16tof32((s_1125) >> 16u)).x;
 float s_1529 = (normalized_cd.y - s_1126);
 float s_1532 = (s_1529 * s_1117);
 float s_1535 = (s_1532 + s_1126);
 uint s_1127 = (s_1120 >> 22u);
 uint s_1128 = (s_1127 << 5u);
 float s_1129 = float2(f16tof32((s_1128) & 65535u), f16tof32((s_1128) >> 16u)).x;
 float s_1530 = (normalized_cd.z - s_1129);
 float s_1533 = (s_1530 * s_1117);
 float s_1536 = (s_1533 + s_1129);
 float s_1487 = samples[4u][3u];
 uint s_1056 = r.w[5u][2u];
 uint s_1095 = (s_1056 << 4u);
 uint s_1096 = (s_1095 & 32752u);
 float s_1097 = float2(f16tof32((s_1096) & 65535u), f16tof32((s_1096) >> 16u)).x;
 float s_1502 = (s_1487 * s_1097);
 float s_1503 = max(s_1502, asfloat(0x3b808081u));
 uint s_1606 = r.w[0u][1u];
 uint s_1607 = (s_1606 & 4194304u);
 bool s_1608 = (s_1607 != 0u);
 float s_1609 = select(s_1608, s_1503, 1.0);
 uint s_1611 = r.w[5u][2u];
 uint s_1612 = (s_1611 >> 7u);
 uint s_1613 = (s_1612 & 32752u);
 float s_1614 = float2(f16tof32((s_1613) & 65535u), f16tof32((s_1613) >> 16u)).x;
 float s_1615 = (s_1609 * s_1614);
 uint s_1582 = r.w[5u][0u];
 uint s_1583 = (s_1582 & 255u);
 float s_1584 = float(s_1583);
 float s_1585 = (s_1584 * asfloat(0x3b808081u));
 float s_1594 = (s_1585 * s_1585);
 float s_1578 = samples[3u][0u];
 float s_1595 = (s_1594 * s_1578);
 float s_1616 = log2(s_1595);
 float s_1619 = (s_1615 * s_1616);
 float s_1622 = exp2(s_1619);
 float s_1625 = max(s_1622, 0.0);
 uint s_1586 = (s_1582 >> 8u);
 uint s_1587 = (s_1586 & 255u);
 float s_1588 = float(s_1587);
 float s_1589 = (s_1588 * asfloat(0x3b808081u));
 float s_1596 = (s_1589 * s_1589);
 float s_1579 = samples[3u][1u];
 float s_1597 = (s_1596 * s_1579);
 float s_1617 = log2(s_1597);
 float s_1620 = (s_1615 * s_1617);
 float s_1623 = exp2(s_1620);
 float s_1626 = max(s_1623, 0.0);
 uint s_1590 = (s_1582 >> 16u);
 uint s_1591 = (s_1590 & 255u);
 float s_1592 = float(s_1591);
 float s_1593 = (s_1592 * asfloat(0x3b808081u));
 float s_1598 = (s_1593 * s_1593);
 float s_1580 = samples[3u][2u];
 float s_1599 = (s_1598 * s_1580);
 float s_1618 = log2(s_1599);
 float s_1621 = (s_1618 * s_1615);
 float s_1624 = exp2(s_1621);
 float s_1627 = max(s_1624, 0.0);
 float s_1255 = samples[1u][3u];
 uint s_994 = r.w[4u][0u];
 uint s_1267 = (s_994 & 255u);
 float s_1268 = float(s_1267);
 float s_1272 = (s_1255 * s_1268);
 uint s_1269 = (s_994 >> 8u);
 uint s_1270 = (s_1269 & 255u);
 float s_1271 = float(s_1270);
 float s_1273 = (s_1272 + s_1271);
 float s_1274 = (s_1273 * asfloat(0x3b808080u));
 uint s_1029 = (s_1017 >> 24u);
 float s_1030 = float(s_1029);
 uint s_1014 = (s_1002 >> 24u);
 float s_1015 = float(s_1014);
 float s_1327 = (s_1030 - s_1015);
 float s_1328 = (s_1327 * asfloat(0x3b808081u));
 float s_1329 = (s_1274 + s_1328);
 float s_1330 = clamp(s_1329, 0.0, 1.0);
 float s_1331 = (s_1330 - s_1274);
 float s_1332 = (s_1331 * 1.0);
 float s_1333 = (s_1332 + s_1274);
 float s_1425 = samples[2u][0u];
 uint s_1429 = (s_1064 & 255u);
 float s_1430 = float(s_1429);
 float s_1438 = (s_1425 * s_1430);
 uint s_1431 = (s_1064 >> 8u);
 uint s_1432 = (s_1431 & 255u);
 float s_1433 = float(s_1432);
 float s_1439 = (s_1438 + s_1433);
 float s_1440 = (s_1439 * asfloat(0x3b808080u));
 float s_1427 = samples[2u][2u];
 uint s_1044 = r.w[4u][2u];
 uint s_1047 = (s_1044 >> 8u);
 uint s_1048 = (s_1047 & 255u);
 float s_1049 = float(s_1048);
 float s_1391 = (s_1390 * s_1049);
 uint s_1045 = (s_1044 & 255u);
 float s_1046 = float(s_1045);
 float s_1392 = (s_1391 + s_1046);
 float s_1393 = (s_1392 * asfloat(0x3b808081u));
 float s_1394 = clamp(s_1393, 0.0, 1.0);
 float source_record_values[30] = {s_1473, s_1474, s_1324, s_1325, s_1326, 0.0, 0.0, 0.0, emission.x, emission.y, emission.z, s_1534, s_1535, s_1536, s_1625, s_1626, s_1627, s_1333, eager, s_1440, s_1427, s_1503, 0.0, 0.0, 0.0, 0.0, s_1394, 0.0, 0.0, -1.0}; return qcm_940147_local_make(source_record_values,season,season_complement,1.0);
}
float3 qcm_940147_rgb(qcm_940147_local c) {return float3(c.v[2], c.v[3], c.v[4]);}
float3 qcm_940147_mfp(qcm_940147_local c) {return float3(c.v[5], c.v[6], c.v[7]);}
float3 qcm_940147_emission(qcm_940147_local c) {return float3(c.v[8], c.v[9], c.v[10]);}
float3 qcm_940147_latent(qcm_940147_local c) {return float3(c.v[11], c.v[12], c.v[13]);}
float3 qcm_940147_tint(qcm_940147_local c) {return float3(c.v[14], c.v[15], c.v[16]);}
float3 qcm_940147_diffuse(qcm_940147_local c) {
 // Own %3095..3106, not the generic scalar-green F0 assumption.
 precise float metal = qcm_940147_sat(c.v[17]-asfloat(0x3dcccccdu))*asfloat(0x3f8e38e4u);
 precise float complement = qcm_940147_sat(1.0-metal);return clamp(qcm_940147_rgb(c)*complement,((float3)(0.0)),((float3)(1.0)));
}
float3 qcm_940147_f0(qcm_940147_local c) {
 precise float metal = qcm_940147_sat(c.v[17]-asfloat(0x3dcccccdu))*asfloat(0x3f8e38e4u);
 precise float baseline = min(c.v[17],asfloat(0x3dcccccdu));return clamp(qcm_940147_rgb(c)*metal+((float3)(baseline)),((float3)(0.0)),((float3)(1.0)));
}
float3 qcm_940147_incoming_tint(qcm_940147_local c, float cosine) {
 // Own env %13867/9223, direct %17028/16896, area %18793/18640. Each call supplies its own angle.
 precise float reciprocal = 1.0/max(cosine,asfloat(0x3a83126fu));
 return max(exp2(log2(qcm_940147_tint(c))*reciprocal),((float3)(0.0)));
}
qcm_940147_buckets qcm_940147_capped(qcm_940147_local c, qcm_940147_buckets b) {
 // Own direct19255..75 and area21182..202: separate buckets cap, then original O, then accumulation.
 return qcm_940147_buckets_make(min(b.diffuse,((float3)(32255.0)))*c.v[18],min(b.specular,((float3)(32255.0)))*c.v[18]);
}
qcm_940147_qframe qcm_940147_qframe_decode(uint word) {
 // Own VS86 %247..305: same physical primary packed QT; third column normal, first column tangent.
 precise float a = float(word&1023u)*asfloat(0x3ab53240u)+asfloat(0xbf3504f3u);
 precise float b = float((word>>10u)&1023u)*asfloat(0x3ab53240u)+asfloat(0xbf3504f3u);
 precise float c = float((word>>20u)&511u)*asfloat(0x3b355fa3u)+asfloat(0xbf3504f3u);
 precise float missing = sqrt(1.0-clamp((a*a+b*b)+c*c,0.0,1.0));precise float4 q = float4(a, b, c, missing);
 switch (word>>30u) {case 0u:{q=float4(missing, a, b, c); break; }case 1u:{q=float4(a, missing, b, c); break; }case 2u:{q=float4(a, b, missing, c); break; }default:{ break; }}
 precise float twice_y = q.y*2.0;precise float yy = twice_y*q.y;precise float twice_x = q.x*2.0;
 precise float3 tangent = float3((1.0-yy)-(q.z*q.z)*2.0, ((q.w*q.z)+(q.y*q.x))*2.0, (q.z*twice_x)-(q.w*twice_y));
 precise float3 normal = float3(((q.w*q.y)+(q.z*q.x))*2.0, (twice_y*q.z)-(q.w*twice_x), (1.0-twice_x*q.x)-yy);
 return qcm_940147_qframe_make(normal,tangent,select((word&0x20000000u)!=0u, -1.0, 1.0));
}