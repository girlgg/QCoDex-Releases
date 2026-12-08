#include <qcodex/application/preview.hpp>
#include <qcodex/measurement/scope.hpp>
#include "tasks/outcome.hpp"
#include "localization/message.hpp"
#include "asset_loader.hpp"
#include "installation_identity.hpp"
#include "tasks/transfer_tasks.hpp"
#include <qcodex/diagnostics/cancellation.hpp>

namespace qcodex::desktop {
    namespace {
        /// @brief 将提供方实际的阶段与计数投影到当前预览的同一条通知。
        application::NotificationProgress read_progress(const asset::GeometryReadProgress &value) {
            const auto status = [&](const char *id, const char *label, const char *unit = "") {
                auto detail = localization::message(label);
                if (!value.current.empty()) {
                    detail = detail + localization::Text(" · " + value.current);
                }
                return application::NotificationProgress{id, std::move(detail), unit, value.completed, value.total};
            };
            using enum asset::GeometryReadPhase;
            switch (value.phase) {
            case source:
                return status("preview.read.file", "ui.Loading.preview_file", "files");
            case model_geometry:
                return status("preview.read.model", "ui.Loading.preview_model");
            case surfaces:
                return status("preview.read.surfaces", "ui.Loading.preview_surfaces", "surfaces");
            case static_models:
                return status("preview.read.static_models", "ui.Loading.preview_static_models", "models");
            case placements:
                return status("preview.read.placements", "ui.Loading.preview_placements", "placements");
            case dependency_candidates:
                return status("preview.read.dependencies", "ui.Loading.preview_dependencies", "candidates");
            case dependency_directories:
                return status("preview.read.directories", "ui.Loading.preview_directories", "files");
            case materials:
                return status("preview.read.materials", "ui.Loading.preview_materials", "materials");
            case material_inputs:
                return status("preview.read.material_inputs", "ui.Loading.preview_material_inputs", "materials");
            case images:
                return status("preview.read.images", "ui.Loading.preview_images", "images");
            case vertex_inputs:
                return status("preview.read.vertex_inputs", "ui.Loading.preview_vertex_inputs");
            case map_environment:
                return status("preview.read.map_environment", "ui.Loading.preview_map_environment");
            case map_lighting:
                return status("preview.read.map_lighting", "ui.Loading.preview_map_lighting");
            case verification:
                return status("preview.read.verify", "ui.Loading.preview_verify");
            }
            return {};
        }
    }

    struct PreviewLoadState {
        preview::Session session;
        source::SourceContext installation;
        jobs::TaskView preparation;
        jobs::Subscription terminal;
        delegates::Connection events;
        std::shared_ptr<application::Notification> observation;
        std::function<void()> completion;
        std::string name;
        bool preparing = false, done = false;
    };
    void PreviewLoad::cancel() const {
        if (this->state && !this->state->done) {
            this->state->session.cancel();
            this->state->preparation.cancel();
        }
    }
    jobs::TaskView PreviewLoad::task() const {
        return state ? state->preparation : jobs::TaskView{};
    }
    void PreviewLoad::close() const {
        if (this->state) {
            this->state->session.close();
            this->state->preparation.cancel();
        }
    }
    AssetLoader::AssetLoader(const preview::Service &p, jobs::Executor &e, QObject *context)
        : previews(p), executor(e), preparation(e), gui_context(context) {}
    AssetLoader::~AssetLoader() {
        shutdown();
    }
    bool AssetLoader::begin(const source::SourceContext &installation,
        preview::Request request,
        std::shared_ptr<application::Notification> observation,
        const PreviewLoad &previous,
        Started &operation_output,
        diagnostics::Failure &operation_failure) {
        if (closing) {
            operation_failure = diagnostics::Failure{"preview_closed",
                qcodex::localization::message("message.asset-loader.desktop_preview_loader_is_closing")};
            return false;
        }
        const auto *origin = std::get_if<preview::AssetOrigin>(&request.origin);
        if (!origin) {
            operation_failure = diagnostics::Failure{"unsupported_origin",
                qcodex::localization::message(
                    "message.asset-loader.the_native_desktop_loader_accepts_catalog_assets_only")};
            return false;
        }
        auto load = std::make_shared<PreviewLoadState>();
        load->installation = installation;
        load->name = origin->asset.native_key.value_or(origin->asset.asset_id);
        load->observation = std::move(observation);
        const auto old = previous.state;
        auto *previous_session =
            old && same_preview_installation(old->installation, installation) ? &old->session : nullptr;
        load->observation->SetDetail(qcodex::localization::message("message.asset-loader.waiting_for_source_session"));
        preview::Session session;
        if (!application::open_preview(previews,
                installation,
                std::move(request),
                session,
                operation_failure,
                previous_session,
                old && old->done)) {
            return false;
        }
        load->session = std::move(session);
        load->events = load->session.ObserveEvents(
            [weak = std::weak_ptr(load->observation), name = load->name, generation = load->session.generation()](
                const preview::Event &event) {
            if (event.generation != generation) {
                return;
            }
            if (const auto notice = weak.lock()) {
                if (event.kind == preview::Event::Kind::running) {
                    notice->UpdateProgress({"read", {}, {}});
                } else if (event.progress) {
                    if (const auto *phase = std::get_if<asset::GeometryReadProgress>(&*event.progress)) {
                        notice->UpdateProgress(read_progress(*phase));
                        return;
                    }
                    const auto &stream = std::get<asset::StreamProgress>(*event.progress);
                    observe_stream(notice, 0, name, stream);
                    const auto local = stream.phase == asset::StreamPhase::cache;
                    const auto current = notice->Snapshot().progress.stage_id;
                    if (current.starts_with("preview.read.")) {
                        notice->UpdateStep({current + ".stream",
                            localization::message(local ? "ui.Loading.read_cache" : "ui.Loading.read_download"),
                            {{}, {}, "bytes", stream.completed, stream.total}});
                    } else {
                        notice->UpdateProgress({local ? "read.cache" : "read.download",
                            localization::Text(stream.current.empty() ? name : stream.current),
                            "bytes",
                            stream.completed,
                            stream.total});
                    }
                }
            }
        });
        if (!previous_session) {
            previous.close();
        }
        load->observation->SetDocument("preview/" + std::to_string(load->session.id()), load->session.generation());
        operation_output = Started{load, load->session};
        return true;
    }
    void AssetLoader::attach(
        const std::shared_ptr<PreviewLoadState> &load, jobs::TaskView task, std::function<void()> completion) {
        load->preparation = std::move(task);
        observe_job(load->observation, load->preparation);
        load->completion = std::move(completion);
        std::erase_if(states, [](const auto &state) {
            return state.expired();
        });
        states.push_back(load);
        loads.push_back(load);
        load->terminal = load->preparation.observe(
            gui_dispatcher(gui_context), [this, weak = std::weak_ptr<PreviewLoadState>(load)](jobs::Snapshot) {
            if (const auto value = weak.lock()) {
                finish(value);
            }
        });
    }

    void AssetLoader::finish(const std::shared_ptr<PreviewLoadState> &load) {
        if (closing || load->done) {
            return;
        }
        if (load->preparation.outcome().state != jobs::State::succeeded) {
            load->session.close();
        }
        load->done = true;
        load->events.Disconnect();
        load->terminal.reset();
        auto completion = std::move(load->completion);
        std::erase(loads, load);
        const measurement::Association association([&] {
            return measurement::Correlation{std::to_string(load->preparation.id()),
                std::to_string(load->session.id()),
                load->session.generation(),
                0};
        });
        completion();
    }
    void AssetLoader::shutdown() {
        if (closing) {
            return;
        }
        closing = true;
        auto pending = std::move(loads);
        for (const auto &weak : states) {
            if (const auto state = weak.lock()) {
                state->events.Disconnect();
                state->terminal.reset();
                state->session.close();
                state->preparation.cancel();
            }
        }
        states.clear();
        preparation.shutdown();
        for (const auto &load : pending) {
            load->session.wait_idle();
            load->preparation.wait();
            load->done = true;
            complete_notification(load->observation,
                {jobs::State::cancelled, {}},
                qcodex::desktop::ui_message("message.asset-loader.preview_window_closed"));
            load->completion = {};
        }
    }
} // namespace qcodex::desktop
