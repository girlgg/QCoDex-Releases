// requires: qcm_fc_optical
// Own FC VS/PS lighting primitives consumed by prior and first-direct stages.
// Requires own optical parent. Environment/pose fields are origin1 semantic primitives.
// No completed material RGB, BRDF, occlusion ratio or visibility is supplied.
struct qcm_FcShCarrier {
    float4 red; float4 green; float4 blue;
    uint computed; uint issues;
};struct qcm_FcSelfvisCarrier {
    float3 direction; float aperture; float strength;
    uint computed; uint issues;
};struct qcm_FcPriorVisibility {
    float constant; float3 direction; float limit;
    uint computed; uint issues;
};struct qcm_FcShMaterial {
    float3 diffuse; float3 specular; float3 reciprocal;
    uint computed; uint issues;
};float qcm_fc_lc_c(uint bits) {return asfloat(bits);}
float qcm_fc_lc_sat(float x) {return clamp(x,0.0,1.0);}
// VS1577..1603: four original grid sample carriers, not material output.
qcm_FcShCarrier qcm_fc_sh_grid_carrier(float3 l0, float3 axis0, float2 axis1, float4 axis2, uint3 gate) {
    qcm_FcShCarrier r = (qcm_FcShCarrier)0;
    r.issues=qcm_fc_gate(gate,1u);
    if (r.issues!=0u) {return r;}
    if (!qcm_fc_finite3(l0)||!qcm_fc_finite3(axis0)||!qcm_fc_finite2(axis1)||!qcm_fc_finite4(axis2)) {r.issues=qcm_fc_NONFINITE;return r;}
    // Positive carrier domain avoids the PS8093..8095 divisions by zero.
    if (any(l0<=((float3)(0.0)))||any(axis0<((float3)(0.0)))||any(axis0>((float3)(1.0)))
        ||any(axis1<((float2)(0.0)))||any(axis1>((float2)(1.0)))||any(axis2<((float4)(0.0)))||any(axis2>((float4)(1.0)))) {r.issues=qcm_fc_DOMAIN;return r;}
    precise float v1172 = axis1.x*qcm_fc_lc_c(0x405db3d7u);precise float v1173 = v1172+qcm_fc_lc_c(0xbfddb3d7u);precise float v1174 = v1173*l0.x;
    precise float v1175 = axis1.y*qcm_fc_lc_c(0x405db3d7u);precise float v1176 = v1175+qcm_fc_lc_c(0xbfddb3d7u);precise float v1177 = v1176*l0.y;
    precise float v1178 = axis2.x*qcm_fc_lc_c(0x405db3d7u);precise float v1179 = v1178+qcm_fc_lc_c(0xbfddb3d7u);precise float v1180 = v1179*l0.z;
    precise float v1181 = axis0.x*qcm_fc_lc_c(0x405db3d7u);precise float v1182 = v1181+qcm_fc_lc_c(0xbfddb3d7u);precise float v1183 = v1182*l0.x;
    precise float v1184 = axis0.y*qcm_fc_lc_c(0x405db3d7u);precise float v1185 = v1184+qcm_fc_lc_c(0xbfddb3d7u);precise float v1186 = v1185*l0.y;
    precise float v1187 = axis0.z*qcm_fc_lc_c(0x405db3d7u);precise float v1188 = v1187+qcm_fc_lc_c(0xbfddb3d7u);precise float v1189 = v1188*l0.z;
    precise float v1190 = axis2.y*qcm_fc_lc_c(0x405db3d7u);precise float v1191 = v1190+qcm_fc_lc_c(0xbfddb3d7u);precise float v1192 = v1191*l0.x;
    precise float v1193 = axis2.z*qcm_fc_lc_c(0x405db3d7u);precise float v1194 = v1193+qcm_fc_lc_c(0xbfddb3d7u);precise float v1195 = v1194*l0.y;
    precise float v1196 = axis2.w*qcm_fc_lc_c(0x405db3d7u);precise float v1197 = v1196+qcm_fc_lc_c(0xbfddb3d7u);precise float v1198 = v1197*l0.z;
    // VS1243/2036/2438 phis in the declared no-additional-volume/light-list domain.
    r.red=float4(l0.x, v1174, v1183, v1192);
    r.green=float4(l0.y, v1177, v1186, v1195);
    r.blue=float4(l0.z, v1180, v1189, v1198);
    if (!qcm_fc_finite4(r.red)||!qcm_fc_finite4(r.green)||!qcm_fc_finite4(r.blue)) {r.issues=qcm_fc_NONFINITE;return r;}
    r.computed=1u;return r;
}
// VS1164..1193 followed by2936..2970. Each original quaternion rotate keeps its operation order.
float3 qcm_fc_lc_rotate(float4 q, float3 v) {
    precise float a0 = q.y*v.z;precise float a1 = q.z*v.y;precise float d0 = a0-a1;
    precise float a2 = q.z*v.x;precise float a3 = q.x*v.z;precise float d1 = a2-a3;
    precise float a4 = q.x*v.y;precise float a5 = q.y*v.x;precise float d2 = a4-a5;
    precise float3 doubled = float3(d0*2.0, d1*2.0, d2*2.0);
    precise float3 scaled = doubled*q.w;precise float3 first = scaled+v;
    precise float b0 = doubled.z*q.y;precise float b1 = doubled.y*q.z;precise float e0 = b0-b1;
    precise float b2 = doubled.x*q.z;precise float b3 = doubled.z*q.x;precise float e1 = b2-b3;
    precise float b4 = doubled.y*q.x;precise float b5 = doubled.x*q.y;precise float e2 = b4-b5;
    return first+float3(e0, e1, e2);
}
// Raw vertex field160 and quaternion530..533; own instance pose quaternions806..809/337..340.
qcm_FcSelfvisCarrier qcm_fc_selfvis_carrier(uint packed, uint vertex_frame_word, float4 pose_q, float4 world_q, uint3 gate) {
    qcm_FcSelfvisCarrier r = (qcm_FcSelfvisCarrier)0;r.issues=qcm_fc_gate(gate,1u);
    if (r.issues!=0u) {return r;}
    if (!qcm_fc_finite4(pose_q)||!qcm_fc_finite4(world_q)) {r.issues=qcm_fc_NONFINITE;return r;}
    // VS831..867: original packed vertex 10/10/9-bit quaternion. Tw is a separate bit29.
    uint v503 = vertex_frame_word>>30u;
    precise float v507 = float(vertex_frame_word&1023u);
    precise float v509 = float((vertex_frame_word>>10u)&1023u);
    precise float v511 = float((vertex_frame_word>>20u)&511u);
    precise float v512 = v507*qcm_fc_lc_c(0x3ab53240u);precise float v513 = v512+qcm_fc_lc_c(0xbf3504f3u);
    precise float v514 = v509*qcm_fc_lc_c(0x3ab53240u);precise float v515 = v514+qcm_fc_lc_c(0xbf3504f3u);
    precise float v516 = v511*qcm_fc_lc_c(0x3b355fa3u);precise float v517 = v516+qcm_fc_lc_c(0xbf3504f3u);
    precise float v518 = dot(float3(v513, v515, v517),float3(v513, v515, v517));
    precise float v519 = clamp(v518,0.0,1.0);precise float v520 = 1.0-v519;precise float v521 = sqrt(v520);
    precise float4 vertex_q = ((float4)(0.0));
    switch (v503) {
        case 0u:{vertex_q=float4(v521, v513, v515, v517); break; }
        case 1u:{vertex_q=float4(v513, v521, v515, v517); break; }
        case 2u:{vertex_q=float4(v513, v515, v521, v517); break; }
        default:{vertex_q=float4(v513, v515, v517, v521); break; }
    }
    precise float v534 = vertex_q.y*2.0;precise float v535 = v534*vertex_q.y;
    precise float v540 = vertex_q.z*vertex_q.x;precise float v541 = vertex_q.w*vertex_q.y;
    precise float v542 = v541+v540;precise float v543 = v542*2.0;
    precise float v548 = v534*vertex_q.z;precise float v549 = vertex_q.x*2.0;precise float v550 = vertex_q.w*v549;precise float v551 = v548-v550;
    precise float v555 = v549*vertex_q.x;precise float v556 = 1.0-v555;precise float v557 = v556-v535;
    precise float3 local = float3(v543, v551, v557);precise float aperture = 0.0;precise float strength = 1.0;
    if (packed!=0u) {
        uint v560 = packed&511u;precise float v561 = float(v560);
        uint v562 = packed>>9u;uint v563 = v562&511u;precise float v564 = float(v563);
        uint v565 = packed>>18u;uint v566 = v565&127u;precise float v567 = float(v566);
        precise float v568 = v567*qcm_fc_lc_c(0x3c010204u);
        uint v569 = packed>>25u;precise float v570 = float(v569);precise float v571 = v570*qcm_fc_lc_c(0x3c010204u);
        precise float v572 = v561*qcm_fc_lc_c(0x3b804020u);precise float v573 = v564*qcm_fc_lc_c(0x3b804020u);
        precise float v574 = v572-1.0;precise float v575 = v573-1.0;precise float v577 = 1.0-abs(v574);precise float v579 = v577-abs(v575);
        precise float v580 = -v579;precise float v581 = max(v580,0.0);precise float v583 = -v581;
        precise float v584 = select(v574>0.0, v583, v581);precise float v585 = v584+v574;
        precise float v587 = select(v575>0.0, v583, v581);precise float v588 = v587+v575;
        precise float v589 = dot(float3(v585, v588, v579),float3(v585, v588, v579));
        if (!qcm_fc_finite(v589)||v589<=0.0) {r.issues=qcm_fc_DOMAIN;return r;}
        precise float v590 = rsqrt(v589);precise float v591 = v585*v590;precise float v592 = v588*v590;precise float v593 = v590*v579;
        aperture=v571;strength=v568;local=float3(v591, v592, v593);
    }
    precise float3 posed = qcm_fc_lc_rotate(pose_q,local);precise float3 world = qcm_fc_lc_rotate(world_q,posed);
    precise float v2481 = dot(world,world);
    if (!qcm_fc_finite(v2481)||v2481<=0.0) {r.issues=qcm_fc_DOMAIN;return r;}
    precise float v2482 = rsqrt(v2481);r.direction=v2482*world;r.aperture=aperture;r.strength=strength;
    if (!qcm_fc_finite3(r.direction)||!qcm_fc_finite(aperture)||!qcm_fc_finite(strength)) {r.issues=qcm_fc_NONFINITE;return r;}
    r.computed=1u;return r;
}
// PS7573..7797 and7888..7943 visibility math, scene42.y<1/no-MS phis.
// PS6579..6644 medium/UAV production is a separate unimplemented consumer, not claimed here.
qcm_FcPriorVisibility qcm_fc_prior_visibility(float3 raw_n, bool front, qcm_FcSelfvisCarrier selfvis, float occlusion, float scene42_y) {
    qcm_FcPriorVisibility r = (qcm_FcPriorVisibility)0;
    if (selfvis.computed!=1u||selfvis.issues!=0u) {r.issues=selfvis.issues|qcm_fc_MISSING;return r;}
    if (!qcm_fc_finite3(raw_n)||!qcm_fc_finite(occlusion)||!qcm_fc_finite(scene42_y)) {r.issues=qcm_fc_NONFINITE;return r;}
    if (scene42_y>=1.0) {r.issues=qcm_fc_UNSUPPORTED;return r;}
    precise float3 signed_direction = selfvis.direction*select(front, 1.0, -1.0);
    precise float squared = signed_direction.x*signed_direction.x;precise float squared_y = signed_direction.y*signed_direction.y;precise float xy = squared_y+squared;precise float squared_z = signed_direction.z*signed_direction.z;precise float total = xy+squared_z;
    precise float length = sqrt(total);precise float3 direction = ((float3)(0.0));
    if (length!=0.0) {precise float inv = rsqrt(dot(signed_direction,signed_direction));direction=inv*signed_direction;}
    precise float v6411 = dot(raw_n,((float3)(0.0)));precise float v6412 = v6411+2.0;
    precise float3 v6413_15 = raw_n; // raw_n is the original signed_direction normal after source Rsqrt6370.
    precise float v6488 = 1.0;precise float v6489 = 0.0;precise float3 v6490_92 = ((float3)(0.0));
    precise float v6524 = 1.0-selfvis.aperture;precise float v6525 = v6524*2.0;
    precise float v6526 = selfvis.aperture*selfvis.aperture;precise float v6527 = 1.0-v6526;
    precise float v6528 = v6525*selfvis.strength;precise float v6529 = v6527*selfvis.strength;
    precise float3 v6530_32 = direction*v6529;precise float v6533 = dot(v6530_32,raw_n);precise float v6534 = qcm_fc_lc_sat(v6533);
    precise float v6535 = min(v6488,v6534);
    precise float v6536 = v6412-v6528;precise float3 v6537_39 = v6413_15-v6530_32;
    precise float v6540 = v6536+v6489;precise float3 v6541_43 = v6537_39+v6490_92;
    precise float v6544 = 1.0-v6535;precise float v6545 = 2.0-v6488;precise float v6546 = v6545-v6534;
    // This is a bounded rejection, not a 0/0 replacement. Original SSA is retained in receipt.
    if (!qcm_fc_finite(v6546)||v6546<=0.0) {r.issues=qcm_fc_DOMAIN;return r;}
    precise float v6547 = v6544/v6546;precise float v6548 = qcm_fc_lc_sat(v6547);
    precise float v6549 = v6548*v6540;precise float3 v6550_52 = v6548*v6541_43;
    precise float v6553 = v6412-v6549;precise float3 v6554_56 = v6413_15-v6550_52;
    precise float v6557 = dot(raw_n,v6554_56);precise float v6558 = v6553*2.0;precise float v6559 = v6557*3.0;precise float v6560 = v6558-v6559;
    precise float v6561 = v6557*6.0;precise float v6562 = v6553*3.0;precise float v6563 = v6561-v6562;precise float3 v6564_66 = v6563*raw_n;
    precise float3 v6567_69 = v6557*raw_n;precise float3 v6570_72 = v6554_56-v6567_69;precise float3 v6573_75 = v6570_72*1.5;precise float3 v6576_78 = v6564_66+v6573_75;
    precise float v6659 = dot(raw_n,v6576_78);precise float v6660 = min(occlusion,v6535);
    precise float v6707 = v6560;precise float3 v6708_10 = v6576_78;
    if (occlusion<v6535) {
        precise float v6663 = v6659*qcm_fc_lc_c(0x3f2aaaabu);
        precise float v6664 = v6659*raw_n.z;precise float v6665 = v6576_78.z-v6664;precise float v6666 = v6665*qcm_fc_lc_c(0x3f2aaaabu);
        precise float v6667 = v6659*raw_n.y;precise float v6668 = v6576_78.y-v6667;precise float v6669 = v6668*qcm_fc_lc_c(0x3f2aaaabu);
        precise float v6670 = v6659*raw_n.x;precise float v6671 = v6576_78.x-v6670;precise float v6672 = v6671*qcm_fc_lc_c(0x3f2aaaabu);
        precise float v6673 = occlusion-v6535;precise float v6674 = v6560+v6673;precise float v6675 = v6674*2.0;precise float v6676 = v6659+v6675;
        precise float v6677 = v6674+v6663;
        precise float v6678 = v6677*raw_n.x;precise float v6679 = v6678+v6672;
        precise float v6680 = v6677*raw_n.y;precise float v6681 = v6680+v6669;
        precise float v6682 = v6677*raw_n.z;precise float v6683 = v6682+v6666;
        precise float v6684 = dot(raw_n,float3(v6679, v6681, v6683));
        precise float v6685 = v6676*2.0;precise float v6686 = v6684*3.0;precise float v6687 = v6685-v6686;
        precise float v6688 = v6684*6.0;precise float v6689 = v6676*3.0;precise float v6690 = v6688-v6689;
        precise float3 v6691_93 = v6690*raw_n;precise float3 v6694_96 = v6684*raw_n;
        precise float3 v6697_99 = float3(v6679, v6681, v6683)-v6694_96;
        precise float3 v6700_02 = v6697_99*1.5;precise float3 v6703_05 = v6691_93+v6700_02;
        v6707=v6687;v6708_10=v6703_05;
    }
    r.constant=v6707;r.direction=v6708_10;r.limit=v6660;
    if (!qcm_fc_finite(r.constant)||!qcm_fc_finite3(r.direction)||!qcm_fc_finite(r.limit)) {r.issues=qcm_fc_NONFINITE;return r;}
    r.computed=1u;return r;
}

// PS7944..8443. Finite scene42.y<1/no-MS domain; all original scene30 carriers retain their own lanes.
// RGB-vector shorthand only groups three independent lane copies. No cross-channel averaging.
qcm_FcShMaterial qcm_fc_sh_material(float3 raw_n, float3 n, float3 camera_ray, float3 cd, float3 f0, qcm_FcPriorVisibility visibility, qcm_FcShCarrier sh, float3 scene30, int scene30_w) {
    qcm_FcShMaterial r = (qcm_FcShMaterial)0;
    if (visibility.computed!=1u||visibility.issues!=0u||sh.computed!=1u||sh.issues!=0u) {r.issues=visibility.issues|sh.issues|qcm_fc_MISSING;return r;}
    if (!qcm_fc_finite3(raw_n)||!qcm_fc_finite3(n)||!qcm_fc_finite3(camera_ray)||!qcm_fc_finite3(cd)||!qcm_fc_finite3(f0)
        ||!qcm_fc_finite3(scene30)||!qcm_fc_finite4(sh.red)||!qcm_fc_finite4(sh.green)||!qcm_fc_finite4(sh.blue)) {r.issues=qcm_fc_NONFINITE;return r;}
    // Original red L0 absolute; the producer's sign flag is outside this finite red-positive scope.
    precise float3 l0 = float3(abs(sh.red.x), sh.green.x, sh.blue.x);
    if (any(l0<=((float3)(0.0)))||scene30_w< -126||scene30_w>126) {r.issues=qcm_fc_DOMAIN;return r;}
    precise float v6653 = dot(n,camera_ray);precise float v6654 = v6653*2.0;
    precise float3 v6655 = v6654*n;precise float3 reflection = camera_ray-v6655;
    precise float v6711 = dot(visibility.direction,raw_n);precise float v6712 = visibility.constant*0.5;
    precise float v6713 = v6711*qcm_fc_lc_c(0x3e371555u);precise float v6714 = v6713+v6712;
    precise float v6715 = v6711*qcm_fc_lc_c(0x3d838000u);precise float v6716 = v6715+v6712;
    precise float3 v6717_19 = v6716*raw_n;precise float3 v6720_22 = visibility.direction*qcm_fc_lc_c(0x3ed8eaabu);
    precise float3 v6723_25 = v6717_19+v6720_22;precise float v6726 = dot(v6723_25,n);
    precise float v6727 = v6714+v6726;precise float v6728 = qcm_fc_lc_sat(v6727);
    int v6733 = 127-scene30_w;uint v6734 = asuint(v6733)<<23u;precise float v6735 = asfloat(v6734);
    precise float v6736 = v6735*scene30.y;precise float3 v6737_39 = v6736*((float3)(0.0));
    precise float3 v6740_42 = max(cd,f0);precise float v6743 = v6711+visibility.constant;precise float v6744 = qcm_fc_lc_sat(v6743);
    precise float3 v6745_47 = ((float3)(qcm_fc_lc_c(0x3e3851ecu)))-v6740_42;precise float3 v6748_50 = v6744*v6745_47;
    precise float3 v6751_53 = v6748_50+v6740_42;
    precise float v6756 = dot(n,raw_n);precise float v6757 = v6756*0.5;precise float v6758 = v6757+0.5;precise float v6759 = qcm_fc_lc_sat(v6758);
    precise float v6760 = dot(reflection,raw_n);precise float v6761 = v6760*0.5;precise float v6762 = v6761+0.5;precise float v6763 = qcm_fc_lc_sat(v6762);
    // scene42.y<1 implies the original <3 branch. The >=3 MS paths are not fabricated.
    precise float v6766 = -v6726;precise float3 v6767_72 = (v6751_53+((float3)(visibility.limit)))*v6751_53;
    precise float v6773 = v6766-v6714;precise float v6774 = v6773+v6759;precise float v6775 = qcm_fc_lc_sat(v6774);
    precise float3 v6787_89 = v6767_72*v6775;
    precise float v6779 = dot(v6723_25,reflection);precise float v6780 = v6763-v6714;precise float v6781 = v6780-v6779;precise float v6782 = qcm_fc_lc_sat(v6781);
    precise float3 v6790_92 = v6782*v6740_42;
    precise float v6793 = 1.0-v6759;precise float v6794 = qcm_fc_lc_sat(v6793);precise float3 v6795_97 = v6794*v6740_42;precise float3 v6798_6800 = v6795_97+v6787_89;
    precise float v6801 = 1.0-v6763;precise float v6802 = qcm_fc_lc_sat(v6801);precise float3 v6803_05 = v6802*v6740_42;precise float3 v6806_08 = v6803_05+v6790_92;
    precise float3 v6845_47 = ((float3)(0.0));precise float3 v6848_50 = ((float3)(0.0));
    // Keep the mandatory source luma, inverse L0 and all three independent SH lanes.
    precise float v6851 = dot(l0,float3(qcm_fc_lc_c(0x3e59b3d0u), qcm_fc_lc_c(0x3f371759u), qcm_fc_lc_c(0x3d93dd98u)));
    precise float3 v6852_54 = ((float3)(qcm_fc_lc_c(0x3f13cd3au)))/l0;
    precise float3 first = float3(sh.red.y, sh.green.y, sh.blue.y)*v6852_54;
    precise float3 second = float3(sh.red.z, sh.green.z, sh.blue.z)*v6852_54;
    precise float3 third = float3(sh.red.w, sh.green.w, sh.blue.w)*v6852_54;
    precise float3 clamped_first = min(max(first,((float3)(-1.0))),((float3)(1.0)));
    precise float3 clamped_second = min(max(second,((float3)(-1.0))),((float3)(1.0)));
    precise float3 clamped_third = min(max(third,((float3)(-1.0))),((float3)(1.0)));
    precise float3 x = -clamped_third;precise float3 y = -clamped_first;precise float3 z = clamped_second;
    precise float3 v6888_90 = raw_n.x*x;precise float3 v6891_93 = raw_n.y*y;precise float3 v6894_96 = z*raw_n.z;
    precise float3 v6897_6901 = v6894_96+v6891_93;precise float3 p = v6897_6901+v6888_90;
    precise float3 v6903_05 = p*raw_n.x;precise float3 ux = x-v6903_05;
    precise float3 v6909_11 = p*raw_n.y;precise float3 uy = y-v6909_11;
    precise float3 v6915_17 = p*raw_n.z;precise float3 uz = z-v6915_17;
    precise float v6921 = visibility.constant*qcm_fc_lc_c(0x3e106ebbu);
    precise float v6922 = visibility.constant*qcm_fc_lc_c(0x3e1af0c9u);
    precise float v6923 = visibility.constant*qcm_fc_lc_c(0x3d8d4ba1u);
    precise float v6924 = visibility.constant*qcm_fc_lc_c(0x3eb792bcu);
    precise float v6925 = visibility.constant*qcm_fc_lc_c(0x3f2686d9u);
    precise float v6926 = visibility.constant*qcm_fc_lc_c(0x3ed36511u);
    precise float v6927 = visibility.constant*qcm_fc_lc_c(0x3e6820d1u);
    precise float v6928 = v6711*qcm_fc_lc_c(0x3d4e9661u);precise float v6929 = v6928+v6921;
    precise float v6930 = v6711*qcm_fc_lc_c(0x3da27c92u);precise float v6931 = v6930+v6922;
    precise float v6932 = v6711*qcm_fc_lc_c(0xba9635e3u);precise float v6933 = v6932-v6923;
    precise float v6934 = v6711*qcm_fc_lc_c(0x3e14f230u);precise float v6935 = v6934+v6924;
    precise float v6936 = v6711*qcm_fc_lc_c(0x3eb8c5acu);precise float v6937 = v6936+v6925;
    precise float v6938 = v6711*qcm_fc_lc_c(0x3e0cee0bu);precise float v6939 = v6938+v6921;
    precise float v6940 = v6711*qcm_fc_lc_c(0x3eb006f3u);precise float v6941 = v6940+v6926;
    precise float v6942 = v6711*qcm_fc_lc_c(0x3e2d6b5cu);precise float v6943 = v6942+v6927;
    precise float3 v6944_46 = p*v6937;precise float3 aa = v6944_46+((float3)(v6935));
    precise float3 v6950_52 = aa*ux;precise float3 v6953_55 = aa*uy;precise float3 v6956_58 = aa*uz;
    precise float3 v6959_61 = v6711*raw_n;precise float3 t = visibility.direction-v6959_61;
    precise float3 v6965_67 = ux*t.x;precise float3 v6968_70 = uy*t.y;precise float3 v6971_73 = v6965_67+v6968_70;
    precise float3 v6974_76 = uz*t.z;precise float3 q = v6971_73+v6974_76;
    precise float3 v6980_82 = p*qcm_fc_lc_c(0x3e69519cu);precise float3 v6983_85 = v6980_82+((float3)(qcm_fc_lc_c(0x3e3006f3u)));precise float3 v6986_88 = q*v6983_85;
    precise float3 v6989_91 = ux*ux;precise float3 v6992_94 = uy*uy;precise float3 v6995_97 = uz*uz;precise float3 v6998_7002 = p*p;precise float3 v6999_7003 = v6998_7002*2.0;
    precise float3 v7004_10 = v6999_7003-v6992_94;precise float3 v7005_11 = v7004_10-v6989_91;precise float3 v7006_12 = v7005_11-v6995_97;
    precise float3 v7013_15 = p*v6931;precise float3 v7016_18 = v7013_15+((float3)(v6929));precise float3 v7019_25 = v7016_18+v6986_88;
    precise float3 v7020_26 = v7006_12*v6933;precise float3 v7021_27 = v7019_25+v7020_26;
    precise float3 v7028_30 = p*qcm_fc_lc_c(0x3e8db599u);precise float3 v7031_33 = v7028_30+((float3)(qcm_fc_lc_c(0x3d227c92u)));
    precise float3 v7034_36 = q*v7031_33;precise float3 v7037_39 = p*v6941;precise float3 v7040_42 = v7037_39+((float3)(v6939));
    precise float3 v7043_49 = v7040_42+v7034_36;precise float3 v7044_50 = v7006_12*v6943;precise float3 v7045_51 = v7043_49+v7044_50;
    precise float3 v7052_54 = v7045_51*raw_n.x;precise float3 v7055_57 = v7045_51*raw_n.y;precise float3 v7058_60 = v7045_51*raw_n.z;
    precise float3 v7061_63 = v7045_51+v7021_27;precise float v7064 = v6931+v6941;precise float v7065 = v7064*2.0;
    precise float3 v7066_68 = p*v7065;precise float3 v7069_71 = v7061_63-v7066_68;
    precise float3 v7072_74 = p*qcm_fc_lc_c(0x3e14f230u);precise float3 v7075_77 = v7006_12*qcm_fc_lc_c(0x3d31c3e4u);
    precise float3 v7078_80 = v7072_74+((float3)(qcm_fc_lc_c(0x3df4c3a6u)));precise float3 v7081_83 = v7078_80-v7075_77;
    precise float3 v7084_86 = v7081_83*t.x;precise float3 v7087_91 = v7084_86+v6950_52;precise float3 v7088_92 = v7087_91+v7052_54;
    precise float3 v7093_95 = v7081_83*t.y;precise float3 v7096_7100 = v7093_95+v6953_55;precise float3 v7097_7101 = v7096_7100+v7055_57;
    precise float3 v7102_04 = v7081_83*t.z;precise float3 v7105_09 = v7102_04+v6956_58;precise float3 v7106_10 = v7105_09+v7058_60;
    precise float3 v7111_13 = v7088_92*n.x;precise float3 v7114_16 = v7111_13+v7021_27;
    precise float3 v7117_19 = v7097_7101*n.y;precise float3 v7120_22 = v7114_16+v7117_19;
    precise float3 v7123_25 = v7106_10*n.z;precise float3 v7126_28 = v7120_22+v7123_25;precise float3 v7129_31 = v7126_28*l0;
    precise float3 v7132_34 = v7088_92*reflection.x;precise float3 v7135_37 = v7132_34+v7021_27;
    precise float3 v7138_40 = v7097_7101*reflection.y;precise float3 v7141_43 = v7135_37+v7138_40;
    precise float3 v7144_46 = v7106_10*reflection.z;precise float3 v7147_49 = v7141_43+v7144_46;precise float3 v7150_52 = v7147_49*l0;
    precise float3 v7153_55 = max(v7129_31,((float3)(0.0)));precise float3 v7156_58 = max(v7150_52,((float3)(0.0)));
    precise float3 v7159_61 = v7061_63*l0;precise float3 v7162_64 = max(v7159_61,((float3)(0.0)));
    precise float3 v7165_67 = v7069_71*l0;precise float3 v7168_70 = max(v7165_67,((float3)(0.0)));
    precise float3 v7171_73 = v7162_64*v6798_6800;precise float3 v7174_76 = v7162_64*v6806_08;
    precise float3 v7177_81 = v7153_55+v6848_50;precise float3 v7178_82 = v7177_81+v7171_73;
    precise float3 v7183_87 = v7156_58+v6845_47;precise float3 v7184_88 = v7183_87+v7174_76;
    uint v7189 = asuint(scene30_w)<<23u;uint v7190 = v7189+1065353216u;precise float v7191 = asfloat(v7190);precise float v7193 = v7191*scene30.x;
    r.diffuse=v7178_82*v7193;r.specular=v7184_88*v7193;r.reciprocal=v7168_70*v7193;
    precise float v7203 = v7191*qcm_fc_lc_c(0x3e906ebbu);precise float v7204 = v7203*v6851;
    if (!qcm_fc_finite(v7204)||!qcm_fc_finite(v6728)||!qcm_fc_finite3(v6737_39)||!qcm_fc_finite(v6851)||!qcm_fc_finite(v7193)
        ||!qcm_fc_finite3(r.diffuse)||!qcm_fc_finite3(r.specular)||!qcm_fc_finite3(r.reciprocal)) {r.issues=qcm_fc_NONFINITE;return r;}
    r.computed=1u;return r;
}