#include <qcodex/asset_readers/frostbite/source.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/provider.hpp>
#include <qcodex/asset_readers/layout_packages.hpp>
#include <qcodex/asset_readers/ff24/provider.hpp>
#include <qcodex/asset_readers/ff25/provider.hpp>
#include <qcodex/asset_readers/ff24/exports.hpp>
#include <qcodex/asset_readers/ff25/exports.hpp>
#include <qcodex/asset_readers/ff24/previews.hpp>
#include <qcodex/asset_readers/ff25/previews.hpp>
namespace qcodex::asset_readers {
    source::ProviderDescriptor reader_descriptor() {
        return {"native",
            qcodex::localization::message("message.provider.built_in_asset_reader"),
            source::ProviderStatus::ready,
            qcodex::localization::message(
                "message.provider.reads_assets_using_file_headers_native_layouts_and_asset_schemas_capabilities_depend_on"),
            {ff24::create_format_adapter()->descriptor(),
                ff25::create_format_adapter()->descriptor(),
                ff25::create_container_format_adapter()->descriptor(),
                frostbite::create_format_adapter()->descriptor()}};
    }
    std::vector<std::unique_ptr<source::IFormatAdapter>> create_format_adapters(const FastFileLayouts &layouts) {
        QCODEX_MEASURE_SCOPE(AssetReaders::CreateFormatAdapters);
        std::vector<std::unique_ptr<source::IFormatAdapter>> out;
        out.push_back(frostbite::create_format_adapter());
        out.push_back(ff24::create_format_adapter(layouts.fastfile24, layouts.ff24_sources));
        out.push_back(ff25::create_format_adapter(layouts.fastfile25, layouts.ff25_sources));
        out.push_back(ff25::create_container_format_adapter(layouts.fastfile25, layouts.ff25_sources));
        return out;
    }
    std::vector<exporting::Binding> export_bindings() {
        QCODEX_MEASURE_SCOPE(AssetReaders::ExportBindings);
        auto out = ff24::export_bindings();
        for (auto &value : ff25::export_bindings()) {
            out.push_back(std::move(value));
        }
        return out;
    }
    std::vector<preview::Binding> preview_bindings() {
        QCODEX_MEASURE_SCOPE(AssetReaders::PreviewBindings);
        auto out = ff24::preview_bindings();
        for (auto &value : ff25::preview_bindings()) {
            out.push_back(std::move(value));
        }
        for (auto &value : frostbite::preview_bindings()) {
            out.push_back(std::move(value));
        }
        return out;
    }
}
