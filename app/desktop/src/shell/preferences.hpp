#pragma once
#include "localization/message.hpp"
#include <qcodex/settings/repository.hpp>
#include <QObject>
#include <QVariantMap>
#include <QUrl>

namespace qcodex::desktop {
    /// @brief GUI 线程统一拥有 desktop.json 的窗口、主题和来源历史，合并更新后原子保存。
    class Preferences final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QVariantMap initial READ initial CONSTANT)
        Q_PROPERTY(QUrl browseDirectory READ browse_directory NOTIFY historyChanged)
        Q_PROPERTY(QVariant error READ error NOTIFY errorChanged)
        Q_PROPERTY(bool exportHighestTextures READ export_highest_textures WRITE set_export_highest_textures
            NOTIFY exportTextureQualityChanged)
    public:
        explicit Preferences(settings::Repository &repository, QObject *parent = nullptr);
        QVariantMap initial() const {
            return initial_settings;
        }
        UiText error() const {
            return error_text;
        }
        /// @brief GUI 线程统一维护窗口与来源历史；失败保留内存值并允许重试保存。
        void remember_source(const std::string &, const std::filesystem::path &);
        /// @brief 只在文件夹选择操作成功后更新浏览位置，不改变成功来源。
        void remember_browse(const std::filesystem::path &);
        void forget_source(const std::string &);
        const std::string &last_source_id() const {
            return current.last_source_id;
        }
        /// @brief 上次成功激活的已登记根；旧配置没有该字段时返回空路径。
        std::filesystem::path last_source_path() const;
        QUrl browse_directory() const;
        bool export_highest_textures() const {
            return current.export_highest_textures;
        }
        void set_export_highest_textures(bool);
        Q_INVOKABLE bool retry();
        Q_INVOKABLE bool save(const QVariantMap &value);
    signals:
        void errorChanged();
        void historyChanged();
        void exportTextureQualityChanged();

    private:
        settings::Repository &repository;
        settings::DesktopOptions current;
        QVariantMap initial_settings;
        UiText error_text;
    };
}
