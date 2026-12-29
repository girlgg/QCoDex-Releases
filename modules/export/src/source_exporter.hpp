#pragma once
#include "export_inputs.hpp"
#include <qcodex/export/exporter.hpp>
#include <type_traits>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/catalog/service.hpp>
#include "options/common.hpp"
#include "transaction.hpp"
namespace qcodex::exporting::detail {
    namespace manifest_records {
        struct Contract {
            std::string id;
            std::uint32_t version = 1;
        };
        /// @brief 来源导出的清单头部；格式配置和输入由所属现有编码器生成，不在事务层解释。
        struct SourceHeader {
            unsigned schema_version = 1;
            std::optional<wire::Reference> asset;
            std::string name;
            Contract contract;
            glz::raw_json exporter, configuration, inputs;
            std::vector<std::string> warnings;
        };
    }
    /** @brief 连接所属格式的同步准备 / 编码和公共输出事务，不持有 Jobs 状态或当前文档。
     * @note 准备数据只属于独立 Prepared 实例；发布前复核来源、依赖与 lease，提交后不检查迟到取消。
     */
    template<class O, class P> class SourceExporter final : public Exporter {
    public:
        using Prepare =
            std::function<bool(const PrepareRequest &, const O &, P &, diagnostics::Failure &, std::stop_token)>;
        using Encode = std::function<bool(
            P &, const O &, Transaction &, diagnostics::Failure &, std::stop_token, const ProgressSink &)>;
        SourceExporter(ExporterInfo info, Prepare prepare, Encode encode)
            : info(std::move(info)), preparation(std::move(prepare)), encode(std::move(encode)) {}
        const ExporterInfo &descriptor() const override {
            return info;
        }
        bool parse(const SettingsValue &values,
            Options &operation_output,
            diagnostics::Failure &operation_failure,
            std::uint32_t version) const override {
            return OptionTraits<O>::parse(values, version, info.format, operation_output, operation_failure);
        }

        bool serialize(const Options &options,
            SettingsValue &operation_output,
            diagnostics::Failure &operation_failure) const override {
            const auto *value = options.find<O>();
            if (!value) {
                operation_failure = invalid("Options do not match export format: " + info.id);
                return false;
            }
            SettingsValue raw;
            if (!value->values(raw, operation_failure)) {
                return false;
            }
            SettingsValue values = SettingsValue::object_t{};
            for (const auto &field : info.settings.fields) {
                values[field.key] = raw[field.key];
            }
            operation_output = std::move(values);
            return true;
        }
        bool validate(const Options &options,
            const asset::AssetRef &sample,
            diagnostics::Failure &operation_failure) const override {
            const auto *value = options.find<O>();
            if (!value) {
                operation_failure = invalid("Options do not match export format: " + info.id);
                return false;
            }
            return OptionTraits<O>::validate(*value, sample, info.format, operation_failure);
        }
        bool prepare(const PrepareRequest &input,
            std::unique_ptr<PreparedExport> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) override {
            P prepared;
            if (!prepare_input(input, prepared, failure, stop)) {
                return false;
            }
            output = std::make_unique<Prepared>(std::make_shared<SourceExporter>(*this),
                input.source,
                input.target,
                std::move(prepared),
                input.inputs.group);
            return true;
        }

    private:
        /// @brief 格式实例、冻结请求及准备输入共同拥有到编码结束，调度只在执行适配层完成。
        class Prepared final : public PreparedExport {
        public:
            Prepared(std::shared_ptr<const SourceExporter> exporter,
                SourceData data,
                ExecuteRequest request,
                P input,
                std::shared_ptr<const catalog::Service::SourceRead> group)
                : exporter(std::move(exporter)), data(std::move(data)), request(std::move(request)),
                  input(std::move(input)), group(std::move(group)) {}
            bool encode(Exported &output, diagnostics::Failure &failure, std::stop_token stop) override {
                return exporter->encode_prepared(input, data, request, group, output, failure, stop);
            }

        private:
            std::shared_ptr<const SourceExporter> exporter;
            SourceData data;
            ExecuteRequest request;
            P input;
            std::shared_ptr<const catalog::Service::SourceRead> group;
        };

    private:
        bool current(const SourceData &data,
            std::shared_ptr<const catalog::Service::SourceRead> &group,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) const {
            if (data.verify) {
                if (!data.verify(operation_failure)) {
                    return false;
                }
            }
            if (data.body && data.ref.asset_id.empty()) {
                return true;
            }
            return data.catalog.check_frozen_source(data.installation, data.ref, group, operation_failure, stop);
        }
        static void progress(const SourceData &data, const ExecuteRequest &request, std::string stage) {
            if (request.progress) {
                request.progress({std::move(stage), data.name, request.index, request.total});
            }
        }
        bool prepare_input(const PrepareRequest &input,
            P &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) const {
            const auto &data = input.source;
            const auto &request = input.target;
            if (!validate(request.options, data.ref, operation_failure)) {
                return false;
            }

            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!data.body || !data.ref.asset_id.empty()) {
                if (!protect(data.installation, data.ref.source_path, request.output, operation_failure)) {
                    return false;
                }
            }
            auto &group = input.inputs.group;
            const auto previous = group;
            if (!current(data, group, operation_failure, stop)) {
                return false;
            }
            if (group) {
                if (previous == group) {
                    ++input.inputs.reused_groups;
                } else {
                    input.inputs.batch.prepared.reset();
                    ++input.inputs.opened_groups;
                }
            }
            progress(data, request, "read");
            return preparation(input, request.options.get<O>(), operation_output, operation_failure, stop);
        }
        bool encode_prepared(P &prepared,
            const SourceData &data,
            const ExecuteRequest &frozen_request,
            std::shared_ptr<const catalog::Service::SourceRead> &group,
            Exported &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) const {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            auto request = frozen_request;
            ExecuteRequest target_request = request;
            if (request.individual_directory) {
                target_request.output = request.output.parent_path();
            }
            io::FileLock output_lock;
            if (!lock_output(target_request.output, output_lock, operation_failure, stop)) {
                return false;
            }
            OutputTarget target;
            if (!select_target(target_request, info, target, operation_failure)) {
                return false;
            }
            if (target.skipped) {
                operation_output = Exported{target.primary,
                    {localization::message(
                        "message.service.existing_output_skipped_as_configured_its_configuration_is_not_asserted_to_match_this")},
                    {},
                    true};
                return true;
            }
            request.output = target.destination;
            request.stem = target.stem;
            const auto &options = request.options.get<O>();
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto verify = [&](diagnostics::Failure &operation_failure) -> bool {
                if constexpr (requires { prepared.verify(data.catalog, data.installation, operation_failure, stop); }) {
                    return prepared.verify(data.catalog, data.installation, operation_failure, stop);
                } else {
                    return prepared.verify(operation_failure);
                }
            };
            if (!verify(operation_failure)) {
                return false;
            }

            std::unique_ptr<qcodex::exporting::detail::Transaction> transaction;
            if (!Transaction::create(request.settings.live ? request.output : request.staging,
                    request.output,
                    request.stem,
                    transaction,
                    operation_failure,
                    stop,
                    request.settings.live)) {
                return false;
            }
            progress(data, request, "encode");
            if (!encode(prepared, options, *transaction, operation_failure, stop, request.progress)) {
                return false;
            }

            if (!current(data, group, operation_failure, stop)) {
                return false;
            }

            if (!verify(operation_failure)) {
                return false;
            }

            std::vector<localization::Text> warnings;
            if constexpr (requires { prepared.warnings; }) {
                warnings = prepared.warnings;
            }
            if (transaction->live()) {
                progress(data, request, "publish");
                if (!transaction->validate_blocks(operation_failure)) {
                    return false;
                }
                ProjectReceipt receipt;
                if (!transaction->deliver_live(info.format, receipt, operation_failure, [&]() {
                    return verify(operation_failure) && current(data, group, operation_failure, stop);
                })) {
                    return false;
                }
                operation_output = Exported{{}, std::move(warnings), {}, false, std::move(receipt)};
                return true;
            }
            std::string inputs;
            if (!prepared.inputs(inputs, operation_failure)) {
                return false;
            }
            std::optional<wire::Reference> ref;
            if (!data.ref.asset_id.empty()) {
                wire::Reference value;
                if (!reference_record(data.ref, value, operation_failure)) {
                    return false;
                }
                ref = std::move(value);
            }
            SettingsValue raw;
            if (!options.values(raw, operation_failure)) {
                return false;
            }
            SettingsValue values = SettingsValue::object_t{};
            for (const auto &field : info.settings.fields) {
                values[field.key] = raw[field.key];
            }
            wire::Exporter descriptor;
            if (!exporter_record(info, descriptor, operation_failure)) {
                return false;
            }
            std::string exporter_text, configuration_text;
            if (!encode_json_record(descriptor, exporter_text, operation_failure) ||
                !json_text(values, configuration_text, operation_failure)) {
                return false;
            }
            const manifest_records::SourceHeader header{1,
                std::move(ref),
                data.name,
                {info.contract, info.contract_version},
                glz::raw_json{std::move(exporter_text)},
                glz::raw_json{std::move(configuration_text)},
                glz::raw_json{std::move(inputs)},
                localization::render_all(warnings, "en")};
            if (!transaction->manifest(header, operation_failure)) {
                return false;
            }

            progress(data, request, "publish");
            if (!verify(operation_failure)) {
                return false;
            }

            if (!current(data, group, operation_failure, stop)) {
                return false;
            }

            std::filesystem::path validation;
            if (!transaction->publish(
                    request.settings.existing == ExistingFiles::overwrite, validation, operation_failure)) {
                return false;
            }
            auto output = request.output;
            if (!request.individual_directory) {
                std::filesystem::path primary;
                if (!transaction->primary_output(primary, operation_failure)) {
                    return false;
                }
                output /= primary;
            }
            std::any details;
            if constexpr (requires { prepared.details(info.format); }) {
                details = prepared.details(info.format);
            }
            operation_output = Exported{std::move(output), std::move(warnings), std::move(details)};
            return true;
        }

    private:
        ExporterInfo info;
        Prepare preparation;
        Encode encode;
    };
    template<class O, class P, class Encoder>
    ExportFactory source_factory(ExporterInfo info, typename SourceExporter<O, P>::Prepare prepare, Encoder encoder) {
        typename SourceExporter<O, P>::Encode encode = [encoder = std::move(encoder)](P &prepared,
                                                           const O &options,
                                                           Transaction &transaction,
                                                           diagnostics::Failure &failure,
                                                           std::stop_token stop,
                                                           const ProgressSink &progress) {
            if constexpr (std::is_invocable_r_v<bool,
                              Encoder,
                              P &,
                              const O &,
                              Transaction &,
                              diagnostics::Failure &,
                              std::stop_token,
                              const ProgressSink &>) {
                return encoder(prepared, options, transaction, failure, stop, progress);
            } else {
                return encoder(prepared, options, transaction, failure, stop);
            }
        };
        if constexpr (requires { P::contract; }) {
            if (info.contract != P::contract || info.contract_version != 1) {
                diagnostics::fatal("Export input type does not match its declared program-data binding");
            }
        }
        info.settings = OptionTraits<O>::schema(info.format);
        return {info, [info, prepare = std::move(prepare), encode = std::move(encode)] {
            return std::make_unique<SourceExporter<O, P>>(info, prepare, encode);
        }};
    }
} // namespace qcodex::exporting::detail
