#pragma once
#include <qcodex/asset/animation.hpp>
#include <QVariantMap>

namespace qcodex::desktop {
    /** @brief 投影已核验来源文档中的原生事件及参数，保留原始事件索引和时间坐标。 */
    QVariantMap animation_event_row(const asset::AnimDocument &, std::size_t index);
}
