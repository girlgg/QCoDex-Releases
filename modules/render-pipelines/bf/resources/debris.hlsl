// d642badf / 97739489 与 40d5f164 / 7791de11。b0、t4、t10、t11、u0 按计算阶段独立绑定。
// t4 的每个成员占 1632 字节，t10 的视图步长为 1024 字节。
#ifdef BF_DEBRIS_SIMULATION
[[vk::binding(0, 0)]] cbuffer SimulationFrame {
    uint4 frame;
    uint4 simulation;
    uint4 batch;
    uint4 generation;
};
#else
[[vk::binding(0, 0)]] cbuffer SpawnFrame {
    uint4 frame;
    uint4 batch;
    uint4 generation;
};
#endif
[[vk::binding(1, 0)]] ByteAddressBuffer properties;
[[vk::binding(2, 0)]] ByteAddressBuffer views;
[[vk::binding(3, 0)]] ByteAddressBuffer globals;
[[vk::binding(4, 0)]] RWByteAddressBuffer particles;

float field(uint offset) {
#if defined(BF_DEBRIS_POLAR) && defined(BF_DEBRIS_SIMULATION)
    // 7791de11 与 97739489 仅 30 处 t4 读取偏移相差 64。
    if (offset >= 616 && offset <= 760) {
        offset += 64;
    }
#elif defined(BF_ATLAS) && defined(BF_DEBRIS_SIMULATION)
    // c5357049 的碰撞、阻力与旋转参数沿用相同运算，风场单独读取。
    if (offset >= 616 && offset <= 632) {
        offset += 12;
    } else if (offset >= 636 && offset <= 692) {
        offset += 60;
    } else if (offset == 728) {
        offset = 796;
    } else if (offset == 756 || offset == 760) {
        offset += 72;
    }
#endif
    return asfloat(properties.Load(batch.y * 1632 + offset));
}
float3 triple(uint offset) {
    return asfloat(properties.Load3(batch.y * 1632 + offset));
}

// %183..189 初始化后，每项沿用上一项加实例采样之前的小数部分。
float sampleNext(float phase, float step, float seed, inout float previous) {
    precise float x = (phase + step) + previous;
    precise float square = x * x;
    previous = frac(square * 0.8759692311286926);
    return frac(previous + seed);
}

float hashAngle(float x) {
    return frac(sin(x * 78.23300170898438) * 43758.546875);
}

float3 direction(float3 v) {
    return all(v == 0.0) ? 0.0.xxx : normalize(v);
}

uint pair16(float x, float y) {
    return f32tof16(x) | (f32tof16(y) << 16);
}

#ifdef BF_DEBRIS_SIMULATION
[[vk::binding(7, 0)]] Texture3D<float4> volumeNoise;
[[vk::binding(8, 0)]] SamplerState volumeSampler;
#endif
#ifdef BF_CLUSTER
#ifdef BF_ANCHORED
#ifdef BF_DEBRIS_SIMULATION
[[vk::binding(9, 0)]] Texture2D<float4> shapeTable;
#else
[[vk::binding(7, 0)]] Texture2D<float4> shapeTable;
#endif
#elif !defined(BF_DEBRIS_SIMULATION)
[[vk::binding(7, 0)]] Texture2D<float4> shapeTable;
#endif

float3x3 eulerAxes(float3 angles) {
    float3 s, co;
    sincos(angles,s,co);
    return float3x3(float3(co.y*co.z,co.y*s.z,-s.y),
        float3(s.x*s.y*co.z-co.x*s.z,s.x*s.y*s.z+co.x*co.z,s.x*co.y),
        float3(co.x*s.y*co.z+s.x*s.z,co.x*s.y*s.z-s.x*co.z,co.x*co.y));
}

#ifdef BF_ANCHORED
// 2fca4f3d %152..266、c2d1dc36 %2604..2690。形状表末两行定义首帧锚点。
float3 anchorPosition(uint column, float random, out float3x3 basis) {
    uint record = batch.y * 1632;
    float4 a = asfloat(properties.Load4(record));
    float4 b = asfloat(properties.Load4(record+16));
    float4 c = asfloat(properties.Load4(record+32));
    basis = float3x3(normalize(float3(a.x,b.x,c.x)),normalize(float3(a.y,b.y,c.y)),normalize(float3(a.z,b.z,c.z)));
    float3 origin = float3(a.w,b.w,c.w);
    if (asuint(field(636)) != 0) {
        float3 offset = (shapeTable.Load(int3(column,8,0)).xyz*2-1)*field(428);
        origin += float3(dot(a.xyz,offset),dot(b.xyz,offset),dot(c.xyz,offset));
        float3 angles = shapeTable.Load(int3(column,9,0)).xyz*9.42477796-4.71238898;
        basis = mul(eulerAxes(angles),basis);
    }
    return origin + basis[1]*(random*field(568));
}
#endif

float3 signedSamples(float phase, float first, float seed, inout float previous) {
    float3 v;
    v.x = sampleNext(phase,first,seed,previous);
    v.y = sampleNext(phase,first+3,seed,previous);
    v.z = sampleNext(phase,first+6,seed,previous);
    return 2*v-1;
}
#endif

#ifdef BF_SHELL
// c85f7c97 %276..356、02a30ee9 %2867..2947。随机项延续角度采样后的状态。
float3 shellVelocity(float phase, float seed, inout float previous, float3x3 basis, float3 origin, float dt) {
    float selector = sampleNext(phase,15,seed,previous);
    float3 launch;
    launch.x = (2*sampleNext(phase,18,seed,previous)-1)*field(532);
    launch.y = lerp(field(564),1.0,sampleNext(phase,21,seed,previous))*field(536);
    launch.z = (2*sampleNext(phase,24,seed,previous)-1)*field(540);
    if (selector <= field(584)) {
        launch += triple(624);
    }
    float3 prior = float3(field(76),field(92),field(108));
    return mul(launch,basis) + (origin-prior)/max(dt,0.01)*field(596);
}

float3x3 shellAxes(float phase, float seed, inout float previous, float3x3 basis) {
    float3 angles = triple(652) + signedSamples(phase,6,seed,previous)*triple(544);
    return mul(eulerAxes(radians(angles)),basis);
}
#endif

#ifndef BF_DEBRIS_SIMULATION
[numthreads(64, 1, 1)]
void spawnDebris(uint3 id : SV_DispatchThreadID) {
    if (id.x >= batch.w) {
        return;
    }
    uint record = batch.y * 1632;
    if (batch.z != 0x7fffffffu && properties.Load(record + 412) > properties.Load(batch.z * 1632 + 372)) {
        return;
    }
    uint capacity = properties.Load(record + 376);
    uint slot = batch.x + id.x;
    if (slot >= capacity) {
        slot -= capacity;
    }
    uint address = properties.Load(record + 400) + slot * properties.Load(record + 404);
    float4 a = asfloat(properties.Load4(record));
    float4 b = asfloat(properties.Load4(record + 16));
    float4 c = asfloat(properties.Load4(record + 32));
    float3 origin = float3(a.w, b.w, c.w);
    float3 x = normalize(float3(a.x, b.x, c.x));
    float3 y = normalize(float3(a.y, b.y, c.y));
    float3 z = normalize(float3(a.z, b.z, c.z));

    float seed = field(200);
    precise float t = ((seed + field(192)) + float(slot)) + asfloat(globals.Load(0));
    precise float q = t * 0.00998771470040083;
    precise float cycle = q >= -q ? frac(abs(q)) : -frac(abs(q));
    precise float phase = cycle * 100.12300109863281;
    precise float previous = frac((cycle * 87.70466613769531 + 2.6279077529907227) * (phase + 3.0));
#ifdef BF_CLUSTER
    int columns = asint(field(524));
    uint column = columns > 0 ? slot % uint(columns) : slot;
#ifdef BF_SHELL
    float3x3 basis = float3x3(x,y,z);
    float3 position = origin+y*(field(636)+field(568)*frac(previous+seed));
    float3x3 axes = shellAxes(phase,seed,previous,basis);
    bool initial = slot==0 && field(192)<5 && field(204)==0;
    float3 size = initial ? 0.05.xxx : triple(612);
    float3 v = shellVelocity(phase,seed,previous,basis,origin,asfloat(generation.z));
    float3 spin = mul(triple(572),basis);
    precise float last = phase+27+previous;
    precise float square = last*last*0.8759692311286926;
    float angular = radians(field(560))*lerp(field(556),1.0,frac((square+seed)-floor(square)));
    float3 eyePosition = asfloat(views.Load3(frame.x*1024+240));
    particles.Store2(address+156,asuint(float2(initial?1.0:0.0,length(eyePosition-origin)<1.0?1.0:0.0)));
#elif defined(BF_ANCHORED)
    float3x3 basis;
    float3 position = anchorPosition(column,frac(previous+seed),basis);
    float3 weights = signedSamples(phase,6,seed,previous);
    float3x3 axes = mul(eulerAxes(radians(weights*triple(544))),basis);
    float3 size = triple(596);
    bool randomize = asuint(field(640)) != 0;
    phase += 12;
    float3 launch = triple(532);
    if (randomize) {
        launch.x *= sampleNext(phase,3,seed,previous)*2-1;
        phase += 3;
    }
    launch.y *= lerp(field(564),1.0,sampleNext(phase,3,seed,previous));
    phase += 3;
    if (randomize) {
        launch.z *= sampleNext(phase,3,seed,previous)*2-1;
        phase += 3;
    }
    float3 prior = float3(field(76),field(92),field(108));
    float3 v = mul(launch,float3x3(x,y,z)) + (origin-prior)/max(asfloat(generation.z),0.01)*field(588);
    float3 spinWeights = asuint(field(608)) == 0 ? triple(572) : (weights.zxy+1)*0.5;
    float3 spin = mul(spinWeights,float3x3(x,y,z));
    precise float last = phase+3+previous;
    precise float square = last*last*0.8759692311286926;
    float angular = radians(field(560))*lerp(field(556),1.0,frac((square+seed)-floor(square)));
#else
    // 849597f3 %203..466。先在生成区域内采样，再按实例基底和轴长作变换。
    float radius = lerp(field(592), 1.0, frac(previous + seed));
    float u = sampleNext(phase, 6, seed, previous);
    float theta = radians(lerp(field(596), field(600), u));
    float phi = radians(lerp(field(604), field(608), sampleNext(phase, 9, seed, previous)));
    float blend = field(612);
    float h = lerp(sin(theta), 1.0, blend) * radius;
    float3 raw = float3(cos(phi)*h, lerp(cos(theta)*radius, 1-2*u, blend), sin(phi)*h);
    float3 projected = abs(direction(raw * float3(1, 1-blend, 1)));
    float3 box = raw / max(projected.x, max(projected.y, projected.z));
    box.y = lerp(box.y, 1-2*u, blend);
    float3 local = lerp(raw, box, field(616));
    if (asuint(field(636)) != 0) {
        float4 rot = asfloat(properties.Load4(record + 1456));
        local *= 2 * triple(1440);
        local += 2 * cross(rot.xyz, cross(rot.xyz, local) + rot.w * local);
    }
    float3 disp = mul(local * triple(580), eulerAxes(radians(triple(568))));
    uint basis = asuint(field(632));
    float3 lengths = float3(length(float3(a.x,b.x,c.x)), length(float3(a.y,b.y,c.y)), length(float3(a.z,b.z,c.z)));
    if (basis == 2) {
        x = float3(1,0,0);
        y = float3(0,1,0);
        z = float3(0,0,1);
    } else if (basis != 0) {
        y = basis == 1 ? y : float3(0,1,0);
        z = normalize(cross(asfloat(views.Load3(frame.x * 1024 + 240)) - origin, y));
        x = cross(y, z);
    }
    float3x3 world = float3x3(x,y,z);
    float3 offset = mul(lengths * (disp + triple(556)), world);
    float3 angles = radians(triple(620) * signedSamples(phase, 12, seed, previous));
    float3x3 axes = mul(eulerAxes(angles), world);
    float3 size;
    size.x = lerp(field(656), 1.0, sampleNext(phase,21,0,previous)) * field(644);
    if (asuint(field(668)) != 0) {
        size.y = lerp(field(660), 1.0, sampleNext(phase,24,0,previous)) * field(648);
        size.z = lerp(field(664), 1.0, sampleNext(phase,27,0,previous)) * field(652);
        phase += 27;
    } else {
        size.yz = size.xx;
        phase += 21;
    }
    float3 radial = dot(disp,disp) < 0.0001 ? 0.0.xxx : normalize(disp);
    float3 randomDir = direction(signedSamples(phase, 3, seed, previous));
    float speed = field(536) * lerp(field(540),1.0,sampleNext(phase,12,seed,previous));
    float3 v = mul(direction(lerp(radial,randomDir,field(532))) * speed, world);
    float3 spin = direction(signedSamples(phase, 15, seed, previous));
    float modulation = lerp(field(544), 1.0, sampleNext(phase,24,seed,previous));
    precise float last = (phase + 27.0) + previous;
    precise float value = (last * last) * 0.8759692311286926;
    float sense = sign(frac((seed - floor(value)) + value) - 0.5);

    float3 position = origin + offset;
#endif
    // %772..1005。八个半精度三元组连续存储，不按 float4 对齐。
    float3 low = 1e30.xxx, high = -1e30.xxx;
    [unroll] for (uint j = 0; j < 8; j += 2) {
        float3 left = 0.5 * triple(416) * (2 * shapeTable.Load(int3(column,j,0)).xyz - 1);
        float3 right = 0.5 * triple(416) * (2 * shapeTable.Load(int3(column,j+1,0)).xyz - 1);
        low = min(low,min(left,right));
        high = max(high,max(left,right));
        particles.Store3(address+72+6*j, uint3(pair16(left.x,left.y),pair16(left.z,right.x),pair16(right.y,right.z)));
    }
    float3 extent = max(abs(low),abs(high));
    float bound = length(extent);
#if !defined(BF_ANCHORED) && !defined(BF_SHELL)
    float angular = radians(field(548)) * modulation * sense * lerp(1.0,rcp(length(size)*bound),field(552));
#endif
    particles.Store4(address, asuint(float4(axes[0]*size.x, v.x)));
    particles.Store4(address+16, asuint(float4(axes[1]*size.y, v.y)));
    particles.Store4(address+32, asuint(float4(axes[2]*size.z, v.z)));
    particles.Store4(address+48, asuint(float4(position,field(204))));
    particles.Store2(address+64,uint2(pair16(spin.x,spin.y),pair16(spin.z,angular)));
    particles.Store4(address+120,uint4(pair16(low.x,low.y),pair16(low.z,high.x),pair16(high.y,high.z),
        pair16(0.5*max(extent.x,max(extent.y,extent.z)),bound)));
    particles.Store3(address+136,0);
    particles.Store2(address+148,0);
#else
#ifdef BF_ATLAS
    const uint rotationBase = 804, velocityBase = 572, spinBase = 628;
#elif defined(BF_DEBRIS_POLAR)
    const uint rotationBase = 796, velocityBase = 572, spinBase = 680;
#else
    const uint rotationBase = 732, velocityBase = 560, spinBase = 616;
#endif
    float life = max(field(204) - field(velocityBase + 52) * field(204) * frac(previous + seed), 0.001);
    float3 jitter;
    jitter.x = sampleNext(phase, 6, seed, previous);
    jitter.y = sampleNext(phase, 9, seed, previous);
    jitter.z = sampleNext(phase, 12, seed, previous);
    uint basis = asuint(field(velocityBase + 48));
#if defined(BF_DEBRIS_POLAR) || defined(BF_ATLAS)
#ifdef BF_ATLAS
    // 1610f4ad，发射体局部偏移可由目标包围盒和四元数变换。
    float3 local = (jitter - 0.5) * triple(664) + triple(676);
    if (asuint(field(688)) != 0) {
        if (asuint(field(692)) != 0) {
            local *= 2 * triple(1472);
            float4 q = float4(triple(1440), field(1452));
            local += 2 * cross(q.xyz, cross(q.xyz, local) + q.w * local);
        } else {
            local *= triple(1456);
        }
    }
#else
    // 40d5f164 %255..369 使用原始角度倍率，并将三个轴长分别乘回偏移。
    float radius = lerp(field(628), field(632), jitter.x);
    float theta = lerp(field(636), field(640), jitter.y) * asfloat(0x3c8ef68du);
    float phi = lerp(field(644), field(648), jitter.z) * asfloat(0x3c8ef68du);
    float3 local = triple(652) + triple(664) * 0.5 * radius *
        float3(sin(theta) * cos(phi), cos(theta), sin(theta) * sin(phi));
    if (asuint(field(676)) != 0) {
        local *= triple(1440);
    }
#endif
    float3 lengths = float3(length(float3(a.x,b.x,c.x)), length(float3(a.y,b.y,c.y)), length(float3(a.z,b.z,c.z)));
    if (basis == 2) {
        x = float3(1,0,0);
        y = float3(0,1,0);
        z = float3(0,0,1);
    } else if (basis != 0) {
        y = basis == 1 ? y : float3(0,1,0);
        z = normalize(cross(asfloat(views.Load3(frame.x * 1024 + 240)) - origin, y));
        x = cross(y, z);
    }
    float3 offset = mad(local.z, z * lengths.z, mad(local.y, y * lengths.y, local.x * (x * lengths.x)));
#else
    float3 local = (jitter - 0.5) * triple(1472);
    float3 offset = mad(local.z, z, mad(local.y, y, local.x * x));

#endif
    float3 rotation;
    rotation.x = hashAngle(sampleNext(phase, 15, seed, previous) + float(slot));
    rotation.y = hashAngle(rotation.x);
    rotation.z = hashAngle(rotation.y);
    float3 angles = radians(lerp(triple(rotationBase + 12), triple(rotationBase), rotation));
    float3 s, co;
    sincos(angles, s, co);
    float scale = lerp(field(460), field(464), sampleNext(phase, 18, seed, previous));
    float3 size;
    size.x = lerp(field(436), field(440), sampleNext(phase, 21, seed, previous));
    size.y = lerp(field(444), field(448), sampleNext(phase, 24, seed, previous));
    size.z = lerp(field(452), field(456), sampleNext(phase, 27, seed, previous));
    size *= scale;
    float3 axisX = float3(co.y * co.z, co.y * s.z, -s.y) * size.x;
    float3 axisY = float3(s.x * s.y * co.z - co.x * s.z, s.x * s.y * s.z + co.x * co.z, s.x * co.y) * size.y;
    float3 axisZ = float3(co.x * s.y * co.z + s.x * s.z, co.x * s.y * s.z - s.x * co.z, co.x * co.y) * size.z;

    float3 weights;
    weights.x = sampleNext(phase, 30, seed, previous);
    weights.y = sampleNext(phase, 33, seed, previous);
    weights.z = sampleNext(phase, 36, seed, previous);
    float3 v = lerp(triple(velocityBase + 12), triple(velocityBase), weights);
    float spread = field(velocityBase + 44);
    if (spread != 0) {
        v = lerp(v, direction(local) * (v * 0.5 + 0.5), spread);
    }
    float speed = lerp(field(velocityBase + 24), field(velocityBase + 28), sampleNext(phase, 39, seed, previous));
    v = (speed * v + direction(offset) * spread) * triple(velocityBase + 32);
    if (basis != 2) {
#if !defined(BF_DEBRIS_POLAR) && !defined(BF_ATLAS)
        if (basis != 0) {
            y = basis == 1 ? y : float3(0, 1, 0);
            float3 eye = asfloat(views.Load3(frame.x * 1024 + 240));
            z = normalize(cross(eye - origin, y));
            x = cross(y, z);
        }
#endif
        v = mad(v.z, z, mad(v.y, y, v.x * x));
    }
#if !defined(BF_DEBRIS_POLAR) && !defined(BF_ATLAS)
    float3 impulse = triple(1456);
    if (impulse.x == 0) {
        impulse = normalize(float3(a.z, b.z, c.z));
    }
    float amount = sampleNext(phase, 42, seed, previous);
    v += impulse * (amount * field(764));
#else
    float amount = 0;
#endif
    float3 spin;
#ifdef BF_ATLAS
    float3 oldOrigin = float3(field(76), field(92), field(108));
    v += clamp((origin - oldOrigin) / max(asfloat(generation.z), 0.0001), -5000, 5000) * field(800);
#endif
#if defined(BF_DEBRIS_POLAR) || defined(BF_ATLAS)
    spin.x = sampleNext(phase, 42, seed, previous);
    spin.y = sampleNext(phase, 45, seed, previous);
    spin.z = sampleNext(phase, 48, seed, previous);
    amount = sampleNext(phase, 51, seed, previous);
#else
    spin.x = sampleNext(phase, 45, seed, previous);
    spin.y = sampleNext(phase, 48, seed, previous);
    spin.z = sampleNext(phase, 51, seed, previous);
#endif
    spin = spin * 2 - 1;
    float modulation = lerp(field(spinBase + 8), 1.0, sampleNext(phase, 54, seed, previous));
    float sense = sign(sampleNext(phase, 57, seed, previous) - 0.5);
    float rate = hashAngle(sampleNext(phase, 60, seed, previous) + float(slot));
    float angular = radians(field(spinBase)) * lerp(1.0, field(spinBase + 4), amount) * modulation * sense * lerp(field(rotationBase + 24), field(rotationBase + 28), rate);
#ifdef BF_ATLAS
    float factor = sampleNext(phase, 63, seed, previous);
    precise float last = (phase + 66.0) + previous;
    precise float value = (last * last) * 0.8759692311286926;
    float choice = hashAngle(frac((value + seed) - floor(value)) + float(slot));
    float total = field(656) * field(660);
    float start = abs(total) > 1.52587890625e-5 ? saturate(lerp(field(648), field(652), choice) / total) : 0;
    particles.Store3(address + 88, asuint(float3(start, field(656), field(660))));
#else
    precise float last = (phase + 63.0) + previous;
    precise float value = (last * last) * 0.8759692311286926;
    precise float factor = frac((seed - floor(value)) + value);
#endif
    float3 low = triple(532);
    float3 high = triple(544);
    float3 tint = asuint(field(556)) == 1 ? lerp(low, high, factor) : (factor > 0.5 ? low : high);

    particles.Store4(address, asuint(float4(axisX, v.x)));
    particles.Store4(address + 16, asuint(float4(axisY, v.y)));
    particles.Store4(address + 32, asuint(float4(axisZ, v.z)));
    particles.Store4(address + 48, asuint(float4(origin + offset, life)));
    particles.Store2(address + 64, uint2(pair16(spin.x, spin.y), pair16(spin.z, angular)));
    particles.Store2(address + 72, uint2(pair16(amount, life), 0));
    particles.Store2(address + 80, uint2(pair16(tint.x, tint.y), f32tof16(tint.z)));
#endif
}
#else

// 97739489 独立根实例。场景列表为空、未绑定地形页表。
[[vk::binding(5, 0)]] Texture2D<float> sceneDepth;
[[vk::binding(6, 0)]] SamplerState depthSampler;

float4 viewTransform(uint offset, float4 v) {
    uint base = frame.x * 1024 + offset;
    float4 value = asfloat(views.Load4(base)) * v.x;
    value = mad(asfloat(views.Load4(base + 16)), v.y, value);
    value = mad(asfloat(views.Load4(base + 32)), v.z, value);
    return mad(asfloat(views.Load4(base + 48)), v.w, value);
}

float3 surfacePoint(float2 xy, float depth, float w) {
    float4 p = viewTransform(64, float4(xy, depth * w, w));
    return p.xyz / p.w;
}

// %332..554 反向深度取四点最大值，按 GatherRed 的 w,z,y,x 重建四角。
bool gatherSurface(float3 position, out float3 surface, out float3 normal, out bool behind) {
    surface = 0;
    normal = 0;
    behind = false;
    float4 clip = viewTransform(0, float4(position, 1));
    float3 ndc = clip.xyz / clip.w;
    float2 uv = ndc.xy * float2(0.5, -0.5) + 0.5;
    if (any(uv < 0) || any(uv > 1) || ndc.z > 1) {
        return false;
    }
    float4 d = sceneDepth.GatherRed(depthSampler, uv);
    float nearest = max(max(d.x, d.y), max(d.z, d.w));
    behind = ndc.z < nearest;
    surface = surfacePoint(clip.xy, nearest, clip.w);
    float2 halfStep = asfloat(views.Load2(frame.x * 1024 + 896)) * clip.w;
    float2 diagonal = float2(-halfStep.x, halfStep.y);
    float3 a = surfacePoint(clip.xy + diagonal, d.w, clip.w);
    float3 b = surfacePoint(clip.xy + halfStep, d.z, clip.w);
    float3 c = surfacePoint(clip.xy - diagonal, d.y, clip.w);
    float3 e = surfacePoint(clip.xy - halfStep, d.x, clip.w);
    normal = normalize(cross(normalize(a - c), normalize(e - b)));
    return true;
}

float curveValue(uint offset, float4 powers) {
    return saturate(dot(asfloat(properties.Load4(batch.y * 1632 + offset)), powers));
}

float3 rotateAxis(float3 v, float3 axis, float sine, float cosine) {
    return cosine * v + sine * cross(axis, v) + (dot(axis, v) * axis) * (1 - cosine);
}

float rateRandom(float x) {
    return exp2(log2(hashAngle(x)));
}

[numthreads(64, 1, 1)]
void simulateDebris(uint3 id : SV_DispatchThreadID) {
    uint record = batch.y * 1632;
    if (id.x >= properties.Load(record + 372)) {
        return;
    }
    uint slot = properties.Load(record + 368) + id.x;
    uint capacity = properties.Load(record + 376);
    if (slot >= capacity) {
        slot -= capacity;
    }
    uint at = properties.Load(record + 400) + slot * properties.Load(record + 404);
    float4 p = asfloat(particles.Load4(at + 48));
    if (!(p.w > 0)) {
        return;
    }
    float4 a = asfloat(particles.Load4(at));
    float4 b = asfloat(particles.Load4(at + 16));
    float4 c = asfloat(particles.Load4(at + 32));
    float3 velocity = float3(a.w, b.w, c.w);
    float3 size = float3(length(a.xyz), length(b.xyz), length(c.xyz));
    float3 ax = normalize(a.xyz), ay = normalize(b.xyz), az = normalize(c.xyz);
    uint4 packed = particles.Load4(at + 64);
    float4 lo = f16tof32(packed & 65535);
    float4 hi = f16tof32(packed >> 16);
    float3 spin = float3(lo.x, hi.x, lo.y);
    float angular = hi.y;
#ifdef BF_CLUSTER
    // 3c24016e %222..1427。独立根实例没有外部场景力列表。
    float dt = asfloat(batch.x);
    float age = (field(204)-p.w)/field(204);
    float r = hashAngle(float(slot)+field(200));
    float remaining = max(0.001,p.w-dt/lerp(field(528),1.0,r));
#ifdef BF_SHELL
    // 02a30ee9 %271..407。FireLogicType 与槽号共同决定该槽是否保留。
    int fireLogic = int(field(1456));
    if ((fireLogic==0 && slot!=0) || (fireLogic==3 && slot>asuint(field(664)))) {
        remaining = 0;
    }
    float2 flags = asfloat(particles.Load2(at+156));
    float3 origin = float3(field(12),field(28),field(44));
    bool deferDepth = asuint(field(588))!=0 && (distance(origin,p.xyz)<=field(592) || age<=field(608));
#endif
    float rr = hashAngle(r);
    float gravity = field(432)*dt*lerp(field(436),1.0,rr);
    float3 noise = volumeNoise.SampleLevel(volumeSampler,p.xzy*float3(2,2,-2)*field(468),0).xyz*2-1;
    noise *= saturate(1+age/max(field(476),1e-5)*(field(472)-1))*field(464);
    float3 wind = asuint(field(480)) != 0 ? triple(484) : 0.0.xxx;
    float3 flow = noise + wind*field(448)*lerp(field(452),1.0,rateRandom(rr+19.9843));
    float3 extra = flow + float3(0,field(460)*lerp(field(456),1.0,rateRandom(rr+25.654)),0);
    float3 rel = velocity + float3(0,gravity,0) - extra;
    float drag = field(440)*lerp(field(444),1.0,rateRandom(rr+8.1254));
    float3 v = extra + rel/(1+length(rel)*dt*drag);
    float3 w = spin*angular + flow*field(496);
    w = w/(1+field(500)*dt*drag*length(w))-flow*field(496);
    float3 axis = length(w)<0.0001 ? float3(0,1,0) : normalize(w);
    float sn,cs;
    sincos(-length(w)*dt,sn,cs);
#ifdef BF_SHELL
    float3 pointScale = triple(612);
#elif defined(BF_ANCHORED)
    float3 pointScale = float3(length(float3(field(0),field(16),field(32))),
        length(float3(field(4),field(20),field(36))),length(float3(field(8),field(24),field(40))));
#else
    float3 pointScale = size;
#endif
    float3x3 current = float3x3(ax,ay,az);
    float3x3 predicted = float3x3(rotateAxis(ax,axis,sn,cs),rotateAxis(ay,axis,sn,cs),rotateAxis(az,axis,sn,cs));
    float3 planePoint = asfloat(particles.Load3(at+136));
    uint2 history = particles.Load2(at+148);
    float3 planeNormal = f16tof32(uint3(history.x&65535,history.x>>16,history.y&65535));
    bool stopped = f16tof32(history.y>>16)>0.5;
    float dep = -1;
    float3 n = float3(0,1,0);
    float best = 1e11;
    float thickness = field(516);
    bool havePlane = false;
    float3 backward = asfloat(views.Load3(frame.x*1024+224));
    float3 arms[8], motions[8], normals[8];
    float depths[8];
    bool resolved[8];
    // %1888..2242。厚度沿八个点累积，最近的有效平面供第二遍补齐。
    [loop] for (uint i=0; i<8; ++i) {
        uint2 raw = particles.Load2(at+72+(i*6 & ~3u));
        float3 local = f16tof32((i&1) ? uint3(raw.x>>16,raw.y&65535,raw.y>>16)
            : uint3(raw.x&65535,raw.x>>16,raw.y&65535));
        local *= pointScale;
        float3 arm = mul(local,predicted);
        float3 pos = p.xyz+v*dt+arm;
        float3 motion = pos-(p.xyz+mul(local,current));
        float3 surface, normal;
        bool behind;
        bool valid = gatherSurface(pos,surface,normal,behind);
#ifdef BF_SHELL
        valid = valid && !deferDepth;
#elif defined(BF_ANCHORED)
        valid = valid && (asuint(field(584)) == 0 || age>field(592));
#endif
        float original = 10000;
        resolved[i] = false;
        if (valid) {
            original = dot(pos-surface,-backward);
            dep = original;
            n = normal;
            thickness += abs(dot(motion,n));
            resolved[i] = dep < thickness;
            if (resolved[i] && abs(dep)<best) {
                best = abs(dep);
                planePoint = surface;
                planeNormal = n;
                havePlane = true;
            }
        }
        if (dep>thickness) {
            dep = 2*thickness-dep;
            n = -n;
            resolved[i] = valid && dep>0;
        }
        if (pos.y > -0.5 && pos.y <= 0 && (!valid || original > -thickness)) {
            dep = -pos.y;
            n = float3(0,1,0);
        }
        arms[i] = arm;
        motions[i] = motion;
        normals[i] = n;
        depths[i] = dep;
    }
    float friction = field(508);
    if (stopped) {
        friction = 1-(1-friction)*(1-friction);
    }
    havePlane = havePlane || dot(planeNormal,planeNormal)>0.1;
    float3 dv = 0, dw = 0;
    uint hits = 0;
    [loop] for (uint j=0; j<8; ++j) {
        float3 arm = arms[j];
        n = normals[j];
        dep = depths[j];
        if (asuint(field(520)) != 0 && havePlane && !resolved[j]) {
            n = planeNormal;
            dep = -dot(p.xyz+v*dt+arm-planePoint,n);
        }
        float3 speed = dt<1e-5 ? 0.0.xxx : motions[j]/dt;
        float vn = dot(speed,n);
        if (dep>=0 && vn<0) {
            float inv = rcp(max(0.0001,dot(arm,arm)));
            float3 tangent = speed-vn*n;
            tangent = dot(tangent,tangent)<1e-5 ? float3(1,0,0) : normalize(tangent);
            [unroll] for (uint k=0; k<2; ++k) {
                float3 dir = k==0 ? n : tangent;
                float factor = k==0 ? 1+field(504) : friction;
                float3 lever = cross(arm,dir);
                float3 impulse = dir*dot(speed,dir)*factor/(1+dot(lever,lever)*inv);
                dv -= impulse;
                dw += cross(arm,impulse)*inv;
            }
            dv += min(dep,-gravity)*n;
            ++hits;
        }
    }
    if (hits>0) {
        v += dv/float(hits);
        w += dw/float(hits);
    }
    stopped = hits>0 && length(v)<field(512) && length(w)<0.25*field(512);
    axis = length(w)<0.0001 ? float3(0,1,0) : normalize(w);
    if (stopped) {
        v = 0;
        w = 0;
    }
    sincos(-length(w)*dt,sn,cs);
#ifdef BF_SHELL
    // %2650..2957。首槽在首次模拟后缩小一帧，随后重取发射变换和速度。
    float3 nextPosition = p.xyz+v*dt;
    float3x3 axes = float3x3(rotateAxis(ax,axis,sn,cs),rotateAxis(ay,axis,sn,cs),rotateAxis(az,axis,sn,cs));
    if (flags.x>0.55) {
        float3x3 basis = float3x3(normalize(float3(field(0),field(16),field(32))),
            normalize(float3(field(4),field(20),field(36))),normalize(float3(field(8),field(24),field(40))));
        precise float t = ((field(200)+field(192))+float(slot))+asfloat(globals.Load(0));
        precise float q = t*0.00998771470040083;
        precise float cycle = q>=-q ? frac(abs(q)) : -frac(abs(q));
        precise float phase = cycle*100.12300109863281;
        precise float previous = frac((cycle*87.70466613769531+2.6279077529907227)*(phase+3));
        nextPosition = origin + basis[1]*(field(636)+field(568)*frac(previous+field(200)));
        axes = shellAxes(phase,field(200),previous,basis);
        v = shellVelocity(phase,field(200),previous,basis,origin,dt);
    }
    size = triple(612);
    bool first = slot==0 && field(192)<5 && p.w==field(204);
    if (first) {
        size = 0.05.xxx;
    } else if (flags.y==1 && asuint(field(604))!=0) {
        float fov = field(1440);
        float projection = fov==1 ? 1.7674933671951294 : rcp(tan(radians(fov)*0.5));
        float ratio = projection*asfloat(views.Load(frame.x*1024+468));
        size *= 1+(ratio-1)*field(648)*(1-saturate(age/field(600)));
    }
    particles.Store(at+156,asuint(first?1.0:saturate(flags.x-0.5)));
    particles.Store4(at,asuint(float4(axes[0]*size.x,v.x)));
    particles.Store4(at+16,asuint(float4(axes[1]*size.y,v.y)));
    particles.Store4(at+32,asuint(float4(axes[2]*size.z,v.z)));
#else
    particles.Store4(at,asuint(float4(rotateAxis(a.xyz,axis,sn,cs),v.x)));
    particles.Store4(at+16,asuint(float4(rotateAxis(b.xyz,axis,sn,cs),v.y)));
    particles.Store4(at+32,asuint(float4(rotateAxis(c.xyz,axis,sn,cs),v.z)));
    float3 nextPosition = p.xyz+v*dt;
#ifdef BF_ANCHORED
    if (p.w == field(204)) {
        precise float t = ((field(200)+field(192))+float(slot))+asfloat(globals.Load(0));
        precise float q = t*0.00998771470040083;
        precise float cycle = q>=-q ? frac(abs(q)) : -frac(abs(q));
        precise float first = (cycle*87.70466613769531+2.6279077529907227)*(cycle*100.12300109863281+3);
        float3x3 basis;
        int count = asint(field(524));
        nextPosition = anchorPosition(count>0 ? slot%uint(count) : slot,frac((first+field(200))-floor(first)),basis);
    }
#endif
#endif
    particles.Store4(at+48,asuint(float4(nextPosition,remaining)));
    particles.Store2(at+64,uint2(pair16(axis.x,axis.y),pair16(axis.z,length(w))));
    particles.Store3(at+136,asuint(planePoint));
    particles.Store2(at+148,uint2(pair16(planeNormal.x,planeNormal.y),pair16(planeNormal.z,stopped?1.0:0.0)));
#else
    float amount = lo.z;
    float2 history = float2(lo.w, hi.w);
    float dt = asfloat(batch.x);
    float life = field(204);
    float age = (life - p.w) / life;
    float remaining = p.w - dt;
    float3 accelerated = velocity;
    accelerated.y += field(636) * dt * lerp(field(640), 1.0, rateRandom(amount + 5.654));
    float3 predicted = p.xyz + accelerated * dt;
    predicted.y -= field(664);

    float3 surface, n;
    bool behind;
    bool visible = gatherSurface(predicted, surface, n, behind);
    float3 eye = asfloat(views.Load3(frame.x * 1024 + 624));
    float separation = distance(surface, eye) - distance(predicted, eye);
    bool ceiling = -n.y > 0.5;
    float thickness = ceiling ? 1.0 : field(668);
    float last = history.x == 0 ? separation : history.x;
    bool entering = separation < 0 && separation > -thickness && last >= 0;
    bool reverse = last < -1 && !entering && last > -1 - thickness && separation >= -5 &&
        (ceiling || saturate(hi.z - remaining) > field(684));
    bool contact = visible && (entering || reverse);
    bool outside = !visible || (behind && !contact);
    if (reverse) {
        n = -n;
    }

    // %907..992 扰动法线，低速且朝上时切换到切向滑动。
    float seed = field(200);
    precise float t = ((seed + field(192)) + float(slot)) + asfloat(globals.Load(0));
    precise float q = t * 0.00998771470040083;
    precise float cycle = q >= -q ? frac(abs(q)) : -frac(abs(q));
    precise float phase = cycle * 100.12300109863281;
    precise float previous = frac((cycle * 87.70466613769531 + 2.6279077529907227) * (phase + 3));
    float3 randomAxis;
    randomAxis.x = previous;
    randomAxis.y = sampleNext(phase, 6, 0, previous);
    randomAxis.z = sampleNext(phase, 9, 0, previous);
    float perturb = sampleNext(phase, 12, 0, previous) * field(652);
    float3 bounceNormal = direction(lerp(n, cross(randomAxis * 2 - 1, n), perturb));
    float3 normalSpeed = dot(bounceNormal, accelerated) * bounceNormal;
    float3 rebound = lerp(field(656), hashAngle(amount + 3.654), field(660)) * normalSpeed;
    bool sliding = dot(rebound, rebound) <= field(672) * field(672) && n.y > 0.5;
    float friction = lerp(field(644), hashAngle(amount + 6.13151), field(648));
    float3 response = sliding ?
        (accelerated - dot(n, accelerated) * n) * (1 - saturate(friction * field(676))) :
        (accelerated - normalSpeed) * (1 - saturate(friction)) - rebound;
    bool stopped = (contact && dot(response, response) < field(680)) || (outside && abs(history.y) > 1.5);
    float3 next = stopped ? 0.0.xxx : (contact ? response : accelerated);
    if (!stopped && (asuint(field(728)) != 0 || !contact)) {
#ifdef BF_ATLAS
        // c5357049 %1059..1130，采样点用平均风速平移，阻力使用粒子自己的随机风速。
        float3 wind = asfloat(views.Load3(frame.x * 1024 + 912));
        float3 strength = triple(756);
        float2 horizontal = wind.xy * wind.z * strength.x;
        float3 mean = float3(horizontal.x, field(768), horizontal.y) * lerp(float3(strength.y,
            strength.z, strength.y), 1.0.xxx, 0.5);
        float3 pos = p.xyz - field(192) * mean;
        float3 noise = volumeNoise.SampleLevel(volumeSampler, pos.xzy * float3(2,2,-2) * field(776), 0).xyz * 2 - 1;
        float elapsed = saturate(1 - remaining / max(hi.z, 1e-6));
        float square = elapsed * elapsed;
        float weight = curveValue(780, float4(square * elapsed, square, elapsed, 1));
        float3 flow = noise * field(772) * weight;
        flow.xz += horizontal * lerp(strength.y, 1.0, rateRandom(amount + 19.9843));
        flow.y += field(768) * lerp(strength.z, 1.0, rateRandom(amount + 25.654));
#else
        // %1051..1082 从更新后的寿命比例计算噪声，%2144..2148 叠加竖直偏置。
        float3 noise = volumeNoise.SampleLevel(volumeSampler, p.xzy * float3(2,2,-2) * field(716), 0).xyz * 2 - 1;
        float elapsed = saturate(1 - remaining / max(hi.z, 1e-6));
        float weight = saturate(1 + elapsed / max(field(724), 1e-5) * (field(720) - 1));
        float3 flow = noise * field(712) * weight;
        flow.y += field(708) * lerp(field(704), 1.0, rateRandom(amount + 25.654));
#endif
        float3 relative = next - flow;
        float drag = field(688) * dt * length(relative) * lerp(field(692), 1.0, rateRandom(amount + 8.1254));
        next = relative * (1.0 / (1.0 + drag)) + flow;
    }
    if (dt > 0.0002) {
        p.xyz += next * dt;
        history.x = contact ? abs(separation) * sign(history.x) : separation;
        history.y = (contact && sliding) || stopped ? 2.0 : 1.0;
        velocity = next;
    }

    float blend = saturate(dt * 20);
    if (stopped) {
        float3 correction = cross(n, sign(dot(n, ay)) * ay);
        if (dot(correction, correction) > field(628) * field(628)) {
            spin = correction;
            angular = field(632) * 3.1415927410125732 * length(correction);
        } else {
            angular -= blend * angular;
        }
    } else if (contact) {
        float roll = length(velocity) * 3.1415927410125732;
        if (abs(history.y) > 1.5) {
            float3 tilted = rotateAxis(ay, spin, sin(angular * dt), cos(angular * dt));
            spin = lerp(spin, direction(cross(n, tilted)), blend);
            angular = roll;
        } else {
            spin = cross(n, velocity);
            float randomRoll = (sampleNext(phase, 15, 0, previous) * 2 - 1) * roll;
            float weight = hashAngle(sampleNext(phase, 18, seed, previous) + float(slot));
            precise float x = (phase + 21) + previous;
            precise float value = x * x * 0.8759692311286926;
            float factor = frac((seed - floor(value)) + value);
            float limit = radians(field(616)) * lerp(field(756), field(760), weight) * lerp(1.0, field(620), factor);
            angular = sign(randomRoll) * min(abs(randomRoll), limit);
        }
    }
    spin = direction(spin);
    float sine, cosine;
    sincos(angular * dt, sine, cosine);
    float4 powers = float4(age * age * age, age * age, age, 1);
    size *= curveValue(468, powers);
    size *= float3(curveValue(484, powers), curveValue(500, powers), curveValue(516, powers));
    particles.Store4(at, asuint(float4(rotateAxis(ax, spin, -sine, cosine) * size.x, velocity.x)));
    particles.Store4(at + 16, asuint(float4(rotateAxis(ay, spin, -sine, cosine) * size.y, velocity.y)));
    particles.Store4(at + 32, asuint(float4(rotateAxis(az, spin, -sine, cosine) * size.z, velocity.z)));
    particles.Store4(at + 48, asuint(float4(p.xyz, remaining)));
    particles.Store2(at + 64, uint2(pair16(spin.x, spin.y), pair16(spin.z, angular)));
    particles.Store(at + 76, pair16(history.x, history.y));
#endif
}
#endif
