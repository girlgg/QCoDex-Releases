#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/preview/image_loading.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QObject>
#include <qcodex/application/notification.hpp>
#include <deque>
#include <functional>
#include <set>

namespace qcodex::preview {
    class Service;
}
namespace qcodex::desktop {
    using ImageUpgradeResult = preview::MaterialImageResult;
    using ImageUpgradePatch = preview::MaterialImagePatch;
    /** @brief 文档外的有界图像读取窗口；只更新整轮拥有者提供的通知。
     * @note 取消保留在途读取至提供方结清，不解释几何或材质规则，不结算整轮通知。
     */
    class ImageUpgradeLoader final : public QObject {
    public:
        using Progress = std::function<void(std::size_t, std::size_t)>;
        using Completion = std::function<void(ImageUpgradePatch)>;
        ImageUpgradeLoader(const preview::Service &, QObject *parent = nullptr);
        ~ImageUpgradeLoader() override;
        /** @brief 启动一个窗口，settled / total 为整轮已结清数与固定总量。
         * @note 通知由调用者持有并在全部准备、上传和发布结束后结算。
         * @return 无候选返回零，否则返回可取消的窗口身份。
         */
        std::uint64_t start(source::SourceContext,
            asset::AssetRef,
            std::shared_ptr<const asset::SourceReceipt>,
            std::shared_ptr<const asset::AppearanceData>,
            std::shared_ptr<application::Notification>,
            std::size_t settled,
            std::size_t total,
            Progress,
            Completion,
            const std::set<std::uint32_t> &skip = {},
            std::vector<preview::MaterialMipTarget> targets = {});
        void cancel(std::uint64_t);
        void set_concurrency(std::uint32_t);

    private:
        struct Batch;
        const preview::Service &service;

        std::deque<std::shared_ptr<Batch>> batches;
        std::vector<jobs::TaskHandle> tasks;
        std::size_t concurrency = 4;
    };
}
