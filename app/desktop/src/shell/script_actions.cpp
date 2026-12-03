#include <qcodex/io/error.hpp>
#include <qcodex/renderdoc/capture.hpp>
#include "ui_operations.hpp"
#include "workbench_host.hpp"
#include "catalog/catalog_controller.hpp"
#include "preview/media_document.hpp"
#include "rendering/viewport_item.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/measurement/measurement.hpp>
#include <qcodex/application/diagnostics.hpp>
#include <QFileInfo>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSaveFile>
#include <cmath>
#include <limits>

namespace qcodex::desktop {
    namespace {
        using script::Result;
        /// @brief 只验证本适配器读取的有限字段；任意 Qt 属性与反射参数仍由实际目标处理。
        bool validate_parameters(std::string_view name, const QJsonObject &parameters, diagnostics::Failure &failure) {
            const auto invalid = [&](const QString &key) {
                failure = {"invalid_parameters", "Invalid UI parameter: " + key.toStdString()};
                return false;
            };
            const auto text = [&](const char *key, bool required = false) {
                const auto value = parameters.value(key);
                return (value.isUndefined() && !required) || value.isString() || invalid(key);
            };
            const auto number = [&](const char *key, bool integral = false, bool nonnegative = false) {
                const auto value = parameters.value(key);
                if (value.isUndefined()) {
                    return true;
                }
                const auto n = value.toDouble(std::numeric_limits<double>::quiet_NaN());
                return (value.isDouble() && std::isfinite(n) && (!integral || std::trunc(n) == n) &&
                           (!nonnegative || n >= 0) && (!integral || (n >= INT_MIN && n <= INT_MAX))) ||
                    invalid(key);
            };
            if (!number("timeoutMs", true)) {
                return false;
            }
            if (name == "desktop.open") {
                if (!text("kind", true) || !text("asset", true) || !number("lod", true, true) ||
                    !number("maxEdge", true)) {
                    return false;
                }
            }
            if (name == "desktop.view") {
                if (!text("camera") || !number("surfaceMode", true) || !number("displayFlags", true) ||
                    !number("axis", true)) {
                    return false;
                }
                for (const auto *key : {"x", "y", "z", "seconds"}) {
                    if (!number(key)) {
                        return false;
                    }
                }
            }
            if (name == "measurement.start") {
                return text("directory", true) && text("tools") && text("label");
            }
            if (name == "desktop.query") {
                if (!text("search") || !text("source")) {
                    return false;
                }
                const auto types = parameters.value("types");
                if (!types.isUndefined()) {
                    if (!types.isArray()) {
                        return invalid("types");
                    }
                    for (const auto &item : types.toArray()) {
                        if (!item.isString()) {
                            return invalid("types");
                        }
                    }
                }
            }
            if (name == "desktop.wait" || name == "wait" || name == "desktop.screenshot" || name == "screenshot" ||
                name == "renderdoc.capture") {
                if (!text("phase") || !text("asset")) {
                    return false;
                }
                for (const auto *key : {"generation", "viewRevision", "afterFrame"}) {
                    const auto value = parameters.value(key);
                    if (!value.isUndefined()) {
                        const auto n = value.toDouble(-1);
                        if (!value.isDouble() || !std::isfinite(n) || n < 0 || std::trunc(n) != n ||
                            n >= 18446744073709551616.0) {
                            return invalid(key);
                        }
                    }
                }
            }
            if (name == "desktop.screenshot" || name == "screenshot" || name == "renderdoc.capture") {
                if (!text("path", true) || !text("screenshot")) {
                    return false;
                }
            }
            return true;
        }
        /// @brief 在真实 Qt 呈现边界读取业务生产者的完整报告；界面值直接传递。
        QJsonValue presented_value(const Result &result) {
            if (!result.encoded_value) {
                return result.value;
            }
            return QJsonDocument::fromJson(QByteArray("[") + QByteArray::fromStdString(*result.encoded_value) + "]")
                .array()
                .at(0);
        }
        std::string metadata_text(const QJsonValue &value) {
            const auto bytes = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
            return bytes.mid(1, bytes.size() - 2).toStdString();
        }
        QJsonObject frame(QObject *object) {
            return QJsonObject::fromVariantMap(object->property("frameState").toMap());
        }
        bool property_exists(QObject *object, const char *name) {
            return object && object->metaObject()->indexOfProperty(name) >= 0;
        }
    } // namespace
    script::Result UiOperations::execute_operation(
        const std::string &name, const QJsonObject &p, const script::Context &context) {
        const auto complete = [&](Result result) {
            observations.erase(context.task_id);
            return result;
        };
        auto executed = [&]() -> script::Result {
            if (diagnostics::Failure failure; !validate_parameters(name, p, failure)) {
                return failure;
            }

            if (p.contains("timeoutMs")) {
                const auto timeout = p.value("timeoutMs").toInt();
                if (timeout < 1 || timeout > 1800000) {
                    return Result::failure("invalid_parameters", "timeoutMs must be 1–1800000");
                }
            }
            if (name == "desktop.open") {
                const auto kind = p.value("kind").toString().toStdString();
                if (kind != "model" && kind != "material" && kind != "image" && kind != "map") {
                    return Result::failure("invalid_parameters", "Unknown desktop preview kind");
                }
                if (p.value("asset").toString().toStdString().empty()) {
                    return Result::failure("invalid_parameters", "An asset ID is required");
                }
                if (p.contains("lod") && p.value("lod").toInt() < 0) {
                    return Result::failure("invalid_parameters", "lod must be nonnegative");
                }
                if (p.contains("maxEdge")) {
                    const auto edge = p.value("maxEdge").toInt();
                    if (edge < 64 || edge > 8192) {
                        return Result::failure("invalid_parameters", "maxEdge must be 64–8192");
                    }
                }
            }
            if (name == "desktop.view" && p.contains("camera")) {
                const auto camera = p.value("camera").toString().toStdString();
                if (camera != "frame" && camera != "align" && camera != "orbit" && camera != "pan" &&
                    camera != "dolly" && camera != "look" && camera != "move" && camera != "near_clip") {
                    return Result::failure("invalid_parameters", "Unknown viewport camera action");
                }
                if (camera == "near_clip" &&
                    (!p.contains("x") || p.value("x").toDouble() <= 0 ||
                        p.value("x").toDouble() > std::numeric_limits<float>::max())) {
                    return Result::failure("invalid_parameters", "near_clip requires a positive distance x in metres");
                }
            }
            if (name == "renderdoc.status") {
                std::string output;
                diagnostics::Failure failure;
                if (!application::capture_status(
                        {measurement, diagnostic, QCoreApplication::applicationVersion().toStdString()},
                        output,
                        failure)) {
                    return failure;
                }
                return Result::encoded(true, std::move(output));
            }
            if (name == "measurement.start") {
                std::filesystem::path directory, tools;
                diagnostics::Failure path_failure;
                if (!io::decode_path(p.value("directory").toString().toStdString(), directory, path_failure) ||
                    !io::decode_path(p.value("tools").toString("").toStdString(), tools, path_failure)) {
                    return path_failure;
                }
                application::MeasurementRequest request{p.value("label").toString("").toStdString(), directory, tools};
                request.metadata.object_json =
                    metadata_text(p.contains("object") ? p.value("object") : QJsonValue{QJsonObject{}});
                request.metadata.configuration_json =
                    metadata_text(p.contains("configuration") ? p.value("configuration") : QJsonValue{QJsonObject{}});
                std::string output;
                if (diagnostics::Failure failure; !application::start_measurement(
                        {measurement, diagnostic, QCoreApplication::applicationVersion().toStdString()},
                        request,
                        output,
                        failure)) {
                    return failure;
                }
                return Result::encoded(true, std::move(output));
            }
            if (name == "measurement.stop" || name == "measurement.report") {
                std::string output;
                diagnostics::Failure failure;
                const bool success = name == "measurement.stop"
                    ? application::stop_measurement(measurement, output, failure)
                    : application::write_measurement(measurement, output, failure);
                auto result = success ? Result{true} : Result{failure};
                result.encoded_value = std::move(output);
                return result;
            }
            auto request = p;
            request["op"] = QString::fromStdString(name);
            const bool screenshot = name == "desktop.screenshot" || name == "screenshot";
            const bool gpu_capture = name == "renderdoc.capture";
            const bool waiting = name == "desktop.wait" || name == "wait" || screenshot || gpu_capture ||
                name == "desktop.open" || name == "desktop.query";
            if (name == "desktop.close") {
                QJsonValue read_1;
                if (diagnostics::Failure read_1_failure; !execute({{"op", "quit"}}, read_1, read_1_failure)) {
                    return read_1_failure;
                }
                return {true, std::move(read_1)};
            }
            if (name == "desktop.view") {
                QObject *read_2;
                if (diagnostics::Failure read_2_failure; !target(request.value("target"), read_2, read_2_failure)) {
                    return read_2_failure;
                }
                auto *viewport = qobject_cast<ViewportItem *>(read_2);
                if (!viewport) {
                    return Result::failure("invalid_target", "desktop.view requires a viewport");
                }
                if (p.contains("surfaceMode")) {
                    viewport->set_surface_mode(p.value("surfaceMode").toInt());
                }
                if (p.contains("displayFlags")) {
                    viewport->set_display_flags(p.value("displayFlags").toInt());
                }
                const auto camera = p.value("camera").toString("").toStdString();
                if (camera == "frame") {
                    viewport->frameCamera();
                } else if (camera == "align") {
                    viewport->alignCamera(p.value("axis").toInt(0));
                } else if (!camera.empty()) {
                    viewport->cameraInput(QString::fromStdString(camera == "dolly" ? "zoom"
                                                  : camera == "move"               ? "fly"
                                                                                   : camera),
                        p.value("x").toDouble(),
                        p.value("y").toDouble(),
                        p.value("z").toDouble(),
                        p.value("seconds").toDouble());
                }
                viewport->update();
                this->host.request_frame();
                return {true, frame(viewport)};
            }
            if (!waiting) {
                QJsonValue read_3;
                if (diagnostics::Failure read_3_failure; !execute(request, read_3, read_3_failure)) {
                    return read_3_failure;
                }
                return {true, std::move(read_3)};
            }
            auto [entry, first] = observations.try_emplace(context.task_id);
            auto &watch = entry->second;
            if (first) {
                watch.timer.start();
                if (name == "desktop.open" || name == "desktop.query") {
                    QObject *read_4;
                    if (diagnostics::Failure read_4_failure;
                        !target(request.value("target").toString("catalog"), read_4, read_4_failure)) {
                        return read_4_failure;
                    }
                    watch.object = read_4;
                    auto *catalog = qobject_cast<CatalogController *>(watch.object);
                    if (!catalog) {
                        return complete(Result::failure("invalid_target", "Operation requires a catalog browser"));
                    }
                    if (name == "desktop.query") {
                        QStringList types;
                        for (const auto &value : p.value("types").toArray()) {
                            types.push_back(QString::fromStdString(value.toString().toStdString()));
                        }
                        catalog->search(QString::fromStdString(p.value("search").toString("").toStdString()),
                            types,
                            QString::fromStdString(p.value("source").toString("").toStdString()));
                    } else {
                        catalog->locate_asset(QString::fromStdString(p.value("asset").toString().toStdString()));
                    }
                    watch.state["queryGeneration"] = qint64(catalog->query_generation());
                    watch.state["phase"] = "query";
                } else {
                    QObject *read_5;
                    if (diagnostics::Failure read_5_failure;
                        !target(request.value("target").toString(screenshot || gpu_capture ? "host" : "workbench"),
                            read_5,
                            read_5_failure)) {
                        return read_5_failure;
                    }
                    watch.object = read_5;
                    watch.state = frame(watch.object);
                    this->host.request_frame();
                    if (auto *item = qobject_cast<QQuickItem *>(watch.object)) {
                        item->update();
                    }
                }
            }
            if (!watch.object) {
                return complete(Result::failure("target_destroyed", "The observed document or viewport was closed"));
            }
            const auto finish_readback = [&](Result base, bool combined) -> script::Result {
                if (combined && base.encoded_value) {
                    base.value = presented_value(base);
                    base.encoded_value.reset();
                }
                auto combined_value = base.value.toObject();
                auto readback = this->host.screenshot_result(context.task_id);
                if (readback.pending) {
                    if (watch.timer.elapsed() > p.value("timeoutMs").toInt(10000)) {
                        this->host.cancel_screenshot(context.task_id);
                        return complete(Result::failure("timeout", "Screenshot readback timed out"));
                    }
                    return readback;
                }
                if (!readback.ok) {
                    if (combined) {
                        combined_value["screenshotError"] =
                            QString::fromStdString(localization::render(readback.message, "en"));
                        base.value = combined_value;
                        return complete(std::move(base));
                    }
                    return complete(std::move(readback));
                }
                const auto captured = readback.value.toObject().value("frame").toObject();
                const auto expected = watch.state.value("captureFrame").toObject();
                for (const auto *key : {"requestGeneration", "viewRevision", "imageRevision"}) {
                    const auto before = expected.value(key);
                    const auto after = captured.value(key);
                    if (after != before) {
                        auto message = std::string("The viewport changed during readback (") + key + ": " +
                            before.toVariant().toString().toStdString() + " to " +
                            after.toVariant().toString().toStdString() + ")";
                        if (combined) {
                            message += "; the completed GPU capture remains committed";
                        }
                        return complete(
                            {false, combined ? base.value : QJsonValue{}, "superseded", std::move(message)});
                    }
                }
                if (auto *viewport = qobject_cast<ViewportItem *>(watch.object)) {
                    if (diagnostics::Failure validation_failure; !viewport->verify_source(validation_failure)) {
                        return validation_failure;
                    }
                }
                const auto image = this->host.screenshot_image();
                std::filesystem::path path;
                if (diagnostics::Failure path_failure; !io::decode_path(
                        p.value(combined ? "screenshot" : "path").toString().toStdString(), path, path_failure)) {
                    return path_failure;
                }
                QSaveFile output(QString::fromStdWString(path.wstring()));
                if (!output.open(QIODevice::WriteOnly) || !image.save(&output, "PNG") || !output.commit()) {
                    if (combined) {
                        combined_value["screenshotError"] = "Could not publish PNG; the GPU capture is committed";
                        base.value = combined_value;
                        return complete(std::move(base));
                    }
                    return complete(Result::failure("io_error", "Could not publish screenshot"));
                }
                std::error_code read_1_error;
                std::filesystem::path read_1 = std::filesystem::absolute(path, read_1_error);
                if (read_1_error) {
                    return diagnostics::Failure{
                        "io_error", io::error_message(read_1_error), diagnostics::FailureKind::error, read_1_error};
                }
                std::string read_2;
                if (diagnostics::Failure read_2_failure; !io::encode_path(std::move(read_1), read_2, read_2_failure)) {
                    return read_2_failure;
                }
                QJsonObject artifact = {{"path", QString::fromStdString(read_2)},
                    {"pixelWidth", image.width()},
                    {"pixelHeight", image.height()},
                    {"gpuCompleted", true}};
                if (combined) {
                    combined_value["screenshot"] = artifact;
                    combined_value["screenshotFrame"] = readback.value.toObject().value("frame");
                } else {
                    combined_value = readback.value.toObject();
                    for (auto item = artifact.begin(); item != artifact.end(); ++item) {
                        combined_value.insert(item.key(), item.value());
                    }
                    combined_value["requestId"] = QString::fromStdString(context.request_id);
                    combined_value["taskId"] = QString::fromStdString(context.task_id);
                }
                base.value = combined_value;
                QCODEX_MEASURE_COUNT(Desktop::Screenshot::Completed, 1);
                return complete(std::move(base));
            };
            if (screenshot && watch.state.value("screenshotRequested").toBool()) {
                return finish_readback({true, QJsonObject{}}, false);
            }
            if (gpu_capture && watch.state.value("captureArmed").toBool()) {
                auto result = this->host.renderdoc_result(context.task_id);
                if (result.pending) {
                    if (watch.timer.elapsed() > p.value("timeoutMs").toInt(10000)) {
                        this->host.cancel_renderdoc(context.task_id);
                        this->host.cancel_screenshot(context.task_id);
                        return complete(Result::failure("timeout", "The capture target did not complete a frame"));
                    }
                    return result;
                }
                if (!result.ok) {
                    this->host.cancel_screenshot(context.task_id);
                    return complete(std::move(result));
                }
                if (watch.state.value("screenshotRequested").toBool()) {
                    return finish_readback(std::move(result), true);
                }
                return complete(std::move(result));
            }
            if (watch.timer.elapsed() > p.value("timeoutMs").toInt(10000)) {
                cancel_operation(name, p, context);
                return complete(Result::failure("timeout", "The requested desktop state did not complete"));
            }
            if (name == "desktop.query" || name == "desktop.open") {
                auto *catalog = qobject_cast<CatalogController *>(watch.object);
                if (watch.state.value("phase") == "query") {
                    if (qint64(catalog->query_generation()) != watch.state.value("queryGeneration").toInteger()) {
                        return complete(Result::failure("superseded", "Another query replaced this request"));
                    }
                    if (catalog->querying()) {
                        return Result::waiting({{"phase", "query"}});
                    }
                    if (!catalog->query_error().isEmpty()) {
                        return complete(Result::failure("query_failed", catalog->query_error().value()));
                    }
                    if (name == "desktop.query") {
                        return complete({true,
                            QJsonObject{{"queryGeneration",
                                            QJsonValue::fromVariant(QVariant::fromValue(catalog->query_generation()))},
                                {"count", catalog->loaded()},
                                {"matched", QJsonValue::fromVariant(QVariant::fromValue(catalog->matched()))}}});
                    }
                    if (catalog->selected().value("assetId").toString().toStdString() !=
                        p.value("asset").toString().toStdString()) {
                        return complete(
                            Result::failure("asset_unavailable", "Asset was not selected by the completed query"));
                    }
                    const auto kind = p.value("kind").toString().toStdString();
                    const auto edge = p.value("maxEdge").toInt(0);
                    if (kind == "model") {
                        catalog->readModel(p.value("lod").toInt(0), edge);
                    } else if (kind == "map") {
                        catalog->readScene(edge);
                    } else if (kind == "material") {
                        catalog->readMaterialPreview(edge);
                    } else {
                        catalog->readImage(-1, edge);
                    }
                    auto *workspace = qobject_cast<MediaWorkspace *>(catalog->media());
                    auto *document = workspace
                        ? qobject_cast<MediaDocument *>(workspace->property(kind.c_str()).value<QObject *>())
                        : nullptr;
                    if (!document || !document->available()) {
                        return complete(Result::failure(
                            "unsupported_preview", "The asset did not open the requested document kind"));
                    }
                    watch.object = document;
                    watch.state["phase"] = "source";
                    watch.state["documentGeneration"] = QJsonObject::fromVariantMap(document->request_generation());
                }
                auto *document = qobject_cast<MediaDocument *>(watch.object);
                if (QJsonObject::fromVariantMap(document->request_generation()) !=
                    watch.state.value("documentGeneration").toObject()) {
                    return complete(Result::failure("superseded", "The media request generation changed"));
                }
                if (document->reading() || document->geometry_reading() || document->image_reading()) {
                    return Result::waiting({{"phase", "source"}});
                }
                const auto error =
                    p.value("kind").toString() == "image" ? document->image_error() : document->geometry_error();
                if (!error.isEmpty()) {
                    return complete(Result::failure("source_preparation_failed", error.value()));
                }
                return complete({true,
                    QJsonObject{{"selected", QJsonObject::fromVariantMap(document->selected())},
                        {"documentGeneration", watch.state.value("documentGeneration")},
                        {"phase", "source"}}});
            }
            if (name == "wait") {
                const auto key = request.value("property").toString().toUtf8();
                if (!property_exists(watch.object, key.constData())) {
                    return complete(Result::failure("unknown_property", key.toStdString()));
                }
                if (QJsonValue::fromVariant(watch.object->property(key.constData())) != request.value("equals")) {
                    return Result::waiting();
                }
                return complete({true, true});
            }
            const auto phase = p.value("phase").toString(screenshot || gpu_capture ? "frame" : "");
            auto actual = frame(watch.object);
            if (phase == "query") {
                if (!property_exists(watch.object, "querying")) {
                    return complete(Result::failure("invalid_target", "Query wait requires a browser"));
                }
                if (watch.object->property("querying").toBool()) {
                    return Result::waiting({{"phase", "query"}});
                }
            } else if (phase == "source") {
                if (!property_exists(watch.object, "reading")) {
                    return complete(Result::failure("invalid_target", "Source wait requires a document"));
                }
                if (watch.object->property("reading").toBool()) {
                    return Result::waiting({{"phase", "source"}});
                }
            } else if (phase == "upload" || phase == "frame") {
                if (actual.isEmpty()) {
                    return complete(Result::failure("invalid_target", "Frame/upload wait requires a viewport or host"));
                }
                if (auto *viewport = qobject_cast<ViewportItem *>(watch.object)) {
                    if (!viewport->error().isEmpty()) {
                        return complete(Result::failure("render_failed", viewport->error().value()));
                    }
                    if (!p.contains("generation") && watch.state.value("requestGeneration").toInteger() == 0) {
                        watch.state["requestGeneration"] = actual.value("requestGeneration");
                    }
                    const auto generation = p.contains("generation")
                        ? qint64(p.value("generation").toVariant().toULongLong())
                        : watch.state.value("requestGeneration").toInteger();
                    const auto revision = p.contains("viewRevision")
                        ? qint64(p.value("viewRevision").toVariant().toULongLong())
                        : actual.value("viewRevision").toInteger();
                    if (actual.value("requestGeneration").toInteger() != generation ||
                        actual.value("viewRevision").toInteger() != revision) {
                        return complete(
                            Result::failure("superseded", "The requested document or view generation changed"));
                    }
                    if (p.contains("asset") && !actual.value("asset").toString().isEmpty() &&
                        actual.value("asset").toString().toStdString() != p.value("asset").toString().toStdString()) {
                        return complete(Result::failure("source_changed", "The viewport contains another asset"));
                    }
                    if (!actual.value("sourceReady").toBool() || viewport->material_preparing() ||
                        !viewport->material_rendered() || viewport->environment_preparing()) {
                        return Result::waiting({{"phase", "upload"}, {"frame", actual}});
                    }
                    if (phase == "frame" &&
                        (actual.value("recordedGeneration").toInteger() != generation ||
                            actual.value("recordedViewRevision").toInteger() != revision ||
                            actual.value("recordedImageRevision") != actual.value("imageRevision"))) {
                        return Result::waiting({{"phase", "frame"}, {"frame", actual}});
                    }
                }
                if (phase == "frame") {
                    const auto minimum = p.value("afterFrame").toVariant().toULongLong();
                    if (std::uint64_t(actual.value("recordedFrame").toInteger()) <= minimum) {
                        return Result::waiting({{"phase", "frame"}});
                    }
                    if (!this->host.offscreen() &&
                        actual.value("swappedFrame").toInteger() < actual.value("recordedFrame").toInteger()) {
                        return Result::waiting({{"phase", "present"}});
                    }
                }
            }
            if (gpu_capture) {
                if (auto *viewport = qobject_cast<ViewportItem *>(watch.object)) {
                    if (diagnostics::Failure validation_failure; !viewport->verify_source(validation_failure)) {
                        return validation_failure;
                    }
                }
                if (p.contains("screenshot") &&
                    QFileInfo::exists(QString::fromStdString(p.value("screenshot").toString().toStdString()))) {
                    return complete(Result::failure("output_exists", "Screenshot output already exists"));
                }
                std::filesystem::path read_6;
                if (diagnostics::Failure read_6_failure;
                    !io::decode_path(p.value("path").toString().toStdString(), read_6, read_6_failure)) {
                    return read_6_failure;
                }
                auto result = this->host.arm_renderdoc(*watch.object, std::move(read_6), context);
                if (!result.ok) {
                    return complete(std::move(result));
                }
                watch.state["captureArmed"] = true;
                if (p.contains("screenshot")) {
                    watch.state["captureFrame"] = actual;
                    watch.state["screenshotRequested"] = true;
                    const auto readback = this->host.begin_screenshot(*watch.object, context);
                    if (!readback.ok) {
                        this->host.cancel_renderdoc(context.task_id);
                        return complete(readback);
                    }
                }
                auto pending = result;
                pending.pending = true;
                return pending;
            }
            if (!screenshot) {
                return complete({true, QJsonObject{{"phase", phase}, {"frame", actual}}});
            }
            const auto path = QString::fromStdString(p.value("path").toString("").toStdString());
            if (path.isEmpty() || QFileInfo::exists(path)) {
                return complete(Result::failure("invalid_output", "Screenshot requires a new file path"));
            }
            if (auto *viewport = qobject_cast<ViewportItem *>(watch.object)) {
                if (diagnostics::Failure validation_failure; !viewport->verify_source(validation_failure)) {
                    return validation_failure;
                }
            }
            watch.state["captureFrame"] = actual;
            watch.state["screenshotRequested"] = true;
            auto readback = this->host.begin_screenshot(*watch.object, context);
            if (!readback.ok) {
                return complete(std::move(readback));
            }
            return Result::waiting();
        }();
        if (!executed.pending) {
            observations.erase(context.task_id);
        }
        return executed;
    }
    std::optional<Result> UiOperations::cancel_operation(
        const std::string &name, const QJsonObject &, const script::Context &context) {
        if (name == "renderdoc.capture") {
            this->host.cancel_screenshot(context.task_id);
            return this->host.cancel_renderdoc(context.task_id);
        }
        if (name == "screenshot" || name == "desktop.screenshot") {
            this->host.cancel_screenshot(context.task_id);
        }
        const auto found = observations.find(context.task_id);
        if (found == observations.end()) {
            return {};
        }
        if (name == "desktop.query" || name == "desktop.open") {
            if (auto *catalog = qobject_cast<CatalogController *>(found->second.object); catalog &&
                qint64(catalog->query_generation()) == found->second.state.value("queryGeneration").toInteger()) {
                catalog->cancelQuery();
            }
            if (auto *document = qobject_cast<MediaDocument *>(found->second.object); document &&
                QJsonObject::fromVariantMap(document->request_generation()) ==
                    found->second.state.value("documentGeneration").toObject()) {
                document->cancelGeometry();
                document->cancelImage();
                document->cancelText();
            }
        }
        observations.erase(found);
        return {};
    }
} // namespace qcodex::desktop
