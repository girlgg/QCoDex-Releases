#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "streams.hpp"
#include <qcodex/http/http.hpp>
#include <qcodex/asset/stream_progress.hpp>
#include "../read_builds.hpp"
#include <qcodex/memory/budget.hpp>
#include <mutex>
#include <unordered_map>

namespace qcodex::asset_readers::ff25::native {
    struct CdnData {
        StreamData data;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> leases;
    };
    /** @brief 核验本地 CDN 目录及对象；共享不可变目录索引，请求持有独立文件观察和成员租约。 */
    class CdnStore final {
        struct Index;
        struct View;

    public:
        /** @brief 本次读取固定的目录索引与实际输入租约；准备后可供并发只读查询。 */
        class ReadSession final {
        public:
            /** @brief 返回准备成功时的输入租约；未准备时为空，发布结果须保留并核验它。 */
            std::shared_ptr<const asset::ISourceLease> lease() const;
            /** @brief 发布前复核本次可用图像读取固定的缓存包目录与索引。 */
            bool verify_cache_packages(diagnostics::Failure &, std::stop_token) const;

        private:
            friend class CdnStore;
            std::shared_ptr<const View> view;
        };
        /** @brief 接管缓存路径和共享成本账本；只在显式空闲回收时移除未被请求持有的索引。 */
        CdnStore(std::filesystem::path cache, std::shared_ptr<memory::Budget> cpu);
        /** @brief 固定当前目录成员和文件观察，合并同修订的在途构建；不按索引大小拒绝复用。 */
        bool prepare_session(const std::filesystem::path &, ReadSession &, diagnostics::Failure &, std::stop_token);
        bool read(const std::filesystem::path &game_root,
            const Streams &,
            std::uint64_t key,
            std::size_t expected,
            CdnData &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const asset::StreamProgressSink &progress = {},
            const ReadSession *session = nullptr);
        bool read_available_image(const std::filesystem::path &,
            const Streams &,
            std::uint64_t key,
            std::size_t expected,
            CdnData &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const asset::StreamProgressSink &progress = {},
            const ReadSession *session = nullptr);
        bool read_cached_shader(const std::filesystem::path &,
            const Streams &,
            std::uint64_t key,
            std::size_t expected,
            CdnData &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {});

    private:
        enum class Lookup {
            required_image,
            available_image,
            cached_shader
        };
        bool read_impl(const std::filesystem::path &,
            const Streams &,
            std::uint64_t,
            std::size_t,
            Lookup lookup,
            CdnData &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const asset::StreamProgressSink &,
            const ReadSession * = nullptr);
        struct Entry;
        bool find(const std::filesystem::path &,
            std::uint64_t,
            Entry &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const ReadSession *);
        void trim_idle();
        std::shared_ptr<std::timed_mutex> gate(const std::string &);
        std::mutex migration_mutex;
        bool migrated = false;
        std::filesystem::path cache;
        std::mutex mutex;
        std::map<std::filesystem::path, std::shared_ptr<const Index>> indices;
        std::shared_ptr<memory::Budget> cpu;
        ReadBuilds builds;
        std::unordered_map<std::string, std::weak_ptr<std::timed_mutex>> gates;
        memory::Reclaimer reclaim;
    };
} // namespace qcodex::asset_readers::ff25::native
