#pragma once

#include "bytes.hpp"
#include <qcodex/asset/audio.hpp>
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <stop_token>

namespace qcodex::asset_readers::ff24::native::sndasset {
    inline constexpr std::size_t root_size = 88, max_stream_padding = 15;
    inline constexpr std::size_t backing_slot = 0x08, resident_key = 0x10, external_key = 0x18, preload_slot = 0x28,
                                 preload_size = 0x30, pcm_prefix_size = 0x34, seek_size = 0x38, encoded_size = 0x3c,
                                 frame_count = 0x40, sample_rate = 0x44, codec = 0x4d, channels = 0x4f;

    // 只命名有原生读者或消费者证据的字段。两个 KAPI 键保留全宽。
    inline constexpr iw_fastfile::SourceWord fields[] = {
        {"registered_asset_key", 0, 8, "u64 LE", true},
        {"resident_backing", backing_slot, 8, "DataRef token", true},
        {"resident_key_or_inline_descriptor", resident_key, 8, "u64 LE", true},
        {"external_stream_key", external_key, 8, "u64 LE", true},
        {"inline_preload", preload_slot, 8, "presence token", true},
        {"inline_preload_bytes", preload_size, 4, "u32 LE"},
        {"resident_pcm_prefix_bytes", pcm_prefix_size, 4, "u32 LE"},
        {"seek_table_bytes", seek_size, 4, "u32 LE"},
        {"encoded_audio_bytes", encoded_size, 4, "u32 LE"},
        {"sample_frames", frame_count, 4, "u32 LE"},
        {"sample_rate_hz", sample_rate, 4, "u32 LE"},
        {"envelope_boundary_0", 0x48, 2, "u16 LE"},
        {"envelope_boundary_1", 0x4a, 2, "u16 LE"},
        {"flags", 0x4c, 1, "u8", true},
        {"codec_selector", codec, 1, "u8"},
        {"mode", 0x4e, 1, "u8", true},
        {"channel_count", channels, 1, "u8"},
        {"envelope_level_0", 0x50, 1, "u8"},
        {"envelope_level_1", 0x51, 1, "u8"},
        {"envelope_level_2", 0x52, 1, "u8"},
        {"envelope_level_3", 0x53, 1, "u8"},
    };

    /// @brief 读取已识别载荷形式的播放参数，键保持原始 KAPI 命名空间。
    struct RawOpus {
        std::uint64_t key = 0;
        std::uint32_t seek_bytes = 0, encoded_bytes = 0, frames = 0, rate = 0, channel_count = 0;
        bool resident = false;
    };

    /// @brief 解释固定原始根的 Raw Opus 分支，其他编码返回可展示的诊断。
    bool raw_opus(std::span<const std::uint8_t, root_size>, RawOpus &, diagnostics::Failure &);

    /// @brief 解码 KAPI 逻辑对象，逐包核对 seek 坐标，发布所声明长度的 PCM16。
    bool decode(
        const RawOpus &, ByteSpan, ByteSpan preload, asset::AudioDecoded &, diagnostics::Failure &, std::stop_token);
}
