#include <qcodex/localization/message.hpp>
#include <qcodex/application/audit.hpp>
namespace qcodex::application {
    bool read_performance_input(
        const std::filesystem::path &path, PerformanceInput &output, diagnostics::Failure &failure) {
        PerformanceInput result;
        io::ReadOnlyFile opened_value;
        if (!io::ReadOnlyFile::open(path, opened_value, failure)) {
            return false;
        }
        result.file = std::make_unique<io::ReadOnlyFile>(std::move(opened_value));
        const auto size = result.file->opened_observation().size;
        if (size > 4 * 1024 * 1024) {
            failure = {
                "resource_limit", localization::message("message.performance-input.performance_settings_exceed_4_mib")};
            return false;
        }
        std::vector<std::byte> bytes_value;
        if (!result.file->read_bytes(0, std::size_t(size), bytes_value, failure)) {
            return false;
        }
        result.text.assign(reinterpret_cast<const char *>(bytes_value.data()), bytes_value.size());
        if (!result.file->verify(failure)) {
            return false;
        }
        if (!preview::performance_compilation_settings(result.text, result.compilation, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
} // namespace qcodex::application
