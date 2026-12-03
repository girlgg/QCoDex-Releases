// Complete value records and forward-used function declarations.
struct qcm_5f32_layer_raw_record { uint4 words[10]; };
struct qcm_5f32_layer_state {

    float2 xy;

    float3 rgb;

    float3 emission;

    float3 mfp;

    float3 side_rgb;

    float3 transport;

    float s;

    float opacity;

    float ao;

    float g;

    float thickness;

    float amount;

    float shape;

    float presence;

    float retro;

    float luminance;

    float aux0;

    float aux1;

    float edge;

    bool valid;

};
struct qcm_5f32_layer_input { qcm_5f32_layer_raw_record raw;qcm_5f32_layer_raw_record base;uint4 p_c8;uint4 p_c11;uint4 p_c12;uint4 p_c13;uint4 p_c14;uint4 p_c15;uint4 p_c16;uint4 p_c36;uint4 p_c83;float4 color;float4 frame;float4 t71;float4 t72;float4 t73;float4 t74;float4 t75;float4 t76;float4 t77;float4 t78;float4 t81;float4 base_height;float4 base_mask;float4 scene30;float4 scene4;float view_dot_normal;bool scene_emission_select;float dynamic_fade; };
struct qcm_5f32_layer_weight {float value;float edge;bool valid;};
qcm_5f32_layer_raw_record qcm_5f32_layer_raw_record_make(uint4 words[10]);
qcm_5f32_layer_state qcm_5f32_layer_state_make(float2 xy, float3 rgb, float3 emission, float3 mfp, float3 side_rgb, float3 transport, float s, float opacity, float ao, float g, float thickness, float amount, float shape, float presence, float retro, float luminance, float aux0, float aux1, float edge, bool valid);
bool qcm_5f32_layer_finite(float x);
bool qcm_5f32_layer_finite3(float3 x);
float qcm_5f32_layer_sat(float x);
bool qcm_5f32_layer_unorm(float4 x);
qcm_5f32_layer_state qcm_5f32_layer_empty(bool valid);
qcm_5f32_layer_weight qcm_5f32_layer_weight_make(float value, float edge, bool valid);
qcm_5f32_layer_state qcm_5f32_layer_checked(qcm_5f32_layer_state s);
qcm_5f32_layer_weight qcm_5f32_layer_weight_cut(qcm_5f32_layer_input i, qcm_5f32_layer_state previous, uint k);
qcm_5f32_layer_state qcm_5f32_layer_advance(qcm_5f32_layer_input i, qcm_5f32_layer_state previous, uint k, qcm_5f32_layer_weight weight_edge);
qcm_5f32_layer_raw_record qcm_5f32_layer_raw(uint k);
uint4 qcm_5f32_layer_roles(uint k);
uint qcm_5f32_layer_index(uint4 roles, uint role);
float2 qcm_5f32_layer_uv(float2 primary, qcm_5f32_layer_raw_record r, float clock);
qcm_5f32_layer_state qcm_5f32_layer_run(Surface s, bool initial_valid, float dynamic_fade);
// requires: qcm_native_bank15
// Four-bit role indices use 0..14; 15 stays inactive. Capacity is part of this
// program input ABI, independent of observed materials and device budgets.
// Native PS5f321c main-material loop, shared by independently paired prepasses.
// The fresh source CFG, scalar operations and all 30 simultaneous phi carriers
// are retained. Input views/SamplerState and geometry semantics are qualified by
// the provider. Native descriptor resolution is an input acquisition concern.
// No captured material flags, coefficient tuples or case catalogue live here.

qcm_5f32_layer_raw_record qcm_5f32_layer_raw_record_make(uint4 words[10]) { qcm_5f32_layer_raw_record result_struct = (qcm_5f32_layer_raw_record)0; for(uint element=0u;element<10u;++element) result_struct.words[element] = words[element]; return result_struct; }


qcm_5f32_layer_state qcm_5f32_layer_state_make(float2 xy, float3 rgb, float3 emission, float3 mfp, float3 side_rgb, float3 transport, float s, float opacity, float ao, float g, float thickness, float amount, float shape, float presence, float retro, float luminance, float aux0, float aux1, float edge, bool valid) { qcm_5f32_layer_state result_struct = {xy, rgb, emission, mfp, side_rgb, transport, s, opacity, ao, g, thickness, amount, shape, presence, retro, luminance, aux0, aux1, edge, valid}; return result_struct; }



bool qcm_5f32_layer_finite(float x) { return x==x&&abs(x)<=asfloat(0x7f7fffffu); }

bool qcm_5f32_layer_finite3(float3 x) { return all(x==x)&&all(abs(x)<=((float3)(asfloat(0x7f7fffffu)))); }

float qcm_5f32_layer_sat(float x) {return clamp(x,0.0,1.0);}

bool qcm_5f32_layer_unorm(float4 x) {return all(x==x)&&all(x>=((float4)(0.0)))&&all(x<=((float4)(1.0)));}

qcm_5f32_layer_state qcm_5f32_layer_empty(bool valid) { return qcm_5f32_layer_state_make(((float2)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,valid); }


qcm_5f32_layer_weight qcm_5f32_layer_weight_make(float value, float edge, bool valid) { qcm_5f32_layer_weight result_struct = {value, edge, valid}; return result_struct; }

qcm_5f32_layer_state qcm_5f32_layer_checked(qcm_5f32_layer_state s) {qcm_5f32_layer_state result = s;

    result.valid=result.valid&&qcm_5f32_layer_finite(s.xy.x);result.valid=result.valid&&qcm_5f32_layer_finite(s.xy.y);

    result.valid=result.valid&&qcm_5f32_layer_finite3(s.rgb);

    result.valid=result.valid&&qcm_5f32_layer_finite3(s.emission);

    result.valid=result.valid&&qcm_5f32_layer_finite3(s.mfp);

    result.valid=result.valid&&qcm_5f32_layer_finite3(s.side_rgb);

    result.valid=result.valid&&qcm_5f32_layer_finite3(s.transport);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.s);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.opacity);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.ao);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.g);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.thickness);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.amount);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.shape);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.presence);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.retro);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.luminance);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.aux0);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.aux1);

    result.valid=result.valid&&qcm_5f32_layer_finite(s.edge);

    return result;

}

qcm_5f32_layer_weight qcm_5f32_layer_weight_cut(qcm_5f32_layer_input i, qcm_5f32_layer_state previous, uint k) {
    uint n460 = k;
    uint4 n464 = (uint4)0;
    uint n465 = (uint)0;
    uint n466 = (uint)0;
    bool n467 = (bool)0;
    bool n468 = (bool)0;
    uint4 n471 = (uint4)0;
    uint n472 = (uint)0;
    uint n473 = (uint)0;
    uint n474 = (uint)0;
    bool n475 = (bool)0;
    uint n476 = (uint)0;
    bool n477 = (bool)0;
    bool n479 = (bool)0;
    bool n481 = (bool)0;
    bool n483 = (bool)0;
    float n484 = (float)0;
    float n486 = (float)0;
    float4 n512 = (float4)0;
    float n513 = (float)0;
    float n514 = (float)0;
    uint4 n516 = (uint4)0;
    uint n517 = (uint)0;
    uint n518 = (uint)0;
    bool n519 = (bool)0;
    uint n521 = (uint)0;
    bool n522 = (bool)0;
    uint4 n524 = (uint4)0;
    uint n525 = (uint)0;
    uint n526 = (uint)0;
    float n527 = (float)0;
    uint4 n529 = (uint4)0;
    uint n530 = (uint)0;
    uint n531 = (uint)0;
    float n532 = (float)0;
    float n533 = (float)0;
    float n534 = (float)0;
    float n535 = (float)0;
    float n536 = (float)0;
    float n537 = (float)0;
    float n538 = (float)0;
    float n539 = (float)0;
    float n540 = (float)0;
    float n541 = (float)0;
    float n543 = (float)0;
    uint4 n582 = (uint4)0;
    uint n583 = (uint)0;
    uint n584 = (uint)0;
    bool n585 = (bool)0;
    uint n595 = (uint)0;
    bool n596 = (bool)0;
    uint n631 = (uint)0;
    bool n632 = (bool)0;
    uint4 n659 = (uint4)0;
    uint n660 = (uint)0;
    uint n661 = (uint)0;
    uint n662 = (uint)0;
    uint n663 = (uint)0;
    float n664 = (float)0;
    float n665 = (float)0;
    uint n693 = (uint)0;
    bool n694 = (bool)0;
    uint n695 = (uint)0;
    bool n696 = (bool)0;
    bool n713 = (bool)0;
    bool n767 = (bool)0;
    bool n768 = (bool)0;
    bool n769 = (bool)0;
    uint n802 = (uint)0;
    bool n803 = (bool)0;
    float n804 = (float)0;
    float n805 = (float)0;
    uint n806 = (uint)0;
    bool n807 = (bool)0;
    uint4 n833 = (uint4)0;
    uint n834 = (uint)0;
    uint n835 = (uint)0;
    float4 n839 = (float4)0;
    float n840 = (float)0;
    uint n841 = (uint)0;
    bool n842 = (bool)0;
    float n844 = (float)0;
    bool n846 = (bool)0;
    uint4 n849 = (uint4)0;
    uint n850 = (uint)0;
    bool n851 = (bool)0;
    float n852 = (float)0;
    float n853 = (float)0;
    float n855 = (float)0;
    uint4 n857 = (uint4)0;
    uint n858 = (uint)0;
    uint n859 = (uint)0;
    uint n860 = (uint)0;
    float n861 = (float)0;
    uint n862 = (uint)0;
    uint n863 = (uint)0;
    float n864 = (float)0;
    float n865 = (float)0;
    float n866 = (float)0;
    uint n867 = (uint)0;
    float n868 = (float)0;
    float n869 = (float)0;
    float n870 = (float)0;
    float n871 = (float)0;
    uint n872 = (uint)0;
    float n873 = (float)0;
    uint n874 = (uint)0;
    float n875 = (float)0;
    float n876 = (float)0;
    float n877 = (float)0;
    float n878 = (float)0;
    uint n879 = (uint)0;
    float n880 = (float)0;
    float n881 = (float)0;
    float n882 = (float)0;
    float n883 = (float)0;
    float n884 = (float)0;
    float n885 = (float)0;
    float n886 = (float)0;
    float n887 = (float)0;
    float n888 = (float)0;
    uint n889 = (uint)0;
    uint n890 = (uint)0;
    float n891 = (float)0;
    float n892 = (float)0;
    float n893 = (float)0;
    float n895 = (float)0;
    uint4 n897 = (uint4)0;
    uint n898 = (uint)0;
    uint n899 = (uint)0;
    float n900 = (float)0;
    bool n901 = (bool)0;
    uint n903 = (uint)0;
    float n904 = (float)0;
    bool n905 = (bool)0;
    float n906 = (float)0;
    float n907 = (float)0;
    float n908 = (float)0;
    float n909 = (float)0;
    float n910 = (float)0;
    uint n911 = (uint)0;
    float n912 = (float)0;
    float n913 = (float)0;
    float n914 = (float)0;
    float n915 = (float)0;
    float n916 = (float)0;
    float n917 = (float)0;
    float n918 = (float)0;
    float n919 = (float)0;
    uint n920 = (uint)0;
    uint n921 = (uint)0;
    float n922 = (float)0;
    float n923 = (float)0;
    float n924 = (float)0;
    float n926 = (float)0;
    float n927 = (float)0;
    uint4 n928 = (uint4)0;
    uint n929 = (uint)0;
    uint n930 = (uint)0;
    bool n931 = (bool)0;
    float4 n957 = (float4)0;
    float n958 = (float)0;
    uint4 n959 = (uint4)0;
    uint n960 = (uint)0;
    uint n961 = (uint)0;
    bool n962 = (bool)0;
    bool n963 = (bool)0;
    float n964 = (float)0;
    float n965 = (float)0;
    float n966 = (float)0;
    float n967 = (float)0;
    float n969 = (float)0;
    float n970 = (float)0;
    uint4 n971 = (uint4)0;
    uint n972 = (uint)0;
    uint n973 = (uint)0;
    bool n974 = (bool)0;
    float n975 = (float)0;
    uint4 n977 = (uint4)0;
    uint n978 = (uint)0;
    uint n979 = (uint)0;
    bool n980 = (bool)0;
    float4 n1012 = (float4)0;
    float n1013 = (float)0;
    uint4 n1015 = (uint4)0;
    uint n1016 = (uint)0;
    uint n1017 = (uint)0;
    float n1018 = (float)0;
    bool n1019 = (bool)0;
    uint n1021 = (uint)0;
    float n1022 = (float)0;
    bool n1023 = (bool)0;
    float n1024 = (float)0;
    float n1025 = (float)0;
    float n1026 = (float)0;
    float n1027 = (float)0;
    float n1028 = (float)0;
    uint n1029 = (uint)0;
    float n1030 = (float)0;
    float n1031 = (float)0;
    float n1032 = (float)0;
    float n1033 = (float)0;
    float n1034 = (float)0;
    float n1035 = (float)0;
    float n1036 = (float)0;
    float n1037 = (float)0;
    uint n1038 = (uint)0;
    uint n1039 = (uint)0;
    float n1040 = (float)0;
    float n1041 = (float)0;
    float n1042 = (float)0;
    float n1044 = (float)0;
    uint4 n1045 = (uint4)0;
    uint n1046 = (uint)0;
    uint n1047 = (uint)0;
    bool n1048 = (bool)0;
    float4 n1074 = (float4)0;
    float n1075 = (float)0;
    uint4 n1076 = (uint4)0;
    uint n1077 = (uint)0;
    uint n1078 = (uint)0;
    bool n1079 = (bool)0;
    bool n1080 = (bool)0;
    float n1081 = (float)0;
    float n1082 = (float)0;
    float n1083 = (float)0;
    float n1085 = (float)0;
    float n1086 = -1.0;
    // Native block 429; source line 755.
    n464 = uint4(i.raw.words[0u][1u], 0u, 0u, 0u);
    n465 = n464[0u];
    n466 = (n465 & 0x00002000u);
    n467 = (n466 == 0x00000000u);
    n468 = (n460 == 0x00000000u);
    n471 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
    n472 = n471[0u];
    n473 = (n472 >> (0x00000004u & 31u));
    n474 = (n473 & 0x00000007u);
    n475 = (n474 == 0x00000004u);
    n476 = select(n475, n460, n474);
    n477 = (n476 == 0x00000000u);
    if (n477) {
        precise float phi_429_486 = i.color.x;
        n486 = phi_429_486;
    } else {
        // Native block 478; source line 806.
        n479 = (n476 == 0x00000001u);
        if (n479) {
            precise float phi_478_486 = i.color.y;
            n486 = phi_478_486;
        } else {
            // Native block 480; source line 810.
            n481 = (n476 == 0x00000002u);
            if (n481) {
                precise float phi_480_486 = i.color.z;
                n486 = phi_480_486;
            } else {
                // Native block 482; source line 814.
                n483 = (n476 == 0x00000003u);
                n484 = select(n483, i.color.w, asfloat(0x3f800000u));
                precise float phi_482_486 = n484;
                n486 = phi_482_486;
            }
        }
    }
    // Native block 485; source line 819.
    // Native block 508; source line 854.
    n512 = i.t81;
    n513 = n512[0u];
    n514 = (n513 * n486);
    if (n467) {
        // Native block 2087; source line 0.
    } else {
        // Native block 515; source line 863.
        n516 = uint4(i.raw.words[0u][1u], 0u, 0u, 0u);
        n517 = n516[0u];
        n518 = (n517 & 0x00000200u);
        n519 = (n518 == 0x00000000u);
        if (n519) {
            precise float phi_515_543 = n514;
            n543 = phi_515_543;
        } else {
            // Native block 520; source line 870.
            n521 = (n517 & 0x00000400u);
            n522 = (n521 != 0x00000000u);
            n524 = uint4(i.raw.words[6u][0u], 0u, 0u, 0u);
            n525 = n524[0u];
            n526 = (n525 >> (0x00000010u & 31u));
            n527 = float2(f16tof32((n526 & 65535u) & 65535u), f16tof32((n526 & 65535u) >> 16u)).x;
            n529 = uint4(i.raw.words[6u][1u], 0u, 0u, 0u);
            n530 = n529[0u];
            n531 = (n530 & 0x0000ffffu);
            n532 = float2(f16tof32((n531 & 65535u) & 65535u), f16tof32((n531 & 65535u) >> 16u)).x;
            n533 = (asfloat(0x3f800000u) - i.view_dot_normal);
            n534 = select(n522, n533, i.view_dot_normal);
            n535 = clamp(n534, 0.0, 1.0);
            n536 = log2(n535);
            n537 = (n536 * n527);
            n538 = exp2(n537);
            n539 = (n532 * n514);
            n540 = (n539 * n538);
            n541 = clamp(n540, 0.0, 1.0);
            precise float phi_520_543 = n541;
            n543 = phi_520_543;
        }
        // Native block 542; source line 894.
        n582 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
        n583 = n582[0u];
        n584 = (n583 | n517);
        n585 = (n584 == 0x00000000u);
        if (n585) {
            // Native block 2087; source line 0.
        } else {
            // Native block 586; source line 940.
            n595 = (n517 & 0x00000040u);
            n596 = (n595 == 0x00000000u);
            if (n596) {
            } else {
                // Native block 597; source line 953.
            }
            // Native block 628; source line 986.
            n631 = (n517 & 0x00400000u);
            n632 = (n631 == 0x00000000u);
            if (n632) {
                // Native block 634; source line 994.
            } else {
            }
            // Native block 643; source line 1005.
            n659 = uint4(i.raw.words[1u][0u], 0u, 0u, 0u);
            n660 = n659[0u];
            n661 = (n660 >> (0x00000010u & 31u));
            n662 = (n661 & 0x000000ffu);
            n663 = (n660 >> (0x00000018u & 31u));
            n664 = float(n662);
            n665 = float(n663);
            n693 = (n517 & 0x40000000u);
            n694 = (n693 == 0x00000000u);
            n695 = (n517 & 0x00000100u);
            n696 = (n695 == 0x00000000u);
            if (n696) {
            } else {
                // Native block 712; source line 1076.
                n713 = (i.view_dot_normal > asfloat(0x00000000u));
                if (n713) {
                    // Native block 714; source line 1080.
                } else {
                }
                // Native block 721; source line 1089.
            }
            // Native block 750; source line 1120.
            n767 = (n664 > asfloat(0x3f800000u));
            n768 = (n665 > asfloat(0x3f800000u));
            n769 = (n768 || n767);
            if (n769) {
                // Native block 770; source line 1142.
            } else {
            }
            // Native block 792; source line 1166.
            if (n694) {
            } else {
                // Native block 795; source line 1171.
            }
            // Native block 798; source line 1176.
            if (n468) {
                // Native block 976; source line 1402.
                n977 = uint4(i.base.words[0u][0u], 0u, 0u, 0u);
                n978 = n977[0u];
                n979 = (n978 & 0x00000800u);
                n980 = (n979 == 0x00000000u);
                if (n980) {
                    precise float phi_976_1085 = n543;
                    precise float phi_976_1086 = asfloat(0xbf800000u);
                    n1085 = phi_976_1085;
                    n1086 = phi_976_1086;
                } else {
                    // Native block 981; source line 1409.
                    // Native block 1002; source line 1442.
                    n1012 = i.base_height;
                    n1013 = n1012[0u];
                    n1015 = uint4(i.base.words[6u][3u], 0u, 0u, 0u);
                    n1016 = n1015[0u];
                    n1017 = (n1016 & 0x0000ffffu);
                    n1018 = float2(f16tof32((n1017 & 65535u) & 65535u), f16tof32((n1017 & 65535u) >> 16u)).x;
                    n1019 = (n1018 != asfloat(0x00000000u));
                    if (n1019) {
                        // Native block 1020; source line 1462.
                        n1021 = (n1016 >> (0x00000010u & 31u));
                        n1022 = float2(f16tof32((n1021 & 65535u) & 65535u), f16tof32((n1021 & 65535u) >> 16u)).x;
                        n1023 = (n1018 < asfloat(0x00000000u));
                        n1024 = (asfloat(0x3f800000u) - n1013);
                        n1025 = select(n1023, n1024, n1013);
                        n1026 = abs(n1018);
                        n1027 = (n1022 * asfloat(0x4afe2500u));
                        n1028 = (asfloat(0x4e7dfc4au) - n1027);
                        if (!qcm_5f32_layer_finite(n1028) || n1028 < -2147483648.0 || n1028 >= 2147483648.0) { return qcm_5f32_layer_weight_make(0.0,-1.0,false); }
                        n1029 = asuint(int(n1028));
                        n1030 = asfloat(n1029);
                        n1031 = (n1026 * n1030);
                        n1032 = (asfloat(0x3f000000u) - n1031);
                        n1033 = (n1031 + asfloat(0x3f000000u));
                        n1034 = clamp(n1032, 0.0, 1.0);
                        n1035 = clamp(n1033, 0.0, 1.0);
                        n1036 = (n1025 - n1034);
                        n1037 = (n1035 - n1034);
                        n1038 = asuint(n1037);
                        n1039 = (0x7ef311c2u - n1038);
                        n1040 = asfloat(n1039);
                        n1041 = (n1040 * n1036);
                        n1042 = clamp(n1041, 0.0, 1.0);
                        precise float phi_1020_1044 = n1042;
                        n1044 = phi_1020_1044;
                    } else {
                        precise float phi_1002_1044 = asfloat(0xbf800000u);
                        n1044 = phi_1002_1044;
                    }
                    // Native block 1043; source line 1487.
                    n1045 = uint4(i.base.words[0u][0u], 0u, 0u, 0u);
                    n1046 = n1045[0u];
                    n1047 = (n1046 & 0x00000400u);
                    n1048 = (n1047 == 0x00000000u);
                    if (n1048) {
                        precise float phi_1043_1085 = n543;
                        precise float phi_1043_1086 = n1044;
                        n1085 = phi_1043_1085;
                        n1086 = phi_1043_1086;
                    } else {
                        // Native block 1049; source line 1495.
                        // Native block 1070; source line 1528.
                        n1074 = i.base_mask;
                        n1075 = n1074[0u];
                        n1076 = uint4(i.base.words[0u][0u], 0u, 0u, 0u);
                        n1077 = n1076[0u];
                        n1078 = (n1077 & 0x00800000u);
                        n1079 = (n1078 != 0x00000000u);
                        n1080 = (n1075 > asfloat(0x3f008081u));
                        n1081 = select(n1080, asfloat(0x3f800000u), asfloat(0x00000000u));
                        n1082 = select(n1079, n1081, n1075);
                        n1083 = (n1082 * n1044);
                        precise float phi_1070_1085 = n543;
                        precise float phi_1070_1086 = n1083;
                        n1085 = phi_1070_1085;
                        n1086 = phi_1070_1086;
                    }
                }
            } else {
                // Native block 801; source line 1181.
                n802 = (n583 & 0x10000000u);
                n803 = (n802 != 0x00000000u);
                n804 = (n543 * i.dynamic_fade);
                n805 = select(n803, n804, n543);
                n806 = (n583 & 0x00000800u);
                n807 = (n806 == 0x00000000u);
                if (n807) {
                    precise float phi_801_926 = n805;
                    precise float phi_801_927 = asfloat(0x3f000000u);
                    n926 = phi_801_926;
                    n927 = phi_801_927;
                } else {
                    // Native block 808; source line 1190.
                    // Native block 829; source line 1223.
                    n833 = uint4(i.raw.words[0u][1u], 0u, 0u, 0u);
                    n834 = n833[0u];
                    n835 = (n834 & 0x00000040u);
                    n839 = i.t75;
                    n840 = n839[0u];
                    n841 = (n834 & 0x00010000u);
                    n842 = (n841 == 0x00000000u);
                    if (n842) {
                        // Native block 845; source line 1243.
                        n846 = (n835 == 0x00000000u);
                        if (n846) {
                            precise float phi_845_855 = n840;
                            n855 = phi_845_855;
                        } else {
                            // Native block 847; source line 1247.
                            n849 = uint4(i.raw.words[5u][2u], 0u, 0u, 0u);
                            n850 = n849[0u];
                            n851 = (n850 != 0x00000000u);
                            n852 = (asfloat(0x3f800000u) - n840);
                            n853 = select(n851, n852, n840);
                            precise float phi_847_855 = n853;
                            n855 = phi_847_855;
                        }
                        // Native block 854; source line 1256.
                        n857 = uint4(i.raw.words[1u][3u], 0u, 0u, 0u);
                        n858 = n857[0u];
                        n859 = (n858 << (0x00000004u & 31u));
                        n860 = (n859 & 0x00007ff0u);
                        n861 = float2(f16tof32((n860 & 65535u) & 65535u), f16tof32((n860 & 65535u) >> 16u)).x;
                        n862 = (n858 >> (0x00000007u & 31u));
                        n863 = (n862 & 0x00007ff0u);
                        n864 = float2(f16tof32((n863 & 65535u) & 65535u), f16tof32((n863 & 65535u) >> 16u)).x;
                        n865 = (asfloat(0x3f800000u) - n805);
                        n866 = max(n865, asfloat(0x33ff8cf1u));
                        n867 = asuint(n805);
                        n868 = float(asint(n867));
                        n869 = (n868 + asfloat(0xce7dfc4au));
                        n870 = (n864 * n869);
                        n871 = (n870 + asfloat(0x4e7dfc4au));
                        if (!qcm_5f32_layer_finite(n871) || n871 < -2147483648.0 || n871 >= 2147483648.0) { return qcm_5f32_layer_weight_make(0.0,-1.0,false); }
                        n872 = asuint(int(n871));
                        n873 = asfloat(n872);
                        n874 = asuint(n866);
                        n875 = float(asint(n874));
                        n876 = (n875 + asfloat(0xce7dfc4au));
                        n877 = (n876 * n864);
                        n878 = (n877 + asfloat(0x4e7dfc4au));
                        if (!qcm_5f32_layer_finite(n878) || n878 < -2147483648.0 || n878 >= 2147483648.0) { return qcm_5f32_layer_weight_make(0.0,-1.0,false); }
                        n879 = asuint(int(n878));
                        n880 = asfloat(n879);
                        n881 = (n873 * n861);
                        n882 = (n880 * n861);
                        n883 = (n866 - n881);
                        n884 = (n882 + n866);
                        n885 = clamp(n883, 0.0, 1.0);
                        n886 = clamp(n884, 0.0, 1.0);
                        n887 = (n855 - n885);
                        n888 = (n886 - n885);
                        n889 = asuint(n888);
                        n890 = (0x7ef311c2u - n889);
                        n891 = asfloat(n890);
                        n892 = (n891 * n887);
                        n893 = clamp(n892, 0.0, 1.0);
                        precise float phi_854_895 = n893;
                        n895 = phi_854_895;
                    } else {
                        // Native block 843; source line 1239.
                        n844 = (n840 * n805);
                        precise float phi_843_895 = n844;
                        n895 = phi_843_895;
                    }
                    // Native block 894; source line 1298.
                    n897 = uint4(i.raw.words[6u][3u], 0u, 0u, 0u);
                    n898 = n897[0u];
                    n899 = (n898 & 0x0000ffffu);
                    n900 = float2(f16tof32((n899 & 65535u) & 65535u), f16tof32((n899 & 65535u) >> 16u)).x;
                    n901 = (n900 != asfloat(0x00000000u));
                    if (n901) {
                        // Native block 902; source line 1308.
                        n903 = (n898 >> (0x00000010u & 31u));
                        n904 = float2(f16tof32((n903 & 65535u) & 65535u), f16tof32((n903 & 65535u) >> 16u)).x;
                        n905 = (n900 < asfloat(0x00000000u));
                        n906 = (asfloat(0x3f800000u) - n840);
                        n907 = select(n905, n906, n840);
                        n908 = abs(n900);
                        n909 = (n904 * asfloat(0x4afe2500u));
                        n910 = (asfloat(0x4e7dfc4au) - n909);
                        if (!qcm_5f32_layer_finite(n910) || n910 < -2147483648.0 || n910 >= 2147483648.0) { return qcm_5f32_layer_weight_make(0.0,-1.0,false); }
                        n911 = asuint(int(n910));
                        n912 = asfloat(n911);
                        n913 = (n908 * n912);
                        n914 = (asfloat(0x3f000000u) - n913);
                        n915 = (n913 + asfloat(0x3f000000u));
                        n916 = clamp(n914, 0.0, 1.0);
                        n917 = clamp(n915, 0.0, 1.0);
                        n918 = (n907 - n916);
                        n919 = (n917 - n916);
                        n920 = asuint(n919);
                        n921 = (0x7ef311c2u - n920);
                        n922 = asfloat(n921);
                        n923 = (n922 * n918);
                        n924 = clamp(n923, 0.0, 1.0);
                        precise float phi_902_926 = n895;
                        precise float phi_902_927 = n924;
                        n926 = phi_902_926;
                        n927 = phi_902_927;
                    } else {
                        precise float phi_894_926 = n895;
                        precise float phi_894_927 = asfloat(0xbf800000u);
                        n926 = phi_894_926;
                        n927 = phi_894_927;
                    }
                }
                // Native block 925; source line 1333.
                n928 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
                n929 = n928[0u];
                n930 = (n929 & 0x00000400u);
                n931 = (n930 == 0x00000000u);
                if (n931) {
                    precise float phi_925_969 = n926;
                    precise float phi_925_970 = n927;
                    n969 = phi_925_969;
                    n970 = phi_925_970;
                } else {
                    // Native block 932; source line 1342.
                    // Native block 953; source line 1375.
                    n957 = i.t74;
                    n958 = n957[0u];
                    n959 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
                    n960 = n959[0u];
                    n961 = (n960 & 0x00800000u);
                    n962 = (n961 != 0x00000000u);
                    n963 = (n958 > asfloat(0x3f008081u));
                    n964 = select(n963, asfloat(0x3f800000u), asfloat(0x00000000u));
                    n965 = select(n962, n964, n958);
                    n966 = (n965 * n926);
                    n967 = (n965 * n927);
                    precise float phi_953_969 = n966;
                    precise float phi_953_970 = n967;
                    n969 = phi_953_969;
                    n970 = phi_953_970;
                }
                // Native block 968; source line 1392.
                n971 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
                n972 = n971[0u];
                n973 = (n972 & 0x00000800u);
                n974 = (n973 != 0x00000000u);
                n975 = select(n974, n970, asfloat(0xbf800000u));
                precise float phi_968_1085 = n969;
                precise float phi_968_1086 = n975;
                n1085 = phi_968_1085;
                n1086 = phi_968_1086;
            }
            // Native block 1084; source line 1544.
        }
    }

 return qcm_5f32_layer_weight_make(n1085,n1086,previous.valid && qcm_5f32_layer_finite(n1085) && qcm_5f32_layer_finite(n1086));
}

qcm_5f32_layer_state qcm_5f32_layer_advance(qcm_5f32_layer_input i, qcm_5f32_layer_state previous, uint k, qcm_5f32_layer_weight weight_edge) {
 if (!previous.valid || !weight_edge.valid) { return qcm_5f32_layer_empty(false); }
    float n430 = previous.xy.x;
    float n431 = previous.xy.y;
    float n432 = previous.rgb.x;
    float n433 = previous.rgb.y;
    float n434 = previous.rgb.z;
    float n435 = previous.emission.x;
    float n436 = previous.emission.y;
    float n437 = previous.emission.z;
    float n438 = previous.mfp.x;
    float n439 = previous.mfp.y;
    float n440 = previous.mfp.z;
    float n441 = previous.side_rgb.x;
    float n442 = previous.side_rgb.y;
    float n443 = previous.side_rgb.z;
    float n444 = previous.transport.x;
    float n445 = previous.transport.y;
    float n446 = previous.transport.z;
    float n447 = previous.s;
    float n448 = previous.opacity;
    float n449 = previous.ao;
    float n450 = previous.g;
    float n451 = previous.thickness;
    float n452 = previous.amount;
    float n453 = previous.shape;
    float n454 = previous.presence;
    float n455 = previous.retro;
    float n456 = previous.luminance;
    float n457 = previous.aux0;
    float n458 = previous.aux1;
    float n459 = previous.edge;
    uint n460 = k;
    uint4 n464 = (uint4)0;
    uint n465 = (uint)0;
    uint n466 = (uint)0;
    bool n467 = (bool)0;
    bool n468 = (bool)0;
    uint4 n471 = (uint4)0;
    uint n472 = (uint)0;
    uint n473 = (uint)0;
    uint n474 = (uint)0;
    bool n475 = (bool)0;
    uint n476 = (uint)0;
    bool n477 = (bool)0;
    bool n479 = (bool)0;
    bool n481 = (bool)0;
    bool n483 = (bool)0;
    float n484 = (float)0;
    float n486 = (float)0;
    float4 n512 = (float4)0;
    float n513 = (float)0;
    float n514 = (float)0;
    uint4 n516 = (uint4)0;
    uint n517 = (uint)0;
    uint n518 = (uint)0;
    bool n519 = (bool)0;
    uint n521 = (uint)0;
    bool n522 = (bool)0;
    uint4 n524 = (uint4)0;
    uint n525 = (uint)0;
    uint n526 = (uint)0;
    float n527 = (float)0;
    uint4 n529 = (uint4)0;
    uint n530 = (uint)0;
    uint n531 = (uint)0;
    float n532 = (float)0;
    float n533 = (float)0;
    float n534 = (float)0;
    float n535 = (float)0;
    float n536 = (float)0;
    float n537 = (float)0;
    float n538 = (float)0;
    float n539 = (float)0;
    float n540 = (float)0;
    float n541 = (float)0;
    float n543 = (float)0;
    uint4 n545 = (uint4)0;
    uint n546 = (uint)0;
    uint n547 = (uint)0;
    uint n548 = (uint)0;
    float n549 = (float)0;
    uint n550 = (uint)0;
    uint n551 = (uint)0;
    float n552 = (float)0;
    uint n553 = (uint)0;
    uint n554 = (uint)0;
    float n555 = (float)0;
    float4 n556 = (float4)0;
    float n557 = (float)0;
    float n558 = (float)0;
    float n559 = (float)0;
    float n560 = (float)0;
    uint4 n562 = (uint4)0;
    uint n563 = (uint)0;
    uint n564 = (uint)0;
    float n565 = (float)0;
    float n566 = (float)0;
    uint n567 = (uint)0;
    uint n568 = (uint)0;
    float n569 = (float)0;
    float n570 = (float)0;
    uint n571 = (uint)0;
    uint n572 = (uint)0;
    float n573 = (float)0;
    float n574 = (float)0;
    uint4 n582 = (uint4)0;
    uint n583 = (uint)0;
    uint n584 = (uint)0;
    bool n585 = (bool)0;
    uint n587 = (uint)0;
    bool n588 = (bool)0;
    float n589 = (float)0;
    float n590 = (float)0;
    float n591 = (float)0;
    float n592 = (float)0;
    uint n595 = (uint)0;
    bool n596 = (bool)0;
    uint n631 = (uint)0;
    bool n632 = (bool)0;
    uint4 n659 = (uint4)0;
    uint n660 = (uint)0;
    uint n661 = (uint)0;
    uint n662 = (uint)0;
    uint n663 = (uint)0;
    float n664 = (float)0;
    float n665 = (float)0;
    uint n693 = (uint)0;
    bool n694 = (bool)0;
    uint n695 = (uint)0;
    bool n696 = (bool)0;
    bool n713 = (bool)0;
    bool n767 = (bool)0;
    bool n768 = (bool)0;
    bool n769 = (bool)0;
    uint n802 = (uint)0;
    bool n803 = (bool)0;
    float n804 = (float)0;
    float n805 = (float)0;
    uint n806 = (uint)0;
    bool n807 = (bool)0;
    uint4 n833 = (uint4)0;
    uint n834 = (uint)0;
    uint n835 = (uint)0;
    float4 n839 = (float4)0;
    float n840 = (float)0;
    uint n841 = (uint)0;
    bool n842 = (bool)0;
    float n844 = (float)0;
    bool n846 = (bool)0;
    uint4 n849 = (uint4)0;
    uint n850 = (uint)0;
    bool n851 = (bool)0;
    float n852 = (float)0;
    float n853 = (float)0;
    float n855 = (float)0;
    uint4 n857 = (uint4)0;
    uint n858 = (uint)0;
    uint n859 = (uint)0;
    uint n860 = (uint)0;
    float n861 = (float)0;
    uint n862 = (uint)0;
    uint n863 = (uint)0;
    float n864 = (float)0;
    float n865 = (float)0;
    float n866 = (float)0;
    uint n867 = (uint)0;
    float n868 = (float)0;
    float n869 = (float)0;
    float n870 = (float)0;
    float n871 = (float)0;
    uint n872 = (uint)0;
    float n873 = (float)0;
    uint n874 = (uint)0;
    float n875 = (float)0;
    float n876 = (float)0;
    float n877 = (float)0;
    float n878 = (float)0;
    uint n879 = (uint)0;
    float n880 = (float)0;
    float n881 = (float)0;
    float n882 = (float)0;
    float n883 = (float)0;
    float n884 = (float)0;
    float n885 = (float)0;
    float n886 = (float)0;
    float n887 = (float)0;
    float n888 = (float)0;
    uint n889 = (uint)0;
    uint n890 = (uint)0;
    float n891 = (float)0;
    float n892 = (float)0;
    float n893 = (float)0;
    float n895 = (float)0;
    uint4 n897 = (uint4)0;
    uint n898 = (uint)0;
    uint n899 = (uint)0;
    float n900 = (float)0;
    bool n901 = (bool)0;
    uint n903 = (uint)0;
    float n904 = (float)0;
    bool n905 = (bool)0;
    float n906 = (float)0;
    float n907 = (float)0;
    float n908 = (float)0;
    float n909 = (float)0;
    float n910 = (float)0;
    uint n911 = (uint)0;
    float n912 = (float)0;
    float n913 = (float)0;
    float n914 = (float)0;
    float n915 = (float)0;
    float n916 = (float)0;
    float n917 = (float)0;
    float n918 = (float)0;
    float n919 = (float)0;
    uint n920 = (uint)0;
    uint n921 = (uint)0;
    float n922 = (float)0;
    float n923 = (float)0;
    float n924 = (float)0;
    float n926 = (float)0;
    float n927 = (float)0;
    uint4 n928 = (uint4)0;
    uint n929 = (uint)0;
    uint n930 = (uint)0;
    bool n931 = (bool)0;
    float4 n957 = (float4)0;
    float n958 = (float)0;
    uint4 n959 = (uint4)0;
    uint n960 = (uint)0;
    uint n961 = (uint)0;
    bool n962 = (bool)0;
    bool n963 = (bool)0;
    float n964 = (float)0;
    float n965 = (float)0;
    float n966 = (float)0;
    float n967 = (float)0;
    float n969 = (float)0;
    float n970 = (float)0;
    uint4 n971 = (uint4)0;
    uint n972 = (uint)0;
    uint n973 = (uint)0;
    bool n974 = (bool)0;
    float n975 = (float)0;
    uint4 n977 = (uint4)0;
    uint n978 = (uint)0;
    uint n979 = (uint)0;
    bool n980 = (bool)0;
    float4 n1012 = (float4)0;
    float n1013 = (float)0;
    uint4 n1015 = (uint4)0;
    uint n1016 = (uint)0;
    uint n1017 = (uint)0;
    float n1018 = (float)0;
    bool n1019 = (bool)0;
    uint n1021 = (uint)0;
    float n1022 = (float)0;
    bool n1023 = (bool)0;
    float n1024 = (float)0;
    float n1025 = (float)0;
    float n1026 = (float)0;
    float n1027 = (float)0;
    float n1028 = (float)0;
    uint n1029 = (uint)0;
    float n1030 = (float)0;
    float n1031 = (float)0;
    float n1032 = (float)0;
    float n1033 = (float)0;
    float n1034 = (float)0;
    float n1035 = (float)0;
    float n1036 = (float)0;
    float n1037 = (float)0;
    uint n1038 = (uint)0;
    uint n1039 = (uint)0;
    float n1040 = (float)0;
    float n1041 = (float)0;
    float n1042 = (float)0;
    float n1044 = (float)0;
    uint4 n1045 = (uint4)0;
    uint n1046 = (uint)0;
    uint n1047 = (uint)0;
    bool n1048 = (bool)0;
    float4 n1074 = (float4)0;
    float n1075 = (float)0;
    uint4 n1076 = (uint4)0;
    uint n1077 = (uint)0;
    uint n1078 = (uint)0;
    bool n1079 = (bool)0;
    bool n1080 = (bool)0;
    float n1081 = (float)0;
    float n1082 = (float)0;
    float n1083 = (float)0;
    float n1085 = (float)0;
    float n1086 = (float)0;
    bool n1087 = (bool)0;
    bool n1088 = (bool)0;
    uint4 n1090 = (uint4)0;
    uint n1091 = (uint)0;
    uint n1092 = (uint)0;
    bool n1093 = (bool)0;
    uint4 n1094 = (uint4)0;
    uint n1095 = (uint)0;
    uint n1096 = (uint)0;
    bool n1097 = (bool)0;
    uint n1098 = (uint)0;
    bool n1099 = (bool)0;
    bool n1100 = (bool)0;
    uint4 n1102 = (uint4)0;
    uint n1103 = (uint)0;
    uint n1104 = (uint)0;
    float n1105 = (float)0;
    float n1106 = (float)0;
    uint n1107 = (uint)0;
    uint n1108 = (uint)0;
    float n1109 = (float)0;
    float n1110 = (float)0;
    uint n1111 = (uint)0;
    uint n1112 = (uint)0;
    float n1113 = (float)0;
    float n1114 = (float)0;
    uint n1115 = (uint)0;
    float n1116 = (float)0;
    uint4 n1117 = (uint4)0;
    uint n1118 = (uint)0;
    uint n1119 = (uint)0;
    float n1120 = (float)0;
    float n1121 = (float)0;
    uint n1122 = (uint)0;
    uint n1123 = (uint)0;
    float n1124 = (float)0;
    float n1125 = (float)0;
    uint n1126 = (uint)0;
    uint n1127 = (uint)0;
    float n1128 = (float)0;
    float n1129 = (float)0;
    uint n1130 = (uint)0;
    float n1131 = (float)0;
    uint4 n1133 = (uint4)0;
    uint n1134 = (uint)0;
    uint n1135 = (uint)0;
    float n1136 = (float)0;
    uint n1137 = (uint)0;
    float n1138 = (float)0;
    uint4 n1139 = (uint4)0;
    uint n1140 = (uint)0;
    uint n1141 = (uint)0;
    float n1142 = (float)0;
    uint4 n1144 = (uint4)0;
    uint n1145 = (uint)0;
    uint n1146 = (uint)0;
    float n1147 = (float)0;
    uint n1148 = (uint)0;
    uint n1149 = (uint)0;
    float n1150 = (float)0;
    uint n1151 = (uint)0;
    bool n1152 = (bool)0;
    uint n1153 = (uint)0;
    bool n1154 = (bool)0;
    uint4 n1156 = (uint4)0;
    uint n1157 = (uint)0;
    uint n1158 = (uint)0;
    uint n1159 = (uint)0;
    float n1160 = (float)0;
    uint n1161 = (uint)0;
    bool n1162 = (bool)0;
    uint4 n1164 = (uint4)0;
    uint n1165 = (uint)0;
    uint n1166 = (uint)0;
    bool n1167 = (bool)0;
    uint4 n1169 = (uint4)0;
    uint n1170 = (uint)0;
    uint n1171 = (uint)0;
    float n1172 = (float)0;
    uint4 n1173 = (uint4)0;
    uint n1174 = (uint)0;
    uint n1175 = (uint)0;
    float n1176 = (float)0;
    uint n1177 = (uint)0;
    float n1178 = (float)0;
    uint n1179 = (uint)0;
    bool n1180 = (bool)0;
    uint n1181 = (uint)0;
    bool n1182 = (bool)0;
    uint n1183 = (uint)0;
    bool n1184 = (bool)0;
    uint n1185 = (uint)0;
    bool n1186 = (bool)0;
    uint n1187 = (uint)0;
    bool n1188 = (bool)0;
    uint4 n1189 = (uint4)0;
    uint n1190 = (uint)0;
    uint n1191 = (uint)0;
    bool n1192 = (bool)0;
    uint n1193 = (uint)0;
    uint n1194 = (uint)0;
    float n1195 = (float)0;
    uint n1196 = (uint)0;
    uint n1197 = (uint)0;
    float n1198 = (float)0;
    uint n1199 = (uint)0;
    float n1200 = (float)0;
    float n1201 = (float)0;
    uint4 n1203 = (uint4)0;
    uint n1204 = (uint)0;
    uint n1205 = (uint)0;
    uint n1206 = (uint)0;
    float n1207 = (float)0;
    uint4 n1209 = (uint4)0;
    uint n1210 = (uint)0;
    uint n1211 = (uint)0;
    float n1212 = (float)0;
    uint4 n1214 = (uint4)0;
    uint n1215 = (uint)0;
    uint n1216 = (uint)0;
    float n1217 = (float)0;
    float n1218 = (float)0;
    uint4 n1220 = (uint4)0;
    uint n1221 = (uint)0;
    uint n1222 = (uint)0;
    uint n1223 = (uint)0;
    float n1224 = (float)0;
    uint n1225 = (uint)0;
    uint n1226 = (uint)0;
    float n1227 = (float)0;
    uint n1228 = (uint)0;
    uint n1229 = (uint)0;
    float n1230 = (float)0;
    float4 n1352 = (float4)0;
    float n1353 = (float)0;
    float n1354 = (float)0;
    float n1355 = (float)0;
    float n1356 = (float)0;
    float n1358 = (float)0;
    float n1359 = (float)0;
    float n1360 = (float)0;
    float n1361 = (float)0;
    float4 n1363 = (float4)0;
    float n1364 = (float)0;
    float n1366 = (float)0;
    uint n1368 = (uint)0;
    float n1369 = (float)0;
    uint n1370 = (uint)0;
    uint n1371 = (uint)0;
    float n1372 = (float)0;
    float n1373 = (float)0;
    float n1374 = (float)0;
    float n1375 = (float)0;
    uint n1377 = (uint)0;
    uint n1378 = (uint)0;
    uint n1379 = (uint)0;
    float n1380 = (float)0;
    float n1381 = (float)0;
    float n1382 = (float)0;
    float n1383 = (float)0;
    float n1384 = (float)0;
    float n1385 = (float)0;
    uint n1386 = (uint)0;
    uint n1387 = (uint)0;
    uint n1388 = (uint)0;
    float n1389 = (float)0;
    float n1390 = (float)0;
    float n1391 = (float)0;
    float n1392 = (float)0;
    float n1393 = (float)0;
    float n1394 = (float)0;
    uint n1395 = (uint)0;
    uint n1396 = (uint)0;
    uint n1397 = (uint)0;
    float n1398 = (float)0;
    float n1399 = (float)0;
    float n1400 = (float)0;
    float n1401 = (float)0;
    float n1402 = (float)0;
    float n1403 = (float)0;
    float n1404 = (float)0;
    float n1405 = (float)0;
    float n1406 = (float)0;
    float n1407 = (float)0;
    float n1408 = (float)0;
    float n1409 = (float)0;
    float n1410 = (float)0;
    float n1411 = (float)0;
    float n1412 = (float)0;
    float n1413 = (float)0;
    float n1414 = (float)0;
    float n1415 = (float)0;
    float n1416 = (float)0;
    float n1417 = (float)0;
    float n1418 = (float)0;
    float n1419 = (float)0;
    float n1420 = (float)0;
    float n1421 = (float)0;
    float n1422 = (float)0;
    float n1423 = (float)0;
    float n1424 = (float)0;
    float n1425 = (float)0;
    float n1426 = (float)0;
    float n1427 = (float)0;
    float n1428 = (float)0;
    float n1429 = (float)0;
    float n1430 = (float)0;
    float n1431 = (float)0;
    float n1432 = (float)0;
    float n1433 = (float)0;
    float n1434 = (float)0;
    float n1437 = (float)0;
    float n1438 = (float)0;
    float n1439 = (float)0;
    float n1440 = (float)0;
    float n1441 = (float)0;
    float n1442 = (float)0;
    float n1443 = (float)0;
    float n1444 = (float)0;
    float n1445 = (float)0;
    float n1446 = (float)0;
    float n1447 = (float)0;
    float n1448 = (float)0;
    float n1449 = (float)0;
    float n1450 = (float)0;
    float n1451 = (float)0;
    float n1452 = (float)0;
    float n1453 = (float)0;
    float n1454 = (float)0;
    float n1455 = (float)0;
    float n1456 = (float)0;
    float n1457 = (float)0;
    float n1458 = (float)0;
    float n1459 = (float)0;
    float n1460 = (float)0;
    float n1461 = (float)0;
    float n1462 = (float)0;
    float n1463 = (float)0;
    float n1464 = (float)0;
    float n1465 = (float)0;
    float n1466 = (float)0;
    float n1467 = (float)0;
    float n1468 = (float)0;
    float n1469 = (float)0;
    float n1471 = (float)0;
    float n1472 = (float)0;
    float n1473 = (float)0;
    float n1474 = (float)0;
    float n1475 = (float)0;
    float n1476 = (float)0;
    float n1477 = (float)0;
    float n1478 = (float)0;
    float n1479 = (float)0;
    float n1480 = (float)0;
    float n1481 = (float)0;
    float n1482 = (float)0;
    float n1483 = (float)0;
    float n1484 = (float)0;
    float n1485 = (float)0;
    float n1487 = (float)0;
    float n1488 = (float)0;
    float n1489 = (float)0;
    float n1490 = (float)0;
    float n1491 = (float)0;
    float n1492 = (float)0;
    float n1493 = (float)0;
    float n1494 = (float)0;
    float n1495 = (float)0;
    float4 n1497 = (float4)0;
    float n1498 = (float)0;
    float n1499 = (float)0;
    float n1500 = (float)0;
    float n1501 = (float)0;
    float n1502 = (float)0;
    float n1503 = (float)0;
    float4 n1505 = (float4)0;
    float n1506 = (float)0;
    float n1507 = (float)0;
    float n1508 = (float)0;
    float n1509 = (float)0;
    float n1511 = (float)0;
    float n1512 = (float)0;
    float n1513 = (float)0;
    float n1514 = (float)0;
    float n1515 = (float)0;
    float n1516 = (float)0;
    float n1517 = (float)0;
    float n1518 = (float)0;
    float n1519 = (float)0;
    float n1521 = (float)0;
    float n1522 = (float)0;
    float n1523 = (float)0;
    float4 n1525 = (float4)0;
    float n1526 = (float)0;
    float n1527 = (float)0;
    float n1528 = (float)0;
    float n1529 = (float)0;
    uint n1530 = (uint)0;
    float n1531 = (float)0;
    uint n1532 = (uint)0;
    uint n1533 = (uint)0;
    float n1534 = (float)0;
    uint n1535 = (uint)0;
    uint n1536 = (uint)0;
    float n1537 = (float)0;
    float n1538 = (float)0;
    float n1539 = (float)0;
    float n1540 = (float)0;
    float n1541 = (float)0;
    float n1542 = (float)0;
    float n1543 = (float)0;
    float n1544 = (float)0;
    float n1545 = (float)0;
    float n1546 = (float)0;
    float n1547 = (float)0;
    float n1548 = (float)0;
    float n1549 = (float)0;
    float n1550 = (float)0;
    float n1551 = (float)0;
    float n1552 = (float)0;
    float n1553 = (float)0;
    float n1554 = (float)0;
    float n1555 = (float)0;
    float n1556 = (float)0;
    float n1557 = (float)0;
    float n1558 = (float)0;
    float n1559 = (float)0;
    float n1560 = (float)0;
    float n1561 = (float)0;
    float n1562 = (float)0;
    float n1563 = (float)0;
    float n1565 = (float)0;
    float n1566 = (float)0;
    float n1567 = (float)0;
    float n1568 = (float)0;
    float n1569 = (float)0;
    float n1570 = (float)0;
    float n1571 = (float)0;
    float n1573 = (float)0;
    float n1574 = (float)0;
    float n1575 = (float)0;
    float n1577 = (float)0;
    float n1578 = (float)0;
    float n1579 = (float)0;
    float n1580 = (float)0;
    uint n1581 = (uint)0;
    bool n1582 = (bool)0;
    float4 n1584 = (float4)0;
    float n1585 = (float)0;
    float n1586 = (float)0;
    float n1587 = (float)0;
    float n1588 = (float)0;
    float n1589 = (float)0;
    float n1590 = (float)0;
    float n1592 = (float)0;
    float n1593 = (float)0;
    float n1594 = (float)0;
    float n1595 = (float)0;
    float n1596 = (float)0;
    float n1597 = (float)0;
    float n1599 = (float)0;
    float n1600 = (float)0;
    float n1601 = (float)0;
    float n1603 = (float)0;
    float n1604 = (float)0;
    float n1606 = (float)0;
    float n1608 = (float)0;
    float n1609 = (float)0;
    float n1610 = (float)0;
    float n1612 = (float)0;
    float n1613 = (float)0;
    float n1614 = (float)0;
    float n1615 = (float)0;
    bool n1616 = (bool)0;
    float n1618 = (float)0;
    float n1619 = (float)0;
    float n1620 = (float)0;
    float n1621 = (float)0;
    float n1622 = (float)0;
    float n1623 = (float)0;
    float n1624 = (float)0;
    float n1626 = (float)0;
    float n1627 = (float)0;
    float n1628 = (float)0;
    float n1629 = (float)0;
    float n1630 = (float)0;
    float n1631 = (float)0;
    float n1632 = (float)0;
    float n1633 = (float)0;
    float n1634 = (float)0;
    float n1635 = (float)0;
    float n1636 = (float)0;
    float n1637 = (float)0;
    float n1639 = (float)0;
    float n1640 = (float)0;
    float n1641 = (float)0;
    float n1642 = (float)0;
    float n1643 = (float)0;
    float n1644 = (float)0;
    float n1645 = (float)0;
    float n1646 = (float)0;
    float n1647 = (float)0;
    float n1648 = (float)0;
    uint4 n1649 = (uint4)0;
    uint n1650 = (uint)0;
    uint n1651 = (uint)0;
    bool n1652 = (bool)0;
    float4 n1678 = (float4)0;
    float n1679 = (float)0;
    float n1680 = (float)0;
    float n1681 = (float)0;
    uint4 n1682 = (uint4)0;
    uint n1683 = (uint)0;
    uint n1684 = (uint)0;
    float n1685 = (float)0;
    float n1686 = (float)0;
    uint n1687 = (uint)0;
    uint n1688 = (uint)0;
    float n1689 = (float)0;
    float n1690 = (float)0;
    uint n1691 = (uint)0;
    uint n1692 = (uint)0;
    float n1693 = (float)0;
    float n1694 = (float)0;
    float n1695 = (float)0;
    float n1696 = (float)0;
    float n1697 = (float)0;
    float n1698 = (float)0;
    float n1699 = (float)0;
    float n1700 = (float)0;
    float n1702 = (float)0;
    float n1703 = (float)0;
    float n1704 = (float)0;
    uint4 n1706 = (uint4)0;
    uint n1707 = (uint)0;
    uint n1708 = (uint)0;
    bool n1709 = (bool)0;
    float n1710 = (float)0;
    uint4 n1711 = (uint4)0;
    uint n1712 = (uint)0;
    uint n1713 = (uint)0;
    uint n1714 = (uint)0;
    float n1715 = (float)0;
    float n1716 = (float)0;
    float n1717 = (float)0;
    float n1718 = (float)0;
    float n1719 = (float)0;
    float n1720 = (float)0;
    float n1721 = (float)0;
    float n1722 = (float)0;
    float n1723 = (float)0;
    float n1724 = (float)0;
    float n1725 = (float)0;
    float n1726 = (float)0;
    float n1727 = (float)0;
    float n1728 = (float)0;
    uint4 n1729 = (uint4)0;
    uint n1730 = (uint)0;
    uint n1731 = (uint)0;
    bool n1732 = (bool)0;
    float n1733 = (float)0;
    uint4 n1734 = (uint4)0;
    uint n1735 = (uint)0;
    uint n1736 = (uint)0;
    bool n1737 = (bool)0;
    uint n1738 = (uint)0;
    bool n1739 = (bool)0;
    uint n1740 = (uint)0;
    bool n1741 = (bool)0;
    uint n1742 = (uint)0;
    bool n1743 = (bool)0;
    uint n1744 = (uint)0;
    bool n1745 = (bool)0;
    uint n1746 = (uint)0;
    bool n1747 = (bool)0;
    uint n1748 = (uint)0;
    bool n1749 = (bool)0;
    bool n1750 = (bool)0;
    bool n1751 = (bool)0;
    uint n1752 = (uint)0;
    bool n1753 = (bool)0;
    bool n1754 = (bool)0;
    bool n1755 = (bool)0;
    uint n1756 = (uint)0;
    bool n1757 = (bool)0;
    bool n1758 = (bool)0;
    bool n1759 = (bool)0;
    uint n1760 = (uint)0;
    bool n1761 = (bool)0;
    uint n1762 = (uint)0;
    bool n1763 = (bool)0;
    uint n1764 = (uint)0;
    uint n1765 = (uint)0;
    uint n1766 = (uint)0;
    bool n1768 = (bool)0;
    float n1770 = (float)0;
    float n1771 = (float)0;
    bool n1772 = (bool)0;
    float n1774 = (float)0;
    float n1775 = (float)0;
    float n1776 = (float)0;
    float n1777 = (float)0;
    float n1778 = (float)0;
    float n1779 = (float)0;
    float n1780 = (float)0;
    float n1781 = (float)0;
    float n1782 = (float)0;
    float n1783 = (float)0;
    float n1784 = (float)0;
    float n1785 = (float)0;
    float n1786 = (float)0;
    float n1787 = (float)0;
    float n1788 = (float)0;
    float n1789 = (float)0;
    float n1790 = (float)0;
    float n1791 = (float)0;
    float n1792 = (float)0;
    float n1793 = (float)0;
    float n1794 = (float)0;
    float n1795 = (float)0;
    float n1796 = (float)0;
    float n1797 = (float)0;
    float n1798 = (float)0;
    float n1799 = (float)0;
    float n1800 = (float)0;
    float n1801 = (float)0;
    float n1802 = (float)0;
    float n1803 = (float)0;
    float n1804 = (float)0;
    bool n1806 = (bool)0;
    float n1808 = (float)0;
    float n1809 = (float)0;
    float n1810 = (float)0;
    float n1811 = (float)0;
    float n1812 = (float)0;
    float n1813 = (float)0;
    float n1814 = (float)0;
    float n1815 = (float)0;
    float n1816 = (float)0;
    float n1817 = (float)0;
    float n1818 = (float)0;
    float n1819 = (float)0;
    float4 n1820 = (float4)0;
    float n1821 = (float)0;
    float n1822 = (float)0;
    float n1823 = (float)0;
    float n1824 = (float)0;
    float n1825 = (float)0;
    float n1826 = (float)0;
    float n1827 = (float)0;
    float n1828 = (float)0;
    float n1829 = (float)0;
    float n1830 = (float)0;
    float n1831 = (float)0;
    float n1832 = (float)0;
    float n1833 = (float)0;
    float n1834 = (float)0;
    float n1835 = (float)0;
    float n1836 = (float)0;
    bool n1838 = (bool)0;
    float n1840 = (float)0;
    float n1841 = (float)0;
    float n1842 = (float)0;
    float n1843 = (float)0;
    float n1844 = (float)0;
    float n1845 = (float)0;
    float n1846 = (float)0;
    float n1847 = (float)0;
    float n1848 = (float)0;
    float n1849 = (float)0;
    float n1850 = (float)0;
    float n1851 = (float)0;
    float n1852 = (float)0;
    float n1853 = (float)0;
    float n1854 = (float)0;
    float n1855 = (float)0;
    float n1856 = (float)0;
    float n1857 = (float)0;
    float n1858 = (float)0;
    float n1859 = (float)0;
    float n1860 = (float)0;
    float n1861 = (float)0;
    float n1862 = (float)0;
    float n1863 = (float)0;
    float n1864 = (float)0;
    float n1865 = (float)0;
    float n1866 = (float)0;
    float n1868 = (float)0;
    float n1869 = (float)0;
    float n1870 = (float)0;
    float n1871 = (float)0;
    float n1872 = (float)0;
    float n1873 = (float)0;
    float n1874 = (float)0;
    float n1875 = (float)0;
    float n1876 = (float)0;
    float n1877 = (float)0;
    float n1878 = (float)0;
    bool n1879 = (bool)0;
    float n1881 = (float)0;
    float n1882 = (float)0;
    float n1883 = (float)0;
    float n1884 = (float)0;
    float n1885 = (float)0;
    float n1886 = (float)0;
    float n1887 = (float)0;
    float n1888 = (float)0;
    bool n1889 = (bool)0;
    float n1891 = (float)0;
    float n1892 = (float)0;
    float n1893 = (float)0;
    float n1894 = (float)0;
    float n1895 = (float)0;
    float n1896 = (float)0;
    float n1897 = (float)0;
    float n1898 = (float)0;
    float n1899 = (float)0;
    float n1900 = (float)0;
    float n1901 = (float)0;
    float n1902 = (float)0;
    float n1903 = (float)0;
    float n1904 = (float)0;
    float n1905 = (float)0;
    float n1906 = (float)0;
    float n1907 = (float)0;
    float n1908 = (float)0;
    float n1909 = (float)0;
    float n1910 = (float)0;
    float n1911 = (float)0;
    float n1912 = (float)0;
    float n1913 = (float)0;
    float n1914 = (float)0;
    float n1915 = (float)0;
    float n1916 = (float)0;
    float n1917 = (float)0;
    float n1918 = (float)0;
    float n1919 = (float)0;
    float n1920 = (float)0;
    float n1921 = (float)0;
    float n1922 = (float)0;
    float n1923 = (float)0;
    float n1924 = (float)0;
    float n1925 = (float)0;
    float n1926 = (float)0;
    float n1927 = (float)0;
    float n1928 = (float)0;
    float n1929 = (float)0;
    float n1930 = (float)0;
    float n1931 = (float)0;
    float n1932 = (float)0;
    float n1933 = (float)0;
    float n1934 = (float)0;
    float n1935 = (float)0;
    float n1936 = (float)0;
    float n1937 = (float)0;
    float n1938 = (float)0;
    float n1939 = (float)0;
    float n1940 = (float)0;
    float n1941 = (float)0;
    bool n1943 = (bool)0;
    float n1945 = (float)0;
    float n1946 = (float)0;
    float n1947 = (float)0;
    float n1948 = (float)0;
    float n1949 = (float)0;
    float n1950 = (float)0;
    float n1951 = (float)0;
    float n1952 = (float)0;
    float n1953 = (float)0;
    float n1954 = (float)0;
    float n1955 = (float)0;
    float n1956 = (float)0;
    float n1957 = (float)0;
    float n1958 = (float)0;
    float n1959 = (float)0;
    float n1960 = (float)0;
    float n1961 = (float)0;
    float n1962 = (float)0;
    float n1963 = (float)0;
    float n1964 = (float)0;
    float n1965 = (float)0;
    float n1966 = (float)0;
    float n1967 = (float)0;
    float n1968 = (float)0;
    float n1969 = (float)0;
    float n1970 = (float)0;
    float n1971 = (float)0;
    float n1972 = (float)0;
    float n1973 = (float)0;
    float n1974 = (float)0;
    float n1975 = (float)0;
    float n1976 = (float)0;
    float n1977 = (float)0;
    float n1978 = (float)0;
    float n1979 = (float)0;
    float n1980 = (float)0;
    float n1981 = (float)0;
    float n1982 = (float)0;
    float n1983 = (float)0;
    float n1984 = (float)0;
    float n1985 = (float)0;
    float n1986 = (float)0;
    float n1987 = (float)0;
    float n1988 = (float)0;
    float n1989 = (float)0;
    float n1990 = (float)0;
    float n1991 = (float)0;
    float n1992 = (float)0;
    float n1993 = (float)0;
    float n1994 = (float)0;
    float n1995 = (float)0;
    float n1996 = (float)0;
    float n1997 = (float)0;
    float n1998 = (float)0;
    float n1999 = (float)0;
    float n2000 = (float)0;
    float n2001 = (float)0;
    float n2002 = (float)0;
    float n2003 = (float)0;
    float n2004 = (float)0;
    float n2005 = (float)0;
    float n2006 = (float)0;
    float n2007 = (float)0;
    bool n2009 = (bool)0;
    float n2011 = (float)0;
    float n2012 = (float)0;
    float n2013 = (float)0;
    float n2014 = (float)0;
    float n2015 = (float)0;
    float n2016 = (float)0;
    float n2017 = (float)0;
    float n2018 = (float)0;
    float n2019 = (float)0;
    float n2020 = (float)0;
    float n2021 = (float)0;
    float n2022 = (float)0;
    float n2023 = (float)0;
    float n2024 = (float)0;
    float n2025 = (float)0;
    float n2026 = (float)0;
    float n2027 = (float)0;
    float n2028 = (float)0;
    float n2029 = (float)0;
    float n2030 = (float)0;
    float n2031 = (float)0;
    float n2032 = (float)0;
    float n2033 = (float)0;
    float n2034 = (float)0;
    float n2035 = (float)0;
    float n2036 = (float)0;
    float n2037 = (float)0;
    float n2038 = (float)0;
    float n2039 = (float)0;
    float n2040 = (float)0;
    float n2041 = (float)0;
    float n2042 = (float)0;
    float n2043 = (float)0;
    float n2044 = (float)0;
    float n2045 = (float)0;
    float n2046 = (float)0;
    float n2047 = (float)0;
    float n2048 = (float)0;
    float n2049 = (float)0;
    float n2050 = (float)0;
    float n2051 = (float)0;
    float n2052 = (float)0;
    float n2053 = (float)0;
    float n2054 = (float)0;
    float n2056 = (float)0;
    float n2057 = (float)0;
    float n2058 = (float)0;
    float n2059 = (float)0;
    float n2060 = (float)0;
    float n2061 = (float)0;
    float n2062 = (float)0;
    float n2063 = (float)0;
    float n2064 = (float)0;
    float n2065 = (float)0;
    float n2066 = (float)0;
    float n2067 = (float)0;
    float n2068 = (float)0;
    float n2069 = (float)0;
    float n2070 = (float)0;
    float n2071 = (float)0;
    float n2072 = (float)0;
    float n2073 = (float)0;
    float n2074 = (float)0;
    float n2075 = (float)0;
    float n2076 = (float)0;
    float n2077 = (float)0;
    float n2078 = (float)0;
    float n2079 = (float)0;
    float n2080 = (float)0;
    float n2081 = (float)0;
    float n2082 = (float)0;
    float n2083 = (float)0;
    float n2084 = (float)0;
    float n2085 = (float)0;
    float n2086 = (float)0;
    float n2088 = (float)0;
    float n2089 = (float)0;
    float n2090 = (float)0;
    float n2091 = (float)0;
    float n2092 = (float)0;
    float n2093 = (float)0;
    float n2094 = (float)0;
    float n2095 = (float)0;
    float n2096 = (float)0;
    float n2097 = (float)0;
    float n2098 = (float)0;
    float n2099 = (float)0;
    float n2100 = (float)0;
    float n2101 = (float)0;
    float n2102 = (float)0;
    float n2103 = (float)0;
    float n2104 = (float)0;
    float n2105 = (float)0;
    float n2106 = (float)0;
    float n2107 = (float)0;
    float n2108 = (float)0;
    float n2109 = (float)0;
    float n2110 = (float)0;
    float n2111 = (float)0;
    float n2112 = (float)0;
    float n2113 = (float)0;
    float n2114 = (float)0;
    float n2115 = (float)0;
    float n2116 = (float)0;
    float n2117 = (float)0;
    // Native block 429; source line 755.
    n464 = uint4(i.raw.words[0u][1u], 0u, 0u, 0u);
    n465 = n464[0u];
    n466 = (n465 & 0x00002000u);
    n467 = (n466 == 0x00000000u);
    n468 = (n460 == 0x00000000u);
    n471 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
    n472 = n471[0u];
    n473 = (n472 >> (0x00000004u & 31u));
    n474 = (n473 & 0x00000007u);
    n475 = (n474 == 0x00000004u);
    n476 = select(n475, n460, n474);
    n477 = (n476 == 0x00000000u);
    if (n477) {
        precise float phi_429_486 = i.color.x;
        n486 = phi_429_486;
    } else {
        // Native block 478; source line 806.
        n479 = (n476 == 0x00000001u);
        if (n479) {
            precise float phi_478_486 = i.color.y;
            n486 = phi_478_486;
        } else {
            // Native block 480; source line 810.
            n481 = (n476 == 0x00000002u);
            if (n481) {
                precise float phi_480_486 = i.color.z;
                n486 = phi_480_486;
            } else {
                // Native block 482; source line 814.
                n483 = (n476 == 0x00000003u);
                n484 = select(n483, i.color.w, asfloat(0x3f800000u));
                precise float phi_482_486 = n484;
                n486 = phi_482_486;
            }
        }
    }
    // Native block 485; source line 819.
    // Native block 508; source line 854.
    n512 = i.t81;
    n513 = n512[0u];
    n514 = (n513 * n486);
    if (n467) {
        precise float phi_508_2088 = n430;
        precise float phi_508_2089 = n431;
        precise float phi_508_2090 = n432;
        precise float phi_508_2091 = n433;
        precise float phi_508_2092 = n434;
        precise float phi_508_2093 = n435;
        precise float phi_508_2094 = n436;
        precise float phi_508_2095 = n437;
        precise float phi_508_2096 = n438;
        precise float phi_508_2097 = n439;
        precise float phi_508_2098 = n440;
        precise float phi_508_2099 = n441;
        precise float phi_508_2100 = n442;
        precise float phi_508_2101 = n443;
        precise float phi_508_2102 = n444;
        precise float phi_508_2103 = n445;
        precise float phi_508_2104 = n446;
        precise float phi_508_2105 = n447;
        precise float phi_508_2106 = n448;
        precise float phi_508_2107 = n449;
        precise float phi_508_2108 = n450;
        precise float phi_508_2109 = n451;
        precise float phi_508_2110 = n452;
        precise float phi_508_2111 = n453;
        precise float phi_508_2112 = n454;
        precise float phi_508_2113 = n455;
        precise float phi_508_2114 = n456;
        precise float phi_508_2115 = n457;
        precise float phi_508_2116 = n458;
        precise float phi_508_2117 = n459;
        n2088 = phi_508_2088;
        n2089 = phi_508_2089;
        n2090 = phi_508_2090;
        n2091 = phi_508_2091;
        n2092 = phi_508_2092;
        n2093 = phi_508_2093;
        n2094 = phi_508_2094;
        n2095 = phi_508_2095;
        n2096 = phi_508_2096;
        n2097 = phi_508_2097;
        n2098 = phi_508_2098;
        n2099 = phi_508_2099;
        n2100 = phi_508_2100;
        n2101 = phi_508_2101;
        n2102 = phi_508_2102;
        n2103 = phi_508_2103;
        n2104 = phi_508_2104;
        n2105 = phi_508_2105;
        n2106 = phi_508_2106;
        n2107 = phi_508_2107;
        n2108 = phi_508_2108;
        n2109 = phi_508_2109;
        n2110 = phi_508_2110;
        n2111 = phi_508_2111;
        n2112 = phi_508_2112;
        n2113 = phi_508_2113;
        n2114 = phi_508_2114;
        n2115 = phi_508_2115;
        n2116 = phi_508_2116;
        n2117 = phi_508_2117;
    } else {
        // Native block 515; source line 863.
        n516 = uint4(i.raw.words[0u][1u], 0u, 0u, 0u);
        n517 = n516[0u];
        n518 = (n517 & 0x00000200u);
        n519 = (n518 == 0x00000000u);
        if (n519) {
            precise float phi_515_543 = n514;
            n543 = phi_515_543;
        } else {
            // Native block 520; source line 870.
            n521 = (n517 & 0x00000400u);
            n522 = (n521 != 0x00000000u);
            n524 = uint4(i.raw.words[6u][0u], 0u, 0u, 0u);
            n525 = n524[0u];
            n526 = (n525 >> (0x00000010u & 31u));
            n527 = float2(f16tof32((n526 & 65535u) & 65535u), f16tof32((n526 & 65535u) >> 16u)).x;
            n529 = uint4(i.raw.words[6u][1u], 0u, 0u, 0u);
            n530 = n529[0u];
            n531 = (n530 & 0x0000ffffu);
            n532 = float2(f16tof32((n531 & 65535u) & 65535u), f16tof32((n531 & 65535u) >> 16u)).x;
            n533 = (asfloat(0x3f800000u) - i.view_dot_normal);
            n534 = select(n522, n533, i.view_dot_normal);
            n535 = clamp(n534, 0.0, 1.0);
            n536 = log2(n535);
            n537 = (n536 * n527);
            n538 = exp2(n537);
            n539 = (n532 * n514);
            n540 = (n539 * n538);
            n541 = clamp(n540, 0.0, 1.0);
            precise float phi_520_543 = n541;
            n543 = phi_520_543;
        }
        // Native block 542; source line 894.
        n545 = uint4(i.raw.words[2u][1u], 0u, 0u, 0u);
        n546 = n545[0u];
        n547 = (n546 << (0x00000004u & 31u));
        n548 = (n547 & 0x00007ff0u);
        n549 = float2(f16tof32((n548 & 65535u) & 65535u), f16tof32((n548 & 65535u) >> 16u)).x;
        n550 = (n546 >> (0x00000007u & 31u));
        n551 = (n550 & 0x00007ff0u);
        n552 = float2(f16tof32((n551 & 65535u) & 65535u), f16tof32((n551 & 65535u) >> 16u)).x;
        n553 = (n546 >> (0x00000016u & 31u));
        n554 = (n553 << (0x00000005u & 31u));
        n555 = float2(f16tof32((n554 & 65535u) & 65535u), f16tof32((n554 & 65535u) >> 16u)).x;
        n556 = i.scene30;
        n557 = n556[0u];
        n558 = (n557 * n549);
        n559 = (n557 * n552);
        n560 = (n557 * n555);
        n562 = uint4(i.raw.words[3u][0u], 0u, 0u, 0u);
        n563 = n562[0u];
        n564 = (n563 & 0x000000ffu);
        n565 = float(n564);
        n566 = (n565 * asfloat(0x3b808081u));
        n567 = (n563 >> (0x00000008u & 31u));
        n568 = (n567 & 0x000000ffu);
        n569 = float(n568);
        n570 = (n569 * asfloat(0x3b808081u));
        n571 = (n563 >> (0x00000010u & 31u));
        n572 = (n571 & 0x000000ffu);
        n573 = float(n572);
        n574 = (n573 * asfloat(0x3b808081u));
        n582 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
        n583 = n582[0u];
        n584 = (n583 | n517);
        n585 = (n584 == 0x00000000u);
        if (n585) {
            precise float phi_542_2088 = n430;
            precise float phi_542_2089 = n431;
            precise float phi_542_2090 = n432;
            precise float phi_542_2091 = n433;
            precise float phi_542_2092 = n434;
            precise float phi_542_2093 = n435;
            precise float phi_542_2094 = n436;
            precise float phi_542_2095 = n437;
            precise float phi_542_2096 = n438;
            precise float phi_542_2097 = n439;
            precise float phi_542_2098 = n440;
            precise float phi_542_2099 = n441;
            precise float phi_542_2100 = n442;
            precise float phi_542_2101 = n443;
            precise float phi_542_2102 = n444;
            precise float phi_542_2103 = n445;
            precise float phi_542_2104 = n446;
            precise float phi_542_2105 = n447;
            precise float phi_542_2106 = n448;
            precise float phi_542_2107 = n449;
            precise float phi_542_2108 = n450;
            precise float phi_542_2109 = n451;
            precise float phi_542_2110 = n452;
            precise float phi_542_2111 = n453;
            precise float phi_542_2112 = n454;
            precise float phi_542_2113 = n455;
            precise float phi_542_2114 = n456;
            precise float phi_542_2115 = n457;
            precise float phi_542_2116 = n458;
            precise float phi_542_2117 = n459;
            n2088 = phi_542_2088;
            n2089 = phi_542_2089;
            n2090 = phi_542_2090;
            n2091 = phi_542_2091;
            n2092 = phi_542_2092;
            n2093 = phi_542_2093;
            n2094 = phi_542_2094;
            n2095 = phi_542_2095;
            n2096 = phi_542_2096;
            n2097 = phi_542_2097;
            n2098 = phi_542_2098;
            n2099 = phi_542_2099;
            n2100 = phi_542_2100;
            n2101 = phi_542_2101;
            n2102 = phi_542_2102;
            n2103 = phi_542_2103;
            n2104 = phi_542_2104;
            n2105 = phi_542_2105;
            n2106 = phi_542_2106;
            n2107 = phi_542_2107;
            n2108 = phi_542_2108;
            n2109 = phi_542_2109;
            n2110 = phi_542_2110;
            n2111 = phi_542_2111;
            n2112 = phi_542_2112;
            n2113 = phi_542_2113;
            n2114 = phi_542_2114;
            n2115 = phi_542_2115;
            n2116 = phi_542_2116;
            n2117 = phi_542_2117;
        } else {
            // Native block 586; source line 940.
            n587 = (n583 & 0x00200000u);
            n588 = (n587 != 0x00000000u);
            n589 = select(n588, i.frame.x, asfloat(0x3f800000u));
            n590 = select(n588, i.frame.y, asfloat(0x00000000u));
            n591 = select(n588, i.frame.z, asfloat(0x00000000u));
            n592 = select(n588, i.frame.w, asfloat(0x3f800000u));
            n595 = (n517 & 0x00000040u);
            n596 = (n595 == 0x00000000u);
            if (n596) {
            } else {
                // Native block 597; source line 953.
            }
            // Native block 628; source line 986.
            n631 = (n517 & 0x00400000u);
            n632 = (n631 == 0x00000000u);
            if (n632) {
                // Native block 634; source line 994.
            } else {
            }
            // Native block 643; source line 1005.
            n659 = uint4(i.raw.words[1u][0u], 0u, 0u, 0u);
            n660 = n659[0u];
            n661 = (n660 >> (0x00000010u & 31u));
            n662 = (n661 & 0x000000ffu);
            n663 = (n660 >> (0x00000018u & 31u));
            n664 = float(n662);
            n665 = float(n663);
            n693 = (n517 & 0x40000000u);
            n694 = (n693 == 0x00000000u);
            n695 = (n517 & 0x00000100u);
            n696 = (n695 == 0x00000000u);
            if (n696) {
            } else {
                // Native block 712; source line 1076.
                n713 = (i.view_dot_normal > asfloat(0x00000000u));
                if (n713) {
                    // Native block 714; source line 1080.
                } else {
                }
                // Native block 721; source line 1089.
            }
            // Native block 750; source line 1120.
            n767 = (n664 > asfloat(0x3f800000u));
            n768 = (n665 > asfloat(0x3f800000u));
            n769 = (n768 || n767);
            if (n769) {
                // Native block 770; source line 1142.
            } else {
            }
            // Native block 792; source line 1166.
            if (n694) {
            } else {
                // Native block 795; source line 1171.
            }
            // Native block 798; source line 1176.
            if (n468) {
                // Native block 976; source line 1402.
                n977 = uint4(i.base.words[0u][0u], 0u, 0u, 0u);
                n978 = n977[0u];
                n979 = (n978 & 0x00000800u);
                n980 = (n979 == 0x00000000u);
                if (n980) {
                    precise float phi_976_1085 = n543;
                    precise float phi_976_1086 = asfloat(0xbf800000u);
                    n1085 = phi_976_1085;
                    n1086 = phi_976_1086;
                } else {
                    // Native block 981; source line 1409.
                    // Native block 1002; source line 1442.
                    n1012 = i.base_height;
                    n1013 = n1012[0u];
                    n1015 = uint4(i.base.words[6u][3u], 0u, 0u, 0u);
                    n1016 = n1015[0u];
                    n1017 = (n1016 & 0x0000ffffu);
                    n1018 = float2(f16tof32((n1017 & 65535u) & 65535u), f16tof32((n1017 & 65535u) >> 16u)).x;
                    n1019 = (n1018 != asfloat(0x00000000u));
                    if (n1019) {
                        // Native block 1020; source line 1462.
                        n1021 = (n1016 >> (0x00000010u & 31u));
                        n1022 = float2(f16tof32((n1021 & 65535u) & 65535u), f16tof32((n1021 & 65535u) >> 16u)).x;
                        n1023 = (n1018 < asfloat(0x00000000u));
                        n1024 = (asfloat(0x3f800000u) - n1013);
                        n1025 = select(n1023, n1024, n1013);
                        n1026 = abs(n1018);
                        n1027 = (n1022 * asfloat(0x4afe2500u));
                        n1028 = (asfloat(0x4e7dfc4au) - n1027);
                        if (!qcm_5f32_layer_finite(n1028) || n1028 < -2147483648.0 || n1028 >= 2147483648.0) { return qcm_5f32_layer_empty(false); }
                        n1029 = asuint(int(n1028));
                        n1030 = asfloat(n1029);
                        n1031 = (n1026 * n1030);
                        n1032 = (asfloat(0x3f000000u) - n1031);
                        n1033 = (n1031 + asfloat(0x3f000000u));
                        n1034 = clamp(n1032, 0.0, 1.0);
                        n1035 = clamp(n1033, 0.0, 1.0);
                        n1036 = (n1025 - n1034);
                        n1037 = (n1035 - n1034);
                        n1038 = asuint(n1037);
                        n1039 = (0x7ef311c2u - n1038);
                        n1040 = asfloat(n1039);
                        n1041 = (n1040 * n1036);
                        n1042 = clamp(n1041, 0.0, 1.0);
                        precise float phi_1020_1044 = n1042;
                        n1044 = phi_1020_1044;
                    } else {
                        precise float phi_1002_1044 = asfloat(0xbf800000u);
                        n1044 = phi_1002_1044;
                    }
                    // Native block 1043; source line 1487.
                    n1045 = uint4(i.base.words[0u][0u], 0u, 0u, 0u);
                    n1046 = n1045[0u];
                    n1047 = (n1046 & 0x00000400u);
                    n1048 = (n1047 == 0x00000000u);
                    if (n1048) {
                        precise float phi_1043_1085 = n543;
                        precise float phi_1043_1086 = n1044;
                        n1085 = phi_1043_1085;
                        n1086 = phi_1043_1086;
                    } else {
                        // Native block 1049; source line 1495.
                        // Native block 1070; source line 1528.
                        n1074 = i.base_mask;
                        n1075 = n1074[0u];
                        n1076 = uint4(i.base.words[0u][0u], 0u, 0u, 0u);
                        n1077 = n1076[0u];
                        n1078 = (n1077 & 0x00800000u);
                        n1079 = (n1078 != 0x00000000u);
                        n1080 = (n1075 > asfloat(0x3f008081u));
                        n1081 = select(n1080, asfloat(0x3f800000u), asfloat(0x00000000u));
                        n1082 = select(n1079, n1081, n1075);
                        n1083 = (n1082 * n1044);
                        precise float phi_1070_1085 = n543;
                        precise float phi_1070_1086 = n1083;
                        n1085 = phi_1070_1085;
                        n1086 = phi_1070_1086;
                    }
                }
            } else {
                // Native block 801; source line 1181.
                n802 = (n583 & 0x10000000u);
                n803 = (n802 != 0x00000000u);
                n804 = (n543 * i.dynamic_fade);
                n805 = select(n803, n804, n543);
                n806 = (n583 & 0x00000800u);
                n807 = (n806 == 0x00000000u);
                if (n807) {
                    precise float phi_801_926 = n805;
                    precise float phi_801_927 = asfloat(0x3f000000u);
                    n926 = phi_801_926;
                    n927 = phi_801_927;
                } else {
                    // Native block 808; source line 1190.
                    // Native block 829; source line 1223.
                    n833 = uint4(i.raw.words[0u][1u], 0u, 0u, 0u);
                    n834 = n833[0u];
                    n835 = (n834 & 0x00000040u);
                    n839 = i.t75;
                    n840 = n839[0u];
                    n841 = (n834 & 0x00010000u);
                    n842 = (n841 == 0x00000000u);
                    if (n842) {
                        // Native block 845; source line 1243.
                        n846 = (n835 == 0x00000000u);
                        if (n846) {
                            precise float phi_845_855 = n840;
                            n855 = phi_845_855;
                        } else {
                            // Native block 847; source line 1247.
                            n849 = uint4(i.raw.words[5u][2u], 0u, 0u, 0u);
                            n850 = n849[0u];
                            n851 = (n850 != 0x00000000u);
                            n852 = (asfloat(0x3f800000u) - n840);
                            n853 = select(n851, n852, n840);
                            precise float phi_847_855 = n853;
                            n855 = phi_847_855;
                        }
                        // Native block 854; source line 1256.
                        n857 = uint4(i.raw.words[1u][3u], 0u, 0u, 0u);
                        n858 = n857[0u];
                        n859 = (n858 << (0x00000004u & 31u));
                        n860 = (n859 & 0x00007ff0u);
                        n861 = float2(f16tof32((n860 & 65535u) & 65535u), f16tof32((n860 & 65535u) >> 16u)).x;
                        n862 = (n858 >> (0x00000007u & 31u));
                        n863 = (n862 & 0x00007ff0u);
                        n864 = float2(f16tof32((n863 & 65535u) & 65535u), f16tof32((n863 & 65535u) >> 16u)).x;
                        n865 = (asfloat(0x3f800000u) - n805);
                        n866 = max(n865, asfloat(0x33ff8cf1u));
                        n867 = asuint(n805);
                        n868 = float(asint(n867));
                        n869 = (n868 + asfloat(0xce7dfc4au));
                        n870 = (n864 * n869);
                        n871 = (n870 + asfloat(0x4e7dfc4au));
                        if (!qcm_5f32_layer_finite(n871) || n871 < -2147483648.0 || n871 >= 2147483648.0) { return qcm_5f32_layer_empty(false); }
                        n872 = asuint(int(n871));
                        n873 = asfloat(n872);
                        n874 = asuint(n866);
                        n875 = float(asint(n874));
                        n876 = (n875 + asfloat(0xce7dfc4au));
                        n877 = (n876 * n864);
                        n878 = (n877 + asfloat(0x4e7dfc4au));
                        if (!qcm_5f32_layer_finite(n878) || n878 < -2147483648.0 || n878 >= 2147483648.0) { return qcm_5f32_layer_empty(false); }
                        n879 = asuint(int(n878));
                        n880 = asfloat(n879);
                        n881 = (n873 * n861);
                        n882 = (n880 * n861);
                        n883 = (n866 - n881);
                        n884 = (n882 + n866);
                        n885 = clamp(n883, 0.0, 1.0);
                        n886 = clamp(n884, 0.0, 1.0);
                        n887 = (n855 - n885);
                        n888 = (n886 - n885);
                        n889 = asuint(n888);
                        n890 = (0x7ef311c2u - n889);
                        n891 = asfloat(n890);
                        n892 = (n891 * n887);
                        n893 = clamp(n892, 0.0, 1.0);
                        precise float phi_854_895 = n893;
                        n895 = phi_854_895;
                    } else {
                        // Native block 843; source line 1239.
                        n844 = (n840 * n805);
                        precise float phi_843_895 = n844;
                        n895 = phi_843_895;
                    }
                    // Native block 894; source line 1298.
                    n897 = uint4(i.raw.words[6u][3u], 0u, 0u, 0u);
                    n898 = n897[0u];
                    n899 = (n898 & 0x0000ffffu);
                    n900 = float2(f16tof32((n899 & 65535u) & 65535u), f16tof32((n899 & 65535u) >> 16u)).x;
                    n901 = (n900 != asfloat(0x00000000u));
                    if (n901) {
                        // Native block 902; source line 1308.
                        n903 = (n898 >> (0x00000010u & 31u));
                        n904 = float2(f16tof32((n903 & 65535u) & 65535u), f16tof32((n903 & 65535u) >> 16u)).x;
                        n905 = (n900 < asfloat(0x00000000u));
                        n906 = (asfloat(0x3f800000u) - n840);
                        n907 = select(n905, n906, n840);
                        n908 = abs(n900);
                        n909 = (n904 * asfloat(0x4afe2500u));
                        n910 = (asfloat(0x4e7dfc4au) - n909);
                        if (!qcm_5f32_layer_finite(n910) || n910 < -2147483648.0 || n910 >= 2147483648.0) { return qcm_5f32_layer_empty(false); }
                        n911 = asuint(int(n910));
                        n912 = asfloat(n911);
                        n913 = (n908 * n912);
                        n914 = (asfloat(0x3f000000u) - n913);
                        n915 = (n913 + asfloat(0x3f000000u));
                        n916 = clamp(n914, 0.0, 1.0);
                        n917 = clamp(n915, 0.0, 1.0);
                        n918 = (n907 - n916);
                        n919 = (n917 - n916);
                        n920 = asuint(n919);
                        n921 = (0x7ef311c2u - n920);
                        n922 = asfloat(n921);
                        n923 = (n922 * n918);
                        n924 = clamp(n923, 0.0, 1.0);
                        precise float phi_902_926 = n895;
                        precise float phi_902_927 = n924;
                        n926 = phi_902_926;
                        n927 = phi_902_927;
                    } else {
                        precise float phi_894_926 = n895;
                        precise float phi_894_927 = asfloat(0xbf800000u);
                        n926 = phi_894_926;
                        n927 = phi_894_927;
                    }
                }
                // Native block 925; source line 1333.
                n928 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
                n929 = n928[0u];
                n930 = (n929 & 0x00000400u);
                n931 = (n930 == 0x00000000u);
                if (n931) {
                    precise float phi_925_969 = n926;
                    precise float phi_925_970 = n927;
                    n969 = phi_925_969;
                    n970 = phi_925_970;
                } else {
                    // Native block 932; source line 1342.
                    // Native block 953; source line 1375.
                    n957 = i.t74;
                    n958 = n957[0u];
                    n959 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
                    n960 = n959[0u];
                    n961 = (n960 & 0x00800000u);
                    n962 = (n961 != 0x00000000u);
                    n963 = (n958 > asfloat(0x3f008081u));
                    n964 = select(n963, asfloat(0x3f800000u), asfloat(0x00000000u));
                    n965 = select(n962, n964, n958);
                    n966 = (n965 * n926);
                    n967 = (n965 * n927);
                    precise float phi_953_969 = n966;
                    precise float phi_953_970 = n967;
                    n969 = phi_953_969;
                    n970 = phi_953_970;
                }
                // Native block 968; source line 1392.
                n971 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
                n972 = n971[0u];
                n973 = (n972 & 0x00000800u);
                n974 = (n973 != 0x00000000u);
                n975 = select(n974, n970, asfloat(0xbf800000u));
                precise float phi_968_1085 = n969;
                precise float phi_968_1086 = n975;
                n1085 = phi_968_1085;
                n1086 = phi_968_1086;
            }
            // Native block 1084; source line 1544.
            n1087 = (n1085 >= asfloat(0x3b808081u));
            n1088 = (n468 || n1087);
            if (n1088) {
                // Native block 1089; source line 1551.
                n1090 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
                n1091 = n1090[0u];
                n1092 = (n1091 & 0x00000080u);
                n1093 = (n1092 != 0x00000000u);
                n1094 = uint4(i.raw.words[1u][0u], 0u, 0u, 0u);
                n1095 = n1094[0u];
                n1096 = (n1091 & 0x00001000u);
                n1097 = (n1096 == 0x00000000u);
                n1098 = (n1091 & 0x20000000u);
                n1099 = (n1098 == 0x00000000u);
                n1100 = (asint(n1091) < asint(0x00000000u));
                n1102 = uint4(i.raw.words[3u][1u], 0u, 0u, 0u);
                n1103 = n1102[0u];
                n1104 = (n1103 & 0x000000ffu);
                n1105 = float(n1104);
                n1106 = (n1105 * asfloat(0x3b808081u));
                n1107 = (n1103 >> (0x00000008u & 31u));
                n1108 = (n1107 & 0x000000ffu);
                n1109 = float(n1108);
                n1110 = (n1109 * asfloat(0x3b808081u));
                n1111 = (n1103 >> (0x00000010u & 31u));
                n1112 = (n1111 & 0x000000ffu);
                n1113 = float(n1112);
                n1114 = (n1113 * asfloat(0x3b808081u));
                n1115 = (n1103 >> (0x00000018u & 31u));
                n1116 = float(n1115);
                n1117 = uint4(i.raw.words[3u][0u], 0u, 0u, 0u);
                n1118 = n1117[0u];
                n1119 = (n1118 & 0x000000ffu);
                n1120 = float(n1119);
                n1121 = (n1120 * asfloat(0x3b808081u));
                n1122 = (n1118 >> (0x00000008u & 31u));
                n1123 = (n1122 & 0x000000ffu);
                n1124 = float(n1123);
                n1125 = (n1124 * asfloat(0x3b808081u));
                n1126 = (n1118 >> (0x00000010u & 31u));
                n1127 = (n1126 & 0x000000ffu);
                n1128 = float(n1127);
                n1129 = (n1128 * asfloat(0x3b808081u));
                n1130 = (n1118 >> (0x00000018u & 31u));
                n1131 = float(n1130);
                n1133 = uint4(i.raw.words[3u][2u], 0u, 0u, 0u);
                n1134 = n1133[0u];
                n1135 = (n1134 & 0x0000ffffu);
                n1136 = float2(f16tof32((n1135 & 65535u) & 65535u), f16tof32((n1135 & 65535u) >> 16u)).x;
                n1137 = (n1134 >> (0x00000010u & 31u));
                n1138 = float2(f16tof32((n1137 & 65535u) & 65535u), f16tof32((n1137 & 65535u) >> 16u)).x;
                n1139 = uint4(i.raw.words[3u][3u], 0u, 0u, 0u);
                n1140 = n1139[0u];
                n1141 = (n1140 & 0x0000ffffu);
                n1142 = float2(f16tof32((n1141 & 65535u) & 65535u), f16tof32((n1141 & 65535u) >> 16u)).x;
                n1144 = uint4(i.raw.words[1u][2u], 0u, 0u, 0u);
                n1145 = n1144[0u];
                n1146 = (n1145 & 0x000000ffu);
                n1147 = float(n1146);
                n1148 = (n1145 >> (0x00000008u & 31u));
                n1149 = (n1148 & 0x000000ffu);
                n1150 = float(n1149);
                n1151 = (n1091 & 0x00000200u);
                n1152 = (n1151 == 0x00000000u);
                n1153 = (n1091 & 0x00100000u);
                n1154 = (n1153 == 0x00000000u);
                n1156 = uint4(i.raw.words[2u][2u], 0u, 0u, 0u);
                n1157 = n1156[0u];
                n1158 = (n1157 >> (0x00000016u & 31u));
                n1159 = (n1158 << (0x00000005u & 31u));
                n1160 = float2(f16tof32((n1159 & 65535u) & 65535u), f16tof32((n1159 & 65535u) >> 16u)).x;
                n1161 = (n1091 & 0x00000100u);
                n1162 = (n1161 == 0x00000000u);
                n1164 = uint4(i.raw.words[1u][1u], 0u, 0u, 0u);
                n1165 = n1164[0u];
                n1166 = (n1091 & 0x40000000u);
                n1167 = (n1166 == 0x00000000u);
                n1169 = uint4(i.raw.words[4u][0u], 0u, 0u, 0u);
                n1170 = n1169[0u];
                n1171 = (n1170 >> (0x00000010u & 31u));
                n1172 = float2(f16tof32((n1171 & 65535u) & 65535u), f16tof32((n1171 & 65535u) >> 16u)).x;
                n1173 = uint4(i.raw.words[4u][1u], 0u, 0u, 0u);
                n1174 = n1173[0u];
                n1175 = (n1174 & 0x0000ffffu);
                n1176 = float2(f16tof32((n1175 & 65535u) & 65535u), f16tof32((n1175 & 65535u) >> 16u)).x;
                n1177 = (n1170 & 0x0000ffffu);
                n1178 = float2(f16tof32((n1177 & 65535u) & 65535u), f16tof32((n1177 & 65535u) >> 16u)).x;
                n1179 = (n1091 & 0x00010000u);
                n1180 = (n1179 == 0x00000000u);
                n1181 = (n1091 & 0x00004000u);
                n1182 = (n1181 == 0x00000000u);
                n1183 = (n1091 & 0x00020000u);
                n1184 = (n1183 == 0x00000000u);
                n1185 = (n1091 & 0x00040000u);
                n1186 = (n1185 != 0x00000000u);
                n1187 = (n1091 & 0x01000000u);
                n1188 = (n1187 != 0x00000000u);
                n1189 = uint4(i.raw.words[0u][1u], 0u, 0u, 0u);
                n1190 = n1189[0u];
                n1191 = (n1190 & 0x00200000u);
                n1192 = (n1191 != 0x00000000u);
                n1193 = (n1145 >> (0x00000010u & 31u));
                n1194 = (n1193 & 0x000000ffu);
                n1195 = float(n1194);
                n1196 = (n1157 << (0x00000004u & 31u));
                n1197 = (n1196 & 0x00007ff0u);
                n1198 = float2(f16tof32((n1197 & 65535u) & 65535u), f16tof32((n1197 & 65535u) >> 16u)).x;
                n1199 = (n1145 >> (0x00000018u & 31u));
                n1200 = float(n1199);
                n1201 = (n1200 * asfloat(0x3b808081u));
                n1203 = uint4(i.raw.words[1u][3u], 0u, 0u, 0u);
                n1204 = n1203[0u];
                n1205 = (n1204 >> (0x00000016u & 31u));
                n1206 = (n1205 << (0x00000005u & 31u));
                n1207 = float2(f16tof32((n1206 & 65535u) & 65535u), f16tof32((n1206 & 65535u) >> 16u)).x;
                n1209 = uint4(i.raw.words[5u][3u], 0u, 0u, 0u);
                n1210 = n1209[0u];
                n1211 = (n1210 & 0x0000ffffu);
                n1212 = float2(f16tof32((n1211 & 65535u) & 65535u), f16tof32((n1211 & 65535u) >> 16u)).x;
                n1214 = uint4(i.raw.words[2u][0u], 0u, 0u, 0u);
                n1215 = n1214[0u];
                n1216 = (n1215 >> (0x00000018u & 31u));
                n1217 = float(n1216);
                n1218 = (n1217 * asfloat(0x3b808081u));
                n1220 = uint4(i.raw.words[8u][1u], 0u, 0u, 0u);
                n1221 = n1220[0u];
                n1222 = (n1221 << (0x00000004u & 31u));
                n1223 = (n1222 & 0x00007ff0u);
                n1224 = float2(f16tof32((n1223 & 65535u) & 65535u), f16tof32((n1223 & 65535u) >> 16u)).x;
                n1225 = (n1221 >> (0x00000007u & 31u));
                n1226 = (n1225 & 0x00007ff0u);
                n1227 = float2(f16tof32((n1226 & 65535u) & 65535u), f16tof32((n1226 & 65535u) >> 16u)).x;
                n1228 = (n1221 >> (0x00000016u & 31u));
                n1229 = (n1228 << (0x00000005u & 31u));
                n1230 = float2(f16tof32((n1229 & 65535u) & 65535u), f16tof32((n1229 & 65535u) >> 16u)).x;
                // Native block 1251; source line 1725.
                // Native block 1275; source line 1761.
                // Native block 1299; source line 1797.
                // Native block 1323; source line 1833.
                // Native block 1347; source line 1869.
                if (n1093) {
                    // Native block 1351; source line 1875.
                    n1352 = i.t71;
                    n1353 = n1352[0u];
                    n1354 = n1352[1u];
                    n1355 = n1352[2u];
                    n1356 = n1352[3u];
                    precise float phi_1351_1358 = n1353;
                    precise float phi_1351_1359 = n1354;
                    precise float phi_1351_1360 = n1355;
                    precise float phi_1351_1361 = n1356;
                    n1358 = phi_1351_1358;
                    n1359 = phi_1351_1359;
                    n1360 = phi_1351_1360;
                    n1361 = phi_1351_1361;
                } else {
                    precise float phi_1347_1358 = asfloat(0x00000000u);
                    precise float phi_1347_1359 = asfloat(0x00000000u);
                    precise float phi_1347_1360 = asfloat(0x00000000u);
                    precise float phi_1347_1361 = asfloat(0x00000000u);
                    n1358 = phi_1347_1358;
                    n1359 = phi_1347_1359;
                    n1360 = phi_1347_1360;
                    n1361 = phi_1347_1361;
                }
                // Native block 1357; source line 1883.
                if (n1097) {
                    precise float phi_1357_1366 = asfloat(0x3f800000u);
                    n1366 = phi_1357_1366;
                } else {
                    // Native block 1362; source line 1890.
                    n1363 = i.t76;
                    n1364 = n1363[0u];
                    precise float phi_1362_1366 = n1364;
                    n1366 = phi_1362_1366;
                }
                // Native block 1365; source line 1895.
                if (n1093) {
                    // Native block 1367; source line 1899.
                    n1368 = (n1095 & 0x000000ffu);
                    n1369 = float(n1368);
                    n1370 = (n1095 >> (0x00000008u & 31u));
                    n1371 = (n1370 & 0x000000ffu);
                    n1372 = float(n1371);
                    n1373 = (n1361 * n1369);
                    n1374 = (n1373 + n1372);
                    n1375 = (n1374 * asfloat(0x3b808080u));
                    if (n1099) {
                        // Native block 1435; source line 0.
                        if (n1100) {
                            // Native block 1436; source line 1974.
                            n1437 = sqrt(n566);
                            n1438 = sqrt(n570);
                            n1439 = sqrt(n574);
                            n1440 = (n1437 + asfloat(0xbf000000u));
                            n1441 = (n1438 + asfloat(0xbf000000u));
                            n1442 = (n1439 + asfloat(0xbf000000u));
                            n1443 = (n1440 * n1366);
                            n1444 = (n1441 * n1366);
                            n1445 = (n1442 * n1366);
                            n1446 = (n1443 + asfloat(0x3f000000u));
                            n1447 = (n1444 + asfloat(0x3f000000u));
                            n1448 = (n1445 + asfloat(0x3f000000u));
                            n1449 = sqrt(n1358);
                            n1450 = sqrt(n1359);
                            n1451 = sqrt(n1360);
                            n1452 = (n1446 * asfloat(0x40000000u));
                            n1453 = (asfloat(0x3f800000u) - n1452);
                            n1454 = (n1453 * n1449);
                            n1455 = (n1454 + n1452);
                            n1456 = (n1455 * n1449);
                            n1457 = (n1447 * asfloat(0x40000000u));
                            n1458 = (asfloat(0x3f800000u) - n1457);
                            n1459 = (n1458 * n1450);
                            n1460 = (n1459 + n1457);
                            n1461 = (n1460 * n1450);
                            n1462 = (n1448 * asfloat(0x40000000u));
                            n1463 = (asfloat(0x3f800000u) - n1462);
                            n1464 = (n1463 * n1451);
                            n1465 = (n1464 + n1462);
                            n1466 = (n1465 * n1451);
                            n1467 = (n1456 * n1456);
                            n1468 = (n1461 * n1461);
                            n1469 = (n1466 * n1466);
                            precise float phi_1436_1487 = n1467;
                            precise float phi_1436_1488 = n1468;
                            precise float phi_1436_1489 = n1469;
                            precise float phi_1436_1490 = n1375;
                            n1487 = phi_1436_1487;
                            n1488 = phi_1436_1488;
                            n1489 = phi_1436_1489;
                            n1490 = phi_1436_1490;
                        } else {
                            // Native block 1470; source line 2010.
                            n1471 = (n566 * n566);
                            n1472 = (n570 * n570);
                            n1473 = (n574 * n574);
                            n1474 = (n1471 + asfloat(0xbf800000u));
                            n1475 = (n1472 + asfloat(0xbf800000u));
                            n1476 = (n1473 + asfloat(0xbf800000u));
                            n1477 = (n1366 * n1474);
                            n1478 = (n1366 * n1475);
                            n1479 = (n1366 * n1476);
                            n1480 = (n1477 + asfloat(0x3f800000u));
                            n1481 = (n1478 + asfloat(0x3f800000u));
                            n1482 = (n1479 + asfloat(0x3f800000u));
                            n1483 = (n1480 * n1358);
                            n1484 = (n1481 * n1359);
                            n1485 = (n1482 * n1360);
                            precise float phi_1470_1487 = n1483;
                            precise float phi_1470_1488 = n1484;
                            precise float phi_1470_1489 = n1485;
                            precise float phi_1470_1490 = n1375;
                            n1487 = phi_1470_1487;
                            n1488 = phi_1470_1488;
                            n1489 = phi_1470_1489;
                            n1490 = phi_1470_1490;
                        }
                    } else {
                        // Native block 1376; source line 1910.
                        n1377 = asuint(n1358);
                        n1378 = asuint(asint(n1377) >> (0x00000001u & 31u));
                        n1379 = (0x5f375a86u - n1378);
                        n1380 = asfloat(n1379);
                        n1381 = (n1380 * n1358);
                        n1382 = (n1380 * asfloat(0x3f000000u));
                        n1383 = (n1382 * n1381);
                        n1384 = (asfloat(0x3fc00000u) - n1383);
                        n1385 = (n1384 * n1381);
                        n1386 = asuint(n1359);
                        n1387 = asuint(asint(n1386) >> (0x00000001u & 31u));
                        n1388 = (0x5f375a86u - n1387);
                        n1389 = asfloat(n1388);
                        n1390 = (n1389 * n1359);
                        n1391 = (n1389 * asfloat(0x3f000000u));
                        n1392 = (n1391 * n1390);
                        n1393 = (asfloat(0x3fc00000u) - n1392);
                        n1394 = (n1393 * n1390);
                        n1395 = asuint(n1360);
                        n1396 = asuint(asint(n1395) >> (0x00000001u & 31u));
                        n1397 = (0x5f375a86u - n1396);
                        n1398 = asfloat(n1397);
                        n1399 = (n1398 * n1360);
                        n1400 = (n1398 * asfloat(0x3f000000u));
                        n1401 = (n1400 * n1399);
                        n1402 = (asfloat(0x3fc00000u) - n1401);
                        n1403 = (n1402 * n1399);
                        n1404 = (n1385 - n1106);
                        n1405 = (n1394 - n1110);
                        n1406 = (n1403 - n1114);
                        n1407 = (n1404 * n1136);
                        n1408 = (n1405 * n1138);
                        n1409 = (n1406 * n1142);
                        n1410 = (n1407 + n1121);
                        n1411 = (n1408 + n1125);
                        n1412 = (n1409 + n1129);
                        n1413 = clamp(n1410, 0.0, 1.0);
                        n1414 = clamp(n1411, 0.0, 1.0);
                        n1415 = clamp(n1412, 0.0, 1.0);
                        n1416 = (n1413 * n1413);
                        n1417 = (n1414 * n1414);
                        n1418 = (n1415 * n1415);
                        n1419 = (n1416 - n1358);
                        n1420 = (n1417 - n1359);
                        n1421 = (n1418 - n1360);
                        n1422 = (n1419 * n1366);
                        n1423 = (n1420 * n1366);
                        n1424 = (n1421 * n1366);
                        n1425 = (n1422 + n1358);
                        n1426 = (n1423 + n1359);
                        n1427 = (n1424 + n1360);
                        n1428 = (n1131 - n1116);
                        n1429 = (n1428 * asfloat(0x3b808081u));
                        n1430 = (n1375 + n1429);
                        n1431 = clamp(n1430, 0.0, 1.0);
                        n1432 = (n1431 - n1375);
                        n1433 = (n1432 * n1366);
                        n1434 = (n1433 + n1375);
                        precise float phi_1376_1487 = n1425;
                        precise float phi_1376_1488 = n1426;
                        precise float phi_1376_1489 = n1427;
                        precise float phi_1376_1490 = n1434;
                        n1487 = phi_1376_1487;
                        n1488 = phi_1376_1488;
                        n1489 = phi_1376_1489;
                        n1490 = phi_1376_1490;
                    }
                } else {
                    precise float phi_1365_1487 = asfloat(0x3f800000u);
                    precise float phi_1365_1488 = asfloat(0x3f800000u);
                    precise float phi_1365_1489 = asfloat(0x3f800000u);
                    precise float phi_1365_1490 = asfloat(0x3d11e05fu);
                    n1487 = phi_1365_1487;
                    n1488 = phi_1365_1488;
                    n1489 = phi_1365_1489;
                    n1490 = phi_1365_1490;
                }
                // Native block 1486; source line 2028.
                n1491 = dot(float3(n1487, n1488, n1489),float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
                n1492 = (n1491 * n1150);
                n1493 = (n1492 + n1147);
                n1494 = (n1493 * asfloat(0x3b808081u));
                n1495 = clamp(n1494, 0.0, 1.0);
                if (n1152) {
                    precise float phi_1486_1521 = asfloat(0x00000000u);
                    precise float phi_1486_1522 = asfloat(0x00000000u);
                    precise float phi_1486_1523 = asfloat(0x00000000u);
                    n1521 = phi_1486_1521;
                    n1522 = phi_1486_1522;
                    n1523 = phi_1486_1523;
                } else {
                    // Native block 1496; source line 2040.
                    n1497 = i.t73;
                    n1498 = n1497[0u];
                    n1499 = n1497[1u];
                    n1500 = n1497[2u];
                    n1501 = (n558 * n1498);
                    n1502 = (n559 * n1499);
                    n1503 = (n560 * n1500);
                    if (n1154) {
                        precise float phi_1496_1511 = n1501;
                        precise float phi_1496_1512 = n1502;
                        precise float phi_1496_1513 = n1503;
                        n1511 = phi_1496_1511;
                        n1512 = phi_1496_1512;
                        n1513 = phi_1496_1513;
                    } else {
                        // Native block 1504; source line 2050.
                        n1505 = i.scene4;
                        n1506 = n1505[0u];
                        n1507 = (n1506 * n1501);
                        n1508 = (n1506 * n1502);
                        n1509 = (n1506 * n1503);
                        precise float phi_1504_1511 = n1507;
                        precise float phi_1504_1512 = n1508;
                        precise float phi_1504_1513 = n1509;
                        n1511 = phi_1504_1511;
                        n1512 = phi_1504_1512;
                        n1513 = phi_1504_1513;
                    }
                    // Native block 1510; source line 2058.
                    n1514 = (n1511 * n1160);
                    n1515 = select(i.scene_emission_select, n1514, n1511);
                    n1516 = dot(float3(n1515, n1512, n1513),float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
                    n1517 = select(i.scene_emission_select, asfloat(0x00000000u), n1511);
                    n1518 = select(i.scene_emission_select, n1516, n1512);
                    n1519 = select(i.scene_emission_select, asfloat(0x00000000u), n1513);
                    precise float phi_1510_1521 = n1517;
                    precise float phi_1510_1522 = n1518;
                    precise float phi_1510_1523 = n1519;
                    n1521 = phi_1510_1521;
                    n1522 = phi_1510_1522;
                    n1523 = phi_1510_1523;
                }
                // Native block 1520; source line 2070.
                if (n1162) {
                    precise float phi_1520_1577 = asfloat(0x3eb33333u);
                    precise float phi_1520_1578 = asfloat(0x00000000u);
                    precise float phi_1520_1579 = asfloat(0x00000000u);
                    precise float phi_1520_1580 = asfloat(0x3f800000u);
                    n1577 = phi_1520_1577;
                    n1578 = phi_1520_1578;
                    n1579 = phi_1520_1579;
                    n1580 = phi_1520_1580;
                } else {
                    // Native block 1524; source line 2076.
                    n1525 = i.t72;
                    n1526 = n1525[0u];
                    n1527 = n1525[1u];
                    n1528 = n1525[2u];
                    n1529 = n1525[3u];
                    n1530 = (n1165 & 0x000000ffu);
                    n1531 = float(n1530);
                    n1532 = (n1165 >> (0x00000008u & 31u));
                    n1533 = (n1532 & 0x000000ffu);
                    n1534 = float(n1533);
                    n1535 = (n1165 >> (0x00000010u & 31u));
                    n1536 = (n1535 & 0x000000ffu);
                    n1537 = float(n1536);
                    n1538 = (n1537 * asfloat(0x3b808080u));
                    n1539 = (n1526 * n1531);
                    n1540 = (n1539 + n1534);
                    n1541 = (n1540 * asfloat(0x3b808080u));
                    n1542 = (n1527 + asfloat(0xbf000000u));
                    n1543 = (n1529 + asfloat(0xbf000000u));
                    n1544 = (n1542 * n1538);
                    n1545 = (n1543 * n1538);
                    n1546 = (n1544 + asfloat(0x3f000000u));
                    n1547 = (n1545 + asfloat(0x3f000000u));
                    n1548 = (n1546 * asfloat(0x40000000u));
                    n1549 = (n1548 + asfloat(0xbf800000u));
                    n1550 = (n1547 * asfloat(0x40000000u));
                    n1551 = (n1550 + asfloat(0xbf800000u));
                    n1552 = (n1549 + n1551);
                    n1553 = (n1552 * asfloat(0x3f000000u));
                    n1554 = (n1549 - n1551);
                    n1555 = (n1554 * asfloat(0x3f000000u));
                    n1556 = abs(n1553);
                    n1557 = (asfloat(0x3f800000u) - n1556);
                    n1558 = abs(n1555);
                    n1559 = (n1557 - n1558);
                    n1560 = dot(float3(n1553, n1555, n1559),float3(n1553, n1555, n1559));
                    n1561 = rsqrt(n1560);
                    n1562 = (n1553 * n1561);
                    n1563 = (n1555 * n1561);
                    if (n1167) {
                        precise float phi_1524_1573 = n1541;
                        n1573 = phi_1524_1573;
                    } else {
                        // Native block 1564; source line 2118.
                        n1565 = (n1541 - n1172);
                        n1566 = (n1565 * n1178);
                        n1567 = (n1566 + n1176);
                        n1568 = clamp(n1567, 0.0, 1.0);
                        n1569 = (n1568 - n1541);
                        n1570 = (n1569 * n1366);
                        n1571 = (n1570 + n1541);
                        precise float phi_1564_1573 = n1571;
                        n1573 = phi_1564_1573;
                    }
                    // Native block 1572; source line 2128.
                    n1574 = dot(float2(n1562, n1563),float2(n589, n590));
                    n1575 = dot(float2(n1562, n1563),float2(n591, n592));
                    precise float phi_1572_1577 = n1573;
                    precise float phi_1572_1578 = n1574;
                    precise float phi_1572_1579 = n1575;
                    precise float phi_1572_1580 = n1528;
                    n1577 = phi_1572_1577;
                    n1578 = phi_1572_1578;
                    n1579 = phi_1572_1579;
                    n1580 = phi_1572_1580;
                }
                // Native block 1576; source line 2134.
                n1581 = (n1091 & 0x00074000u);
                n1582 = (n1581 == 0x00000000u);
                if (n1582) {
                    precise float phi_1576_1639 = asfloat(0x3b808081u);
                    precise float phi_1576_1640 = asfloat(0x00000000u);
                    precise float phi_1576_1641 = asfloat(0x00000000u);
                    precise float phi_1576_1642 = asfloat(0x00000000u);
                    precise float phi_1576_1643 = asfloat(0x00000000u);
                    precise float phi_1576_1644 = asfloat(0x00000000u);
                    precise float phi_1576_1645 = asfloat(0x00000000u);
                    precise float phi_1576_1646 = asfloat(0x00000000u);
                    precise float phi_1576_1647 = asfloat(0x00000000u);
                    precise float phi_1576_1648 = asfloat(0x00000000u);
                    n1639 = phi_1576_1639;
                    n1640 = phi_1576_1640;
                    n1641 = phi_1576_1641;
                    n1642 = phi_1576_1642;
                    n1643 = phi_1576_1643;
                    n1644 = phi_1576_1644;
                    n1645 = phi_1576_1645;
                    n1646 = phi_1576_1646;
                    n1647 = phi_1576_1647;
                    n1648 = phi_1576_1648;
                } else {
                    // Native block 1583; source line 2143.
                    n1584 = i.t78;
                    n1585 = n1584[0u];
                    n1586 = n1584[1u];
                    n1587 = n1584[2u];
                    n1588 = n1584[3u];
                    n1589 = select(n1188, asfloat(0x3f800000u), n1585);
                    n1590 = select(n1188, asfloat(0x3f800000u), n1587);
                    if (n1180) {
                        precise float phi_1583_1599 = asfloat(0x00000000u);
                        precise float phi_1583_1600 = asfloat(0x00000000u);
                        precise float phi_1583_1601 = asfloat(0x00000000u);
                        n1599 = phi_1583_1599;
                        n1600 = phi_1583_1600;
                        n1601 = phi_1583_1601;
                    } else {
                        // Native block 1591; source line 2153.
                        n1592 = select(n1188, n1587, n1586);
                        n1593 = select(n1188, n1585, n1586);
                        n1594 = (n1195 * asfloat(0x3c008081u));
                        n1595 = (n1593 * n1594);
                        n1596 = (n1586 * n1594);
                        n1597 = (n1592 * n1594);
                        precise float phi_1591_1599 = n1595;
                        precise float phi_1591_1600 = n1596;
                        precise float phi_1591_1601 = n1597;
                        n1599 = phi_1591_1599;
                        n1600 = phi_1591_1600;
                        n1601 = phi_1591_1601;
                    }
                    // Native block 1598; source line 2162.
                    if (n1182) {
                        precise float phi_1598_1606 = asfloat(0x3b808081u);
                        n1606 = phi_1598_1606;
                    } else {
                        // Native block 1602; source line 2168.
                        n1603 = (n1588 * n1198);
                        n1604 = max(n1603, asfloat(0x3b808081u));
                        precise float phi_1602_1606 = n1604;
                        n1606 = phi_1602_1606;
                    }
                    // Native block 1605; source line 2173.
                    if (n1184) {
                        precise float phi_1605_1612 = asfloat(0x00000000u);
                        precise float phi_1605_1613 = asfloat(0x00000000u);
                        n1612 = phi_1605_1612;
                        n1613 = phi_1605_1613;
                    } else {
                        // Native block 1607; source line 2177.
                        n1608 = (n1201 * n1589);
                        n1609 = (n1590 * n1212);
                        n1610 = select(n1192, n1609, n1212);
                        precise float phi_1607_1612 = n1608;
                        precise float phi_1607_1613 = n1610;
                        n1612 = phi_1607_1612;
                        n1613 = phi_1607_1613;
                    }
                    // Native block 1611; source line 2183.
                    n1614 = (n1590 * n1207);
                    n1615 = select(n1186, n1614, asfloat(0x00000000u));
                    n1616 = (n1491 > asfloat(0x33ff8cf1u));
                    if (n1616) {
                        // Native block 1617; source line 2191.
                        n1618 = (asfloat(0x3f800000u) / n1491);
                        n1619 = (n1618 * n1487);
                        n1620 = (n1618 * n1488);
                        n1621 = (n1618 * n1489);
                        n1622 = clamp(n1619, 0.0, 1.0);
                        n1623 = clamp(n1620, 0.0, 1.0);
                        n1624 = clamp(n1621, 0.0, 1.0);
                        precise float phi_1617_1626 = n1622;
                        precise float phi_1617_1627 = n1623;
                        precise float phi_1617_1628 = n1624;
                        n1626 = phi_1617_1626;
                        n1627 = phi_1617_1627;
                        n1628 = phi_1617_1628;
                    } else {
                        precise float phi_1611_1626 = asfloat(0x3f800000u);
                        precise float phi_1611_1627 = asfloat(0x3f800000u);
                        precise float phi_1611_1628 = asfloat(0x3f800000u);
                        n1626 = phi_1611_1626;
                        n1627 = phi_1611_1627;
                        n1628 = phi_1611_1628;
                    }
                    // Native block 1625; source line 2201.
                    n1629 = (n1626 - n1224);
                    n1630 = (n1627 - n1227);
                    n1631 = (n1628 - n1230);
                    n1632 = (n1629 * n1218);
                    n1633 = (n1630 * n1218);
                    n1634 = (n1631 * n1218);
                    n1635 = (n1632 + n1224);
                    n1636 = (n1633 + n1227);
                    n1637 = (n1634 + n1230);
                    precise float phi_1625_1639 = n1606;
                    precise float phi_1625_1640 = n1599;
                    precise float phi_1625_1641 = n1600;
                    precise float phi_1625_1642 = n1601;
                    precise float phi_1625_1643 = n1613;
                    precise float phi_1625_1644 = n1635;
                    precise float phi_1625_1645 = n1636;
                    precise float phi_1625_1646 = n1637;
                    precise float phi_1625_1647 = n1612;
                    precise float phi_1625_1648 = n1615;
                    n1639 = phi_1625_1639;
                    n1640 = phi_1625_1640;
                    n1641 = phi_1625_1641;
                    n1642 = phi_1625_1642;
                    n1643 = phi_1625_1643;
                    n1644 = phi_1625_1644;
                    n1645 = phi_1625_1645;
                    n1646 = phi_1625_1646;
                    n1647 = phi_1625_1647;
                    n1648 = phi_1625_1648;
                }
                // Native block 1638; source line 2216.
                n1649 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
                n1650 = n1649[0u];
                n1651 = (n1650 & 0x00002000u);
                n1652 = (n1651 == 0x00000000u);
                if (n1652) {
                    precise float phi_1638_1702 = asfloat(0x00000000u);
                    precise float phi_1638_1703 = asfloat(0x00000000u);
                    precise float phi_1638_1704 = asfloat(0x00000000u);
                    n1702 = phi_1638_1702;
                    n1703 = phi_1638_1703;
                    n1704 = phi_1638_1704;
                } else {
                    // Native block 1653; source line 2233.
                    // Native block 1674; source line 2266.
                    n1678 = i.t77;
                    n1679 = n1678[0u];
                    n1680 = n1678[1u];
                    n1681 = n1678[2u];
                    n1682 = uint4(i.raw.words[2u][0u], 0u, 0u, 0u);
                    n1683 = n1682[0u];
                    n1684 = (n1683 & 0x000000ffu);
                    n1685 = float(n1684);
                    n1686 = (n1685 * asfloat(0x3b808081u));
                    n1687 = (n1683 >> (0x00000008u & 31u));
                    n1688 = (n1687 & 0x000000ffu);
                    n1689 = float(n1688);
                    n1690 = (n1689 * asfloat(0x3b808081u));
                    n1691 = (n1683 >> (0x00000010u & 31u));
                    n1692 = (n1691 & 0x000000ffu);
                    n1693 = float(n1692);
                    n1694 = (n1693 * asfloat(0x3b808081u));
                    n1695 = (n1686 * n1686);
                    n1696 = (n1695 * n1679);
                    n1697 = (n1690 * n1690);
                    n1698 = (n1697 * n1680);
                    n1699 = (n1694 * n1694);
                    n1700 = (n1699 * n1681);
                    precise float phi_1674_1702 = n1696;
                    precise float phi_1674_1703 = n1698;
                    precise float phi_1674_1704 = n1700;
                    n1702 = phi_1674_1702;
                    n1703 = phi_1674_1703;
                    n1704 = phi_1674_1704;
                }
                // Native block 1701; source line 2295.
                n1706 = uint4(i.p_c8.x, 0u, 0u, 0u);
                n1707 = n1706[1u];
                n1708 = (n1707 & 0x00400000u);
                n1709 = (n1708 != 0x00000000u);
                n1710 = select(n1709, n1639, asfloat(0x3f800000u));
                n1711 = uint4(i.raw.words[2u][2u], 0u, 0u, 0u);
                n1712 = n1711[0u];
                n1713 = (n1712 >> (0x00000007u & 31u));
                n1714 = (n1713 & 0x00007ff0u);
                n1715 = float2(f16tof32((n1714 & 65535u) & 65535u), f16tof32((n1714 & 65535u) >> 16u)).x;
                n1716 = (n1710 * n1715);
                n1717 = log2(n1702);
                n1718 = log2(n1703);
                n1719 = log2(n1704);
                n1720 = (n1716 * n1717);
                n1721 = (n1716 * n1718);
                n1722 = (n1719 * n1716);
                n1723 = exp2(n1720);
                n1724 = exp2(n1721);
                n1725 = exp2(n1722);
                n1726 = max(n1723, asfloat(0x00000000u));
                n1727 = max(n1724, asfloat(0x00000000u));
                n1728 = max(n1725, asfloat(0x00000000u));
                n1729 = uint4(i.raw.words[0u][1u], 0u, 0u, 0u);
                n1730 = n1729[0u];
                n1731 = (n1730 & 0x00020000u);
                n1732 = (n1731 != 0x00000000u);
                n1733 = select(n1732, asfloat(0x3f800000u), asfloat(0x00000000u));
                n1734 = uint4(i.raw.words[0u][0u], 0u, 0u, 0u);
                n1735 = n1734[0u];
                n1736 = (n1735 & 0x00040000u);
                n1737 = (n1736 != 0x00000000u);
                n1738 = (n1735 & 0x00020000u);
                n1739 = (n1738 != 0x00000000u);
                n1740 = (n1735 & 0x00010000u);
                n1741 = (n1740 != 0x00000000u);
                n1742 = (n1735 & 0x00004000u);
                n1743 = (n1742 != 0x00000000u);
                n1744 = (n1735 & 0x00002000u);
                n1745 = (n1744 != 0x00000000u);
                n1746 = (n1735 & 0x00000100u);
                n1747 = (n1746 == 0x00000000u);
                n1748 = (n1735 & 0x08000000u);
                n1749 = (n1748 != 0x00000000u);
                n1750 = (n1747 != true);
                n1751 = (n1749 && n1750);
                n1752 = (n1735 & 0x04000000u);
                n1753 = (n1752 != 0x00000000u);
                n1754 = (n1747 != true);
                n1755 = (n1753 && n1754);
                n1756 = (n1735 & 0x02000000u);
                n1757 = (n1756 != 0x00000000u);
                n1758 = (n1747 != true);
                n1759 = (n1757 && n1758);
                n1760 = (n1735 & 0x00000200u);
                n1761 = (n1760 != 0x00000000u);
                n1762 = (n1735 & 0x00000080u);
                n1763 = (n1762 != 0x00000000u);
                n1764 = (n1735 >> (0x00000002u & 31u));
                n1765 = (n1764 & 0x00000003u);
                n1766 = (n1735 & 0x00000003u);
                if (n468) {
                    precise float phi_1701_2056 = n1578;
                    precise float phi_1701_2057 = n1579;
                    precise float phi_1701_2058 = n1487;
                    precise float phi_1701_2059 = n1488;
                    precise float phi_1701_2060 = n1489;
                    precise float phi_1701_2061 = n1521;
                    precise float phi_1701_2062 = n1522;
                    precise float phi_1701_2063 = n1523;
                    precise float phi_1701_2064 = n1640;
                    precise float phi_1701_2065 = n1641;
                    precise float phi_1701_2066 = n1642;
                    precise float phi_1701_2067 = n1644;
                    precise float phi_1701_2068 = n1645;
                    precise float phi_1701_2069 = n1646;
                    precise float phi_1701_2070 = n1726;
                    precise float phi_1701_2071 = n1727;
                    precise float phi_1701_2072 = n1728;
                    precise float phi_1701_2073 = n1490;
                    precise float phi_1701_2074 = asfloat(0x3f800000u);
                    precise float phi_1701_2075 = n1577;
                    precise float phi_1701_2076 = n1580;
                    precise float phi_1701_2077 = n1639;
                    precise float phi_1701_2078 = n1643;
                    precise float phi_1701_2079 = n1647;
                    precise float phi_1701_2080 = n1733;
                    precise float phi_1701_2081 = n1648;
                    precise float phi_1701_2082 = n1495;
                    precise float phi_1701_2083 = asfloat(0x00000000u);
                    precise float phi_1701_2084 = asfloat(0x00000000u);
                    n2056 = phi_1701_2056;
                    n2057 = phi_1701_2057;
                    n2058 = phi_1701_2058;
                    n2059 = phi_1701_2059;
                    n2060 = phi_1701_2060;
                    n2061 = phi_1701_2061;
                    n2062 = phi_1701_2062;
                    n2063 = phi_1701_2063;
                    n2064 = phi_1701_2064;
                    n2065 = phi_1701_2065;
                    n2066 = phi_1701_2066;
                    n2067 = phi_1701_2067;
                    n2068 = phi_1701_2068;
                    n2069 = phi_1701_2069;
                    n2070 = phi_1701_2070;
                    n2071 = phi_1701_2071;
                    n2072 = phi_1701_2072;
                    n2073 = phi_1701_2073;
                    n2074 = phi_1701_2074;
                    n2075 = phi_1701_2075;
                    n2076 = phi_1701_2076;
                    n2077 = phi_1701_2077;
                    n2078 = phi_1701_2078;
                    n2079 = phi_1701_2079;
                    n2080 = phi_1701_2080;
                    n2081 = phi_1701_2081;
                    n2082 = phi_1701_2082;
                    n2083 = phi_1701_2083;
                    n2084 = phi_1701_2084;
                } else {
                    // Native block 1767; source line 2363.
                    n1768 = (n1766 == 0x00000003u);
                    if (n1768) {
                        precise float phi_1767_1868 = n432;
                        precise float phi_1767_1869 = n433;
                        precise float phi_1767_1870 = n434;
                        precise float phi_1767_1871 = n435;
                        precise float phi_1767_1872 = n436;
                        precise float phi_1767_1873 = n437;
                        precise float phi_1767_1874 = n447;
                        precise float phi_1767_1875 = n454;
                        precise float phi_1767_1876 = n456;
                        precise float phi_1767_1877 = n457;
                        precise float phi_1767_1878 = n458;
                        n1868 = phi_1767_1868;
                        n1869 = phi_1767_1869;
                        n1870 = phi_1767_1870;
                        n1871 = phi_1767_1871;
                        n1872 = phi_1767_1872;
                        n1873 = phi_1767_1873;
                        n1874 = phi_1767_1874;
                        n1875 = phi_1767_1875;
                        n1876 = phi_1767_1876;
                        n1877 = phi_1767_1877;
                        n1878 = phi_1767_1878;
                    } else {
                        // Native block 1769; source line 2367.
                        n1770 = select(n1763, n1085, asfloat(0x00000000u));
                        n1771 = select(n1761, n1085, asfloat(0x00000000u));
                        n1772 = (n1766 == 0x00000000u);
                        if (n1772) {
                            // Native block 1773; source line 2373.
                            n1774 = (n1487 - n432);
                            n1775 = (n1488 - n433);
                            n1776 = (n1489 - n434);
                            n1777 = (n1770 * n1774);
                            n1778 = (n1770 * n1775);
                            n1779 = (n1770 * n1776);
                            n1780 = (n1777 + n432);
                            n1781 = (n1778 + n433);
                            n1782 = (n1779 + n434);
                            n1783 = (n1490 - n447);
                            n1784 = (n1770 * n1783);
                            n1785 = (n1784 + n447);
                            n1786 = (n1521 - n435);
                            n1787 = (n1522 - n436);
                            n1788 = (n1523 - n437);
                            n1789 = (n1771 * n1786);
                            n1790 = (n1771 * n1787);
                            n1791 = (n1771 * n1788);
                            n1792 = (n1789 + n435);
                            n1793 = (n1790 + n436);
                            n1794 = (n1791 + n437);
                            n1795 = (n1495 - n456);
                            n1796 = (n1770 * n1795);
                            n1797 = (n1796 + n456);
                            n1798 = (n1085 * n457);
                            n1799 = (n457 - n1798);
                            n1800 = (n1085 * n458);
                            n1801 = (n458 - n1800);
                            n1802 = (n1733 - n454);
                            n1803 = (n1770 * n1802);
                            n1804 = (n1803 + n454);
                            precise float phi_1773_1868 = n1780;
                            precise float phi_1773_1869 = n1781;
                            precise float phi_1773_1870 = n1782;
                            precise float phi_1773_1871 = n1792;
                            precise float phi_1773_1872 = n1793;
                            precise float phi_1773_1873 = n1794;
                            precise float phi_1773_1874 = n1785;
                            precise float phi_1773_1875 = n1804;
                            precise float phi_1773_1876 = n1797;
                            precise float phi_1773_1877 = n1799;
                            precise float phi_1773_1878 = n1801;
                            n1868 = phi_1773_1868;
                            n1869 = phi_1773_1869;
                            n1870 = phi_1773_1870;
                            n1871 = phi_1773_1871;
                            n1872 = phi_1773_1872;
                            n1873 = phi_1773_1873;
                            n1874 = phi_1773_1874;
                            n1875 = phi_1773_1875;
                            n1876 = phi_1773_1876;
                            n1877 = phi_1773_1877;
                            n1878 = phi_1773_1878;
                        } else {
                            // Native block 1805; source line 2407.
                            n1806 = (n1766 == 0x00000001u);
                            if (n1806) {
                                // Native block 1807; source line 2411.
                                n1808 = (n1487 + asfloat(0xbf800000u));
                                n1809 = (n1488 + asfloat(0xbf800000u));
                                n1810 = (n1489 + asfloat(0xbf800000u));
                                n1811 = (n1770 * n1808);
                                n1812 = (n1770 * n1809);
                                n1813 = (n1770 * n1810);
                                n1814 = (n1811 + asfloat(0x3f800000u));
                                n1815 = (n1812 + asfloat(0x3f800000u));
                                n1816 = (n1813 + asfloat(0x3f800000u));
                                n1817 = (n1814 * n432);
                                n1818 = (n1815 * n433);
                                n1819 = (n1816 * n434);
                                n1820 = i.scene30;
                                n1821 = n1820[1u];
                                n1822 = (n1821 * n1521);
                                n1823 = (n1821 * n1522);
                                n1824 = (n1821 * n1523);
                                n1825 = (n1822 + asfloat(0xbf800000u));
                                n1826 = (n1823 + asfloat(0xbf800000u));
                                n1827 = (n1824 + asfloat(0xbf800000u));
                                n1828 = (n1825 * n1771);
                                n1829 = (n1826 * n1771);
                                n1830 = (n1827 * n1771);
                                n1831 = (n1828 + asfloat(0x3f800000u));
                                n1832 = (n1829 + asfloat(0x3f800000u));
                                n1833 = (n1830 + asfloat(0x3f800000u));
                                n1834 = (n1831 * n435);
                                n1835 = (n1832 * n436);
                                n1836 = (n1833 * n437);
                                precise float phi_1807_1868 = n1817;
                                precise float phi_1807_1869 = n1818;
                                precise float phi_1807_1870 = n1819;
                                precise float phi_1807_1871 = n1834;
                                precise float phi_1807_1872 = n1835;
                                precise float phi_1807_1873 = n1836;
                                precise float phi_1807_1874 = n447;
                                precise float phi_1807_1875 = n454;
                                precise float phi_1807_1876 = n456;
                                precise float phi_1807_1877 = n457;
                                precise float phi_1807_1878 = n458;
                                n1868 = phi_1807_1868;
                                n1869 = phi_1807_1869;
                                n1870 = phi_1807_1870;
                                n1871 = phi_1807_1871;
                                n1872 = phi_1807_1872;
                                n1873 = phi_1807_1873;
                                n1874 = phi_1807_1874;
                                n1875 = phi_1807_1875;
                                n1876 = phi_1807_1876;
                                n1877 = phi_1807_1877;
                                n1878 = phi_1807_1878;
                            } else {
                                // Native block 1837; source line 2443.
                                n1838 = (n1766 == 0x00000002u);
                                if (n1838) {
                                    // Native block 1839; source line 2447.
                                    n1840 = sqrt(n1487);
                                    n1841 = sqrt(n1488);
                                    n1842 = sqrt(n1489);
                                    n1843 = (n1840 + asfloat(0xbf000000u));
                                    n1844 = (n1841 + asfloat(0xbf000000u));
                                    n1845 = (n1842 + asfloat(0xbf000000u));
                                    n1846 = (n1843 * n1770);
                                    n1847 = (n1844 * n1770);
                                    n1848 = (n1845 * n1770);
                                    n1849 = (n1846 + asfloat(0x3f000000u));
                                    n1850 = (n1847 + asfloat(0x3f000000u));
                                    n1851 = (n1848 + asfloat(0x3f000000u));
                                    n1852 = (n1849 * asfloat(0x40000000u));
                                    n1853 = (asfloat(0x3f800000u) - n1852);
                                    n1854 = (n1853 * n432);
                                    n1855 = (n1854 + n1852);
                                    n1856 = (n1855 * n432);
                                    n1857 = (n1850 * asfloat(0x40000000u));
                                    n1858 = (asfloat(0x3f800000u) - n1857);
                                    n1859 = (n1858 * n433);
                                    n1860 = (n1859 + n1857);
                                    n1861 = (n1860 * n433);
                                    n1862 = (n1851 * asfloat(0x40000000u));
                                    n1863 = (asfloat(0x3f800000u) - n1862);
                                    n1864 = (n1863 * n434);
                                    n1865 = (n1864 + n1862);
                                    n1866 = (n1865 * n434);
                                    precise float phi_1839_1868 = n1856;
                                    precise float phi_1839_1869 = n1861;
                                    precise float phi_1839_1870 = n1866;
                                    precise float phi_1839_1871 = n435;
                                    precise float phi_1839_1872 = n436;
                                    precise float phi_1839_1873 = n437;
                                    precise float phi_1839_1874 = n447;
                                    precise float phi_1839_1875 = n454;
                                    precise float phi_1839_1876 = n456;
                                    precise float phi_1839_1877 = n457;
                                    precise float phi_1839_1878 = n458;
                                    n1868 = phi_1839_1868;
                                    n1869 = phi_1839_1869;
                                    n1870 = phi_1839_1870;
                                    n1871 = phi_1839_1871;
                                    n1872 = phi_1839_1872;
                                    n1873 = phi_1839_1873;
                                    n1874 = phi_1839_1874;
                                    n1875 = phi_1839_1875;
                                    n1876 = phi_1839_1876;
                                    n1877 = phi_1839_1877;
                                    n1878 = phi_1839_1878;
                                } else {
                                    precise float phi_1837_1868 = n432;
                                    precise float phi_1837_1869 = n433;
                                    precise float phi_1837_1870 = n434;
                                    precise float phi_1837_1871 = n435;
                                    precise float phi_1837_1872 = n436;
                                    precise float phi_1837_1873 = n437;
                                    precise float phi_1837_1874 = n447;
                                    precise float phi_1837_1875 = n454;
                                    precise float phi_1837_1876 = n456;
                                    precise float phi_1837_1877 = n457;
                                    precise float phi_1837_1878 = n458;
                                    n1868 = phi_1837_1868;
                                    n1869 = phi_1837_1869;
                                    n1870 = phi_1837_1870;
                                    n1871 = phi_1837_1871;
                                    n1872 = phi_1837_1872;
                                    n1873 = phi_1837_1873;
                                    n1874 = phi_1837_1874;
                                    n1875 = phi_1837_1875;
                                    n1876 = phi_1837_1876;
                                    n1877 = phi_1837_1877;
                                    n1878 = phi_1837_1878;
                                }
                            }
                        }
                    }
                    // Native block 1867; source line 2477.
                    n1879 = (n1765 == 0x00000003u);
                    if (n1879) {
                        precise float phi_1867_2056 = n430;
                        precise float phi_1867_2057 = n431;
                        precise float phi_1867_2058 = n1868;
                        precise float phi_1867_2059 = n1869;
                        precise float phi_1867_2060 = n1870;
                        precise float phi_1867_2061 = n1871;
                        precise float phi_1867_2062 = n1872;
                        precise float phi_1867_2063 = n1873;
                        precise float phi_1867_2064 = n438;
                        precise float phi_1867_2065 = n439;
                        precise float phi_1867_2066 = n440;
                        precise float phi_1867_2067 = n441;
                        precise float phi_1867_2068 = n442;
                        precise float phi_1867_2069 = n443;
                        precise float phi_1867_2070 = n444;
                        precise float phi_1867_2071 = n445;
                        precise float phi_1867_2072 = n446;
                        precise float phi_1867_2073 = n1874;
                        precise float phi_1867_2074 = n448;
                        precise float phi_1867_2075 = n449;
                        precise float phi_1867_2076 = n450;
                        precise float phi_1867_2077 = n451;
                        precise float phi_1867_2078 = n452;
                        precise float phi_1867_2079 = n453;
                        precise float phi_1867_2080 = n1875;
                        precise float phi_1867_2081 = n455;
                        precise float phi_1867_2082 = n1876;
                        precise float phi_1867_2083 = n1877;
                        precise float phi_1867_2084 = n1878;
                        n2056 = phi_1867_2056;
                        n2057 = phi_1867_2057;
                        n2058 = phi_1867_2058;
                        n2059 = phi_1867_2059;
                        n2060 = phi_1867_2060;
                        n2061 = phi_1867_2061;
                        n2062 = phi_1867_2062;
                        n2063 = phi_1867_2063;
                        n2064 = phi_1867_2064;
                        n2065 = phi_1867_2065;
                        n2066 = phi_1867_2066;
                        n2067 = phi_1867_2067;
                        n2068 = phi_1867_2068;
                        n2069 = phi_1867_2069;
                        n2070 = phi_1867_2070;
                        n2071 = phi_1867_2071;
                        n2072 = phi_1867_2072;
                        n2073 = phi_1867_2073;
                        n2074 = phi_1867_2074;
                        n2075 = phi_1867_2075;
                        n2076 = phi_1867_2076;
                        n2077 = phi_1867_2077;
                        n2078 = phi_1867_2078;
                        n2079 = phi_1867_2079;
                        n2080 = phi_1867_2080;
                        n2081 = phi_1867_2081;
                        n2082 = phi_1867_2082;
                        n2083 = phi_1867_2083;
                        n2084 = phi_1867_2084;
                    } else {
                        // Native block 1880; source line 2492.
                        n1881 = select(n1759, n1085, asfloat(0x00000000u));
                        n1882 = select(n1755, n1085, asfloat(0x00000000u));
                        n1883 = select(n1751, n1085, asfloat(0x00000000u));
                        n1884 = select(n1745, n1085, asfloat(0x00000000u));
                        n1885 = select(n1743, n1085, asfloat(0x00000000u));
                        n1886 = select(n1741, n1085, asfloat(0x00000000u));
                        n1887 = select(n1739, n1085, asfloat(0x00000000u));
                        n1888 = select(n1737, n1085, asfloat(0x00000000u));
                        n1889 = (n1765 == 0x00000000u);
                        if (n1889) {
                            // Native block 1890; source line 2504.
                            n1891 = (n1578 - n430);
                            n1892 = (n1579 - n431);
                            n1893 = (n1881 * n1891);
                            n1894 = (n1881 * n1892);
                            n1895 = (n1893 + n430);
                            n1896 = (n1894 + n431);
                            n1897 = (n1580 - n450);
                            n1898 = (n1882 * n1897);
                            n1899 = (n1898 + n450);
                            n1900 = (n1577 - n449);
                            n1901 = (n1883 * n1900);
                            n1902 = (n1901 + n449);
                            n1903 = (n1726 - n444);
                            n1904 = (n1727 - n445);
                            n1905 = (n1728 - n446);
                            n1906 = (n1884 * n1903);
                            n1907 = (n1884 * n1904);
                            n1908 = (n1884 * n1905);
                            n1909 = (n1906 + n444);
                            n1910 = (n1907 + n445);
                            n1911 = (n1908 + n446);
                            n1912 = (n1639 - n451);
                            n1913 = (n1885 * n1912);
                            n1914 = (n1913 + n451);
                            n1915 = (n1640 - n438);
                            n1916 = (n1641 - n439);
                            n1917 = (n1642 - n440);
                            n1918 = (n1886 * n1915);
                            n1919 = (n1886 * n1916);
                            n1920 = (n1886 * n1917);
                            n1921 = (n1918 + n438);
                            n1922 = (n1919 + n439);
                            n1923 = (n1920 + n440);
                            n1924 = (n1643 - n452);
                            n1925 = (n1887 * n1924);
                            n1926 = (n1925 + n452);
                            n1927 = (n1644 - n441);
                            n1928 = (n1645 - n442);
                            n1929 = (n1646 - n443);
                            n1930 = (n1887 * n1927);
                            n1931 = (n1887 * n1928);
                            n1932 = (n1887 * n1929);
                            n1933 = (n1930 + n441);
                            n1934 = (n1931 + n442);
                            n1935 = (n1932 + n443);
                            n1936 = (n1647 - n453);
                            n1937 = (n1887 * n1936);
                            n1938 = (n1937 + n453);
                            n1939 = (n1648 - n455);
                            n1940 = (n1888 * n1939);
                            n1941 = (n1940 + n455);
                            precise float phi_1890_2056 = n1895;
                            precise float phi_1890_2057 = n1896;
                            precise float phi_1890_2058 = n1868;
                            precise float phi_1890_2059 = n1869;
                            precise float phi_1890_2060 = n1870;
                            precise float phi_1890_2061 = n1871;
                            precise float phi_1890_2062 = n1872;
                            precise float phi_1890_2063 = n1873;
                            precise float phi_1890_2064 = n1921;
                            precise float phi_1890_2065 = n1922;
                            precise float phi_1890_2066 = n1923;
                            precise float phi_1890_2067 = n1933;
                            precise float phi_1890_2068 = n1934;
                            precise float phi_1890_2069 = n1935;
                            precise float phi_1890_2070 = n1909;
                            precise float phi_1890_2071 = n1910;
                            precise float phi_1890_2072 = n1911;
                            precise float phi_1890_2073 = n1874;
                            precise float phi_1890_2074 = n448;
                            precise float phi_1890_2075 = n1902;
                            precise float phi_1890_2076 = n1899;
                            precise float phi_1890_2077 = n1914;
                            precise float phi_1890_2078 = n1926;
                            precise float phi_1890_2079 = n1938;
                            precise float phi_1890_2080 = n1875;
                            precise float phi_1890_2081 = n1941;
                            precise float phi_1890_2082 = n1876;
                            precise float phi_1890_2083 = n1877;
                            precise float phi_1890_2084 = n1878;
                            n2056 = phi_1890_2056;
                            n2057 = phi_1890_2057;
                            n2058 = phi_1890_2058;
                            n2059 = phi_1890_2059;
                            n2060 = phi_1890_2060;
                            n2061 = phi_1890_2061;
                            n2062 = phi_1890_2062;
                            n2063 = phi_1890_2063;
                            n2064 = phi_1890_2064;
                            n2065 = phi_1890_2065;
                            n2066 = phi_1890_2066;
                            n2067 = phi_1890_2067;
                            n2068 = phi_1890_2068;
                            n2069 = phi_1890_2069;
                            n2070 = phi_1890_2070;
                            n2071 = phi_1890_2071;
                            n2072 = phi_1890_2072;
                            n2073 = phi_1890_2073;
                            n2074 = phi_1890_2074;
                            n2075 = phi_1890_2075;
                            n2076 = phi_1890_2076;
                            n2077 = phi_1890_2077;
                            n2078 = phi_1890_2078;
                            n2079 = phi_1890_2079;
                            n2080 = phi_1890_2080;
                            n2081 = phi_1890_2081;
                            n2082 = phi_1890_2082;
                            n2083 = phi_1890_2083;
                            n2084 = phi_1890_2084;
                        } else {
                            // Native block 1942; source line 2558.
                            n1943 = (n1765 == 0x00000001u);
                            if (n1943) {
                                // Native block 1944; source line 2562.
                                n1945 = (n1881 * n1578);
                                n1946 = (n1881 * n1579);
                                n1947 = (n1945 + n430);
                                n1948 = (n1946 + n431);
                                n1949 = min(n450, n1580);
                                n1950 = (n1949 - n450);
                                n1951 = (n1950 * n1882);
                                n1952 = (n1951 + n450);
                                n1953 = (n1577 + n449);
                                n1954 = (n1953 * asfloat(0x3f99bfd7u));
                                n1955 = (n449 * n449);
                                n1956 = (n1577 * n1577);
                                n1957 = (n1956 + n1955);
                                n1958 = (n1957 * asfloat(0x3f28a958u));
                                n1959 = (n1577 * n449);
                                n1960 = (n1959 * asfloat(0x3e60fc2fu));
                                n1961 = (asfloat(0xbf09b1b8u) - n1960);
                                n1962 = (n1961 + n1954);
                                n1963 = (n1962 - n1958);
                                n1964 = (n1953 * asfloat(0x3dd37868u));
                                n1965 = (n1957 * asfloat(0x3e821944u));
                                n1966 = (n1959 * asfloat(0x3f788840u));
                                n1967 = (asfloat(0x3f800000u) - n1966);
                                n1968 = (n1967 - n1964);
                                n1969 = (n1968 + n1965);
                                n1970 = (n1963 / n1969);
                                n1971 = clamp(n1970, 0.0, 1.0);
                                n1972 = (n1971 - n449);
                                n1973 = (n1972 * n1883);
                                n1974 = (n1973 + n449);
                                n1975 = (n1726 * n444);
                                n1976 = (n1727 * n445);
                                n1977 = (n1728 * n446);
                                n1978 = (n1975 - n444);
                                n1979 = (n1976 - n445);
                                n1980 = (n1977 - n446);
                                n1981 = (n1884 * n1978);
                                n1982 = (n1884 * n1979);
                                n1983 = (n1884 * n1980);
                                n1984 = (n1981 + n444);
                                n1985 = (n1982 + n445);
                                n1986 = (n1983 + n446);
                                n1987 = (n1885 * n1639);
                                n1988 = (n1987 + n451);
                                n1989 = (n1886 * n1640);
                                n1990 = (n1886 * n1641);
                                n1991 = (n1886 * n1642);
                                n1992 = (n1989 + n438);
                                n1993 = (n1990 + n439);
                                n1994 = (n1991 + n440);
                                n1995 = (n1643 - n452);
                                n1996 = (n1887 * n1995);
                                n1997 = (n1996 + n452);
                                n1998 = (n1887 * n1644);
                                n1999 = (n1887 * n1645);
                                n2000 = (n1887 * n1646);
                                n2001 = (n1998 + n441);
                                n2002 = (n1999 + n442);
                                n2003 = (n2000 + n443);
                                n2004 = (n1887 * n1647);
                                n2005 = (n2004 + n453);
                                n2006 = (n1888 * n1648);
                                n2007 = (n2006 + n455);
                                precise float phi_1944_2056 = n1947;
                                precise float phi_1944_2057 = n1948;
                                precise float phi_1944_2058 = n1868;
                                precise float phi_1944_2059 = n1869;
                                precise float phi_1944_2060 = n1870;
                                precise float phi_1944_2061 = n1871;
                                precise float phi_1944_2062 = n1872;
                                precise float phi_1944_2063 = n1873;
                                precise float phi_1944_2064 = n1992;
                                precise float phi_1944_2065 = n1993;
                                precise float phi_1944_2066 = n1994;
                                precise float phi_1944_2067 = n2001;
                                precise float phi_1944_2068 = n2002;
                                precise float phi_1944_2069 = n2003;
                                precise float phi_1944_2070 = n1984;
                                precise float phi_1944_2071 = n1985;
                                precise float phi_1944_2072 = n1986;
                                precise float phi_1944_2073 = n1874;
                                precise float phi_1944_2074 = n448;
                                precise float phi_1944_2075 = n1974;
                                precise float phi_1944_2076 = n1952;
                                precise float phi_1944_2077 = n1988;
                                precise float phi_1944_2078 = n1997;
                                precise float phi_1944_2079 = n2005;
                                precise float phi_1944_2080 = n1875;
                                precise float phi_1944_2081 = n2007;
                                precise float phi_1944_2082 = n1876;
                                precise float phi_1944_2083 = n1877;
                                precise float phi_1944_2084 = n1878;
                                n2056 = phi_1944_2056;
                                n2057 = phi_1944_2057;
                                n2058 = phi_1944_2058;
                                n2059 = phi_1944_2059;
                                n2060 = phi_1944_2060;
                                n2061 = phi_1944_2061;
                                n2062 = phi_1944_2062;
                                n2063 = phi_1944_2063;
                                n2064 = phi_1944_2064;
                                n2065 = phi_1944_2065;
                                n2066 = phi_1944_2066;
                                n2067 = phi_1944_2067;
                                n2068 = phi_1944_2068;
                                n2069 = phi_1944_2069;
                                n2070 = phi_1944_2070;
                                n2071 = phi_1944_2071;
                                n2072 = phi_1944_2072;
                                n2073 = phi_1944_2073;
                                n2074 = phi_1944_2074;
                                n2075 = phi_1944_2075;
                                n2076 = phi_1944_2076;
                                n2077 = phi_1944_2077;
                                n2078 = phi_1944_2078;
                                n2079 = phi_1944_2079;
                                n2080 = phi_1944_2080;
                                n2081 = phi_1944_2081;
                                n2082 = phi_1944_2082;
                                n2083 = phi_1944_2083;
                                n2084 = phi_1944_2084;
                            } else {
                                // Native block 2008; source line 2628.
                                n2009 = (n1765 == 0x00000002u);
                                if (n2009) {
                                    // Native block 2010; source line 2632.
                                    n2011 = (n1881 * n1578);
                                    n2012 = (n1881 * n1579);
                                    n2013 = (n2011 + n430);
                                    n2014 = (n2012 + n431);
                                    n2015 = min(n450, n1580);
                                    n2016 = (n2015 - n450);
                                    n2017 = (n2016 * n1882);
                                    n2018 = (n2017 + n450);
                                    n2019 = (n1577 - n449);
                                    n2020 = (n1883 * n2019);
                                    n2021 = (n2020 + n449);
                                    n2022 = (n1726 * n444);
                                    n2023 = (n1727 * n445);
                                    n2024 = (n1728 * n446);
                                    n2025 = (n2022 - n444);
                                    n2026 = (n2023 - n445);
                                    n2027 = (n2024 - n446);
                                    n2028 = (n1884 * n2025);
                                    n2029 = (n1884 * n2026);
                                    n2030 = (n1884 * n2027);
                                    n2031 = (n2028 + n444);
                                    n2032 = (n2029 + n445);
                                    n2033 = (n2030 + n446);
                                    n2034 = (n1885 * n1639);
                                    n2035 = (n2034 + n451);
                                    n2036 = (n1886 * n1640);
                                    n2037 = (n1886 * n1641);
                                    n2038 = (n1886 * n1642);
                                    n2039 = (n2036 + n438);
                                    n2040 = (n2037 + n439);
                                    n2041 = (n2038 + n440);
                                    n2042 = (n1643 - n452);
                                    n2043 = (n1887 * n2042);
                                    n2044 = (n2043 + n452);
                                    n2045 = (n1887 * n1644);
                                    n2046 = (n1887 * n1645);
                                    n2047 = (n1887 * n1646);
                                    n2048 = (n2045 + n441);
                                    n2049 = (n2046 + n442);
                                    n2050 = (n2047 + n443);
                                    n2051 = (n1887 * n1647);
                                    n2052 = (n2051 + n453);
                                    n2053 = (n1888 * n1648);
                                    n2054 = (n2053 + n455);
                                    precise float phi_2010_2056 = n2013;
                                    precise float phi_2010_2057 = n2014;
                                    precise float phi_2010_2058 = n1868;
                                    precise float phi_2010_2059 = n1869;
                                    precise float phi_2010_2060 = n1870;
                                    precise float phi_2010_2061 = n1871;
                                    precise float phi_2010_2062 = n1872;
                                    precise float phi_2010_2063 = n1873;
                                    precise float phi_2010_2064 = n2039;
                                    precise float phi_2010_2065 = n2040;
                                    precise float phi_2010_2066 = n2041;
                                    precise float phi_2010_2067 = n2048;
                                    precise float phi_2010_2068 = n2049;
                                    precise float phi_2010_2069 = n2050;
                                    precise float phi_2010_2070 = n2031;
                                    precise float phi_2010_2071 = n2032;
                                    precise float phi_2010_2072 = n2033;
                                    precise float phi_2010_2073 = n1874;
                                    precise float phi_2010_2074 = n448;
                                    precise float phi_2010_2075 = n2021;
                                    precise float phi_2010_2076 = n2018;
                                    precise float phi_2010_2077 = n2035;
                                    precise float phi_2010_2078 = n2044;
                                    precise float phi_2010_2079 = n2052;
                                    precise float phi_2010_2080 = n1875;
                                    precise float phi_2010_2081 = n2054;
                                    precise float phi_2010_2082 = n1876;
                                    precise float phi_2010_2083 = n1877;
                                    precise float phi_2010_2084 = n1878;
                                    n2056 = phi_2010_2056;
                                    n2057 = phi_2010_2057;
                                    n2058 = phi_2010_2058;
                                    n2059 = phi_2010_2059;
                                    n2060 = phi_2010_2060;
                                    n2061 = phi_2010_2061;
                                    n2062 = phi_2010_2062;
                                    n2063 = phi_2010_2063;
                                    n2064 = phi_2010_2064;
                                    n2065 = phi_2010_2065;
                                    n2066 = phi_2010_2066;
                                    n2067 = phi_2010_2067;
                                    n2068 = phi_2010_2068;
                                    n2069 = phi_2010_2069;
                                    n2070 = phi_2010_2070;
                                    n2071 = phi_2010_2071;
                                    n2072 = phi_2010_2072;
                                    n2073 = phi_2010_2073;
                                    n2074 = phi_2010_2074;
                                    n2075 = phi_2010_2075;
                                    n2076 = phi_2010_2076;
                                    n2077 = phi_2010_2077;
                                    n2078 = phi_2010_2078;
                                    n2079 = phi_2010_2079;
                                    n2080 = phi_2010_2080;
                                    n2081 = phi_2010_2081;
                                    n2082 = phi_2010_2082;
                                    n2083 = phi_2010_2083;
                                    n2084 = phi_2010_2084;
                                } else {
                                    precise float phi_2008_2056 = n430;
                                    precise float phi_2008_2057 = n431;
                                    precise float phi_2008_2058 = n1868;
                                    precise float phi_2008_2059 = n1869;
                                    precise float phi_2008_2060 = n1870;
                                    precise float phi_2008_2061 = n1871;
                                    precise float phi_2008_2062 = n1872;
                                    precise float phi_2008_2063 = n1873;
                                    precise float phi_2008_2064 = n438;
                                    precise float phi_2008_2065 = n439;
                                    precise float phi_2008_2066 = n440;
                                    precise float phi_2008_2067 = n441;
                                    precise float phi_2008_2068 = n442;
                                    precise float phi_2008_2069 = n443;
                                    precise float phi_2008_2070 = n444;
                                    precise float phi_2008_2071 = n445;
                                    precise float phi_2008_2072 = n446;
                                    precise float phi_2008_2073 = n1874;
                                    precise float phi_2008_2074 = n448;
                                    precise float phi_2008_2075 = n449;
                                    precise float phi_2008_2076 = n450;
                                    precise float phi_2008_2077 = n451;
                                    precise float phi_2008_2078 = n452;
                                    precise float phi_2008_2079 = n453;
                                    precise float phi_2008_2080 = n1875;
                                    precise float phi_2008_2081 = n455;
                                    precise float phi_2008_2082 = n1876;
                                    precise float phi_2008_2083 = n1877;
                                    precise float phi_2008_2084 = n1878;
                                    n2056 = phi_2008_2056;
                                    n2057 = phi_2008_2057;
                                    n2058 = phi_2008_2058;
                                    n2059 = phi_2008_2059;
                                    n2060 = phi_2008_2060;
                                    n2061 = phi_2008_2061;
                                    n2062 = phi_2008_2062;
                                    n2063 = phi_2008_2063;
                                    n2064 = phi_2008_2064;
                                    n2065 = phi_2008_2065;
                                    n2066 = phi_2008_2066;
                                    n2067 = phi_2008_2067;
                                    n2068 = phi_2008_2068;
                                    n2069 = phi_2008_2069;
                                    n2070 = phi_2008_2070;
                                    n2071 = phi_2008_2071;
                                    n2072 = phi_2008_2072;
                                    n2073 = phi_2008_2073;
                                    n2074 = phi_2008_2074;
                                    n2075 = phi_2008_2075;
                                    n2076 = phi_2008_2076;
                                    n2077 = phi_2008_2077;
                                    n2078 = phi_2008_2078;
                                    n2079 = phi_2008_2079;
                                    n2080 = phi_2008_2080;
                                    n2081 = phi_2008_2081;
                                    n2082 = phi_2008_2082;
                                    n2083 = phi_2008_2083;
                                    n2084 = phi_2008_2084;
                                }
                            }
                        }
                    }
                }
                // Native block 2055; source line 2679.
                n2085 = select(n468, asfloat(0xbf800000u), n459);
                n2086 = max(n2085, n1086);
                precise float phi_2055_2088 = n2056;
                precise float phi_2055_2089 = n2057;
                precise float phi_2055_2090 = n2058;
                precise float phi_2055_2091 = n2059;
                precise float phi_2055_2092 = n2060;
                precise float phi_2055_2093 = n2061;
                precise float phi_2055_2094 = n2062;
                precise float phi_2055_2095 = n2063;
                precise float phi_2055_2096 = n2064;
                precise float phi_2055_2097 = n2065;
                precise float phi_2055_2098 = n2066;
                precise float phi_2055_2099 = n2067;
                precise float phi_2055_2100 = n2068;
                precise float phi_2055_2101 = n2069;
                precise float phi_2055_2102 = n2070;
                precise float phi_2055_2103 = n2071;
                precise float phi_2055_2104 = n2072;
                precise float phi_2055_2105 = n2073;
                precise float phi_2055_2106 = n2074;
                precise float phi_2055_2107 = n2075;
                precise float phi_2055_2108 = n2076;
                precise float phi_2055_2109 = n2077;
                precise float phi_2055_2110 = n2078;
                precise float phi_2055_2111 = n2079;
                precise float phi_2055_2112 = n2080;
                precise float phi_2055_2113 = n2081;
                precise float phi_2055_2114 = n2082;
                precise float phi_2055_2115 = n2083;
                precise float phi_2055_2116 = n2084;
                precise float phi_2055_2117 = n2086;
                n2088 = phi_2055_2088;
                n2089 = phi_2055_2089;
                n2090 = phi_2055_2090;
                n2091 = phi_2055_2091;
                n2092 = phi_2055_2092;
                n2093 = phi_2055_2093;
                n2094 = phi_2055_2094;
                n2095 = phi_2055_2095;
                n2096 = phi_2055_2096;
                n2097 = phi_2055_2097;
                n2098 = phi_2055_2098;
                n2099 = phi_2055_2099;
                n2100 = phi_2055_2100;
                n2101 = phi_2055_2101;
                n2102 = phi_2055_2102;
                n2103 = phi_2055_2103;
                n2104 = phi_2055_2104;
                n2105 = phi_2055_2105;
                n2106 = phi_2055_2106;
                n2107 = phi_2055_2107;
                n2108 = phi_2055_2108;
                n2109 = phi_2055_2109;
                n2110 = phi_2055_2110;
                n2111 = phi_2055_2111;
                n2112 = phi_2055_2112;
                n2113 = phi_2055_2113;
                n2114 = phi_2055_2114;
                n2115 = phi_2055_2115;
                n2116 = phi_2055_2116;
                n2117 = phi_2055_2117;
            } else {
                precise float phi_1084_2088 = n430;
                precise float phi_1084_2089 = n431;
                precise float phi_1084_2090 = n432;
                precise float phi_1084_2091 = n433;
                precise float phi_1084_2092 = n434;
                precise float phi_1084_2093 = n435;
                precise float phi_1084_2094 = n436;
                precise float phi_1084_2095 = n437;
                precise float phi_1084_2096 = n438;
                precise float phi_1084_2097 = n439;
                precise float phi_1084_2098 = n440;
                precise float phi_1084_2099 = n441;
                precise float phi_1084_2100 = n442;
                precise float phi_1084_2101 = n443;
                precise float phi_1084_2102 = n444;
                precise float phi_1084_2103 = n445;
                precise float phi_1084_2104 = n446;
                precise float phi_1084_2105 = n447;
                precise float phi_1084_2106 = n448;
                precise float phi_1084_2107 = n449;
                precise float phi_1084_2108 = n450;
                precise float phi_1084_2109 = n451;
                precise float phi_1084_2110 = n452;
                precise float phi_1084_2111 = n453;
                precise float phi_1084_2112 = n454;
                precise float phi_1084_2113 = n455;
                precise float phi_1084_2114 = n456;
                precise float phi_1084_2115 = n457;
                precise float phi_1084_2116 = n458;
                precise float phi_1084_2117 = n459;
                n2088 = phi_1084_2088;
                n2089 = phi_1084_2089;
                n2090 = phi_1084_2090;
                n2091 = phi_1084_2091;
                n2092 = phi_1084_2092;
                n2093 = phi_1084_2093;
                n2094 = phi_1084_2094;
                n2095 = phi_1084_2095;
                n2096 = phi_1084_2096;
                n2097 = phi_1084_2097;
                n2098 = phi_1084_2098;
                n2099 = phi_1084_2099;
                n2100 = phi_1084_2100;
                n2101 = phi_1084_2101;
                n2102 = phi_1084_2102;
                n2103 = phi_1084_2103;
                n2104 = phi_1084_2104;
                n2105 = phi_1084_2105;
                n2106 = phi_1084_2106;
                n2107 = phi_1084_2107;
                n2108 = phi_1084_2108;
                n2109 = phi_1084_2109;
                n2110 = phi_1084_2110;
                n2111 = phi_1084_2111;
                n2112 = phi_1084_2112;
                n2113 = phi_1084_2113;
                n2114 = phi_1084_2114;
                n2115 = phi_1084_2115;
                n2116 = phi_1084_2116;
                n2117 = phi_1084_2117;
            }
        }
    }

 return qcm_5f32_layer_checked(qcm_5f32_layer_state_make(float2(n2088, n2089),float3(n2090, n2091, n2092),float3(n2093, n2094, n2095),float3(n2096, n2097, n2098),float3(n2099, n2100, n2101),float3(n2102, n2103, n2104),n2105,n2106,n2107,n2108,n2109,n2110,n2111,n2112,n2113,n2114,n2115,n2116,n2117,previous.valid));
}

qcm_5f32_layer_raw_record qcm_5f32_layer_raw(uint k) {
 switch (k) {
 case 0u:{uint4 raw_words[10] = {params.constant_registers[85], params.constant_registers[86], params.constant_registers[87], params.constant_registers[88], params.constant_registers[89], params.constant_registers[90], params.constant_registers[91], params.constant_registers[92], params.constant_registers[93], params.constant_registers[95]}; return qcm_5f32_layer_raw_record_make(raw_words);}
 case 1u:{uint4 raw_words[10] = {params.constant_registers[96], params.constant_registers[97], params.constant_registers[98], params.constant_registers[99], params.constant_registers[100], params.constant_registers[101], params.constant_registers[102], params.constant_registers[103], params.constant_registers[104], params.constant_registers[106]}; return qcm_5f32_layer_raw_record_make(raw_words);}
 case 2u:{uint4 raw_words[10] = {params.constant_registers[107], params.constant_registers[108], params.constant_registers[109], params.constant_registers[110], params.constant_registers[111], params.constant_registers[112], params.constant_registers[113], params.constant_registers[114], params.constant_registers[115], params.constant_registers[117]}; return qcm_5f32_layer_raw_record_make(raw_words);}
 case 3u:{uint4 raw_words[10] = {params.constant_registers[118], params.constant_registers[119], params.constant_registers[120], params.constant_registers[121], params.constant_registers[122], params.constant_registers[123], params.constant_registers[124], params.constant_registers[125], params.constant_registers[126], params.constant_registers[128]}; return qcm_5f32_layer_raw_record_make(raw_words);}
 default:{uint4 raw_words[10] = {(uint4)0, (uint4)0, (uint4)0, (uint4)0, (uint4)0, (uint4)0, (uint4)0, (uint4)0, (uint4)0, (uint4)0}; return qcm_5f32_layer_raw_record_make(raw_words);}
 }
}
uint4 qcm_5f32_layer_roles(uint k) {
 switch (k) {
 case 0u:{return params.l0_native_roles;}
 case 1u:{return params.l1_native_roles;}
 case 2u:{return params.l2_native_roles;}
 case 3u:{return params.l3_native_roles;}
 default:{return ((uint4)(0xffffffffu));}
 }
}
uint qcm_5f32_layer_index(uint4 roles, uint role) {if (role==8u) {return roles.y&15u;}return (roles.x>>(4u*role))&15u;}
float2 qcm_5f32_layer_uv(float2 primary, qcm_5f32_layer_raw_record r, float clock) {
 // Supported bridge: static atlas1x1; entity/instance/parallax UV paths are
 // rejected by the native capability predicate. All consumed packed fields
 // are current record values, not captured tuples.
 precise float2 centered = (primary-((float2)(0.5)))*float2(f16tof32((r.words[4].w) & 65535u), f16tof32((r.words[4].w) >> 16u))+((float2)(0.5));
 precise float2 scale = float2(float2(f16tof32(((r.words[0].z<<4u)&0x7ff0u) & 65535u), f16tof32(((r.words[0].z<<4u)&0x7ff0u) >> 16u)).x, float2(f16tof32(((r.words[0].z>>7u)&0x7ff0u) & 65535u), f16tof32(((r.words[0].z>>7u)&0x7ff0u) >> 16u)).x);
 precise float angle = float2(f16tof32(((r.words[0].z>>22u)<<5u) & 65535u), f16tof32(((r.words[0].z>>22u)<<5u) >> 16u)).x+frac(clock*float2(f16tof32((r.words[4].y) & 65535u), f16tof32((r.words[4].y) >> 16u)).y)*asfloat(0x40c90fdbu);
 precise float2 q = centered*scale;precise float sn = sin(angle);precise float cs = cos(angle);
 return float2(cs*q.x-sn*q.y, sn*q.x+cs*q.y)+float2(f16tof32((r.words[0].w) & 65535u), f16tof32((r.words[0].w) >> 16u))+frac(clock*float2(f16tof32((r.words[4].z) & 65535u), f16tof32((r.words[4].z) >> 16u)));
}
qcm_5f32_layer_state qcm_5f32_layer_run(Surface s, bool initial_valid, float dynamic_fade) {
 qcm_5f32_layer_state state = qcm_5f32_layer_empty(initial_valid);
 if (!state.valid||params.layer_count<1u||params.layer_count>4u||!qcm_5f32_layer_finite(dynamic_fade)
  ||!all(params.reference_cb30==params.reference_cb30)||!all(params.reference_cb4==params.reference_cb4)
  ||any(abs(params.reference_cb30)>((float4)(asfloat(0x7f7fffffu))))||any(abs(params.reference_cb4)>((float4)(asfloat(0x7f7fffffu))))
  ||params.reference_scene_emission>1u) {return qcm_5f32_layer_empty(false);}
 for(uint k = 0u;k<params.layer_count;k++) {
  qcm_5f32_layer_raw_record raw = qcm_5f32_layer_raw(k);uint flags = raw.words[0].x;uint exec = raw.words[0].y;
  uint4 roles = qcm_5f32_layer_roles(k);qcm_5f32_layer_input i = (qcm_5f32_layer_input)0;
  i.raw=raw;i.base=qcm_5f32_layer_raw(0u);i.p_c8=params.constant_registers[8];i.p_c11=params.constant_registers[11];i.p_c12=params.constant_registers[12];i.p_c13=params.constant_registers[13];
  i.p_c14=params.constant_registers[14];i.p_c15=params.constant_registers[15];i.p_c16=params.constant_registers[16];i.p_c36=params.constant_registers[36];i.p_c83=params.constant_registers[83];
  i.color=s.color;i.frame=float4(1.0, 0.0, 0.0, 1.0);if ((flags&2097152u)!=0u) {i.frame=s.normal_transforms[0];}
  i.scene30=params.reference_cb30;i.scene4=params.reference_cb4;
  // Native %426 uses reconstructed pixel position and native frame matrices.
  // This explicitly selected preview supplies renderer geometry instead.
  i.view_dot_normal=dot(s.view_dir,s.raw_world_normal*select(s.front_facing, 1.0, -1.0));
  // Native %251 derives from SceneCB24.x, a screen image and SceneCB348.x.
  // This is a named preview cut, never a recovered instance/material field.
  i.scene_emission_select=params.reference_scene_emission!=0u;i.dynamic_fade=dynamic_fade;
  uint gate = qcm_5f32_layer_index(roles,8u);
  // Original eager T81 is evaluated for every declared layer before EXEC13.
  if (!qcm_bank15_resident(gate)) {return qcm_5f32_layer_empty(false);}
  i.t81=qcm_bank15_level(gate,s.uv,0.0);
  if (!qcm_5f32_layer_unorm(i.t81)) {return qcm_5f32_layer_empty(false);}
  if ((exec&8192u)==0u) {continue;}
  precise float2 selected = s.uv;if ((flags&2097152u)!=0u) {selected=s.uv_layers[1];}
  precise float2 uv = qcm_5f32_layer_uv(selected,raw,params.clock);
  if (!all(uv==uv)||any(abs(uv)>((float2)(asfloat(0x7f7fffffu))))) {return qcm_5f32_layer_empty(false);}
  if ((flags&2048u)!=0u) {
   uint slot = qcm_5f32_layer_index(roles,4u);if (!qcm_bank15_resident(slot)) {return qcm_5f32_layer_empty(false);}
   precise float4 height = qcm_bank15_level(slot,uv,0.0);if (k==0u) {i.base_height=height;}else{i.t75=height;}
  }
  if ((flags&1024u)!=0u&&(k!=0u||(flags&2048u)!=0u)) {
   uint slot = qcm_5f32_layer_index(roles,3u);if (!qcm_bank15_resident(slot)) {return qcm_5f32_layer_empty(false);}
   precise float4 mask = qcm_bank15_level(slot,uv,0.0);if (k==0u) {i.base_mask=mask;}else{i.t74=mask;}
  }
  if (!qcm_5f32_layer_unorm(i.t75)||!qcm_5f32_layer_unorm(i.t74)||!qcm_5f32_layer_unorm(i.base_height)||!qcm_5f32_layer_unorm(i.base_mask)) {return qcm_5f32_layer_empty(false);}
  qcm_5f32_layer_weight weight = qcm_5f32_layer_weight_cut(i,state,k);if (!weight.valid) {return qcm_5f32_layer_empty(false);}
  if (k!=0u&&weight.value<asfloat(0x3b808081u)) {continue;}

  if ((flags&128u)!=0u) {uint slot = qcm_5f32_layer_index(roles,0u);if (!qcm_bank15_resident(slot)) {return qcm_5f32_layer_empty(false);}i.t71=qcm_bank15_level(slot,uv,0.0);}
  if ((flags&256u)!=0u) {uint slot = qcm_5f32_layer_index(roles,1u);if (!qcm_bank15_resident(slot)) {return qcm_5f32_layer_empty(false);}i.t72=qcm_bank15_level(slot,uv,0.0);}
  if ((flags&512u)!=0u) {uint slot = qcm_5f32_layer_index(roles,2u);if (!qcm_bank15_resident(slot)) {return qcm_5f32_layer_empty(false);}i.t73=qcm_bank15_level(slot,uv,0.0);}
  if ((flags&4096u)!=0u) {uint slot = qcm_5f32_layer_index(roles,5u);if (!qcm_bank15_resident(slot)) {return qcm_5f32_layer_empty(false);}i.t76=qcm_bank15_level(slot,uv,0.0);}
  if ((flags&8192u)!=0u) {uint slot = qcm_5f32_layer_index(roles,6u);if (!qcm_bank15_resident(slot)) {return qcm_5f32_layer_empty(false);}i.t77=qcm_bank15_level(slot,uv,0.0);}
  if ((flags&475136u)!=0u) {uint slot = qcm_5f32_layer_index(roles,7u);if (!qcm_bank15_resident(slot)) {return qcm_5f32_layer_empty(false);}i.t78=qcm_bank15_level(slot,uv,0.0);}
  if (!qcm_5f32_layer_unorm(i.t71)||!qcm_5f32_layer_unorm(i.t72)||!qcm_5f32_layer_unorm(i.t73)||!qcm_5f32_layer_unorm(i.t76)||!qcm_5f32_layer_unorm(i.t77)||!qcm_5f32_layer_unorm(i.t78)) {return qcm_5f32_layer_empty(false);}
  state=qcm_5f32_layer_advance(i,state,k,weight);if (!state.valid) {return state;}
 }
 return state;
}