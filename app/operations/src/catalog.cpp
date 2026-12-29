#include <qcodex/assets/log.hpp>
#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/application/catalog.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <charconv>
namespace qcodex::application {
    bool query_catalog(const catalog::Service &service,
        const source::SourceContext &installation,
        const CatalogPageRequest &request,
        catalog::CatalogPage &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::CatalogProgressSink &progress) {
        if (request.empty_types) {
            catalog::CatalogQuery metadata;
            metadata.limit = 1;
            metadata.domain = request.query.domain;
            metadata.include_summary = request.query.include_summary;
            catalog::CatalogPage page;
            if (!service.query(installation, page, operation_failure, metadata, stop)) {
                return false;
            }
            page.entries.clear();
            page.next_cursor.reset();
            page.previous_cursor.reset();
            page.matched = 0;
            page.matched_exact = true;
            page.page_number = 1;
            page.page_size = request.query.limit;
            operation_output = std::move(page);
            return true;
        }
        if (request.page && !request.latest_generation && !request.generation) {
            operation_failure = {"stale_cursor", "Catalog changed; reload the first page"};
            return false;
        }
        const auto generation = request.latest_generation ? 0 : request.generation;
        catalog::CatalogPage page;
        if (!(request.page ? service.locate_page(installation,
                                 request.query,
                                 *request.page,
                                 generation,
                                 page,
                                 operation_failure,
                                 stop,
                                 progress)
                           : service.query(installation, page, operation_failure, request.query, stop))) {
            return false;
        }
        if (!request.locate.empty() && std::ranges::none_of(page.entries, [&](const auto &entry) {
            return entry.ref.asset_id == request.locate;
        })) {
            operation_failure = diagnostics::Failure{"asset_not_found",
                localization::message("message.catalog-controller.the_referenced_asset_is_not_in_the_current_catalog")};
            return false;
        }
        operation_output = std::move(page);
        return true;
    }
    bool read_material(const catalog::Service &catalog,
        const source::SourceContext &installation,
        std::string_view id,
        asset::MaterialReadOptions options,
        preview::Configuration configuration,
        std::shared_ptr<const asset::SourceMaterial> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        qcodex::preview::MediaPreviewer factory;
        if (!preview::MediaPreviewer::open(
                "builtin.preview.material", factory, operation_failure, std::move(configuration))) {
            return false;
        }
        asset::MaterialReadOptions configured;
        if (!factory.material_options(configured, operation_failure, std::move(options))) {
            return false;
        }
        catalog::CatalogEntry entry;
        if (!catalog.asset(installation, id, entry, operation_failure, stop)) {
            return false;
        }
        std::shared_ptr<const asset::SourceMaterial> source;
        if (!catalog.material_shared(installation, entry.ref, source, operation_failure, configured, stop)) {
            assets::log_asset_failure(
                diagnostics::Severity::error, "Application.Read", operation_failure, entry.ref, "material");
            return false;
        }
        std::remove_cvref_t<decltype(std::move(source))> validation_value;
        if (!factory.prepare(std::move(source), validation_value, operation_failure)) {
            assets::log_asset_failure(
                diagnostics::Severity::error, "Application.Read", operation_failure, entry.ref, "preview preparation");
            return false;
        }
        operation_output = std::move(validation_value);
        return true;
    }
    bool read_model(const catalog::Service &catalog,
        const source::SourceContext &installation,
        std::string_view id,
        asset::ModelReadOptions options,
        preview::Configuration configuration,
        std::shared_ptr<const asset::SourceModel> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        qcodex::preview::MediaPreviewer factory;
        if (!preview::MediaPreviewer::open(
                "builtin.preview.model", factory, operation_failure, std::move(configuration))) {
            return false;
        }
        asset::ModelReadOptions configured;
        if (!factory.model_options(configured, operation_failure, std::move(options))) {
            return false;
        }
        catalog::CatalogEntry entry;
        if (!catalog.asset(installation, id, entry, operation_failure, stop)) {
            return false;
        }
        std::shared_ptr<const asset::SourceModel> source;
        if (!catalog.model_shared(installation, entry.ref, source, operation_failure, configured, stop)) {
            assets::log_asset_failure(
                diagnostics::Severity::error, "Application.Read", operation_failure, entry.ref, "model");
            return false;
        }
        std::remove_cvref_t<decltype(std::move(source))> validation_value;
        if (!factory.prepare(std::move(source), validation_value, operation_failure)) {
            assets::log_asset_failure(
                diagnostics::Severity::error, "Application.Read", operation_failure, entry.ref, "preview preparation");
            return false;
        }
        operation_output = std::move(validation_value);
        return true;
    }
    bool read_scene(const catalog::Service &catalog,
        const source::SourceContext &installation,
        std::string_view id,
        asset::SceneReadOptions options,
        preview::Configuration configuration,
        std::shared_ptr<const asset::SourceScene> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        qcodex::preview::MediaPreviewer factory;
        if (!preview::MediaPreviewer::open(
                "builtin.preview.scene", factory, operation_failure, std::move(configuration))) {
            return false;
        }
        asset::SceneReadOptions configured;
        if (!factory.scene_options(configured, operation_failure, std::move(options))) {
            return false;
        }
        catalog::CatalogEntry entry;
        if (!catalog.asset(installation, id, entry, operation_failure, stop)) {
            return false;
        }
        std::shared_ptr<const asset::SourceScene> source;
        if (!catalog.scene_shared(installation, entry.ref, source, operation_failure, configured, stop)) {
            assets::log_asset_failure(
                diagnostics::Severity::error, "Application.Read", operation_failure, entry.ref, "scene");
            return false;
        }
        std::remove_cvref_t<decltype(std::move(source))> validation_value;
        if (!factory.prepare(std::move(source), validation_value, operation_failure)) {
            assets::log_asset_failure(
                diagnostics::Severity::error, "Application.Read", operation_failure, entry.ref, "preview preparation");
            return false;
        }
        operation_output = std::move(validation_value);
        return true;
    }
} // namespace qcodex::application
