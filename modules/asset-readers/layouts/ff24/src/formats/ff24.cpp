#include <qcodex/io/error.hpp>
#include <qcodex/localization/message.hpp>
#include "ff24.hpp"
#include "../native/root_layouts.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
namespace qcodex::asset_readers::ff24::formats {
    namespace {
        constexpr auto revision = "fastfile24-source-1";
        class FormatAdapter final : public source::IFormatAdapter {
        public:
            FormatAdapter(std::shared_ptr<const RootLayouts> layouts, SourceLayouts sources)
                : layouts(std::move(layouts)), sources(std::move(sources)) {}

            std::shared_ptr<const source::FormatLayout> layout_for(
                const source::SourceContext &context) const override {
                if (!sources.empty()) {
                    if (const auto it = sources.find(io::path_scope(context.asset_root)); it != sources.end()) {
                        return it->second;
                    }
                }
                return layouts;
            }

            source::FormatDescriptor descriptor() const override {
                return format_descriptor();
            }
            bool candidate(const std::filesystem::path &path) const override {
                return io::filename_equals(path.extension(), L".ff") || io::filename_equals(path.extension(), L".fp");
            }
            bool accepts(const std::filesystem::path &path,
                bool &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const override {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!io::filename_equals(path.extension(), L".ff") && !io::filename_equals(path.extension(), L".fp")) {
                    operation_output = false;
                    return true;
                }
                io::ReadOnlyFile file;
                if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
                    return false;
                }
                const auto count = (std::min)(file.opened_observation().size, std::uint64_t{80});
                std::vector<std::byte> raw;
                if (!file.read_bytes(0, static_cast<std::size_t>(count), raw, operation_failure, stop)) {
                    return false;
                }
                const auto *b = reinterpret_cast<const unsigned char *>(raw.data());
                const auto word = [&](std::size_t at) {
                    return std::uint32_t(b[at]) | (std::uint32_t(b[at + 1]) << 8) | (std::uint32_t(b[at + 2]) << 16) |
                        (std::uint32_t(b[at + 3]) << 24);
                };
                bool match = false;
                if (count >= 16 && std::equal(b, b + 8, "IWffa100")) {
                    match = word(8) == 24 && word(12) == 1;
                } else if (count >= 72 && std::equal(b, b + 8, "IWffd100")) {
                    match = word(8) == 18 && word(12) == 4 && std::equal(b + 56, b + 64, "IWffa100") &&
                        word(64) == 24 && word(68) == 1;
                }
                if (!file.verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(match);
                return true;
            }
            bool validate_record(
                const source::SourceContext &value, diagnostics::Failure &operation_failure) const override {
                return validate_source_context(value, operation_failure);
            }
            bool discovery_inputs(const std::filesystem::path &path, std::filesystem::path &companion) const override {
                if (!io::filename_equals(path.extension(), L".ff")) {
                    return false;
                }
                companion = path;
                companion.replace_extension(L".fp");
                return true;
            }
            std::filesystem::path indexed_asset_root(
                const std::filesystem::path &path, const std::filesystem::path &) const override {
                // 与安装扫描的非递归 FF 和流包来源范围一致；独立及内嵌索引共用物理文件父目录。
                return path.parent_path();
            }
            bool probe(const std::filesystem::path &path,
                source::SourceContext &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const source::ProbeProgressSink &progress) const override {
                if (progress) {
                    progress({source::ProbePhase::inspecting, 0, 1});
                }
                std::error_code error;
                auto input = std::filesystem::canonical(path, error);
                if (error) {
                    operation_failure = diagnostics::Failure{
                        "io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                    return false;
                }
                bool accepted;
                if (!accepts(input, accepted, operation_failure, stop)) {
                    return false;
                }
                if (!accepted) {
                    operation_failure = diagnostics::Failure{"unsupported_source",
                        qcodex::localization::message("message.ff24.resource_is_not_iw_fastfile_v24_1")};
                    return false;
                }
                if (io::filename_equals(input.extension(), L".fp")) {
                    input.replace_extension(L".ff");
                    bool accepted;
                    if (!accepts(input, accepted, operation_failure, stop)) {
                        return false;
                    }
                    if (!accepted) {
                        operation_failure = diagnostics::Failure{"source_missing",
                            qcodex::localization::message("message.ff24.fp_requires_its_paired_ff_baseline")};
                        return false;
                    }
                }
                const auto assets = input.parent_path();
                auto dependencies = assets;
                for (const auto name : {L"cod23", L"zone", L"xpak_cache"}) {
                    if (io::filename_equals(assets.filename(), name)) {
                        dependencies = assets.parent_path();
                    }
                }
                source::SourceContext result{descriptor().identity, revision, input, dependencies, assets};
                if (!validate_source_context(result, operation_failure)) {
                    return false;
                }

                if (progress) {
                    progress({source::ProbePhase::inspecting, 1, 1});
                }
                operation_output = std::move(result);
                return true;
            }

        private:
            std::shared_ptr<const RootLayouts> layouts;
            SourceLayouts sources;
        };
    } // namespace
    source::FormatDescriptor format_descriptor() {
        return {{"native", "fastfile", "24"},
            {"source.probe",
                "source.inspect",
                "catalog.occurrences",
                "asset.native-scene",
                "asset.native-image",
                "asset.image-pixels",
                "export.image-png",
                "export.image-dds"},
            revision,
            0,
            {{"native", "stream-package", "23"}}};
    }
    std::unique_ptr<source::IFormatAdapter> format_adapter(
        std::shared_ptr<const RootLayouts> layouts, SourceLayouts sources) {
        return std::make_unique<FormatAdapter>(std::move(layouts), std::move(sources));
    }
    bool validate_source_context(const source::SourceContext &value, diagnostics::Failure &operation_failure) {
        if (value.identity != format_descriptor().identity || value.adapter_revision != revision ||
            !value.input.is_absolute() || !value.asset_root.is_absolute() || !value.dependency_root.is_absolute()) {
            operation_failure = diagnostics::Failure{"invalid_source_context",
                qcodex::localization::message("message.ff24.resource_context_differs_from_its_format_adapter")};
            return false;
        }
        return true;
    }

} // namespace qcodex::asset_readers::ff24::formats
