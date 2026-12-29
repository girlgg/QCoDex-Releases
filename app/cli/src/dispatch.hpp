#pragma once
#include <qcodex/application/material_services.hpp>
#include <qcodex/cli/application.hpp>
namespace qcodex::cli {
    int run_catalog(Services &services,
        const application::MaterialServices &materials,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop);
    int run_sources(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop);
    int run_names(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop);
    int run_animation(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop);
    int run_audio(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop);
    int run_composition(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop);
    int run_export(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop);
    int run_preview(Services &services,
        const CommandLine &request,
        application::MaterialServices &materials,
        const application::PerformanceInput *performance,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop);
} // namespace qcodex::cli
