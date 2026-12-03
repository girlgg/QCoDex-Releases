#include <qcodex/application/sequences.hpp>
namespace qcodex::application {
    namespace {
        bool check(const sources::Library &sources,
            const sequence::Project &project,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            source::Registration registration;
            if (!sources.inspect(project.resource_id, registration, operation_failure, stop)) {
                return false;
            }
            if (registration.id != project.resource_id || registration.installation.identity != project.identity) {
                operation_failure = diagnostics::Failure{
                    "identity_mismatch", "Project game identity does not match the registered source"};
                return false;
            }
            return true;
        }
    } // namespace
    bool create_sequence(const sequence::Library &library,
        const sources::Library &sources,
        const source::Registration &captured,
        std::string name,
        sequence::Document &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        source::Registration current;
        if (!sources.inspect(captured.id, current, operation_failure, stop)) {
            return false;
        }
        if (current.installation.identity != captured.installation.identity) {
            operation_failure = diagnostics::Failure{"identity_mismatch", "The registered asset format changed"};
            return false;
        }
        sequence::Project project;
        project.identity = captured.installation.identity;
        project.resource_id = captured.id;
        qcodex::sequence::Document validation_value;
        if (!library.create(std::move(name), std::move(project), validation_value, operation_failure, stop)) {
            return false;
        }
        operation_output = std::move(validation_value);
        return true;
    }
    bool open_sequence(const sequence::Library &library,
        const sources::Library &sources,
        std::string_view id,
        sequence::Document &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        qcodex::sequence::Document document;
        if (!library.read(id, document, operation_failure, stop)) {
            return false;
        }
        if (!check(sources, document.project, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(document);
        return true;
    }
    bool import_sequence(const sequence::Library &library,
        const sources::Library &sources,
        const std::filesystem::path &path,
        sequence::Document &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        qcodex::sequence::Document document;
        if (!sequence::read_import(path, document, operation_failure, stop)) {
            return false;
        }
        if (!check(sources, document.project, operation_failure, stop)) {
            return false;
        }

        qcodex::sequence::Document validation_value;
        if (!library.create(document.name, std::move(document.project), validation_value, operation_failure, stop)) {
            return false;
        }
        operation_output = std::move(validation_value);
        return true;
    }
} // namespace qcodex::application
