float4 ff_screen(uint index : SV_VertexID) : SV_Position {
    return float4(index == 2 ? 3.0 : -1.0, index == 1 ? 3.0 : -1.0, 0.0, 1.0);
}
