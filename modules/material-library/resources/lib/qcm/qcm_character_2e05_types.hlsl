// Complete source value packets needed by the model before library algorithms.
// requires: qcm_character_values
struct qcm_Character2e05First {
    float2 normal1827; float3 mfp1829; float3 colour1832;
    float weight1835; float g1836; float visibility1837; float film1838;
    float side1839; float amount1840; float extra1841; float coat1842;
    float luma1843; float scalar1844; float scalar1845; float coverage1846;
    uint computed; uint issues;
};
qcm_Character2e05First qcm_Character2e05First_make(float2 normal1827, float3 mfp1829, float3 colour1832, float weight1835, float g1836, float visibility1837, float film1838, float side1839, float amount1840, float extra1841, float coat1842, float luma1843, float scalar1844, float scalar1845, float coverage1846, uint computed, uint issues) { qcm_Character2e05First result_struct = {normal1827, mfp1829, colour1832, weight1835, g1836, visibility1837, film1838, side1839, amount1840, extra1841, coat1842, luma1843, scalar1844, scalar1845, coverage1846, computed, issues}; return result_struct; }
qcm_Character2e05First qcm_character_2e05_first_failure(uint i) {
    return qcm_Character2e05First_make(((float2)(0.0)),((float3)(0.0)),((float3)(0.0)),
        0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0u,i);
}
struct qcm_Character2e05Wet {
    float3 cd4818;
    float3 f04821;
    float3 normal4824;
    float g4827;
    float visibility4828;
    float film4829;
    float amount4830;
    float extra4831;
    uint weather_requested4361;
    uint computed;
    uint issues;
};
qcm_Character2e05Wet qcm_Character2e05Wet_make(float3 cd4818, float3 f04821, float3 normal4824, float g4827, float visibility4828, float film4829, float amount4830, float extra4831, uint weather_requested4361, uint computed, uint issues) { qcm_Character2e05Wet result_struct = {cd4818, f04821, normal4824, g4827, visibility4828, film4829, amount4830, extra4831, weather_requested4361, computed, issues}; return result_struct; }
qcm_Character2e05Wet qcm_character_2e05_wet_failure(uint issues) {
    return qcm_Character2e05Wet_make((float3)0.0, (float3)0.0, (float3)0.0,
        0.0, 0.0, 0.0, 0.0, 0.0, 0u, 0u, issues);
}
