// 方形等面积半球参数化。行向量为图块右、下和朝向。
float3x3 atlas_basis(float2 p) {
    float m = max(abs(p.x),abs(p.y));
    if (m < 1e-6) return float3x3(1,0,0, 0,1,0, 0,0,1);
    float2 dir = normalize(p);
    float3 n = float3(dir * (m * sqrt(2.0 - m*m)), 1.0 - m*m);
    float3 right = float3(-dir.y,dir.x,0);
    return float3x3(right,cross(right,n),n);
}

float2 atlas_size(float3 n) {
    return float2(params.extent.x, length(n.xy)*params.extent.y + abs(n.z)*params.extent.x);
}

VertexOutput atlas_vertex(VertexInput input) {
    uint index = uint(round(input.color.r * 255.0)) & 15u;
    if (params.extent.w == 1.0) {
        float2 v = (float2(index & 1u,(index >> 1u) & 1u)*2.0-1.0)*params.extent.xy;
        int axis = int(params.center.w);
        float3 corner = axis == 0 ? float3(0,v) : axis == 1 ? float3(-v.x,0,v.y) : float3(v,0);
        input.position.xyz = params.center.xyz + corner;
        return engine_vertex_values(input);
    }
    float4x4 instance = engine_columns4(input.instance0,input.instance1,input.instance2,input.instance3);
    float4x4 object = mul(frame.model,instance);
    float3 eye = frame.camera_exposure.xyz - mul(object,float4(params.center.xyz,1)).xyz;
    float3 ray = mul(eye,(float3x3)object);
    ray.z = max(1e-6,ray.z);
    float2 xy = normalize(ray).xy * 0.9999;
    float r = sqrt(1.0 - sqrt(saturate(1.0 - dot(xy,xy))));
    float2 p = xy * (r / max(max(abs(xy.x),abs(xy.y)),1e-8));
    float3x3 basis = atlas_basis(p);
    float count = params.extent.w;
    float2 grid = (0.5 + 0.5*p)*(count-1);
    int2 tile = int2(round(grid));
    float3 v = load_contour(int2(index,tile.x + tile.y*int(count)),0).rgb;
    float3 offset = float3((v.xy*2.5-1.25)*atlas_size(basis[2]),(v.z*2.0-1.0)*params.extent.z);
    input.position.xyz = params.center.xyz + mul(offset,basis);
    VertexOutput result = engine_vertex_values(input);
    result.uv = grid;
    return result;
}

MaterialAttributes evaluate_material(Surface s) {
    float count = params.extent.w;
    float2 grid = s.uv;
    float4 winner;
    float2 uv;
    if (count == 1.0) {
        uv = grid;
        winner = sample_direction(uv);
        winner.xyz = winner.xyz*2.0-1.0;
    } else {
        float2 lo = min(floor(grid),count-2);
        float2 a = lo + step(floor((count-1)*0.5),grid);
        float2 b = 2*lo+1-a;
        float2 c = float2(a.x,b.y);
        float2 d = float2(b.x,a.y);
        c = distance(grid,c) < distance(grid,d) ? c : d;
        float2 delta = abs(grid-c);
        float3 weight = saturate(float3(delta.yx,1-delta.x-delta.y)-0.1);
        weight /= dot(weight,float3(1,1,1));
        float3 view = mul(s.view_dir,s.object_to_world);
        float3 local_position = s.model_position - params.center.xyz;
        float best = -1.0;
        winner = float4(0,0,1,0);
        uv = 0;
        [unroll] for (uint i=0; i<3; ++i) {
            float2 tile = i==0 ? a : i==1 ? b : c;
            float3x3 basis = atlas_basis(tile*(2.0/(count-1))-1.0);
            float3 v = mul(basis,view);
            float3 q = mul(basis,local_position);
            float2 slope = v.xy/max(0.001,v.z);
            float2 scale = 0.5/atlas_size(basis[2]);
            float2 local = (q.xy - slope*q.z)*scale;
            float2 base = (tile+0.5+local)/count;
            float depth = sample_distance_field(base).r*2.0-1.0;
            float4 dir = sample_direction(base+slope*(depth*params.extent.z/count)*scale);
            float3 normal = dir.xyz*2.0-1.0;
            float score = weight[i]*dir.a*dot(view,normal);
            if (weight[i] > 0 && score > best && all(abs(local)<=0.5)) {
                winner = float4(normal,dir.a);
                best = score;
                uv = base;
            }
        }
    }
    float3 color = sample_color(uv).rgb;
    float reflectance = sample_reflectance(uv).r;
    float metal = saturate(reflectance-0.1)/0.9;
    MaterialAttributes result = (MaterialAttributes)0;
    result.diffuse = saturate((1.0-metal)*color);
    result.f0 = saturate(metal*color+min(reflectance,0.1));
    result.normal = normalize(mul(s.object_to_world,winner.xyz));
    result.roughness = 1.0;
    result.occlusion = 1.0;
    result.opacity = winner.w;
    return result;
}
