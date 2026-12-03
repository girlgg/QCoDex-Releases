#include "../source_exporter.hpp"
#include "../native.hpp"
namespace qcodex::exporting::detail {
    /** @brief 原生动画资产的原始序列化导出，复用 NativeExport，不将其声明为已解码片段。 */
    struct OriginalAnimationExport : NativeExport {
        static constexpr std::string_view contract = "qcodex.animation";
    };
    /** @brief 模型原始序列化导出；不以几何或蒙皮能够解码作为读取原始来源的前提。 */
    struct OriginalModelExport : NativeExport {
        static constexpr std::string_view contract = "qcodex.model";
    };
    void register_original(std::vector<ExportFactory> &factories) {
        factories.push_back(source_factory<NativeConfiguration, NativeExport>(
            {"builtin.native.original",
                localization::message("message.service.native_extraction"),
                "qcodex.native",
                "original"},
            [](const SourceData &data,
                const ExecuteRequest &request,
                const NativeConfiguration &options,
                NativeExport &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
            return prepare_native(data, request, operation_output, operation_failure, stop);
        },
            [](NativeExport &prepared,
                const NativeConfiguration &options,
                Transaction &transaction,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
            return encode_native(prepared, transaction, operation_failure, stop);
        }));
        factories.push_back(source_factory<NativeConfiguration, OriginalAnimationExport>(
            {"builtin.animation.original",
                localization::message("message.service.native_extraction"),
                "qcodex.animation",
                "original"},
            [](const SourceData &data,
                const ExecuteRequest &request,
                const NativeConfiguration &,
                OriginalAnimationExport &output,
                diagnostics::Failure &failure,
                std::stop_token stop) {
            // 根类型由冻结的导出绑定声明；原始来源提取不以XAnim可采样为前提。
            return prepare_native(data, request, output, failure, stop);
        },
            [](OriginalAnimationExport &prepared,
                const NativeConfiguration &,
                Transaction &transaction,
                diagnostics::Failure &failure,
                std::stop_token stop) {
            return encode_native(prepared, transaction, failure, stop);
        }));
        factories.push_back(source_factory<NativeConfiguration, OriginalModelExport>(
            {"builtin.model.original",
                localization::message("message.service.native_extraction"),
                "qcodex.model",
                "original"},
            [](const SourceData &data,
                const ExecuteRequest &request,
                const NativeConfiguration &,
                OriginalModelExport &output,
                diagnostics::Failure &failure,
                std::stop_token stop) {
            return prepare_native(data, request, output, failure, stop);
        },
            [](OriginalModelExport &prepared,
                const NativeConfiguration &,
                Transaction &transaction,
                diagnostics::Failure &failure,
                std::stop_token stop) {
            return encode_native(prepared, transaction, failure, stop);
        }));
    }
} // namespace qcodex::exporting::detail
