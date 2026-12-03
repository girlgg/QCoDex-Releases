// requires: qcm_af43_uv, qcm_af43_vertex_prior_finish
// Complete value records and forward-used function declarations.
struct qcm_Af43VSSHState {
    float4 luma; float3 irradiance; uint computed; uint issues;
};
struct qcm_Af43VSPrimaryBlend {
    float weight1148; uint computed; uint issues;
};
struct qcm_Af43VSSH9 {
    // c0,c1,c2,c3,c4,c5,c6,c7,c8 correspond to source 1371/1372/1373/1374/1375/1376/1377/1378/1379 (red).
    float3 c[9]; uint computed; uint issues;
};
struct qcm_Af43VSSelfvis {
    float3 local837;float self595;float self596;uint computed;uint issues;
};
qcm_Af43VSSHState qcm_Af43VSSHState_make(float4 luma, float3 irradiance, uint computed, uint issues);
qcm_Af43VSPrimaryBlend qcm_Af43VSPrimaryBlend_make(float weight1148, uint computed, uint issues);
qcm_Af43VSSH9 qcm_Af43VSSH9_make(float3 c[9], uint computed, uint issues);
bool qcm_af43_vs_finite4(float4 v);
qcm_Af43VSSHState qcm_af43_vs_primary_evaluate(qcm_Af43VSSH9 sh, float3 normal730_732, qcm_Af43VSPrimaryBlend blend, uint3 geometry_tags);
qcm_Af43VSSelfvis qcm_Af43VSSelfvis_make(float3 local837, float self595, float self596, uint computed, uint issues);
qcm_Af43VSSelfvis qcm_af43_vs_preview_selfvis(uint orientation499, uint selfvis160, float3 normal_after_skin768, uint3 source_tags, uint3 skin_geometry_tags);
qcm_Af43VSSH9 qcm_af43_vs_semantic_sh(float3 c[9], uint3 source_tags);
qcm_af43_VertexPrior qcm_af43_vs_semantic_prior(float3 c[9], float3 normal730, float3 normal768, uint orientation499, uint selfvis160, float4 quaternion337, uint instance1063, uint scene392_x, float scene403_x, uint3 source_tags, uint3 geometry_tags);
// UNAPPLIED source low-order SH material adapter. Current Surface geometry/quad is preview only.
// Requires qcm_af43_vertex_prior_finish; never accepts editable final seed.

qcm_Af43VSSHState qcm_Af43VSSHState_make(float4 luma, float3 irradiance, uint computed, uint issues) { qcm_Af43VSSHState result_struct = {luma, irradiance, computed, issues}; return result_struct; }


qcm_Af43VSPrimaryBlend qcm_Af43VSPrimaryBlend_make(float weight1148, uint computed, uint issues) { qcm_Af43VSPrimaryBlend result_struct = {weight1148, computed, issues}; return result_struct; }


qcm_Af43VSSH9 qcm_Af43VSSH9_make(float3 c[9], uint computed, uint issues) { qcm_Af43VSSH9 result_struct = (qcm_Af43VSSH9)0; for(uint element=0u;element<9u;++element) result_struct.c[element] = c[element]; result_struct.computed = computed; result_struct.issues = issues; return result_struct; }

bool qcm_af43_vs_finite4(float4 v) {
    return qcm_af43_finite3(v.xyz) && qcm_af43_finite(v.w);
}

qcm_Af43VSSHState qcm_af43_vs_primary_evaluate(qcm_Af43VSSH9 sh, float3 normal730_732, qcm_Af43VSPrimaryBlend blend, uint3 geometry_tags) {
    qcm_Af43VSSHState r = qcm_Af43VSSHState_make(((float4)(0.0)),((float3)(0.0)),0u,sh.issues|blend.issues);
    if (r.issues!=0u||sh.computed!=1u||blend.computed!=1u) {r.issues=r.issues|2u;return r;}
    if (blend.weight1148<=0.0) {r.computed=1u;return r;}
    r.issues=qcm_af43_gate(geometry_tags,1u);if (r.issues!=0u) {return r;}
    if (!qcm_af43_finite3(normal730_732)) {r.issues=4u;return r;}
    precise float3 n = normal730_732;float3 c[9] = sh.c;
    precise float3 luma = float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u));
    precise float v1398 = dot(c[0],luma);precise float v1399 = dot(c[1],luma);precise float v1400 = dot(c[2],luma);
    precise float v1401 = dot(c[3],luma);precise float v1402 = dot(c[4],luma);precise float v1403 = dot(c[5],luma);
    precise float v1404 = dot(c[6],luma);precise float v1405 = dot(c[7],luma);precise float v1406 = dot(c[8],luma);
    precise float v1407 = n.z*n.z;
    precise float v1408 = n.z*asfloat(0x3efa2a1cu);
    precise float v1409 = v1407*asfloat(0x3f723881u);
    precise float v1410 = v1409+asfloat(0xbea17b01u);
    precise float v1411 = n.x*asfloat(0xbefa2a1cu);
    precise float v1412 = n.y*asfloat(0xbefa2a1cu);
    precise float v1413 = n.z*asfloat(0xbf8bd8a1u);
    precise float v1414 = v1413*n.x;precise float v1415 = v1413*n.y;precise float v1416 = n.x*n.x;precise float v1417 = n.y*n.y;
    precise float v1418 = v1416-v1417;precise float v1419 = v1418*asfloat(0x3f0bd8a1u);
    precise float v1420 = n.y*n.x;precise float v1421 = v1420*asfloat(0x3f8bd8a1u);
    precise float v1422 = c[0].x*asfloat(0x3e906ebbu);
    precise float v1423 = c[1].x*v1412;precise float v1424 = c[2].x*v1408;precise float v1425 = c[3].x*v1411;
    precise float v1426 = c[4].x*v1421;precise float v1427 = c[5].x*v1415;precise float v1428 = c[6].x*v1410;
    precise float v1429 = c[7].x*v1414;precise float v1430 = c[8].x*v1419;
    precise float v1431 = v1427+v1426;precise float v1432 = v1431+v1428;precise float v1433 = v1432+v1429;precise float v1434 = v1433+v1430;
    precise float v1435 = v1434*0.25;precise float v1436 = v1424+v1423;precise float v1437 = v1436+v1425;
    precise float v1438 = v1437*asfloat(0x3f2aaaabu);
    precise float v1439 = v1438+v1422;precise float v1440 = v1439+v1435;precise float v1441 = max(0.0,v1440);
    precise float v1442 = c[0].y*asfloat(0x3e906ebbu);
    precise float v1443 = c[1].y*v1412;precise float v1444 = c[2].y*v1408;precise float v1445 = c[3].y*v1411;
    precise float v1446 = c[4].y*v1421;precise float v1447 = c[5].y*v1415;precise float v1448 = c[6].y*v1410;
    precise float v1449 = c[7].y*v1414;precise float v1450 = c[8].y*v1419;
    precise float v1451 = v1449+v1450;precise float v1452 = v1451+v1448;precise float v1453 = v1452+v1447;precise float v1454 = v1453+v1446;
    precise float v1455 = v1454*0.25;precise float v1456 = v1444+v1445;precise float v1457 = v1456+v1443;
    precise float v1458 = v1457*asfloat(0x3f2aaaabu);
    precise float v1459 = v1442+v1455;precise float v1460 = v1459+v1458;precise float v1461 = max(0.0,v1460);
    precise float v1462 = c[0].z*asfloat(0x3e906ebbu);
    precise float v1463 = c[1].z*v1412;precise float v1464 = c[2].z*v1408;precise float v1465 = c[3].z*v1411;
    precise float v1466 = c[4].z*v1421;precise float v1467 = c[5].z*v1415;precise float v1468 = c[6].z*v1410;
    precise float v1469 = c[7].z*v1414;precise float v1470 = c[8].z*v1419;
    precise float v1471 = v1469+v1470;precise float v1472 = v1471+v1468;precise float v1473 = v1472+v1467;precise float v1474 = v1473+v1466;
    precise float v1475 = v1474*0.25;precise float v1476 = v1464+v1465;precise float v1477 = v1476+v1463;
    precise float v1478 = v1477*asfloat(0x3f2aaaabu);
    precise float v1479 = v1462+v1475;precise float v1480 = v1479+v1478;precise float v1481 = max(0.0,v1480);
    precise float v1482 = dot(float3(v1441, v1461, v1481),luma);
    precise float v1483 = -v1401;precise float v1484 = -v1399;precise float v1485 = dot(float3(v1483, v1484, v1400),n);
    precise float v1486 = v1398*0.5;precise float v1487 = v1485*asfloat(0x3eddb3d7u);
    precise float v1488 = v1487+v1486;precise float v1489 = v1482*asfloat(0x40447a8eu);
    precise float v1490 = v1489-v1485;precise float v1491 = v1490*n.x;precise float v1492 = v1490*n.y;precise float v1493 = v1490*n.z;
    precise float v1494 = v1491-v1401;precise float v1495 = v1492-v1399;precise float v1496 = v1493+v1400;
    precise float v1497 = v1494*0.5;precise float v1498 = v1495*0.5;precise float v1499 = v1496*0.5;
    precise float v1500 = v1404*asfloat(0x3fddb3d7u);
    precise float v1501 = v1420*2.0;precise float v1502 = v1501*n.z;precise float v1503 = v1417-v1416;
    precise float v1504 = v1403*v1502;precise float v1505 = v1500*v1407;precise float v1506 = v1505*n.x;precise float v1507 = v1504-v1506;
    precise float v1508 = v1416*2.0;precise float v1509 = v1508-1.0;precise float v1510 = v1405*n.z;precise float v1511 = v1402*n.y;
    precise float v1512 = v1510-v1511;precise float v1513 = v1512*v1509;precise float v1514 = v1503+1.0;precise float v1515 = v1514*n.x;
    precise float v1516 = v1515*v1406;precise float v1517 = v1507+v1516;precise float v1518 = v1517+v1513;
    precise float v1519 = v1405*v1502;precise float v1520 = v1505*n.y;precise float v1521 = v1417*2.0;precise float v1522 = v1521-1.0;
    precise float v1523 = v1403*n.z;precise float v1524 = v1402*n.x;precise float v1525 = v1523-v1524;precise float v1526 = v1525*v1522;
    precise float v1527 = v1503-1.0;precise float v1528 = v1527*n.y;precise float v1529 = v1528*v1406;precise float v1530 = v1526+v1519;
    precise float v1531 = v1530-v1520;precise float v1532 = v1531+v1529;
    precise float v1533 = v1402*v1502;precise float v1534 = 1.0-v1407;precise float v1535 = v1500*v1534;
    precise float v1536 = v1407*2.0;precise float v1537 = v1536-1.0;precise float v1538 = v1405*n.x;precise float v1539 = v1403*n.y;
    precise float v1540 = v1538+v1539;precise float v1541 = v1540*v1537;precise float v1542 = v1406*v1503;precise float v1543 = v1542+v1535;
    precise float v1544 = v1543*n.z;precise float v1545 = v1541-v1533;precise float v1546 = v1545+v1544;
    precise float v1547 = v1518*asfloat(0x3ed6a99bu);
    precise float v1548 = v1532*asfloat(0x3ed6a99bu);
    precise float v1549 = v1546*asfloat(0x3ed6a99bu);
    precise float v1550 = v1547+v1497;precise float v1551 = v1548+v1498;precise float v1552 = v1499+v1549;
    precise float v1553 = -v1551;precise float v1554 = -v1550;
    if (!qcm_af43_vs_finite4(float4(v1398, v1399, v1400, v1401))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1402, v1403, v1404, v1405))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1406, v1407, v1408, v1409))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1410, v1411, v1412, v1413))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1414, v1415, v1416, v1417))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1418, v1419, v1420, v1421))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1422, v1423, v1424, v1425))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1426, v1427, v1428, v1429))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1430, v1431, v1432, v1433))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1434, v1435, v1436, v1437))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1438, v1439, v1440, v1441))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1442, v1443, v1444, v1445))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1446, v1447, v1448, v1449))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1450, v1451, v1452, v1453))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1454, v1455, v1456, v1457))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1458, v1459, v1460, v1461))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1462, v1463, v1464, v1465))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1466, v1467, v1468, v1469))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1470, v1471, v1472, v1473))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1474, v1475, v1476, v1477))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1478, v1479, v1480, v1481))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1482, v1483, v1484, v1485))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1486, v1487, v1488, v1489))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1490, v1491, v1492, v1493))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1494, v1495, v1496, v1497))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1498, v1499, v1500, v1501))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1502, v1503, v1504, v1505))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1506, v1507, v1508, v1509))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1510, v1511, v1512, v1513))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1514, v1515, v1516, v1517))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1518, v1519, v1520, v1521))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1522, v1523, v1524, v1525))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1526, v1527, v1528, v1529))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1530, v1531, v1532, v1533))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1534, v1535, v1536, v1537))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1538, v1539, v1540, v1541))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1542, v1543, v1544, v1545))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1546, v1547, v1548, v1549))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1550, v1551, v1552, v1553))) {r.issues=4u;return r;}
    if (!qcm_af43_vs_finite4(float4(v1554, 0.0, 0.0, 0.0))) {r.issues=4u;return r;}
    r.luma=float4(v1488, v1553, v1552, v1554);r.irradiance=float3(v1441, v1461, v1481);
    if (!qcm_af43_vs_finite4(r.luma)||!qcm_af43_finite3(r.irradiance)) {r.issues=4u;return r;}
    r.computed=1u;return r;
}


qcm_Af43VSSelfvis qcm_Af43VSSelfvis_make(float3 local837, float self595, float self596, uint computed, uint issues) { qcm_Af43VSSelfvis result_struct = {local837, self595, self596, computed, issues}; return result_struct; }
// VS A818..928 and A1108..1184. Own orientation word499 and own selfvis word160 are distinct.
// normal_after_skin768 is an original geometry producer endpoint, never replaced by normal730.
qcm_Af43VSSelfvis qcm_af43_vs_preview_selfvis(uint orientation499, uint selfvis160, float3 normal_after_skin768, uint3 source_tags, uint3 skin_geometry_tags) {
    qcm_Af43VSSelfvis r = qcm_Af43VSSelfvis_make(((float3)(0.0)),0.0,0.0,0u,0u);
    r.issues=qcm_af43_gate(source_tags,1u)|qcm_af43_gate(skin_geometry_tags,1u);if (r.issues!=0u) {return r;}
    uint v503 = orientation499>>30u;
    precise float v512 = float(orientation499&1023u)*asfloat(0x3ab53240u);
    precise float v513 = v512+asfloat(0xbf3504f3u);
    precise float v514 = float((orientation499>>10u)&1023u)*asfloat(0x3ab53240u);
    precise float v515 = v514+asfloat(0xbf3504f3u);
    precise float v516 = float((orientation499>>20u)&511u)*asfloat(0x3b355fa3u);
    precise float v517 = v516+asfloat(0xbf3504f3u);
    precise float v518 = dot(float3(v513, v515, v517),float3(v513, v515, v517));
    precise float v519 = clamp(v518,0.0,1.0);precise float v520 = 1.0-v519;precise float v521 = sqrt(v520);
    precise float4 q530 = float4(v513, v515, v517, v521);
    if (v503==0u) {q530=float4(v521, v513, v515, v517);}
    else if (v503==1u) {q530=float4(v513, v521, v515, v517);}
    else if (v503==2u) {q530=float4(v513, v515, v521, v517);}
    // q530 is source scalar-first. Retain the original basis arithmetic, not a generic quaternion convention.
    precise float v534 = q530.y*2.0;precise float v535 = v534*q530.y;precise float v536 = 1.0-v535;
    precise float v537 = q530.z*q530.z;precise float v538 = v537*2.0;precise float v539 = v536-v538;
    precise float v540 = q530.z*q530.x;precise float v541 = q530.w*q530.y;precise float v542 = v541+v540;precise float v543 = v542*2.0;
    precise float v544 = q530.y*q530.x;precise float v545 = q530.w*q530.z;precise float v546 = v545+v544;precise float v547 = v546*2.0;
    precise float v548 = v534*q530.z;precise float v549 = q530.x*2.0;precise float v550 = q530.w*v549;precise float v551 = v548-v550;
    precise float v552 = q530.z*v549;precise float v553 = q530.w*v534;precise float v554 = v552-v553;
    precise float v555 = v549*q530.x;precise float v556 = 1.0-v555;precise float v557 = v556-v535;
    precise float3 original_normal = float3(v543, v551, v557);
    precise float3 local = original_normal;precise float self595 = 0.0;precise float self596 = 1.0;
    if (selfvis160!=0u) {
        precise float v568 = float((selfvis160>>18u)&127u)*asfloat(0x3c010204u);
        precise float v571 = float(selfvis160>>25u)*asfloat(0x3c010204u);
        precise float v572 = float(selfvis160&511u)*asfloat(0x3b804020u);
        precise float v573 = float((selfvis160>>9u)&511u)*asfloat(0x3b804020u);
        precise float v574 = v572-1.0;precise float v575 = v573-1.0;precise float v576 = abs(v574);precise float v577 = 1.0-v576;
        precise float v578 = abs(v575);precise float v579 = v577-v578;precise float v580 = -v579;precise float v581 = max(v580,0.0);precise float v583 = -v581;
        precise float v584 = select(v574>0.0, v583, v581);precise float v585 = v584+v574;
        precise float v587 = select(v575>0.0, v583, v581);precise float v588 = v587+v575;
        precise float v589 = dot(float3(v585, v588, v579),float3(v585, v588, v579));
        if (!qcm_af43_finite(v589)||v589<=0.0) {r.issues=8u;return r;}
        precise float v590 = rsqrt(v589);local=float3(v585*v590, v588*v590, v590*v579);
        self595=v571;self596=v568;
    }
    if (!qcm_af43_finite3(normal_after_skin768)||!qcm_af43_finite3(local)) {r.issues=4u;return r;}
    precise float3 skin_target = normal_after_skin768;
    precise float v771 = dot(original_normal,skin_target);
    precise float4 q806 = float4(0.0, 0.0, 0.0, 1.0);
    if (!(v771>asfloat(0x3f7fbe77u))) {
        if (v771<asfloat(0xbf7fbe77u)) {
            precise float v776 = -original_normal.z;
            precise float v777 = dot(float3(0.0, v776, original_normal.y),float3(0.0, v776, original_normal.y));
            bool v778 = v777<asfloat(0x3a83126fu);precise float v779 = -original_normal.x;
            precise float v780 = select(v778, original_normal.z, 0.0);
            precise float v781 = select(v778, 0.0, v776);precise float v782 = select(v778, v779, original_normal.y);
            precise float v783 = dot(float3(v780, v781, v782),float3(v780, v781, v782));
            if (!qcm_af43_finite(v783)||v783<=0.0) {r.issues=8u;return r;}
            precise float v784 = rsqrt(v783);q806=float4(v780*v784, v781*v784, v782*v784, 0.0);
        } else {
            precise float v789 = skin_target.z*original_normal.y;precise float v790 = skin_target.y*original_normal.z;precise float v791 = v789-v790;
            precise float v792 = skin_target.x*original_normal.z;precise float v793 = skin_target.z*original_normal.x;precise float v794 = v792-v793;
            precise float v795 = skin_target.y*original_normal.x;precise float v796 = skin_target.x*original_normal.y;precise float v797 = v795-v796;
            precise float v798 = v771+1.0;precise float v799 = dot(float4(v791, v794, v797, v798),float4(v791, v794, v797, v798));
            if (!qcm_af43_finite(v799)||v799<=0.0) {r.issues=8u;return r;}
            precise float v800 = rsqrt(v799);q806=float4(v800*v791, v800*v794, v800*v797, v800*v798);
        }
    }
    precise float v810 = q806.y*local.z;precise float v811 = q806.z*local.y;precise float v812 = v810-v811;
    precise float v813 = q806.z*local.x;precise float v814 = q806.x*local.z;precise float v815 = v813-v814;
    precise float v816 = q806.x*local.y;precise float v817 = q806.y*local.x;precise float v818 = v816-v817;
    precise float v819 = v812*2.0;precise float v820 = v815*2.0;precise float v821 = v818*2.0;
    precise float v822 = v819*q806.w;precise float v823 = v820*q806.w;precise float v824 = v821*q806.w;
    precise float v825 = v822+local.x;precise float v826 = v823+local.y;precise float v827 = v824+local.z;
    precise float v828 = v821*q806.y;precise float v829 = v820*q806.z;precise float v830 = v828-v829;
    precise float v831 = v819*q806.z;precise float v832 = v821*q806.x;precise float v833 = v831-v832;
    precise float v834 = v820*q806.x;precise float v835 = v819*q806.y;precise float v836 = v834-v835;
    r.local837=float3(v825+v830, v826+v833, v827+v836);r.self595=self595;r.self596=self596;
    if (!qcm_af43_finite(v771)||!qcm_af43_vs_finite4(q806)||!qcm_af43_finite3(r.local837)) {r.issues=4u;return r;}
    r.computed=1u;return r;
}


// These nine independent coefficients are low-order scene SH inputs, never finished IRRADZ/RGB/seed.
// External volume/primitive generation is authored-preview origin1, not captured engine state.
qcm_Af43VSSH9 qcm_af43_vs_semantic_sh(float3 c[9], uint3 source_tags) {
    qcm_Af43VSSH9 r = qcm_Af43VSSH9_make(c,0u,qcm_af43_gate(source_tags,1u));
    if (r.issues!=0u) {return r;}
    for(uint i = 0u;i<9u;i+=1u) {if (!qcm_af43_finite3(c[i])) {r.issues=4u;return r;}}
    r.computed=1u;return r;
}
// Actual original primary-only source domain: scene392 bit0 clear, scene403 disabled,
// primitive flag18 set bypasses optional clustered add; no material raw bit is changed.
qcm_af43_VertexPrior qcm_af43_vs_semantic_prior(float3 c[9], float3 normal730, float3 normal768, uint orientation499, uint selfvis160, float4 quaternion337, uint instance1063, uint scene392_x, float scene403_x, uint3 source_tags, uint3 geometry_tags) {
    qcm_af43_VertexPrior failed = qcm_af43_VertexPrior_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0.0,0.0,0u,0u);
    failed.issues=qcm_af43_gate(source_tags,1u)|qcm_af43_gate(geometry_tags,1u);
    if (failed.issues!=0u) {return failed;}
    if (!qcm_af43_finite(scene403_x)) {failed.issues=4u;return failed;}
    if ((scene392_x&1u)!=0u || scene403_x!=0.0 || (instance1063&262144u)==0u) {
        failed.issues=64u;return failed;
    }
    qcm_Af43VSSelfvis own_self = qcm_af43_vs_preview_selfvis(orientation499,selfvis160,normal768,source_tags,geometry_tags);
    qcm_Af43VSSH9 sh = qcm_af43_vs_semantic_sh(c,source_tags);
    // Source primary blend1148=1 and analytic1781..1787 copy original1556..1562.
    qcm_Af43VSSHState evaluated = qcm_af43_vs_primary_evaluate(sh,normal730,qcm_Af43VSPrimaryBlend_make(1.0,1u,0u),geometry_tags);
    if (own_self.computed!=1u || own_self.issues!=0u || evaluated.computed!=1u || evaluated.issues!=0u) {
        failed.issues=own_self.issues|evaluated.issues|32u;return failed;
    }
    return qcm_af43_vertex_prior_finish(qcm_af43_VertexPriorSource_make(evaluated.luma,
        evaluated.irradiance,normal730,own_self.local837,quaternion337,own_self.self595,own_self.self596,
        instance1063,source_tags,1u,0u));
}