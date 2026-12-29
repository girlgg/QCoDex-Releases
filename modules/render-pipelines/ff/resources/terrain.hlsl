// 规则网格读取原始模板索引。相机、主色和各灯只替换投影矩阵与可见块表。
struct TerrainParameters {
    column_major float4x4 clip;
    column_major float4x4 model;
    float4 eye;
    float4 domain;
    float4 height;
    float4 light;
    float4 radiance;
    uint4 options;
};
struct TerrainPatch {
    float2 origin;
    float width;
    uint id;
};
[[vk::binding(200,0)]] ConstantBuffer<TerrainParameters> terrain;
[[vk::binding(201,0)]] StructuredBuffer<TerrainPatch> patches;
[[vk::binding(202,0)]] StructuredBuffer<uint> pages;
[[vk::binding(203,0)]] Texture2DArray<float> heights;
[[vk::binding(204,0)]] StructuredBuffer<uint> masks;
float terrain_sample(float2 p, uint layer) {
    int2 a = int2(clamp(p, 0.0, terrain.height.z - 1));
    int2 b = min(a + 1, int(terrain.height.z) - 1);
    float2 f = saturate(p - a);
    a.y += int(layer >> 16);
    b.y += int(layer >> 16);
    layer &= 65535u;
    float l = lerp(heights.Load(int4(a,layer,0)), heights.Load(int4(b.x,a.y,layer,0)), f.x);
    float r = lerp(heights.Load(int4(a.x,b.y,layer,0)), heights.Load(int4(b,layer,0)), f.x);
    return terrain.height.x + terrain.height.y * lerp(l, r, f.y);
}

struct TerrainVertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float3 normal : TEXCOORD1;
    nointerpolation uint id : TEXCOORD2;
    float3 world : TEXCOORD3;
};

TerrainVertex terrain_vertex(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    TerrainPatch block = patches[instance];
    uint2 grid = uint2(vertex % 33, vertex / 33);
    float step = block.width / 32.0;
    precise float2 xy = block.origin + grid * step;
    float distance = length(float3(xy - terrain.eye.xy, terrain.eye.z));
    float alpha = saturate(distance * (64.0 * terrain.eye.w) / block.width - 127.0);
    xy -= float2(grid & 1u) * (step * alpha);
    float2 uv = saturate((xy - terrain.domain.xy) / terrain.domain.z);
    uint side = uint(terrain.domain.w);
    uint2 cell = min(uint2(uv * side), side - 1);
    uint layer = pages[cell.y * side + cell.x];
    // 在整页裁掉的边界，保留相邻有效页最外一行顶点。内部片元由同一覆盖表丢弃。
    if (layer == 0xffffffffu) {
        uint2 origin = cell;
        [unroll] for (uint i = 1; i <= 3; ++i) {
            uint2 delta = uint2(i & 1, i >> 1);
            if (layer == 0xffffffffu && all(origin >= delta) && all((uv * side - origin) * delta == 0)) {
                cell = origin - delta;
                layer = pages[cell.y * side + cell.x];
            }
        }
        if (layer == 0xffffffffu) layer = 0;
    }
    float2 p = side == 1 ? uv * (terrain.height.z - 1) : saturate(uv * side - cell) * 256.0 + 2.0;
    precise float z = terrain_sample(p, layer);
    float spacing = terrain.domain.z / (side == 1 ? terrain.height.z - 1 : 256.0 * side);
    float dx = terrain_sample(p - float2(1,0), layer) - terrain_sample(p + float2(1,0), layer);
    float dy = terrain_sample(p - float2(0,1), layer) - terrain_sample(p + float2(0,1), layer);
    TerrainVertex result;
    result.position = mul(terrain.clip, float4(xy,z,1));
    result.normal = normalize(mul((float3x3)terrain.model, float3(dx,dy,2*spacing)));
    result.uv = uv;
    result.id = block.id;
    result.world = mul(terrain.model,float4(xy,z,1)).xyz;
    return result;
}

void terrain_clip(float2 uv) {
    uint side = uint(terrain.height.w);
    uint2 cell = min(uint2(saturate(uv) * (side * 32)), side * 32 - 1);
    uint address = masks[2 + (cell.y / 32) * side + cell.x / 32];
    if (address == 1) discard;
    if (address > 1) {
        uint row = address + cell.y % 32;
        if (((masks[row] & ~masks[row + 32]) & (1u << (cell.x % 32))) == 0) discard;
    }
}

struct TerrainCaster {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};
TerrainCaster terrain_caster(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    TerrainVertex full = terrain_vertex(vertex, instance);
    TerrainCaster result;
    result.position = full.position;
    result.uv = full.uv;
    return result;
}
void terrain_shadow(TerrainCaster input) {
    terrain_clip(input.uv);
}

uint4 terrain_depth(TerrainVertex input, uint primitive : SV_PrimitiveID,
                    out float2 receiver : SV_Target1) : SV_Target0 {
    terrain_clip(input.uv);
    receiver = float2(input.position.z, ff_pack_normal(normalize(input.normal)));
    return uint4(0xffffffffu, 1, input.id, primitive);
}

#ifdef FF_TERRAIN_SURFACE
[[vk::binding(206,0)]] StructuredBuffer<uint> surface;
[[vk::binding(207,0)]] Texture2DArray<float4> page_colors;
[[vk::binding(208,0)]] Texture2DArray<float> page_ids;
[[vk::binding(209,0)]] Texture2DArray<float4> color_tiles;
[[vk::binding(210,0)]] Texture2DArray<float4> color7_tiles;
[[vk::binding(211,0)]] Texture2DArray<float4> nog_tiles;
[[vk::binding(212,0)]] SamplerState tile_wrap;
[[vk::binding(213,0)]] Texture2DArray<float4> decal_masks;

float2 tile_uv(Texture2DArray<float4> atlas, uint size, float2 uv) {
    uint w, h, count;
    atlas.GetDimensions(w,h,count);
    return uv * float2(size & 65535, size >> 16) / float2(w,h);
}

float3 terrain_linear(float3 c) {
    return lerp(c / 12.92, pow(max((c+0.055)/1.055,0),2.4), step(0.04045,c));
}

float3 terrain_encoded(float3 c) {
    return lerp(12.92*c, 1.055*pow(max(c,0),1.0/2.4)-0.055, step(0.0031308,c));
}

float4 terrain_color_tile(uint color_id, uint size, float2 st) {
    float4 color;
    if ((color_id & 0x80000000u) != 0) {
        color = color7_tiles.SampleLevel(tile_wrap,float3(tile_uv(color7_tiles,size,st),
        color_id&0x7fffffffu),0);
    } else {
        color = color_tiles.SampleLevel(tile_wrap,float3(tile_uv(color_tiles,size,st),color_id),0);
    }
    return color;
}

float3 terrain_unpack(float4 packed, uint control, out float gloss) {
    gloss = (packed.r*(control&255)+((control>>8)&255))/255.0;
    float2 ga = (packed.ga - 0.5) * (((control >> 16)&255)/255.0);
    float2 delta = float2(ga.x+ga.y,ga.x-ga.y);
    return normalize(float3(delta,1-dot(abs(delta),1.0.xx)));
}

void terrain_decals(float2 xy, float2 uv, inout float3 base, inout float3 slope,
                    inout float gloss, inout float ao) {
    uint2 cell = min(uint2(uv*32),31);
    uint index = surface[7]+cell.y*32+cell.x;
    uint end = surface[index+1];
    [loop] for (uint i=surface[index]; i<end; ++i) {
        uint d = surface[i];
        float2 delta = xy-asfloat(uint2(surface[d],surface[d+1]));
        float2 st = 0.5 + float2(dot(delta,asfloat(uint2(surface[d+2],surface[d+3]))),
                                dot(delta,asfloat(uint2(surface[d+4],surface[d+5]))));
        if (any(st<0) || any(st>1)) continue;
        float opacity = decal_masks.SampleLevel(tile_wrap,float3(tile_uv(decal_masks,surface[d+9],st),surface[d+8]),0).r;
        float4 tint = asfloat(uint4(surface[d+10],surface[d+11],surface[d+12],surface[d+13]));
        if (tint.a != 0) opacity *= tint.a;
        if (opacity <= 0) continue;
        float3 color = terrain_color_tile(surface[d+6],surface[d+7],st).rgb;
        float gray = 2.5 * dot(color,float3(0.2126,0.7152,0.0722));
        color = lerp(gray.xxx,color,asfloat(surface[d+14])) * tint.rgb;
        base = terrain_linear(lerp(terrain_encoded(base),terrain_encoded(color),opacity));
        if (surface[d+15] != 0xffffffffu) {
            float4 packed = nog_tiles.SampleLevel(tile_wrap,float3(tile_uv(nog_tiles,surface[d+16],st),surface[d+15]),0);
            float g;
            float3 local = terrain_unpack(packed,surface[d+17],g);
            float2 axis = normalize(asfloat(uint2(surface[d+18],surface[d+19])));
            local.xy *= 1-2*float2(surface[d+20]&1,surface[d+20]>>1);
            local.xy = local.x*axis + local.y*float2(axis.y,-axis.x);
            slope = lerp(slope,local,opacity);
            gloss = lerp(gloss,g,opacity);
            ao = lerp(ao,packed.b,opacity);
        }
    }
}

// 在四个离散层号上采样，插值发生在各层属性求值之后。
void terrain_surface(float2 xy, inout float3 base, inout float3 normal, inout float gloss, inout float occlusion) {
    float2 uv = (xy-asfloat(uint2(surface[0],surface[1]))) / asfloat(uint2(surface[2],surface[3]));
    if (any(uv < 0) || any(uv > 1)) return;
    uint side = surface[4];
    uint layer = 0xffffffffu;
    float2 texel = 0;
    [loop] while (side > 0) {
        uint2 cell = min(uint2(uv*side),side-1);
        layer = surface[8 + (side*side-1)/3 + cell.y*side + cell.x];
        if (layer != 0xffffffffu) {
            texel = (uv*side - cell)*256.0 + 2.0;
            break;
        }
        side >>= 1;
    }
    if (layer == 0xffffffffu) return;
    float2 f = frac(texel);
    float3 rgb = 0, slope = 0;
    float total = 0, gloss_sum = 0, ao_sum = 0;
    [unroll] for (uint i=0; i<4; i++) {
        uint2 offset = uint2(i&1,i>>1);
        float2 weights = lerp(1-f,f,float2(offset));
        float weight = weights.x*weights.y;
        int4 address = int4(int2(texel)+offset+uint2(0,layer >> 16),layer & 65535u,0);
        uint id = uint(page_ids.Load(address)*255+0.5);
        if (id == 255) id = 0;
        if (id >= surface[5] || weight == 0) continue;
        uint row = surface[6]+id*12;
        uint color_id = surface[row+8];
        if (color_id == 0xffffffffu) continue;
        float2 u = asfloat(uint2(surface[row],surface[row+1]));
        float2 v = asfloat(uint2(surface[row+2],surface[row+3]));
        float2 st = float2(dot(xy,u),dot(xy,v));
        float4 color = terrain_color_tile(color_id,surface[row+10],st);
        float3 tint = page_colors.Load(address).rgb * 2;
        float3 c = terrain_encoded(color.rgb);
        rgb += weight * terrain_linear(saturate(c * lerp(tint,1.0.xxx,c)));
        uint normal_id = surface[row+9];
        float3 n = float3(0,0,1);
        float ao = 1, g = 0;
        if (normal_id != 0xffffffffu) {
            float4 packed = nog_tiles.SampleLevel(tile_wrap,float3(tile_uv(nog_tiles,surface[row+11],st),normal_id),0);
            uint control = surface[row+6];
            float3 local = terrain_unpack(packed,control,g);
            float scale = asfloat(surface[row+5]);
            if (scale > 0) n = float3((local.x*u+local.y*v)/scale,local.z);
            ao = packed.b;
        }
        slope += n * weight;
        gloss_sum += weight*g;
        ao_sum += weight*ao;
        total += weight;
    }
    if (total > 0) {
        base = rgb / total;
        gloss = gloss_sum / total;
        occlusion = ao_sum / total;
        slope /= total;
        terrain_decals(xy,uv,base,slope,gloss,occlusion);
        float3 tangent = mul((float3x3)terrain.model,float3(slope.xy,0));
        tangent /= max(length(terrain.model[0].xyz),1e-8);
        normal = normalize(normal*max(slope.z,0.001) + tangent-normal*dot(normal,tangent));
    }
}
#endif
float4 terrain_color(TerrainVertex input, uint primitive : SV_PrimitiveID,
#ifdef FF_MULTISAMPLE
                     uint sample_id : SV_SampleIndex,
#endif
                     out uint4 identity : SV_Target1) : SV_Target0 {
    terrain_clip(input.uv);
    identity = uint4(0xffffffffu, 1, input.id, primitive);
#ifdef FF_MULTISAMPLE
    FFVisibility visibility = ff_read_visibility(input.position,sample_id);
#else
    FFVisibility visibility = ff_read_visibility(input.position,0);
#endif
    float3 n = normalize(input.normal);
    float3 albedo = 0.18.xxx;
    float gloss = 0, ao = 1;
#ifdef FF_TERRAIN_SURFACE
    terrain_surface(terrain.domain.xy + input.uv * terrain.domain.z,albedo,n,gloss,ao);
#endif
    if (terrain.options.x == 2 || terrain.options.y == 3) return float4(n * 0.5 + 0.5,1);
    if (terrain.options.x == 3) return float4((1.0 - saturate(gloss)).xxx,1);
    if (terrain.options.x == 4) return float4(0.04.xxx,1);
    if (terrain.options.x == 5) return float4(ao.xxx,1);
    if (terrain.options.x == 6) return float4(0,0,0,1);
    if (terrain.options.x == 7) return float4(visibility.factors.xxx,1);
    if (terrain.options.x == 11) return float4(visibility.factors.yyy,1);
    if (terrain.options.x == 1 || terrain.options.y == 1) return float4(albedo,1);
    Surface s = (Surface)0;
    s.world_position = input.world;
    s.world_normal = normalize(input.normal);
    s.front_facing = true;
    s.view_dir = normalize(frame.camera_exposure.xyz - input.world);
    scene_vertex_sky_irradiance(s.world_position,s.world_normal,0,s.vertex_irradiance,s.irradiance_highlight);
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.normal = n;
    response.diffuse = albedo;
    response.f0 = 0.04.xxx;
    response.roughness = 1.0 - saturate(gloss);
    response.occlusion = ao;
    FFContributions light = ff_lighting(s,response,uint2(input.position.xy),visibility);
    return float4(light.coefficient * albedo + light.residual,1);
}
