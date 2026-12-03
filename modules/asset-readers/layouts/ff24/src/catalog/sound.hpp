#pragma once

#include "records.hpp"

namespace qcodex::asset_readers::ff24::native {
    class CdnStore;
}

namespace qcodex::asset_readers::ff24::catalog_detail {
    /// @brief 借用原 FF/FP 的预载字节。根中的指针槽保留原始编码，实际位置由 loader 绑定。
    bool sound_preload(const native::serialization::Memory &,
        std::size_t header,
        native::ByteSpan root,
        native::ByteSpan &,
        diagnostics::Failure &);

    /// @brief 按冻结的 sndasset 发生项读取原生信息及 Raw Opus 流。外部流可按源目录从 CDN 补读。
    bool read_sound(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const asset::AssetRef &,
        const native::CdnStore &,
        asset::SourceAudio &,
        diagnostics::Failure &,
        std::stop_token);
}
