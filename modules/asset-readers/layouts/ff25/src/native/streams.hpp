#pragma once
#include "oodle.hpp"
#include <qcodex/cache/contracts.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/source/context.hpp>
#include <qcodex/asset/source.hpp>
#include <array>
#include <functional>
#include <stop_token>

namespace qcodex::asset_readers::ff25::native {
    /** @brief 已实际读取且内容相同的音频物理副本；偏移和长度为 XSUB 文件字节范围。 */
    struct AudioStreamLocation {
        std::string source;
        std::uint64_t offset = 0, stored_size = 0;
    };
    struct StreamData {
        std::vector<std::uint8_t> bytes;
        std::string source;
        std::vector<AudioStreamLocation> audio_locations;
    };
    using StreamReader = std::function<bool(std::uint64_t, std::size_t, StreamData &, diagnostics::Failure &)>;
    class Streams final {
    public:
        static bool open(const std::filesystem::path &root,
            Streams &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {});
        static bool open(const source::SourceContext &,
            Streams &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {});
        /** @brief 为图像加入同次安装明确发现的兼容共享成员；普通及 shader 读取仍使用 open。 */
        static bool open_images(const source::SourceContext &,
            Streams &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            cache::ICache *indices = nullptr);
        bool read(std::uint64_t key,
            std::size_t expected,
            StreamData &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool read_audio_object(std::uint64_t key,
            std::size_t minimum,
            std::size_t maximum,
            bool allow_container,
            StreamData &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const;
        bool decode_download(std::span<const std::uint8_t>,
            std::uint64_t key,
            std::size_t expected,
            std::vector<std::uint8_t> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> leases() const;
        std::shared_ptr<const asset::ISourceLease> bind_lease(std::shared_ptr<const asset::ISourceLease>) const;
        Streams() = default;

    private:
        bool initialize(std::vector<std::filesystem::path> roots,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            cache::ICache *indices = nullptr);
        struct Entry {
            std::uint64_t key, packed;
        };
        struct Package {
            std::shared_ptr<const io::ReadOnlyFile> file;
            /// @brief 按文件身份与打开修订共享有序表，目录和文件租约仍由本次读取核验。
            std::shared_ptr<const std::vector<Entry>> entries;
        };
        std::vector<Package> packages;
        std::unique_ptr<Oodle> oodle;
        std::shared_ptr<const asset::ISourceLease> membership;
    };
} // namespace qcodex::asset_readers::ff25::native
