#include <qcodex/measurement/scope.hpp>
#include "catalog_state.hpp"
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/fields.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
namespace qcodex::catalog {
    namespace {
        class SourceReferences final : public catalog::IReferences {
        public:
            SourceReferences(const Service &service,
                const source::SourceContext &installation,
                std::filesystem::path directory,
                std::stop_token cancel)
                : service(service), installation(installation), directory(std::move(directory)), cancel(cancel) {}
            /// @brief 仅在精确查询落空并索取目录覆盖时尝试验证一次。原查询始终使用冻结视图。
            mutable std::function<bool(diagnostics::Failure &)> check_directory;

            bool reference_revision(std::string &output, diagnostics::Failure &failure) const override {
                const auto *view = session(failure);
                if (!view || !view->reference_revision(output, failure)) {
                    return false;
                }
                io::FieldWriter fields;
                fields.text(output);
                fields.text(io::path_scope(directory));
                output.assign(fields.bytes.begin(), fields.bytes.end());
                return true;
            }
            bool query(catalog::CatalogPage &output,
                diagnostics::Failure &failure,
                const catalog::CatalogQuery &request) const override {
                auto scoped = request;
                scoped.source_directory = this->directory;
                const auto *view = session(failure);
                if (!view || !view->query(output, failure, scoped)) {
                    return false;
                }
                const auto &status = output.status;
                if (!check_directory || !scoped.references_only || !scoped.count_only || !scoped.include_summary ||
                    status.complete || !status.generation || status.freshness == "changed" || status.source_errors ||
                    status.identity_pending_sources) {
                    return true;
                }
                QCODEX_MEASURE_SCOPE(Catalog::MapDirectoryPreparation);
                const auto check = std::move(check_directory);
                if (!check(failure)) {
                    return false;
                }
                // 只接收相同目录、来源修订和名称视图的完整性证明。发生变化时交给外层整图重读。
                ReadSession current;
                std::string before, after;
                CatalogPage verified;
                if (!service.read_session(installation, current, failure, cancel) ||
                    !view->reference_revision(before, failure) || !current.reference_revision(after, failure) ||
                    !current.query(verified, failure, scoped)) {
                    return false;
                }
                if (before == after && verified.status.catalog_id == status.catalog_id &&
                    verified.status.generation == status.generation && verified.status.complete) {
                    output.status = std::move(verified.status);
                    QCODEX_MEASURE_COUNT(Catalog::MapDirectoryVerified, 1);
                }
                return true;
            }
            bool reference_window(const std::filesystem::path &,
                std::string_view type,
                std::string_view domain,
                std::span<const ReferenceKey> keys,
                std::uint32_t limit,
                std::vector<std::vector<asset::AssetRef>> &rows,
                diagnostics::Failure &failure) const override {
                const auto *view = session(failure);
                return view && view->reference_window(this->directory, type, domain, keys, limit, rows, failure);
            }
            bool match_direct_names(const std::filesystem::path &,
                std::string_view type,
                std::uint64_t (*hash_name)(std::string_view),
                std::uint64_t key,
                std::vector<std::string> &ids,
                diagnostics::Failure &failure) const override {
                const auto *view = session(failure);
                return view && view->match_direct_names(this->directory, type, hash_name, key, ids, failure);
            }
            bool reference(std::string_view id, asset::AssetRef &output, diagnostics::Failure &failure) const override {
                const auto *view = session(failure);
                asset::AssetRef ref;
                if (!view || !view->reference(id, ref, failure) || !in_directory(ref, failure)) {
                    return false;
                }
                output = std::move(ref);
                return true;
            }
            bool verify_references(
                std::span<const asset::AssetRef> batch, diagnostics::Failure &failure) const override {
                const auto *view = session(failure);
                if (!view) {
                    return false;
                }
                for (const auto &ref : batch) {
                    if (!in_directory(ref, failure)) {
                        return false;
                    }
                }
                return view->verify_references(batch, failure);
            }
            bool asset(
                std::string_view id, catalog::CatalogEntry &output, diagnostics::Failure &failure) const override {
                const auto *view = session(failure);
                if (!view) {
                    return false;
                }
                catalog::CatalogEntry result;
                if (!view->asset(id, result, failure) || !in_directory(result.ref, failure)) {
                    return false;
                }
                output = std::move(result);
                return true;
            }

        private:
            bool in_directory(const asset::AssetRef &ref, diagnostics::Failure &failure) const {
                if (io::path_key(ref.source_path.parent_path()) != io::path_key(directory)) {
                    failure = {"source_changed",
                        localization::message(
                            "message.service.referenced_asset_belongs_to_a_different_resource_directory")};
                    return false;
                }
                return true;
            }

            const ReadSession *session(diagnostics::Failure &failure) const {
                if (!this->read_session) {
                    ReadSession view;
                    if (!this->service.read_session(this->installation, view, failure, this->cancel)) {
                        return nullptr;
                    }
                    this->read_session.emplace(std::move(view));
                }
                return &*this->read_session;
            }
            const Service &service;
            const source::SourceContext &installation;
            std::filesystem::path directory;
            std::stop_token cancel;
            mutable std::optional<ReadSession> read_session;
        };
    } // namespace
    bool Service::record(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceRecord &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, ref, current, prepared, operation_failure, stop)) {
            return false;
        }
        if (current.ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.record_occurrence_changed_or_has_no_preview_binding")};
            return false;
        }

        asset::SourceRecord out_input_value;
        const source::SourceContext *context;
        if (!source_service.context(installation, ref, context, operation_failure, stop)) {
            return false;
        }
        SourceReferences references(*this, installation, context->asset_root, stop);
        if (!source_service.record(installation, ref, out_input_value, operation_failure, stop, &references)) {
            return false;
        }
        auto out = std::move(out_input_value);
        catalog::CatalogEntry after;
        if (!verify_read(installation, ref, after, prepared, operation_failure, stop)) {
            return false;
        }
        if (after.ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_record")};
            return false;
        }
        if (!verify_receipt(installation, out, prepared, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(out);
        return true;
    }
    bool Service::record_shared(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::shared_ptr<const asset::SourceRecord> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::RecordProjection projection,
        asset::RecordBatch *batch) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, ref, current, prepared, operation_failure, stop)) {
            return false;
        }
        if (current.ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.record_occurrence_changed_or_has_no_preview_binding")};
            return false;
        }

        std::shared_ptr<const asset::SourceRecord> out_input_value;
        const source::SourceContext *context;
        if (!source_service.context(installation, ref, context, operation_failure, stop)) {
            return false;
        }
        SourceReferences references(*this, installation, context->asset_root, stop);
        if (!source_service.record_shared(
                installation, ref, out_input_value, operation_failure, stop, &references, projection, batch)) {
            return false;
        }
        auto out = std::move(out_input_value);
        catalog::CatalogEntry after;
        if (!verify_read(installation, ref, after, prepared, operation_failure, stop)) {
            return false;
        }
        if (after.ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_record")};
            return false;
        }
        if (!verify_receipt(installation, *out, prepared, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(out);
        return true;
    }
    bool Service::text(const source::SourceContext &installation,
        const asset::AssetRef &reference,
        asset::SourceText &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, reference, current, prepared, operation_failure, cancel)) {
            return false;
        }
        if (current.ref != reference) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.asset_occurrence_changed_refresh_the_catalog")};
            return false;
        }

        asset::SourceText result_input_value;
        if (!source_service.text(installation, reference, result_input_value, operation_failure, cancel)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry after;
        if (!verify_read(installation, reference, after, prepared, operation_failure, cancel)) {
            return false;
        }
        if (after.ref != reference) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_content")};
            return false;
        }
        if (!result.lease->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Service::discover_references(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::optional<asset::DataDiagnostic> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        SourceRead prepared;
        CatalogEntry current;
        if (!prepare_read(installation, ref, current, prepared, failure, stop)) {
            return false;
        }
        if (current.ref != ref) {
            failure = {"source_changed", "Reference root differs from its frozen catalog occurrence"};
            return false;
        }
        const source::SourceContext *context;
        if (!source_service.context(installation, ref, context, failure, stop)) {
            return false;
        }
        asset::SourceReceipt result;
        {
            // 引用解析持有的短读取视图须先销毁，再进入图发布写事务。
            SourceReferences references(*this, installation, context->asset_root, stop);
            if (!source_service.references(installation, ref, result, failure, stop, &references)) {
                return false;
            }
        }
        if (!verify_indexed_source(installation, ref, failure, stop)) {
            return false;
        }
        return publish_references(installation, ref, result, output, failure, stop);
    }
    bool Service::image(const source::SourceContext &installation,
        const asset::AssetRef &reference,
        asset::SourceImage &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::ImageReadOptions &options,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, reference, current, prepared, operation_failure, cancel)) {
            return false;
        }
        if (current.ref != reference) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.asset_occurrence_changed_refresh_the_catalog")};
            return false;
        }

        const source::SourceContext *read_1;
        if (!source_service.context(installation, reference, read_1, operation_failure, cancel)) {
            return false;
        }

        SourceReferences references(*this, installation, (*std::move(read_1)).asset_root, cancel);
        asset::SourceImage result_input_value;
        if (!source_service.image(
                installation, reference, result_input_value, operation_failure, options, cancel, &references)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry after;
        if (!verify_read(installation, reference, after, prepared, operation_failure, cancel)) {
            return false;
        }
        if (after.ref != reference) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_image_content")};
            return false;
        }
        if (!verify_receipt(installation, result, prepared, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Service::image_shared(const source::SourceContext &installation,
        const asset::AssetRef &reference,
        std::shared_ptr<const asset::SourceImage> &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::ImageReadOptions &options,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, reference, current, prepared, operation_failure, cancel)) {
            return false;
        }
        if (current.ref != reference) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.asset_occurrence_changed_refresh_the_catalog")};
            return false;
        }

        const source::SourceContext *read_1;
        if (!source_service.context(installation, reference, read_1, operation_failure, cancel)) {
            return false;
        }

        SourceReferences references(*this, installation, (*std::move(read_1)).asset_root, cancel);
        std::shared_ptr<const asset::SourceImage> result_input_value;
        if (!source_service.image_shared(
                installation, reference, result_input_value, operation_failure, options, cancel, &references)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry after;
        if (!verify_read(installation, reference, after, prepared, operation_failure, cancel)) {
            return false;
        }
        if (after.ref != reference) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_image_content")};
            return false;
        }
        if (!verify_receipt(installation, *result, prepared, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Service::geometry_preview(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const asset::GeometryPreviewOptions &options,
        asset::GeometryPreviewSource &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        QCODEX_MEASURE_SCOPE(Catalog::GeometryPreview);

        SourceRead prepared;
        catalog::CatalogEntry current_asset_entry;
        if (!prepare_read(installation, ref, current_asset_entry, prepared, operation_failure, stop)) {
            return false;
        }
        const source::SourceContext *member;
        if (!source_service.context(installation, ref, member, operation_failure, stop)) {
            return false;
        }

        const auto read_geometry = [&](asset::GeometryPreviewSource &output) {
            SourceReferences references(*this, installation, member->asset_root, stop);
            const auto *scene = std::get_if<asset::SceneReadOptions>(&options);
            if (scene && scene->map_base && scene->select_model_lods) {
                references.check_directory = [&](diagnostics::Failure &failure) {
                    return detail::ensure_directory(*this, *state, database, installation, failure, stop) &&
                        verify_read(installation, ref, current_asset_entry, prepared, failure, stop);
                };
            }
            return source_service.geometry_preview(
                installation, ref, options, output, operation_failure, stop, &references);
        };
        asset::GeometryPreviewSource result;
        if (!read_geometry(result)) {
            if (operation_failure.code != "dependency_index_incomplete") {
                return false;
            }
            QCODEX_MEASURE_SCOPE(Catalog::GeometryDirectoryRetry);
            // 必须先退出旧来源图，不能把新扫描的缺失证明补进旧目录快照。
            result = {};
            operation_failure = {};
            if (!detail::ensure_directory(*this, *state, database, installation, operation_failure, stop) ||
                !verify_read(installation, ref, current_asset_entry, prepared, operation_failure, stop)) {
                return false;
            }
            if (!read_geometry(result)) {
                return false;
            }
        }
        if (!std::visit([&](const auto &value) -> bool {
            return verify_receipt(installation, *value, prepared, operation_failure, stop);
        }, result)) {
            return false;
        }

        if (!verify_read(installation, ref, current_asset_entry, prepared, operation_failure, stop)) {
            return false;
        }
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Service::model(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceModel &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::ModelReadOptions &options,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, ref, current, prepared, operation_failure, cancel)) {
            return false;
        }
        if (current.ref != ref || !current.model_available) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.model_occurrence_changed_refresh_the_catalog")};
            return false;
        }

        const source::SourceContext *read_1;
        if (!source_service.context(installation, ref, read_1, operation_failure, cancel)) {
            return false;
        }

        SourceReferences references(*this, installation, (*std::move(read_1)).asset_root, cancel);
        asset::SourceModel result_input_value;
        if (!source_service.model(
                installation, ref, result_input_value, operation_failure, options, cancel, &references)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry after;
        if (!verify_read(installation, ref, after, prepared, operation_failure, cancel)) {
            return false;
        }
        if (after.ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_model_content")};
            return false;
        }
        if (!verify_receipt(installation, result, prepared, operation_failure, cancel)) {
            return false;
        }

        if (options.discover_references) {
            std::optional<asset::DataDiagnostic> read_3_input_value;
            if (!publish_references(installation, ref, result, read_3_input_value, operation_failure, cancel)) {
                return false;
            }
            auto read_3 = std::move(read_3_input_value);
            result.reference_error = std::move(read_3);
        }
        operation_output = std::move(result);
        return true;
    }
    bool Service::model_shared(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::shared_ptr<const asset::SourceModel> &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::ModelReadOptions &options,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, ref, current, prepared, operation_failure, cancel)) {
            return false;
        }
        if (current.ref != ref || !current.model_available) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.model_occurrence_changed_refresh_the_catalog")};
            return false;
        }

        const source::SourceContext *read_1;
        if (!source_service.context(installation, ref, read_1, operation_failure, cancel)) {
            return false;
        }

        SourceReferences references(*this, installation, (*std::move(read_1)).asset_root, cancel);
        std::shared_ptr<const asset::SourceModel> result_input_value;
        if (!source_service.model_shared(
                installation, ref, result_input_value, operation_failure, options, cancel, &references)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry after;
        if (!verify_read(installation, ref, after, prepared, operation_failure, cancel)) {
            return false;
        }
        if (after.ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_model_content")};
            return false;
        }
        if (!verify_receipt(installation, *result, prepared, operation_failure, cancel)) {
            return false;
        }

        if (options.discover_references) {
            std::optional<asset::DataDiagnostic> read_3_input_value;
            if (!publish_references(installation, ref, *result, read_3_input_value, operation_failure, cancel)) {
                return false;
            }
            auto read_3 = std::move(read_3_input_value);
            if (const auto error = std::move(read_3)) {
                auto failed = std::make_shared<std::remove_const_t<typename decltype(result)::element_type>>(*result);
                failed->reference_error = error;
                result = std::move(failed);
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool Service::animation_available(const source::SourceContext &installation, const asset::AssetRef &ref) const {
        return source_service.animation_available(installation, ref);
    }
    bool Service::animation(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceAnimation &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::AnimationReadOptions &options,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, ref, current, prepared, operation_failure, cancel)) {
            return false;
        }
        if (current.ref != ref) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.service.animation_occurrence_changed")};
            return false;
        }

        const source::SourceContext *reference_context;
        if (!source_service.context(installation, ref, reference_context, operation_failure, cancel)) {
            return false;
        }
        asset::SourceAnimation result_input_value;
        {
            // 引用快照只覆盖原生读取；发布前释放其数据库读取事务。
            SourceReferences references(*this, installation, reference_context->asset_root, cancel);
            if (!source_service.animation(
                    installation, ref, result_input_value, operation_failure, options, cancel, &references)) {
                return false;
            }
        }
        auto result = std::move(result_input_value);
        names::ResolvedName native_input_value;
        if (!asset_names(installation, ref.asset_id, native_input_value, operation_failure, cancel)) {
            return false;
        }
        auto native = std::move(native_input_value);
        if (!native.evidence.empty()) {
            result.data.name = native.display_name;
        }
        catalog::CatalogEntry read_1;
        if (!verify_read(installation, ref, read_1, prepared, operation_failure, cancel)) {
            return false;
        }
        if (std::move(read_1).ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_animation")};
            return false;
        }
        if (!result.lease->verify(operation_failure)) {
            return false;
        }

        if (options.discover_references) {
            std::optional<asset::DataDiagnostic> read_2_input_value;
            if (!publish_references(installation, ref, result, read_2_input_value, operation_failure, cancel)) {
                return false;
            }
            auto read_2 = std::move(read_2_input_value);
            result.reference_error = std::move(read_2);
        }
        operation_output = std::move(result);
        return true;
    }
    bool Service::animation_shared(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::shared_ptr<const asset::SourceAnimation> &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::AnimationReadOptions &options,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, ref, current, prepared, operation_failure, cancel)) {
            return false;
        }
        if (current.ref != ref) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.service.animation_occurrence_changed")};
            return false;
        }

        const source::SourceContext *reference_context;
        if (!source_service.context(installation, ref, reference_context, operation_failure, cancel)) {
            return false;
        }
        std::shared_ptr<const asset::SourceAnimation> result_input_value;
        {
            // 引用快照只覆盖原生读取；发布前释放其数据库读取事务。
            SourceReferences references(*this, installation, reference_context->asset_root, cancel);
            if (!source_service.animation_shared(
                    installation, ref, result_input_value, operation_failure, options, cancel, &references)) {
                return false;
            }
        }
        auto result = std::move(result_input_value);
        names::ResolvedName native_input_value;
        if (!asset_names(installation, ref.asset_id, native_input_value, operation_failure, cancel)) {
            return false;
        }
        auto native = std::move(native_input_value);
        if (!native.evidence.empty() && result->data.name != native.display_name) {
            auto renamed = std::make_shared<asset::SourceAnimation>(*result);
            renamed->data.name = native.display_name;
            result = std::move(renamed);
        }
        catalog::CatalogEntry read_1;
        if (!verify_read(installation, ref, read_1, prepared, operation_failure, cancel)) {
            return false;
        }
        if (std::move(read_1).ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_animation")};
            return false;
        }
        if (!result->lease->verify(operation_failure)) {
            return false;
        }

        if (options.discover_references) {
            std::optional<asset::DataDiagnostic> read_2_input_value;
            if (!publish_references(installation, ref, *result, read_2_input_value, operation_failure, cancel)) {
                return false;
            }
            auto read_2 = std::move(read_2_input_value);
            if (const auto error = std::move(read_2)) {
                auto failed = std::make_shared<std::remove_const_t<typename decltype(result)::element_type>>(*result);
                failed->reference_error = error;
                result = std::move(failed);
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool Service::skeleton(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceSkeleton &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry read_1;
        if (!prepare_read(installation, ref, read_1, prepared, operation_failure, cancel)) {
            return false;
        }
        if (std::move(read_1).ref != ref) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.service.skeleton_occurrence_changed")};
            return false;
        }

        const source::SourceContext *read_2;
        if (!source_service.context(installation, ref, read_2, operation_failure, cancel)) {
            return false;
        }

        SourceReferences references(*this, installation, (*std::move(read_2)).asset_root, cancel);
        asset::SourceSkeleton result_input_value;
        if (!source_service.skeleton(installation, ref, result_input_value, operation_failure, cancel, &references)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry read_3;
        if (!verify_read(installation, ref, read_3, prepared, operation_failure, cancel)) {
            return false;
        }
        if (std::move(read_3).ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_skeleton")};
            return false;
        }
        if (!verify_receipt(installation, result, prepared, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Service::audio_available(const source::SourceContext &installation, const asset::AssetRef &ref) const {
        return source_service.audio_available(installation, ref);
    }
    bool Service::audio(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceAudio &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const asset::AudioReadOptions &options) const {
        SourceRead prepared;
        catalog::CatalogEntry read_1;
        if (!prepare_read(installation, ref, read_1, prepared, operation_failure, cancel)) {
            return false;
        }
        if (std::move(read_1).ref != ref) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.service.audio_occurrence_changed")};
            return false;
        }

        asset::SourceAudio result_input_value;
        const source::SourceContext *context;
        if (!source_service.context(installation, ref, context, operation_failure, cancel)) {
            return false;
        }
        SourceReferences references(*this, installation, context->asset_root, cancel);
        if (!source_service.audio(
                installation, ref, result_input_value, operation_failure, cancel, &references, options)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry read_2;
        if (!verify_read(installation, ref, read_2, prepared, operation_failure, cancel)) {
            return false;
        }
        if (std::move(read_2).ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_audio")};
            return false;
        }
        if (!verify_receipt(installation, result, prepared, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Service::audio_shared(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::shared_ptr<const asset::SourceAudio> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const asset::AudioReadOptions &options) const {
        SourceRead prepared;
        catalog::CatalogEntry read_1;
        if (!prepare_read(installation, ref, read_1, prepared, operation_failure, cancel)) {
            return false;
        }
        if (std::move(read_1).ref != ref) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.service.audio_occurrence_changed")};
            return false;
        }

        std::shared_ptr<const asset::SourceAudio> result_input_value;
        const source::SourceContext *context;
        if (!source_service.context(installation, ref, context, operation_failure, cancel)) {
            return false;
        }
        SourceReferences references(*this, installation, context->asset_root, cancel);
        if (!source_service.audio_shared(
                installation, ref, result_input_value, operation_failure, cancel, &references, options)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry read_2;
        if (!verify_read(installation, ref, read_2, prepared, operation_failure, cancel)) {
            return false;
        }
        if (std::move(read_2).ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_audio")};
            return false;
        }
        if (!verify_receipt(installation, *result, prepared, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Service::material(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceMaterial &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::MaterialReadOptions &options,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, ref, current, prepared, operation_failure, cancel)) {
            return false;
        }
        if (current.ref != ref || !current.material_available) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.material_occurrence_changed_refresh_the_catalog")};
            return false;
        }

        const source::SourceContext *read_1;
        if (!source_service.context(installation, ref, read_1, operation_failure, cancel)) {
            return false;
        }

        SourceReferences references(*this, installation, (*std::move(read_1)).asset_root, cancel);
        asset::SourceMaterial result_input_value;
        if (!source_service.material(
                installation, ref, result_input_value, operation_failure, options, cancel, &references)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry after;
        if (!verify_read(installation, ref, after, prepared, operation_failure, cancel)) {
            return false;
        }
        if (after.ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_material_content")};
            return false;
        }
        if (!verify_receipt(installation, result, prepared, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Service::material_shared(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::shared_ptr<const asset::SourceMaterial> &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::MaterialReadOptions &options,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, ref, current, prepared, operation_failure, cancel)) {
            return false;
        }
        if (current.ref != ref || !current.material_available) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.material_occurrence_changed_refresh_the_catalog")};
            return false;
        }

        const source::SourceContext *read_1;
        if (!source_service.context(installation, ref, read_1, operation_failure, cancel)) {
            return false;
        }

        SourceReferences references(*this, installation, (*std::move(read_1)).asset_root, cancel);
        std::shared_ptr<const asset::SourceMaterial> result_input_value;
        if (!source_service.material_shared(
                installation, ref, result_input_value, operation_failure, options, cancel, &references)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry after;
        if (!verify_read(installation, ref, after, prepared, operation_failure, cancel)) {
            return false;
        }
        if (after.ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_material_content")};
            return false;
        }
        if (!verify_receipt(installation, *result, prepared, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Service::scene(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceScene &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::SceneReadOptions &options,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, ref, current, prepared, operation_failure, cancel)) {
            return false;
        }
        if (current.ref != ref) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.service.scene_occurrence_changed")};
            return false;
        }

        const source::SourceContext *read_1;
        if (!source_service.context(installation, ref, read_1, operation_failure, cancel)) {
            return false;
        }

        SourceReferences references(*this, installation, (*std::move(read_1)).asset_root, cancel);
        asset::SourceScene result_input_value;
        if (!source_service.scene(
                installation, ref, result_input_value, operation_failure, options, cancel, &references)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry after;
        if (!verify_read(installation, ref, after, prepared, operation_failure, cancel)) {
            return false;
        }
        if (after.ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_scene_content")};
            return false;
        }
        if (!verify_receipt(installation, result, prepared, operation_failure, cancel)) {
            return false;
        }

        if (options.discover_references) {
            std::optional<asset::DataDiagnostic> read_3_input_value;
            if (!publish_references(installation, ref, result, read_3_input_value, operation_failure, cancel)) {
                return false;
            }
            auto read_3 = std::move(read_3_input_value);
            result.reference_error = std::move(read_3);
        }
        operation_output = std::move(result);
        return true;
    }
    bool Service::scene_shared(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::shared_ptr<const asset::SourceScene> &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::SceneReadOptions &options,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry current;
        if (!prepare_read(installation, ref, current, prepared, operation_failure, cancel)) {
            return false;
        }
        if (current.ref != ref) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.service.scene_occurrence_changed")};
            return false;
        }

        const source::SourceContext *read_1;
        if (!source_service.context(installation, ref, read_1, operation_failure, cancel)) {
            return false;
        }

        SourceReferences references(*this, installation, (*std::move(read_1)).asset_root, cancel);
        std::shared_ptr<const asset::SourceScene> result_input_value;
        if (!source_service.scene_shared(
                installation, ref, result_input_value, operation_failure, options, cancel, &references)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry after;
        if (!verify_read(installation, ref, after, prepared, operation_failure, cancel)) {
            return false;
        }
        if (after.ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.catalog_source_changed_while_reading_scene_content")};
            return false;
        }
        if (!verify_receipt(installation, *result, prepared, operation_failure, cancel)) {
            return false;
        }

        if (options.discover_references) {
            std::optional<asset::DataDiagnostic> read_3_input_value;
            if (!publish_references(installation, ref, *result, read_3_input_value, operation_failure, cancel)) {
                return false;
            }
            auto read_3 = std::move(read_3_input_value);
            if (const auto error = std::move(read_3)) {
                auto failed = std::make_shared<std::remove_const_t<typename decltype(result)::element_type>>(*result);
                failed->reference_error = error;
                result = std::move(failed);
            }
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::catalog

namespace qcodex::catalog {
    bool Service::material_preview(const asset::SourceModel &source,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MaterialPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::MaterialPreviewPurpose purpose,
        const asset::AppearanceData *images) const {
        return source_service.material_preview(
            source, index, authored, operation_output, operation_failure, stop, purpose, images);
    }
    bool Service::material_preview(const asset::SourceScene &source,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MaterialPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::MaterialPreviewPurpose purpose,
        const asset::AppearanceData *images) const {
        return source_service.material_preview(
            source, index, authored, operation_output, operation_failure, stop, purpose, images);
    }
    bool Service::material_preview(const asset::SourceGeometryPreview &source,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MaterialPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::MaterialPreviewPurpose purpose,
        const asset::AppearanceData *images) const {
        return source_service.material_preview(
            source, index, authored, operation_output, operation_failure, stop, purpose, images);
    }
    bool Service::material_preview(const asset::SourceMaterial &source,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MaterialPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::MaterialPreviewPurpose purpose,
        const asset::AppearanceData *images) const {
        return source_service.material_preview(
            source, index, authored, operation_output, operation_failure, stop, purpose, images);
    }
} // namespace qcodex::catalog

namespace qcodex::catalog {
    bool Service::material_image(const source::SourceContext &installation,
        const asset::AssetRef &owner,
        const asset::SourceReceipt &source,
        const asset::AppearanceData &appearance,
        std::uint32_t index,
        asset::SourceMaterialImage &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::ImageReadOptions &options,
        std::stop_token stop) const {
        SourceRead prepared;
        CatalogEntry current;
        if (!prepare_read(installation, owner, current, prepared, operation_failure, stop)) {
            return false;
        }
        if (source.input_sha256 != owner.source_revision) {
            operation_failure = {"source_changed", "Image resource owner changed; reopen the preview"};
            return false;
        }
        const source::SourceContext *context;
        if (!source_service.context(installation, owner, context, operation_failure, stop)) {
            return false;
        }
        SourceReferences references(*this, installation, context->asset_root, stop);
        asset::SourceMaterialImage result_input_value;
        if (!source_service.material_image(installation,
                source,
                appearance,
                index,
                result_input_value,
                operation_failure,
                options,
                stop,
                &references)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry read_3;
        if (!verify_read(installation, owner, read_3, prepared, operation_failure, stop)) {
            return false;
        }
        if (std::move(read_3).ref != owner) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.image_resource_owner_changed_during_preparation")};
            return false;
        }
        if (!verify_receipt(installation, result, prepared, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::catalog

namespace qcodex::catalog {
    bool Service::audit(const source::SourceContext &context,
        const std::filesystem::path &path,
        asset::SourceParseAudit &output,
        diagnostics::Failure &failure,
        const asset::ParseAuditOptions &options,
        std::stop_token stop) const {
        std::filesystem::path source;
        if (!io::resolve_path(path, source, failure)) {
            return false;
        }
        SourceReferences references(*this, context, source.parent_path(), stop);
        return source_service.audit(context, source, output, failure, options, stop, &references);
    }
    bool Service::native_asset(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceNative &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        SourceRead prepared;
        catalog::CatalogEntry read_1;
        if (!prepare_read(installation, ref, read_1, prepared, operation_failure, cancel)) {
            return false;
        }
        if (std::move(read_1).ref != ref) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.service.native_catalog_occurrence_changed")};
            return false;
        }

        SourceReferences references(*this, installation, ref.source_path.parent_path(), cancel);
        asset::SourceNative result_input_value;
        if (!source_service.native_asset(
                installation, ref, result_input_value, operation_failure, cancel, &references)) {
            return false;
        }
        auto result = std::move(result_input_value);
        catalog::CatalogEntry read_2;
        if (!verify_read(installation, ref, read_2, prepared, operation_failure, cancel)) {
            return false;
        }
        if (std::move(read_2).ref != ref) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.service.native_catalog_source_changed_during_read")};
            return false;
        }
        if (!result.lease->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::catalog
