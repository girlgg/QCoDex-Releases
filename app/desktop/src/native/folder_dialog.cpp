#include "folder_dialog.hpp"
#include <qcodex/io/path.hpp>
#include <SDL3/SDL.h>
#include <imgui.h>

namespace qcodex::desktop {
    std::shared_ptr<FolderDialog> FolderDialog::open() {
        return open(nullptr, nullptr);
    }

    std::shared_ptr<FolderDialog> FolderDialog::open_zip() {
        return open("ZIP", "zip");
    }

    std::shared_ptr<FolderDialog> FolderDialog::open_sequence() {
        return open("QCoDex", "qcanim");
    }

    std::shared_ptr<FolderDialog> FolderDialog::open_hdr() {
        return open("Radiance HDR", "hdr");
    }

    std::shared_ptr<FolderDialog> FolderDialog::open_python() {
        return open("Python", "py");
    }

    std::shared_ptr<FolderDialog> FolderDialog::model_configuration(bool save) {
        return open("QCoDex", "qcmodels", save);
    }

    std::shared_ptr<FolderDialog> FolderDialog::open(const char *label, const char *extension, bool save) {
        const auto *view = ImGui::GetWindowViewport();
        const auto id = static_cast<SDL_WindowID>(reinterpret_cast<std::uintptr_t>(view->PlatformHandle));
        auto result = std::make_shared<FolderDialog>();
        auto *window = SDL_GetWindowFromID(id);
        auto *request = new std::shared_ptr<FolderDialog>(result);
        const auto complete = [](void *data, const char *const *paths, int) {
            std::unique_ptr<std::shared_ptr<FolderDialog>> result(static_cast<std::shared_ptr<FolderDialog> *>(data));
            auto &choice = **result;
            const std::lock_guard lock(choice.mutex);
            if (!paths) {
                choice.failure = {"path_dialog", SDL_GetError()};
            } else if (paths[0]) {
                choice.path = paths[0];
            }
            choice.finished = true;
        };
        if (extension) {
            result->filter = {label, extension};
            if (save) {
                SDL_ShowSaveFileDialog(complete, request, window, &result->filter, 1, nullptr);
            } else {
                SDL_ShowOpenFileDialog(complete, request, window, &result->filter, 1, nullptr, false);
            }
        } else {
            SDL_ShowOpenFolderDialog(complete, request, window, nullptr, false);
        }
        return result;
    }

    bool FolderDialog::take(std::filesystem::path &output, diagnostics::Failure &error) {
        const std::lock_guard lock(mutex);
        if (!finished) {
            return false;
        }
        if (!failure.code.empty()) {
            error = failure;
        } else if (!path.empty()) {
            io::decode_path(path, output, error);
        }
        return true;
    }
}
