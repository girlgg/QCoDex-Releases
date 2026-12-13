#pragma once
#include <qcodex/asset/image.hpp>
namespace qcodex::assets {
    /** @brief 核验资产诊断、维度拓扑、所选原生载荷与连续 mip 范围的一致性，require_mip_chain 要求覆盖到末级；不替代来源 lease 核验。 */
    bool native_payload_complete(const asset::ImageData &, bool require_mip_chain = false);
}
