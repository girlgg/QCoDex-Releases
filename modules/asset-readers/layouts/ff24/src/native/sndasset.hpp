#pragma once

#include "bytes.hpp"
#include <qcodex/asset/audio.hpp>
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <stop_token>

namespace qcodex::asset_readers::ff24::native::sndasset {
    inline constexpr std::string_view children[] = {"resident_backing", "inline_preload"};

    /// @brief 声音源、条件分支及已核验的驻留包装布局。
    struct Layout {
        iw_fastfile::RecordLayout root, resident_wrapper;
        std::size_t max_stream_padding = 0, preload_alignment = 0, backing_alignment = 0;
        std::uint32_t backing_inline_mask = 0;
        std::uint8_t opus_selector = 0, procedural_selector = 0, reverb_selector = 0, empty_selector = 0;
        std::uint64_t resident_token = 0;
    };

    /// @brief 读取已识别载荷形式的播放参数，键保持原始 KAPI 命名空间。
    struct RawOpus {
        std::uint64_t key = 0;
        std::uint32_t seek_bytes = 0, encoded_bytes = 0, frames = 0, rate = 0, channel_count = 0;
        bool resident = false;
    };

    /// @brief 解释固定原始根的 Raw Opus 分支，其他编码返回可展示的诊断。
    bool raw_opus(ByteSpan, const Layout &, RawOpus &, diagnostics::Failure &);

    /// @brief 解码 KAPI 逻辑对象，逐包核对 seek 坐标，发布所声明长度的 PCM16。
    bool decode(const RawOpus &,
        const Layout &,
        ByteSpan,
        ByteSpan preload,
        asset::AudioDecoded &,
        diagnostics::Failure &,
        std::stop_token);
}
