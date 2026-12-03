// Complete value records and forward-used function declarations.
struct qcm_69ec_raw { uint4 w[10]; };
struct qcm_69ec_local { float v[24]; float height; uint profile; float eager_gate; };
struct qcm_69ec_buckets { float3 diffuse; float3 specular; };
struct qcm_69ec_qframe { float3 normal; float3 tangent; float handedness; };
qcm_69ec_raw qcm_69ec_raw_make(uint4 w[10]);
qcm_69ec_local qcm_69ec_local_make(float v[24], float height, uint profile, float eager_gate);
qcm_69ec_buckets qcm_69ec_buckets_make(float3 diffuse, float3 specular);
float qcm_69ec_sat(float x);
float3 qcm_69ec_pack3(uint w);
float2 qcm_69ec_uv(float2 uv, qcm_69ec_raw r);
float3 qcm_69ec_rgb(qcm_69ec_local c);
float3 qcm_69ec_mfp(qcm_69ec_local c);
float3 qcm_69ec_latent(qcm_69ec_local c);
float3 qcm_69ec_diffuse(qcm_69ec_local c);
float3 qcm_69ec_f0(qcm_69ec_local c);
qcm_69ec_local qcm_69ec_prefix_post(qcm_69ec_local value, uint4 c8);
float3 qcm_69ec_merge(qcm_69ec_local c, qcm_69ec_buckets b);
float2 qcm_69ec_weight(qcm_69ec_raw r, float4 samples[7], float2 uv, float gate_weight);
qcm_69ec_local qcm_69ec_apply_layer(qcm_69ec_raw r, float4 samples[7], float2 uv, qcm_69ec_local prev, bool base, float blend_weight, float height_weight);
qcm_69ec_qframe qcm_69ec_qframe_make(float3 normal, float3 tangent, float handedness);
qcm_69ec_qframe qcm_69ec_qframe_decode(uint word);
// Own PS69ec original scalar lowering; native external descriptor/writer services are named finite references.

qcm_69ec_raw qcm_69ec_raw_make(uint4 w[10]) { qcm_69ec_raw result_struct = (qcm_69ec_raw)0; for(uint element=0u;element<10u;++element) result_struct.w[element] = w[element]; return result_struct; }

qcm_69ec_local qcm_69ec_local_make(float v[24], float height, uint profile, float eager_gate) { qcm_69ec_local result_struct = (qcm_69ec_local)0; for(uint element=0u;element<24u;++element) result_struct.v[element] = v[element]; result_struct.height = height; result_struct.profile = profile; result_struct.eager_gate = eager_gate; return result_struct; }

qcm_69ec_buckets qcm_69ec_buckets_make(float3 diffuse, float3 specular) { qcm_69ec_buckets result_struct = {diffuse, specular}; return result_struct; }
float qcm_69ec_sat(float x) { return clamp(x, 0.0, 1.0); }
float3 qcm_69ec_pack3(uint w) {
    return float3(float2(f16tof32(((w << 4u) & 0x7ff0u) & 65535u), f16tof32(((w << 4u) & 0x7ff0u) >> 16u)).x, float2(f16tof32(((w >> 7u) & 0x7ff0u) & 65535u), f16tof32(((w >> 7u) & 0x7ff0u) >> 16u)).x, float2(f16tof32(((w >> 22u) << 5u) & 65535u), f16tof32(((w >> 22u) << 5u) >> 16u)).x);
}
float2 qcm_69ec_uv(float2 uv, qcm_69ec_raw r) {
    // All admitted alternate/parallax/scale-bypass/clamp bits clear, tiles1,
    // angle/speed/offset/phase0, zoom1. Preserve unwrapped native scale.
    return uv * qcm_69ec_pack3(r.w[0].z).xy;
}
float3 qcm_69ec_rgb(qcm_69ec_local c) { return float3(c.v[2], c.v[3], c.v[4]); }
float3 qcm_69ec_mfp(qcm_69ec_local c) { return float3(c.v[8], c.v[9], c.v[10]); }
float3 qcm_69ec_latent(qcm_69ec_local c) { return float3(c.v[11], c.v[12], c.v[13]); }
float3 qcm_69ec_diffuse(qcm_69ec_local c) {
    precise float metal = qcm_69ec_sat(c.v[14] - asfloat(0x3dcccccdu)) * asfloat(0x3f8e38e4u);
    precise float complement = qcm_69ec_sat(1.0 - metal);
    return clamp(qcm_69ec_rgb(c) * complement, ((float3)(0.0)), ((float3)(1.0)));
}
float3 qcm_69ec_f0(qcm_69ec_local c) {
    precise float metal = qcm_69ec_sat(c.v[14] - asfloat(0x3dcccccdu)) * asfloat(0x3f8e38e4u);
    precise float baseline = min(c.v[14], asfloat(0x3dcccccdu));
    return clamp(qcm_69ec_rgb(c) * metal + ((float3)(baseline)), ((float3)(0.0)), ((float3)(1.0)));
}
qcm_69ec_local qcm_69ec_prefix_post(qcm_69ec_local value, uint4 c8) {
    qcm_69ec_local c = value;
    if ((c8.x & 131072u) != 0u) {
        precise float3 d = qcm_69ec_diffuse(c); precise float maximum = max(d.x,max(d.y,d.z));
        precise float inverse = 0.0; if (maximum > 0.0) { inverse = asfloat(2129859010u - asuint(maximum)); }
        c.v[8] = (d.x * c.v[8]) * inverse; c.v[9] = (d.y * c.v[9]) * inverse; c.v[10] = (d.z * c.v[10]) * inverse;
    }
    return c;
}
float3 qcm_69ec_merge(qcm_69ec_local c, qcm_69ec_buckets b) {
    precise float3 root = sqrt(max(qcm_69ec_diffuse(c), ((float3)(0.0))));
    precise float3 specular = min(root * b.specular, ((float3)(32255.0)));
    precise float3 diffuse = min(b.diffuse, ((float3)(32255.0)));
    return diffuse + root * specular + float3(c.v[5], c.v[6], c.v[7]);
}
float2 qcm_69ec_weight(qcm_69ec_raw r, float4 samples[7], float2 uv, float gate_weight) {
    uint s_2857 = (uint)0;
    bool s_2858 = (bool)0;
    float s_2859 = (float)0;
    float s_2860 = (float)0;
    uint s_2861 = (uint)0;
    bool s_2862 = (bool)0;
    uint s_2889 = (uint)0;
    uint s_2890 = (uint)0;
    float s_2895 = (float)0;
    uint s_2896 = (uint)0;
    bool s_2897 = (bool)0;
    float s_2899 = (float)0;
    bool s_2901 = (bool)0;
    uint s_2905 = (uint)0;
    bool s_2906 = (bool)0;
    float s_2907 = (float)0;
    float s_2908 = (float)0;
    float s_2910 = (float)0;
    uint s_2913 = (uint)0;
    uint s_2914 = (uint)0;
    uint s_2915 = (uint)0;
    float s_2916 = (float)0;
    uint s_2917 = (uint)0;
    uint s_2918 = (uint)0;
    float s_2919 = (float)0;
    float s_2920 = (float)0;
    float s_2921 = (float)0;
    uint s_2922 = (uint)0;
    float s_2923 = (float)0;
    float s_2924 = (float)0;
    float s_2925 = (float)0;
    float s_2926 = (float)0;
    uint s_2927 = (uint)0;
    float s_2928 = (float)0;
    uint s_2929 = (uint)0;
    float s_2930 = (float)0;
    float s_2931 = (float)0;
    float s_2932 = (float)0;
    float s_2933 = (float)0;
    uint s_2934 = (uint)0;
    float s_2935 = (float)0;
    float s_2936 = (float)0;
    float s_2937 = (float)0;
    float s_2938 = (float)0;
    float s_2939 = (float)0;
    float s_2940 = (float)0;
    float s_2941 = (float)0;
    float s_2942 = (float)0;
    float s_2943 = (float)0;
    uint s_2944 = (uint)0;
    uint s_2945 = (uint)0;
    float s_2946 = (float)0;
    float s_2947 = (float)0;
    float s_2948 = (float)0;
    float s_2950 = (float)0;
    uint s_2953 = (uint)0;
    uint s_2954 = (uint)0;
    float s_2955 = (float)0;
    bool s_2956 = (bool)0;
    uint s_2958 = (uint)0;
    float s_2959 = (float)0;
    bool s_2960 = (bool)0;
    float s_2961 = (float)0;
    float s_2962 = (float)0;
    float s_2963 = (float)0;
    float s_2964 = (float)0;
    float s_2965 = (float)0;
    uint s_2966 = (uint)0;
    float s_2967 = (float)0;
    float s_2968 = (float)0;
    float s_2969 = (float)0;
    float s_2970 = (float)0;
    float s_2971 = (float)0;
    float s_2972 = (float)0;
    float s_2973 = (float)0;
    float s_2974 = (float)0;
    uint s_2975 = (uint)0;
    uint s_2976 = (uint)0;
    float s_2977 = (float)0;
    float s_2978 = (float)0;
    float s_2979 = (float)0;
    float s_2981 = (float)0;
    float s_2982 = (float)0;
    uint s_2984 = (uint)0;
    uint s_2985 = (uint)0;
    bool s_2986 = (bool)0;
    float s_3013 = (float)0;
    uint s_3015 = (uint)0;
    uint s_3016 = (uint)0;
    bool s_3017 = (bool)0;
    bool s_3018 = (bool)0;
    float s_3019 = (float)0;
    float s_3020 = (float)0;
    float s_3021 = (float)0;
    float s_3022 = (float)0;
    float s_3024 = (float)0;
    float s_3025 = (float)0;
    uint s_3027 = (uint)0;
    uint s_3028 = (uint)0;
    bool s_3029 = (bool)0;
    float s_3030 = (float)0;
    uint block_id = 2856u; uint predecessor = 0u;
    for (uint step = 0u; step < 128u; step++) {
        switch (block_id) {
            case 2856u: {
                s_2857 = (r.w[0u][0u] & 268435456u);
                s_2858 = (s_2857 != 0u);
                s_2859 = (gate_weight * 1.0);
                s_2860 = select(s_2858, s_2859, gate_weight);
                s_2861 = (r.w[0u][0u] & 2048u);
                s_2862 = (s_2861 == 0u);
                predecessor = 2856u; block_id = select(s_2862, 2980u, 2863u);
                continue;
             break; }
            case 2863u: {
                predecessor = 2863u; block_id = 2884u;
                continue;
             break; }
            case 2884u: {
                s_2889 = r.w[0u][1u];
                s_2890 = (s_2889 & 64u);
                s_2895 = samples[6u][0u];
                s_2896 = (s_2889 & 65536u);
                s_2897 = (s_2896 == 0u);
                predecessor = 2884u; block_id = select(s_2897, 2900u, 2898u);
                continue;
             break; }
            case 2898u: {
                s_2899 = (s_2895 * s_2860);
                predecessor = 2898u; block_id = 2949u;
                continue;
             break; }
            case 2900u: {
                s_2901 = (s_2890 == 0u);
                predecessor = 2900u; block_id = select(s_2901, 2909u, 2902u);
                continue;
             break; }
            case 2902u: {
                s_2905 = r.w[5u][2u];
                s_2906 = (s_2905 != 0u);
                s_2907 = (1.0 - s_2895);
                s_2908 = select(s_2906, s_2907, s_2895);
                predecessor = 2902u; block_id = 2909u;
                continue;
             break; }
            case 2909u: {
                if (predecessor == 2900u) { s_2910 = s_2895; }
                else if (predecessor == 2902u) { s_2910 = s_2908; }
                s_2913 = r.w[1u][3u];
                s_2914 = (s_2913 << 4u);
                s_2915 = (s_2914 & 32752u);
                s_2916 = float2(f16tof32((s_2915) & 65535u), f16tof32((s_2915) >> 16u)).x;
                s_2917 = (s_2913 >> 7u);
                s_2918 = (s_2917 & 32752u);
                s_2919 = float2(f16tof32((s_2918) & 65535u), f16tof32((s_2918) >> 16u)).x;
                s_2920 = (1.0 - s_2860);
                s_2921 = max(s_2920, asfloat(0x33ff8cf1u));
                s_2922 = asuint(s_2860);
                s_2923 = float(asint(s_2922));
                s_2924 = (s_2923 + asfloat(0xce7dfc4au));
                s_2925 = (s_2919 * s_2924);
                s_2926 = (s_2925 + asfloat(0x4e7dfc4au));
                s_2927 = asuint(int(s_2926));
                s_2928 = asfloat(s_2927);
                s_2929 = asuint(s_2921);
                s_2930 = float(asint(s_2929));
                s_2931 = (s_2930 + asfloat(0xce7dfc4au));
                s_2932 = (s_2931 * s_2919);
                s_2933 = (s_2932 + asfloat(0x4e7dfc4au));
                s_2934 = asuint(int(s_2933));
                s_2935 = asfloat(s_2934);
                s_2936 = (s_2928 * s_2916);
                s_2937 = (s_2935 * s_2916);
                s_2938 = (s_2921 - s_2936);
                s_2939 = (s_2937 + s_2921);
                s_2940 = clamp(s_2938, 0.0, 1.0);
                s_2941 = clamp(s_2939, 0.0, 1.0);
                s_2942 = (s_2910 - s_2940);
                s_2943 = (s_2941 - s_2940);
                s_2944 = asuint(s_2943);
                s_2945 = (2129859010u - s_2944);
                s_2946 = asfloat(s_2945);
                s_2947 = (s_2946 * s_2942);
                s_2948 = clamp(s_2947, 0.0, 1.0);
                predecessor = 2909u; block_id = 2949u;
                continue;
            }
            case 2949u: {
                if (predecessor == 2898u) { s_2950 = s_2899; }
                else if (predecessor == 2909u) { s_2950 = s_2948; }
                s_2953 = r.w[6u][3u];
                s_2954 = (s_2953 & 65535u);
                s_2955 = float2(f16tof32((s_2954) & 65535u), f16tof32((s_2954) >> 16u)).x;
                s_2956 = (s_2955 != 0.0);
                predecessor = 2949u; block_id = select(s_2956, 2957u, 2980u);
                continue;
            }
            case 2957u: {
                s_2958 = (s_2953 >> 16u);
                s_2959 = float2(f16tof32((s_2958) & 65535u), f16tof32((s_2958) >> 16u)).x;
                s_2960 = (s_2955 < 0.0);
                s_2961 = (1.0 - s_2895);
                s_2962 = select(s_2960, s_2961, s_2895);
                s_2963 = abs(s_2955);
                s_2964 = (s_2959 * 8327808.0);
                s_2965 = (asfloat(0x4e7dfc4au) - s_2964);
                s_2966 = asuint(int(s_2965));
                s_2967 = asfloat(s_2966);
                s_2968 = (s_2963 * s_2967);
                s_2969 = (0.5 - s_2968);
                s_2970 = (s_2968 + 0.5);
                s_2971 = clamp(s_2969, 0.0, 1.0);
                s_2972 = clamp(s_2970, 0.0, 1.0);
                s_2973 = (s_2962 - s_2971);
                s_2974 = (s_2972 - s_2971);
                s_2975 = asuint(s_2974);
                s_2976 = (2129859010u - s_2975);
                s_2977 = asfloat(s_2976);
                s_2978 = (s_2977 * s_2973);
                s_2979 = clamp(s_2978, 0.0, 1.0);
                predecessor = 2957u; block_id = 2980u;
                continue;
             break; }
            case 2980u: {
                if (predecessor == 2957u) { s_2981 = s_2950; }
                else if (predecessor == 2856u) { s_2981 = s_2860; }
                else if (predecessor == 2949u) { s_2981 = s_2950; }
                if (predecessor == 2957u) { s_2982 = s_2979; }
                else if (predecessor == 2856u) { s_2982 = 0.5; }
                else if (predecessor == 2949u) { s_2982 = -1.0; }
                s_2984 = r.w[0u][0u];
                s_2985 = (s_2984 & 1024u);
                s_2986 = (s_2985 == 0u);
                predecessor = 2980u; block_id = select(s_2986, 3023u, 2987u);
                continue;
            }
            case 2987u: {
                predecessor = 2987u; block_id = 3008u;
                continue;
             break; }
            case 3008u: {
                s_3013 = samples[5u][0u];
                s_3015 = r.w[0u][0u];
                s_3016 = (s_3015 & 8388608u);
                s_3017 = (s_3016 != 0u);
                s_3018 = (s_3013 > asfloat(0x3f008081u));
                s_3019 = select(s_3018, 1.0, 0.0);
                s_3020 = select(s_3017, s_3019, s_3013);
                s_3021 = (s_3020 * s_2981);
                s_3022 = (s_3020 * s_2982);
                predecessor = 3008u; block_id = 3023u;
                continue;
             break; }
            case 3023u: {
                if (predecessor == 3008u) { s_3024 = s_3021; }
                else if (predecessor == 2980u) { s_3024 = s_2981; }
                if (predecessor == 3008u) { s_3025 = s_3022; }
                else if (predecessor == 2980u) { s_3025 = s_2982; }
                s_3027 = r.w[0u][0u];
                s_3028 = (s_3027 & 2048u);
                s_3029 = (s_3028 != 0u);
                s_3030 = select(s_3029, s_3025, -1.0);
                return float2(s_3024, s_3030);
            }
            default: { break;  break; }
        }
    }
    return float2(0.0, -1.0);
}

qcm_69ec_local qcm_69ec_apply_layer(qcm_69ec_raw r, float4 samples[7], float2 uv, qcm_69ec_local prev, bool base, float blend_weight, float height_weight) {
    uint s_3146 = (uint)0;
    uint s_3147 = (uint)0;
    bool s_3148 = (bool)0;
    uint s_3150 = (uint)0;
    uint s_3151 = (uint)0;
    bool s_3152 = (bool)0;
    uint s_3153 = (uint)0;
    bool s_3154 = (bool)0;
    bool s_3155 = (bool)0;
    uint s_3158 = (uint)0;
    uint s_3159 = (uint)0;
    float s_3160 = (float)0;
    float s_3161 = (float)0;
    uint s_3162 = (uint)0;
    uint s_3163 = (uint)0;
    float s_3164 = (float)0;
    float s_3165 = (float)0;
    uint s_3166 = (uint)0;
    uint s_3167 = (uint)0;
    float s_3168 = (float)0;
    float s_3169 = (float)0;
    uint s_3170 = (uint)0;
    float s_3171 = (float)0;
    uint s_3173 = (uint)0;
    uint s_3174 = (uint)0;
    float s_3175 = (float)0;
    float s_3176 = (float)0;
    uint s_3177 = (uint)0;
    uint s_3178 = (uint)0;
    float s_3179 = (float)0;
    float s_3180 = (float)0;
    uint s_3181 = (uint)0;
    uint s_3182 = (uint)0;
    float s_3183 = (float)0;
    float s_3184 = (float)0;
    uint s_3185 = (uint)0;
    float s_3186 = (float)0;
    uint s_3189 = (uint)0;
    uint s_3190 = (uint)0;
    float s_3191 = (float)0;
    uint s_3192 = (uint)0;
    float s_3193 = (float)0;
    uint s_3195 = (uint)0;
    uint s_3196 = (uint)0;
    float s_3197 = (float)0;
    uint s_3200 = (uint)0;
    uint s_3201 = (uint)0;
    float s_3202 = (float)0;
    uint s_3203 = (uint)0;
    uint s_3204 = (uint)0;
    float s_3205 = (float)0;
    uint s_3206 = (uint)0;
    bool s_3207 = (bool)0;
    uint s_3208 = (uint)0;
    bool s_3209 = (bool)0;
    uint s_3212 = (uint)0;
    uint s_3213 = (uint)0;
    uint s_3214 = (uint)0;
    float s_3215 = (float)0;
    uint s_3216 = (uint)0;
    bool s_3217 = (bool)0;
    uint s_3220 = (uint)0;
    uint s_3221 = (uint)0;
    bool s_3222 = (bool)0;
    uint s_3225 = (uint)0;
    uint s_3226 = (uint)0;
    float s_3227 = (float)0;
    uint s_3229 = (uint)0;
    uint s_3230 = (uint)0;
    float s_3231 = (float)0;
    uint s_3232 = (uint)0;
    float s_3233 = (float)0;
    uint s_3234 = (uint)0;
    bool s_3235 = (bool)0;
    uint s_3236 = (uint)0;
    bool s_3237 = (bool)0;
    uint s_3238 = (uint)0;
    bool s_3239 = (bool)0;
    uint s_3240 = (uint)0;
    bool s_3241 = (bool)0;
    uint s_3243 = (uint)0;
    uint s_3244 = (uint)0;
    bool s_3245 = (bool)0;
    uint s_3246 = (uint)0;
    uint s_3247 = (uint)0;
    float s_3248 = (float)0;
    uint s_3249 = (uint)0;
    float s_3250 = (float)0;
    float s_3251 = (float)0;
    uint s_3254 = (uint)0;
    uint s_3255 = (uint)0;
    uint s_3256 = (uint)0;
    float s_3257 = (float)0;
    uint s_3260 = (uint)0;
    uint s_3261 = (uint)0;
    float s_3262 = (float)0;
    uint s_3265 = (uint)0;
    uint s_3266 = (uint)0;
    float s_3267 = (float)0;
    float s_3268 = (float)0;
    uint s_3271 = (uint)0;
    uint s_3272 = (uint)0;
    uint s_3273 = (uint)0;
    float s_3274 = (float)0;
    uint s_3275 = (uint)0;
    uint s_3276 = (uint)0;
    float s_3277 = (float)0;
    uint s_3278 = (uint)0;
    uint s_3279 = (uint)0;
    float s_3280 = (float)0;
    float s_3403 = (float)0;
    float s_3404 = (float)0;
    float s_3405 = (float)0;
    float s_3406 = (float)0;
    float s_3408 = (float)0;
    float s_3409 = (float)0;
    float s_3410 = (float)0;
    float s_3411 = (float)0;
    float s_3414 = (float)0;
    float s_3416 = (float)0;
    uint s_3418 = (uint)0;
    float s_3419 = (float)0;
    uint s_3420 = (uint)0;
    uint s_3421 = (uint)0;
    float s_3422 = (float)0;
    float s_3423 = (float)0;
    float s_3424 = (float)0;
    float s_3425 = (float)0;
    uint s_3427 = (uint)0;
    uint s_3428 = (uint)0;
    uint s_3429 = (uint)0;
    float s_3430 = (float)0;
    float s_3431 = (float)0;
    float s_3432 = (float)0;
    float s_3433 = (float)0;
    float s_3434 = (float)0;
    float s_3435 = (float)0;
    uint s_3436 = (uint)0;
    uint s_3437 = (uint)0;
    uint s_3438 = (uint)0;
    float s_3439 = (float)0;
    float s_3440 = (float)0;
    float s_3441 = (float)0;
    float s_3442 = (float)0;
    float s_3443 = (float)0;
    float s_3444 = (float)0;
    uint s_3445 = (uint)0;
    uint s_3446 = (uint)0;
    uint s_3447 = (uint)0;
    float s_3448 = (float)0;
    float s_3449 = (float)0;
    float s_3450 = (float)0;
    float s_3451 = (float)0;
    float s_3452 = (float)0;
    float s_3453 = (float)0;
    float s_3454 = (float)0;
    float s_3455 = (float)0;
    float s_3456 = (float)0;
    float s_3457 = (float)0;
    float s_3458 = (float)0;
    float s_3459 = (float)0;
    float s_3460 = (float)0;
    float s_3461 = (float)0;
    float s_3462 = (float)0;
    float s_3463 = (float)0;
    float s_3464 = (float)0;
    float s_3465 = (float)0;
    float s_3466 = (float)0;
    float s_3467 = (float)0;
    float s_3468 = (float)0;
    float s_3469 = (float)0;
    float s_3470 = (float)0;
    float s_3471 = (float)0;
    float s_3472 = (float)0;
    float s_3473 = (float)0;
    float s_3474 = (float)0;
    float s_3475 = (float)0;
    float s_3476 = (float)0;
    float s_3477 = (float)0;
    float s_3478 = (float)0;
    float s_3479 = (float)0;
    float s_3480 = (float)0;
    float s_3481 = (float)0;
    float s_3482 = (float)0;
    float s_3483 = (float)0;
    float s_3484 = (float)0;
    float s_3487 = (float)0;
    float s_3488 = (float)0;
    float s_3489 = (float)0;
    float s_3490 = (float)0;
    float s_3491 = (float)0;
    float s_3492 = (float)0;
    float s_3493 = (float)0;
    float s_3494 = (float)0;
    float s_3495 = (float)0;
    float s_3496 = (float)0;
    float s_3497 = (float)0;
    float s_3498 = (float)0;
    float s_3499 = (float)0;
    float s_3500 = (float)0;
    float s_3501 = (float)0;
    float s_3502 = (float)0;
    float s_3503 = (float)0;
    float s_3504 = (float)0;
    float s_3505 = (float)0;
    float s_3506 = (float)0;
    float s_3507 = (float)0;
    float s_3508 = (float)0;
    float s_3509 = (float)0;
    float s_3510 = (float)0;
    float s_3511 = (float)0;
    float s_3512 = (float)0;
    float s_3513 = (float)0;
    float s_3514 = (float)0;
    float s_3515 = (float)0;
    float s_3516 = (float)0;
    float s_3517 = (float)0;
    float s_3518 = (float)0;
    float s_3519 = (float)0;
    float s_3521 = (float)0;
    float s_3522 = (float)0;
    float s_3523 = (float)0;
    float s_3524 = (float)0;
    float s_3525 = (float)0;
    float s_3526 = (float)0;
    float s_3527 = (float)0;
    float s_3528 = (float)0;
    float s_3529 = (float)0;
    float s_3530 = (float)0;
    float s_3531 = (float)0;
    float s_3532 = (float)0;
    float s_3533 = (float)0;
    float s_3534 = (float)0;
    float s_3535 = (float)0;
    float s_3537 = (float)0;
    float s_3538 = (float)0;
    float s_3539 = (float)0;
    float s_3540 = (float)0;
    float s_3541 = (float)0;
    float s_3542 = (float)0;
    float s_3543 = (float)0;
    float s_3544 = (float)0;
    float s_3545 = (float)0;
    float s_3548 = (float)0;
    float s_3549 = (float)0;
    float s_3550 = (float)0;
    float s_3551 = (float)0;
    float s_3552 = (float)0;
    float s_3553 = (float)0;
    float s_3556 = (float)0;
    float s_3557 = (float)0;
    float s_3558 = (float)0;
    float s_3559 = (float)0;
    float s_3561 = (float)0;
    float s_3562 = (float)0;
    float s_3563 = (float)0;
    float s_3564 = (float)0;
    float s_3565 = (float)0;
    float s_3566 = (float)0;
    float s_3567 = (float)0;
    float s_3568 = (float)0;
    float s_3569 = (float)0;
    float s_3571 = (float)0;
    float s_3572 = (float)0;
    float s_3573 = (float)0;
    float s_3576 = (float)0;
    float s_3577 = (float)0;
    float s_3578 = (float)0;
    float s_3579 = (float)0;
    uint s_3580 = (uint)0;
    float s_3581 = (float)0;
    uint s_3582 = (uint)0;
    uint s_3583 = (uint)0;
    float s_3584 = (float)0;
    uint s_3585 = (uint)0;
    uint s_3586 = (uint)0;
    float s_3587 = (float)0;
    float s_3588 = (float)0;
    float s_3589 = (float)0;
    float s_3590 = (float)0;
    float s_3591 = (float)0;
    float s_3592 = (float)0;
    float s_3593 = (float)0;
    float s_3594 = (float)0;
    float s_3595 = (float)0;
    float s_3596 = (float)0;
    float s_3597 = (float)0;
    float s_3598 = (float)0;
    float s_3599 = (float)0;
    float s_3600 = (float)0;
    float s_3601 = (float)0;
    float s_3602 = (float)0;
    float s_3603 = (float)0;
    float s_3604 = (float)0;
    float s_3605 = (float)0;
    float s_3606 = (float)0;
    float s_3607 = (float)0;
    float s_3608 = (float)0;
    float s_3609 = (float)0;
    float s_3610 = (float)0;
    float s_3611 = (float)0;
    float s_3612 = (float)0;
    float s_3613 = (float)0;
    float s_3615 = (float)0;
    float s_3616 = (float)0;
    float s_3617 = (float)0;
    float s_3618 = (float)0;
    float s_3619 = (float)0;
    float s_3620 = (float)0;
    float s_3621 = (float)0;
    float s_3623 = (float)0;
    float s_3624 = (float)0;
    float s_3625 = (float)0;
    float s_3627 = (float)0;
    float s_3628 = (float)0;
    float s_3629 = (float)0;
    float s_3630 = (float)0;
    uint s_3631 = (uint)0;
    bool s_3632 = (bool)0;
    float s_3635 = (float)0;
    float s_3636 = (float)0;
    float s_3637 = (float)0;
    float s_3638 = (float)0;
    float s_3639 = (float)0;
    float s_3641 = (float)0;
    float s_3642 = (float)0;
    float s_3643 = (float)0;
    float s_3644 = (float)0;
    float s_3645 = (float)0;
    float s_3646 = (float)0;
    float s_3648 = (float)0;
    float s_3649 = (float)0;
    float s_3650 = (float)0;
    float s_3652 = (float)0;
    float s_3653 = (float)0;
    float s_3654 = (float)0;
    float s_3656 = (float)0;
    float s_3657 = (float)0;
    float s_3658 = (float)0;
    float s_3659 = (float)0;
    bool s_3660 = (bool)0;
    float s_3662 = (float)0;
    float s_3663 = (float)0;
    float s_3664 = (float)0;
    float s_3665 = (float)0;
    float s_3666 = (float)0;
    float s_3667 = (float)0;
    float s_3668 = (float)0;
    float s_3670 = (float)0;
    float s_3671 = (float)0;
    float s_3672 = (float)0;
    float s_3673 = (float)0;
    float s_3674 = (float)0;
    float s_3675 = (float)0;
    float s_3676 = (float)0;
    float s_3677 = (float)0;
    float s_3678 = (float)0;
    float s_3679 = (float)0;
    float s_3680 = (float)0;
    float s_3681 = (float)0;
    float s_3683 = (float)0;
    float s_3684 = (float)0;
    float s_3685 = (float)0;
    float s_3686 = (float)0;
    float s_3687 = (float)0;
    float s_3688 = (float)0;
    float s_3689 = (float)0;
    float s_3690 = (float)0;
    float s_3691 = (float)0;
    uint s_3693 = (uint)0;
    uint s_3694 = (uint)0;
    bool s_3695 = (bool)0;
    float s_3722 = (float)0;
    float s_3724 = (float)0;
    uint s_3726 = (uint)0;
    uint s_3727 = (uint)0;
    bool s_3728 = (bool)0;
    float s_3729 = (float)0;
    uint s_3732 = (uint)0;
    uint s_3734 = (uint)0;
    uint s_3735 = (uint)0;
    bool s_3736 = (bool)0;
    uint s_3737 = (uint)0;
    bool s_3738 = (bool)0;
    uint s_3739 = (uint)0;
    bool s_3740 = (bool)0;
    uint s_3741 = (uint)0;
    bool s_3742 = (bool)0;
    uint s_3743 = (uint)0;
    bool s_3744 = (bool)0;
    bool s_3745 = (bool)0;
    bool s_3746 = (bool)0;
    uint s_3747 = (uint)0;
    bool s_3748 = (bool)0;
    bool s_3749 = (bool)0;
    bool s_3750 = (bool)0;
    uint s_3751 = (uint)0;
    bool s_3752 = (bool)0;
    bool s_3753 = (bool)0;
    bool s_3754 = (bool)0;
    uint s_3755 = (uint)0;
    bool s_3756 = (bool)0;
    uint s_3757 = (uint)0;
    bool s_3758 = (bool)0;
    uint s_3759 = (uint)0;
    uint s_3760 = (uint)0;
    uint s_3761 = (uint)0;
    bool s_3763 = (bool)0;
    float s_3765 = (float)0;
    float s_3766 = (float)0;
    bool s_3767 = (bool)0;
    float s_3769 = (float)0;
    float s_3770 = (float)0;
    float s_3771 = (float)0;
    float s_3772 = (float)0;
    float s_3773 = (float)0;
    float s_3774 = (float)0;
    float s_3775 = (float)0;
    float s_3776 = (float)0;
    float s_3777 = (float)0;
    float s_3778 = (float)0;
    float s_3779 = (float)0;
    float s_3780 = (float)0;
    float s_3781 = (float)0;
    float s_3782 = (float)0;
    float s_3783 = (float)0;
    float s_3784 = (float)0;
    float s_3785 = (float)0;
    float s_3786 = (float)0;
    float s_3787 = (float)0;
    float s_3788 = (float)0;
    float s_3789 = (float)0;
    float s_3790 = (float)0;
    float s_3791 = (float)0;
    float s_3792 = (float)0;
    float s_3793 = (float)0;
    float s_3794 = (float)0;
    float s_3795 = (float)0;
    float s_3796 = (float)0;
    float s_3797 = (float)0;
    float s_3798 = (float)0;
    bool s_3800 = (bool)0;
    float s_3802 = (float)0;
    float s_3803 = (float)0;
    float s_3804 = (float)0;
    float s_3805 = (float)0;
    float s_3806 = (float)0;
    float s_3807 = (float)0;
    float s_3808 = (float)0;
    float s_3809 = (float)0;
    float s_3810 = (float)0;
    float s_3811 = (float)0;
    float s_3812 = (float)0;
    float s_3813 = (float)0;
    float s_3815 = (float)0;
    float s_3816 = (float)0;
    float s_3817 = (float)0;
    float s_3818 = (float)0;
    float s_3819 = (float)0;
    float s_3820 = (float)0;
    float s_3821 = (float)0;
    float s_3822 = (float)0;
    float s_3823 = (float)0;
    float s_3824 = (float)0;
    float s_3825 = (float)0;
    float s_3826 = (float)0;
    float s_3827 = (float)0;
    float s_3828 = (float)0;
    float s_3829 = (float)0;
    float s_3830 = (float)0;
    bool s_3832 = (bool)0;
    float s_3834 = (float)0;
    float s_3835 = (float)0;
    float s_3836 = (float)0;
    float s_3837 = (float)0;
    float s_3838 = (float)0;
    float s_3839 = (float)0;
    float s_3840 = (float)0;
    float s_3841 = (float)0;
    float s_3842 = (float)0;
    float s_3843 = (float)0;
    float s_3844 = (float)0;
    float s_3845 = (float)0;
    float s_3846 = (float)0;
    float s_3847 = (float)0;
    float s_3848 = (float)0;
    float s_3849 = (float)0;
    float s_3850 = (float)0;
    float s_3851 = (float)0;
    float s_3852 = (float)0;
    float s_3853 = (float)0;
    float s_3854 = (float)0;
    float s_3855 = (float)0;
    float s_3856 = (float)0;
    float s_3857 = (float)0;
    float s_3858 = (float)0;
    float s_3859 = (float)0;
    float s_3860 = (float)0;
    float s_3862 = (float)0;
    float s_3863 = (float)0;
    float s_3864 = (float)0;
    float s_3865 = (float)0;
    float s_3866 = (float)0;
    float s_3867 = (float)0;
    float s_3868 = (float)0;
    float s_3869 = (float)0;
    float s_3870 = (float)0;
    float s_3871 = (float)0;
    bool s_3872 = (bool)0;
    float s_3874 = (float)0;
    float s_3875 = (float)0;
    float s_3876 = (float)0;
    float s_3877 = (float)0;
    float s_3878 = (float)0;
    float s_3879 = (float)0;
    bool s_3880 = (bool)0;
    float s_3882 = (float)0;
    float s_3883 = (float)0;
    float s_3884 = (float)0;
    float s_3885 = (float)0;
    float s_3886 = (float)0;
    float s_3887 = (float)0;
    float s_3888 = (float)0;
    float s_3889 = (float)0;
    float s_3890 = (float)0;
    float s_3891 = (float)0;
    float s_3892 = (float)0;
    float s_3893 = (float)0;
    float s_3894 = (float)0;
    float s_3895 = (float)0;
    float s_3896 = (float)0;
    float s_3897 = (float)0;
    float s_3898 = (float)0;
    float s_3899 = (float)0;
    float s_3900 = (float)0;
    float s_3901 = (float)0;
    float s_3902 = (float)0;
    float s_3903 = (float)0;
    float s_3904 = (float)0;
    float s_3905 = (float)0;
    float s_3906 = (float)0;
    float s_3907 = (float)0;
    float s_3908 = (float)0;
    float s_3909 = (float)0;
    float s_3910 = (float)0;
    float s_3911 = (float)0;
    float s_3912 = (float)0;
    float s_3913 = (float)0;
    float s_3914 = (float)0;
    float s_3915 = (float)0;
    float s_3916 = (float)0;
    float s_3917 = (float)0;
    float s_3918 = (float)0;
    float s_3919 = (float)0;
    float s_3920 = (float)0;
    bool s_3922 = (bool)0;
    float s_3924 = (float)0;
    float s_3925 = (float)0;
    float s_3926 = (float)0;
    float s_3927 = (float)0;
    float s_3928 = (float)0;
    float s_3929 = (float)0;
    float s_3930 = (float)0;
    float s_3931 = (float)0;
    float s_3932 = (float)0;
    float s_3933 = (float)0;
    float s_3934 = (float)0;
    float s_3935 = (float)0;
    float s_3936 = (float)0;
    float s_3937 = (float)0;
    float s_3938 = (float)0;
    float s_3939 = (float)0;
    float s_3940 = (float)0;
    float s_3941 = (float)0;
    float s_3942 = (float)0;
    float s_3943 = (float)0;
    float s_3944 = (float)0;
    float s_3945 = (float)0;
    float s_3946 = (float)0;
    float s_3947 = (float)0;
    float s_3948 = (float)0;
    float s_3949 = (float)0;
    float s_3950 = (float)0;
    float s_3951 = (float)0;
    float s_3952 = (float)0;
    float s_3953 = (float)0;
    float s_3954 = (float)0;
    float s_3955 = (float)0;
    float s_3956 = (float)0;
    float s_3957 = (float)0;
    float s_3958 = (float)0;
    float s_3959 = (float)0;
    float s_3960 = (float)0;
    float s_3961 = (float)0;
    float s_3962 = (float)0;
    float s_3963 = (float)0;
    float s_3964 = (float)0;
    float s_3965 = (float)0;
    float s_3966 = (float)0;
    float s_3967 = (float)0;
    float s_3968 = (float)0;
    float s_3969 = (float)0;
    float s_3970 = (float)0;
    float s_3971 = (float)0;
    float s_3972 = (float)0;
    bool s_3974 = (bool)0;
    float s_3976 = (float)0;
    float s_3977 = (float)0;
    float s_3978 = (float)0;
    float s_3979 = (float)0;
    float s_3980 = (float)0;
    float s_3981 = (float)0;
    float s_3982 = (float)0;
    float s_3983 = (float)0;
    float s_3984 = (float)0;
    float s_3985 = (float)0;
    float s_3986 = (float)0;
    float s_3987 = (float)0;
    float s_3988 = (float)0;
    float s_3989 = (float)0;
    float s_3990 = (float)0;
    float s_3991 = (float)0;
    float s_3992 = (float)0;
    float s_3993 = (float)0;
    float s_3994 = (float)0;
    float s_3995 = (float)0;
    float s_3996 = (float)0;
    float s_3997 = (float)0;
    float s_3998 = (float)0;
    float s_3999 = (float)0;
    float s_4000 = (float)0;
    float s_4001 = (float)0;
    float s_4002 = (float)0;
    float s_4003 = (float)0;
    float s_4004 = (float)0;
    float s_4005 = (float)0;
    float s_4007 = (float)0;
    float s_4008 = (float)0;
    float s_4009 = (float)0;
    float s_4010 = (float)0;
    float s_4011 = (float)0;
    float s_4012 = (float)0;
    float s_4013 = (float)0;
    float s_4014 = (float)0;
    float s_4015 = (float)0;
    float s_4016 = (float)0;
    float s_4017 = (float)0;
    float s_4018 = (float)0;
    float s_4019 = (float)0;
    float s_4020 = (float)0;
    float s_4021 = (float)0;
    float s_4022 = (float)0;
    float s_4023 = (float)0;
    float s_4024 = (float)0;
    float s_4025 = (float)0;
    float s_4026 = (float)0;
    float s_4027 = (float)0;
    float s_4028 = (float)0;
    float s_4029 = (float)0;
    float s_4030 = (float)0;
    float s_4031 = (float)0;
    float s_4032 = (float)0;
    bool s_4033 = (bool)0;
    uint s_4034 = (uint)0;
    uint block_id = 3144u; uint predecessor = 0u;
    for (uint step = 0u; step < 128u; step++) {
        switch (block_id) {
            case 3144u: {
                s_3146 = r.w[0u][0u];
                s_3147 = (s_3146 & 128u);
                s_3148 = (s_3147 != 0u);
                s_3150 = r.w[1u][0u];
                s_3151 = (s_3146 & 4096u);
                s_3152 = (s_3151 == 0u);
                s_3153 = (s_3146 & 536870912u);
                s_3154 = (s_3153 == 0u);
                s_3155 = (asint(s_3146) < asint(0u));
                s_3158 = r.w[3u][1u];
                s_3159 = (s_3158 & 255u);
                s_3160 = float(s_3159);
                s_3161 = (s_3160 * asfloat(0x3b808081u));
                s_3162 = (s_3158 >> 8u);
                s_3163 = (s_3162 & 255u);
                s_3164 = float(s_3163);
                s_3165 = (s_3164 * asfloat(0x3b808081u));
                s_3166 = (s_3158 >> 16u);
                s_3167 = (s_3166 & 255u);
                s_3168 = float(s_3167);
                s_3169 = (s_3168 * asfloat(0x3b808081u));
                s_3170 = (s_3158 >> 24u);
                s_3171 = float(s_3170);
                s_3173 = r.w[3u][0u];
                s_3174 = (s_3173 & 255u);
                s_3175 = float(s_3174);
                s_3176 = (s_3175 * asfloat(0x3b808081u));
                s_3177 = (s_3173 >> 8u);
                s_3178 = (s_3177 & 255u);
                s_3179 = float(s_3178);
                s_3180 = (s_3179 * asfloat(0x3b808081u));
                s_3181 = (s_3173 >> 16u);
                s_3182 = (s_3181 & 255u);
                s_3183 = float(s_3182);
                s_3184 = (s_3183 * asfloat(0x3b808081u));
                s_3185 = (s_3173 >> 24u);
                s_3186 = float(s_3185);
                s_3189 = r.w[3u][2u];
                s_3190 = (s_3189 & 65535u);
                s_3191 = float2(f16tof32((s_3190) & 65535u), f16tof32((s_3190) >> 16u)).x;
                s_3192 = (s_3189 >> 16u);
                s_3193 = float2(f16tof32((s_3192) & 65535u), f16tof32((s_3192) >> 16u)).x;
                s_3195 = r.w[3u][3u];
                s_3196 = (s_3195 & 65535u);
                s_3197 = float2(f16tof32((s_3196) & 65535u), f16tof32((s_3196) >> 16u)).x;
                s_3200 = r.w[1u][2u];
                s_3201 = (s_3200 & 255u);
                s_3202 = float(s_3201);
                s_3203 = (s_3200 >> 8u);
                s_3204 = (s_3203 & 255u);
                s_3205 = float(s_3204);
                s_3206 = (s_3146 & 512u);
                s_3207 = (s_3206 == 0u);
                s_3208 = (s_3146 & 1048576u);
                s_3209 = (s_3208 == 0u);
                s_3212 = r.w[2u][2u];
                s_3213 = (s_3212 >> 22u);
                s_3214 = (s_3213 << 5u);
                s_3215 = float2(f16tof32((s_3214) & 65535u), f16tof32((s_3214) >> 16u)).x;
                s_3216 = (s_3146 & 256u);
                s_3217 = (s_3216 == 0u);
                s_3220 = r.w[1u][1u];
                s_3221 = (s_3146 & 1073741824u);
                s_3222 = (s_3221 == 0u);
                s_3225 = r.w[4u][0u];
                s_3226 = (s_3225 >> 16u);
                s_3227 = float2(f16tof32((s_3226) & 65535u), f16tof32((s_3226) >> 16u)).x;
                s_3229 = r.w[4u][1u];
                s_3230 = (s_3229 & 65535u);
                s_3231 = float2(f16tof32((s_3230) & 65535u), f16tof32((s_3230) >> 16u)).x;
                s_3232 = (s_3225 & 65535u);
                s_3233 = float2(f16tof32((s_3232) & 65535u), f16tof32((s_3232) >> 16u)).x;
                s_3234 = (s_3146 & 65536u);
                s_3235 = (s_3234 == 0u);
                s_3236 = (s_3146 & 131072u);
                s_3237 = (s_3236 == 0u);
                s_3238 = (s_3146 & 262144u);
                s_3239 = (s_3238 != 0u);
                s_3240 = (s_3146 & 16777216u);
                s_3241 = (s_3240 != 0u);
                s_3243 = r.w[0u][1u];
                s_3244 = (s_3243 & 2097152u);
                s_3245 = (s_3244 != 0u);
                s_3246 = (s_3200 >> 16u);
                s_3247 = (s_3246 & 255u);
                s_3248 = float(s_3247);
                s_3249 = (s_3200 >> 24u);
                s_3250 = float(s_3249);
                s_3251 = (s_3250 * asfloat(0x3b808081u));
                s_3254 = r.w[1u][3u];
                s_3255 = (s_3254 >> 22u);
                s_3256 = (s_3255 << 5u);
                s_3257 = float2(f16tof32((s_3256) & 65535u), f16tof32((s_3256) >> 16u)).x;
                s_3260 = r.w[5u][3u];
                s_3261 = (s_3260 & 65535u);
                s_3262 = float2(f16tof32((s_3261) & 65535u), f16tof32((s_3261) >> 16u)).x;
                s_3265 = r.w[2u][0u];
                s_3266 = (s_3265 >> 24u);
                s_3267 = float(s_3266);
                s_3268 = (s_3267 * asfloat(0x3b808081u));
                s_3271 = r.w[8u][1u];
                s_3272 = (s_3271 << 4u);
                s_3273 = (s_3272 & 32752u);
                s_3274 = float2(f16tof32((s_3273) & 65535u), f16tof32((s_3273) >> 16u)).x;
                s_3275 = (s_3271 >> 7u);
                s_3276 = (s_3275 & 32752u);
                s_3277 = float2(f16tof32((s_3276) & 65535u), f16tof32((s_3276) >> 16u)).x;
                s_3278 = (s_3271 >> 22u);
                s_3279 = (s_3278 << 5u);
                s_3280 = float2(f16tof32((s_3279) & 65535u), f16tof32((s_3279) >> 16u)).x;
                predecessor = 3144u; block_id = 3301u;
                continue;
             break; }
            case 3301u: {
                predecessor = 3301u; block_id = 3325u;
                continue;
             break; }
            case 3325u: {
                predecessor = 3325u; block_id = 3349u;
                continue;
             break; }
            case 3349u: {
                predecessor = 3349u; block_id = 3373u;
                continue;
             break; }
            case 3373u: {
                predecessor = 3373u; block_id = 3397u;
                continue;
             break; }
            case 3397u: {
                predecessor = 3397u; block_id = select(s_3148, 3401u, 3407u);
                continue;
             break; }
            case 3401u: {
                s_3403 = samples[1u][0u];
                s_3404 = samples[1u][1u];
                s_3405 = samples[1u][2u];
                s_3406 = samples[1u][3u];
                predecessor = 3401u; block_id = 3407u;
                continue;
             break; }
            case 3407u: {
                if (predecessor == 3401u) { s_3408 = s_3403; }
                else if (predecessor == 3397u) { s_3408 = 0.0; }
                if (predecessor == 3401u) { s_3409 = s_3404; }
                else if (predecessor == 3397u) { s_3409 = 0.0; }
                if (predecessor == 3401u) { s_3410 = s_3405; }
                else if (predecessor == 3397u) { s_3410 = 0.0; }
                if (predecessor == 3401u) { s_3411 = s_3406; }
                else if (predecessor == 3397u) { s_3411 = 0.0; }
                predecessor = 3407u; block_id = select(s_3152, 3415u, 3412u);
                continue;
            }
            case 3412u: {
                s_3414 = 1.0;
                predecessor = 3412u; block_id = 3415u;
                continue;
             break; }
            case 3415u: {
                if (predecessor == 3412u) { s_3416 = s_3414; }
                else if (predecessor == 3407u) { s_3416 = 1.0; }
                predecessor = 3415u; block_id = select(s_3148, 3417u, 3536u);
                continue;
            }
            case 3417u: {
                s_3418 = (s_3150 & 255u);
                s_3419 = float(s_3418);
                s_3420 = (s_3150 >> 8u);
                s_3421 = (s_3420 & 255u);
                s_3422 = float(s_3421);
                s_3423 = (s_3411 * s_3419);
                s_3424 = (s_3423 + s_3422);
                s_3425 = (s_3424 * asfloat(0x3b808080u));
                predecessor = 3417u; block_id = select(s_3154, 3485u, 3426u);
                continue;
             break; }
            case 3426u: {
                s_3427 = asuint(s_3408);
                s_3428 = asuint(asint(s_3427) >> (1u & 31u));
                s_3429 = (1597463174u - s_3428);
                s_3430 = asfloat(s_3429);
                s_3431 = (s_3430 * s_3408);
                s_3432 = (s_3430 * 0.5);
                s_3433 = (s_3432 * s_3431);
                s_3434 = (1.5 - s_3433);
                s_3435 = (s_3434 * s_3431);
                s_3436 = asuint(s_3409);
                s_3437 = asuint(asint(s_3436) >> (1u & 31u));
                s_3438 = (1597463174u - s_3437);
                s_3439 = asfloat(s_3438);
                s_3440 = (s_3439 * s_3409);
                s_3441 = (s_3439 * 0.5);
                s_3442 = (s_3441 * s_3440);
                s_3443 = (1.5 - s_3442);
                s_3444 = (s_3443 * s_3440);
                s_3445 = asuint(s_3410);
                s_3446 = asuint(asint(s_3445) >> (1u & 31u));
                s_3447 = (1597463174u - s_3446);
                s_3448 = asfloat(s_3447);
                s_3449 = (s_3448 * s_3410);
                s_3450 = (s_3448 * 0.5);
                s_3451 = (s_3450 * s_3449);
                s_3452 = (1.5 - s_3451);
                s_3453 = (s_3452 * s_3449);
                s_3454 = (s_3435 - s_3161);
                s_3455 = (s_3444 - s_3165);
                s_3456 = (s_3453 - s_3169);
                s_3457 = (s_3454 * s_3191);
                s_3458 = (s_3455 * s_3193);
                s_3459 = (s_3456 * s_3197);
                s_3460 = (s_3457 + s_3176);
                s_3461 = (s_3458 + s_3180);
                s_3462 = (s_3459 + s_3184);
                s_3463 = clamp(s_3460, 0.0, 1.0);
                s_3464 = clamp(s_3461, 0.0, 1.0);
                s_3465 = clamp(s_3462, 0.0, 1.0);
                s_3466 = (s_3463 * s_3463);
                s_3467 = (s_3464 * s_3464);
                s_3468 = (s_3465 * s_3465);
                s_3469 = (s_3466 - s_3408);
                s_3470 = (s_3467 - s_3409);
                s_3471 = (s_3468 - s_3410);
                s_3472 = (s_3469 * s_3416);
                s_3473 = (s_3470 * s_3416);
                s_3474 = (s_3471 * s_3416);
                s_3475 = (s_3472 + s_3408);
                s_3476 = (s_3473 + s_3409);
                s_3477 = (s_3474 + s_3410);
                s_3478 = (s_3186 - s_3171);
                s_3479 = (s_3478 * asfloat(0x3b808081u));
                s_3480 = (s_3425 + s_3479);
                s_3481 = clamp(s_3480, 0.0, 1.0);
                s_3482 = (s_3481 - s_3425);
                s_3483 = (s_3482 * s_3416);
                s_3484 = (s_3483 + s_3425);
                predecessor = 3426u; block_id = 3536u;
                continue;
             break; }
            case 3485u: {
                predecessor = 3485u; block_id = select(s_3155, 3486u, 3520u);
                continue;
             break; }
            case 3486u: {
                s_3487 = sqrt((float((r.w[3u][0u] & 255u)) * asfloat(0x3b808081u)));
                s_3488 = sqrt((float(((r.w[3u][0u] >> 8u) & 255u)) * asfloat(0x3b808081u)));
                s_3489 = sqrt((float(((r.w[3u][0u] >> 16u) & 255u)) * asfloat(0x3b808081u)));
                s_3490 = (s_3487 + -0.5);
                s_3491 = (s_3488 + -0.5);
                s_3492 = (s_3489 + -0.5);
                s_3493 = (s_3490 * s_3416);
                s_3494 = (s_3491 * s_3416);
                s_3495 = (s_3492 * s_3416);
                s_3496 = (s_3493 + 0.5);
                s_3497 = (s_3494 + 0.5);
                s_3498 = (s_3495 + 0.5);
                s_3499 = sqrt(s_3408);
                s_3500 = sqrt(s_3409);
                s_3501 = sqrt(s_3410);
                s_3502 = (s_3496 * 2.0);
                s_3503 = (1.0 - s_3502);
                s_3504 = (s_3503 * s_3499);
                s_3505 = (s_3504 + s_3502);
                s_3506 = (s_3505 * s_3499);
                s_3507 = (s_3497 * 2.0);
                s_3508 = (1.0 - s_3507);
                s_3509 = (s_3508 * s_3500);
                s_3510 = (s_3509 + s_3507);
                s_3511 = (s_3510 * s_3500);
                s_3512 = (s_3498 * 2.0);
                s_3513 = (1.0 - s_3512);
                s_3514 = (s_3513 * s_3501);
                s_3515 = (s_3514 + s_3512);
                s_3516 = (s_3515 * s_3501);
                s_3517 = (s_3506 * s_3506);
                s_3518 = (s_3511 * s_3511);
                s_3519 = (s_3516 * s_3516);
                predecessor = 3486u; block_id = 3536u;
                continue;
             break; }
            case 3520u: {
                s_3521 = ((float((r.w[3u][0u] & 255u)) * asfloat(0x3b808081u)) * (float((r.w[3u][0u] & 255u)) * asfloat(0x3b808081u)));
                s_3522 = ((float(((r.w[3u][0u] >> 8u) & 255u)) * asfloat(0x3b808081u)) * (float(((r.w[3u][0u] >> 8u) & 255u)) * asfloat(0x3b808081u)));
                s_3523 = ((float(((r.w[3u][0u] >> 16u) & 255u)) * asfloat(0x3b808081u)) * (float(((r.w[3u][0u] >> 16u) & 255u)) * asfloat(0x3b808081u)));
                s_3524 = (s_3521 + -1.0);
                s_3525 = (s_3522 + -1.0);
                s_3526 = (s_3523 + -1.0);
                s_3527 = (s_3416 * s_3524);
                s_3528 = (s_3416 * s_3525);
                s_3529 = (s_3416 * s_3526);
                s_3530 = (s_3527 + 1.0);
                s_3531 = (s_3528 + 1.0);
                s_3532 = (s_3529 + 1.0);
                s_3533 = (s_3530 * s_3408);
                s_3534 = (s_3531 * s_3409);
                s_3535 = (s_3532 * s_3410);
                predecessor = 3520u; block_id = 3536u;
                continue;
             break; }
            case 3536u: {
                if (predecessor == 3426u) { s_3537 = s_3475; }
                else if (predecessor == 3486u) { s_3537 = s_3517; }
                else if (predecessor == 3520u) { s_3537 = s_3533; }
                else if (predecessor == 3415u) { s_3537 = 1.0; }
                if (predecessor == 3426u) { s_3538 = s_3476; }
                else if (predecessor == 3486u) { s_3538 = s_3518; }
                else if (predecessor == 3520u) { s_3538 = s_3534; }
                else if (predecessor == 3415u) { s_3538 = 1.0; }
                if (predecessor == 3426u) { s_3539 = s_3477; }
                else if (predecessor == 3486u) { s_3539 = s_3519; }
                else if (predecessor == 3520u) { s_3539 = s_3535; }
                else if (predecessor == 3415u) { s_3539 = 1.0; }
                if (predecessor == 3426u) { s_3540 = s_3484; }
                else if (predecessor == 3486u) { s_3540 = s_3425; }
                else if (predecessor == 3520u) { s_3540 = s_3425; }
                else if (predecessor == 3415u) { s_3540 = asfloat(0x3d11e05fu); }
                s_3541 = ((s_3537 * asfloat(0x3e59b3d0u)) + (s_3538 * asfloat(0x3f371759u)) + (s_3539 * asfloat(0x3d93dd98u)));
                s_3542 = (s_3541 * s_3205);
                s_3543 = (s_3542 + s_3202);
                s_3544 = (s_3543 * asfloat(0x3b808081u));
                s_3545 = clamp(s_3544, 0.0, 1.0);
                predecessor = 3536u; block_id = select(s_3207, 3570u, 3546u);
                continue;
            }
            case 3546u: {
                s_3548 = 1.0;
                s_3549 = 1.0;
                s_3550 = 1.0;
                s_3551 = ((1.0 * float2(f16tof32((((r.w[2u][1u] << 4u) & 32752u)) & 65535u), f16tof32((((r.w[2u][1u] << 4u) & 32752u)) >> 16u)).x) * s_3548);
                s_3552 = ((1.0 * float2(f16tof32((((r.w[2u][1u] >> 7u) & 32752u)) & 65535u), f16tof32((((r.w[2u][1u] >> 7u) & 32752u)) >> 16u)).x) * s_3549);
                s_3553 = ((1.0 * float2(f16tof32((((r.w[2u][1u] >> 22u) << 5u)) & 65535u), f16tof32((((r.w[2u][1u] >> 22u) << 5u)) >> 16u)).x) * s_3550);
                predecessor = 3546u; block_id = select(s_3209, 3560u, 3554u);
                continue;
             break; }
            case 3554u: {
                s_3556 = 1.0;
                s_3557 = (s_3556 * s_3551);
                s_3558 = (s_3556 * s_3552);
                s_3559 = (s_3556 * s_3553);
                predecessor = 3554u; block_id = 3560u;
                continue;
             break; }
            case 3560u: {
                if (predecessor == 3554u) { s_3561 = s_3557; }
                else if (predecessor == 3546u) { s_3561 = s_3551; }
                if (predecessor == 3554u) { s_3562 = s_3558; }
                else if (predecessor == 3546u) { s_3562 = s_3552; }
                if (predecessor == 3554u) { s_3563 = s_3559; }
                else if (predecessor == 3546u) { s_3563 = s_3553; }
                s_3564 = (s_3561 * s_3215);
                s_3565 = select(false, s_3564, s_3561);
                s_3566 = ((s_3565 * asfloat(0x3e59b3d0u)) + (s_3562 * asfloat(0x3f371759u)) + (s_3563 * asfloat(0x3d93dd98u)));
                s_3567 = select(false, 0.0, s_3561);
                s_3568 = select(false, s_3566, s_3562);
                s_3569 = select(false, 0.0, s_3563);
                predecessor = 3560u; block_id = 3570u;
                continue;
            }
            case 3570u: {
                if (predecessor == 3560u) { s_3571 = s_3567; }
                else if (predecessor == 3536u) { s_3571 = 0.0; }
                if (predecessor == 3560u) { s_3572 = s_3568; }
                else if (predecessor == 3536u) { s_3572 = 0.0; }
                if (predecessor == 3560u) { s_3573 = s_3569; }
                else if (predecessor == 3536u) { s_3573 = 0.0; }
                predecessor = 3570u; block_id = select(s_3217, 3626u, 3574u);
                continue;
            }
            case 3574u: {
                s_3576 = samples[2u][0u];
                s_3577 = samples[2u][1u];
                s_3578 = samples[2u][2u];
                s_3579 = samples[2u][3u];
                s_3580 = (s_3220 & 255u);
                s_3581 = float(s_3580);
                s_3582 = (s_3220 >> 8u);
                s_3583 = (s_3582 & 255u);
                s_3584 = float(s_3583);
                s_3585 = (s_3220 >> 16u);
                s_3586 = (s_3585 & 255u);
                s_3587 = float(s_3586);
                s_3588 = (s_3587 * asfloat(0x3b808080u));
                s_3589 = (s_3576 * s_3581);
                s_3590 = (s_3589 + s_3584);
                s_3591 = (s_3590 * asfloat(0x3b808080u));
                s_3592 = (s_3577 + -0.5);
                s_3593 = (s_3579 + -0.5);
                s_3594 = (s_3592 * s_3588);
                s_3595 = (s_3593 * s_3588);
                s_3596 = (s_3594 + 0.5);
                s_3597 = (s_3595 + 0.5);
                s_3598 = (s_3596 * 2.0);
                s_3599 = (s_3598 + -1.0);
                s_3600 = (s_3597 * 2.0);
                s_3601 = (s_3600 + -1.0);
                s_3602 = (s_3599 + s_3601);
                s_3603 = (s_3602 * 0.5);
                s_3604 = (s_3599 - s_3601);
                s_3605 = (s_3604 * 0.5);
                s_3606 = abs(s_3603);
                s_3607 = (1.0 - s_3606);
                s_3608 = abs(s_3605);
                s_3609 = (s_3607 - s_3608);
                s_3610 = ((s_3603 * s_3603) + (s_3605 * s_3605) + (s_3609 * s_3609));
                s_3611 = rsqrt(s_3610);
                s_3612 = (s_3603 * s_3611);
                s_3613 = (s_3605 * s_3611);
                predecessor = 3574u; block_id = select(s_3222, 3622u, 3614u);
                continue;
             break; }
            case 3614u: {
                s_3615 = (s_3591 - s_3227);
                s_3616 = (s_3615 * s_3233);
                s_3617 = (s_3616 + s_3231);
                s_3618 = clamp(s_3617, 0.0, 1.0);
                s_3619 = (s_3618 - s_3591);
                s_3620 = (s_3619 * s_3416);
                s_3621 = (s_3620 + s_3591);
                predecessor = 3614u; block_id = 3622u;
                continue;
             break; }
            case 3622u: {
                if (predecessor == 3614u) { s_3623 = s_3621; }
                else if (predecessor == 3574u) { s_3623 = s_3591; }
                s_3624 = ((s_3612 * select(((r.w[0u][0u] & 2097152u) != 0u), 1.0, 1.0)) + (s_3613 * select(((r.w[0u][0u] & 2097152u) != 0u), 0.0, 0.0)));
                s_3625 = ((s_3612 * select(((r.w[0u][0u] & 2097152u) != 0u), 0.0, 0.0)) + (s_3613 * select(((r.w[0u][0u] & 2097152u) != 0u), 1.0, 1.0)));
                predecessor = 3622u; block_id = 3626u;
                continue;
            }
            case 3626u: {
                if (predecessor == 3570u) { s_3627 = asfloat(0x3eb33333u); }
                else if (predecessor == 3622u) { s_3627 = s_3623; }
                if (predecessor == 3570u) { s_3628 = 0.0; }
                else if (predecessor == 3622u) { s_3628 = s_3624; }
                if (predecessor == 3570u) { s_3629 = 0.0; }
                else if (predecessor == 3622u) { s_3629 = s_3625; }
                if (predecessor == 3570u) { s_3630 = 1.0; }
                else if (predecessor == 3622u) { s_3630 = s_3578; }
                s_3631 = (s_3146 & 475136u);
                s_3632 = (s_3631 == 0u);
                predecessor = 3626u; block_id = select(s_3632, 3682u, 3633u);
                continue;
            }
            case 3633u: {
                s_3635 = samples[3u][0u];
                s_3636 = samples[3u][1u];
                s_3637 = samples[3u][2u];
                s_3638 = select(s_3241, 1.0, s_3635);
                s_3639 = select(s_3241, 1.0, s_3637);
                predecessor = 3633u; block_id = select(s_3235, 3647u, 3640u);
                continue;
             break; }
            case 3640u: {
                s_3641 = select(s_3241, s_3637, s_3636);
                s_3642 = select(s_3241, s_3635, s_3636);
                s_3643 = (s_3248 * asfloat(0x3c008081u));
                s_3644 = (s_3642 * s_3643);
                s_3645 = (s_3636 * s_3643);
                s_3646 = (s_3641 * s_3643);
                predecessor = 3640u; block_id = 3647u;
                continue;
             break; }
            case 3647u: {
                if (predecessor == 3640u) { s_3648 = s_3644; }
                else if (predecessor == 3633u) { s_3648 = 0.0; }
                if (predecessor == 3640u) { s_3649 = s_3645; }
                else if (predecessor == 3633u) { s_3649 = 0.0; }
                if (predecessor == 3640u) { s_3650 = s_3646; }
                else if (predecessor == 3633u) { s_3650 = 0.0; }
                predecessor = 3647u; block_id = select(s_3237, 3655u, 3651u);
                continue;
            }
            case 3651u: {
                s_3652 = (s_3251 * s_3638);
                s_3653 = (s_3639 * s_3262);
                s_3654 = select(s_3245, s_3653, s_3262);
                predecessor = 3651u; block_id = 3655u;
                continue;
             break; }
            case 3655u: {
                if (predecessor == 3651u) { s_3656 = s_3652; }
                else if (predecessor == 3647u) { s_3656 = 0.0; }
                if (predecessor == 3651u) { s_3657 = s_3654; }
                else if (predecessor == 3647u) { s_3657 = 0.0; }
                s_3658 = (s_3639 * s_3257);
                s_3659 = select(s_3239, s_3658, 0.0);
                s_3660 = (s_3541 > asfloat(0x33ff8cf1u));
                predecessor = 3655u; block_id = select(s_3660, 3661u, 3669u);
                continue;
            }
            case 3661u: {
                s_3662 = (1.0 / s_3541);
                s_3663 = (s_3662 * s_3537);
                s_3664 = (s_3662 * s_3538);
                s_3665 = (s_3662 * s_3539);
                s_3666 = clamp(s_3663, 0.0, 1.0);
                s_3667 = clamp(s_3664, 0.0, 1.0);
                s_3668 = clamp(s_3665, 0.0, 1.0);
                predecessor = 3661u; block_id = 3669u;
                continue;
             break; }
            case 3669u: {
                if (predecessor == 3661u) { s_3670 = s_3666; }
                else if (predecessor == 3655u) { s_3670 = 1.0; }
                if (predecessor == 3661u) { s_3671 = s_3667; }
                else if (predecessor == 3655u) { s_3671 = 1.0; }
                if (predecessor == 3661u) { s_3672 = s_3668; }
                else if (predecessor == 3655u) { s_3672 = 1.0; }
                s_3673 = (s_3670 - s_3274);
                s_3674 = (s_3671 - s_3277);
                s_3675 = (s_3672 - s_3280);
                s_3676 = (s_3673 * s_3268);
                s_3677 = (s_3674 * s_3268);
                s_3678 = (s_3675 * s_3268);
                s_3679 = (s_3676 + s_3274);
                s_3680 = (s_3677 + s_3277);
                s_3681 = (s_3678 + s_3280);
                predecessor = 3669u; block_id = 3682u;
                continue;
            }
            case 3682u: {
                if (predecessor == 3669u) { s_3683 = s_3648; }
                else if (predecessor == 3626u) { s_3683 = 0.0; }
                if (predecessor == 3669u) { s_3684 = s_3649; }
                else if (predecessor == 3626u) { s_3684 = 0.0; }
                if (predecessor == 3669u) { s_3685 = s_3650; }
                else if (predecessor == 3626u) { s_3685 = 0.0; }
                if (predecessor == 3669u) { s_3686 = s_3657; }
                else if (predecessor == 3626u) { s_3686 = 0.0; }
                if (predecessor == 3669u) { s_3687 = s_3679; }
                else if (predecessor == 3626u) { s_3687 = 0.0; }
                if (predecessor == 3669u) { s_3688 = s_3680; }
                else if (predecessor == 3626u) { s_3688 = 0.0; }
                if (predecessor == 3669u) { s_3689 = s_3681; }
                else if (predecessor == 3626u) { s_3689 = 0.0; }
                if (predecessor == 3669u) { s_3690 = s_3656; }
                else if (predecessor == 3626u) { s_3690 = 0.0; }
                if (predecessor == 3669u) { s_3691 = s_3659; }
                else if (predecessor == 3626u) { s_3691 = 0.0; }
                s_3693 = r.w[0u][1u];
                s_3694 = (s_3693 & 128u);
                s_3695 = (s_3694 == 0u);
                predecessor = 3682u; block_id = select(s_3695, 3723u, 3696u);
                continue;
            }
            case 3696u: {
                predecessor = 3696u; block_id = 3717u;
                continue;
             break; }
            case 3717u: {
                s_3722 = samples[4u][0u];
                predecessor = 3717u; block_id = 3723u;
                continue;
             break; }
            case 3723u: {
                if (predecessor == 3717u) { s_3724 = s_3722; }
                else if (predecessor == 3682u) { s_3724 = 0.0; }
                s_3726 = r.w[0u][1u];
                s_3727 = (s_3726 & 131072u);
                s_3728 = (s_3727 != 0u);
                s_3729 = select(s_3728, 1.0, 0.0);
                s_3732 = r.w[7u][3u];
                s_3734 = r.w[0u][0u];
                s_3735 = (s_3734 & 262144u);
                s_3736 = (s_3735 != 0u);
                s_3737 = (s_3734 & 131072u);
                s_3738 = (s_3737 != 0u);
                s_3739 = (s_3734 & 65536u);
                s_3740 = (s_3739 != 0u);
                s_3741 = (s_3734 & 256u);
                s_3742 = (s_3741 == 0u);
                s_3743 = (s_3734 & 134217728u);
                s_3744 = (s_3743 != 0u);
                s_3745 = (s_3742 != true);
                s_3746 = (s_3744 && s_3745);
                s_3747 = (s_3734 & 67108864u);
                s_3748 = (s_3747 != 0u);
                s_3749 = (s_3742 != true);
                s_3750 = (s_3748 && s_3749);
                s_3751 = (s_3734 & 33554432u);
                s_3752 = (s_3751 != 0u);
                s_3753 = (s_3742 != true);
                s_3754 = (s_3752 && s_3753);
                s_3755 = (s_3734 & 512u);
                s_3756 = (s_3755 != 0u);
                s_3757 = (s_3734 & 128u);
                s_3758 = (s_3757 != 0u);
                s_3759 = (s_3734 >> 2u);
                s_3760 = (s_3759 & 3u);
                s_3761 = (s_3734 & 3u);
                predecessor = 3723u; block_id = select(base, 4006u, 3762u);
                continue;
            }
            case 3762u: {
                s_3763 = (s_3761 == 3u);
                predecessor = 3762u; block_id = select(s_3763, 3861u, 3764u);
                continue;
             break; }
            case 3764u: {
                s_3765 = select(s_3758, blend_weight, 0.0);
                s_3766 = select(s_3756, blend_weight, 0.0);
                s_3767 = (s_3761 == 0u);
                predecessor = 3764u; block_id = select(s_3767, 3768u, 3799u);
                continue;
             break; }
            case 3768u: {
                s_3769 = (s_3537 - prev.v[2u]);
                s_3770 = (s_3538 - prev.v[3u]);
                s_3771 = (s_3539 - prev.v[4u]);
                s_3772 = (s_3765 * s_3769);
                s_3773 = (s_3765 * s_3770);
                s_3774 = (s_3765 * s_3771);
                s_3775 = (s_3772 + prev.v[2u]);
                s_3776 = (s_3773 + prev.v[3u]);
                s_3777 = (s_3774 + prev.v[4u]);
                s_3778 = (s_3540 - prev.v[14u]);
                s_3779 = (s_3765 * s_3778);
                s_3780 = (s_3779 + prev.v[14u]);
                s_3781 = (s_3571 - prev.v[5u]);
                s_3782 = (s_3572 - prev.v[6u]);
                s_3783 = (s_3573 - prev.v[7u]);
                s_3784 = (s_3766 * s_3781);
                s_3785 = (s_3766 * s_3782);
                s_3786 = (s_3766 * s_3783);
                s_3787 = (s_3784 + prev.v[5u]);
                s_3788 = (s_3785 + prev.v[6u]);
                s_3789 = (s_3786 + prev.v[7u]);
                s_3790 = (s_3545 - prev.v[22u]);
                s_3791 = (s_3765 * s_3790);
                s_3792 = (s_3791 + prev.v[22u]);
                s_3793 = (s_3724 - prev.v[23u]);
                s_3794 = (s_3793 * blend_weight);
                s_3795 = (s_3794 + prev.v[23u]);
                s_3796 = (s_3729 - prev.v[20u]);
                s_3797 = (s_3765 * s_3796);
                s_3798 = (s_3797 + prev.v[20u]);
                predecessor = 3768u; block_id = 3861u;
                continue;
             break; }
            case 3799u: {
                s_3800 = (s_3761 == 1u);
                predecessor = 3799u; block_id = select(s_3800, 3801u, 3831u);
                continue;
             break; }
            case 3801u: {
                s_3802 = (s_3537 + -1.0);
                s_3803 = (s_3538 + -1.0);
                s_3804 = (s_3539 + -1.0);
                s_3805 = (s_3765 * s_3802);
                s_3806 = (s_3765 * s_3803);
                s_3807 = (s_3765 * s_3804);
                s_3808 = (s_3805 + 1.0);
                s_3809 = (s_3806 + 1.0);
                s_3810 = (s_3807 + 1.0);
                s_3811 = (s_3808 * prev.v[2u]);
                s_3812 = (s_3809 * prev.v[3u]);
                s_3813 = (s_3810 * prev.v[4u]);
                s_3815 = 1.0;
                s_3816 = (s_3815 * s_3571);
                s_3817 = (s_3815 * s_3572);
                s_3818 = (s_3815 * s_3573);
                s_3819 = (s_3816 + -1.0);
                s_3820 = (s_3817 + -1.0);
                s_3821 = (s_3818 + -1.0);
                s_3822 = (s_3819 * s_3766);
                s_3823 = (s_3820 * s_3766);
                s_3824 = (s_3821 * s_3766);
                s_3825 = (s_3822 + 1.0);
                s_3826 = (s_3823 + 1.0);
                s_3827 = (s_3824 + 1.0);
                s_3828 = (s_3825 * prev.v[5u]);
                s_3829 = (s_3826 * prev.v[6u]);
                s_3830 = (s_3827 * prev.v[7u]);
                predecessor = 3801u; block_id = 3861u;
                continue;
             break; }
            case 3831u: {
                s_3832 = (s_3761 == 2u);
                predecessor = 3831u; block_id = select(s_3832, 3833u, 3861u);
                continue;
             break; }
            case 3833u: {
                s_3834 = sqrt(s_3537);
                s_3835 = sqrt(s_3538);
                s_3836 = sqrt(s_3539);
                s_3837 = (s_3834 + -0.5);
                s_3838 = (s_3835 + -0.5);
                s_3839 = (s_3836 + -0.5);
                s_3840 = (s_3837 * s_3765);
                s_3841 = (s_3838 * s_3765);
                s_3842 = (s_3839 * s_3765);
                s_3843 = (s_3840 + 0.5);
                s_3844 = (s_3841 + 0.5);
                s_3845 = (s_3842 + 0.5);
                s_3846 = (s_3843 * 2.0);
                s_3847 = (1.0 - s_3846);
                s_3848 = (s_3847 * prev.v[2u]);
                s_3849 = (s_3848 + s_3846);
                s_3850 = (s_3849 * prev.v[2u]);
                s_3851 = (s_3844 * 2.0);
                s_3852 = (1.0 - s_3851);
                s_3853 = (s_3852 * prev.v[3u]);
                s_3854 = (s_3853 + s_3851);
                s_3855 = (s_3854 * prev.v[3u]);
                s_3856 = (s_3845 * 2.0);
                s_3857 = (1.0 - s_3856);
                s_3858 = (s_3857 * prev.v[4u]);
                s_3859 = (s_3858 + s_3856);
                s_3860 = (s_3859 * prev.v[4u]);
                predecessor = 3833u; block_id = 3861u;
                continue;
             break; }
            case 3861u: {
                if (predecessor == 3762u) { s_3862 = prev.v[2u]; }
                else if (predecessor == 3768u) { s_3862 = s_3775; }
                else if (predecessor == 3833u) { s_3862 = s_3850; }
                else if (predecessor == 3831u) { s_3862 = prev.v[2u]; }
                else if (predecessor == 3801u) { s_3862 = s_3811; }
                if (predecessor == 3762u) { s_3863 = prev.v[3u]; }
                else if (predecessor == 3768u) { s_3863 = s_3776; }
                else if (predecessor == 3833u) { s_3863 = s_3855; }
                else if (predecessor == 3831u) { s_3863 = prev.v[3u]; }
                else if (predecessor == 3801u) { s_3863 = s_3812; }
                if (predecessor == 3762u) { s_3864 = prev.v[4u]; }
                else if (predecessor == 3768u) { s_3864 = s_3777; }
                else if (predecessor == 3833u) { s_3864 = s_3860; }
                else if (predecessor == 3831u) { s_3864 = prev.v[4u]; }
                else if (predecessor == 3801u) { s_3864 = s_3813; }
                if (predecessor == 3762u) { s_3865 = prev.v[5u]; }
                else if (predecessor == 3768u) { s_3865 = s_3787; }
                else if (predecessor == 3833u) { s_3865 = prev.v[5u]; }
                else if (predecessor == 3831u) { s_3865 = prev.v[5u]; }
                else if (predecessor == 3801u) { s_3865 = s_3828; }
                if (predecessor == 3762u) { s_3866 = prev.v[6u]; }
                else if (predecessor == 3768u) { s_3866 = s_3788; }
                else if (predecessor == 3833u) { s_3866 = prev.v[6u]; }
                else if (predecessor == 3831u) { s_3866 = prev.v[6u]; }
                else if (predecessor == 3801u) { s_3866 = s_3829; }
                if (predecessor == 3762u) { s_3867 = prev.v[7u]; }
                else if (predecessor == 3768u) { s_3867 = s_3789; }
                else if (predecessor == 3833u) { s_3867 = prev.v[7u]; }
                else if (predecessor == 3831u) { s_3867 = prev.v[7u]; }
                else if (predecessor == 3801u) { s_3867 = s_3830; }
                if (predecessor == 3762u) { s_3868 = prev.v[14u]; }
                else if (predecessor == 3768u) { s_3868 = s_3780; }
                else if (predecessor == 3833u) { s_3868 = prev.v[14u]; }
                else if (predecessor == 3831u) { s_3868 = prev.v[14u]; }
                else if (predecessor == 3801u) { s_3868 = prev.v[14u]; }
                if (predecessor == 3762u) { s_3869 = prev.v[20u]; }
                else if (predecessor == 3768u) { s_3869 = s_3798; }
                else if (predecessor == 3833u) { s_3869 = prev.v[20u]; }
                else if (predecessor == 3831u) { s_3869 = prev.v[20u]; }
                else if (predecessor == 3801u) { s_3869 = prev.v[20u]; }
                if (predecessor == 3762u) { s_3870 = prev.v[22u]; }
                else if (predecessor == 3768u) { s_3870 = s_3792; }
                else if (predecessor == 3833u) { s_3870 = prev.v[22u]; }
                else if (predecessor == 3831u) { s_3870 = prev.v[22u]; }
                else if (predecessor == 3801u) { s_3870 = prev.v[22u]; }
                if (predecessor == 3762u) { s_3871 = prev.v[23u]; }
                else if (predecessor == 3768u) { s_3871 = s_3795; }
                else if (predecessor == 3833u) { s_3871 = prev.v[23u]; }
                else if (predecessor == 3831u) { s_3871 = prev.v[23u]; }
                else if (predecessor == 3801u) { s_3871 = prev.v[23u]; }
                s_3872 = (s_3760 == 3u);
                predecessor = 3861u; block_id = select(s_3872, 4006u, 3873u);
                continue;
            }
            case 3873u: {
                s_3874 = select(s_3754, blend_weight, 0.0);
                s_3875 = select(s_3750, blend_weight, 0.0);
                s_3876 = select(s_3746, blend_weight, 0.0);
                s_3877 = select(s_3740, blend_weight, 0.0);
                s_3878 = select(s_3738, blend_weight, 0.0);
                s_3879 = select(s_3736, blend_weight, 0.0);
                s_3880 = (s_3760 == 0u);
                predecessor = 3873u; block_id = select(s_3880, 3881u, 3921u);
                continue;
             break; }
            case 3881u: {
                s_3882 = (s_3628 - prev.v[0u]);
                s_3883 = (s_3629 - prev.v[1u]);
                s_3884 = (s_3874 * s_3882);
                s_3885 = (s_3874 * s_3883);
                s_3886 = (s_3884 + prev.v[0u]);
                s_3887 = (s_3885 + prev.v[1u]);
                s_3888 = (s_3630 - prev.v[17u]);
                s_3889 = (s_3875 * s_3888);
                s_3890 = (s_3889 + prev.v[17u]);
                s_3891 = (s_3627 - prev.v[16u]);
                s_3892 = (s_3876 * s_3891);
                s_3893 = (s_3892 + prev.v[16u]);
                s_3894 = (s_3683 - prev.v[8u]);
                s_3895 = (s_3684 - prev.v[9u]);
                s_3896 = (s_3685 - prev.v[10u]);
                s_3897 = (s_3877 * s_3894);
                s_3898 = (s_3877 * s_3895);
                s_3899 = (s_3877 * s_3896);
                s_3900 = (s_3897 + prev.v[8u]);
                s_3901 = (s_3898 + prev.v[9u]);
                s_3902 = (s_3899 + prev.v[10u]);
                s_3903 = (s_3686 - prev.v[18u]);
                s_3904 = (s_3878 * s_3903);
                s_3905 = (s_3904 + prev.v[18u]);
                s_3906 = (s_3687 - prev.v[11u]);
                s_3907 = (s_3688 - prev.v[12u]);
                s_3908 = (s_3689 - prev.v[13u]);
                s_3909 = (s_3878 * s_3906);
                s_3910 = (s_3878 * s_3907);
                s_3911 = (s_3878 * s_3908);
                s_3912 = (s_3909 + prev.v[11u]);
                s_3913 = (s_3910 + prev.v[12u]);
                s_3914 = (s_3911 + prev.v[13u]);
                s_3915 = (s_3690 - prev.v[19u]);
                s_3916 = (s_3878 * s_3915);
                s_3917 = (s_3916 + prev.v[19u]);
                s_3918 = (s_3691 - prev.v[21u]);
                s_3919 = (s_3879 * s_3918);
                s_3920 = (s_3919 + prev.v[21u]);
                predecessor = 3881u; block_id = 4006u;
                continue;
             break; }
            case 3921u: {
                s_3922 = (s_3760 == 1u);
                predecessor = 3921u; block_id = select(s_3922, 3923u, 3973u);
                continue;
             break; }
            case 3923u: {
                s_3924 = (s_3874 * s_3628);
                s_3925 = (s_3874 * s_3629);
                s_3926 = (s_3924 + prev.v[0u]);
                s_3927 = (s_3925 + prev.v[1u]);
                s_3928 = min(prev.v[17u], s_3630);
                s_3929 = (s_3928 - prev.v[17u]);
                s_3930 = (s_3929 * s_3875);
                s_3931 = (s_3930 + prev.v[17u]);
                s_3932 = (s_3627 + prev.v[16u]);
                s_3933 = (s_3932 * asfloat(0x3f99bfd7u));
                s_3934 = (prev.v[16u] * prev.v[16u]);
                s_3935 = (s_3627 * s_3627);
                s_3936 = (s_3935 + s_3934);
                s_3937 = (s_3936 * asfloat(0x3f28a958u));
                s_3938 = (s_3627 * prev.v[16u]);
                s_3939 = (s_3938 * asfloat(0x3e60fc2fu));
                s_3940 = (asfloat(0xbf09b1b8u) - s_3939);
                s_3941 = (s_3940 + s_3933);
                s_3942 = (s_3941 - s_3937);
                s_3943 = (s_3932 * asfloat(0x3dd37868u));
                s_3944 = (s_3936 * asfloat(0x3e821944u));
                s_3945 = (s_3938 * asfloat(0x3f788840u));
                s_3946 = (1.0 - s_3945);
                s_3947 = (s_3946 - s_3943);
                s_3948 = (s_3947 + s_3944);
                s_3949 = (s_3942 / s_3948);
                s_3950 = clamp(s_3949, 0.0, 1.0);
                s_3951 = (s_3950 - prev.v[16u]);
                s_3952 = (s_3951 * s_3876);
                s_3953 = (s_3952 + prev.v[16u]);
                s_3954 = (s_3877 * s_3683);
                s_3955 = (s_3877 * s_3684);
                s_3956 = (s_3877 * s_3685);
                s_3957 = (s_3954 + prev.v[8u]);
                s_3958 = (s_3955 + prev.v[9u]);
                s_3959 = (s_3956 + prev.v[10u]);
                s_3960 = (s_3686 - prev.v[18u]);
                s_3961 = (s_3878 * s_3960);
                s_3962 = (s_3961 + prev.v[18u]);
                s_3963 = (s_3878 * s_3687);
                s_3964 = (s_3878 * s_3688);
                s_3965 = (s_3878 * s_3689);
                s_3966 = (s_3963 + prev.v[11u]);
                s_3967 = (s_3964 + prev.v[12u]);
                s_3968 = (s_3965 + prev.v[13u]);
                s_3969 = (s_3878 * s_3690);
                s_3970 = (s_3969 + prev.v[19u]);
                s_3971 = (s_3879 * s_3691);
                s_3972 = (s_3971 + prev.v[21u]);
                predecessor = 3923u; block_id = 4006u;
                continue;
             break; }
            case 3973u: {
                s_3974 = (s_3760 == 2u);
                predecessor = 3973u; block_id = select(s_3974, 3975u, 4006u);
                continue;
             break; }
            case 3975u: {
                s_3976 = (s_3874 * s_3628);
                s_3977 = (s_3874 * s_3629);
                s_3978 = (s_3976 + prev.v[0u]);
                s_3979 = (s_3977 + prev.v[1u]);
                s_3980 = min(prev.v[17u], s_3630);
                s_3981 = (s_3980 - prev.v[17u]);
                s_3982 = (s_3981 * s_3875);
                s_3983 = (s_3982 + prev.v[17u]);
                s_3984 = (s_3627 - prev.v[16u]);
                s_3985 = (s_3876 * s_3984);
                s_3986 = (s_3985 + prev.v[16u]);
                s_3987 = (s_3877 * s_3683);
                s_3988 = (s_3877 * s_3684);
                s_3989 = (s_3877 * s_3685);
                s_3990 = (s_3987 + prev.v[8u]);
                s_3991 = (s_3988 + prev.v[9u]);
                s_3992 = (s_3989 + prev.v[10u]);
                s_3993 = (s_3686 - prev.v[18u]);
                s_3994 = (s_3878 * s_3993);
                s_3995 = (s_3994 + prev.v[18u]);
                s_3996 = (s_3878 * s_3687);
                s_3997 = (s_3878 * s_3688);
                s_3998 = (s_3878 * s_3689);
                s_3999 = (s_3996 + prev.v[11u]);
                s_4000 = (s_3997 + prev.v[12u]);
                s_4001 = (s_3998 + prev.v[13u]);
                s_4002 = (s_3878 * s_3690);
                s_4003 = (s_4002 + prev.v[19u]);
                s_4004 = (s_3879 * s_3691);
                s_4005 = (s_4004 + prev.v[21u]);
                predecessor = 3975u; block_id = 4006u;
                continue;
             break; }
            case 4006u: {
                if (predecessor == 3861u) { s_4007 = prev.v[0u]; }
                else if (predecessor == 3975u) { s_4007 = s_3978; }
                else if (predecessor == 3973u) { s_4007 = prev.v[0u]; }
                else if (predecessor == 3923u) { s_4007 = s_3926; }
                else if (predecessor == 3881u) { s_4007 = s_3886; }
                else if (predecessor == 3723u) { s_4007 = s_3628; }
                if (predecessor == 3861u) { s_4008 = prev.v[1u]; }
                else if (predecessor == 3975u) { s_4008 = s_3979; }
                else if (predecessor == 3973u) { s_4008 = prev.v[1u]; }
                else if (predecessor == 3923u) { s_4008 = s_3927; }
                else if (predecessor == 3881u) { s_4008 = s_3887; }
                else if (predecessor == 3723u) { s_4008 = s_3629; }
                if (predecessor == 3861u) { s_4009 = s_3862; }
                else if (predecessor == 3975u) { s_4009 = s_3862; }
                else if (predecessor == 3973u) { s_4009 = s_3862; }
                else if (predecessor == 3923u) { s_4009 = s_3862; }
                else if (predecessor == 3881u) { s_4009 = s_3862; }
                else if (predecessor == 3723u) { s_4009 = s_3537; }
                if (predecessor == 3861u) { s_4010 = s_3863; }
                else if (predecessor == 3975u) { s_4010 = s_3863; }
                else if (predecessor == 3973u) { s_4010 = s_3863; }
                else if (predecessor == 3923u) { s_4010 = s_3863; }
                else if (predecessor == 3881u) { s_4010 = s_3863; }
                else if (predecessor == 3723u) { s_4010 = s_3538; }
                if (predecessor == 3861u) { s_4011 = s_3864; }
                else if (predecessor == 3975u) { s_4011 = s_3864; }
                else if (predecessor == 3973u) { s_4011 = s_3864; }
                else if (predecessor == 3923u) { s_4011 = s_3864; }
                else if (predecessor == 3881u) { s_4011 = s_3864; }
                else if (predecessor == 3723u) { s_4011 = s_3539; }
                if (predecessor == 3861u) { s_4012 = s_3865; }
                else if (predecessor == 3975u) { s_4012 = s_3865; }
                else if (predecessor == 3973u) { s_4012 = s_3865; }
                else if (predecessor == 3923u) { s_4012 = s_3865; }
                else if (predecessor == 3881u) { s_4012 = s_3865; }
                else if (predecessor == 3723u) { s_4012 = s_3571; }
                if (predecessor == 3861u) { s_4013 = s_3866; }
                else if (predecessor == 3975u) { s_4013 = s_3866; }
                else if (predecessor == 3973u) { s_4013 = s_3866; }
                else if (predecessor == 3923u) { s_4013 = s_3866; }
                else if (predecessor == 3881u) { s_4013 = s_3866; }
                else if (predecessor == 3723u) { s_4013 = s_3572; }
                if (predecessor == 3861u) { s_4014 = s_3867; }
                else if (predecessor == 3975u) { s_4014 = s_3867; }
                else if (predecessor == 3973u) { s_4014 = s_3867; }
                else if (predecessor == 3923u) { s_4014 = s_3867; }
                else if (predecessor == 3881u) { s_4014 = s_3867; }
                else if (predecessor == 3723u) { s_4014 = s_3573; }
                if (predecessor == 3861u) { s_4015 = prev.v[8u]; }
                else if (predecessor == 3975u) { s_4015 = s_3990; }
                else if (predecessor == 3973u) { s_4015 = prev.v[8u]; }
                else if (predecessor == 3923u) { s_4015 = s_3957; }
                else if (predecessor == 3881u) { s_4015 = s_3900; }
                else if (predecessor == 3723u) { s_4015 = s_3683; }
                if (predecessor == 3861u) { s_4016 = prev.v[9u]; }
                else if (predecessor == 3975u) { s_4016 = s_3991; }
                else if (predecessor == 3973u) { s_4016 = prev.v[9u]; }
                else if (predecessor == 3923u) { s_4016 = s_3958; }
                else if (predecessor == 3881u) { s_4016 = s_3901; }
                else if (predecessor == 3723u) { s_4016 = s_3684; }
                if (predecessor == 3861u) { s_4017 = prev.v[10u]; }
                else if (predecessor == 3975u) { s_4017 = s_3992; }
                else if (predecessor == 3973u) { s_4017 = prev.v[10u]; }
                else if (predecessor == 3923u) { s_4017 = s_3959; }
                else if (predecessor == 3881u) { s_4017 = s_3902; }
                else if (predecessor == 3723u) { s_4017 = s_3685; }
                if (predecessor == 3861u) { s_4018 = prev.v[11u]; }
                else if (predecessor == 3975u) { s_4018 = s_3999; }
                else if (predecessor == 3973u) { s_4018 = prev.v[11u]; }
                else if (predecessor == 3923u) { s_4018 = s_3966; }
                else if (predecessor == 3881u) { s_4018 = s_3912; }
                else if (predecessor == 3723u) { s_4018 = s_3687; }
                if (predecessor == 3861u) { s_4019 = prev.v[12u]; }
                else if (predecessor == 3975u) { s_4019 = s_4000; }
                else if (predecessor == 3973u) { s_4019 = prev.v[12u]; }
                else if (predecessor == 3923u) { s_4019 = s_3967; }
                else if (predecessor == 3881u) { s_4019 = s_3913; }
                else if (predecessor == 3723u) { s_4019 = s_3688; }
                if (predecessor == 3861u) { s_4020 = prev.v[13u]; }
                else if (predecessor == 3975u) { s_4020 = s_4001; }
                else if (predecessor == 3973u) { s_4020 = prev.v[13u]; }
                else if (predecessor == 3923u) { s_4020 = s_3968; }
                else if (predecessor == 3881u) { s_4020 = s_3914; }
                else if (predecessor == 3723u) { s_4020 = s_3689; }
                if (predecessor == 3861u) { s_4021 = s_3868; }
                else if (predecessor == 3975u) { s_4021 = s_3868; }
                else if (predecessor == 3973u) { s_4021 = s_3868; }
                else if (predecessor == 3923u) { s_4021 = s_3868; }
                else if (predecessor == 3881u) { s_4021 = s_3868; }
                else if (predecessor == 3723u) { s_4021 = s_3540; }
                if (predecessor == 3861u) { s_4022 = prev.v[15u]; }
                else if (predecessor == 3975u) { s_4022 = prev.v[15u]; }
                else if (predecessor == 3973u) { s_4022 = prev.v[15u]; }
                else if (predecessor == 3923u) { s_4022 = prev.v[15u]; }
                else if (predecessor == 3881u) { s_4022 = prev.v[15u]; }
                else if (predecessor == 3723u) { s_4022 = 1.0; }
                if (predecessor == 3861u) { s_4023 = prev.v[16u]; }
                else if (predecessor == 3975u) { s_4023 = s_3986; }
                else if (predecessor == 3973u) { s_4023 = prev.v[16u]; }
                else if (predecessor == 3923u) { s_4023 = s_3953; }
                else if (predecessor == 3881u) { s_4023 = s_3893; }
                else if (predecessor == 3723u) { s_4023 = s_3627; }
                if (predecessor == 3861u) { s_4024 = prev.v[17u]; }
                else if (predecessor == 3975u) { s_4024 = s_3983; }
                else if (predecessor == 3973u) { s_4024 = prev.v[17u]; }
                else if (predecessor == 3923u) { s_4024 = s_3931; }
                else if (predecessor == 3881u) { s_4024 = s_3890; }
                else if (predecessor == 3723u) { s_4024 = s_3630; }
                if (predecessor == 3861u) { s_4025 = prev.v[18u]; }
                else if (predecessor == 3975u) { s_4025 = s_3995; }
                else if (predecessor == 3973u) { s_4025 = prev.v[18u]; }
                else if (predecessor == 3923u) { s_4025 = s_3962; }
                else if (predecessor == 3881u) { s_4025 = s_3905; }
                else if (predecessor == 3723u) { s_4025 = s_3686; }
                if (predecessor == 3861u) { s_4026 = prev.v[19u]; }
                else if (predecessor == 3975u) { s_4026 = s_4003; }
                else if (predecessor == 3973u) { s_4026 = prev.v[19u]; }
                else if (predecessor == 3923u) { s_4026 = s_3970; }
                else if (predecessor == 3881u) { s_4026 = s_3917; }
                else if (predecessor == 3723u) { s_4026 = s_3690; }
                if (predecessor == 3861u) { s_4027 = s_3869; }
                else if (predecessor == 3975u) { s_4027 = s_3869; }
                else if (predecessor == 3973u) { s_4027 = s_3869; }
                else if (predecessor == 3923u) { s_4027 = s_3869; }
                else if (predecessor == 3881u) { s_4027 = s_3869; }
                else if (predecessor == 3723u) { s_4027 = s_3729; }
                if (predecessor == 3861u) { s_4028 = prev.v[21u]; }
                else if (predecessor == 3975u) { s_4028 = s_4005; }
                else if (predecessor == 3973u) { s_4028 = prev.v[21u]; }
                else if (predecessor == 3923u) { s_4028 = s_3972; }
                else if (predecessor == 3881u) { s_4028 = s_3920; }
                else if (predecessor == 3723u) { s_4028 = s_3691; }
                if (predecessor == 3861u) { s_4029 = s_3870; }
                else if (predecessor == 3975u) { s_4029 = s_3870; }
                else if (predecessor == 3973u) { s_4029 = s_3870; }
                else if (predecessor == 3923u) { s_4029 = s_3870; }
                else if (predecessor == 3881u) { s_4029 = s_3870; }
                else if (predecessor == 3723u) { s_4029 = s_3545; }
                if (predecessor == 3861u) { s_4030 = s_3871; }
                else if (predecessor == 3975u) { s_4030 = s_3871; }
                else if (predecessor == 3973u) { s_4030 = s_3871; }
                else if (predecessor == 3923u) { s_4030 = s_3871; }
                else if (predecessor == 3881u) { s_4030 = s_3871; }
                else if (predecessor == 3723u) { s_4030 = s_3724; }
                s_4031 = select(base, -1.0, prev.height);
                s_4032 = max(s_4031, height_weight);
                s_4033 = (s_3732 != 0u);
                s_4034 = select(s_4033, s_3732, prev.profile);
                float source_record_values[24] = {s_4007, s_4008, s_4009, s_4010, s_4011, s_4012, s_4013, s_4014, s_4015, s_4016, s_4017, s_4018, s_4019, s_4020, s_4021, s_4022, s_4023, s_4024, s_4025, s_4026, s_4027, s_4028, s_4029, s_4030}; return qcm_69ec_local_make(source_record_values, s_4032, s_4034, blend_weight);
            }
            default: { break;  break; }
        }
    }
    return prev;
}


qcm_69ec_qframe qcm_69ec_qframe_make(float3 normal, float3 tangent, float handedness) { qcm_69ec_qframe result_struct = {normal, tangent, handedness}; return result_struct; }
qcm_69ec_qframe qcm_69ec_qframe_decode(uint word) {
    // Own colourVS %259..316 and preVS own third column; omitted index is top2 bits.
    precise float a = float(word & 1023u) * asfloat(0x3ab53240u) + asfloat(0xbf3504f3u);
    precise float b = float((word >> 10u) & 1023u) * asfloat(0x3ab53240u) + asfloat(0xbf3504f3u);
    precise float c = float((word >> 20u) & 511u) * asfloat(0x3b355fa3u) + asfloat(0xbf3504f3u);
    precise float missing = sqrt(1.0 - clamp((a*a+b*b)+c*c,0.0,1.0));
    precise float4 q = float4(a, b, c, missing);
    switch (word >> 30u) { case 0u: { q=float4(missing, a, b, c);  break; } case 1u: { q=float4(a, missing, b, c);  break; } case 2u: { q=float4(a, b, missing, c);  break; } default: { break; } }
    precise float twice_y = q.y * 2.0; precise float yy = twice_y * q.y; precise float twice_x = q.x * 2.0;
    precise float3 tangent = float3((1.0 - yy) - (q.z*q.z)*2.0, ((q.w*q.z)+(q.y*q.x))*2.0, (q.z*twice_x)-(q.w*twice_y));
    precise float3 normal = float3(((q.w*q.y)+(q.z*q.x))*2.0, (twice_y*q.z)-(q.w*twice_x), (1.0-twice_x*q.x)-yy);
    return qcm_69ec_qframe_make(normal,tangent,select((word & 0x20000000u)!=0u, -1.0, 1.0));
}