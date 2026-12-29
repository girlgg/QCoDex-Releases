#include "export_inputs.hpp"
#include <qcodex/localization/message.hpp>
// Frozen native factory: copy provider-declared immutable byte ranges in one
// existing item transaction. The writer never interprets native layouts.
#include "native.hpp"
#include "generic.hpp"
#include "codec.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
namespace qcodex::exporting::detail::native_input {
    /// @brief 提供方声明的原生字节范围导出所消费的来源收据。
    struct Record {
        wire::Reference asset;
        std::string input_sha256, adapter_revision, reader_revision;
        std::vector<wire::Component> components;
    };
}
namespace qcodex::exporting::detail {
    bool prepare_native(const PrepareRequest &input,
        NativeExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto &source_data = input.source;
        const auto &catalog = source_data.catalog;
        const auto &ref = source_data.ref;
        input.inputs.record(bool(input.inputs.native));
        if (!input.inputs.native) {
            auto source = std::make_shared<asset::SourceNative>();
            if (!catalog.native_asset(source_data.installation, ref, *source, operation_failure, stop)) {
                return false;
            }
            input.inputs.native = std::move(source);
        }
        NativeExport out{input.inputs.native};
        if (!out.verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(out);
        return true;
    }
    bool NativeExport::inputs(std::string &output, diagnostics::Failure &failure) const {
        native_input::Record record;
        if (!reference_record(source->asset, record.asset, failure) ||
            !component_records(source->components, record.components, failure)) {
            return false;
        }
        record.input_sha256 = source->input_sha256;
        record.adapter_revision = source->adapter_revision;
        record.reader_revision = source->reader_revision;
        return encode_json_record(std::array{std::move(record)}, output, failure);
    }
    bool encode_native(const NativeExport &prepared,
        Transaction &transaction,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (!prepared.verify(operation_failure)) {
            return false;
        }

        for (const auto &file : prepared.source->files) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (const auto error = glz::validate_json(file.metadata_json); error) {
                operation_failure = {"invalid_export", glz::format_error(error, file.metadata_json)};
                return false;
            }
            const auto first = file.metadata_json.find_first_not_of(" \t\r\n");
            if (first == std::string::npos || file.metadata_json[first] != '{') {
                operation_failure =
                    invalid(localization::message("message.native.native_extraction_file_metadata_is_not_an_object"));
                return false;
            }
            if (!encode_binary(
                    transaction, file.path, file.role, file.data, file.metadata_json, operation_failure, stop)) {
                return false;
            }
        }
        return prepared.verify(operation_failure);
    }
} // namespace qcodex::exporting::detail
