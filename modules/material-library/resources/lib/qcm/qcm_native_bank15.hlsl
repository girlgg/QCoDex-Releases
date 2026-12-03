// Complete value records and forward-used function declarations.

float4 qcm_bank15_level(uint index, float2 uv, float lod);
float4 qcm_bank15_bias(uint index, float2 uv, float bias);
float4 qcm_bank15_grad(uint index, float2 uv, float2 dx, float2 dy);
bool qcm_bank15_resident(uint index);
// Native material-role bank: four-bit indices 0..14, with 15 inactive.
// Callers reject unavailable indexes before sampling; the renderer checks device budgets.
// These operations read resident views independently of the UI texturing toggle.
float4 qcm_bank15_level(uint index, float2 uv, float lod) {
 switch (index) {
 case 0u:{return bank0_texture.SampleLevel(bank0_sampler, engine_physical_uv(uv,engine_texture_metrics.values[0]), lod);}
 case 1u:{return bank1_texture.SampleLevel(bank1_sampler, engine_physical_uv(uv,engine_texture_metrics.values[1]), lod);}
 case 2u:{return bank2_texture.SampleLevel(bank2_sampler, engine_physical_uv(uv,engine_texture_metrics.values[2]), lod);}
 case 3u:{return bank3_texture.SampleLevel(bank3_sampler, engine_physical_uv(uv,engine_texture_metrics.values[3]), lod);}
 case 4u:{return bank4_texture.SampleLevel(bank4_sampler, engine_physical_uv(uv,engine_texture_metrics.values[4]), lod);}
 case 5u:{return bank5_texture.SampleLevel(bank5_sampler, engine_physical_uv(uv,engine_texture_metrics.values[5]), lod);}
 case 6u:{return bank6_texture.SampleLevel(bank6_sampler, engine_physical_uv(uv,engine_texture_metrics.values[6]), lod);}
 case 7u:{return bank7_texture.SampleLevel(bank7_sampler, engine_physical_uv(uv,engine_texture_metrics.values[7]), lod);}
 case 8u:{return bank8_texture.SampleLevel(bank8_sampler, engine_physical_uv(uv,engine_texture_metrics.values[8]), lod);}
 case 9u:{return bank9_texture.SampleLevel(bank9_sampler, engine_physical_uv(uv,engine_texture_metrics.values[9]), lod);}
 case 10u:{return bank10_texture.SampleLevel(bank10_sampler, engine_physical_uv(uv,engine_texture_metrics.values[10]), lod);}
 case 11u:{return bank11_texture.SampleLevel(bank11_sampler, engine_physical_uv(uv,engine_texture_metrics.values[11]), lod);}
 case 12u:{return bank12_texture.SampleLevel(bank12_sampler, engine_physical_uv(uv,engine_texture_metrics.values[12]), lod);}
 case 13u:{return bank13_texture.SampleLevel(bank13_sampler, engine_physical_uv(uv,engine_texture_metrics.values[13]), lod);}
 case 14u:{return bank14_texture.SampleLevel(bank14_sampler, engine_physical_uv(uv,engine_texture_metrics.values[14]), lod);}
 default:{return ((float4)(0.0));}
 }
}
float4 qcm_bank15_bias(uint index, float2 uv, float bias) {
 switch (index) {
 case 0u:{return bank0_texture.SampleBias(bank0_sampler, engine_physical_uv(uv,engine_texture_metrics.values[0]), bias);}
 case 1u:{return bank1_texture.SampleBias(bank1_sampler, engine_physical_uv(uv,engine_texture_metrics.values[1]), bias);}
 case 2u:{return bank2_texture.SampleBias(bank2_sampler, engine_physical_uv(uv,engine_texture_metrics.values[2]), bias);}
 case 3u:{return bank3_texture.SampleBias(bank3_sampler, engine_physical_uv(uv,engine_texture_metrics.values[3]), bias);}
 case 4u:{return bank4_texture.SampleBias(bank4_sampler, engine_physical_uv(uv,engine_texture_metrics.values[4]), bias);}
 case 5u:{return bank5_texture.SampleBias(bank5_sampler, engine_physical_uv(uv,engine_texture_metrics.values[5]), bias);}
 case 6u:{return bank6_texture.SampleBias(bank6_sampler, engine_physical_uv(uv,engine_texture_metrics.values[6]), bias);}
 case 7u:{return bank7_texture.SampleBias(bank7_sampler, engine_physical_uv(uv,engine_texture_metrics.values[7]), bias);}
 case 8u:{return bank8_texture.SampleBias(bank8_sampler, engine_physical_uv(uv,engine_texture_metrics.values[8]), bias);}
 case 9u:{return bank9_texture.SampleBias(bank9_sampler, engine_physical_uv(uv,engine_texture_metrics.values[9]), bias);}
 case 10u:{return bank10_texture.SampleBias(bank10_sampler, engine_physical_uv(uv,engine_texture_metrics.values[10]), bias);}
 case 11u:{return bank11_texture.SampleBias(bank11_sampler, engine_physical_uv(uv,engine_texture_metrics.values[11]), bias);}
 case 12u:{return bank12_texture.SampleBias(bank12_sampler, engine_physical_uv(uv,engine_texture_metrics.values[12]), bias);}
 case 13u:{return bank13_texture.SampleBias(bank13_sampler, engine_physical_uv(uv,engine_texture_metrics.values[13]), bias);}
 case 14u:{return bank14_texture.SampleBias(bank14_sampler, engine_physical_uv(uv,engine_texture_metrics.values[14]), bias);}
 default:{return ((float4)(0.0));}
 }
}
float4 qcm_bank15_grad(uint index, float2 uv, float2 dx, float2 dy) {
 switch (index) {
 case 0u:{return bank0_texture.SampleGrad(bank0_sampler, engine_physical_uv(uv,engine_texture_metrics.values[0]), dx*engine_texture_metrics.values[0].xy, dy*engine_texture_metrics.values[0].xy);}
 case 1u:{return bank1_texture.SampleGrad(bank1_sampler, engine_physical_uv(uv,engine_texture_metrics.values[1]), dx*engine_texture_metrics.values[1].xy, dy*engine_texture_metrics.values[1].xy);}
 case 2u:{return bank2_texture.SampleGrad(bank2_sampler, engine_physical_uv(uv,engine_texture_metrics.values[2]), dx*engine_texture_metrics.values[2].xy, dy*engine_texture_metrics.values[2].xy);}
 case 3u:{return bank3_texture.SampleGrad(bank3_sampler, engine_physical_uv(uv,engine_texture_metrics.values[3]), dx*engine_texture_metrics.values[3].xy, dy*engine_texture_metrics.values[3].xy);}
 case 4u:{return bank4_texture.SampleGrad(bank4_sampler, engine_physical_uv(uv,engine_texture_metrics.values[4]), dx*engine_texture_metrics.values[4].xy, dy*engine_texture_metrics.values[4].xy);}
 case 5u:{return bank5_texture.SampleGrad(bank5_sampler, engine_physical_uv(uv,engine_texture_metrics.values[5]), dx*engine_texture_metrics.values[5].xy, dy*engine_texture_metrics.values[5].xy);}
 case 6u:{return bank6_texture.SampleGrad(bank6_sampler, engine_physical_uv(uv,engine_texture_metrics.values[6]), dx*engine_texture_metrics.values[6].xy, dy*engine_texture_metrics.values[6].xy);}
 case 7u:{return bank7_texture.SampleGrad(bank7_sampler, engine_physical_uv(uv,engine_texture_metrics.values[7]), dx*engine_texture_metrics.values[7].xy, dy*engine_texture_metrics.values[7].xy);}
 case 8u:{return bank8_texture.SampleGrad(bank8_sampler, engine_physical_uv(uv,engine_texture_metrics.values[8]), dx*engine_texture_metrics.values[8].xy, dy*engine_texture_metrics.values[8].xy);}
 case 9u:{return bank9_texture.SampleGrad(bank9_sampler, engine_physical_uv(uv,engine_texture_metrics.values[9]), dx*engine_texture_metrics.values[9].xy, dy*engine_texture_metrics.values[9].xy);}
 case 10u:{return bank10_texture.SampleGrad(bank10_sampler, engine_physical_uv(uv,engine_texture_metrics.values[10]), dx*engine_texture_metrics.values[10].xy, dy*engine_texture_metrics.values[10].xy);}
 case 11u:{return bank11_texture.SampleGrad(bank11_sampler, engine_physical_uv(uv,engine_texture_metrics.values[11]), dx*engine_texture_metrics.values[11].xy, dy*engine_texture_metrics.values[11].xy);}
 case 12u:{return bank12_texture.SampleGrad(bank12_sampler, engine_physical_uv(uv,engine_texture_metrics.values[12]), dx*engine_texture_metrics.values[12].xy, dy*engine_texture_metrics.values[12].xy);}
 case 13u:{return bank13_texture.SampleGrad(bank13_sampler, engine_physical_uv(uv,engine_texture_metrics.values[13]), dx*engine_texture_metrics.values[13].xy, dy*engine_texture_metrics.values[13].xy);}
 case 14u:{return bank14_texture.SampleGrad(bank14_sampler, engine_physical_uv(uv,engine_texture_metrics.values[14]), dx*engine_texture_metrics.values[14].xy, dy*engine_texture_metrics.values[14].xy);}
 default:{return ((float4)(0.0));}
 }
}
bool qcm_bank15_resident(uint index) {
 switch (index) {
 case 0u:{return engine_bank0_is_resident();}
 case 1u:{return engine_bank1_is_resident();}
 case 2u:{return engine_bank2_is_resident();}
 case 3u:{return engine_bank3_is_resident();}
 case 4u:{return engine_bank4_is_resident();}
 case 5u:{return engine_bank5_is_resident();}
 case 6u:{return engine_bank6_is_resident();}
 case 7u:{return engine_bank7_is_resident();}
 case 8u:{return engine_bank8_is_resident();}
 case 9u:{return engine_bank9_is_resident();}
 case 10u:{return engine_bank10_is_resident();}
 case 11u:{return engine_bank11_is_resident();}
 case 12u:{return engine_bank12_is_resident();}
 case 13u:{return engine_bank13_is_resident();}
 case 14u:{return engine_bank14_is_resident();}
 default:{return false;}
 }
}