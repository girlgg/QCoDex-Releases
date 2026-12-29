// PS c6d0cd31。两组插值量分别做齐次除法，保持原生顺序和尺度。
float2 motionVectors(float3 first : TEXCOORD0, float3 second : TEXCOORD1) : SV_Target0 {
    return first.xy / first.z - second.xy / second.z;
}
