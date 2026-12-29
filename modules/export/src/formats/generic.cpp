#include "../source_exporter.hpp"
#include "../generic.hpp"
namespace qcodex::exporting::detail {
    /// @brief 已声明完整正文与其来源核验回调；正文类型在所属格式的准备入口核对。
    struct GenericSource {
        std::shared_ptr<const GenericInput> body;
        std::function<bool(diagnostics::Failure &)> provenance;
        bool verify(diagnostics::Failure &operation_failure) const {
            if (!body || !body->complete) {
                operation_failure = invalid("Export requires complete program data");
                return false;
            }
            if (provenance) {
                return provenance(operation_failure);
            }
            return true;
        }
        bool inputs(std::string &output, diagnostics::Failure &failure) const {
            return encode_json_record(
                glz::arr{
                    glz::obj{"program_data", body->contract, "version", body->version, "complete", body->complete}},
                output,
                failure);
        }
    };
    template<class O> void add_generic(std::vector<ExportFactory> &factories, const ExporterInfo &info) {
        factories.push_back(source_factory<O, GenericSource>(info,
            [info](const PrepareRequest &input,
                const O &,
                GenericSource &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token) {
            const auto &data = input.source;
            if (!data.body) {
                operation_failure = diagnostics::Failure{"unsupported_export_source",
                    localization::message(
                        "message.service.the_current_game_provider_does_not_declare_a_generic_complete_body_source")};
                return false;
            }
            if (data.body->contract != info.contract || data.body->version != info.contract_version) {
                operation_failure = invalid("Program data does not match the exporter input binding");
                return false;
            }
            using Payload = std::conditional_t<std::is_same_v<O, TextConfiguration>,
                TextPayload,
                std::conditional_t<std::is_same_v<O, StructuredConfiguration>, StructuredPayload, BinaryPayload>>;
            if (!std::holds_alternative<Payload>(data.body->payload)) {
                operation_failure = invalid("Complete body payload does not match its declared contract");
                return false;
            }
            GenericSource source{data.body, data.verify};
            if (!source.verify(operation_failure)) {
                return false;
            }

            operation_output = std::move(source);
            return true;
        },
            [info](GenericSource &source,
                const O &options,
                Transaction &transaction,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
            std::filesystem::path path;
            if (!transaction.primary(info.format, path, operation_failure)) {
                return false;
            }
            if constexpr (std::is_same_v<O, TextConfiguration>) {
                return encode_text(transaction,
                    path,
                    "primary",
                    std::get<TextPayload>(source.body->payload).text,
                    operation_failure,
                    stop);
            } else if constexpr (std::is_same_v<O, StructuredConfiguration>) {
                const auto &payload = std::get<StructuredPayload>(source.body->payload);
                if (!payload.json_text) {
                    operation_failure = invalid("Complete structured body is unavailable");
                    return false;
                }
                return encode_json(
                    transaction, path, "primary", *payload.json_text, options.pretty, operation_failure, stop);
            } else {
                return encode_binary_payload(std::get<BinaryPayload>(source.body->payload),
                    transaction,
                    path,
                    "primary",
                    "null",
                    operation_failure,
                    stop);
            }
        }));
    }
    void register_generic(std::vector<ExportFactory> &factories) {
        add_generic<TextConfiguration>(
            factories, {"builtin.text.txt", localization::message("message.generic.utf_8_text"), "qcodex.text", "txt"});
        add_generic<StructuredConfiguration>(factories,
            {"builtin.structured.json",
                localization::message("message.window-previewer.structured_json"),
                "qcodex.structured",
                "json"});
        add_generic<BinaryConfiguration>(factories,
            {"builtin.binary.bin", localization::message("message.generic.raw_binary"), "qcodex.binary", "bin"});
    }
} // namespace qcodex::exporting::detail
