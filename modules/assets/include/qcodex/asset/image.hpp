#pragma once
#include <qcodex/asset/stream_progress.hpp>
#include <qcodex/asset/diagnostic.hpp>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <variant>
#include <utility>

namespace qcodex::asset {
    /**
     * @brief 图像二维、三维、数组或 cube 的原生维度。
     */
    enum class ImageDimension {
        d2,
        d3,
        d2_array,
        cube
    };
    /**
     * @brief 原始图像与预览像素的读取参数；指定 mip 缺失时按本地、缓存、CDN 顺序读取。
     */
    struct ImageReadOptions {
        std::optional<std::uint32_t> mip;
        bool rgba = false, native_mips = true, tone_map = false;
        /// @brief 显式二维平面选择；cube 的 layer 为面索引，三维 slice 为所选 mip 内深度索引。
        std::uint32_t slice = 0, layer = 0;
        /// @brief 显示请求的中间切片与三角滤波策略；原始载荷身份不含这些参数。
        bool middle_slice = false, triangle_filter = false;
        StreamProgressSink stream_progress;
        bool metadata_only = false;
        /// @brief 仅限制 RGBA8 显示副本的最大像素边长，零保留原尺寸，不改变原生载荷。
        std::uint32_t max_edge = 0;
        std::optional<std::uint32_t> native_max_edge;
        /// @brief 预览优先保留选中级至独立分片末尾的连续原生级别。无独立分片时沿用 native_mips。
        bool prefer_independent_part = false;
    };
    /**
     * @brief 一个原生 mip 的像素尺寸、层数及编码字节。
     */
    struct ImageMip {
        std::uint32_t level = 0, width = 0, height = 0, depth = 1, array_layers = 1;
        std::vector<std::uint8_t> bytes;
    };
    /**
     * @brief 图像身份、原生布局与可选预览像素，导出应按原始 mip 数据消费。
     * @note 保留原始格式字节，与视口设置及缩略图无关。
     */
    struct ImageData {
        std::string logical_key, source, source_sha256;
        std::uint32_t internal_format = 0, dxgi_format = 0, width = 0, height = 0, depth = 1, array_layers = 1,
                      mip_count = 0;
        ImageDimension dimension = ImageDimension::d2;
        bool srgb = false, mip_selectable = true;
        std::optional<std::uint32_t> selected_mip;
        /**
         * @brief 借用选中 mip 的原生字节，不分配或复制。
         * @return 借用有效至本对象的存储修改或销毁；跨请求须持有本对象的不可变所有权。
         */
        const std::vector<std::uint8_t> &native_payload() const {
            static const std::vector<std::uint8_t> empty;
            if (!native_storage) {
                return empty;
            }
            if (const auto *selected = std::get_if<std::vector<std::uint8_t>>(native_storage.get())) {
                return *selected;
            }
            const auto &mips = std::get<std::vector<ImageMip>>(*native_storage);
            return mips.empty() ? empty : mips.front().bytes;
        }
        /// @brief 借用从 selected_mip 开始的连续范围，可能仅覆盖一个独立分片；仅持有选中载荷时返回空集合。
        const std::vector<ImageMip> &native_mips() const {
            const auto *mips = native_storage ? std::get_if<std::vector<ImageMip>>(native_storage.get()) : nullptr;
            static const std::vector<ImageMip> empty;
            return mips ? *mips : empty;
        }
        /// @brief 持有当前原生字节与 mip 列表。后续追加或替换不会改变已借出的数据。
        std::shared_ptr<const void> native_owner() const {
            return native_storage;
        }
        /// @brief 转移仅选中 mip 的所有权，并释放此前原生存储。
        void set_native_payload(std::vector<std::uint8_t> bytes) {
            native_storage = std::make_shared<NativeStorage>(std::move(bytes));
        }
        /// @brief 转移连续范围的所有权，首项同时是选中载荷，无第二份字节副本。
        void set_native_mips(std::vector<ImageMip> mips) {
            native_storage = std::make_shared<NativeStorage>(std::move(mips));
        }
        /// @brief 构造读取结果时顺序追加原生 mip；调用方负责连续布局，切换存储时释放单 mip。
        void append_native_mip(ImageMip mip) {
            if (!native_storage || !std::holds_alternative<std::vector<ImageMip>>(*native_storage)) {
                native_storage = std::make_shared<NativeStorage>(std::vector<ImageMip>{});
            } else if (native_storage.use_count() != 1) {
                native_storage = std::make_shared<NativeStorage>(*native_storage);
            }
            std::get<std::vector<ImageMip>>(*native_storage).push_back(std::move(mip));
        }
        std::uint32_t pixel_width = 0, pixel_height = 0;
        /// @brief 可选的有损 RGBA8 显示副本，不代表原始位深或数值；导出和数据纹理上传读取原生载荷。
        std::vector<std::uint8_t> rgba;
        std::optional<std::string> name;
        std::optional<DataDiagnostic> diagnostic;
        bool native_preview_omitted = false;
        /// @brief 本次实时地图预览允许按画面更新此普通二维纹理。
        bool map_mip_streamable = false;
        /// @brief 本次实时读取允许后台补齐更细级别。由提供方按原生布局和输入约束标记，不随快照归档。
        bool automatic_mip_upgrade = false;

    private:
        using NativeStorage = std::variant<std::vector<std::uint8_t>, std::vector<ImageMip>>;
        /// @brief 快照间共享原生字节；替换载荷或追加 mip 时先取得自己的存储。
        std::shared_ptr<NativeStorage> native_storage;
    };
}
