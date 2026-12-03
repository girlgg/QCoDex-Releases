#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "streams.hpp"
#include <qcodex/http/http.hpp>
#include <qcodex/asset/stream_progress.hpp>
namespace qcodex::asset_readers::ff24::native {
    struct CdnData {
        StreamData data;
        std::shared_ptr<const io::ReadOnlyFile> lease;
    };
    class CdnStore final {
    public:
        CdnStore(std::filesystem::path cache) : cache(std::move(cache)) {}
        bool read(const Streams &,
            const std::filesystem::path &installation,
            std::uint64_t,
            std::size_t,
            const compression::Oodle &,
            CdnData &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const asset::StreamProgressSink &) const;

        /// @brief 按外部音流的解包长度范围读取已核验缓存或按需下载。
        bool read_sound(const Streams &,
            const std::filesystem::path &installation,
            std::uint64_t key,
            StreamExtent,
            const compression::Oodle &,
            CdnData &,
            diagnostics::Failure &,
            std::stop_token) const;

        /** @brief 只读取可用图像缓存，用于未指定 mip 的首轮显示。 */
        bool read_available_image(const Streams &,
            const std::filesystem::path &,
            std::uint64_t,
            std::size_t,
            const compression::Oodle &,
            CdnData &,
            diagnostics::Failure &,
            std::stop_token,
            const asset::StreamProgressSink &) const;

    private:
        enum class Lookup {
            download,
            available_image
        };
        bool read_impl(const Streams &,
            const std::filesystem::path &,
            std::uint64_t,
            StreamExtent,
            const compression::Oodle &,
            Lookup,
            CdnData &,
            diagnostics::Failure &,
            std::stop_token,
            const asset::StreamProgressSink &) const;
        std::filesystem::path cache;
    };
} // namespace qcodex::asset_readers::ff24::native
