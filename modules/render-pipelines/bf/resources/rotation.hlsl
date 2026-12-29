#define BF_ROTOR 1
// 96210b2e %126..224，旋转轴先乘对象矩阵，原程序没有二次归一化。
float3x3 bfRotorMatrix(float3 axis, float angle) {
    float s, c;
    sincos(angle, s, c);
    float3 u = axis * (1 - c);
    float3 v = axis * s;
    return float3x3(
        c + axis.x * u.x, axis.y * u.x - v.z, axis.x * u.z + v.y,
        axis.y * u.x + v.z, c + axis.y * u.y, axis.z * u.y - v.x,
        axis.x * u.z - v.y, axis.z * u.y + v.x, c + axis.z * u.z);
}

float bfRotorRate(uint address, uint slot, uint vertex, uint channel, float rate) {
    uint color = streams.Load(bfStreamOffset(address, slot) + vertex * 4);
    uint shift = channel < 4 ? channel * 8 : 0;
    return float((color >> shift) & 255) / 255 * rate;
}

float3 bfRotorWorld(BfRigidPosition p, float3x4 rows, float3 pivot, float3x3 rotation) {
    float3 center = bfTransform(rows, pivot);
    return (center + mul(rotation, bfTransform(rows, p.local) - center)) * p.enabled;
}

float4 bfRotorClip(float3 world) {
    precise float3 v = world - eye;
    return float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
}
