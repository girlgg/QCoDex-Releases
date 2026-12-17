// World-space fallback checker; material matching and errors stay provider owned.
static const float ERROR_CELL = 0.125;
UnlitAttributes evaluate_material(Surface s) {
    // Maps share a source-space metre grid across tiles and LODs, regardless of display normalization.
    float3 grid = s.world_position / ERROR_CELL;
    if (frame.map_time.w > 0.0) {
        grid = engine_source_position(s.world_position) / frame.map_time.w;
    }
    int3 cell = int3(floor(grid));
    bool odd = ((cell.x + cell.y + cell.z) & 1) != 0;
    float3 checker = odd ? float3(0.0, 0.0, 0.0) : float3(1.0, 0.0, 1.0);
    float facing = 0.75 + 0.25 * abs(dot(s.world_normal, s.view_dir));
    UnlitAttributes a; a.color = checker * facing; a.opacity = 1.0; return a;
}
