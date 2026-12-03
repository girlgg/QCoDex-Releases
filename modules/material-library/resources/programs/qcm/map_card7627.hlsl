// Exact program IO and complete value records.
struct Card7627VertexInput {
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(3)]] float4 source_uv01 : TEXCOORD3;
    [[vk::location(9)]] float4 instance0 : TEXCOORD9;
    [[vk::location(10)]] float4 instance1 : TEXCOORD10;
    [[vk::location(11)]] float4 instance2 : TEXCOORD11;
    [[vk::location(12)]] float4 instance3 : TEXCOORD12;
    // Typed F0 +5c low nibble/scale nibble and original +60 half2.
    [[vk::location(19)]] float4 card_source0 : TEXCOORD19;
    // +5c bytes B3/B2/B1 minus128, each exact integer float.
    [[vk::location(20)]] float4 card_source1 : TEXCOORD20;
    // Mandatory primary QTangent +48 word, losslessly split into u16 lanes.
    [[vk::location(21)]] float4 card_source2 : TEXCOORD21;
};
struct Card7627Varyings {
    float4 clip_position : SV_Position;
    [[vk::location(0)]] float3 reference_world_position : TEXCOORD0;
    [[vk::location(1)]] sample float2 colour_uv : TEXCOORD1;
    [[vk::location(2)]] sample float3 raw_geometric_normal : TEXCOORD2;
    [[vk::location(3)]] float2 depth_season : TEXCOORD3;
    [[vk::location(4)]] float2 coverage_centre_uv : TEXCOORD4;
    [[vk::location(5)]] nointerpolation float3 effective_column0 : TEXCOORD5;
    [[vk::location(6)]] nointerpolation float3 effective_column1 : TEXCOORD6;
    [[vk::location(7)]] nointerpolation float3 effective_column2 : TEXCOORD7;
    [[vk::location(8)]] nointerpolation float2 coverage_tile : TEXCOORD8;
};
struct Card7627Basis {
    float3 c0;
    float3 c1;
    float3 c2;
};
Card7627Varyings Card7627Varyings_make(float4 clip_position, float3 reference_world_position, float2 colour_uv, float3 raw_geometric_normal, float2 depth_season, float2 coverage_centre_uv, float3 effective_column0, float3 effective_column1, float3 effective_column2, float2 coverage_tile);
Card7627Basis Card7627Basis_make(float3 c0, float3 c1, float3 c2);
float3 card7627_apply_columns(Card7627Basis b, float3 v);
Card7627Basis card7627_card_basis(float3 bytes_minus128);
float3 card7627_primary_raw_normal(float2 split_word);
float card7627_round_even(float x);
float2 card7627_select_tile(float3 d, float tile_count);
Card7627Basis card7627_tile_basis(float2 tile, float tile_count);
Card7627Varyings card106b_fixed_axis_vertex(Card7627VertexInput input);
Card7627Varyings card7627_vertex(Card7627VertexInput input);
uint2 card7627_resident_dimensions();
int card7627_native_mip(float2 uv_dx, float2 uv_dy);
float card7627_sqrt_bits(float x);
float3 card7627_seasonal_albedo(float3 albedo, float mask, float season);
SurfaceLitAttributes evaluate_material(Surface s);
uint evaluate_coverage(Surface s);
Surface card7627_surface(Card7627Varyings input, bool front_facing);
EngineFragmentOutput card7627_fragment(Card7627Varyings input, bool front_facing : SV_IsFrontFace);
float4 card7627_wire(Card7627Varyings input) : SV_Target0;
uint2 map_card7627_texture_dimensions(Texture2D<float4> image,uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint2(w,h); }
// Bounded original profile: colour PSa5f3c984 / VSf8a30114 and independently
// proved prepass PS73c13d1f / VS18cd104f. Exact GI/source/material/input gates
// are FF25-private. This is an offline reference projection, not native
// runtime CB2/CB3, camera-relative rounding, wind or weather reproduction.
// Full native evidence: card-three-fragment-v1-local-coverage-contract,
// card-primary-qtangent-source-v1, card-frame-instance-source-contract-v1.



// Nine locations, 23 components. Original sample6 colour UV / rawN and
// center2 depth/season / prepass UV stay distinct on actual MSAA4 and MSAA1.
// Original rotation and prepass tile are flat1, not ordinary vertex colour.

Card7627Varyings Card7627Varyings_make(float4 clip_position, float3 reference_world_position, float2 colour_uv, float3 raw_geometric_normal, float2 depth_season, float2 coverage_centre_uv, float3 effective_column0, float3 effective_column1, float3 effective_column2, float2 coverage_tile) { Card7627Varyings result_struct = {clip_position, reference_world_position, colour_uv, raw_geometric_normal, depth_season, coverage_centre_uv, effective_column0, effective_column1, effective_column2, coverage_tile}; return result_struct; }


Card7627Basis Card7627Basis_make(float3 c0, float3 c1, float3 c2) { Card7627Basis result_struct = {c0, c1, c2}; return result_struct; }

float3 card7627_apply_columns(Card7627Basis b, float3 v) {
    // Original column0 mul, column1 FMad, column2 FMad order. Do not transpose.
    precise float3 first = v.x * b.c0;
    precise float3 second = mad(((float3)(v.y)), b.c1, first);
    return mad(((float3)(v.z)), b.c2, second);
}

Card7627Basis card7627_card_basis(float3 bytes_minus128) {
    // Native VS L526-555. No normalization of the byte quaternion.
    precise float3 q = bytes_minus128 * asfloat(0x3c010204u);
    precise float w = sqrt(max(1.0 - dot(q, q), 0.0));
    precise float dy = q.y * 2.0;
    precise float yy = q.y * dy;
    precise float dz = q.z * 2.0;
    precise float zz = q.z * dz;
    precise float dx = q.x * 2.0;
    precise float xy = dx * q.y;
    precise float zw = dz * w;
    precise float xz = dx * q.z;
    precise float yw = dy * w;
    precise float xx = q.x * dx;
    precise float yz = q.z * dy;
    precise float xw = dx * w;
    return Card7627Basis_make(
        float3((1.0 - yy) - zz, xy + zw, xz - yw),
        float3(xy - zw, (1.0 - xx) - zz, yz + xw),
        float3(xz + yw, yz - xw, (1.0 - xx) - yy));
}

float3 card7627_primary_raw_normal(float2 split_word) {
    // Native VS L415-456, L467-475: direct third QTangent column, not the
    // CPU f64 tangent-cross-bitangent or desktop's normalized Vertex.normal.
    uint word = uint(split_word.x) | (uint(split_word.y) << 16u);
    precise float a = float(word & 1023u) * asfloat(0x3ab53240u)
        + asfloat(0xbf3504f3u);
    precise float b = float((word >> 10u) & 1023u) * asfloat(0x3ab53240u)
        + asfloat(0xbf3504f3u);
    precise float c = float((word >> 20u) & 511u) * asfloat(0x3b355fa3u)
        + asfloat(0xbf3504f3u);
    precise float d = sqrt(1.0 - clamp(dot(float3(a, b, c), float3(a, b, c)), 0.0, 1.0));
    precise float4 q = float4(a, b, c, d);
    switch (word >> 30u) {
        case 0u: { q = float4(d, a, b, c);  break; }
        case 1u: { q = float4(a, d, b, c);  break; }
        case 2u: { q = float4(a, b, d, c);  break; }
        default: { break; }
    }
    precise float dy = q.y * 2.0;
    precise float yy = dy * q.y;
    precise float nx = (q.w * q.y + q.z * q.x) * 2.0;
    precise float ny = (dy * q.z) - q.w * (q.x * 2.0);
    // Native names q229=x, q230=y, q231=z, q232=w: %256 is 1-2*x*x-2*y*y.
    // Keep the direct expression explicit rather than a normal matrix/cross.
    precise float native_nz = (1.0 - (q.x * 2.0) * q.x) - yy;
    return float3(nx, ny, native_nz);
}

float card7627_round_even(float x) {
    // Original Round_ne: the selected tile is nonnegative and bounded0..7.
    precise float lo = floor(x);
    precise float fraction = x - lo;
    if (fraction < 0.5) { return lo; }
    if (fraction > 0.5) { return lo + 1.0; }
    return lo + float(uint(lo) & 1u);
}

float2 card7627_select_tile(float3 d, float tile_count) {
    // Native VS L696-734, retaining its hemisphere->square mapping.
    precise float3 clamped = float3(d.xy, max(asfloat(0x358637bdu), d.z));
    precise float inv_length = rsqrt(dot(clamped, clamped));
    precise float2 xy = (clamped.xy * inv_length) * asfloat(0x3f7ff972u);
    precise float radius = sqrt(xy.x * xy.x + xy.y * xy.y);
    // Native divides0/0 at the exact pole. This explicit finite reference
    // policy selects the centre; it is not evidence of a native default.
    precise float2 grid = ((float2)(0.5));
    if (radius > 0.0) {
        precise float root = sqrt(1.0 - radius * radius);
        precise float factor = sqrt(1.0 - root) / radius;
        precise float2 disk = xy * factor;
        precise float denominator = max(abs(disk.x), abs(disk.y));
        if (denominator > 0.0) {
            precise float ratio = (radius * factor) / denominator;
            grid = (disk * ratio) * 0.5 + ((float2)(0.5));
        }
    }
    precise float2 selected = grid * (tile_count - 1.0);
    return float2(card7627_round_even(selected.x), card7627_round_even(selected.y));
}

Card7627Basis card7627_tile_basis(float2 tile, float tile_count) {
    // Native VS reconstructs columns X/Y/Z and bypasses the odd centre tile.
    if (qcm_card_grid_center(tile, tile_count)) {
        return Card7627Basis_make(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0));
    }
    precise float2 q = (tile * 2.0) / (tile_count - 1.0) - ((float2)(1.0));
    precise float max_abs = max(abs(q.x), abs(q.y));
    precise float ratio = max_abs / sqrt(q.x * q.x + q.y * q.y);
    precise float square_radius = max_abs * max_abs;
    precise float root = sqrt(2.0 - square_radius);
    precise float3 z = float3((q * ratio) * root, 1.0 - square_radius);
    precise float3 x_raw = float3(-z.y, z.x, 0.0);
    precise float3 x = x_raw * rsqrt(dot(x_raw, x_raw));
    precise float3 y = float3(z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x);
    return Card7627Basis_make(x, y, z);
}

// Independently proved original VSacb314 fixed-axis CARD path.
// C61.w1 / C62.w literal0,1,2 / PS106b and pre6f796+26fc only.
// No T49 texture/resource/selector is read in this branch. Original frame
// writer and Q rounding are not recovered: the positive-uniform affine is
// the same explicit offline reference-pose policy as the existing path.
Card7627Varyings card106b_fixed_axis_vertex(Card7627VertexInput input) {
    float4x4 affine = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    Card7627Basis a = Card7627Basis_make(engine_column4(affine, 0u).xyz, engine_column4(affine, 1u).xyz, engine_column4(affine, 2u).xyz);
    precise float source_scale = length(a.c0);
    Card7627Basis q_preview = Card7627Basis_make(a.c0 / source_scale, a.c1 / source_scale, a.c2 / source_scale);
    precise float preview_scale = length(engine_column4(frame.model, 0u).xyz);
    Card7627Basis preview_rotation = Card7627Basis_make(engine_column4(frame.model, 0u).xyz / preview_scale,
        engine_column4(frame.model, 1u).xyz / preview_scale, engine_column4(frame.model, 2u).xyz / preview_scale);
    Card7627Basis card = card7627_card_basis(input.card_source1.xyz);
    precise float n = (input.card_source0.y * asfloat(0x3d888889u)) * 3.0;
    Card7627Basis scaled_card = Card7627Basis_make(card.c0 * n, card.c1 * n, card.c2 * n);
    precise float3 centre_local = float3(input.position.x - input.card_source0.z, input.position.y, input.position.z - input.card_source0.w);
    precise float4 size = asfloat(params.c61);
    float2x3 axes = qcm_card_fixed_axes(size.xy, int(asfloat(params.c62.w)));
    uint corner = uint(input.card_source0.x);
    precise float sign0 = float((corner << 1u) & 2u) - 1.0;
    precise float sign1 = float(corner & 2u) - 1.0;
    // Native acb %427..450: bias, axis0, axis1, scaled-card columns, centre.
    precise float3 first = asfloat(params.c62.xyz) + sign0 * axes[0];
    precise float3 local_card = first + sign1 * axes[1];
    precise float3 local_offset = card7627_apply_columns(scaled_card, local_card);
    precise float3 source_local = mad(((float3)(1.0)), centre_local, local_offset);
    precise float3 source_position = card7627_apply_columns(a, source_local) + engine_column4(affine, 3u).xyz;
    precise float3 world = (mul(frame.model, float4(source_position, 1.0))).xyz;
    Card7627Basis basis = Card7627Basis_make(
        card7627_apply_columns(preview_rotation, card7627_apply_columns(q_preview, card.c0)),
        card7627_apply_columns(preview_rotation, card7627_apply_columns(q_preview, card.c1)),
        card7627_apply_columns(preview_rotation, card7627_apply_columns(q_preview, card.c2)));
    precise float3 local_raw_n = card7627_primary_raw_normal(input.card_source2.xy);
    precise float3 raw_n = card7627_apply_columns(preview_rotation, card7627_apply_columns(q_preview, local_raw_n));
    // Original +44 native half2 must be verified against uploaded generic UV0
    // by the FF25 provider; +60 remains an independent centre-position leaf.
    precise float2 uv = input.source_uv01.xy;
    // Native CARD depth/tile are literal0, not T48 depth or lightingdelta0.
    // Shared PS106b still consumes T48.R for signed virtual lighting depth.
    return Card7627Varyings_make(mul(frame.view_projection, float4(world, 1.0)), world,
        uv, raw_n, float2(0.0, params.reference_season), uv,
        basis.c0, basis.c1, basis.c2, ((float2)(0.0)));
}

Card7627Varyings card7627_vertex(Card7627VertexInput input) {
    if (params.card_vertex_mode == 1u) { return card106b_fixed_axis_vertex(input); }
    float4x4 affine = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    Card7627Basis a = Card7627Basis_make(engine_column4(affine, 0u).xyz, engine_column4(affine, 1u).xyz, engine_column4(affine, 2u).xyz);
    precise float source_scale = length(a.c0);
    // Explicit affine-Q approximation: remove the same source uniform scale
    // from all columns. Never use inverse transpose or normalize each axis.
    // Original u16 instance Q and CPU/native rounding remain unverified.
    Card7627Basis q_preview = Card7627Basis_make(a.c0 / source_scale, a.c1 / source_scale, a.c2 / source_scale);
    precise float preview_scale = length(engine_column4(frame.model, 0u).xyz);
    Card7627Basis preview_rotation = Card7627Basis_make(engine_column4(frame.model, 0u).xyz / preview_scale,
        engine_column4(frame.model, 1u).xyz / preview_scale, engine_column4(frame.model, 2u).xyz / preview_scale);
    Card7627Basis card = card7627_card_basis(input.card_source1.xyz);
    precise float n = (input.card_source0.y * asfloat(0x3d888889u)) * 3.0;
    Card7627Basis b = Card7627Basis_make(card7627_apply_columns(a, card.c0) * n,
        card7627_apply_columns(a, card.c1) * n, card7627_apply_columns(a, card.c2) * n);
    precise float3 centre_local = float3(input.position.x - input.card_source0.z, input.position.y, input.position.z - input.card_source0.w);
    precise float3 centre_source = card7627_apply_columns(a, centre_local) + engine_column4(affine, 3u).xyz;
    precise float3 eye_source = engine_source_position(frame.camera_exposure.xyz);
    precise float3 toward_eye = eye_source - centre_source;
    precise float3 d = float3(dot(b.c0, toward_eye), dot(b.c1, toward_eye), dot(b.c2, toward_eye))
        - asfloat(params.c62.xyz);
    precise float4 size = asfloat(params.c61);
    precise float2 tile = card7627_select_tile(d, size.w);
    Card7627Basis tile_basis = card7627_tile_basis(tile, size.w);
    // Native L815-817 and output L1367-1368: tile.xy=(509,510), row=x+y*8.
    // T49 integer load requires actual full mip0; no generated UV wrapper.
    precise float4 table = card_t49_texture.Load(int3(int2(int(input.card_source0.x), int(tile.x + tile.y * size.w)), 0));
    precise float2 uv = (tile - ((float2)(0.125)) + table.rg * 1.25) / size.w;
    precise float depth = table.b * 2.0 - 1.0;
    precise float2 planar = table.rg * 2.5 - ((float2)(1.25));
    precise float height = size.y * sqrt(tile_basis.c2.x * tile_basis.c2.x + tile_basis.c2.y * tile_basis.c2.y)
        + abs(size.x * tile_basis.c2.z);
    precise float3 first = asfloat(params.c62.xyz) + tile_basis.c0 * (size.x * planar.x);
    precise float3 second = first + tile_basis.c1 * (height * planar.y);
    precise float3 local_card = second + tile_basis.c2 * (depth * size.z);
    precise float3 source_position = card7627_apply_columns(b, local_card) + centre_source;
    precise float3 world = (mul(frame.model, float4(source_position, 1.0))).xyz;
    Card7627Basis basis = Card7627Basis_make(
        card7627_apply_columns(preview_rotation, card7627_apply_columns(q_preview, card.c0)),
        card7627_apply_columns(preview_rotation, card7627_apply_columns(q_preview, card.c1)),
        card7627_apply_columns(preview_rotation, card7627_apply_columns(q_preview, card.c2)));
    precise float3 local_raw_n = card7627_primary_raw_normal(input.card_source2.xy);
    precise float3 raw_n = card7627_apply_columns(preview_rotation, card7627_apply_columns(q_preview, local_raw_n));
    // Original C81/live CB3 season producer is retained in metadata only.
    // reference_season=-1 is the separately declared offline season policy.
    return Card7627Varyings_make(mul(frame.view_projection, float4(world, 1.0)), world,
        uv, raw_n, float2(depth, params.reference_season), uv,
        basis.c0, basis.c1, basis.c2, tile);
}

uint2 card7627_resident_dimensions() {
    // Texture45 is slot1. Metrics.xy removes storage padding. The dimensions
    // are the selected resident image, not an assertion of native full extent.
    precise float2 padded = ((float2)(map_card7627_texture_dimensions(card_t45_texture, 0)));
    return ((uint2)(padded * engine_texture_metrics.values[1].xy));
}

int card7627_native_mip(float2 uv_dx, float2 uv_dy) {
    // PreL215-273/mainL525-574. Uncaptured cb3[368].w mip bias and cb2
    // derivative scales are explicitly1. Preserve native integer expression.
    uint2 dims = card7627_resident_dimensions();
    precise float u_dx = float(dims.x) * uv_dx.x;
    precise float u_dy = float(dims.x) * uv_dy.x;
    precise float v_dx = float(dims.y) * uv_dx.y;
    precise float v_dy = float(dims.y) * uv_dy.y;
    precise float a = v_dy * v_dy + v_dx * v_dx;
    precise float b = u_dy * u_dy + u_dx * u_dx;
    precise float c = v_dy * u_dy + v_dx * u_dx;
    precise float det = a * b - c * c;
    precise float trace = a + b;
    return ((8388608 - asint(trace)) + asint(det)) >> 24u;
}

float card7627_sqrt_bits(float x) {
    // Original PS seasonL916-970, positive finite UNORM samples including0.
    precise float inverse = asfloat(1597463174 - (asint(x) >> 1u));
    precise float a = inverse * x;
    precise float b = (inverse * 0.5) * a;
    return (1.5 - b) * a;
}

float3 card7627_seasonal_albedo(float3 albedo, float mask, float season) {
    // Preserve the independently proved native local function for future
    // parsed live inputs. The present negative reference season takes base.
    if (params.seasonal_enabled == 0u || season < 0.0) { return albedo; }
    precise float3 season_rgb = sample_card_t69_level(float2(season, 0.5), 0.0).rgb;
    if (!any(season_rgb != ((float3)(0.0)))) { return albedo; }
    precise float3 root_albedo = float3(card7627_sqrt_bits(albedo.r), card7627_sqrt_bits(albedo.g), card7627_sqrt_bits(albedo.b));
    precise float3 root_season = float3(card7627_sqrt_bits(season_rgb.r), card7627_sqrt_bits(season_rgb.g), card7627_sqrt_bits(season_rgb.b));
    precise float3 mapped = clamp(root_season + asfloat(params.c64.xyz)
        * (root_albedo - asfloat(params.c63.xyz)), ((float3)(0.0)), ((float3)(1.0)));
    return albedo + mask * (mapped * mapped - albedo);
}

SurfaceLitAttributes evaluate_material(Surface s) {
    precise float mip = float(card7627_native_mip(ddx_fine(s.uv), ddy_fine(s.uv)));
    precise float4 colour = sample_card_t44_level(s.uv, mip);
    precise float4 normal_sample = sample_card_t45_level(s.uv, mip);
    precise float4 side = float4(0.0, 0.0, 0.0, 1.0);
    if (params.side_enabled != 0u) {
        side = sample_card_t46_level(s.uv, mip);
    }
    precise float encoded_s = sample_card_t47_level(s.uv, mip).r;
    precise float3 albedo = colour.rgb;
    if (params.seasonal_enabled != 0u) {
        precise float season_mask = sample_card_t76_level(s.uv, mip).r;
        albedo = card7627_seasonal_albedo(colour.rgb, season_mask, s.material_values[4].w);
    }
    precise float3 local = normal_sample.rgb * 2.0 - ((float3)(1.0));
    Card7627Basis basis = Card7627Basis_make(s.material_values[1].xyz,
        s.material_values[2].xyz, s.material_values[3].xyz);
    precise float3 selected = card7627_apply_columns(basis, local);
    precise float3 face_normal = selected;
    if (!s.front_facing) {
        // Native PS L615-646; reflect using original raw geometric normal,
        // never the generic normalized geometric normal or a tangent frame.
        precise float3 geom_face = -s.material_values[0].xyz;
        face_normal = selected - (dot(geom_face, selected) * 2.0) * geom_face;
    }
    // Preview lighting normalization occurs only after the original reflection.
    precise float3 normal = normalize(face_normal);
    precise float metal = clamp(encoded_s - asfloat(0x3dcccccdu), 0.0, 1.0)
        * asfloat(0x3f8e38e4u);
    precise float3 f0 = clamp(metal * albedo + ((float3)(min(encoded_s, asfloat(0x3dcccccdu)))),
        ((float3)(0.0)), ((float3)(1.0)));
    // Native AO intensity cb3[370].x is uncaptured, explicitly1 in preview.
    uint ao_byte = (params.c64.w >> 8u) & 255u;
    precise float adjusted_ao = 1.0 + 1.0 * (side.a - 1.0);
    precise float ao = select(ao_byte == 0u, side.a, adjusted_ao);
    precise float3 direct_back = side.rgb;
    if (params.back_uses_native_diffuse != 0u) {
        // PS24c8 retains nativeCd in the final diffuse irradiance. Finite
        // preview projection, not the original dualsqrt/clamp/lighting order.
        direct_back = colour.rgb * side.rgb;
    }
    return SurfaceLitAttributes_make(albedo, encoded_s, colour.a, normal, true, ao,
        ((float3)(0.0)), 1.0, ((float3)(0.0)), 1.0, ((float3)(0.0)),
        ((float3)(0.0)), direct_back, ((float4)(0.0)), float4(f0, 1.0), surface_lit_side_defaults());
}

uint evaluate_coverage(Surface s) {
    // Independent original prepass UV centre, not the sample-qualified colour
    // UV. Full original mip/margin/T45.A curve is retained. Native CB2[15].w
    // packed sample pattern is unknown: actual engine MSAA4 offsets replace it.
    precise float2 uv = s.material_values[4].xy;
    precise float2 uv_dx = ddx_fine(uv);
    precise float2 uv_dy = ddy_fine(uv);
    int mip = card7627_native_mip(uv_dx, uv_dy);
    uint2 dims = card7627_resident_dimensions();
    precise float inverse_tiles = 1.0 / asfloat(params.c61.w);
    int margin_base = (mip << 23u) + 2130706432;
    precise float margin_x = asfloat(margin_base - asint(float(dims.x)));
    precise float margin_y = asfloat(margin_base - asint(float(dims.y)));
    precise float2 centre = inverse_tiles * (s.material_values[5].xy + ((float2)(0.5)));
    precise float2 extent = ((float2)(inverse_tiles * 0.5)) - float2(margin_x, margin_y);
    uint mask = 0u;
    for (uint i = 0u; i < 4u; i += 1u) {
        precise float2 offset = engine_sample_offset(4u, i);
        precise float2 first = uv + offset.x * uv_dx;
        precise float2 sample_uv = first + offset.y * uv_dy;
        precise float sampled = sample_card_t45_level(sample_uv, float(mip)).a;
        precise float alpha = select(any(abs(sample_uv - centre) > extent), 0.0, sampled);
        if (alpha >= asfloat(0x3f008081u)) { mask |= 1u << i; }
    }
    uint samples = max(frame.light_count.z, 1u);
    if (samples == 4u) { return mask; }
    // Explicit actualMSAA1 approximation: any original-style covered sample
    // keeps the single preview sample. No raw4bit mask in a 1-sample target.
    if (samples == 1u) { return select(mask != 0u, 0xffffffffu, 0u); }
    // Provider/renderer admission limits this explicit stage to actual1 or4.
    return 0u;
}

Surface card7627_surface(Card7627Varyings input, bool front_facing) {
    // Derivatives precede visibility/discard. Native local depth delta remains
    // signed inches; it affects both the lighting point and view direction.
    precise float lod = float(card7627_native_mip(ddx_fine(input.colour_uv), ddy_fine(input.colour_uv)));
    precise float depth = sample_card_t48_level(input.colour_uv, lod).r;
    precise float delta = asfloat(params.c61.z) * ((input.depth_season.x + 1.0) - depth * 2.0);
    precise float3 source_point = engine_source_position(input.reference_world_position);
    precise float3 source_eye = engine_source_position(frame.camera_exposure.xyz);
    // Scene/camera admission supplies a nondegenerate reference eye ray.
    // Apply the full affine to the signed native-inch offset. This preserves
    // its direction under frame axis rotation; no scalar-only point transform.
    precise float3 source_ray = normalize(source_point - source_eye);
    precise float3 world_offset = (mul(frame.model, float4(source_ray * delta, 0.0))).xyz;
    precise float3 position = input.reference_world_position + world_offset;
    precise float3 raw_n = input.raw_geometric_normal;
    float4 values[8] = {float4(raw_n, 0.0), float4(input.effective_column0, 0.0), float4(input.effective_column1, 0.0), float4(input.effective_column2, 0.0), float4(input.coverage_centre_uv, input.depth_season), float4(input.coverage_tile, 0.0, 0.0), ((float4)(0.0)), ((float4)(0.0))};
    // object axes are unused by this local master. They are identity rather
    // than a made-up original instance input; original basis travels above.
    float2 source_uv_layers[4] = {input.colour_uv, ((float2)(0.0)), ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {float4(1.0, 0.0, 0.0, 1.0), float4(1.0, 0.0, 0.0, 1.0), float4(1.0, 0.0, 0.0, 1.0)};
    return engine_stage_surface(position, normalize(raw_n), float4(1.0, 0.0, 0.0, 1.0), input.colour_uv, source_uv_layers, source_normal_transforms, values, ((float4)(1.0)), normalize(frame.camera_exposure.xyz - position), front_facing, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), 1.0);
}

EngineFragmentOutput card7627_fragment(Card7627Varyings input, bool front_facing : SV_IsFrontFace) {
    return engine_fragment(card7627_surface(input, front_facing));
}

float4 card7627_wire(Card7627Varyings input) : SV_Target0 {
    // Ordinary preview wire policy is independent of local cutout coverage.
    return float4(0.20, 0.23, 0.28, 1.0);
}