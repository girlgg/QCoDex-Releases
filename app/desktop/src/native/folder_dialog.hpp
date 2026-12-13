#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <SDL3/SDL_dialog.h>
#include <filesystem>
#include <memory>
#include <mutex>

namespace qcodex::desktop {
    /** @brief 由 SDL 线程交还的原生目录选择；拥有结果直至桌面线程消费。 */
    class FolderDialog final {
    public:
        static std::shared_ptr<FolderDialog> open();
        /** @brief 选择一个便携更新 ZIP。 */
        static std::shared_ptr<FolderDialog> open_zip();
        static std::shared_ptr<FolderDialog> open_sequence();
        static std::shared_ptr<FolderDialog> open_python();
        /// @brief 选择 Radiance HDR 环境。
        static std::shared_ptr<FolderDialog> open_hdr();
        static std::shared_ptr<FolderDialog> model_configuration(bool save);
        /** @brief 返回是否已结束；取消时路径为空且无失败。 */
        bool take(std::filesystem::path &, diagnostics::Failure &);

    private:
        static std::shared_ptr<FolderDialog> open(const char *label, const char *extension, bool save = false);
        std::mutex mutex;
        std::string path;
        SDL_DialogFileFilter filter{};
        diagnostics::Failure failure;
        bool finished = false;
    };
}
