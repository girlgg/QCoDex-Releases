#pragma once
#include "content.hpp"
#include <qcodex/asset/scene.hpp>

namespace qcodex::asset_readers::frostbite {
    /** @brief 从冻结安装准备原生 LTC 逆矩阵和固定光照阶段生成的积分表。 */
    bool read_area_light_tables(ContentRead &, asset::SceneAreaLighting &, diagnostics::Failure &);
}
