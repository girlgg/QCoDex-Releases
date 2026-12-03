#include "localization/message.hpp"
#include "source_navigation.hpp"
#include "games/library_controller.hpp"
#include "catalog/catalog_controller.hpp"
#include "preview/installation_identity.hpp"
#include <utility>

namespace qcodex::desktop {
    SourceNavigation::SourceNavigation(LibraryController &library, CatalogController &catalog, QObject *parent)
        : QObject(parent), library(library), catalog(catalog) {
        connect(&this->library, &LibraryController::changed, this, &SourceNavigation::pump);
    }
    void SourceNavigation::choose(int kind) {
        cancel();
        this->catalog.choose_kind(kind);
    }
    void SourceNavigation::locate(
        const QString &registration, const QString &asset, const source::FormatIdentity &identity) {
        if (registration.isEmpty() || asset.isEmpty()) {
            return;
        }
        this->catalog.cancel_navigation();
        pending = Request{registration, asset, identity};
        this->catalog.request_browser();
        pump();
    }
    void SourceNavigation::cancel() {
        const bool owned = !selecting.isEmpty() && this->library.busy();
        pending.reset();
        selecting.clear();
        this->catalog.cancel_navigation();
        if (owned) {
            this->library.cancel();
        }
    }
    void SourceNavigation::fail(UiText value) {
        pending.reset();
        selecting.clear();
        this->catalog.navigation_failed(std::move(value));
    }
    void SourceNavigation::pump() {
        if (!pending || this->library.busy()) {
            return;
        }
        const auto finished = std::exchange(selecting, {});
        const auto &active = this->library.active();
        if (!finished.isEmpty() && finished == pending->registration &&
            (!active || QString::fromStdString(active->id) != finished)) {
            fail(qcodex::desktop::ui_message("message.source-navigation.could_not_locate", {this->library.message()}));
            return;
        }
        if (active && QString::fromStdString(active->id) == pending->registration) {
            if (active->installation.identity != pending->identity) {
                fail(qcodex::desktop::ui_message(
                    "message.source-navigation.could_not_locate_the_reference_s_game_build_differs_from_the_current_registration"));
                return;
            }
            if (this->catalog.installation() &&
                same_preview_installation(*this->catalog.installation(), active->installation)) {
                const auto asset = pending->asset;
                pending.reset();
                this->catalog.locate_asset(asset);
                return;
            }
            if (!finished.isEmpty() && finished == pending->registration) {
                fail(qcodex::desktop::ui_message(
                    "message.source-navigation.could_not_locate_the_registered_installation_is_not_active"));
                return;
            }
        }
        selecting = pending->registration;
        this->library.choose(selecting);
        if (pending && !this->library.busy()) {
            fail(qcodex::desktop::ui_message(
                "message.source-navigation.could_not_locate_the_game_selection_request_did_not_start"));
        }
    }
}
