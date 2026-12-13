#include "settings_pane.hpp"
#include "catalog_pane.hpp"
#include "dictionary_pane.hpp"
#include "widgets.hpp"
#include <qcodex/application/download_configuration.hpp>
#include <qcodex/http/http.hpp>
#include <qcodex/localization/catalog.hpp>
#include <misc/cpp/imgui_stdlib.h>
#include <algorithm>
#include <chrono>

namespace qcodex::desktop {
    namespace {
        struct Category {
            SettingsPage page;
            ui::Icon icon;
            std::string_view label;
        };
        constexpr Category categories[]{
            {SettingsPage::library, ui::Icon::game, "ui.GameLibraryPane.game_folders"},
            {SettingsPage::downloads, ui::Icon::download, "ui.DownloadSettingsPane.downloads"},
            {SettingsPage::dictionary, ui::Icon::names, "ui.Main.name_dictionary_2"},
            {SettingsPage::language, ui::Icon::settings, "localization.settings_title"},
            {SettingsPage::rendering, ui::Icon::settings, "ui.render.settings"},
        };
        constexpr std::array proxy_modes{"system", "direct", "manual"};
        constexpr std::array proxy_labels{"ui.DownloadSettingsPane.system_proxy",
            "ui.DownloadSettingsPane.direct",
            "ui.DownloadSettingsPane.manual_proxy"};

        void show_failure(const diagnostics::Failure &failure, std::string_view language) {
            if (!failure.code.empty()) {
                ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
            }
        }
    }

    SettingsPane::SettingsPane(const settings::Repository &repository,
        jobs::Executor &jobs,
        CatalogPane &catalog,
        DictionaryPane &dictionary,
        const settings::LocalizationOptions &localization_options,
        const diagnostics::Failure &language_failure,
        std::function<void(const std::string &)> select_language)
        : repository(repository), catalog(catalog), dictionary(dictionary), localization_options(localization_options),
          language_failure(language_failure), select_language(std::move(select_language)),
          requests(jobs, jobs::Lane::io), downloads(repository.initial().downloads), proxy_draft(downloads),
          rendering(repository.initial().rendering) {}

    void SettingsPane::show(SettingsPage next) {
        page = next;
    }

    void SettingsPane::draw(std::string_view language) {
        const float scale = ImGui::GetFontSize() / ui::body_size;
        ImGui::Dummy({0.0F, 8.0F * scale});
        const auto area = ImGui::GetContentRegionAvail();
        const float gap = 24.0F * scale;
        float nav_width = 144.0F * scale;
        std::array<std::string, std::size(categories)> labels;
        for (std::size_t i = 0; i < labels.size(); ++i) {
            labels[i] = localization::translate(categories[i].label, language);
            nav_width = std::max(nav_width, ImGui::CalcTextSize(labels[i].c_str()).x + 48.0F * scale);
        }
        nav_width = std::clamp(nav_width, 48.0F * scale, std::max(48.0F * scale, area.x * 0.45F));
        const auto start = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine({start.x + nav_width + gap / 2.0F, start.y},
            {start.x + nav_width + gap / 2.0F, start.y + area.y},
            ImGui::GetColorU32(ImGuiCol_Border));
        if (ImGui::BeginChild("##settings-navigation", {nav_width, 0.0F}, 0, ImGuiWindowFlags_NoBackground)) {
            for (std::size_t i = 0; i < labels.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                const auto &category = categories[i];
                if (ui::navigation_item("##category", category.icon, labels[i].c_str(), page == category.page)) {
                    page = category.page;
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        ImGui::SameLine(0.0F, gap);
        ImGui::PushID(static_cast<int>(page));
        std::optional<std::string> next_language;
        if (ImGui::BeginChild("##settings-content", {0.0F, 0.0F}, 0, ImGuiWindowFlags_NoBackground)) {
            switch (page) {
            case SettingsPage::library:
                catalog.draw_library();
                break;
            case SettingsPage::downloads:
                draw_downloads(language);
                break;
            case SettingsPage::dictionary:
                dictionary.draw();
                break;
            case SettingsPage::language:
                next_language = draw_language(language);
                break;
            case SettingsPage::rendering:
                draw_rendering(language);
                break;
            }
        }
        ImGui::EndChild();
        ImGui::PopID();
        if (next_language) {
            select_language(*next_language);
        }
    }

    bool SettingsPane::save_pending(diagnostics::Failure &failure) {
        if (!downloads_pending) {
            return true;
        }
        if (!repository.save(downloads, failure)) {
            return false;
        }
        downloads_pending = false;
        return true;
    }

    bool SettingsPane::apply_downloads(const settings::DownloadOptions &next) {
        auto network = http::HttpModule::Get().GetConfiguration();
        application::apply_download_configuration(next, network);
        if (!http::HttpModule::Get().Configure(network, download_failure)) {
            return false;
        }
        downloads = next;
        downloads_pending = true;
        download_failure = {};
        save_pending(download_failure);
        return true;
    }

    bool SettingsPane::proxy_dirty() const {
        return proxy_draft.proxy_mode != downloads.proxy_mode || proxy_draft.proxy_address != downloads.proxy_address;
    }

    void SettingsPane::test_connection() {
        connection.reset();
        probing = requests.launch("desktop.test-download-connection", [](jobs::TaskContext &task) {
            constexpr std::array hosts{"api.github.com", "raw.githubusercontent.com"};
            constexpr std::array urls{
                "https://api.github.com/meta", "https://raw.githubusercontent.com/github/gitignore/main/README.md"};
            ProbeResults results;
            for (std::size_t i = 0; i < hosts.size(); ++i) {
                auto &result = results[i];
                result.host = hosts[i];
                auto request = http::HttpModule::Get().CreateRequest();
                request->SetURL(urls[i]);
                request->SetVerb("HEAD");
                request->SetResponseSizeLimit(4096);
                constexpr auto timeout = std::chrono::seconds(10);
                request->SetTimeouts({timeout, timeout, timeout});
                const auto start = std::chrono::steady_clock::now();
                http::ResponsePtr response;
                request->ProcessRequestSync(response, result.failure, task.stop_token());
                if (response) {
                    result.status = static_cast<int>(response->status_code);
                }
                result.milliseconds =
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start)
                        .count();
            }
            return results;
        });
    }

    void SettingsPane::draw_downloads(std::string_view language) {
        const auto text = [language](std::string_view id) {
            return localization::translate(id, language);
        };
        auto next = downloads;
        bool changed = ui::checkbox(
            text("ui.DownloadSettingsPane.automatically_load_high_resolution_textures").c_str(), next.automatic_images);
        int concurrent = static_cast<int>(next.concurrency);
        ui::field_label(text("ui.DownloadSettingsPane.concurrent_downloads").c_str());
        if (ImGui::InputInt("##download-concurrency", &concurrent)) {
            next.concurrency = static_cast<std::uint32_t>(std::clamp(concurrent, 1, 32));
            changed = true;
        }
        int speed = static_cast<int>(next.speed_limit_mib);
        ui::field_label(text("ui.DownloadSettingsPane.download_limit_mib_s_0_means_unlimited").c_str());
        if (ImGui::InputInt("##download-limit", &speed)) {
            next.speed_limit_mib = static_cast<std::uint32_t>(std::clamp(speed, 0, 1'048'576));
            changed = true;
        }
        if (changed && next != downloads) {
            apply_downloads(next);
        }

        ImGui::Separator();
        ui::heading(text("ui.DownloadSettingsPane.network_proxy").c_str());
        const auto mode = std::ranges::find(proxy_modes, proxy_draft.proxy_mode) - proxy_modes.begin();
        ui::field_label(text("ui.DownloadSettingsPane.proxy_mode").c_str());
        if (ImGui::BeginCombo("##proxy-mode", text(proxy_labels[mode]).c_str())) {
            for (std::size_t i = 0; i < proxy_modes.size(); ++i) {
                if (ImGui::Selectable(text(proxy_labels[i]).c_str(), proxy_draft.proxy_mode == proxy_modes[i])) {
                    proxy_draft.proxy_mode = proxy_modes[i];
                }
            }
            ImGui::EndCombo();
        }
        if (proxy_draft.proxy_mode == "manual") {
            ui::field_label(text("ui.DownloadSettingsPane.proxy_server").c_str());
            ImGui::InputTextWithHint(
                "##proxy-address", text("ui.DownloadSettingsPane.proxy_address").c_str(), &proxy_draft.proxy_address);
        }
        if (probing.valid() && probing.ready()) {
            auto result = probing.get();
            probing = {};
            if (result) {
                connection = std::move(result).value();
            } else {
                download_failure = result.error();
            }
        }
        ImGui::BeginDisabled(!proxy_dirty() || probing.valid());
        if (ui::primary_button(text("ui.DownloadSettingsPane.apply_proxy").c_str())) {
            next = downloads;
            next.proxy_mode = proxy_draft.proxy_mode;
            next.proxy_address = proxy_draft.proxy_address;
            if (apply_downloads(next)) {
                connection.reset();
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(proxy_dirty() || probing.valid());
        if (ImGui::Button(
                text(probing.valid() ? "ui.DownloadSettingsPane.testing" : "ui.DownloadSettingsPane.test_connection")
                    .c_str())) {
            test_connection();
        }
        ImGui::EndDisabled();
        if (downloads_pending && ImGui::Button(text("ui.DownloadSettingsPane.retry_saving").c_str())) {
            download_failure = {};
            save_pending(download_failure);
        }
        show_failure(download_failure, language);
        if (connection) {
            for (const auto &result : *connection) {
                if (result.status) {
                    ImGui::Text("%s · HTTP %d · %lld ms",
                        result.host.data(),
                        result.status,
                        static_cast<long long>(result.milliseconds));
                } else {
                    ImGui::TextUnformatted(result.host.data());
                }
                show_failure(result.failure, language);
            }
        }
    }

    std::optional<std::string> SettingsPane::draw_language(std::string_view language) {
        const auto &choices = localization::languages();
        const auto selected = std::ranges::find(choices, localization_options.language, &localization::Language::id);
        const auto automatic = localization::translate("localization.follow_system", language);
        const auto &label = selected == choices.end() ? automatic : selected->native_name;
        std::optional<std::string> choice_id;
        ui::field_label(localization::translate("localization.language_label", language).c_str());
        if (ImGui::BeginCombo("##language", label.c_str())) {
            if (ImGui::Selectable(automatic.c_str(), localization_options.language == "auto")) {
                choice_id = "auto";
            }
            for (const auto &choice : choices) {
                if (ImGui::Selectable(choice.native_name.c_str(), choice.id == localization_options.language)) {
                    choice_id = choice.id;
                }
            }
            ImGui::EndCombo();
        }
        show_failure(language_failure, language);
        return choice_id;
    }

    const render::DenoiseOptions &SettingsPane::denoise() const {
        return rendering;
    }

    void SettingsPane::draw_rendering(std::string_view language) {
        auto next = rendering;
        ui::checkbox(localization::translate("ui.render.denoise_enabled", language).c_str(), next.enabled);
        ui::field_label(localization::translate("ui.render.denoiser", language).c_str());
        if (ImGui::BeginCombo("##denoiser", rendering.kind == render::DenoiserKind::oidn ? "OIDN" : "OptiX")) {
            if (ImGui::Selectable("OIDN", rendering.kind == render::DenoiserKind::oidn)) {
                next.kind = render::DenoiserKind::oidn;
            }
            if (ImGui::Selectable("OptiX", rendering.kind == render::DenoiserKind::optix)) {
                next.kind = render::DenoiserKind::optix;
            }
            ImGui::EndCombo();
        }
        if (next != rendering) {
            render_failure = {};
            if (repository.save(next, render_failure)) {
                rendering = next;
            }
        }
        show_failure(render_failure, language);
    }
}
