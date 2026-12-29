#include <qcodex/asset_readers/frostbite/source.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/asset_readers/source.hpp>
#include <qcodex/asset_readers/ff24/source.hpp>
#include <qcodex/asset_readers/ff25/source.hpp>
#include <qcodex/asset_readers/ff25/model_layouts.hpp>
namespace qcodex::asset_readers {
    std::vector<std::unique_ptr<asset::ISourceAdapter>> create_source_adapters(database::AssetRepository &artifacts,
        const std::filesystem::path &cache,
        std::shared_ptr<cache::ICache> memory,
        std::shared_ptr<const material::IProgramInputsResolver> programs,
        std::shared_ptr<const names::IDictionary> dictionary,
        std::shared_ptr<const ff25::ModelLayouts> layouts) {
        QCODEX_MEASURE_SCOPE(AssetReaders::CreateSourceAdapters);
        std::vector<std::unique_ptr<asset::ISourceAdapter>> out;
        out.push_back(frostbite::create_source_adapter());
        out.push_back(ff24::create_source_adapter(cache / L"ff24" / L"cdn", memory, dictionary, programs));
        out.push_back(
            ff25::create_source_adapter(artifacts, cache / L"ff25" / L"cdn", memory, programs, dictionary, layouts));
        out.push_back(ff25::create_source_adapter(
            artifacts, cache / L"ff25" / L"cdn", memory, programs, dictionary, std::move(layouts), true));
        return out;
    }
}
