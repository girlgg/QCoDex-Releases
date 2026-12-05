#pragma once
#include "localization/message.hpp"
#include "reference_graph.hpp"
#include "tasks/transfer_tasks.hpp"
#include <qcodex/catalog/service.hpp>
#include <functional>

namespace qcodex::desktop {
    class ReferenceController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(int depth READ depth NOTIFY limitsChanged)
        Q_PROPERTY(int maxNodes READ max_nodes NOTIFY limitsChanged)
        Q_PROPERTY(bool opened READ opened NOTIFY changed)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(QVariant title READ title NOTIFY changed)
        Q_PROPERTY(QVariant status READ status NOTIFY changed)
        Q_PROPERTY(QVariant error READ error NOTIFY changed)
        Q_PROPERTY(QString selectedId READ selected_id NOTIFY selectionChanged)
        Q_PROPERTY(QVariant details READ details NOTIFY selectionChanged)
        Q_PROPERTY(bool selectedResolvable READ selected_resolvable NOTIFY selectionChanged)
        Q_PROPERTY(bool canBack READ can_back NOTIFY changed)
        Q_PROPERTY(QAbstractItemModel *nodes READ nodes CONSTANT)
        Q_PROPERTY(QString linkPath READ link_path NOTIFY layoutChanged)
        Q_PROPERTY(double graphWidth READ graph_width NOTIFY layoutChanged)
        Q_PROPERTY(double graphHeight READ graph_height NOTIFY layoutChanged)
        Q_PROPERTY(double rootX READ root_x NOTIFY layoutChanged)
        Q_PROPERTY(double rootY READ root_y NOTIFY layoutChanged)
    public:
        using Preview = std::function<void(const catalog::CatalogEntry &)>;
        ReferenceController(const catalog::Service &, jobs::Executor &, Preview, QObject *parent = nullptr);
        ~ReferenceController() override;
        void set_installation(std::optional<source::SourceContext>);
        void open(const asset::AssetRef &);
        /// @brief 在后台复核已绑定的资产发生项，再进入普通预览入口。
        void preview_asset(const asset::AssetRef &);
        void suspend();
        void resume();
        int depth() const {
            return static_cast<int>(traversal_depth);
        }
        int max_nodes() const {
            return static_cast<int>(node_limit);
        }
        Q_INVOKABLE void setLimits(int depth, int maxNodes);
        bool opened() const {
            return is_open;
        }
        bool busy() const {
            return is_busy;
        }
        bool can_back() const {
            return !history.empty();
        }
        UiText title() const;
        UiText status() const {
            return status_text;
        }
        UiText error() const {
            return error_text;
        }
        QString selected_id() const;
        UiText details() const;
        bool selected_resolvable() const;
        QAbstractItemModel *nodes() {
            return &node_rows;
        }
        QString link_path() const {
            return view ? view->path : QString{};
        }
        double graph_width() const {
            return view ? view->width : 0;
        }
        double graph_height() const {
            return view ? view->height : 0;
        }
        double root_x() const {
            return view ? view->root_x : 0;
        }
        double root_y() const {
            return view ? view->root_y : 0;
        }
        Q_INVOKABLE void selectNode(int row);
        Q_INVOKABLE void recenter(int row = -1);
        Q_INVOKABLE void back();
        Q_INVOKABLE void refresh(int depth, int maxNodes);
        Q_INVOKABLE void previewSelected();
        Q_INVOKABLE void cancel();
        Q_INVOKABLE void close();
    signals:
        void changed();
        void selectionChanged();
        void layoutChanged();
        void limitsChanged();

    private:
        struct Work;
        struct Result;
        const ReferenceRow *selected() const;
        void query(std::string);
        void enqueue(std::unique_ptr<Work>);
        void advance();
        void clear_pending();
        void cancel_epoch(std::uint64_t);
        const catalog::Service &service;
        jobs::Executor &executor;

        Preview preview;
        ReferenceNodes node_rows;
        jobs::Subscription terminal;
        bool result_ready = false;
        jobs::TaskHandle task;
        std::unique_ptr<Work> pending, active;
        std::shared_ptr<Result> result;
        std::optional<source::SourceContext> installation;
        std::shared_ptr<const ReferenceView> view;
        std::vector<std::string> history;
        std::string root;
        std::uint64_t epoch = 0;
        int selected_index = -1;
        std::uint32_t traversal_depth = 1, node_limit = 150;
        bool is_open = false, is_busy = false, closing = false;
        UiText status_text, error_text;
    };
}
