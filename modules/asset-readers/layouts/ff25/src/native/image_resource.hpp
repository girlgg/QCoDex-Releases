#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "cdn.hpp"
#include "../parallel_read.hpp"
#include <qcodex/asset/source.hpp>

namespace qcodex::asset_readers::ff25::native {
    struct ImageInput;
    /** @brief 在一次同步图像读取中复用明确安装内的流索引及缓存，持有实际输入租约。
     * @note installation 和 cdn 借用至本对象销毁；调用者在发布前核验 bind 生成的来源 lease。
     */
    class ImageStreams final {
    public:
        ImageStreams(const source::SourceContext &installation,
            CdnStore &cdn,
            std::optional<std::uint32_t> mip,
            const asset::StreamProgressSink &progress,
            std::stop_token stop,
            cache::ICache *indices = nullptr);
        /// @brief 按完整流键及声明解压长度读取，先查明确本地来源，再查缓存及CDN 补齐。
        bool read(std::uint64_t key, std::size_t size, StreamData &, diagnostics::Failure &);
        /// @brief 读取结清后核验缓存包目录，并将实际使用的文件及来源租约合入收据。
        bool bind(asset::SourceReceipt &, diagnostics::Failure &) const;

    private:
        const source::SourceContext &installation;
        CdnStore &cdn;
        std::optional<std::uint32_t> mip;
        asset::StreamProgressSink progress;
        ReadProgress<asset::StreamProgress> updates;
        std::stop_token stop;
        cache::ICache *indices;
        std::once_flag streams_once, catalog_once;
        bool streams_ready = false, catalog_ready = false;
        diagnostics::Failure streams_failure, catalog_failure;
        CdnStore::ReadSession catalog_session;
        std::optional<Streams> streams;
        std::mutex files_mutex;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
    };
    /// @brief 将已清理对象引用的图像输入和完整来源身份编码为读取器私有 CBOR 字节载荷。
    /// @param[in] input 按值接管原始 header、streams 和 resident 字节；不准备 GPU 图像。
    /// @param[out] output 仅在编码完整成功后发布，字段格式身份仍由本读取器拥有。
    bool retain_image_payload(const asset::SourceReceipt &source,
        ImageInput input,
        asset::ProviderPayload &output,
        diagnostics::Failure &failure);
    /// @brief 还原读取器私有图像载荷；严格核验协议与三个 CBOR byte string 字段。
    /// @param[out] output 仅在整个载荷解码成功后写入；来源 lease 由实际读取流程复核。
    bool restore_image_payload(
        const asset::ProviderPayload &payload, ImageInput &output, diagnostics::Failure &failure);
    bool read_image_resource(const source::SourceContext &,
        const asset::SourceReceipt &,
        const asset::MaterialImage &,
        std::uint32_t,
        const asset::ImageReadOptions &,
        CdnStore &,
        asset::SourceMaterialImage &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        cache::ICache &indices);
}
