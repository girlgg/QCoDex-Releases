#include <qcodex/localization/message.hpp>
#include "configuration.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/preview/window_previewer.hpp>
#include <algorithm>
#include <array>
#include <format>
#include <limits>
#include <qcodex/serialization/json.hpp>

namespace qcodex::preview::metadata {
    /// @brief 检查记录中的已呈现诊断；不对来源诊断消息重新求值。
    struct Diagnostic {
        std::string code, message;
    };
}
namespace qcodex::preview {
    namespace {
        struct WriteOptions : serialization::JsonWriteOptions {
            std::uint8_t indentation_width = 2;
            constexpr WriteOptions() {
                prettify = true;
            }
        };
        template<class T>
        bool encode_metadata(const T &value, TextPresentation &output, diagnostics::Failure &failure) {
            const auto error = glz::write<WriteOptions{}>(value, output.metadata_json);
            if (error) {
                failure = {"invalid_preview_data", glz::format_error(error, output.metadata_json)};
                return false;
            }
            if (const auto validation = glz::validate_json(output.metadata_json); validation) {
                failure = {"invalid_preview_data", glz::format_error(validation, output.metadata_json)};
                return false;
            }
            return true;
        }
        const auto descriptors = [] {
            std::array<PreviewerDescriptor, 5> result;
            constexpr std::array kinds = {"record", "text", "structured", "binary", "data"};
            const std::array names = {qcodex::localization::message("ui.PreviewPane.inspect_record"),
                qcodex::localization::message("message.window-previewer.text"),
                qcodex::localization::message("message.window-previewer.structured_json"),
                qcodex::localization::message("message.window-previewer.binary"),
                qcodex::localization::message("ui.DataPreview.title")};
            constexpr std::array views = {"hex", "text", "json", "hex", "data"};
            for (std::size_t i = 0; i < result.size(); ++i) {
                result[i] = {std::string("builtin.preview.") + kinds[i],
                    1,
                    names[i],
                    qcodex::localization::message(
                        "message.media-previewer.bounded_read_only_preview_game_providers_explicitly_register_input_capabilities"),
                    {std::string("qcodex.preview.input.") + kinds[i], 1},
                    {std::string("qcodex.preview.") + views[i], 1},
                    std::string("builtin.view.") + views[i]};
            }
            return result;
        }();
        std::string hex(std::span<const std::uint8_t> bytes, std::uint64_t offset) {
            std::string body;
            for (std::size_t line = 0; line < bytes.size(); line += 16) {
                body += std::format("{:016x}  ", offset + line);
                const auto end = (std::min)(line + 16, bytes.size());
                for (std::size_t i = 0; i < 16; ++i) {
                    body += line + i < end ? std::format("{:02x} ", bytes[line + i]) : "   ";
                }
                body += " | ";
                for (auto i = line; i < end; ++i) {
                    const auto c = bytes[i];
                    body += c >= 32 && c <= 126 ? static_cast<char>(c) : '.';
                }
                body += '\n';
            }
            return body;
        }
    } // namespace
    bool WindowPreviewer::read_source(const catalog::Service &catalog_service,
        const source::SourceContext &installation,
        const Request &request,
        Snapshot &snapshot,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const ReadProgressSink &) const {
        const bool data_view = descriptor().view_id == "builtin.view.data";
        if (!data_view && !require(0, operation_failure)) {
            return false;
        }
        const auto *origin = std::get_if<AssetOrigin>(&request.origin);
        if (!origin) {
            operation_failure = {"unsupported_origin", "Native preview factories require an asset origin"};
            return false;
        }
        const auto &ref = origin->asset;
        std::shared_ptr<const asset::SourceRecord> source;
        if (!catalog_service.record_shared(installation,
                ref,
                source,
                operation_failure,
                stop,
                request.original_asset ? asset::RecordProjection::original : asset::RecordProjection::data)) {
            return false;
        }
        if (data_view) {
            if (!source->data && (!request.original_asset || (!source->body && source->record.bytes.empty()))) {
                operation_failure = source->data_failure.value_or(diagnostics::Failure{"unsupported_layout",
                    request.original_asset
                        ? qcodex::localization::message("ui.DataPreview.no_readable_data")
                        : qcodex::localization::Text{"No structured fields were read for the selected asset"}});
                return false;
            }
            snapshot.source = std::move(source);
            return true;
        }
        if (source->record.bytes.size() > request.window_bytes) {
            auto copy = std::make_shared<asset::SourceRecord>(*source);
            copy->record.bytes.resize(request.window_bytes);
            copy->record.bytes.shrink_to_fit();
            copy->record.truncated = true;
            source = std::move(copy);
        }
        qcodex::preview::TextPresentation presentation;
        if (!prepare(*source, presentation, operation_failure)) {
            return false;
        }
        snapshot.record_hex = std::move(presentation.body);
        snapshot.record_metadata = std::move(presentation.metadata_json);
        snapshot.display_text = snapshot.record_hex + "\n" + snapshot.record_metadata;
        snapshot.source = std::move(source);

        return true;
    }
    std::span<const PreviewerDescriptor> window_previewers() {
        return descriptors;
    }
    bool WindowPreviewer::open(std::string_view id,
        WindowPreviewer &operation_output,
        diagnostics::Failure &operation_failure,
        Configuration configuration) {
        WindowPreviewer result;
        const auto found = std::find_if(descriptors.begin(), descriptors.end(), [&](const auto &d) {
            return d.id == id;
        });
        if (found == descriptors.end()) {
            operation_failure = diagnostics::Failure{"unknown_previewer",
                qcodex::localization::message("message.window-previewer.unknown_window_previewer")};
            return false;
        }
        result.kind = static_cast<std::size_t>(found - descriptors.begin());
        Configuration normalized;
        if (!result.validate_settings(configuration, normalized, operation_failure)) {
            return false;
        }
        result.configuration = std::move(normalized);
        operation_output = std::move(result);
        return true;
    }
    const PreviewerDescriptor &WindowPreviewer::descriptor() const {
        return descriptors[this->kind];
    }
    WindowSettingsSchema WindowPreviewer::settings_schema() const {
        WindowSettingsSchema result;
        if (this->kind != 0 && descriptor().view_id != "builtin.view.data") {
            result.fields.push_back({"offset",
                qcodex::localization::message("message.window-previewer.body_offset"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                (std::numeric_limits<std::int64_t>::max)(),
                0});
        }
        return result;
    }
    bool WindowPreviewer::validate_settings(
        const Configuration &supplied, Configuration &operation_output, diagnostics::Failure &operation_failure) const {
        return normalize_settings(settings_schema(), supplied, operation_output, operation_failure);
    }
    bool WindowPreviewer::require(std::size_t kind, diagnostics::Failure &operation_failure) const {
        if (this->kind != kind) {
            operation_failure = diagnostics::Failure{"invalid_preview_data",
                qcodex::localization::message(
                    "message.window-previewer.window_input_does_not_match_the_selected_previewer")};
            return false;
        }
        return true;
    }
    bool WindowPreviewer::prepare(
        const TextWindow &window, TextPresentation &operation_output, diagnostics::Failure &operation_failure) const {
        if (!require(1, operation_failure)) {
            return false;
        }

        if (window.encoding.empty() || (window.total_bytes && window.offset > *window.total_bytes)) {
            operation_failure = diagnostics::Failure{
                "invalid_preview_data", qcodex::localization::message("message.window-previewer.invalid_text_window")};
            return false;
        }
        TextPresentation result{qcodex::localization::message("message.window-previewer.text"), window.text};
        if (!encode_metadata(glz::obj{"offset",
                                 window.offset,
                                 "total_bytes",
                                 window.total_bytes,
                                 "encoding",
                                 window.encoding,
                                 "truncated",
                                 window.truncated},
                result,
                operation_failure)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    bool WindowPreviewer::prepare(const StructuredWindow &window,
        TextPresentation &operation_output,
        diagnostics::Failure &operation_failure) const {
        if (!require(2, operation_failure)) {
            return false;
        }

        TextPresentation result{qcodex::localization::message("message.window-previewer.structured_json")};
        if (const auto error = glz::write<WriteOptions{}>(window.value, result.body); error) {
            operation_failure = {"invalid_preview_data", glz::format_error(error, result.body)};
            return false;
        }
        if (!encode_metadata(glz::obj{"total_bytes", window.total_bytes, "truncated", window.truncated},
                result,
                operation_failure)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    bool WindowPreviewer::prepare(
        const BinaryWindow &window, TextPresentation &operation_output, diagnostics::Failure &operation_failure) const {
        if (!require(3, operation_failure)) {
            return false;
        }

        if (window.representation.empty() ||
            window.bytes.size() > (std::numeric_limits<std::uint64_t>::max)() - window.offset ||
            (window.total_bytes && window.offset + window.bytes.size() > *window.total_bytes)) {
            operation_failure = diagnostics::Failure{"invalid_preview_data",
                qcodex::localization::message("message.window-previewer.invalid_binary_window")};
            return false;
        }
        TextPresentation result{
            qcodex::localization::message("message.window-previewer.binary"), hex(window.bytes, window.offset)};
        if (!encode_metadata(glz::obj{"offset",
                                 window.offset,
                                 "total_bytes",
                                 window.total_bytes,
                                 "representation",
                                 window.representation},
                result,
                operation_failure)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    bool WindowPreviewer::prepare(const asset::SourceRecord &source,
        TextPresentation &operation_output,
        diagnostics::Failure &operation_failure) const {
        if (!require(0, operation_failure)) {
            return false;
        }

        const auto &record = source.record;
        std::vector<metadata::Diagnostic> diagnostics;
        for (const auto &issue : record.diagnostics) {
            diagnostics.push_back({issue.code, localization::render(issue.message, "en")});
        }
        TextPresentation result{record.logical_key, hex(record.bytes, 0)};
        if (!encode_metadata(glz::obj{"representation",
                                 record.record_size ? "record_body_window" : "record_metadata",
                                 "logical_key",
                                 record.logical_key,
                                 "type_name",
                                 record.type_name,
                                 "pool_enum",
                                 record.pool_enum,
                                 "domain",
                                 record.domain,
                                 "native_key",
                                 record.native_key,
                                 "record_size",
                                 record.record_size,
                                 "window_bytes",
                                 record.bytes.size(),
                                 "truncated",
                                 record.truncated,
                                 "native_rejected",
                                 record.native_rejected,
                                 "source_revision",
                                 source.asset.source_revision,
                                 "fields",
                                 record.fields,
                                 "dependencies",
                                 record.dependencies,
                                 "diagnostics",
                                 diagnostics},
                result,
                operation_failure)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::preview
