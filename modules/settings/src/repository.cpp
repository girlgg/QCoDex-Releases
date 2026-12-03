#include <qcodex/io/file_lock.hpp>
#include <qcodex/settings/repository.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/error.hpp>
#include "storage.hpp"
namespace qcodex::settings {
    bool Repository::open(const std::filesystem::path &root, diagnostics::Failure &failure) {
        std::error_code error;
        auto absolute = std::filesystem::absolute(root, error).lexically_normal();
        if (error) {
            failure = {"configuration_io_error", io::error_message(error)};
            return false;
        }
        Snapshot initial;
        if (!storage::read(absolute, initial, failure, storage::LoadGroup::common)) {
            return false;
        }
        configuration_root = std::move(absolute);
        initial_settings = std::move(initial);
        desktop_loaded = false;
        shaders_loaded = false;
        return true;
    }
    bool Repository::load_desktop(diagnostics::Failure &failure) {
        if (desktop_loaded) {
            return true;
        }
        if (!storage::read(configuration_root, initial_settings, failure, storage::LoadGroup::desktop)) {
            return false;
        }
        desktop_loaded = true;
        return true;
    }
    bool Repository::load_shaders(diagnostics::Failure &failure) {
        if (shaders_loaded) {
            return true;
        }
        if (!storage::read(configuration_root, initial_settings, failure, storage::LoadGroup::shaders)) {
            return false;
        }
        shaders_loaded = true;
        return true;
    }
    bool Repository::save(const Section &section, diagnostics::Failure &failure, std::stop_token stop) const {
        storage::EncodedSection document;
        if (!storage::encode(section, document, failure)) {
            return false;
        }
        std::error_code error;
        std::filesystem::create_directories(configuration_root, error);
        if (error) {
            failure = {"configuration_io_error", io::error_message(error)};
            return false;
        }
        io::FileLock acquired_value;
        if (!io::FileLock::acquire(configuration_root / (document.name + ".lock"), acquired_value, failure, stop)) {
            return false;
        }
        auto lock = std::move(acquired_value);
        return io::publish_atomically(
            configuration_root / (document.name + ".json"), std::as_bytes(std::span(document.text)), failure, stop);
    }
} // namespace qcodex::settings
