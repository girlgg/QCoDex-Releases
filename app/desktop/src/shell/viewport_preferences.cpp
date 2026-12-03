#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "viewport_preferences.hpp"
#include "rendering/viewport_lighting.hpp"
#include <algorithm>

namespace qcodex::desktop {
    ViewportPreferences::ViewportPreferences(
        settings::Repository &repository, jobs::Executor &executor, QObject *parent)
        : QObject(parent), current(repository.initial().lighting), persistence(repository,
                                                                       executor,
                                                                       [this] {
                                                                           return current;
                                                                       }),
          rendering_options(repository.initial().rendering), rendering_persistence(repository, executor, [this] {
              return rendering_options;
          }) {
        connect(&rendering_persistence, &ConfigurationSave::stateChanged, this, [this] {
            error_text = rendering_persistence.error();
            emit errorChanged();
        });
        connect(&persistence, &ConfigurationSave::stateChanged, this, [this] {
            error_text = persistence.error();
            emit errorChanged();
        });
    }
    ViewportPreferences::~ViewportPreferences() {
        flush();
    }
    void ViewportPreferences::set_denoise_enabled(bool value) {
        if (value == rendering_options.enabled) {
            return;
        }
        rendering_options.enabled = value;
        rendering_persistence.changed();
        emit renderingChanged();
    }
    void ViewportPreferences::set_denoiser(const QString &value) {
        if (value != QStringLiteral("oidn") && value != QStringLiteral("optix")) {
            return;
        }
        const auto kind = value == QStringLiteral("optix") ? render::DenoiserKind::optix : render::DenoiserKind::oidn;
        if (kind == rendering_options.kind) {
            return;
        }
        rendering_options.kind = kind;
        rendering_persistence.changed();
        emit renderingChanged();
    }
    void ViewportPreferences::set_view(const settings::LightingConfiguration &view) {
        if (view == current.configuration) {
            return;
        }
        current.configuration = view;
        changed();
    }
    void ViewportPreferences::set_lighting_open(bool value) {
        if (lighting_open() == value) {
            return;
        }
        current.panel.open = value;
        changed();
        emit panelChanged();
    }
    void ViewportPreferences::changed() {
        persistence.changed();
    }
    void ViewportPreferences::retry() {
        persistence.retry();
        rendering_persistence.retry();
    }
    bool ViewportPreferences::flush() {
        const bool lighting = persistence.flush();
        const bool rendering = rendering_persistence.flush();
        return lighting && rendering;
    }
}
