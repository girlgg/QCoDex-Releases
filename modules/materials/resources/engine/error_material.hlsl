// World-space fallback checker; material matching and errors stay provider owned.
static const float ERROR_CELL = 0.125;
UnlitAttributes evaluate_material(Surface s) {
    int3 cell = int3(floor(s.world_position / ERROR_CELL));
    bool odd = ((cell.x + cell.y + cell.z) & 1) != 0;
    float3 checker = odd ? float3(0.0, 0.0, 0.0) : float3(1.0, 0.0, 1.0);
    float facing = 0.75 + 0.25 * abs(dot(s.world_normal, s.view_dir));
    UnlitAttributes a; a.color = checker * facing; a.opacity = 1.0; return a;
}
