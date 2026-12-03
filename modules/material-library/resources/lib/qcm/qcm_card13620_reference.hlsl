// requires: qcm_card_geometry
uint2 qcm_card13620_reference_texture_dimensions(Texture2D<float4> image,uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint2(w,h); }
// Complete value records and forward-used function declarations.
struct qcm_card13620_VertexInput {
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(9)]] float4 instance0 : TEXCOORD9;
    [[vk::location(10)]] float4 instance1 : TEXCOORD10;
    [[vk::location(11)]] float4 instance2 : TEXCOORD11;
    [[vk::location(12)]] float4 instance3 : TEXCOORD12;
    [[vk::location(19)]] float4 card_source0 : TEXCOORD19;
    [[vk::location(20)]] float4 card_source1 : TEXCOORD20;
    [[vk::location(21)]] float4 card_source2 : TEXCOORD21;
};
struct qcm_card13620_Varyings {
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
    [[vk::location(15)]] float2 season_depth : TEXCOORD15;
};
struct qcm_card13620_Basis { float3 c0; float3 c1; float3 c2; };
struct qcm_card13620_Tiles {
    float2 tile0; float2 tile1; float2 tile2; float3 weights;
};
struct qcm_card13620_Ray { float4 value; float scale; bool valid; };
struct qcm_card13620_PreparedRay {
    float2 uv; float2 slope;
    float2 uv_dx; float2 uv_dy;
    float2 slope_dx; float2 slope_dy;
    int mip; bool valid;
};
struct qcm_card13620_Selection { float3 normal; float2 uv; int mip; bool valid; };
qcm_card13620_Varyings qcm_card13620_Varyings_make(float4 clip_position, float3 reference_world_position, float3 raw_geometric_normal, float3 column0, float3 column1, float3 column2, float4 bary_tile0, float4 tiles12, float4 colour_ray0, float4 colour_ray1, float4 colour_ray2, float3 colour_scales, float4 coverage_ray0, float4 coverage_ray1, float4 coverage_ray2, float3 coverage_scales, float2 season_depth);
qcm_card13620_Basis qcm_card13620_Basis_make(float3 c0, float3 c1, float3 c2);
float3 qcm_card13620_apply_columns(qcm_card13620_Basis b, float3 v);
qcm_card13620_Basis qcm_card13620_card_basis(float3 bytes_minus128);
float3 qcm_card13620_primary_raw_normal(float2 split_word);
float qcm_card13620_round_even(float x);
uint2 qcm_card13620_resident_dimensions();
float qcm_card13620_sqrt_bits(float x);
float3 qcm_card13620_seasonal_albedo(float3 albedo, float mask, float season);
bool qcm_card13620_finite3(float3 v);
bool qcm_card13620_finite4(float4 v);
bool qcm_card13620_valid_scalar(float v);
float3 qcm_card13620_forward();
float3 qcm_card13620_transpose_apply(qcm_card13620_Basis b, float3 v);
float2 qcm_card13620_square(float3 d);
qcm_card13620_Basis qcm_card13620_square_basis(float2 q);
qcm_card13620_Basis qcm_card13620_square_basis_unchecked(float2 q);
qcm_card13620_Tiles qcm_card13620_Tiles_make(float2 tile0, float2 tile1, float2 tile2, float3 weights);
qcm_card13620_Tiles qcm_card13620_neighbours(float2 square, float count);
qcm_card13620_Ray qcm_card13620_Ray_make(float4 value, float scale, bool valid);
qcm_card13620_Ray qcm_card13620_ray(float2 tile, float4 size, float ell, float3 eye, float3 local_card, float3 v, float3 g);
qcm_card13620_Varyings qcm_card13620_invalid_vertex();
float qcm_card13620_season(float3 raster_source, float3 centre_source);
qcm_card13620_PreparedRay qcm_card13620_PreparedRay_make(float2 uv, float2 slope, float2 uv_dx, float2 uv_dy, float2 slope_dx, float2 slope_dy, int mip, bool valid);
qcm_card13620_PreparedRay qcm_card13620_prepare_ray(float4 ray, float scale);
qcm_card13620_Selection qcm_card13620_Selection_make(float3 normal, float2 uv, int mip, bool valid);
qcm_card13620_Selection qcm_card13620_select_colour(qcm_card13620_PreparedRay rays[3], float3 bary, qcm_card13620_Basis basis, float3 selector);
uint qcm_card13620_coverage(qcm_card13620_PreparedRay rays[3], float2 tiles[3], float3 bary, qcm_card13620_Basis basis, float3 selector);
// Own 13620 material numeric library; no donor admission or frame equivalence.
// requires: mat_core


// 16 locations /55 floats. Centre/sample never share three-ray inputs.
// Own C81 season uses centre interpolation; native depthOffset is literal0.

qcm_card13620_Varyings qcm_card13620_Varyings_make(float4 clip_position, float3 reference_world_position, float3 raw_geometric_normal, float3 column0, float3 column1, float3 column2, float4 bary_tile0, float4 tiles12, float4 colour_ray0, float4 colour_ray1, float4 colour_ray2, float3 colour_scales, float4 coverage_ray0, float4 coverage_ray1, float4 coverage_ray2, float3 coverage_scales, float2 season_depth) { qcm_card13620_Varyings result_struct = {clip_position, reference_world_position, raw_geometric_normal, column0, column1, column2, bary_tile0, tiles12, colour_ray0, colour_ray1, colour_ray2, colour_scales, coverage_ray0, coverage_ray1, coverage_ray2, coverage_scales, season_depth}; return result_struct; }


qcm_card13620_Basis qcm_card13620_Basis_make(float3 c0, float3 c1, float3 c2) { qcm_card13620_Basis result_struct = {c0, c1, c2}; return result_struct; }

float3 qcm_card13620_apply_columns(qcm_card13620_Basis b, float3 v) {
    // Original column0 mul, column1 FMad, column2 FMad order. Do not transpose.
    precise float3 first = v.x * b.c0;
    precise float3 second = mad(((float3)(v.y)), b.c1, first);
    return mad(((float3)(v.z)), b.c2, second);
}

qcm_card13620_Basis qcm_card13620_card_basis(float3 bytes_minus128) {
    // Own a66c packed card quaternion L536-588; independent source proof. No normalization of the byte quaternion.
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
    return qcm_card13620_Basis_make(
        float3((1.0 - yy) - zz, xy + zw, xz - yw),
        float3(xy - zw, (1.0 - xx) - zz, yz + xw),
        float3(xz + yw, yz - xw, (1.0 - xx) - yy));
}

float3 qcm_card13620_primary_raw_normal(float2 split_word) {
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

float qcm_card13620_round_even(float x) {
    // Original Round_ne: the selected tile is nonnegative and bounded0..7.
    precise float lo = floor(x);
    precise float fraction = x - lo;
    if (fraction < 0.5) { return lo; }
    if (fraction > 0.5) { return lo + 1.0; }
    return lo + select((int(lo) & 1) != 0, 1.0, 0.0);
}

uint2 qcm_card13620_resident_dimensions() {
    // Texture45 is slot1. Metrics.xy removes storage padding. The dimensions
    // are the selected resident image, not an assertion of native full extent.
    precise float2 padded = ((float2)(qcm_card13620_reference_texture_dimensions(card_t45_texture, 0)));
    return ((uint2)(padded * engine_texture_metrics.values[1].xy));
}

float qcm_card13620_sqrt_bits(float x) {
    // Own PS13620 season L1045-1180, positive finite UNORM samples including0.
    precise float inverse = asfloat(1597463174 - (asint(x) >> 1u));
    precise float a = inverse * x;
    precise float b = (inverse * 0.5) * a;
    return (1.5 - b) * a;
}

float3 qcm_card13620_seasonal_albedo(float3 albedo, float mask, float season) {
    // Preserve the independently proved native local function for future
    // parsed live inputs. The own positive reference season/C81 path samples T69 and T76.
    if (season < 0.0) { return albedo; }
    precise float3 season_rgb = sample_card_t69_level(float2(season, 0.5), 0.0).rgb;
    if (!any(season_rgb != ((float3)(0.0)))) { return albedo; }
    precise float3 root_albedo = float3(qcm_card13620_sqrt_bits(albedo.r), qcm_card13620_sqrt_bits(albedo.g), qcm_card13620_sqrt_bits(albedo.b));
    precise float3 root_season = float3(qcm_card13620_sqrt_bits(season_rgb.r), qcm_card13620_sqrt_bits(season_rgb.g), qcm_card13620_sqrt_bits(season_rgb.b));
    precise float3 mapped = clamp(root_season + asfloat(params.c64.xyz)
        * (root_albedo - asfloat(params.c63.xyz)), ((float3)(0.0)), ((float3)(1.0)));
    return albedo + mask * (mapped * mapped - albedo);
}

bool qcm_card13620_finite3(float3 v) {
    return all(abs(v) <= ((float3)(asfloat(0x7f7fffffu))));
}

bool qcm_card13620_finite4(float4 v) {
    return all(abs(v) <= ((float4)(asfloat(0x7f7fffffu))));
}

bool qcm_card13620_valid_scalar(float v) {
    return abs(v) <= asfloat(0x7f7fffffu) && v != 0.0;
}

float3 qcm_card13620_forward() {
    // Explicit authored reference-camera axis, not a recovered native CB2
    // writer/CB3[136]. Source/world versions below remain coordinate-coherent.
    precise float4 near = mul(frame.inverse_view_projection, float4(0.0, 0.0, 0.0, 1.0));
    precise float4 far = mul(frame.inverse_view_projection, float4(0.0, 0.0, 1.0, 1.0));
    if (!qcm_card13620_valid_scalar(near.w) || !qcm_card13620_valid_scalar(far.w)) {
        return ((float3)(0.0));
    }
    precise float3 direction = far.xyz / far.w - near.xyz / near.w;
    if (!qcm_card13620_finite3(direction) || dot(direction, direction) == 0.0) {
        return ((float3)(0.0));
    }
    return normalize(direction);
}

float3 qcm_card13620_transpose_apply(qcm_card13620_Basis b, float3 v) {
    return float3(mad(b.c0.z, v.z, mad(b.c0.y, v.y, b.c0.x * v.x)), mad(b.c1.z, v.z, mad(b.c1.y, v.y, b.c1.x * v.x)), mad(b.c2.z, v.z, mad(b.c2.y, v.y, b.c2.x * v.x)));
}

float2 qcm_card13620_square(float3 d) {
    // Own a66c L739-765. Exact pole is undefined in native 0/0 mapping;
    // caller rejects it. Do not inherit7627's finite centre preview fallback.
    precise float3 v = float3(d.xy, max(asfloat(0x358637bdu), d.z));
    precise float2 xy = (v.xy * rsqrt(dot(v, v))) * asfloat(0x3f7ff972u);
    precise float radius = sqrt(xy.x * xy.x + xy.y * xy.y);
    precise float factor = sqrt(1.0 - sqrt(1.0 - radius * radius)) / radius;
    precise float2 disk = xy * factor;
    return disk * ((radius * factor) / max(abs(disk.x), abs(disk.y)));
}

qcm_card13620_Basis qcm_card13620_square_basis(float2 q) {
    // Native continuous square basis BEFORE tileRound. The identity branch
    // is the real native dot(square,square)<1e-6 branch, never a pole fix.
    if (dot(q, q) < asfloat(0x358637bdu)) {
        return qcm_card13620_Basis_make(float3(1.0, 0.0, 0.0),
            float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0));
    }
    return qcm_card13620_square_basis_unchecked(q);
}

qcm_card13620_Basis qcm_card13620_square_basis_unchecked(float2 q) {
    precise float m = max(abs(q.x), abs(q.y));
    precise float ratio = m / sqrt(q.x * q.x + q.y * q.y);
    precise float r2 = m * m;
    precise float3 z = float3((q * ratio) * sqrt(2.0 - r2), 1.0 - r2);
    precise float3 x_raw = float3(-z.y, z.x, 0.0);
    precise float3 x = x_raw * rsqrt(dot(x_raw, x_raw));
    precise float3 y = float3(z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x);
    return qcm_card13620_Basis_make(x, y, z);
}


qcm_card13620_Tiles qcm_card13620_Tiles_make(float2 tile0, float2 tile1, float2 tile2, float3 weights) { qcm_card13620_Tiles result_struct = {tile0, tile1, tile2, weights}; return result_struct; }

qcm_card13620_Tiles qcm_card13620_neighbours(float2 square, float count) {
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
    return qcm_card13620_Tiles_make(tile0, tile1, tile2, weights);
}


qcm_card13620_Ray qcm_card13620_Ray_make(float4 value, float scale, bool valid) { qcm_card13620_Ray result_struct = {value, scale, valid}; return result_struct; }

qcm_card13620_Ray qcm_card13620_ray(float2 tile, float4 size, float ell, float3 eye, float3 local_card, float3 v, float3 g) {
    qcm_card13620_Basis basis = qcm_card13620_Basis_make(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0));
    if (!qcm_card_grid_center(tile, size.w)) {
        basis = qcm_card13620_square_basis_unchecked((tile * 2.0) / (size.w - 1.0) - ((float2)(1.0)));
    }
    precise float3 plane_centre = asfloat(params.c62.xyz) * ell;
    precise float numerator = dot(plane_centre - eye, basis.c2);
    precise float denominator = dot(v, basis.c2);
    if (!qcm_card13620_valid_scalar(denominator)) { return qcm_card13620_Ray_make(((float4)(0.0)), 1.0, false); }
    precise float3 shift = (numerator * v) / denominator;
    precise float height = sqrt(basis.c2.x * basis.c2.x + basis.c2.y * basis.c2.y) * size.y
        + abs(basis.c2.z * size.x);
    precise float x_length = size.x * ell;
    precise float y_length = height * ell;
    precise float projected = dot(shift, g);
    precise float3 direction = local_card - eye; // Native880..882 deliberately has no ell.
    precise float depth_direction = dot(direction, basis.c2);
    if (!qcm_card13620_valid_scalar(projected) || !qcm_card13620_valid_scalar(depth_direction)
        || !qcm_card13620_valid_scalar(x_length) || !qcm_card13620_valid_scalar(y_length)) {
        return qcm_card13620_Ray_make(((float4)(0.0)), 1.0, false);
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
    return qcm_card13620_Ray_make(value, scale, qcm_card13620_finite4(value) && qcm_card13620_valid_scalar(scale));
}

qcm_card13620_Varyings qcm_card13620_invalid_vertex() {
    // Explicit invalid-domain rejection: outside clip, no fabricated normal.
    return qcm_card13620_Varyings_make(float4(2.0, 2.0, 2.0, 1.0), ((float3)(0.0)),
        ((float3)(0.0)), ((float3)(0.0)), ((float3)(0.0)), ((float3)(0.0)),
        ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)),
        ((float4)(0.0)), ((float3)(1.0)), ((float4)(0.0)), ((float4)(0.0)),
        ((float4)(0.0)), ((float3)(1.0)), ((float2)(0.0)));
}

// Own a66c L1755-1865: quantized 4-inch anchor/noise/angular direction.
// Native integer camera-relative rebasing is unknown. Here affine source-inch
// centre is the finite anchor leaf; raster_source is B*cardpoint+centre.
// Do not replace (raster_source-anchor) with QT normal or renderer world_pos.
float qcm_card13620_season(float3 raster_source, float3 centre_source) {
    precise float4 c81 = asfloat(params.c81);
    if (!qcm_card13620_finite3(centre_source) || any(abs(centre_source * 0.25) > ((float3)(2147483520.0)))) {
        return asfloat(0x7fc00000u); // finite int Round_ne domain required
    }
    precise float3 anchor = float3(qcm_card13620_round_even(centre_source.x * 0.25), qcm_card13620_round_even(centre_source.y * 0.25), qcm_card13620_round_even(centre_source.z * 0.25)) * 4.0;
    precise float season = params.reference_season; // authored CB3[469].w=.5; CB224.z=0
    if (season >= 0.0 && c81.y > 0.0) {
        precise float2 frequency = abs(c81.x * anchor.xy);
        precise float first = frac(dot(frequency, float2(asfloat(0x3d897143u), asfloat(0x3bbf4590u))));
        precise float noise = frac(first * asfloat(0x4253ee82u));
        season = frac((noise - 0.5) * c81.y + season);
    }
    if (season > c81.w) {
        precise float3 delta = raster_source - anchor;
        precise float len2 = dot(delta, delta);
        if (!qcm_card13620_finite3(delta) || !qcm_card13620_valid_scalar(len2)) {
            return asfloat(0x7fc00000u); // rejected, not fabricated normal
        }
        precise float3 direction = delta * rsqrt(len2);
        precise float angular = (c81.z * 0.5) * (dot(direction, params.reference_season_direction.xyz) + 1.0);
        season = clamp(angular + season, 0.0, 1.0);
    }
    return season;
}



qcm_card13620_PreparedRay qcm_card13620_PreparedRay_make(float2 uv, float2 slope, float2 uv_dx, float2 uv_dy, float2 slope_dx, float2 slope_dy, int mip, bool valid) { qcm_card13620_PreparedRay result_struct = {uv, slope, uv_dx, uv_dy, slope_dx, slope_dy, mip, valid}; return result_struct; }

qcm_card13620_PreparedRay qcm_card13620_prepare_ray(float4 ray, float scale) {
    // Gradients are unconditional, before every visibility/winner branch.
    // A safe operand only prevents undefined GPU division; valid=false keeps
    // zero/invalid native denominators out of both material and coverage.
    bool divisor_ok = qcm_card13620_valid_scalar(scale);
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
    precise float2 dims = ((float2)(qcm_card13620_resident_dimensions()));
    precise float udx = (dims.x * uv_dx.x) * params.reference_footprint;
    precise float udy = (dims.x * uv_dy.x) * params.reference_footprint;
    precise float vdx = (dims.y * uv_dx.y) * params.reference_footprint;
    precise float vdy = (dims.y * uv_dy.y) * params.reference_footprint;
    precise float a = vdy * vdy + vdx * vdx;
    precise float b = udy * udy + udx * udx;
    precise float c = vdy * udy + vdx * udx;
    precise float det = a * b - c * c;
    precise float trace = a + b;
    int mip = ((8388608 - asint(trace)) + asint(det)) >> 24u;
    bool valid = divisor_ok && qcm_card13620_finite4(ray)
        && qcm_card13620_finite4(float4(uv, slope))
        && qcm_card13620_finite4(float4(uv_dx, uv_dy))
        && qcm_card13620_finite4(float4(slope_dx, slope_dy))
        && qcm_card13620_finite3(float3(det, trace, c));
    return qcm_card13620_PreparedRay_make(uv, slope, uv_dx, uv_dy, slope_dx, slope_dy, mip, valid);
}


qcm_card13620_Selection qcm_card13620_Selection_make(float3 normal, float2 uv, int mip, bool valid) { qcm_card13620_Selection result_struct = {normal, uv, mip, valid}; return result_struct; }

qcm_card13620_Selection qcm_card13620_select_colour(qcm_card13620_PreparedRay rays[3], float3 bary, qcm_card13620_Basis basis, float3 selector) {
    // Own PS13620 L587-814 full loop: native normal is undef until a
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
            if (!qcm_card13620_finite4(float4(normal_uv, depth, 0.0))) {
                inputs_valid = false; continue;
            }
            precise float4 sample_value = sample_card_t45_level(normal_uv, float(last_mip));
            precise float3 sampled_normal = qcm_card13620_apply_columns(basis, sample_value.rgb * 2.0 - ((float3)(1.0)));
            precise float candidate = (sample_value.a * bary[k]) * dot(selector, sampled_normal);
            if (!qcm_card13620_finite3(sampled_normal) || !qcm_card13620_finite4(sample_value)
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
    return qcm_card13620_Selection_make(normal, uv, last_mip,
        winner && inputs_valid && dot(normal, normal) > 0.0);
}

uint qcm_card13620_coverage(qcm_card13620_PreparedRay rays[3], float2 tiles[3], float3 bary, qcm_card13620_Basis basis, float3 selector) {
    // Own prePS0b6b L395-744: each of4 samples independently selects the minimum
    // alpha*bary*normal dot across3 candidates, after depth shift and tile
    // margin. Four alpha values start0, scores1. Not a colouralpha threshold.
    precise float2 dims = ((float2)(qcm_card13620_resident_dimensions()));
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
            if (!qcm_card13620_finite4(float4(margin, extent))) {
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
                if (!qcm_card13620_finite4(float4(shifted_uv, depth, 0.0))) {
                    valid = false; continue;
                }
                precise float4 sample_value = sample_card_t45_level(shifted_uv, float(rays[k].mip));
                precise float3 normal = qcm_card13620_apply_columns(basis, sample_value.rgb * 2.0 - ((float3)(1.0)));
                precise float alpha = select(any(abs(shifted_uv - centre) > extent), 0.0, sample_value.a);
                precise float candidate = (alpha * bary[k]) * dot(selector, normal);
                if (!qcm_card13620_finite4(sample_value) || !qcm_card13620_finite3(normal)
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