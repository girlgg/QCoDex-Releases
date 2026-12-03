// Exact program IO and complete value records.
struct Card0940VertexInput {
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(9)]] float4 instance0 : TEXCOORD9;
    [[vk::location(10)]] float4 instance1 : TEXCOORD10;
    [[vk::location(11)]] float4 instance2 : TEXCOORD11;
    [[vk::location(12)]] float4 instance3 : TEXCOORD12;
    [[vk::location(19)]] float4 card_source0 : TEXCOORD19;
    [[vk::location(20)]] float4 card_source1 : TEXCOORD20;
    [[vk::location(21)]] float4 card_source2 : TEXCOORD21;
};
struct Card0940Varyings {
    float4 clip_position : SV_Position;
    [[vk::location(0)]] float3 reference_world_position : TEXCOORD0;
    [[vk::location(1)]] sample float3 raw_geometric_normal : TEXCOORD1;
    [[vk::location(2)]] nointerpolation float3 column0 : TEXCOORD2;
    [[vk::location(3)]] nointerpolation float3 column1 : TEXCOORD3;
    [[vk::location(4)]] nointerpolation float3 column2 : TEXCOORD4;
    [[vk::location(5)]] nointerpolation float4 bary_tile0 : TEXCOORD5;
    [[vk::location(6)]] nointerpolation float4 tiles12 : TEXCOORD6;
    [[vk::location(7)]] noperspective sample float4 colour_ray0 : TEXCOORD7;
    [[vk::location(8)]] noperspective sample float4 colour_ray1 : TEXCOORD8;
    [[vk::location(9)]] noperspective sample float4 colour_ray2 : TEXCOORD9;
    [[vk::location(10)]] noperspective sample float3 colour_scales : TEXCOORD10;
    [[vk::location(11)]] noperspective float4 coverage_ray0 : TEXCOORD11;
    [[vk::location(12)]] noperspective float4 coverage_ray1 : TEXCOORD12;
    [[vk::location(13)]] noperspective float4 coverage_ray2 : TEXCOORD13;
    [[vk::location(14)]] noperspective float3 coverage_scales : TEXCOORD14;
};
struct Card0940Basis { float3 c0; float3 c1; float3 c2; };
struct Card0940Tiles {
    float2 tile0; float2 tile1; float2 tile2; float3 weights;
};
struct Card0940Ray { float4 value; float scale; bool valid; };
struct Card0940PreparedRay {
    float2 uv; float2 slope;
    float2 uv_dx; float2 uv_dy;
    float2 slope_dx; float2 slope_dy;
    int mip; bool valid;
};
struct Card0940Selection { float3 normal; float2 uv; int mip; bool valid; };
Card0940Varyings Card0940Varyings_make(float4 clip_position, float3 reference_world_position, float3 raw_geometric_normal, float3 column0, float3 column1, float3 column2, float4 bary_tile0, float4 tiles12, float4 colour_ray0, float4 colour_ray1, float4 colour_ray2, float3 colour_scales, float4 coverage_ray0, float4 coverage_ray1, float4 coverage_ray2, float3 coverage_scales);
Card0940Basis Card0940Basis_make(float3 c0, float3 c1, float3 c2);
float3 card0940_apply_columns(Card0940Basis b, float3 v);
Card0940Basis card0940_card_basis(float3 bytes_minus128);
float3 card0940_primary_raw_normal(float2 split_word);
float card0940_round_even(float x);
uint2 card0940_resident_dimensions();
float card0940_sqrt_bits(float x);
float3 card0940_seasonal_albedo(float3 albedo, float mask, float season);
bool card0940_finite3(float3 v);
bool card0940_finite4(float4 v);
bool card0940_valid_scalar(float v);
float3 card0940_forward();
float3 card0940_transpose_apply(Card0940Basis b, float3 v);
float2 card0940_square(float3 d);
Card0940Basis card0940_square_basis(float2 q);
Card0940Basis card0940_square_basis_unchecked(float2 q);
Card0940Tiles Card0940Tiles_make(float2 tile0, float2 tile1, float2 tile2, float3 weights);
Card0940Tiles card0940_neighbours(float2 square, float count);
Card0940Ray Card0940Ray_make(float4 value, float scale, bool valid);
Card0940Ray card0940_ray(float2 tile, float4 size, float ell, float3 eye, float3 local_card, float3 v, float3 g);
Card0940Varyings card0940_invalid_vertex();
Card0940Varyings card0940_vertex(Card0940VertexInput input);
Card0940PreparedRay Card0940PreparedRay_make(float2 uv, float2 slope, float2 uv_dx, float2 uv_dy, float2 slope_dx, float2 slope_dy, int mip, bool valid);
Card0940PreparedRay card0940_prepare_ray(float4 ray, float scale);
Card0940Selection Card0940Selection_make(float3 normal, float2 uv, int mip, bool valid);
Card0940Selection card0940_select_colour(Card0940PreparedRay rays[3], float3 bary, Card0940Basis basis, float3 selector);
uint card0940_coverage(Card0940PreparedRay rays[3], float2 tiles[3], float3 bary, Card0940Basis basis, float3 selector);
SurfaceLitAttributes evaluate_material(Surface s);
uint evaluate_coverage(Surface s);
EngineFragmentOutput card0940_fragment(Card0940Varyings input, bool front_facing : SV_IsFrontFace);
float4 card0940_wire(Card0940Varyings input) : SV_Target0;
uint2 map_card_three_ray_texture_dimensions(Texture2D<float4> image,uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint2(w,h); }
// Exact PS3c847995/VS7677fefb and independent pre0b6b3c6e/VS2696f780.
// Original contract: card09404-admission-proposal-v1 SHA858c2748...87be4b.
// Static source pose/camera axis/season/sample pattern are explicit preview
// policies; uncaptured native CB2/CB3 writers and Q rounding remain unknown.
// Complete three-ray selection and prepass coverage do not reuse singleUV.



// 15 locations /53 floats. Centre/sample never share three-ray inputs.
// reference_season is fixed-1 uniform; native depthOffset is literal0.

Card0940Varyings Card0940Varyings_make(float4 clip_position, float3 reference_world_position, float3 raw_geometric_normal, float3 column0, float3 column1, float3 column2, float4 bary_tile0, float4 tiles12, float4 colour_ray0, float4 colour_ray1, float4 colour_ray2, float3 colour_scales, float4 coverage_ray0, float4 coverage_ray1, float4 coverage_ray2, float3 coverage_scales) { Card0940Varyings result_struct = {clip_position, reference_world_position, raw_geometric_normal, column0, column1, column2, bary_tile0, tiles12, colour_ray0, colour_ray1, colour_ray2, colour_scales, coverage_ray0, coverage_ray1, coverage_ray2, coverage_scales}; return result_struct; }


Card0940Basis Card0940Basis_make(float3 c0, float3 c1, float3 c2) { Card0940Basis result_struct = {c0, c1, c2}; return result_struct; }

float3 card0940_apply_columns(Card0940Basis b, float3 v) {
    // Original column0 mul, column1 FMad, column2 FMad order. Do not transpose.
    precise float3 first = v.x * b.c0;
    precise float3 second = mad(((float3)(v.y)), b.c1, first);
    return mad(((float3)(v.z)), b.c2, second);
}

Card0940Basis card0940_card_basis(float3 bytes_minus128) {
    // Native 0940 VS raw card quaternion; same bounded primitive as7627. No normalization of the byte quaternion.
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
    return Card0940Basis_make(
        float3((1.0 - yy) - zz, xy + zw, xz - yw),
        float3(xy - zw, (1.0 - xx) - zz, yz + xw),
        float3(xz + yw, yz - xw, (1.0 - xx) - yy));
}

float3 card0940_primary_raw_normal(float2 split_word) {
    // Native VS SSA229..256: direct third QTangent column, not the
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

float card0940_round_even(float x) {
    // Original Round_ne: the selected tile is nonnegative and bounded0..7.
    precise float lo = floor(x);
    precise float fraction = x - lo;
    if (fraction < 0.5) { return lo; }
    if (fraction > 0.5) { return lo + 1.0; }
    return lo + float(uint(lo) & 1u);
}

uint2 card0940_resident_dimensions() {
    // Texture45 is slot1. Metrics.xy removes storage padding. The dimensions
    // are the selected resident image, not an assertion of native full extent.
    precise float2 padded = ((float2)(map_card_three_ray_texture_dimensions(card_t45_texture, 0)));
    return ((uint2)(padded * engine_texture_metrics.values[1].xy));
}

float card0940_sqrt_bits(float x) {
    // Original PS seasonL916-970, positive finite UNORM samples including0.
    precise float inverse = asfloat(1597463174 - (asint(x) >> 1u));
    precise float a = inverse * x;
    precise float b = (inverse * 0.5) * a;
    return (1.5 - b) * a;
}

float3 card0940_seasonal_albedo(float3 albedo, float mask, float season) {
    // Preserve the independently proved native local function for future
    // parsed live inputs. The present negative reference season takes base.
    if (params.seasonal_enabled == 0u || season < 0.0) { return albedo; }
    precise float3 season_rgb = sample_card_t69_level(float2(season, 0.5), 0.0).rgb;
    if (!any(season_rgb != ((float3)(0.0)))) { return albedo; }
    precise float3 root_albedo = float3(card0940_sqrt_bits(albedo.r), card0940_sqrt_bits(albedo.g), card0940_sqrt_bits(albedo.b));
    precise float3 root_season = float3(card0940_sqrt_bits(season_rgb.r), card0940_sqrt_bits(season_rgb.g), card0940_sqrt_bits(season_rgb.b));
    precise float3 mapped = clamp(root_season + asfloat(params.c64.xyz)
        * (root_albedo - asfloat(params.c63.xyz)), ((float3)(0.0)), ((float3)(1.0)));
    return albedo + mask * (mapped * mapped - albedo);
}

bool card0940_finite3(float3 v) {
    return all(abs(v) <= ((float3)(asfloat(0x7f7fffffu))));
}

bool card0940_finite4(float4 v) {
    return all(abs(v) <= ((float4)(asfloat(0x7f7fffffu))));
}

bool card0940_valid_scalar(float v) {
    return abs(v) <= asfloat(0x7f7fffffu) && v != 0.0;
}

float3 card0940_forward() {
    // Explicit authored reference-camera axis, not a recovered native CB2
    // writer/CB3[136]. Source/world versions below remain coordinate-coherent.
    precise float4 near = mul(frame.inverse_view_projection, float4(0.0, 0.0, 0.0, 1.0));
    precise float4 far = mul(frame.inverse_view_projection, float4(0.0, 0.0, 1.0, 1.0));
    if (!card0940_valid_scalar(near.w) || !card0940_valid_scalar(far.w)) {
        return ((float3)(0.0));
    }
    precise float3 direction = far.xyz / far.w - near.xyz / near.w;
    if (!card0940_finite3(direction) || dot(direction, direction) == 0.0) {
        return ((float3)(0.0));
    }
    return normalize(direction);
}

float3 card0940_transpose_apply(Card0940Basis b, float3 v) {
    return float3(mad(b.c0.z, v.z, mad(b.c0.y, v.y, b.c0.x * v.x)), mad(b.c1.z, v.z, mad(b.c1.y, v.y, b.c1.x * v.x)), mad(b.c2.z, v.z, mad(b.c2.y, v.y, b.c2.x * v.x)));
}

float2 card0940_square(float3 d) {
    // Native7677 L739-765. Exact pole is undefined in native 0/0 mapping;
    // caller rejects it. Do not inherit7627's finite centre preview fallback.
    precise float3 v = float3(d.xy, max(asfloat(0x358637bdu), d.z));
    precise float2 xy = (v.xy * rsqrt(dot(v, v))) * asfloat(0x3f7ff972u);
    precise float radius = sqrt(xy.x * xy.x + xy.y * xy.y);
    precise float factor = sqrt(1.0 - sqrt(1.0 - radius * radius)) / radius;
    precise float2 disk = xy * factor;
    return disk * ((radius * factor) / max(abs(disk.x), abs(disk.y)));
}

Card0940Basis card0940_square_basis(float2 q) {
    // Native continuous square basis BEFORE tileRound. The identity branch
    // is the real native dot(square,square)<1e-6 branch, never a pole fix.
    if (dot(q, q) < asfloat(0x358637bdu)) {
        return Card0940Basis_make(float3(1.0, 0.0, 0.0),
            float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0));
    }
    return card0940_square_basis_unchecked(q);
}

Card0940Basis card0940_square_basis_unchecked(float2 q) {
    precise float m = max(abs(q.x), abs(q.y));
    precise float ratio = m / sqrt(q.x * q.x + q.y * q.y);
    precise float r2 = m * m;
    precise float3 z = float3((q * ratio) * sqrt(2.0 - r2), 1.0 - r2);
    precise float3 x_raw = float3(-z.y, z.x, 0.0);
    precise float3 x = x_raw * rsqrt(dot(x_raw, x_raw));
    precise float3 y = float3(z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x);
    return Card0940Basis_make(x, y, z);
}


Card0940Tiles Card0940Tiles_make(float2 tile0, float2 tile1, float2 tile2, float3 weights) { Card0940Tiles result_struct = {tile0, tile1, tile2, weights}; return result_struct; }

Card0940Tiles card0940_neighbours(float2 square, float count) {
    // Original689-768: oriented corners, distance diagonal, .1/.9 deadband,
    // and exact strict-maximum/tie order. Not bilinear or sorted generic UVs.
    precise float2 p = (square * 0.5 + ((float2)(0.5))) * (count - 1.0);
    precise float half = floor((count - 1.0) * 0.5);
    precise float2 low = floor(p);
    precise float2 high = low + ((float2)(1.0));
    precise float2 a = select(p < ((float2)(half)), low, high);
    precise float2 b = select(p < ((float2)(half)), high, low);
    precise float2 delta_a = p - float2(a.x, b.y);
    precise float2 delta_b = p - float2(b.x, a.y);
    bool first_diagonal = dot(delta_a, delta_a) < dot(delta_b, delta_b);
    precise float2 diagonal = select(first_diagonal, float2(a.x, b.y), float2(b.x, a.y));
    precise float2 residual = select(first_diagonal, abs(delta_a.yx), abs(delta_b.xy));
    precise float wa = clamp(residual.x - asfloat(0x3dcccccdu), 0.0, 1.0);
    precise float wb = clamp(residual.y - asfloat(0x3dcccccdu), 0.0, 1.0);
    precise float wc = clamp((asfloat(0x3f666666u) - residual.x) - residual.y, 0.0, 1.0);
    precise float inv_sum = 1.0 / ((wb + wa) + wc);
    precise float3 w = float3(inv_sum * wa, inv_sum * wb, inv_sum * wc);
    precise float2 tile0 = float2(a.x, a.y);
    precise float2 tile1 = float2(b.x, b.y);
    precise float2 tile2 = diagonal;
    precise float3 weights = float3(w.x, w.y, w.z);
    if (w.z > w.x && w.z > w.y) {
        tile0 = diagonal;
        tile1 = float2(b.x, b.y);
        tile2 = float2(a.x, a.y);
        weights = float3(w.z, w.y, w.x);
    } else if (w.y > w.x && w.y > w.z) {
        tile0 = float2(b.x, b.y);
        tile1 = float2(a.x, a.y);
        weights = float3(w.y, w.x, w.z);
    }
    if (weights.z > weights.y) {
        precise float2 old = tile1;
        tile1 = tile2;
        tile2 = old;
        weights = float3(weights.x, weights.z, weights.y);
    }
    return Card0940Tiles_make(tile0, tile1, tile2, weights);
}


Card0940Ray Card0940Ray_make(float4 value, float scale, bool valid) { Card0940Ray result_struct = {value, scale, valid}; return result_struct; }

Card0940Ray card0940_ray(float2 tile, float4 size, float ell, float3 eye, float3 local_card, float3 v, float3 g) {
    Card0940Basis basis = Card0940Basis_make(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0));
    if (!qcm_card_grid_center(tile, size.w)) {
        basis = card0940_square_basis_unchecked((tile * 2.0) / (size.w - 1.0) - ((float2)(1.0)));
    }
    precise float3 plane_centre = asfloat(params.c62.xyz) * ell;
    precise float numerator = dot(plane_centre - eye, basis.c2);
    precise float denominator = dot(v, basis.c2);
    if (!card0940_valid_scalar(denominator)) { return Card0940Ray_make(((float4)(0.0)), 1.0, false); }
    precise float3 shift = (numerator * v) / denominator;
    precise float height = sqrt(basis.c2.x * basis.c2.x + basis.c2.y * basis.c2.y) * size.y
        + abs(basis.c2.z * size.x);
    precise float x_length = size.x * ell;
    precise float y_length = height * ell;
    precise float projected = dot(shift, g);
    precise float3 direction = local_card - eye; // Native880..882 deliberately has no ell.
    precise float depth_direction = dot(direction, basis.c2);
    if (!card0940_valid_scalar(projected) || !card0940_valid_scalar(depth_direction)
        || !card0940_valid_scalar(x_length) || !card0940_valid_scalar(y_length)) {
        return Card0940Ray_make(((float4)(0.0)), 1.0, false);
    }
    precise float half_tile = (1.0 / size.w) * 0.5;
    precise float sx = half_tile / x_length;
    precise float sy = half_tile / y_length;
    precise float scale = -1.0 / projected;
    // First native candidate SSA842/865..869 has this mixed component order.
    // Later candidates preserve the same geometric leaves; their original
    // fast-FP reassociation is not asserted bit-identical to the preview.
    precise float3 point_value = float3((eye.x + shift.x) - plane_centre.x, (eye.y - plane_centre.y) + shift.y, (eye.z - plane_centre.z) + shift.z);
    precise float2 centre = (tile + ((float2)(0.5))) / size.w;
    precise float2 uv = float2(dot(point_value, basis.c0) * sx, dot(point_value, basis.c1) * sy) + centre;
    precise float2 ray = float2(dot(direction, basis.c0) * sx, dot(direction, basis.c1) * sy) / depth_direction;
    precise float4 value = float4(uv * scale, ray * scale);
    return Card0940Ray_make(value, scale, card0940_finite4(value) && card0940_valid_scalar(scale));
}

Card0940Varyings card0940_invalid_vertex() {
    // Explicit invalid-domain rejection: outside clip, no fabricated normal.
    return Card0940Varyings_make(float4(2.0, 2.0, 2.0, 1.0), ((float3)(0.0)),
        ((float3)(0.0)), ((float3)(0.0)), ((float3)(0.0)), ((float3)(0.0)),
        ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)),
        ((float4)(0.0)), ((float3)(1.0)), ((float4)(0.0)), ((float4)(0.0)),
        ((float4)(0.0)), ((float3)(1.0)));
}

Card0940Varyings card0940_vertex(Card0940VertexInput input) {
    float4x4 affine = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    Card0940Basis a = Card0940Basis_make(engine_column4(affine, 0u).xyz, engine_column4(affine, 1u).xyz, engine_column4(affine, 2u).xyz);
    precise float a_scale = length(a.c0);
    precise float n = (input.card_source0.y * asfloat(0x3d888889u)) * 3.0;
    precise float preview_scale = length(engine_column4(frame.model, 0u).xyz);
    if (!card0940_valid_scalar(a_scale) || !card0940_valid_scalar(preview_scale) || n <= 0.0) {
        return card0940_invalid_vertex();
    }
    Card0940Basis card = card0940_card_basis(input.card_source1.xyz);
    // Original n*card columns before the A multiplication. A is the declared
    // affine approximation; original u16Q and integer rebasing remain unknown.
    Card0940Basis b = Card0940Basis_make(card0940_apply_columns(a, card.c0 * n),
        card0940_apply_columns(a, card.c1 * n), card0940_apply_columns(a, card.c2 * n));
    precise float ell = length(b.c0);
    if (!card0940_valid_scalar(ell)) { return card0940_invalid_vertex(); }
    Card0940Basis c = Card0940Basis_make(b.c0 / ell, b.c1 / ell, b.c2 / ell);
    precise float3 local_centre = float3(input.position.x - input.card_source0.z, input.position.y, input.position.z - input.card_source0.w);
    precise float3 centre = card0940_apply_columns(a, local_centre) + engine_column4(affine, 3u).xyz;
    precise float3 eye = card0940_transpose_apply(c, engine_source_position(frame.camera_exposure.xyz) - centre);
    precise float3 d = eye - asfloat(params.c62.xyz);
    if (!card0940_finite3(d) || dot(d.xy, d.xy) == 0.0) { return card0940_invalid_vertex(); }
    precise float2 square = card0940_square(d);
    if (!all(abs(square) <= ((float2)(1.0)))) { return card0940_invalid_vertex(); }
    precise float4 size = asfloat(params.c61);
    Card0940Basis raster_basis = card0940_square_basis(square);
    precise float2 grid = (square * 0.5 + ((float2)(0.5))) * (size.w - 1.0);
    precise float2 raster_tile = float2(card0940_round_even(grid.x), card0940_round_even(grid.y));
    precise float4 table = card_t49_texture.Load(int3(int2(int(input.card_source0.x), int(raster_tile.x + raster_tile.y * size.w)), 0));
    precise float2 planar = table.rg * 2.5 - ((float2)(1.25));
    precise float height = size.y * sqrt(raster_basis.c2.x * raster_basis.c2.x + raster_basis.c2.y * raster_basis.c2.y)
        + abs(size.x * raster_basis.c2.z);
    precise float3 first = asfloat(params.c62.xyz) + raster_basis.c0 * (size.x * planar.x);
    precise float3 second = first + raster_basis.c1 * (height * planar.y);
    // T49.B genuinely moves the vertex. Literal0 CARD_DEPTH_OFFSET is separate.
    precise float3 local_card = second + raster_basis.c2 * ((table.b * 2.0 - 1.0) * size.z);
    precise float3 toward_eye = eye - local_card * ell;
    precise float3 world_forward = card0940_forward();
    precise float3 source_origin = engine_source_position(((float3)(0.0)));
    precise float3 source_forward = engine_source_position(world_forward) - source_origin;
    precise float3 camera_card = card0940_transpose_apply(c, -source_forward);
    if (!card0940_finite3(toward_eye) || !card0940_finite3(camera_card)
        || dot(toward_eye, toward_eye) == 0.0 || dot(camera_card, camera_card) == 0.0) {
        return card0940_invalid_vertex();
    }
    precise float3 v = normalize(toward_eye);
    precise float3 g = normalize(camera_card);
    Card0940Tiles tiles = card0940_neighbours(square, size.w);
    Card0940Ray ray0 = card0940_ray(tiles.tile0, size, ell, eye, local_card, v, g);
    Card0940Ray ray1 = Card0940Ray_make(((float4)(0.0)), 1.0, true);
    Card0940Ray ray2 = Card0940Ray_make(((float4)(0.0)), 1.0, true);
    if (tiles.weights.y > 0.0) { ray1 = card0940_ray(tiles.tile1, size, ell, eye, local_card, v, g); }
    if (tiles.weights.z > 0.0) { ray2 = card0940_ray(tiles.tile2, size, ell, eye, local_card, v, g); }
    if (!ray0.valid || !ray1.valid || !ray2.valid) { return card0940_invalid_vertex(); }
    precise float3 source = card0940_apply_columns(b, local_card) + centre;
    precise float3 world = (mul(frame.model, float4(source, 1.0))).xyz;
    Card0940Basis q = Card0940Basis_make(a.c0 / a_scale, a.c1 / a_scale, a.c2 / a_scale);
    Card0940Basis rotation = Card0940Basis_make(engine_column4(frame.model, 0u).xyz / preview_scale,
        engine_column4(frame.model, 1u).xyz / preview_scale, engine_column4(frame.model, 2u).xyz / preview_scale);
    Card0940Basis basis = Card0940Basis_make(card0940_apply_columns(rotation, card0940_apply_columns(q, card.c0)),
        card0940_apply_columns(rotation, card0940_apply_columns(q, card.c1)),
        card0940_apply_columns(rotation, card0940_apply_columns(q, card.c2)));
    precise float3 raw_n = card0940_apply_columns(rotation,
        card0940_apply_columns(q, card0940_primary_raw_normal(input.card_source2.xy)));
    precise float4 clip = mul(frame.view_projection, float4(world, 1.0));
    if (!card0940_finite3(world) || !card0940_finite3(raw_n) || !card0940_finite4(clip)
        || clip.w == 0.0 || !card0940_finite3(tiles.weights)) {
        return card0940_invalid_vertex();
    }
    precise float3 scales = float3(ray0.scale, ray1.scale, ray2.scale);
    return Card0940Varyings_make(clip, world,
        raw_n, basis.c0, basis.c1, basis.c2, float4(tiles.weights.xy, tiles.tile0),
        float4(tiles.tile1, tiles.tile2), ray0.value, ray1.value, ray2.value, scales,
        ray0.value, ray1.value, ray2.value, scales);
}


Card0940PreparedRay Card0940PreparedRay_make(float2 uv, float2 slope, float2 uv_dx, float2 uv_dy, float2 slope_dx, float2 slope_dy, int mip, bool valid) { Card0940PreparedRay result_struct = {uv, slope, uv_dx, uv_dy, slope_dx, slope_dy, mip, valid}; return result_struct; }

Card0940PreparedRay card0940_prepare_ray(float4 ray, float scale) {
    // Gradients are unconditional, before every visibility/winner branch.
    // A safe operand only prevents undefined GPU division; valid=false keeps
    // zero/invalid native denominators out of both material and coverage.
    bool divisor_ok = card0940_valid_scalar(scale);
    precise float divisor = select(divisor_ok, scale, 1.0);
    precise float2 uv = ray.xy / divisor;
    precise float2 slope = ray.zw / divisor;
    precise float2 uv_dx = ddx_fine(uv);
    precise float2 uv_dy = ddy_fine(uv);
    precise float2 slope_dx = ddx_fine(slope);
    precise float2 slope_dy = ddy_fine(slope);
    // Original cb3[368].w and distinct colourCB2[16].z/preCB2[15].z
    // derivative multipliers are uncaptured; the authored preview values1
    // retain the original Gram/bit arithmetic, not native runtime equality.
    precise float2 dims = ((float2)(card0940_resident_dimensions()));
    precise float udx = dims.x * uv_dx.x;
    precise float udy = dims.x * uv_dy.x;
    precise float vdx = dims.y * uv_dx.y;
    precise float vdy = dims.y * uv_dy.y;
    precise float a = vdy * vdy + vdx * vdx;
    precise float b = udy * udy + udx * udx;
    precise float c = vdy * udy + vdx * udx;
    precise float det = a * b - c * c;
    precise float trace = a + b;
    int mip = ((8388608 - asint(trace)) + asint(det)) >> 24u;
    bool valid = divisor_ok && card0940_finite4(ray)
        && card0940_finite4(float4(uv, slope))
        && card0940_finite4(float4(uv_dx, uv_dy))
        && card0940_finite4(float4(slope_dx, slope_dy))
        && card0940_finite3(float3(det, trace, c));
    return Card0940PreparedRay_make(uv, slope, uv_dx, uv_dy, slope_dx, slope_dy, mip, valid);
}


Card0940Selection Card0940Selection_make(float3 normal, float2 uv, int mip, bool valid) { Card0940Selection result_struct = {normal, uv, mip, valid}; return result_struct; }

Card0940Selection card0940_select_colour(Card0940PreparedRay rays[3], float3 bary, Card0940Basis basis, float3 selector) {
    // Original colour297..464 full loop: native normal is undef until a
    // score<1 winner; only RAW unshifted UV is saved. LAST active mip survives
    // even when that ray loses. Explicit invalid winner is rejected by caller.
    precise float score = 1.0;
    precise float3 normal = ((float3)(0.0));
    precise float2 uv = ((float2)(0.0));
    int last_mip = 0;
    bool winner = false;
    bool inputs_valid = true;
    precise float amplitude = asfloat(params.c61.z);
    for (uint k = 0u; k < 3u; k += 1u) {
        if (bary[k] > asfloat(0x358637bdu)) {
            last_mip = rays[k].mip;
            if (!rays[k].valid) { inputs_valid = false; continue; }
            precise float depth = sample_card_t48_level(rays[k].uv, float(last_mip)).r;
            precise float2 normal_uv = rays[k].uv + ((depth * 2.0 - 1.0) * amplitude) * rays[k].slope;
            if (!card0940_finite4(float4(normal_uv, depth, 0.0))) {
                inputs_valid = false; continue;
            }
            precise float4 sample_value = sample_card_t45_level(normal_uv, float(last_mip));
            precise float3 sampled_normal = card0940_apply_columns(basis, sample_value.rgb * 2.0 - ((float3)(1.0)));
            precise float candidate = (sample_value.a * bary[k]) * dot(selector, sampled_normal);
            if (!card0940_finite3(sampled_normal) || !card0940_finite4(sample_value)
                || !(abs(candidate) <= asfloat(0x7f7fffffu))) {
                inputs_valid = false; continue;
            }
            if (candidate < score) {
                score = candidate;
                normal = sampled_normal;
                uv = rays[k].uv;
                winner = true;
            }
        }
    }
    return Card0940Selection_make(normal, uv, last_mip,
        winner && inputs_valid && dot(normal, normal) > 0.0);
}

uint card0940_coverage(Card0940PreparedRay rays[3], float2 tiles[3], float3 bary, Card0940Basis basis, float3 selector) {
    // Original prePS1..495: each of4 samples independently selects the minimum
    // alpha*bary*normal dot across3 candidates, after depth shift and tile
    // margin. Four alpha values start0, scores1. Not a colouralpha threshold.
    precise float2 dims = ((float2)(card0940_resident_dimensions()));
    precise float inverse_tiles = 1.0 / asfloat(params.c61.w);
    precise float amplitude = asfloat(params.c61.z);
    precise float4 best_scores = ((float4)(1.0));
    precise float4 alphas = ((float4)(0.0));
    bool valid = true;
    for (uint k = 0u; k < 3u; k += 1u) {
        if (bary[k] > asfloat(0x358637bdu)) {
            if (!rays[k].valid) { valid = false; continue; }
            int margin_base = (rays[k].mip << 23u) + 2130706432;
            precise float2 margin = float2(asfloat(margin_base - asint(dims.x)), asfloat(margin_base - asint(dims.y)));
            precise float2 centre = (tiles[k] + ((float2)(0.5))) * inverse_tiles;
            precise float2 extent = ((float2)(inverse_tiles * 0.5)) - margin;
            if (!card0940_finite4(float4(margin, extent))) {
                valid = false; continue;
            }
            for (uint i = 0u; i < 4u; i += 1u) {
                // Native runtimeCB2[15].w packed offsets unavailable. Explicit
                // engine4 pattern/derivative_scale1 policy, actual1 resolvedbelow.
                precise float2 offset = engine_sample_offset(4u, i);
                precise float2 uv_first = rays[k].uv + offset.x * rays[k].uv_dx;
                precise float2 raw_uv = uv_first + offset.y * rays[k].uv_dy;
                precise float2 ray_first = rays[k].slope + offset.x * rays[k].slope_dx;
                precise float2 slope = ray_first + offset.y * rays[k].slope_dy;
                precise float depth = sample_card_t48_level(raw_uv, float(rays[k].mip)).r;
                precise float2 shifted_uv = raw_uv + ((depth * 2.0 - 1.0) * amplitude) * slope;
                if (!card0940_finite4(float4(shifted_uv, depth, 0.0))) {
                    valid = false; continue;
                }
                precise float4 sample_value = sample_card_t45_level(shifted_uv, float(rays[k].mip));
                precise float3 normal = card0940_apply_columns(basis, sample_value.rgb * 2.0 - ((float3)(1.0)));
                precise float alpha = select(any(abs(shifted_uv - centre) > extent), 0.0, sample_value.a);
                precise float candidate = (alpha * bary[k]) * dot(selector, normal);
                if (!card0940_finite4(sample_value) || !card0940_finite3(normal)
                    || !(abs(candidate) <= asfloat(0x7f7fffffu))) {
                    valid = false; continue;
                }
                if (candidate < best_scores[i]) {
                    bool4 lane = bool4(i == 0u, i == 1u, i == 2u, i == 3u);
                    best_scores = select(lane, ((float4)(candidate)), best_scores);
                    alphas = select(lane, ((float4)(alpha)), alphas);
                }
            }
        }
    }
    if (!valid) { return 0u; }
    uint mask = 0u;
    for (uint i = 0u; i < 4u; i += 1u) {
        if (alphas[i] >= asfloat(0x3f008081u)) { mask |= 1u << i; }
    }
    uint samples = max(frame.light_count.z, 1u);
    if (samples == 4u) { return mask; }
    if (samples == 1u) { return select(mask != 0u, 0xffffffffu, 0u); }
    return 0u;
}

SurfaceLitAttributes evaluate_material(Surface s) {
    // Already selected RAW UV and preserved LASTactive mip. No derivative
    // from selectedUV may replace it; winnerUV discontinuity is not original.
    precise float mip = s.material_values[1].w;
    precise float4 colour = sample_card_t44_level(s.uv, mip);
    precise float4 side = sample_card_t46_level(s.uv, mip);
    precise float encoded_s = sample_card_t47_level(s.uv, mip).r;
    precise float3 albedo = colour.rgb;
    if (params.seasonal_enabled != 0u) {
        precise float season_mask = sample_card_t76_level(s.uv, mip).r;
        albedo = card0940_seasonal_albedo(colour.rgb, season_mask, params.reference_season);
    }
    precise float3 selected = s.material_values[1].xyz;
    precise float3 raw_n = s.material_values[0].xyz;
    precise float3 face_normal = selected;
    if (!s.front_facing) {
        precise float3 geom_face = -raw_n;
        face_normal = selected - (dot(geom_face, selected) * 2.0) * geom_face;
    }
    precise float3 normal = normalize(face_normal); // Only after original rawN reflection.
    precise float metal = clamp(encoded_s - asfloat(0x3dcccccdu), 0.0, 1.0)
        * asfloat(0x3f8e38e4u);
    precise float3 f0 = clamp(metal * albedo + ((float3)(min(encoded_s, asfloat(0x3dcccccdu)))),
        ((float3)(0.0)), ((float3)(1.0)));
    precise float ao = 1.0;
    if (params.ao_enabled != 0u) {
        uint ao_byte = (params.c64.w >> 8u) & 255u;
        // Explicit uncaptured native cb3[370].x intensity1. Keep original order.
        precise float adjusted_ao = 1.0 + 1.0 * (side.a - 1.0);
        ao = select(ao_byte == 0u, side.a, adjusted_ao);
    }
    precise float3 direct_back = side.rgb;
    if (params.back_uses_native_diffuse != 0u) {
        // PSa356 local Cd survives both native sqrtCd products. Finite
        // preview light projection, without the original scene clamp/order.
        direct_back = colour.rgb * side.rgb;
    }
    return SurfaceLitAttributes_make(albedo, encoded_s, colour.a, normal, true, ao,
        ((float3)(0.0)), 1.0, ((float3)(0.0)), 1.0, ((float3)(0.0)),
        ((float3)(0.0)), direct_back, ((float4)(0.0)), float4(f0, 1.0), surface_lit_side_defaults());
}

uint evaluate_coverage(Surface s) {
    return asuint(s.material_values[2].w);
}

EngineFragmentOutput card0940_fragment(Card0940Varyings input, bool front_facing : SV_IsFrontFace) {
    Card0940PreparedRay colour_rays[3] = {card0940_prepare_ray(input.colour_ray0, input.colour_scales.x), card0940_prepare_ray(input.colour_ray1, input.colour_scales.y), card0940_prepare_ray(input.colour_ray2, input.colour_scales.z)};
    Card0940PreparedRay coverage_rays[3] = {card0940_prepare_ray(input.coverage_ray0, input.coverage_scales.x), card0940_prepare_ray(input.coverage_ray1, input.coverage_scales.y), card0940_prepare_ray(input.coverage_ray2, input.coverage_scales.z)};
    precise float3 bary = float3(input.bary_tile0.xy, (1.0 - input.bary_tile0.x) - input.bary_tile0.y);
    float2 tiles[3] = {input.bary_tile0.zw, input.tiles12.xy, input.tiles12.zw};
    Card0940Basis basis = Card0940Basis_make(input.column0, input.column1, input.column2);
    precise float3 selector = card0940_forward(); // Explicit worldspace previewCB3 axis.
    Card0940Selection selection = card0940_select_colour(colour_rays, bary, basis, selector);
    uint mask = card0940_coverage(coverage_rays, tiles, bary, basis, selector);
    // Discard only after all native-role derivatives. No-winner/degenerate
    // rawN is not permission to synthesize an ordinary lighting normal.
    precise float3 raw_n = input.raw_geometric_normal;
    precise float3 face_n = select(front_facing, raw_n, -raw_n);
    precise float3 reflected = selection.normal - (dot(face_n, selection.normal) * 2.0) * face_n;
    precise float3 shading_n = select(front_facing, selection.normal, reflected);
    if (!selection.valid || mask == 0u || !card0940_finite3(raw_n)
        || dot(raw_n, raw_n) == 0.0 || !card0940_finite3(shading_n)
        || dot(shading_n, shading_n) == 0.0) { discard; }
    precise float depth = sample_card_t48_level(selection.uv, float(selection.mip)).r;
    precise float delta = asfloat(params.c61.z) * (1.0 - depth * 2.0);
    precise float3 source_point = engine_source_position(input.reference_world_position);
    precise float3 source_eye = engine_source_position(frame.camera_exposure.xyz);
    precise float3 source_direction = source_point - source_eye;
    if (!card0940_finite3(source_direction) || dot(source_direction, source_direction) == 0.0) {
        discard;
    }
    precise float3 source_ray = normalize(source_direction);
    precise float3 offset = (mul(frame.model, float4(source_ray * delta, 0.0))).xyz;
    precise float3 position = input.reference_world_position + offset;
    precise float3 toward_camera = frame.camera_exposure.xyz - position;
    if (!card0940_finite3(position) || !card0940_finite3(toward_camera)
        || !card0940_valid_scalar(dot(toward_camera, toward_camera))) { discard; }
    float4 values[8] = {float4(raw_n, 0.0), float4(selection.normal, float(selection.mip)), float4(selection.uv, delta, asfloat(mask)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0))};
    float2 source_uv_layers[4] = {selection.uv, ((float2)(0.0)), ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {float4(1.0, 0.0, 0.0, 1.0), float4(1.0, 0.0, 0.0, 1.0), float4(1.0, 0.0, 0.0, 1.0)};
    Surface surface = engine_stage_surface(position, normalize(raw_n), float4(1.0, 0.0, 0.0, 1.0), selection.uv, source_uv_layers, source_normal_transforms, values, ((float4)(1.0)), normalize(toward_camera), front_facing, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), 1.0);
    return engine_fragment(surface);
}

float4 card0940_wire(Card0940Varyings input) : SV_Target0 {
    // Same15-variable producer; wire policy is independent of coverage.
    return float4(0.20, 0.23, 0.28, 1.0);
}