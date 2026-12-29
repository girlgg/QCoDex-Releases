#include <qcodex/io/error.hpp>
#include <qcodex/localization/message.hpp>
#include "ff25.hpp"
#include "../native/containers.hpp"
#include "../native/model_record.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
namespace qcodex::asset_readers::ff25::formats {
    namespace {
        constexpr auto revision = "fastfile25-source-1";
        class FormatAdapter final : public source::IFormatAdapter {
            enum class Header {
                unrecognized,
                fastfile,
                patch,
                stream_package
            };

        public:
            FormatAdapter(std::shared_ptr<const ModelLayouts> layouts, SourceLayouts sources, bool container)
                : container(container), layouts(std::move(layouts)), sources(std::move(sources)) {}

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
                return this->container ? container_descriptor() : format_descriptor();
            }
            bool candidate(const std::filesystem::path &path) const override {
                return this->container
                    ? native::container_source(path)
                    : (io::filename_equals(path.extension(), L".ff") || io::filename_equals(path.extension(), L".fp"));
            }
            bool accepts(const std::filesystem::path &path,
                bool &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const override {
                io::ReadOnlyFile file;
                Header header;
                if (!read_header(path, file, header, operation_failure, stop)) {
                    return false;
                }
                operation_output = header != Header::unrecognized;
                return true;
            }
            bool validate_record(
                const source::SourceContext &value, diagnostics::Failure &operation_failure) const override {
                return validate_source_context(value, operation_failure);
            }
            bool discovery_inputs(const std::filesystem::path &path, std::filesystem::path &companion) const override {
                if (native::container_source(path)) {
                    companion.clear();
                    return true;
                }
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
                io::ReadOnlyFile file;
                Header header;
                if (!read_header(input, file, header, operation_failure, stop)) {
                    return false;
                }
                const bool patch = !this->container && io::filename_equals(input.extension(), L".fp");
                const bool empty_patch = patch && file.opened_observation().size == 0;
                if (header == Header::unrecognized && !empty_patch) {
                    operation_failure = diagnostics::Failure{"unsupported_source",
                        qcodex::localization::message("message.ff25.resource_header_differs_from_the_selected_reader")};
                    return false;
                }
                if (this->container) {
                    qcodex::asset_readers::ff25::native::ContainerDirectory directory_input_value;
                    if (!native::ContainerDirectory::open(input, directory_input_value, operation_failure, stop)) {
                        return false;
                    }
                    auto directory = std::move(directory_input_value);
                    if (!directory.file()->verify(operation_failure)) {
                        return false;
                    }
                }
                if (patch) {
                    input.replace_extension(L".ff");
                    bool baseline_candidate = true;
                    if (empty_patch) {
                        std::filesystem::file_status status;
                        if (!io::query_link_status(input, status, operation_failure)) {
                            return false;
                        }
                        baseline_candidate = std::filesystem::is_regular_file(status);
                    }
                    io::ReadOnlyFile baseline;
                    auto baseline_header = Header::unrecognized;
                    if (baseline_candidate && !read_header(input, baseline, baseline_header, operation_failure, stop)) {
                        return false;
                    }
                    if (empty_patch && !file.verify(operation_failure)) {
                        return false;
                    }
                    if (baseline_header == Header::unrecognized ||
                        (empty_patch && baseline_header != Header::fastfile)) {
                        operation_failure =
                            diagnostics::Failure{empty_patch ? source::unbound_empty_companion : "source_missing",
                                qcodex::localization::message("message.ff24.fp_requires_its_paired_ff_baseline")};
                        return false;
                    }
                }
                const auto assets = input.parent_path();
                auto dependencies = assets;
                source::SourceContext result{
                    descriptor().identity, descriptor().adapter_revision, input, dependencies, assets};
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
            /** @brief 识别本次只读文件的物理头；保留文件句柄供探测后续复核。 */
            bool read_header(const std::filesystem::path &path,
                io::ReadOnlyFile &file,
                Header &header,
                diagnostics::Failure &failure,
                std::stop_token stop) const {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                header = Header::unrecognized;
                if (!candidate(path)) {
                    return true;
                }
                if (!io::ReadOnlyFile::open(path, file, failure)) {
                    return false;
                }
                const auto count = (std::min)(file.opened_observation().size, std::uint64_t{80});
                std::vector<std::byte> raw;
                if (!file.read_bytes(0, static_cast<std::size_t>(count), raw, failure, stop)) {
                    return false;
                }
                const auto *b = reinterpret_cast<const unsigned char *>(raw.data());
                const auto word = [&](std::size_t at) {
                    return std::uint32_t(b[at]) | (std::uint32_t(b[at + 1]) << 8) | (std::uint32_t(b[at + 2]) << 16) |
                        (std::uint32_t(b[at + 3]) << 24);
                };
                if (this->container) {
                    if (count >= 24 && word(0) == 0x4950414b && b[6] == 23 && b[7] == 0 &&
                        word(16) == (io::filename_equals(path.extension(), L".xsub") ? 3u : 4u) && word(20) == 0) {
                        header = Header::stream_package;
                    }
                } else if (count >= 16 && std::equal(b, b + 8, "IWffa100") && word(8) == 25 && word(12) == 1) {
                    header = Header::fastfile;
                } else if (count >= 72 && std::equal(b, b + 8, "IWffd100") && word(8) == 18 && word(12) == 4 &&
                    std::equal(b + 56, b + 64, "IWffa100") && word(64) == 25 && word(68) == 1) {
                    header = Header::patch;
                }
                return file.verify(failure);
            }

            bool container = false;
            std::shared_ptr<const ModelLayouts> layouts;
            SourceLayouts sources;
        };
    } // namespace
    source::FormatDescriptor format_descriptor() {
        return {{"native", "fastfile", "25"},
            {"source.probe",
                "source.inspect",
                "catalog.occurrences",
                "asset.native-image",
                "asset.image-pixels",
                "export.image-png",
                "export.image-dds",
                "source.localize",
                "asset.localized-text",
                "asset.native-model",
                "asset.native-scene",
                "asset.material-fields",
                "asset.shader-identities"},
            revision,
            0,
            {{"native", "stream-package", "23"}}};
    }
    std::unique_ptr<source::IFormatAdapter> format_adapter(
        std::shared_ptr<const ModelLayouts> layouts, SourceLayouts sources) {
        return std::make_unique<FormatAdapter>(std::move(layouts), std::move(sources), false);
    }
    source::FormatDescriptor container_descriptor() {
        return {{"native", "stream-package", "23"},
            {"source.probe", "source.inspect", "catalog.objects", "source.objects-only"},
            "stream-package23-source-1",
            100,
            {}};
    }
    std::unique_ptr<source::IFormatAdapter> container_adapter(
        std::shared_ptr<const ModelLayouts> layouts, SourceLayouts sources) {
        return std::make_unique<FormatAdapter>(std::move(layouts), std::move(sources), true);
    }
    bool validate_source_context(const source::SourceContext &value, diagnostics::Failure &operation_failure) {
        const auto d = value.identity == container_descriptor().identity ? container_descriptor() : format_descriptor();
        if (value.identity != d.identity || value.adapter_revision != d.adapter_revision ||
            !value.input.is_absolute() || !value.asset_root.is_absolute() || !value.dependency_root.is_absolute()) {
            operation_failure = diagnostics::Failure{"invalid_source_context",
                qcodex::localization::message("message.ff24.resource_context_differs_from_its_format_adapter")};
            return false;
        }
        return true;
    }

} // namespace qcodex::asset_readers::ff25::formats
