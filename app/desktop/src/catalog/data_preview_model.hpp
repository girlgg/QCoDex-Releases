#pragma once

#include <QAbstractTableModel>
#include <QPoint>
#include <QString>
#include <qcodex/asset/data.hpp>
#include <qcodex/asset/source.hpp>
#include <set>

namespace qcodex::desktop {
    /** @brief 以虚拟表格展示不可变资产快照，按需展开树节点或进入嵌套表。 */
    class DataPreviewModel final : public QAbstractTableModel {
        Q_OBJECT
        Q_PROPERTY(QString title READ title NOTIFY viewChanged)
        Q_PROPERTY(QVariantList breadcrumbs READ breadcrumbs NOTIFY viewChanged)
        Q_PROPERTY(QString sourceLabel READ source_label NOTIFY viewChanged)
        Q_PROPERTY(bool available READ available NOTIFY viewChanged)
        Q_PROPERTY(bool canBack READ can_back NOTIFY viewChanged)
        Q_PROPERTY(bool tabular READ tabular NOTIFY viewChanged)
        Q_PROPERTY(bool directNavigation READ direct_navigation NOTIFY viewChanged)
        Q_PROPERTY(QVariantList presentations READ presentations NOTIFY viewChanged)
        Q_PROPERTY(int presentation READ presentation NOTIFY viewChanged)

    public:
        explicit DataPreviewModel(QObject *parent = nullptr);
        /// @brief 在 GUI 线程接收已核验的来源所有权。
        void show(std::shared_ptr<const asset::SourceRecord>, QString title = {});
        QString title() const;
        /// @brief 当前视图的导航路径，树内节点携带可定位的父级视图行号。
        QVariantList breadcrumbs() const;
        QString source_label() const;
        bool available() const;
        bool can_back() const;
        /// @brief 当前原始资产视图是否采用单击跳转和仅标量详情。
        bool direct_navigation() const;
        /// @brief 当前原生结构可用的成员、布局和辅助视图。
        QVariantList presentations() const;
        int presentation() const;
        bool tabular() const {
            return table() || array();
        }
        int rowCount(const QModelIndex &parent = {}) const override;
        int columnCount(const QModelIndex &parent = {}) const override;
        QVariant data(const QModelIndex &, int role) const override;
        QVariant headerData(int, Qt::Orientation, int role) const override;
        QHash<int, QByteArray> roleNames() const override;

        /// @brief 展开结构或打开已绑定的源内、源外目标。
        Q_INVOKABLE void activate(int row, int column);
        /// @brief 切换同一结构内的展示内容，保持当前来源与祖先。
        Q_INVOKABLE void selectPresentation(int selection);
        Q_INVOKABLE void back();
        /// @brief 返回路径中的祖先视图；anchor_row 非负时定位到该视图的树节点。
        Q_INVOKABLE void goToAncestor(int level, int anchor_row = -1);
        Q_INVOKABLE void copyValue(int row, int column) const;
        /// @brief 复制详情当前显示的文本，保留其中的换行与字节分组。
        Q_INVOKABLE void copyDetailText(const QString &text) const;
        /// @brief 返回选中字段的原生名称和从资产根开始的路径，表格路径包含从 0 起算的行索引。
        Q_INVOKABLE QVariantMap fieldLocation(int row, int column) const;
        Q_INVOKABLE QPoint findNext(const QString &text, int row, int column) const;
        Q_INVOKABLE QString selectionText(int row, int column) const;
        /// @brief 将所选值的原始序列化字节按存储顺序逐字节格式化。
        /// @param[in] radix 进制，允许 2、10 或 16。
        /// @param[in] page 源字节页码，从 0 开始。
        /// @return 文本及源字节页数。页数为 0 表示没有可显示的源字节。
        Q_INVOKABLE QVariantMap valueInBase(int row, int column, int radix, int page) const;
        Q_INVOKABLE bool canActivate(int row, int column) const;
        /// @brief 判断单元格能否打开底部值详情。
        Q_INVOKABLE bool canInspect(int row, int column) const;

    signals:
        void viewChanged();
        /// @brief 子视图切换前报告父级，用于保存当前滚动及选中项。
        void viewAboutToEnter(int parent_level);
        /// @brief 祖先视图已重建。reveal 为真时应定位到报告的单元格。
        void ancestorOpened(int level, const QPoint &cell, bool reveal);
        /// @brief 源内链接进入目标表后，选中并定位到解析出的表格单元。
        void linkedCellOpened(const QPoint &cell);
        /// @brief 源租约核验后请求预览字段绑定的完整资产发生项。
        void referencedAssetRequested(const qcodex::asset::AssetRef &asset);
        /// @brief 切换原始资产时重置当前视图的导航状态。
        void sourceChanged();
        /// @brief 按需读取当前资产的字段失败。
        void fieldReadFailed(const QString &reason);

    private:
        enum Presentation {
            members,
            bytes,
            related
        };
        struct FieldRow {
            QString name;
            const asset::DataValue *value = nullptr;
            int depth = 0;
            int parent_row = -1;
        };
        struct NavigationEntry {
            const asset::DataValue *value;
            QString title;
            QString path;
            QString destination;
            std::vector<std::pair<QString, int>> inline_nodes;
            QPoint origin;
            int array_row = -1;
            const asset::DataValue *link_owner = nullptr;
            std::shared_ptr<const asset::DataValue> loaded = {};
            Presentation presentation = members;
        };
        void rebuild();
        void select_initial_presentation();
        bool native_structure() const;
        bool shown_in(const asset::DataField &, Presentation) const;
        void append(const asset::DataValue &, int depth, int parent_row);
        QString field_path(int row, int column) const;
        const asset::DataValue *value_at(int row, int column) const;
        const asset::DataTable *table() const;
        const asset::DataValue::Array *array() const;
        std::vector<QString> array_columns;
        const asset::DataValue *local_link_owner(int row) const;
        std::shared_ptr<const asset::SourceRecord> source;
        asset::DataValue record_fields;
        QString asset_title, table_title, current_path;
        std::vector<NavigationEntry> navigation;
        const asset::DataValue *current = nullptr;
        Presentation current_presentation = members;
        std::vector<FieldRow> fields;
        std::set<const asset::DataValue *> expanded;
    };
}
