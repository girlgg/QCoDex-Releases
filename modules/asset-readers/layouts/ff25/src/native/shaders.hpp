#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "cdn.hpp"
#include "fastfile/package.hpp"
#include <qcodex/asset/diagnostic.hpp>

namespace qcodex::asset_readers::ff25::native {
    struct ShaderFetch {
        std::string state;
        std::optional<std::string> sha256;
        std::optional<asset::DataDiagnostic> diagnostic;
    };
    struct ShaderProgram {
        fastfile::Bytes bytes;
        std::string state, source, sha256;
    };
    struct TechniqueSetLayout {
        std::vector<std::uint64_t> masks;
        std::size_t references_offset = 0, technique_count = 0;
    };
    bool technique_set_layout(
        fastfile::ByteSpan, TechniqueSetLayout &operation_output, diagnostics::Failure &operation_failure);
    bool original_dxbc_sha256(
        fastfile::ByteSpan, std::string &operation_output, diagnostics::Failure &operation_failure, std::stop_token);
    class ShaderReader final {
    public:
        ShaderReader(const source::SourceContext &installation,
            CdnStore &cdn,
            std::optional<Streams> &streams,
            std::stop_token stop)
            : installation(installation), root(installation.asset_root), cdn(cdn), streams(streams), stop(stop) {}
        bool fetch(const fastfile::PackageGraph &,
            fastfile::ByteSpan header,
            std::span<const fastfile::zone::View> sources,
            ShaderFetch &operation_output,
            diagnostics::Failure &operation_failure);
        bool program(const fastfile::PackageGraph &,
            fastfile::ByteSpan header,
            std::span<const fastfile::zone::View> sources,
            ShaderProgram &operation_output,
            diagnostics::Failure &operation_failure);
        /**
         * @brief 按实际文件对象及同一 Streams 输入复用不可变租约；新增输入时另建快照。
         * @note 返回值拥有文件和成员租约，不借用读取器；不同文件对象不按路径或内容合并。
         */
        std::shared_ptr<const asset::ISourceLease> input_lease();
        const auto &cache_leases() const {
            return files;
        }

    private:
        bool read(const fastfile::PackageGraph &,
            fastfile::ByteSpan,
            std::span<const fastfile::zone::View>,
            ShaderFetch &operation_output,
            diagnostics::Failure &operation_failure);
        const source::SourceContext &installation;
        std::filesystem::path root;
        CdnStore &cdn;
        std::optional<Streams> &streams;
        std::stop_token stop;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
        /// @brief 仅供本读取器比较输入身份；已返回租约独立拥有原输入，不随下一快照改变。
        std::shared_ptr<const asset::ISourceLease> lease_snapshot;
        const Streams *lease_streams = nullptr;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> lease_files;
        std::map<std::pair<std::uint64_t, std::uint32_t>, ShaderFetch> cache;
    };
} // namespace qcodex::asset_readers::ff25::native
