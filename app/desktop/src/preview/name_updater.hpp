#pragma once
#include "localization/message.hpp"
#include <qcodex/preview/service.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QTimer>
#include <QString>
#include <QVariantMap>
#include <functional>
#include <algorithm>

namespace qcodex::desktop {
    struct PreviewLabel {
        asset::LabelTarget target;
        std::optional<QString> value;
    };
    struct PreviewLabelSource {
        QString name;
        std::vector<PreviewLabel> labels;
        /// @brief 提供给 QML 按有效语言选择的独立标题证据。
        QVariantMap display_names;
        const PreviewLabel *find(asset::LabelTarget target) const {
            const auto found = std::ranges::lower_bound(labels, target, {}, &PreviewLabel::target);
            return found != labels.end() && found->target == target ? &*found : nullptr;
        }
    };
    struct PreviewNames {
        std::shared_ptr<const preview::NameView> source;
        std::vector<PreviewLabelSource> sources;
    };
    class NameUpdater final {
    public:
        using Completion = std::function<void(std::shared_ptr<const PreviewNames>, UiText)>;
        NameUpdater(const preview::Service &, jobs::Executor &, QObject *, Completion);
        ~NameUpdater();
        void set_origin(source::SourceContext, preview::Source);
        void refresh();
        void cancel();
        void clear();
        void shutdown();

    private:
        void poll();
        const preview::Service &service;
        jobs::Executor &executor;
        Completion completion;
        QTimer timer;
        jobs::TaskHandle task;
        std::optional<source::SourceContext> installation;
        std::optional<preview::Source> source;
        std::shared_ptr<std::shared_ptr<const PreviewNames>> result;
        std::uint64_t epoch = 0, running_epoch = 0;
        bool pending = false;
    };
}
