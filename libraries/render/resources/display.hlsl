// Appended to common_scene.hlsl: share the ordinary skin/frame/instance ABI.
struct DirectionSample {
    float4 position, normal, tangent;
    uint4 joints0;
    float4 weights0;
    uint4 joints1;
    float4 weights1;
    uint4 valid;
};
[[vk::binding(0, 1)]] StructuredBuffer<DirectionSample> direction_samples;
[[vk::binding(1, 1)]] ByteAddressBuffer direction_vertices;
struct DisplayInstance {
    [[vk::location(9)]] float4 instance0 : TEXCOORD2;
    [[vk::location(10)]] float4 instance1 : TEXCOORD3;
    [[vk::location(11)]] float4 instance2 : TEXCOORD4;
    [[vk::location(12)]] float4 instance3 : TEXCOORD5;
    [[vk::location(13)]] float4 normal0 : TEXCOORD6;
    [[vk::location(14)]] float4 normal1 : TEXCOORD7;
    [[vk::location(15)]] float4 normal2 : TEXCOORD8;
};
struct DisplayOutput {
    float4 position : SV_Position;
    [[vk::location(0)]] float4 color : COLOR0;
};
float3 display_unit(float3 value) { float d = dot(value, value); return d > 1e-20 ? value * rsqrt(d) : float3(0, 0, 0); }
float4 display_color(float3 value) { return float4((frame.viewport.w&255u)==3u?value:value * exp2(-frame.camera_exposure.w), 1); }
float4 fs_facing(bool front : SV_IsFrontFace) : SV_Target0 {
    return display_color(front ? float3(.015, .12, .9) : float3(.9, .015, .025));
}
DisplayOutput display_direction(DisplayInstance input, uint index, bool tangent, bool prepared) {
    DisplayOutput output;
    output.position = float4(2, 2, 2, 1);
    output.color = display_color(tangent ? float3(.8, .015, .55) : float3(.01, .65, .9));
    DirectionSample sample = direction_samples[index / 6u];
    if ((tangent ? sample.valid.y : sample.valid.x) == 0u) return output;
    float3 deformed_position, skinned_normal, skinned_tangent;
    if (prepared) {
        uint offset = sample.valid.z * 188;
        deformed_position = asfloat(direction_vertices.Load3(offset));
        skinned_normal = asfloat(direction_vertices.Load3(offset + 16));
        skinned_tangent = asfloat(direction_vertices.Load3(offset + 28));
    } else {
        VertexInput vertex = (VertexInput)0;
        vertex.joints = sample.joints0 | (sample.joints1 << 16u);
        vertex.weights0 = sample.weights0;
        vertex.weights1 = sample.weights1;
        vertex.position = sample.position;
        vertex.normal = sample.normal.xyz;
        vertex.tangent = sample.tangent;
        engine_skin_values(vertex, deformed_position, skinned_normal, skinned_tangent);
    }
    float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float3x3 normal_matrix = engine_columns3(input.normal0.xyz, input.normal1.xyz, input.normal2.xyz);
    float3 world_position = mul(mul(frame.model, instance), float4(deformed_position, 1)).xyz;
    float3 normal = display_unit(mul(frame.model, float4(mul(normal_matrix, skinned_normal), 0)).xyz);
    float3 direction = tangent ? display_unit(mul(mul(frame.model, instance), float4(skinned_tangent, 0)).xyz) : normal;
    if (dot(direction, direction) <= 1e-20) return output;
    const float length = .035;
    float3 start = world_position + normal * .0007, tip = start + direction * length;
    float3 side = cross(direction, frame.camera_exposure.xyz - world_position);
    if (dot(side, side) < 1e-12) side = cross(direction, abs(direction.z) > .9 ? float3(0, 1, 0) : float3(0, 0, 1));
    side = display_unit(side) * length * .18;
    float3 position = tip;
    switch (index % 6u) {
    case 0u: position = start; break;
    case 3u: position = tip - direction * length * .3 + side; break;
    case 5u: position = tip - direction * length * .3 - side; break;
    }
    output.position = mul(frame.view_projection, float4(position, 1));
    return output;
}
DisplayOutput vs_normal(DisplayInstance input, uint index : SV_VertexID) { return display_direction(input, index, false, false); }
DisplayOutput vs_tangent(DisplayInstance input, uint index : SV_VertexID) { return display_direction(input, index, true, false); }
DisplayOutput vs_deformed_normal(DisplayInstance input, uint index : SV_VertexID) { return display_direction(input, index, false, true); }
DisplayOutput vs_deformed_tangent(DisplayInstance input, uint index : SV_VertexID) { return display_direction(input, index, true, true); }
float4 fs_direction(DisplayOutput input) : SV_Target0 { return input.color; }
struct ShapeInput {
    [[vk::location(0)]] float3 position : POSITION0;
    [[vk::location(1)]] float3 normal : NORMAL0;
};
DisplayOutput vs_skeleton(ShapeInput shape, DisplayInstance input) {
    float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float3x3 normal_matrix = engine_columns3(input.normal0.xyz, input.normal1.xyz, input.normal2.xyz);
    float3 normal = display_unit(mul(frame.model, float4(mul(normal_matrix, shape.normal), 0)).xyz);
    float shade = .55 + .45 * max(dot(normal, normalize(float3(.3, -.4, .8))), 0);
    DisplayOutput output;
    output.position = mul(mul(mul(frame.view_projection, frame.model), instance), float4(shape.position, 1));
    bool selected = input.normal2.w > .5;
    output.color = display_color(selected ? float3(1, .75, .09) : float3(1, .38, .025) * shade);
    output.color.a = selected ? 2.0 : input.normal1.w;
    return output;
}
float4 fs_skeleton(DisplayOutput input) : SV_Target0 { return float4(input.color.rgb, saturate(input.color.a)); }
float4 fs_skeleton_hidden(DisplayOutput input) : SV_Target0 { return float4(input.color.rgb, input.color.a > 1 ? .8 : input.color.a * .4); }

DisplayOutput vs_collision(float3 position : POSITION, uint item : SV_InstanceID) {
    DisplayOutput output;
    output.position = mul(mul(frame.view_projection, frame.model), float4(position, 1));
    const bool selected = item == frame.frame_sequence.z;
    output.color = display_color(selected ? float3(1.0, .63, .16) : float3(.04, .78, .76));
    output.color.a = selected ? .62 : .36;
    return output;
}
float4 fs_collision(DisplayOutput input) : SV_Target0 { return input.color; }
float4 fs_collision_hidden(DisplayOutput input) : SV_Target0 { return float4(input.color.rgb, input.color.a * .36); }
float4 fs_collision_constraint(DisplayOutput input) : SV_Target0 {
    return input.color.a > .5 ? float4(input.color.rgb, 1) : float4(display_color(float3(.45, .31, 1)).rgb, .86);
}

// Geometry inspection consumes the same vertex/instance/skin ABI as materials.
float4 fs_inspection(VertexOutput input):SV_Target0 {
    float3 n=normalize(input.world_normal);
    float3 color=all(isfinite(n))?n*0.5+0.5:float3(0.7,0.7,0.7);
    return float4(lerp(color,float3(1.0,0.45,0.04),float(draw.state.x)*0.24),1.0);
}

float4 vs_inspection_clear(uint id:SV_VertexID):SV_Position{
    const float2 positions[3]={float2(-1,-3),float2(3,1),float2(-1,1)};return float4(positions[id],0,1);
}
float4 fs_inspection_clear():SV_Target0{return float4(0,0,0,0);}
