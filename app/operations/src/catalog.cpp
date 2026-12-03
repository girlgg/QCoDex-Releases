#include <qcodex/assets/log.hpp>
#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/application/catalog.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <charconv>
namespace qcodex::application {
    bool restore_asset_reference(
        const AssetReferenceDescription &value, asset::AssetRef &output, diagnostics::Failure &failure) {
        asset::AssetRef result;
        if (!io::decode_path(value.source_path, result.source_path, failure)) {
            return false;
        }
        result.identity = {value.identity.provider, value.identity.game, value.identity.build};
        result.adapter_revision = value.adapter_revision;
        result.reader_revision = value.reader_revision;
        result.catalog_id = value.catalog_id;
        result.source_id = value.source_id;
        result.asset_id = value.asset_id;
        result.source_generation = value.source_generation;
        result.ordinal = value.ordinal;
        result.source_revision = value.source_revision;
        result.source_observation = value.source_observation;
        result.type_id = value.type_id;
        result.native_key = value.native_key;
        result.object_key = value.object_key;
        result.payload.provider_id = value.payload.provider;
        result.payload.format = value.payload.format;
        result.payload.version = value.payload.version;
        const auto &hex = value.payload.hex;
        if (hex.size() % 2) {
            failure = {"invalid_reference", "Asset reference payload requires complete hexadecimal bytes"};
            return false;
        }
        for (std::size_t index = 0; index < hex.size(); index += 2) {
            unsigned int byte;
            const auto parsed = std::from_chars(hex.data() + index, hex.data() + index + 2, byte, 16);
            if (parsed.ec != std::errc{} || parsed.ptr != hex.data() + index + 2) {
                failure = {"invalid_reference", "Asset reference payload contains an invalid hexadecimal byte"};
                return false;
            }
            result.payload.bytes.push_back(static_cast<std::uint8_t>(byte));
        }
        output = std::move(result);
        return true;
    }
    bool describe_asset_reference(
        const asset::AssetRef &ref, AssetReferenceDescription &output, diagnostics::Failure &failure) {
        AssetReferenceDescription result;
        if (!io::encode_path(ref.source_path, result.source_path, failure)) {
            return false;
        }
        result.identity = {ref.identity.provider_id, ref.identity.family_id, ref.identity.format_version};
        result.adapter_revision = ref.adapter_revision;
        result.reader_revision = ref.reader_revision;
        result.catalog_id = ref.catalog_id;
        result.source_id = ref.source_id;
        result.asset_id = ref.asset_id;
        result.source_generation = ref.source_generation;
        result.ordinal = ref.ordinal;
        result.source_revision = ref.source_revision;
        result.source_observation = ref.source_observation;
        result.type_id = ref.type_id;
        result.native_key = ref.native_key;
        result.object_key = ref.object_key;
        result.payload = {ref.payload.provider_id, ref.payload.format, ref.payload.version, {}};
        result.payload.hex.reserve(ref.payload.bytes.size() * 2);
        constexpr char alphabet[] = "0123456789abcdef";
        for (const auto byte : ref.payload.bytes) {
            result.payload.hex += alphabet[byte >> 4];
            result.payload.hex += alphabet[byte & 15];
        }
        output = std::move(result);
        return true;
    }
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
        auto generation = request.generation;
        if (request.page && request.latest_generation) {
            auto metadata = request.query;
            metadata.cursor.reset();
            metadata.limit = 1;
            metadata.include_matching_types = false;
            catalog::CatalogPage page;
            if (!service.query(installation, page, operation_failure, metadata, stop)) {
                return false;
            }
            generation = page.status.generation;
        }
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
