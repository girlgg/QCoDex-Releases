#include "catalog_pane.hpp"
#include "assembly_pane.hpp"
#include <qcodex/asset/display_name.hpp>
#include <qcodex/application/preview.hpp>
#include <qcodex/application/notification.hpp>
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/localization/catalog.hpp>
#include <qcodex/names/service.hpp>
#include <qcodex/preview/configuration.hpp>
#include <qcodex/sources/library.hpp>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <cmath>
#include <utility>

namespace qcodex::desktop {
    namespace {
        std::uint64_t page_count(std::uint64_t matched, std::uint32_t limit) {
            return matched / limit + (matched % limit != 0);
        }

        std::optional<std::uint64_t> total_pages(const catalog::CatalogPage &page) {
            if (!page.matched_exact || !page.status.generation || !page.page_size) {
                return {};
            }
            return page_count(page.matched, page.page_size);
        }

        void apply_count(catalog::CatalogPage &page, std::uint64_t count) {
            page.matched = count;
            page.matched_exact = true;
            if (const auto total = total_pages(page); total && page.page_number >= *total) {
                page.next_cursor.reset();
            }
        }

        void notify_catalog_error(const diagnostics::Failure &failure) {
            if (!failure.code.empty() && failure.kind != diagnostics::FailureKind::cancelled) {
                application::NotificationCenter::post(application::NotificationLevel::error, failure.message);
            }
        }
    }

    CatalogPane::CatalogPane(const Services &services,
        AssemblyPane &assembly,
        OpenPreview publish_preview,
        Export export_asset,
        BindExport bind_export,
        AssetAction asset_menu,
        std::string language)
        : library(services.sources.library), source_cache(*services.sources.memory),
          catalog(services.workspace.catalog), previews(services.workspace.previews),
          characters(services.workspace.characters), weapons(services.workspace.weapons),
          loading(services.workspace.catalog_loading), assembly(assembly),
          preview_config(services.settings.root() / L"previewers"), publish_preview(std::move(publish_preview)),
          export_asset(std::move(export_asset)), bind_export(std::move(bind_export)), asset_menu(std::move(asset_menu)),
          language(std::move(language)), requests(services.jobs, jobs::Lane::io) {
        dictionary_connection = services.sources.dictionary.changed().Subscribe([delivery = name_delivery] {
            const std::lock_guard lock(delivery->mutex);
            delivery->dictionary_changed = true;
        });
        names_connection = catalog.names_committed().Subscribe([delivery = name_delivery](const auto &commit) {
            const std::lock_guard lock(delivery->mutex);
            delivery->changed_sources.insert(commit.path);
        });
        if (!library.snapshot(installed, library_error)) {
            notify_catalog_error(library_error);
            return;
        }
        const auto &settings = services.settings.initial().desktop;
        const auto initial = installed.selected.value_or(settings.last_source_id);
        const auto by_id = std::ranges::find(installed.folders, initial, &source::InstallationFolder::id);
        if (by_id != installed.folders.end()) {
            activate(by_id->id);
        } else if (!settings.last_source_path.empty()) {
            std::filesystem::path path;
            if (io::decode_path(settings.last_source_path, path, library_error)) {
                const auto by_root = std::ranges::find(installed.folders, path, &source::InstallationFolder::root);
                if (by_root != installed.folders.end()) {
                    activate(by_root->id);
                }
            } else {
                notify_catalog_error(library_error);
            }
        }
    }

    std::string CatalogPane::text(std::string_view id) const {
        return localization::translate(id, language);
    }

    void CatalogPane::set_language(std::string value) {
        if (language != value) {
            auto &assembly_view = views[static_cast<std::size_t>(View::assembly)];
            assembly_view.pending_query.reset();
            assembly_view.pager.reset();
        }
        language = std::move(value);
        asset_types.update(views.front().page.types, language);
    }

    void CatalogPane::activate(std::string id, bool just_added) {
        selection_from_discovery = just_added || std::ranges::any_of(installed.folders, [&](const auto &folder) {
            return folder.id == id && !folder.discovered;
        });
        pending_open.reset();
        selecting.cancel();
        indexing.cancel();
        indexing = {};
        index_directory_ready.reset();
        if (index_notice) {
            index_notice.finish({.cancelled = true});
            index_notice = {};
        }
        reset_results();
        library_error = {};
        selecting = requests.launch("desktop.select-source",
            [library = &library, id = std::move(id)](jobs::TaskContext &task) -> tasks::Result<source::Registration> {
            const auto stop = task.stop_token();
            auto selection = library->select_indexed(id, stop);
            if (!selection.game && !selection.failure) {
                selection = library->select(id, stop);
            }
            if (selection.failure) {
                return std::move(*selection.failure);
            }
            if (!selection.game) {
                return diagnostics::Failure{"unknown_source", id};
            }
            return std::move(*selection.game);
        });
    }

    bool CatalogPane::library_busy() const {
        return folder || changing.valid() || selecting.valid() || index_notice;
    }

    void CatalogPane::request_shutdown() {
        requests.request_shutdown();
    }

    bool CatalogPane::idle() const {
        return requests.idle();
    }

    void CatalogPane::change_source(application::SourceUpdate update) {
        source_action = update.action;
        source_target = update.id;
        update.previous = selected;
        library_error = {};
        changing = requests.launch("desktop.update-source",
            [library = &library, memory = &source_cache, update = std::move(update)](jobs::TaskContext &task) {
            return application::update_source(*library, *memory, update, task.stop_token());
        });
    }

    void CatalogPane::publish_selection(std::optional<source::Registration> next) {
        pending_open.reset();
        selected = std::move(next);
        reset_results();
    }

    void CatalogPane::reset_results() {
        auto &lua = views[static_cast<std::size_t>(View::ui)];
        lua.filter.fill(0);
        lua.search_text.clear();
        lua_path = {{}};
        lua_rows.clear();
        lua_scroll = 0;
        lua_restore.reset();
        assembly.reset_browser();
        asset_types.bind(previews, selected ? &selected->installation : nullptr);
        type_counts.reset();
        for (auto &view : views) {
            view.name_refresh = false;
            view.names_dirty = false;
            view.querying.cancel();
            view.querying = {};
            view.counting.cancel();
            view.counting = {};
            view.page = {};
            view.displayed_query.reset();
            view.pending_query.reset();
            view.selection.clear();
            view.pager.reset();
            view.requested_page.reset();
            view.scroll_to_top = true;
            view.error = {};
        }
    }

    void CatalogPane::restore_pages(bool directory_changed) {
        if (directory_changed) {
            type_counts.reset();
            asset_types.bind(previews, &selected->installation);
        }
        for (std::size_t slot = 0; slot < views.size(); ++slot) {
            auto &results = views[slot];
            const auto view = static_cast<View>(slot);
            const bool refresh = directory_changed || results.names_dirty || !results.error.code.empty();
            if (!refresh && results.pending_query) {
                continue;
            }
            if (!results.visible_rows && !results.pending_query) {
                results.page_limit = views.front().page_limit;
            }
            const auto page = results.requested_page.value_or(results.page.page_number);
            results.names_dirty = false;
            query(view, std::max(1u, page));
            results.name_refresh = results.displayed_query.has_value();
        }
    }

    void CatalogPane::poll_source_change() {
        auto result = changing.get();
        changing = {};
        if (!result) {
            library_error = result.error();
            notify_catalog_error(library_error);
            return;
        }
        auto &change = result.value();
        if (change.ready) {
            installed = std::move(change.snapshot);
        } else if (change.committed && source_action == application::SourceAction::remove) {
            std::erase_if(installed.folders, [this](const auto &item) {
                return item.id == source_target;
            });
            if (installed.selected == source_target) {
                installed.selected.reset();
            }
            if (selected && selected->folder_id == source_target) {
                publish_selection({});
            }
        }
        if (change.failure) {
            library_error = *change.failure;
            notify_catalog_error(library_error);
        } else if (change.refresh_failure) {
            library_error = *change.refresh_failure;
            notify_catalog_error(library_error);
        } else if (source_action == application::SourceAction::add && change.registration) {
            activate(change.registration->id, true);
            return;
        }

        if (!change.activate || (library_error.kind == diagnostics::FailureKind::cancelled && !change.committed)) {
            return;
        }
        if (!change.active) {
            if (change.ready && !installed.selected) {
                publish_selection({});
            }
            return;
        }
        const bool reindex = change.registration && change.registration->id == change.active->id &&
            (source_action == application::SourceAction::update ||
                source_action == application::SourceAction::relocate);
        const bool same_installation = selected && selected->installation == change.active->installation;
        if (same_installation && !reindex && source_action != application::SourceAction::load) {
            selected = std::move(change.active);
            return;
        }
        publish_selection(std::move(change.active));
        refresh(reindex);
    }

    void CatalogPane::refresh(bool fresh_discovery) {
        if (!selected || index_notice) {
            return;
        }
        index_notice = application::NotificationCenter::begin(localization::message("ui.Main.loading_assets"));
        index_notice.update({.progress = application::NotificationProgress{.stage_id = "discover",
                                 .detail = application::catalog_progress_text({"discover"}),
                                 .estimated_percent = 0}});
        std::optional<application::CatalogLoadDurations> previous;
        // 空目录首次建库与已有目录核对的工作量不同，避免交叉套用耗时。
        if (views.front().page.status.sources) {
            if (const auto found = load_durations.find(selected->id); found != load_durations.end()) {
                previous = found->second;
            } else {
                previous = application::CatalogLoadDurations{4000, 500, 100, 1500};
            }
        }
        // 已恢复的目录可以先浏览。预览仍核对实际输入，核对完成后再读取新代次。
        index_directory_ready = std::make_shared<std::atomic_bool>(selected->indexed_only);
        assembly_published = std::make_shared<std::atomic_bool>(false);
        indexing = requests.launch("desktop.index-source",
            [loading = &loading,
                source = selected->installation,
                fresh_discovery,
                notice = index_notice,
                directory_ready = index_directory_ready,
                published = assembly_published,
                previous](jobs::TaskContext &task) {
            application::CatalogLoadEstimate estimate(previous);
            std::string stage;
            std::chrono::steady_clock::time_point stage_started;
            catalog::RefreshRequest input;
            input.source = source;
            input.fresh_discovery = fresh_discovery;
            input.publications = [directory_ready](const catalog::CatalogProgress &progress) {
                if (progress.directory_ready) {
                    directory_ready->store(true);
                }
            };
            return loading->refresh(std::move(input), task.stop_token(), [&](const catalog::CatalogProgress &progress) {
                if (progress.phase == "assembly_rosters" && progress.completed) {
                    published->store(true);
                }
                if (progress.phase != "complete" && progress.phase != "cancelled") {
                    if (stage != progress.phase) {
                        stage = progress.phase;
                        stage_started = std::chrono::steady_clock::now();
                    }
                    catalog::CatalogProgress caption{progress.phase};
                    if (progress.phase == "names_last") {
                        caption.current = progress.current;
                    }
                    caption.display_counts = progress.display_counts;
                    notice.update({.progress = application::NotificationProgress{.stage_id = progress.phase,
                                       .detail = application::catalog_progress_text(caption),
                                       .unit = progress.phase.starts_with("index_") && progress.total ? "indexes" : "",
                                       .completed = progress.completed,
                                       .total = progress.total,
                                       .estimated_percent = estimate.observe(progress),
                                       .stage_started = stage_started}});
                }
            }, [stop = task.stop_token()] {
                return !stop.stop_requested();
            }, true);
        });
        index_notice.update({.actions = application::NotificationActions{.cancel = [task = indexing.view()] {
            task.cancel();
        }}});
    }

    void CatalogPane::finish_loading(const diagnostics::Failure &failure) {
        if (failure.kind == diagnostics::FailureKind::cancelled) {
            index_notice.finish({.cancelled = true});
        } else if (!failure.code.empty()) {
            index_notice.finish({.failure = failure});
        } else {
            index_notice.update({.count = {{1, 1}}});
            index_notice.finish(
                {.detail = localization::message("message.catalog-controller.catalog_loading_complete")});
        }
        index_notice = {};
    }

    void CatalogPane::poll_indexing() {
        if (!indexing.valid() || !indexing.ready()) {
            return;
        }
        auto result = indexing.get();
        indexing = {};
        index_directory_ready.reset();
        const auto retry = std::exchange(pending_open, std::nullopt);
        const bool can_query = result && result.value().source && selected;
        bool directory_changed = false;
        if (can_query) {
            const auto &report = result.value();
            directory_changed =
                report.changed || report.indexed || report.removed || selected->installation != *report.source;
            selected->installation = *report.source;
            if (assembly_published->load()) {
                views[static_cast<std::size_t>(View::assembly)].names_dirty = true;
            }
        }
        if (!result || result.value().failure) {
            library_error = result ? *result.value().failure : result.error();
            finish_loading(library_error);
        } else if (result.value().cancelled || index_notice.cancellation_requested()) {
            finish_loading(diagnostics::cancellation_failure());
        } else if (!can_query) {
            library_error = {"no_catalog_source", localization::message("ui.Main.could_not_load_assets")};
            finish_loading(library_error);
        } else {
            if (retry) {
                retry_browser_asset(retry->reference, retry->original);
            }
            if (!result.value().indexed && !result.value().removed) {
                load_durations[selected->id] = application::catalog_load_durations(result.value());
            }
            index_notice.update({.progress = application::NotificationProgress{.stage_id = "asset_list",
                                     .detail = localization::message("ui.Main.refreshing_asset_list"),
                                     .total = 1,
                                     .estimated_percent = 99}});
        }
        if (can_query && index_notice) {
            restore_pages(directory_changed);
            if (!views.front().querying.valid()) {
                finish_loading(views.front().error);
            }
        }
    }

    bool CatalogPane::busy(View view) const {
        const auto &results = views[static_cast<std::size_t>(view)];
        const bool ready = results.displayed_query.has_value();
        return results.querying.valid() || changing.valid() || selecting.valid() || (index_notice && !ready);
    }

    const diagnostics::Failure &CatalogPane::failure(View view) const {
        const auto &error = views[static_cast<std::size_t>(view)].error;
        return error.code.empty() ? library_error : error;
    }

    void CatalogPane::query(View view, std::optional<std::uint32_t> target_page, bool from_pager) {
        if (!selected || selecting.valid()) {
            return;
        }
        if (indexing.valid() && (!index_directory_ready || !index_directory_ready->load())) {
            return;
        }
        const bool finishing_load = view == View::assets && index_notice && !indexing.valid();
        if (finishing_load && index_notice.cancellation_requested()) {
            return;
        }
        auto &results = views[static_cast<std::size_t>(view)];
        results.name_refresh = false;
        results.querying.cancel();
        results.counting.cancel();
        results.counting = {};
        results.requested_page = from_pager ? target_page : std::nullopt;
        if (!from_pager) {
            results.pager.reset();
        }
        application::CatalogPageRequest request;
        request.query.text = results.search_text;
        if (view == View::ui) {
            // 当前层分页和递归搜索都用同一份 LuaFile 目录。
            request.query.text.clear();
            request.query.type_ids = {"native:24:0000004c"};
            target_page.reset();
        } else if (view == View::particles) {
            request.query.type_ids = previews.particle_types(selected->installation);
            request.empty_types = request.query.type_ids.empty();
        } else if (view == View::maps) {
            request.query.domain = "map";
            request.query.type_ids = previews.native_types(selected->installation, {"qcodex.preview.input.scene", 1});
            request.empty_types = request.query.type_ids.empty();
        } else if (view == View::assembly) {
            request.query.domain = "assembly";
            request.query.hide_empty_assemblies = true;
            request.query.assembly_name_language = language.starts_with("zh") ? "zh-CN" : "en-US";
            const bool both = !results.filter_characters && !results.filter_weapons;
            if (both || results.filter_characters) {
                request.query.type_ids = characters.root_types(selected->installation);
                request.query.character_types = request.query.type_ids;
            }
            if (both || results.filter_weapons) {
                for (auto &type : weapons.root_types(selected->installation)) {
                    if (std::ranges::find(request.query.type_ids, type) == request.query.type_ids.end()) {
                        request.query.type_ids.push_back(std::move(type));
                    }
                }
            }
            request.empty_types = request.query.type_ids.empty();
        } else {
            request.query.include_summary = true;
            if (results.types) {
                request.query.type_ids = *results.types;
                request.empty_types = results.types->empty();
                std::ranges::sort(request.query.type_ids);
                request.query.type_ids.erase(std::unique(request.query.type_ids.begin(), request.query.type_ids.end()),
                    request.query.type_ids.end());
            }
            asset_types.restrict_query(request.query.type_ids, request.empty_types);
        }
        request.query.limit = results.page_limit;
        if (target_page) {
            const auto &page = results.page;
            if (from_pager && page.page_size == request.query.limit) {
                if (page.previous_cursor && *target_page + 1 == page.page_number) {
                    request.query.cursor = page.previous_cursor;
                } else if (page.next_cursor && *target_page - 1 == page.page_number) {
                    request.query.cursor = page.next_cursor;
                }
            }
            if (!request.query.cursor && *target_page > 1) {
                request.page = target_page;
            }
        }
        request.latest_generation = true;
        results.pending_query = request.query;
        results.error = {};
        const auto installation = selected->installation;
        results.browser_page = view == View::assembly ? std::make_shared<composition::BrowserPage>() : nullptr;
        results.querying = requests.launch("desktop.catalog-page",
            [catalog = &catalog,
                installation,
                request = std::move(request),
                lua = view == View::ui,
                browser = results.browser_page](jobs::TaskContext &task) -> tasks::Result<catalog::CatalogPage> {
            const auto stop = task.stop_token();
            catalog::CatalogPage page;
            diagnostics::Failure failure;
            if (lua) {
                if (!load_lua_files(*catalog, installation, request.query, page, failure, stop)) {
                    return failure;
                }
                return page;
            }
            if (!application::query_catalog(*catalog, installation, request, page, failure, stop)) {
                return failure;
            }
            if (request.page && *request.page > 1 && page.entries.empty()) {
                return diagnostics::Failure{"page_out_of_range",
                    localization::message("message.catalog-controller.the_page_number_is_outside_the_current_results")};
            }
            if (browser) {
                if (!composition::read_browser_groups(*catalog, installation, page.entries, *browser, failure, stop)) {
                    return failure;
                }
            }
            return page;
        });
        if (finishing_load) {
            index_notice.update(
                {.actions = application::NotificationActions{.cancel = [task = results.querying.view()] {
                task.cancel();
            }}});
            if (index_notice.cancellation_requested()) {
                results.querying.cancel();
            }
        }
    }

    void CatalogPane::fit_page(View view, std::uint32_t visible_rows) {
        auto &results = views[static_cast<std::size_t>(view)];
        const auto now = ImGui::GetTime();
        if (results.visible_rows != visible_rows) {
            results.visible_rows = visible_rows;
            results.resize_after = now + 0.2;
        }
        if (results.page_limit == visible_rows || results.querying.valid() || results.pager.editing() ||
            (results.pending_query && now < results.resize_after)) {
            return;
        }
        results.page_limit = visible_rows;
        if (results.displayed_query) {
            const auto &page = results.page;
            const auto anchor = std::uint64_t(page.page_number - 1) * page.page_size;
            const auto offset = page.matched_exact && page.matched ? std::min(anchor, page.matched - 1) : anchor;
            const auto target = std::min<std::uint64_t>(offset / visible_rows + 1, UINT32_MAX);
            if (view == View::ui) {
                set_lua_page(results, static_cast<std::uint32_t>(target));
            } else {
                query(view, static_cast<std::uint32_t>(target));
            }
        }
    }

    void CatalogPane::count(Results &view) {
        if (!selected || !view.displayed_query) {
            return;
        }
        const bool assets = &view == &views.front();
        if (assets) {
            if (const auto *cached = matching_type_counts(view)) {
                if (!view.page.matched_exact) {
                    apply_count(view.page, cached->sum(view.displayed_query->type_ids));
                }
                return;
            }
        } else if (view.page.matched_exact) {
            return;
        }
        auto request = *view.displayed_query;
        request.cursor.reset();
        request.include_summary = false;
        request.references_only = true;
        request.count_only = !assets;
        request.include_matching_types = assets;
        if (assets) {
            request.type_ids.clear();
            request.limit = 1;
        }
        view.counting = requests.launch("desktop.count-catalog-pages",
            [catalog = &catalog, installation = selected->installation, request = std::move(request)](
                jobs::TaskContext &task) -> tasks::Result<catalog::CatalogPage> {
            catalog::CatalogPage page;
            diagnostics::Failure failure;
            if (!catalog->query(installation, page, failure, request, task.stop_token())) {
                return failure;
            }
            return page;
        });
    }

    std::uint64_t CatalogPane::TypeCounts::sum(std::span<const std::string> ids) const {
        if (ids.empty()) {
            return total;
        }
        std::uint64_t result = 0;
        for (const auto &id : ids) {
            if (const auto found = by_type.find(id); found != by_type.end()) {
                result += found->second;
            }
        }
        return result;
    }

    const CatalogPane::TypeCounts *CatalogPane::matching_type_counts(const Results &view) const {
        return type_counts && view.displayed_query && type_counts->generation == view.page.status.generation &&
                type_counts->search == view.displayed_query->text
            ? &*type_counts
            : nullptr;
    }

    void CatalogPane::poll_count(Results &view) {
        if (!view.counting.valid() || !view.counting.ready()) {
            return;
        }
        auto result = view.counting.get();
        view.counting = {};
        if (!result || !view.displayed_query || result.value().status.generation != view.page.status.generation) {
            return;
        }
        const auto &page = result.value();
        if (&view == &views.front()) {
            type_counts = TypeCounts{page.status.generation, view.displayed_query->text, page.matched};
            for (const auto &type : page.matching_types) {
                type_counts->by_type.emplace(type.type_id, type.declared_slots);
            }
            if (!view.page.matched_exact) {
                apply_count(view.page, type_counts->sum(view.displayed_query->type_ids));
            }
        } else {
            apply_count(view.page, page.matched);
        }
    }

    void CatalogPane::poll_names() {
        bool dictionary_changed;
        std::set<std::filesystem::path> changed_sources;
        {
            const std::lock_guard lock(name_delivery->mutex);
            dictionary_changed = std::exchange(name_delivery->dictionary_changed, false);
            changed_sources.swap(name_delivery->changed_sources);
        }
        if (dictionary_changed) {
            assembly.refresh_names(selected ? &*selected : nullptr);
        }
        for (std::size_t slot = 0; slot < views.size(); ++slot) {
            auto &view = views[slot];
            if (dictionary_changed || !changed_sources.empty()) {
                // 搜索及组装排序可能受页外名称影响。其他列表只重取受本次来源提交影响的页。
                view.names_dirty |= dictionary_changed || !view.search_text.empty() ||
                    static_cast<View>(slot) == View::assembly || view.querying.valid() ||
                    std::ranges::any_of(view.page.entries, [&](const auto &entry) {
                    return changed_sources.contains(entry.ref.source_path);
                });
            }
            if (view.names_dirty && selected && !selecting.valid() && !index_notice && view.displayed_query &&
                !view.querying.valid()) {
                view.names_dirty = false;
                const auto page = view.page.page_number;
                query(static_cast<View>(slot), page);
                view.name_refresh = true;
            }
        }
    }

    void CatalogPane::poll() {
        poll_names();
        if (folder) {
            std::filesystem::path path;
            if (folder->take(path, library_error)) {
                notify_catalog_error(library_error);
                folder.reset();
                auto target = std::exchange(relocate_target, {});
                if (!path.empty()) {
                    const auto action =
                        target.empty() ? application::SourceAction::add : application::SourceAction::relocate;
                    change_source({.action = action, .id = std::move(target), .path = std::move(path)});
                }
            }
        }
        if (changing.valid() && changing.ready()) {
            poll_source_change();
        }
        poll_indexing();
        if (selecting.valid() && selecting.ready()) {
            auto result = selecting.get();
            selecting = {};
            if (result.has_value()) {
                publish_selection(std::move(result).value());
                // 首屏只使用已提交的目录与关系，不等待磁盘核对，也不提前打开预览。
                if (selected && selected->indexed_only) {
                    restore_pages(false);
                }
                // 已登记只保证目录存在。打开安装时仍须核对物理来源，再补齐失效的组装关系。
                refresh(selection_from_discovery && selected && !selected->indexed_only);
            } else {
                library_error = result.error();
                notify_catalog_error(library_error);
            }
        }
        for (auto &view : views) {
            if (view.querying.valid() && view.querying.ready()) {
                auto result = view.querying.get();
                view.querying = {};
                view.requested_page.reset();
                const bool lua = &view == &views[static_cast<std::size_t>(View::ui)];
                if (lua &&
                    ((view.names_dirty && !index_notice) ||
                        (!result && result.error().code == "stale_cursor" && !indexing.valid()))) {
                    view.names_dirty = false;
                    query(View::ui);
                    continue;
                }
                if (result.has_value()) {
                    const auto previous_page = view.page.page_number;
                    const bool new_inventory = view.page.status.generation != result.value().status.generation;
                    view.page = std::move(result).value();
                    view.displayed_query = view.pending_query;
                    const bool name_refresh = std::exchange(view.name_refresh, false);
                    if (!name_refresh) {
                        view.scroll_to_top = true;
                    }
                    if (&view == &views.front() && new_inventory) {
                        asset_types.update(view.page.types, language);
                    } else if (&view == &views[static_cast<std::size_t>(View::assembly)]) {
                        assembly.set_browser_rows(std::move(*view.browser_page), language);
                        view.browser_page.reset();
                    }
                    if (lua) {
                        refresh_lua_rows(view, previous_page, lua_scroll);
                    } else {
                        count(view);
                    }
                } else {
                    view.error = result.error();
                    if (&view != &views.front() || !index_notice) {
                        notify_catalog_error(view.error);
                    }
                }
                if (&view == &views.front() && index_notice && !indexing.valid()) {
                    if (index_notice.cancellation_requested()) {
                        finish_loading(diagnostics::cancellation_failure());
                    } else {
                        finish_loading(view.error);
                    }
                }
            }
            poll_count(view);
        }
    }

    std::string CatalogPane::default_previewer(const catalog::CatalogEntry &entry) const {
        if (entry.image_available && !entry.material_available && !entry.scene_available && !entry.model_available) {
            return "builtin.preview.image";
        }
        const auto bindings = previews.bindings(entry.ref.identity);
        auto matched = std::ranges::find_if(bindings, [&](const auto &binding) {
            return std::ranges::contains(binding.type_ids, entry.ref.type_id);
        });
        if (matched == bindings.end() && entry.record_available) {
            matched = std::ranges::find(bindings, true, &preview::Binding::accepts_catalog_records);
        }
        return matched == bindings.end() ? std::string{} : matched->default_previewer;
    }

    void CatalogPane::open_browser_asset(
        const asset::AssetRef &ref, bool original, const catalog::CatalogEntry *entry) {
        if (!selected || pending_open) {
            return;
        }
        diagnostics::Failure issue;
        if (entry ? open_entry(*entry, issue, nullptr, original) : open_ref(ref, issue, nullptr, original)) {
            return;
        }
        if ((issue.code == "source_changed" || issue.code == "stale_asset_reference" ||
                issue.code == "asset_not_found") &&
            (indexing.valid() || !library_busy())) {
            pending_open = PendingOpen{ref, original};
            if (!indexing.valid()) {
                refresh();
            }
            return;
        }
        notify_catalog_error(issue);
    }

    void CatalogPane::retry_browser_asset(const asset::AssetRef &ref, bool original) {
        diagnostics::Failure issue;
        if (!ref.native_key) {
            if (!open_ref(ref, issue, nullptr, original)) {
                notify_catalog_error(issue);
            }
            return;
        }
        catalog::CatalogQuery request;
        request.source_paths = {ref.source_path};
        request.type_ids = {ref.type_id};
        request.unit_key = ref.object_key;
        request.native_key = ref.native_key;
        do {
            catalog::CatalogPage page;
            if (!catalog.query(selected->installation, page, issue, request)) {
                notify_catalog_error(issue);
                return;
            }
            for (const auto &entry : page.entries) {
                const auto &current = entry.ref;
                if (current.identity != ref.identity || current.source_path != ref.source_path ||
                    current.object_key != ref.object_key || current.ordinal != ref.ordinal ||
                    current.native_key != ref.native_key || current.type_id != ref.type_id) {
                    continue;
                }
                if (!open_entry(entry, issue, nullptr, original)) {
                    notify_catalog_error(issue);
                }
                return;
            }
            request.cursor = page.next_cursor;
        } while (request.cursor);
        application::NotificationCenter::post(application::NotificationLevel::error,
            localization::message("message.service.preview_occurrence_has_changed"));
    }

    bool CatalogPane::open_entry(const catalog::CatalogEntry &entry,
        diagnostics::Failure &failure,
        const source::SourceContext *installation,
        bool original_asset,
        std::optional<std::uint32_t> max_edge,
        std::vector<asset::AssetRef> dependencies) {
        preview::Request request;
        request.dependency_selections = std::move(dependencies);
        if (max_edge) {
            request.max_edge = *max_edge;
        }
        request.origin = preview::AssetOrigin{entry.ref};
        request.previewer_id = default_previewer(entry);
        request.original_asset = original_asset ||
            (entry.record_available &&
                (request.previewer_id.empty() || request.previewer_id == "builtin.preview.data" ||
                    request.previewer_id == "builtin.preview.record"));
        if (request.original_asset) {
            request.previewer_id = "builtin.preview.data";
        } else {
            request.inspect_materials = entry.material_available || entry.scene_available || entry.model_available;
        }
        if (!request.previewer_id.empty() && !request.original_asset &&
            !preview::load_factory_configuration(
                preview_config, request.previewer_id, request.configuration, failure)) {
            return false;
        }
        if (request.previewer_id == "builtin.preview.scene" && !request.original_asset) {
            auto &geometry = request.configuration.values["stream_map_geometry"];
            if (entry.scene_available && geometry.is_null()) {
                geometry = true;
            }
            auto &mips = request.configuration.values["map_material_mips"];
            if (mips.is_null()) {
                mips = true;
            }
        }
        if (request.previewer_id == "builtin.preview.image") {
            request.configuration.values["decode_images"] = true;
        }
        const auto name = entry.display_names
            ? asset::preferred_display_name(*entry.display_names, entry.name, language)
            : entry.name;
        return publish_preview(
            installation ? *installation : selected->installation, std::move(request), name, failure);
    }

    bool CatalogPane::open_id(std::string_view id,
        diagnostics::Failure &failure,
        std::optional<std::uint32_t> max_edge,
        std::span<const std::string> dependencies) {
        catalog::CatalogEntry entry;
        if (!asset(id, entry, failure)) {
            return false;
        }
        std::vector<asset::AssetRef> selections;
        selections.reserve(dependencies.size());
        for (const auto &dependency : dependencies) {
            catalog::CatalogEntry selected_entry;
            if (!asset(dependency, selected_entry, failure)) {
                return false;
            }
            selections.push_back(std::move(selected_entry.ref));
        }
        return open_entry(entry, failure, nullptr, false, max_edge, std::move(selections));
    }

    bool CatalogPane::asset(std::string_view id, catalog::CatalogEntry &entry, diagnostics::Failure &failure) const {
        if (!selected) {
            failure = {"no_source", "Select a source before opening an asset."};
            return false;
        }
        return catalog.asset(selected->installation, id, entry, failure);
    }

    bool CatalogPane::open_ref(const asset::AssetRef &reference,
        diagnostics::Failure &failure,
        const source::SourceContext *installation,
        bool original) {
        if (!installation && selected) {
            installation = &selected->installation;
        }
        if (!installation) {
            failure = {"no_source", "Select the source that owns this reference"};
            return false;
        }
        catalog::CatalogEntry entry;
        // 此处只解析目录项，来源观察由与普通模型相同的预览入口在打开时核验。
        catalog::ReadSession view;
        if (!catalog.read_session(*installation, view, failure) || !view.asset(reference.asset_id, entry, failure)) {
            return false;
        }
        if (entry.ref != reference) {
            failure = {"stale_asset_reference", "The current catalog entry differs from the frozen reference"};
            return false;
        }
        return open_entry(entry, failure, installation, original);
    }

    bool CatalogPane::search(std::string_view source,
        std::string_view text,
        std::optional<std::vector<std::string>> requested_types,
        diagnostics::Failure &failure) {
        if (changing.valid()) {
            failure = {"source_busy", localization::message("ui.Main.querying_assets")};
            return false;
        }
        auto &assets = views.front();
        if (text.size() >= assets.filter.size()) {
            failure = {"invalid_parameters", "Asset search exceeds the supported UTF-8 input length"};
            return false;
        }
        if (!source.empty() &&
            std::ranges::find(installed.folders, source, &source::InstallationFolder::id) == installed.folders.end()) {
            failure = {"unknown_source", std::string(source)};
            return false;
        }
        if (source.empty() && !selected && !selecting.valid()) {
            failure = {"no_source", "Select a source before searching the asset catalog"};
            return false;
        }
        assets.filter.fill(0);
        std::ranges::copy(text, assets.filter.begin());
        assets.search_text = text;
        assets.types = std::move(requested_types);
        assets.error = {};
        library_error = {};
        if (!source.empty() && (!selected || source != selected->id)) {
            activate(std::string(source));
        } else if (!selecting.valid()) {
            query(View::assets);
        }
        return true;
    }

    void CatalogPane::draw_library() {
        const float width = ImGui::GetContentRegionAvail().x;
        const auto label = text("ui.GameLibraryPane.add_folder");
        const auto &style = ImGui::GetStyle();
        const float actions = ImGui::CalcTextSize(label.c_str()).x + style.FramePadding.x * 2.0F + style.ItemSpacing.x +
            ImGui::GetFrameHeight();
        if (width > actions) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + width - actions);
        }
        ImGui::BeginDisabled(library_busy());
        if (ui::primary_button(label.c_str())) {
            folder = FolderDialog::open();
        }
        ImGui::SameLine();
        if (ui::tool_button(
                "##load-library", ui::Icon::refresh, text("ui.GameLibraryPane.refresh_installation_list").c_str())) {
            change_source({.action = application::SourceAction::load});
        }
        ImGui::EndDisabled();
        if ((selecting.valid() || index_notice ||
                (changing.valid() && source_action != application::SourceAction::remove)) &&
            ImGui::Button(text("ui.GameLibraryPane.cancel_operation").c_str())) {
            if (selecting.valid()) {
                selecting.cancel();
            } else if (index_notice) {
                index_notice.update({.cancelling = true});
                if (indexing.valid()) {
                    indexing.cancel();
                } else {
                    views.front().querying.cancel();
                }
            } else {
                changing.cancel();
            }
        }
        if (installed.folders.empty() && !library_busy()) {
            ui::heading(text("ui.GameLibraryPane.no_game_folders_added").c_str(), ui::body_size);
        }
        for (const auto &installation : installed.folders) {
            draw_library_card(installation);
        }
        draw_library_dialogs();
    }

    void CatalogPane::draw_library_card(const source::InstallationFolder &installation) {
        const bool active = selected && selected->folder_id == installation.id;
        const float scale = ImGui::GetFontSize() / ui::body_size;
        ImGui::PushID(installation.id.c_str());
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 7.0F * scale);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
        ImGui::PushStyleColor(ImGuiCol_Border, ImGui::GetStyleColorVec4(active ? ImGuiCol_NavCursor : ImGuiCol_Border));
        if (ImGui::BeginChild("##installation",
                {},
                ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                ImGuiWindowFlags_NoScrollbar)) {
            const auto action = text(active ? "ui.GameLibraryPane.current_game" : "ui.GameLibraryPane.browse_assets");
            const float action_width = ImGui::CalcTextSize(action.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0F +
                ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x;
            if (ImGui::BeginTable("##installation-details", 2, ImGuiTableFlags_NoSavedSettings)) {
                ImGui::TableSetupColumn("##name", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("##actions", ImGuiTableColumnFlags_WidthFixed, action_width);
                ImGui::TableNextColumn();
                ui::icon(ui::Icon::game);
                ImGui::SameLine();
                ImGui::BeginGroup();
                ImGui::TextUnformatted(installation.display_name.c_str());
                std::string root;
                diagnostics::Failure conversion;
                if (io::encode_path(installation.root, root, conversion)) {
                    ui::detail(root.c_str());
                } else {
                    ui::detail(localization::render(conversion.message, language).c_str());
                }
                for (const auto &issue : installation.diagnostics) {
                    ui::detail(localization::render(issue.message, language).c_str());
                }
                ImGui::EndGroup();
                ImGui::TableNextColumn();
                if (active) {
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextDisabled("%s", action.c_str());
                } else {
                    ImGui::BeginDisabled(library_busy());
                    if (ImGui::Button(action.c_str())) {
                        activate(installation.id);
                    }
                    ImGui::EndDisabled();
                }
                ImGui::SameLine();
                ImGui::BeginDisabled(library_busy());
                if (ui::tool_button("##manage-installation",
                        ui::Icon::more,
                        text("ui.GameLibraryPane.manage_installation_folder").c_str())) {
                    ImGui::OpenPopup("##installation-actions");
                }
                ImGui::EndDisabled();
                if (ImGui::BeginPopup("##installation-actions")) {
                    if (ImGui::MenuItem(text("ui.GameLibraryPane.rename").c_str())) {
                        dialog_source = installation.id;
                        rename_draft = installation.display_name;
                        open_rename = true;
                    }
                    if (ImGui::MenuItem(text("ui.GameLibraryPane.rescan_folder").c_str())) {
                        change_source({.action = application::SourceAction::update, .id = installation.id});
                    }
                    if (ImGui::MenuItem(text("ui.GameLibraryPane.relocate").c_str())) {
                        relocate_target = installation.id;
                        folder = FolderDialog::open();
                    }
                    ImGui::Separator();
                    if (ImGui::MenuItem(text("ui.GameLibraryPane.remove_installation_registration_archive").c_str())) {
                        dialog_source = installation.id;
                        open_remove = true;
                    }
                    ImGui::EndPopup();
                }
                ImGui::EndTable();
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();
        ImGui::PopID();
    }

    void CatalogPane::draw_library_dialogs() {
        const auto rename = text("ui.GameLibraryPane.rename_installation_folder") + "###rename-installation";
        if (std::exchange(open_rename, false)) {
            ImGui::OpenPopup(rename.c_str());
        }
        if (ImGui::BeginPopupModal(rename.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ui::field_label(text("ui.GameLibraryPane.installation_folder_display_name").c_str());
            if (ImGui::IsWindowAppearing()) {
                ImGui::SetKeyboardFocusHere();
            }
            const bool enter =
                ImGui::InputText("##installation-name", &rename_draft, ImGuiInputTextFlags_EnterReturnsTrue);
            const bool valid = rename_draft.find_first_not_of(" \t\r\n") != std::string::npos;
            ImGui::BeginDisabled(!valid || library_busy());
            if ((ui::primary_button(text("ui.GameLibraryPane.rename").c_str()) || enter) && valid && !library_busy()) {
                change_source({.action = application::SourceAction::rename, .id = dialog_source, .name = rename_draft});
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button(text("ui.CharactersPane.cancel").c_str())) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }

        const auto remove =
            text("message.library-controller.remove_installation_registration") + "###remove-installation";
        if (std::exchange(open_remove, false)) {
            ImGui::OpenPopup(remove.c_str());
        }
        if (ImGui::BeginPopupModal(remove.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            const auto entry = std::ranges::find(installed.folders, dialog_source, &source::InstallationFolder::id);
            if (entry != installed.folders.end()) {
                ImGui::TextUnformatted(entry->display_name.c_str());
            }
            ImGui::BeginDisabled(entry == installed.folders.end() || library_busy());
            if (ImGui::Button(text("ui.GameLibraryPane.remove_installation_registration_archive").c_str())) {
                change_source({.action = application::SourceAction::remove, .id = dialog_source});
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button(text("ui.CharactersPane.cancel").c_str())) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    void CatalogPane::commit_search(View view) {
        auto &results = views[static_cast<std::size_t>(view)];
        std::string_view draft(results.filter.data());
        const auto first = draft.find_first_not_of(" \t");
        draft = first == std::string_view::npos ? std::string_view{}
                                                : draft.substr(first, draft.find_last_not_of(" \t") - first + 1);
        if (results.search_text != draft) {
            if (view == View::ui) {
                auto &here = lua_path.back();
                if (results.search_text.empty()) {
                    here.page = results.page.page_number;
                    here.scroll = lua_scroll;
                }
                results.search_text = draft;
                refresh_lua_rows(results, draft.empty() ? here.page : 1, draft.empty() ? here.scroll : 0);
            } else {
                results.search_text = draft;
                query(view);
            }
        }
    }

    void CatalogPane::draw_search(View view, const char *hint) {
        auto &results = views[static_cast<std::size_t>(view)];
        const auto chosen = [&results](const AssetTypeChoice &type) {
            return results.types && type.selected(*results.types);
        };
        const auto active = view == View::assembly
            ? int(results.filter_characters) + int(results.filter_weapons)
            : std::ranges::count_if(asset_types.choices(), chosen);
        const auto count_label = active ? " · " + std::to_string(active) : std::string{};
        const auto filter_label =
            localization::render(localization::message("ui.AssemblyPane.filter", {count_label}), language) +
            "###filter";
        const bool show_filter = view == View::assets || view == View::assembly;
        const float content_width = ImGui::GetContentRegionAvail().x;
        const auto filter_width =
            show_filter ? ui::toolbar_button_width(filter_label.c_str()) + ImGui::GetStyle().ItemSpacing.x : 0.0F;
        ImGui::BeginDisabled(!selected);
        const bool entered = ui::search_field("##asset-filter",
            hint,
            results.filter,
            ui::asset_search_height,
            std::max(ImGui::GetFontSize() * 2.0F, content_width - filter_width));
        const bool left = ImGui::IsItemDeactivatedAfterEdit();
        bool changed = false;
        if (show_filter) {
            ImGui::SameLine();
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                {ImGui::GetStyle().FramePadding.x,
                    (ui::asset_search_height - ui::body_size) * ImGui::GetFontSize() / (2.0F * ui::body_size)});
            if (ui::toolbar_button(ui::Icon::filter, filter_label.c_str(), active || ImGui::IsPopupOpen("##types"))) {
                results.type_search.fill(0);
                ImGui::OpenPopup("##types");
            }
            ImGui::PopStyleVar();
            const auto edge = ImGui::GetItemRectMax();
            ImGui::SetNextWindowPos({edge.x, edge.y + 4.0F}, ImGuiCond_Appearing, {1.0F, 0.0F});
            if (ImGui::BeginPopup("##types")) {
                const float width = std::max(ImGui::GetFontSize() * 6.0F,
                    std::min(ImGui::GetFontSize() * 15.0F, content_width - 2.0F * ImGui::GetStyle().WindowPadding.x));
                changed = draw_filters(view, results, width);
                ImGui::EndPopup();
            }
        }
        ImGui::EndDisabled();
        if (changed) {
            results.search_text = results.filter.data();
            query(view);
        } else if (entered || left) {
            commit_search(view);
        }
    }

    bool CatalogPane::draw_filters(View view, Results &results, float width) {
        if (view == View::assembly) {
            bool changed = ui::checkbox(text("ui.AssemblyPane.character").c_str(), results.filter_characters);
            changed |= ui::checkbox(text("ui.AssemblyPane.weapon").c_str(), results.filter_weapons);
            ImGui::BeginDisabled(!results.filter_characters && !results.filter_weapons);
            if (ImGui::Button(text("ui.AssetPane.clear_filters").c_str())) {
                results.filter_characters = results.filter_weapons = false;
                changed = true;
            }
            ImGui::EndDisabled();
            return changed;
        }

        ui::search_field(
            "##type-search", text("ui.AssetPane.search_types").c_str(), results.type_search, ui::control_height, width);
        const auto filter = fold_type_search(results.type_search.data());
        const auto *counts = matching_type_counts(results);
        const auto matches = [&](const AssetTypeChoice &type) {
            return type.matches(filter) &&
                (!counts || counts->sum(type.types) || (results.types && type.selected(*results.types)));
        };
        const auto visible = std::ranges::count_if(asset_types.choices(), matches);
        bool changed = false;
        if (!visible) {
            ui::detail(text("ui.AssetPane.no_matching_types").c_str());
        } else if (ImGui::BeginChild("##type-options",
                       {width,
                           ImGui::GetFrameHeightWithSpacing() *
                               static_cast<float>(std::min<std::ptrdiff_t>(8, visible))})) {
            if (ImGui::BeginTable("##choices", 2)) {
                ImGui::TableSetupColumn("##type", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("##count", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("00000000").x);
                for (const auto &type : asset_types.choices()) {
                    if (!matches(type)) {
                        continue;
                    }
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::PushID(type.id.c_str());
                    bool checked = results.types && type.selected(*results.types);
                    const auto label = type.label + "###choice";
                    if (ui::checkbox(label.c_str(), checked)) {
                        if (!results.types) {
                            results.types.emplace();
                        }
                        std::erase_if(*results.types, [&](const auto &id) {
                            return std::ranges::find(type.types, id) != type.types.end();
                        });
                        if (checked) {
                            results.types->insert(results.types->end(), type.types.begin(), type.types.end());
                        }
                        if (results.types->empty()) {
                            results.types.reset();
                        }
                        changed = true;
                    }
                    ImGui::SetItemTooltip("%s", type.label.c_str());
                    ImGui::PopID();
                    if (ImGui::TableSetColumnIndex(1)) {
                        const auto count = counts ? std::to_string(counts->sum(type.types)) : "—";
                        const auto gap = ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(count.c_str()).x;
                        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0F, gap));
                        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2.0F * ImGui::GetFontSize() / ui::body_size);
                        ImGui::TextDisabled("%s", count.c_str());
                    }
                }
                ImGui::EndTable();
            }
        }
        if (visible) {
            ImGui::EndChild();
        }
        ImGui::BeginDisabled(!results.types);
        if (ImGui::Button(text("ui.AssetPane.clear_filters").c_str())) {
            results.types.reset();
            changed = true;
        }
        ImGui::EndDisabled();
        return changed;
    }

    void CatalogPane::draw_asset_actions(View view, const catalog::CatalogEntry &entry) {
        if (!ImGui::BeginPopupContextItem()) {
            return;
        }
        auto &results = views[static_cast<std::size_t>(view)];
        const auto &selection = results.selection;
        if (ImGui::MenuItem(text("ui.ExportDialog.export_assets").c_str())) {
            exporting::Scope scope;
            scope.kind = exporting::ScopeKind::references;
            scope.references = {entry.ref};
            export_asset(selected->installation, std::move(scope));
        }
        if (view != View::assembly && !selection.empty()) {
            const auto label = text("ui.Workspace.export_selection") + " (" + std::to_string(selection.size()) + ")";
            if (ImGui::MenuItem(label.c_str())) {
                exporting::Scope scope;
                scope.kind = exporting::ScopeKind::references;
                scope.references = selection;
                export_asset(selected->installation, std::move(scope));
            }
        }
        if (view != View::assembly && results.displayed_query && results.page.matched &&
            ImGui::MenuItem(text("ui.Workspace.export_matching_assets").c_str())) {
            exporting::Scope scope;
            if (view == View::ui) {
                scope.kind = exporting::ScopeKind::references;
                for (const auto &row : lua_rows) {
                    if (row.file) {
                        scope.references.push_back(results.page.entries[*row.file].ref);
                    }
                }
            } else {
                scope.query = *results.displayed_query;
                scope.query.cursor.reset();
                scope.query.include_summary = false;
                scope.generation = results.page.status.generation;
            }
            export_asset(selected->installation, std::move(scope));
        }
        if (entry.model_available && ImGui::MenuItem(text("ui.ExportDialog.select_binding_model").c_str())) {
            results.error = {};
            if (!bind_export(entry.ref, results.error)) {
                notify_catalog_error(results.error);
            }
        }
        if (entry.record_available) {
            const auto previewer = default_previewer(entry);
            const bool specialized =
                !previewer.empty() && previewer != "builtin.preview.data" && previewer != "builtin.preview.record";
            if ((view == View::ui || view == View::particles || specialized) &&
                ImGui::MenuItem(text("ui.DataPreview.open_original").c_str())) {
                open_browser_asset(entry.ref, true, &entry);
            }
        }
        asset_menu(*selected, entry);
        ImGui::EndPopup();
    }

    void CatalogPane::draw_asset_row(View view, const catalog::CatalogEntry &entry, float height) {
        auto &results = views[static_cast<std::size_t>(view)];
        auto &selection = results.selection;
        ImGui::PushID(entry.ref.asset_id.c_str());
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        const auto name = asset::display_name(view == View::maps && entry.display_names
                ? asset::preferred_display_name(*entry.display_names, entry.name, language)
                : entry.name);
        const auto label = name + "###asset";
        const auto mark = std::ranges::find(selection, entry.ref);
        if (ui::selectable_row(label.c_str(),
                mark != selection.end(),
                ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_SpanAllColumns,
                height)) {
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                open_browser_asset(entry.ref, view == View::ui, &entry);
            } else if (!ImGui::GetIO().KeyCtrl) {
                selection = {entry.ref};
            } else if (mark == selection.end()) {
                selection.push_back(entry.ref);
            } else {
                selection.erase(mark);
            }
        }
        draw_asset_actions(view, entry);
        if (view == View::ui && ImGui::IsItemClicked()) {
            lua_path.back().selected_child.clear();
        }
        ImGui::SetItemTooltip("%s", entry.name.c_str());
        if (view != View::maps && view != View::ui) {
            ImGui::TableSetColumnIndex(1);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (height - ImGui::GetTextLineHeight()) / 2.0F);
            const auto detail = asset_types.label(entry.ref.type_id, entry.type_name);
            ImGui::TextDisabled("%.*s", static_cast<int>(detail.size()), detail.data());
            ImGui::SetItemTooltip("%.*s", static_cast<int>(detail.size()), detail.data());
        }
        ImGui::PopID();
    }

    void CatalogPane::draw(View view) {
        auto &results = views[static_cast<std::size_t>(view)];
        const auto &page = results.page;
        const bool map_view = view == View::maps;
        const bool ui_view = view == View::ui;
        const bool assembly_view = view == View::assembly;
        const auto search_hint = view == View::particles ? "ui.AssetPane.search_particles"
            : map_view                                   ? "ui.AssetPane.search_map_names"
            : ui_view                                    ? "ui.AssetPane.search_lua"
            : assembly_view                              ? "ui.AssemblyPane.search_characters_weapons_or_attachments"
                                                         : "ui.AssetPane.search_asset_names";
        draw_search(view, text(search_hint).c_str());
        if (ui_view && lua_path.size() > 1) {
            draw_lua_path(results);
        }
        const float scale = ImGui::GetFontSize() / ui::body_size;
        const float line = ImGui::GetTextLineHeight();
        const float height = 2.0F * line;
        const float padding = 3.0F * scale;
        const auto total = total_pages(page);
        const auto pager = ui::PageEditor::measure(results.requested_page.value_or(page.page_number), total, language);
        const float footer_spacing = ImGui::GetStyle().ItemSpacing.y + 8.0F * scale;
        const float row_height = (assembly_view ? std::max(height, ImGui::GetFrameHeight()) : height) + 2.0F * padding;
        const float body = ImGui::GetContentRegionAvail().y - footer_spacing - (line + 2.0F * padding);
        const auto rows_for_pager = [&](float pager_height) {
            return static_cast<std::uint32_t>(
                std::clamp(std::floor((body - pager_height) / row_height), 1.0F, 1000.0F));
        };
        auto visible_rows = rows_for_pager(pager.height);
        if (total) {
            // 预计新页数的换行高度，一次确定容量，避免连续重定位让原首行离开当前页。
            visible_rows = rows_for_pager(ImGui::GetFrameHeight());
            for (;;) {
                const auto projected =
                    ui::PageEditor::measure(page.page_number, page_count(page.matched, visible_rows), language);
                const auto capacity = rows_for_pager(projected.height);
                if (capacity >= visible_rows) {
                    break;
                }
                visible_rows = capacity;
            }
        }
        const float footer = pager.height + footer_spacing;
        fit_page(view, visible_rows);
        const bool directory_available = index_directory_ready && index_directory_ready->load();
        if (!results.pending_query && (!library_busy() || directory_available)) {
            query(view);
        }
        if (!selected && installed.folders.empty() && !library_busy()) {
            ui::detail(text("ui.GameLibraryPane.no_game_folders_added").c_str());
        }

        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {ImGui::GetStyle().CellPadding.x, padding});
        if (ImGui::BeginTable("assets",
                map_view || ui_view ? 1 : 2,
                ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_NoBordersInBody |
                    ImGuiTableFlags_BordersInnerH,
                {0.0F, -footer})) {
            if (results.scroll_to_top) {
                ImGui::SetScrollY(0.0F);
                results.scroll_to_top = false;
            }
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn(text("ui.AssemblyPane.name").c_str(), ImGuiTableColumnFlags_WidthStretch);
            if (!map_view && !ui_view) {
                const float available = ImGui::GetContentRegionAvail().x;
                const float width = std::min(86.0F * scale, available * 0.32F);
                ImGui::TableSetupColumn(text("ui.AssemblyPane.type").c_str(), ImGuiTableColumnFlags_WidthFixed, width);
            }
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TableHeadersRow();
            ImGui::PopStyleColor();
            if (selected && ui_view) {
                draw_lua_rows(results, height);
            }
            if (results.displayed_query && !busy(view) && (ui_view ? lua_rows.empty() : page.entries.empty())) {
                ImGui::TableNextColumn();
                ui::detail(text(map_view ? "ui.AssetPane.no_matching_maps"
                        : ui_view        ? "ui.AssetPane.no_matching_lua"
                        : assembly_view  ? "ui.AssemblyPane.no_matching_assemblies"
                                         : "ui.AssetPane.no_matching_assets")
                        .c_str());
            }
            if (selected && assembly_view) {
                for (const auto &entry : page.entries) {
                    assembly.draw_browser_row(*selected, entry, language, height, [&] {
                        draw_asset_actions(view, entry);
                    }, [&](const asset::AssetRef &part) {
                        open_browser_asset(part, false);
                    });
                }
            } else if (selected && !ui_view) {
                ImGuiListClipper clip;
                clip.Begin(static_cast<int>(page.entries.size()));
                while (clip.Step()) {
                    for (int index = clip.DisplayStart; index < clip.DisplayEnd; ++index) {
                        draw_asset_row(view, page.entries[index], height);
                    }
                }
            }
            ImGui::EndTable();
        }
        ImGui::PopStyleVar();

        ImGui::Separator();
        const bool querying = results.querying.valid();
        const auto target = results.pager.draw(pager,
            page.page_number,
            total,
            results.requested_page,
            !querying && (ui_view ? page.page_number > 1 : page.previous_cursor.has_value()),
            !querying && (ui_view ? page.page_number < total.value_or(0) : page.next_cursor.has_value()) &&
                page.page_number < UINT32_MAX,
            selected && results.displayed_query && (!querying || results.requested_page),
            language);
        if (target) {
            if (ui_view) {
                set_lua_page(results, *target);
            } else {
                query(view, *target, true);
            }
        }
    }
}
