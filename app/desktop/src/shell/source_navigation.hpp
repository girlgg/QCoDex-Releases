#pragma once
#include "localization/message.hpp"
#include <qcodex/source/context.hpp>
#include <QObject>
#include <optional>

namespace qcodex::desktop {
    class LibraryController;
    class CatalogController;
    class SourceNavigation final : public QObject {
        Q_OBJECT
    public:
        SourceNavigation(LibraryController &, CatalogController &, QObject *parent = nullptr);
        void choose(int kind);
        void locate(const QString &registration, const QString &asset, const source::FormatIdentity &);
        Q_INVOKABLE void cancel();

    private:
        struct Request {
            QString registration, asset;
            source::FormatIdentity identity;
        };
        void pump();
        void fail(UiText);
        LibraryController &library;
        CatalogController &catalog;
        std::optional<Request> pending;
        QString selecting;
    };
}
