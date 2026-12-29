#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/export/exporter.hpp>

namespace qcodex::exporting {
    namespace detail {
        struct MaterialInput;
    }
    /// @brief 只在当前冻结发生项内串行填充；只缓存成功的原始读取，目标转换和警告各自持有。
    struct ExportInputs {
        /// @brief 跨行仅延续一个来源组。编码器另持自己的引用，预取换组不影响在途发布。
        std::shared_ptr<const catalog::Service::SourceRead> group;
        std::uint64_t opened_groups = 0, reused_groups = 0;
        std::vector<std::pair<asset::ModelReadOptions, std::shared_ptr<const asset::SourceModel>>> models;
        std::vector<std::pair<asset::ImageReadOptions, std::shared_ptr<const asset::SourceImage>>> images;
        std::shared_ptr<const asset::SourceAnimation> animation;
        std::shared_ptr<const asset::SourceAudio> audio;
        std::shared_ptr<const asset::SourceNative> native;
        asset::RecordBatch batch;
        std::shared_ptr<const asset::SourceRecord> configuration;
        std::vector<std::shared_ptr<const asset::SourceSkeleton>> skeletons;
        std::vector<std::pair<std::optional<asset::ImageReadOptions>, std::shared_ptr<const detail::MaterialInput>>>
            materials;
        std::uint64_t reads = 0, reuses = 0;

        /// @brief 按原始读取请求计数，包含预取和读取失败，不表示磁盘访问次数。
        void record(bool reused) {
            if (reused) {
                ++reuses;
            } else {
                ++reads;
            }
        }
        /// @brief 仅选择导出需要的原生图像级别，曝光与通道视图留给编码器。
        static asset::ImageReadOptions image_options(const ImageConfiguration &config, bool native_mips) {
            asset::ImageReadOptions options;
            options.native_mips = native_mips;
            if (config.quality == ImageQuality::highest) {
                options.mip = 0;
            } else if (config.quality == ImageQuality::mip) {
                options.mip = config.mip;
            }
            return options;
        }
        /// @brief 当前文件导出仅按 mip 与原生级链选择图像，其余读取参数固定。
        static bool same_image(const asset::ImageReadOptions &a, const asset::ImageReadOptions &b) {
            return a.mip == b.mip && a.native_mips == b.native_mips;
        }
    };
}
