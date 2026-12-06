#include "../source_exporter.hpp"
#include "../native.hpp"
#include "../generic.hpp"
#include <format>
#include <algorithm>
#include <set>
namespace qcodex::exporting::detail {
    namespace soundbank_output {
        struct SoundBankRow {
            std::string snd, alias;
            std::optional<std::string> alias2, speaker, content;
        };
    }
    namespace {
        struct SoundBankExport : NativeExport {
            std::string json;
            std::vector<localization::Text> warnings;
        };
        bool prepare_soundbank(const SourceData &data, const ExecuteRequest &request,
            SoundBankExport &output, diagnostics::Failure &failure, std::stop_token stop) {
            if (!prepare_native(data, request, output, failure, stop)) return false;
            asset::SourceRecord record;
            if (!data.catalog.record(data.installation, data.ref, record, failure, stop)) return false;
            if (!record.sound_bank) {
                failure = record.data_failure.value_or(diagnostics::Failure{
                    "unsupported_soundbank", "The source has no decoded sound-bank alias table"});
                return false;
            }
            const auto &bank = *record.sound_bank;
            // Names can be present in hash_pkg even when the referenced audio asset is not indexed locally.
            std::map<std::string, std::string> samples = bank.sample_names;
            std::vector<soundbank_output::SoundBankRow> rows;
            std::size_t missing_aliases = 0, missing_samples = 0;
            for (const auto &[key, variants] : bank.aliases) {
                auto alias = std::format("0x{:016x}", key);
                if (const auto found = bank.alias_names.find(key); found != bank.alias_names.end())
                    alias = found->second;
                else ++missing_aliases;
                for (auto &byte : alias) if (byte >= 'A' && byte <= 'Z') byte += 'a' - 'A';
                for (const auto &sample : variants) {
                    std::string name = "sound_null";
                    if (sample) {
                        const auto cached = samples.find(*sample);
                        if (cached != samples.end()) name = cached->second;
                        else {
                            catalog::CatalogQuery query;
                            query.name_key = catalog::NameKeyFilter{"asset", *sample, 63};
                            query.type_ids = {bank.sample_type};
                            catalog::CatalogPage page;
                            if (!data.catalog.query(data.installation, page, failure, query, stop)) return false;
                            std::set<std::string> names;
                            for (const auto &entry : page.entries)
                                if (!entry.name_ambiguous && !entry.name.starts_with("0x")) names.insert(entry.name);
                            // Match the ordinary audio export's native-key filename when no name is mapped.
                            name = names.size() == 1 ? *names.begin() : "0x" + *sample;
                            std::ranges::replace(name, '\\', '/');
                            samples.emplace(*sample, name);
                        }
                    }
                    if (name.starts_with("sound_") || name.starts_with("0x")) ++missing_samples;
                    rows.push_back({std::move(name), alias, {}, {}, {}});
                }
            }
            if (missing_aliases || missing_samples)
                output.warnings.push_back(std::format(
                    "Sound-bank names unresolved: {} aliases, {} sample slots. Raw keys are retained; import the matching name library.",
                    missing_aliases, missing_samples));
            return encode_json_record(rows, output.json, failure);
        }
    }
    /** @brief 原生动画资产的原始序列化导出，复用 NativeExport，不将其声明为已解码片段。 */
    struct OriginalAnimationExport : NativeExport {
        static constexpr std::string_view contract = "qcodex.animation";
    };
    /** @brief 模型原始序列化导出；不以几何或蒙皮能够解码作为读取原始来源的前提。 */
    struct OriginalModelExport : NativeExport {
        static constexpr std::string_view contract = "qcodex.model";
    };
    void register_original(std::vector<ExportFactory> &factories) {
        factories.push_back(source_factory<NativeConfiguration, SoundBankExport>(
            {"builtin.soundbank.json", "Saluki sound-bank JSON", "qcodex.native", "json"},
            [](const SourceData &data, const ExecuteRequest &request, const NativeConfiguration &,
                SoundBankExport &output, diagnostics::Failure &failure, std::stop_token stop) {
                return prepare_soundbank(data, request, output, failure, stop);
            },
            [](SoundBankExport &prepared, const NativeConfiguration &, Transaction &transaction,
                diagnostics::Failure &failure, std::stop_token stop) {
                std::filesystem::path file;
                return transaction.primary("json", file, failure) &&
                    encode_json(transaction, file, "primary", prepared.json, true, failure, stop);
            }));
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
