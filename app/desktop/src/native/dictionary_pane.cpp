#include "dictionary_pane.hpp"
#include "widgets.hpp"
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>
#include <algorithm>
#include <format>

namespace qcodex::desktop {
    using application::DictionaryOperation;

    namespace {
        localization::Text dictionary_stage(const names::Progress &progress) {
            static constexpr std::pair<std::string_view, std::string_view> labels[] = {
                {"check", "message.dictionary-controller.inspect_dictionary"},
                {"fingerprint", "message.dictionary-controller.fingerprint_word_lists"},
                {"download", "message.dictionary-controller.download_word_lists"},
                {"download_release", "message.dictionary-controller.download_word_lists"},
                {"parse", "message.dictionary-controller.read_word_lists"},
                {"compare_manifest", "message.dictionary-controller.compare_word_lists"},
                {"compare", "message.dictionary-controller.compare_word_lists"},
                {"write_wait", "message.dictionary-controller.wait_for_dictionary_writer"},
                {"write", "message.dictionary-controller.write_dictionary_entries"},
                {"search", "message.dictionary-controller.update_dictionary_search"},
                {"commit", "message.dictionary-controller.commit_dictionary"},
                {"refresh", "message.dictionary-controller.refresh_dictionary_page"},
            };
            const auto found =
                std::ranges::find(labels, progress.stage, &std::pair<std::string_view, std::string_view>::first);
            auto detail = localization::message(
                found != std::end(labels) ? found->second : "message.dictionary-controller.prepare_dictionary");
            if (!progress.current.empty()) {
                detail += " · " + progress.current;
            }
            return detail;
        }
    }

    DictionaryPane::DictionaryPane(const names::DictionaryService &service,
        jobs::Executor &jobs,
        std::string language,
        const catalog::Service &catalog,
        std::shared_ptr<render::DeviceCache> programs,
        std::filesystem::path root,
        std::function<const source::SourceContext *()> installation)
        : executor(jobs), catalog(catalog), programs(std::move(programs)), installation(std::move(installation)),
          cache_root(std::move(root)), service(service), language(std::move(language)), requests(jobs, jobs::Lane::io) {
    }

    std::string DictionaryPane::text(std::string_view id) const {
        return localization::translate(id, language);
    }

    void DictionaryPane::perform(application::DictionaryRequest request) {
        request.query = query;
        const application::DictionaryView view{query, browse ? std::optional{browse->page.identity} : std::nullopt};
        syncing_release =
            request.operation == DictionaryOperation::sync && request.sync.mode == names::SyncMode::release_cdb;
        offer_csv = false;
        switch (request.operation) {
        case DictionaryOperation::import_directory:
        case DictionaryOperation::sync:
        case DictionaryOperation::add_source:
        case DictionaryOperation::update_source:
            notice = application::NotificationCenter::begin(localization::message("ui.Main.name_dictionary"));
            notice.update({.detail = localization::Text(
                               localization::message("message.dictionary-controller.prepare_dictionary"))});
            break;
        default:
            break;
        }
        failure = {};
        operation = requests.launch("desktop.dictionary",
            [service = &service, request = std::move(request), view, notice = notice](
                jobs::TaskContext &task) -> tasks::Result<application::DictionaryResult> {
            return application::dictionary(
                *service, request, task.stop_token(), [notice](const names::Progress &progress) {
                if (notice) {
                    notice.update({.progress = application::NotificationProgress{progress.stage,
                                       dictionary_stage(progress),
                                       progress.stage == "download_release" ? "bytes" : "files",
                                       progress.completed,
                                       progress.total ? std::optional{progress.total} : std::nullopt}});
                }
            }, view);
        });
        if (notice) {
            notice.update({.actions = application::NotificationActions{.cancel = [task = operation.view()] {
                task.cancel();
            }}});
        }
    }

    void DictionaryPane::reload() {
        candidate_key.reset();
        candidates.reset();
        perform({DictionaryOperation::status});
    }

    void DictionaryPane::sync(names::SyncMode mode, std::optional<names::SyncReview> approval) {
        application::DictionaryRequest request{DictionaryOperation::sync};
        request.sync = {.mode = mode, .review_choices = true, .approval = std::move(approval)};
        perform(std::move(request));
    }

    void DictionaryPane::poll() {
        if (recovery_task.valid() && recovery_task.ready()) {
            auto result = recovery_task.get();
            recovery_task = {};
            if (result) {
                recovered = std::move(result.value());
            } else {
                recovered.emplace();
                recovered->publication.failure = result.error();
            }
            if (recovered->publication.failure) {
                failure = *recovered->publication.failure;
                if (recovery_notice) {
                    recovery_notice.finish({.failure = failure});
                }
            } else {
                if (recovery_notice) {
                    recovery_notice.finish();
                }
                if (recovered->publication.added && !operation.valid()) {
                    query.cursor.reset();
                    back.clear();
                    reload();
                }
            }
            recovery_notice = {};
        }
        if (directory) {
            std::filesystem::path path;
            if (directory->take(path, failure)) {
                directory.reset();
                if (!path.empty()) {
                    application::DictionaryRequest request{DictionaryOperation::import_directory};
                    request.directory = std::move(path);
                    request.commit = commit.data();
                    perform(std::move(request));
                }
            }
        }
        if (!operation.valid() || !operation.ready()) {
            return;
        }
        auto task = operation.get();
        operation = {};
        if (task) {
            auto &result = task.value();
            if (result.failure) {
                failure = std::move(*result.failure);
            } else if (result.refresh_failure) {
                failure = std::move(*result.refresh_failure);
            }
            if (result.browse) {
                if (result.choice || (browse && result.browse->page.identity != browse->page.identity)) {
                    query.cursor.reset();
                    back.clear();
                    candidate_key.reset();
                    candidates.reset();
                }
                browse = std::move(result.browse);
            }
            if (result.candidates) {
                candidates = std::move(*result.candidates);
            }
            if (result.imported && result.imported->review) {
                sync_review = std::move(result.imported->review);
                open_sync_review = true;
            }
        } else {
            failure = task.error();
        }
        offer_csv = syncing_release && !failure.code.empty() && failure.kind != diagnostics::FailureKind::cancelled;
        if (notice) {
            if (open_sync_review) {
                notice.finish({.detail = localization::message("ui.NameDictionaryPane.sync_waiting_for_confirmation")});
            } else if (failure.code.empty()) {
                notice.finish();
            } else if (failure.kind == diagnostics::FailureKind::cancelled) {
                notice.finish({.cancelled = true});
            } else {
                notice.finish({.failure = failure});
            }
            notice = {};
        }
    }

    void DictionaryPane::draw_sources() {
        if (browse) {
            const auto &sources = browse->sources;
            const auto active = std::ranges::find(sources.items, sources.active, &names::SourceEntry::id);
            const auto label = active == sources.items.end()
                ? text("ui.NameDictionaryPane.github_name_dictionary_sources")
                : active->source.repository + " @ " + active->source.branch;
            if (ImGui::BeginCombo("##dictionary-source", label.c_str())) {
                for (const auto &entry : sources.items) {
                    const auto name = entry.source.repository + " @ " + entry.source.branch + "###" + entry.id;
                    if (ImGui::Selectable(name.c_str(), entry.id == sources.active)) {
                        application::DictionaryRequest request{DictionaryOperation::select_source};
                        request.source_id = entry.id;
                        query.cursor.reset();
                        back.clear();
                        candidate_key.reset();
                        candidates.reset();
                        perform(std::move(request));
                    }
                }
                ImGui::EndCombo();
            }
            const auto &status = browse->status;
            if (!status.commit.empty()) {
                const auto source_kind =
                    status.release_tag.empty() ? std::string{} : "Release " + status.release_tag + " · ";
                ui::detail((source_kind + status.commit.substr(0, 12)).c_str());
            }
        }
        const bool release = sync_mode == names::SyncMode::release_cdb;
        if (ImGui::RadioButton(text("ui.NameDictionaryPane.sync_branch_csv").c_str(), !release)) {
            sync_mode = names::SyncMode::branch_csv;
            offer_csv = false;
            failure = {};
        }
        ImGui::SameLine();
        if (ImGui::RadioButton(text("ui.NameDictionaryPane.sync_release_cdb").c_str(), release)) {
            sync_mode = names::SyncMode::release_cdb;
            offer_csv = false;
            failure = {};
        }
        if (ui::primary_button(text("ui.NameDictionaryPane.sync_download_apply").c_str())) {
            sync(sync_mode);
        }
        if (offer_csv) {
            ImGui::SameLine();
            if (ImGui::Button(text("ui.NameDictionaryPane.sync_use_csv").c_str())) {
                sync_mode = names::SyncMode::branch_csv;
                sync(sync_mode);
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(text("ui.NameDictionaryPane.reload_local_dictionary").c_str())) {
            reload();
        }
        if (ImGui::TreeNode(text("ui.NameDictionaryPane.add_github_repository").c_str())) {
            ImGui::InputText(
                text("ui.NameDictionaryPane.github_repository").c_str(), repository.data(), repository.size());
            ImGui::InputText(text("ui.NameDictionaryPane.branch").c_str(), branch.data(), branch.size());
            ImGui::BeginDisabled(!repository.front());
            if (ImGui::Button(text("ui.NameDictionaryPane.add_from_github").c_str())) {
                application::DictionaryRequest request{DictionaryOperation::add_source};
                request.repository = repository.data();
                request.branch = branch.data();
                perform(std::move(request));
            }
            ImGui::EndDisabled();
            ImGui::TreePop();
        }
        if (ImGui::TreeNode(text("ui.NameDictionaryPane.import_offline").c_str())) {
            ImGui::InputText(text("ui.NameDictionaryPane.dictionary_commit").c_str(), commit.data(), commit.size());
            if (ImGui::Button(text("ui.NameDictionaryPane.select_import_directory").c_str())) {
                directory = FolderDialog::open();
            }
            ImGui::TreePop();
        }
    }

    void DictionaryPane::draw_sync_review() {
        const auto title = text("ui.NameDictionaryPane.sync_review_title") + "###dictionary-sync-review";
        if (std::exchange(open_sync_review, false)) {
            ImGui::OpenPopup(title.c_str());
        }
        if (!sync_review || !ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            return;
        }
        const auto detail =
            localization::message("ui.NameDictionaryPane.sync_review_loss", {sync_review->discarded_choices});
        ImGui::TextWrapped("%s", localization::render(detail, language).c_str());
        if (ui::primary_button(text("ui.NameDictionaryPane.sync_apply").c_str())) {
            const auto mode =
                sync_review->target.tag.empty() ? names::SyncMode::branch_csv : names::SyncMode::release_cdb;
            auto approval = std::exchange(sync_review, std::nullopt);
            ImGui::CloseCurrentPopup();
            sync(mode, std::move(approval));
        }
        ImGui::SameLine();
        if (ImGui::Button(text("ui.NameDictionaryPane.sync_keep_current").c_str()) ||
            ImGui::Shortcut(ImGuiKey_Escape)) {
            sync_review.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void DictionaryPane::draw_rows() {
        if (!browse) {
            return;
        }
        if (browse->page.rows.empty()) {
            const bool acquired = !browse->status.commit.empty() || browse->status.mappings;
            ui::detail(text(acquired ? "ui.NameDictionaryPane.no_matching_mappings"
                                     : "ui.NameDictionaryPane.no_name_dictionary_downloaded")
                    .c_str());
            if (!acquired && ImGui::Button(text("ui.NameDictionaryPane.get_from_github").c_str())) {
                sync(names::SyncMode::branch_csv);
            }
            return;
        }
        if (!back.empty() &&
            ui::tool_button("##previous-mappings", ui::Icon::previous, text("ui.AssemblyPane.previous_page").c_str())) {
            query.cursor = std::move(back.back());
            back.pop_back();
            reload();
        }
        if (browse->page.next_cursor) {
            if (!back.empty()) {
                ImGui::SameLine();
            }
            if (ui::tool_button("##next-mappings", ui::Icon::next, text("ui.AssemblyPane.next_page").c_str())) {
                back.push_back(query.cursor);
                query.cursor = browse->page.next_cursor;
                reload();
            }
        }
        if (ImGui::BeginTable("##dictionary-mappings", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn(text("ui.NameDictionaryPane.hash").c_str(),
                ImGuiTableColumnFlags_WidthFixed,
                ImGui::CalcTextSize("0000000000000000").x + ImGui::GetStyle().FramePadding.x * 2.0F);
            ImGui::TableSetupColumn(
                text("ui.NameDictionaryPane.current_name").c_str(), ImGuiTableColumnFlags_WidthStretch);
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TableHeadersRow();
            ImGui::PopStyleColor();
            for (const auto &row : browse->page.rows) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                const auto label = std::format("{:016X}", row.key);
                ImGui::TextUnformatted(label.c_str());
                ImGui::TableNextColumn();
                ImGui::PushID(label.c_str());
                draw_name(row);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }

    void DictionaryPane::draw_name(const names::Row &row) {
        const auto &name = row.selected;
        if (name.candidates <= 1 && !name.manual) {
            ImGui::TextUnformatted(name.name.c_str());
            return;
        }
        ImGui::SetNextItemWidth(-1.0F);
        const auto preview = name.name.empty() ? text("ui.NameDictionaryPane.choose_name") : name.name;
        const bool open = ImGui::BeginCombo("##name", preview.c_str(), ImGuiComboFlags_HeightLarge);
        if (!open) {
            if (name.manual && ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s%s", name.name.c_str(), text("ui.NameDictionaryPane.manually_selected").c_str());
            }
            if (candidate_key == row.key && !operation.valid()) {
                candidate_key.reset();
                candidates.reset();
            }
            return;
        }
        if (candidate_key != row.key && !operation.valid()) {
            candidate_key = row.key;
            candidates.reset();
            application::DictionaryRequest request{DictionaryOperation::candidates};
            request.keys = {row.key};
            perform(std::move(request));
        }
        const auto choose = [&](std::optional<std::string> choice) {
            application::DictionaryRequest request{DictionaryOperation::choose};
            request.keys = {row.key};
            request.choice = std::move(choice);
            perform(std::move(request));
        };
        if (candidate_key == row.key && candidates) {
            for (const auto &candidate : *candidates) {
                if (ImGui::Selectable(candidate.c_str(), candidate == name.name)) {
                    choose(candidate);
                }
            }
            if (name.manual) {
                ImGui::Separator();
                if (ImGui::Selectable(text("ui.ExportDialog.restore_defaults").c_str())) {
                    choose({});
                }
            }
        } else if (operation.valid()) {
            ui::detail(text("ui.NameDictionaryPane.reading_candidates").c_str());
        } else if (!failure.code.empty()) {
            ImGui::TextUnformatted(localization::render(failure.message, language).c_str());
        }
        ImGui::EndCombo();
    }

    void DictionaryPane::draw_entries() {
        if (browse && !browse->status.commit.empty()) {
            const auto &source = browse->status.identity.source;
            ui::detail((source.repository + " @ " + source.branch).c_str());
        }
        bool ff24 = query.domain == "native:24:asset";
        if (ImGui::Checkbox("FF24", &ff24)) {
            query.domain = ff24 ? "native:24:asset" : "asset";
            query.cursor.reset();
            back.clear();
            reload();
            return;
        }
        const std::array filters{"", "conflicts", "manual", "local"};
        const std::array labels{"ui.NameDictionaryPane.all_mappings",
            "ui.NameDictionaryPane.multiple_candidates",
            "ui.NameDictionaryPane.manual_selections",
            "ui.NameDictionaryPane.local"};
        const auto filter = std::ranges::find(filters, query.filter) - filters.begin();
        if (ImGui::BeginTable("##dictionary-tools", 2, ImGuiTableFlags_NoSavedSettings)) {
            ImGui::TableSetupColumn("##search", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("##filter", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 10.0F);
            ImGui::TableNextColumn();
            const auto placeholder = text("ui.NameDictionaryPane.search_hashes_or_candidate_names");
            const bool submitted = ui::search_field("##dictionary-search", placeholder.c_str(), search);
            if (submitted) {
                query.text = search.data();
                query.cursor.reset();
                back.clear();
                reload();
            }
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1.0F);
            ImGui::BeginDisabled(submitted);
            if (ImGui::BeginCombo("##dictionary-filter", text(labels[filter]).c_str())) {
                for (std::size_t i = 0; i < filters.size(); ++i) {
                    if (ImGui::Selectable(text(labels[i]).c_str(), query.filter == filters[i])) {
                        query.filter = filters[i];
                        query.cursor.reset();
                        back.clear();
                        reload();
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::EndDisabled();
            ImGui::EndTable();
        }
        draw_rows();
    }

    void DictionaryPane::draw_recovery() {
        const auto *source = installation();
        const bool running = recovery_task.valid();
        if (!source) {
            ui::detail(text("ui.NameDictionaryPane.need_source").c_str());
        }
        if (browse) {
            ui::detail(browse->status.identity.source.repository.c_str());
        }
        ImGui::BeginDisabled(running);
        ImGui::InputText(text("ui.NameDictionaryPane.type_filter").c_str(), type_filter.data(), type_filter.size());
        const std::array modes{text("ui.NameDictionaryPane.quick"),
            text("ui.NameDictionaryPane.smart"),
            text("ui.NameDictionaryPane.deep"),
            text("ui.NameDictionaryPane.custom")};
        if (ImGui::BeginCombo(text("ui.NameDictionaryPane.strategy").c_str(), modes[strategy].c_str())) {
            for (int i = 0; i < 4; ++i) {
                if (ImGui::Selectable(modes[i].c_str(), strategy == i)) {
                    strategy = i;
                }
            }
            ImGui::EndCombo();
        }
        if (strategy == 3) {
            ImGui::InputText(text("ui.NameDictionaryPane.suffix").c_str(), suffix.data(), suffix.size());
        }
        ImGui::SliderInt("CPU", &workers, 1, 16);
        ImGui::Checkbox("Vulkan GPU + CPU", &gpu);
        ImGui::EndDisabled();
        if (!running) {
            ImGui::BeginDisabled((strategy == 3 && !suffix[0]) || !source || operation.valid() || !browse ||
                !browse->status.identity.source_id);
            if (ui::primary_button(text("ui.NameDictionaryPane.start").c_str()) && source) {
                progress = std::make_shared<recovery::Progress>();
                progress->cache = cache_root;
                progress->expected = browse->status.identity;
                progress->options = {type_filter.data(),
                    strategy == 3 ? suffix.data() : "",
                    static_cast<unsigned>(workers),
                    strategy == 0       ? 32u
                        : strategy == 2 ? 1024u
                                        : 256u,
                    strategy == 0       ? 1u
                        : strategy == 2 ? 5u
                                        : 3u};
                recovered.reset();
                failure = {};
                recovery_notice =
                    application::NotificationCenter::begin(localization::message("ui.NameDictionaryPane.recovery"));
                recovery_task = requests.launch("desktop.name-recovery",
                    [executor = &executor,
                        catalog = &catalog,
                        dictionary = &service,
                        device = gpu ? programs : nullptr,
                        source = *source,
                        progress = progress](jobs::TaskContext &task) -> tasks::Result<application::RecoveryReport> {
                    return application::recover_names(
                        *executor, *catalog, *dictionary, source, device.get(), *progress, task.stop_token());
                });
                if (recovery_notice) {
                    recovery_notice.update(
                        {.actions = application::NotificationActions{.cancel = [task = recovery_task.view()] {
                        task.cancel();
                    }}});
                }
            }
            ImGui::EndDisabled();
        } else {
            if (ImGui::Button(
                    text(progress->paused ? "ui.NameDictionaryPane.resume" : "ui.NameDictionaryPane.pause").c_str())) {
                progress->paused = !progress->paused;
            }
            ImGui::SameLine();
            if (ImGui::Button(text("ui.NameDictionaryPane.stop").c_str())) {
                recovery_task.view().cancel();
            }
        }
        if (!progress) {
            return;
        }
        ImGui::Separator();
        if (progress->groups) {
            ImGui::ProgressBar(
                static_cast<float>(progress->completed.load()) / static_cast<float>(progress->groups.load()),
                ImVec2(-1, 0),
                std::format("{} / {}", progress->completed.load(), progress->groups.load()).c_str());
        }
        if (progress->resumed) {
            ImGui::TextWrapped("%s  %llu", text("ui.NameDictionaryPane.resumed").c_str(), progress->resumed.load());
        }
        ImGui::TextWrapped("%s  %llu    %s  %llu",
            text("ui.NameDictionaryPane.targets").c_str(),
            progress->targets.load(),
            text("ui.NameDictionaryPane.hits").c_str(),
            progress->hits.load());
        ImGui::TextWrapped("CPU  %llu    GPU  %llu", progress->cpu.load(), progress->gpu.load());
        if (progress->fallback) {
            ui::detail(text("ui.NameDictionaryPane.fallback").c_str());
        }
        if (recovered) {
            ImGui::TextWrapped("%s  %llu", text("ui.NameDictionaryPane.saved").c_str(), recovered->publication.added);
            ImGui::TextWrapped("%s  %llu    %s  %llu    %s  %llu",
                text("ui.NameDictionaryPane.inferred").c_str(),
                recovered->inferred,
                text("ui.NameDictionaryPane.evidence").c_str(),
                recovered->evidence,
                text("ui.NameDictionaryPane.rejected").c_str(),
                recovered->publication.rejected);
            if (!recovered->examples.empty() &&
                ImGui::BeginTable("##recovery-results", 3, ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn(text("ui.NameDictionaryPane.hash").c_str());
                ImGui::TableSetupColumn(text("ui.NameDictionaryPane.method").c_str());
                ImGui::TableSetupColumn(text("ui.NameDictionaryPane.candidate").c_str());
                ImGui::TableHeadersRow();
                for (const auto &row : recovered->examples) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::Text("%016llx", row.key);
                    ImGui::TableNextColumn();
                    ImGui::TextWrapped("%s / %s",
                        row.domain.c_str(),
                        text(row.inferred ? "ui.NameDictionaryPane.inferred" : "ui.NameDictionaryPane.evidence")
                            .c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextWrapped("%s", row.name.c_str());
                }
                ImGui::EndTable();
            }
        }
    }
    void DictionaryPane::draw() {
        if (!std::exchange(loaded, true)) {
            reload();
        }
        if (!failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
        }
        if (ImGui::BeginTabBar("##dictionary-pages", ImGuiTabBarFlags_DrawSelectedOverline)) {
            if (ImGui::BeginTabItem(text("ui.NameDictionaryPane.browse_entries").c_str())) {
                ImGui::BeginDisabled(operation.valid() || static_cast<bool>(directory));
                draw_entries();
                ImGui::EndDisabled();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(text("ui.NameDictionaryPane.source_management").c_str())) {
                ImGui::BeginDisabled(operation.valid() || static_cast<bool>(directory));
                draw_sources();
                ImGui::EndDisabled();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(text("ui.NameDictionaryPane.recovery").c_str())) {
                draw_recovery();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        draw_sync_review();
    }
}
