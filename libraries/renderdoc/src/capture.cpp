#include <qcodex/renderdoc/capture.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/measurement/scope.hpp>
#include "renderdoc_app.h"
#include <Windows.h>
#include <mutex>
#include <thread>
#include <vector>

namespace qcodex::renderdoc {
    namespace {
        // One arbitration boundary for the process-global SDK, including status snapshots.
        std::mutex process_mutex;
        const void *process_owner = nullptr;
        std::uint64_t next_token = 0;
    }
    struct Capture::Impl {
        // SDK hooks outlive this wrapper. Never unload the DLL during process lifetime.
        HMODULE library = nullptr;
        RENDERDOC_API_1_6_0 *api = nullptr;
        bool armed = false, active = false;
        std::uint64_t token = 0;
        std::uint32_t first_capture = 0;
        void *device = nullptr, *window = nullptr;
        std::thread::id rendering_thread;
        std::string title, failure;
        std::optional<CaptureResult> completed;
        bool fail(std::string code, std::string message, diagnostics::Failure &output) {
            failure = std::move(message);
            output = {std::move(code), failure};
            return false;
        }
        void released() {
            armed = false;
            if (!active && process_owner == this) {
                process_owner = nullptr;
            }
        }
        bool discard(diagnostics::Failure &output) {
            if (active) {
                if (rendering_thread != std::this_thread::get_id()) {
                    return fail("capture_thread", "Active capture belongs to another rendering thread", output);
                }
                const auto discarded = api->DiscardFrameCapture(device, window);
                active = api->IsFrameCapturing() != 0;
                if (!active) {
                    QCODEX_MEASURE_CAPTURE(false);
                }
                released();
                if (!discarded || active) {
                    return fail("capture_discard_failed", "RenderDoc could not discard the active capture", output);
                }
            }
            released();
            return true;
        }
    };
    Capture::Capture() : impl(std::make_unique<Impl>()) {}
    Capture::~Capture() {
        const std::lock_guard lock(process_mutex);
        // The rendering owner must settle an active capture before destroying its device.
        if (!impl->active) {
            impl->released();
        }
    }
    bool Capture::initialize(const std::filesystem::path &installation, diagnostics::Failure &output) {
        const std::lock_guard lock(process_mutex);
        if (impl->api) {
            return impl->fail("already_initialized", "RenderDoc was already initialized", output);
        }
        if (GetModuleHandleW(L"vulkan-1.dll")) {
            return impl->fail(
                "initialization_order", "RenderDoc must be prepared before Vulkan loader initialization", output);
        }
        std::error_code error;
        const auto root = std::filesystem::absolute(installation, error);
        if (error) {
            return impl->fail("io_error", error.message(), output);
        }
        if (!std::filesystem::is_regular_file(root / L"renderdoc.dll", error)) {
            return impl->fail("renderdoc_unavailable", "The selected installation has no capture DLL", output);
        }
        impl->library = LoadLibraryExW((root / L"renderdoc.dll").c_str(),
            nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!impl->library) {
            return impl->fail("renderdoc_unavailable", "Could not load the selected RenderDoc DLL", output);
        }
        const auto get_api = reinterpret_cast<pRENDERDOC_GetAPI>(GetProcAddress(impl->library, "RENDERDOC_GetAPI"));
        if (!get_api || !get_api(eRENDERDOC_API_Version_1_6_0, reinterpret_cast<void **>(&impl->api))) {
            return impl->fail("renderdoc_api", "RenderDoc application API 1.6 is unavailable", output);
        }
        impl->api->SetCaptureKeys(nullptr, 0);
        impl->api->SetFocusToggleKeys(nullptr, 0);
        impl->api->MaskOverlayBits(0, 0);
        impl->api->SetCaptureOptionU32(eRENDERDOC_Option_CaptureCallstacks, 0);
        impl->failure.clear();
        return true;
    }
    bool Capture::available() const {
        return status().available;
    }
    bool Capture::pending() const {
        return status().pending;
    }
    bool Capture::capturing() const {
        return status().capturing;
    }
    CaptureStatus Capture::status() const {
        const std::lock_guard lock(process_mutex);
        return {impl->api != nullptr, impl->armed, impl->active, impl->completed, impl->failure};
    }
    bool Capture::arm(
        const std::filesystem::path &path, std::string title, std::uint64_t &token, diagnostics::Failure &output) {
        const std::lock_guard lock(process_mutex);
        if (!impl->api) {
            return impl->fail("renderdoc_unavailable", "Start with --renderdoc <installation directory>", output);
        }
        if (process_owner || impl->api->IsFrameCapturing()) {
            return impl->fail("capture_busy", "Another capture is pending or active", output);
        }
        std::error_code error;
        const auto base = std::filesystem::absolute(path, error);
        if (error || path.empty() || !std::filesystem::is_directory(base.parent_path(), error)) {
            return impl->fail("invalid_output", "Capture template requires an existing parent directory", output);
        }
        std::filesystem::directory_iterator entries(base.parent_path(), error), end;
        if (error) {
            return impl->fail("io_error", error.message(), output);
        }
        for (; entries != end; entries.increment(error)) {
            if (error) {
                return impl->fail("io_error", error.message(), output);
            }
            const auto &entry = *entries;
            if (entry.path().extension() == L".rdc" &&
                entry.path().filename().wstring().starts_with(base.filename().wstring())) {
                return impl->fail("output_exists", "The capture template already has capture output", output);
            }
        }
        if (error) {
            return impl->fail("io_error", error.message(), output);
        }
        std::string encoded_path;
        if (!io::encode_path(base, encoded_path, output)) {
            impl->failure = localization::render(output.message, "en");
            return false;
        }
        if (title.find('\0') != std::string::npos || encoded_path.find('\0') != std::string::npos) {
            return impl->fail("invalid_capture", "Capture path and title must not contain NUL", output);
        }
        impl->title = std::move(title);
        impl->first_capture = impl->api->GetNumCaptures();
        impl->api->SetCaptureFilePathTemplate(encoded_path.c_str());
        impl->failure.clear();
        impl->armed = true;
        process_owner = impl.get();
        token = impl->token = ++next_token;
        return true;
    }
    bool Capture::begin(std::uint64_t token, VkInstance instance, void *window, diagnostics::Failure &output) {
        const std::lock_guard lock(process_mutex);
        if (token != impl->token || !impl->armed || process_owner != impl.get()) {
            return impl->fail("capture_not_armed", "This request does not own an armed capture", output);
        }
        if (!instance || impl->api->IsFrameCapturing()) {
            impl->released();
            return impl->fail(
                "capture_busy", "The selected instance is absent or another SDK capture is active", output);
        }
        impl->device = RENDERDOC_DEVICEPOINTER_FROM_VKINSTANCE(instance);
        impl->window = window;
        impl->rendering_thread = std::this_thread::get_id();
        impl->armed = false;
        impl->api->StartFrameCapture(impl->device, impl->window);
        impl->active = impl->api->IsFrameCapturing() != 0;
        if (!impl->active) {
            impl->released();
            return impl->fail("capture_layer_inactive", "The selected Vulkan instance is not capture-enabled", output);
        }
        impl->api->SetCaptureTitle(impl->title.c_str());
        QCODEX_MEASURE_CAPTURE(true);
        return true;
    }
    bool Capture::end(std::uint64_t token, CaptureResult &result, diagnostics::Failure &output) {
        const std::lock_guard lock(process_mutex);
        if (token != impl->token || !impl->active || impl->rendering_thread != std::this_thread::get_id()) {
            return impl->fail("capture_not_active", "This thread/request does not own an active capture", output);
        }
        const auto ended = impl->api->EndFrameCapture(impl->device, impl->window);
        impl->active = impl->api->IsFrameCapturing() != 0;
        if (!impl->active) {
            QCODEX_MEASURE_CAPTURE(false);
        }
        if (impl->active) {
            if (!impl->discard(output)) {
                return false;
            }
        }
        impl->released();
        if (!ended) {
            return impl->fail("capture_failed", "RenderDoc could not complete the frame capture", output);
        }
        if (impl->api->GetNumCaptures() <= impl->first_capture) {
            return impl->fail("capture_failed", "No capture artifact was produced", output);
        }
        std::uint32_t length = 0;
        std::uint64_t timestamp = 0;
        if (!impl->api->GetCapture(impl->first_capture, nullptr, &length, &timestamp) || !length) {
            return impl->fail("capture_failed", "Could not obtain the generated capture path", output);
        }
        std::vector<char> path(length + 1, 0);
        if (!impl->api->GetCapture(impl->first_capture, path.data(), &length, &timestamp)) {
            return impl->fail("capture_failed", "Could not read the generated capture path", output);
        }
        impl->completed = CaptureResult{path.data(), timestamp, {}};
        result = *impl->completed;
        impl->failure.clear();
        return true;
    }
    bool Capture::cancel(std::uint64_t token, diagnostics::Failure &output) {
        const std::lock_guard lock(process_mutex);
        if (token != impl->token || process_owner != impl.get()) {
            return true;
        }
        return impl->discard(output);
    }
    bool Capture::cancel_pending(std::uint64_t token) {
        const std::lock_guard lock(process_mutex);
        if (token != impl->token || process_owner != impl.get() || !impl->armed) {
            return false;
        }
        impl->released();
        return true;
    }
    void Capture::annotate(const CaptureResult &result, std::string notes) {
        const std::lock_guard lock(process_mutex);
        if (impl->api) {
            impl->api->SetCaptureFileComments(result.path.c_str(), notes.c_str());
            if (impl->completed && impl->completed->path == result.path) {
                impl->completed->notes = std::move(notes);
            }
        }
    }
}
