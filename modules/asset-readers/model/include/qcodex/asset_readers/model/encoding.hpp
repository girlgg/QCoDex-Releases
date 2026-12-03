#pragma once
#include <qcodex/asset/model.hpp>
#include <cstdint>

namespace qcodex::asset_readers::model {
    /** @brief 解出两种格式共同的 IEEE binary16 UV 数值；保留负零、无穷与 NaN 分类。
     * @note 各格式的切线与蒙皮编码分别处理，本函数不改变其数学约定。
     */
    float half_float(std::uint16_t bits);

    /** @brief 以最近值、偶数优先将 Float32 编码为 IEEE binary16，保留符号及特殊值分类。 */
    std::uint16_t float_half(float value);

    /** @brief 按两种格式共同的 S16/32767 编码核验并归一化局部四元数。
     * @param[in] encoded 四个原始有符号分量，保持原生分量顺序。
     * @param[out] rotation 仅长度与单位四元数相差不超过 0.002 时替换。
     * @retval false 原始长度不属于已实现的局部旋转范围；格式调用者保留自身诊断。
     * @note 不解释参考四元数、palette 或骨架绑定坐标系。
     */
    bool local_rotation(const std::array<std::int16_t, 4> &encoded, asset::Vec4 &rotation);
}
