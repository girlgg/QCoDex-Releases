#include "export_inputs.hpp"
#include <qcodex/diagnostics/crash.hpp>
#include <algorithm>
#include <set>
namespace qcodex::exporting {
    namespace {
        diagnostics::Failure wrong_input() {
            return {"export_contract_mismatch", "The export factory does not accept this input contract"};
        }
    } // namespace
    bool Exporter::validate(const Options &, const asset::AssetRef &, diagnostics::Failure &operation_failure) const {
        operation_failure = wrong_input();
        return false;
    }
    bool Exporter::prepare(
        const PrepareRequest &, std::unique_ptr<PreparedExport> &, diagnostics::Failure &failure, std::stop_token) {
        failure = wrong_input();
        return false;
    }
    bool Exporter::execute(const SourceData &data,
        const ExecuteRequest &request,
        Exported &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::unique_ptr<PreparedExport> prepared;
        ExportInputs inputs;
        if (!prepare({data, request, inputs}, prepared, failure, stop)) {
            return false;
        }
        return prepared->encode(output, failure, stop);
    }
    bool Exporter::validate(
        const Options &, const render::RenderedFrame &, diagnostics::Failure &operation_failure) const {
        operation_failure = wrong_input();
        return false;
    }
    bool Exporter::execute(const FrameData &,
        const ExecuteRequest &,
        Exported &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token) {
        operation_failure = wrong_input();
        return false;
    }
    Registry::Registry(std::vector<ExportFactory> values) : factories(std::move(values)) {
        std::set<std::string> ids;
        for (const auto &factory : factories) {
            if (factory.descriptor.id.empty() || factory.descriptor.name.empty() ||
                factory.descriptor.contract.empty() || factory.descriptor.format.empty() || !factory.create ||
                !ids.insert(factory.descriptor.id).second) {
                diagnostics::fatal("Invalid or duplicate export factory registration");
            }
            auto instance = factory.create();
            if (!instance || instance->descriptor().id != factory.descriptor.id ||
                instance->descriptor().contract != factory.descriptor.contract ||
                instance->descriptor().contract_version != factory.descriptor.contract_version ||
                instance->descriptor().format != factory.descriptor.format) {
                diagnostics::fatal("Export factory construction does not match its declared binding");
            }
            descriptions.push_back(factory.descriptor);
        }
    }
    bool Registry::create(std::string_view id,
        std::unique_ptr<Exporter> &operation_output,
        diagnostics::Failure &operation_failure) const {
        const auto found = std::ranges::find_if(factories, [&](const auto &factory) {
            return factory.descriptor.id == id;
        });
        if (found == factories.end()) {
            operation_failure =
                diagnostics::Failure{"invalid_export", "Export factory is not registered: " + std::string(id)};
            return false;
        }
        operation_output = found->create();
        return true;
    }
} // namespace qcodex::exporting

namespace qcodex::exporting {
    namespace detail {
        void register_cast(std::vector<ExportFactory> &);
        void register_fbx(std::vector<ExportFactory> &);
        void register_map(std::vector<ExportFactory> &);
        void register_unreal(std::vector<ExportFactory> &);
        void register_blender(std::vector<ExportFactory> &);
        void register_gltf(std::vector<ExportFactory> &);
        void register_wav(std::vector<ExportFactory> &);
        void register_flac(std::vector<ExportFactory> &);
        void register_material_json(std::vector<ExportFactory> &);
        void register_configuration(std::vector<ExportFactory> &);
        void register_original(std::vector<ExportFactory> &);
        void register_png(std::vector<ExportFactory> &);
        void register_dds(std::vector<ExportFactory> &);
        void register_generic(std::vector<ExportFactory> &);
    } // namespace detail
    std::vector<ExportFactory> builtin_export_factories() {
        std::vector<ExportFactory> factories;
        detail::register_cast(factories);
        detail::register_fbx(factories);
        detail::register_gltf(factories);
        detail::register_blender(factories);
        detail::register_map(factories);
        detail::register_unreal(factories);
        detail::register_wav(factories);
        detail::register_flac(factories);
        detail::register_material_json(factories);
        detail::register_original(factories);
        detail::register_configuration(factories);
        detail::register_png(factories);
        detail::register_dds(factories);
        detail::register_generic(factories);
        return factories;
    }
} // namespace qcodex::exporting
