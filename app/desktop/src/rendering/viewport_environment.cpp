#include "tasks/transfer_tasks.hpp"
#include "tasks/outcome.hpp"
#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "viewport_item.hpp"
#include "environment_input.hpp"
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <QFile>
#include <QFileInfo>
#include <algorithm>

namespace qcodex::desktop {
    UiText ViewportItem::environment_name() const {
        return environment_path.isEmpty()
            ? qcodex::desktop::ui_message("message.viewport-environment.studio_small_09_built_in")
            : QFileInfo(environment_path).fileName();
    }
    void ViewportItem::loadEnvironment(const QUrl &url) {
        if (!url.isLocalFile()) {
            return;
        }
        replace_environment(url.toLocalFile());
    }
    void ViewportItem::defaultEnvironment() {
        replace_environment({});
    }
    void ViewportItem::replace_environment(QString path) {
        ++environment_epoch;
        environment_task.cancel();
        environment_path = std::move(path);
        this->environment.reset();
        environment_error_text.clear();
        is_preparing_environment = environment_requested = false;
        environment_force = true;
        save_view_preferences();
        cancel_materials(true);
        emit environmentChanged();
        emit materialChanged();
        update();
    }
    std::shared_ptr<const render::Environment> ViewportItem::frame_environment() const {
        if (map_scene_active() && environment_path.isEmpty()) {
            return {};
        }
        return environment;
    }
    void ViewportItem::prepare_environment() {
        if (!bridge || environment_requested || (map_scene_active() && environment_path.isEmpty()) ||
            (!environment_force && !viewport_lighting.environment_enabled())) {
            return;
        }
        std::erase_if(environment_tasks, [](const auto &task) {
            return task.ready();
        });
        const auto epoch = environment_epoch;
        const auto path = environment_path;
        environment_requested = true;
        is_preparing_environment = true;
        environment_error_text.clear();
        emit environmentChanged();
        const auto task = bridge->executor().launch(jobs::Lane::cpu,
            "background",
            [path, cpu = bridge->executor().memory_budget()](
                jobs::TaskContext &context) -> tasks::Result<std::shared_ptr<const render::Environment>> {
            std::optional<std::filesystem::path> input;
            if (!path.isEmpty()) {
                input = std::filesystem::path(path.toStdWString());
            }
            qcodex::render::EnvironmentInput value;
            if (diagnostics::Failure value_failure;
                !load_environment(input, cpu, value, value_failure, context.stop_token())) {
                return value_failure;
            }
            return std::move(value.environment);
        });
        environment_task = task.view();
        environment_tasks.push_back(environment_task);
        consume_gui(task, this, [this, epoch](tasks::Result<std::shared_ptr<const render::Environment>> result) {
            if (epoch != environment_epoch) {
                return;
            }
            is_preparing_environment = false;
            if (result) {
                this->environment = std::move(result).value();
                environment_error_text.clear();
                cancel_materials(true);
                emit materialChanged();
            } else if (result.error().kind != diagnostics::FailureKind::cancelled) {
                environment_error_text = task_error(result.error(),
                    ui_message("message.viewport-environment.environment_preparation_did_not_publish_data"),
                    false);
            }
            emit environmentChanged();
            update();
        });
    }
} // namespace qcodex::desktop
