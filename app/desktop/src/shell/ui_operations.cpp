#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <atomic>
#include <QTimer>
#include <QScopeGuard>
#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "ui_operations.hpp"
#include "workbench_host.hpp"
#include "localization/localization.hpp"
#include <qcodex/io/path.hpp>
#include <QCoreApplication>
#include <QAbstractItemModel>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJSValue>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMetaMethod>
#include <QMetaProperty>
#include <QMouseEvent>
#include <QQuickItem>
#include <QSaveFile>
#include <QThread>
#include <QWheelEvent>
#include <array>
#include <algorithm>
#include <iostream>
#include <set>
#ifdef _WIN32
#include <Windows.h>
#endif

namespace qcodex::desktop {
    namespace {
        diagnostics::Failure fail(const UiText &message) {
            return {"ui_operation_failed", message.value()};
        }
        QJsonValue json(const QVariant &input) {
            const QVariant value =
                input.metaType() == QMetaType::fromType<QJSValue>() ? input.value<QJSValue>().toVariant() : input;
            if (value.metaType() == QMetaType::fromType<localization::Text>()) {
                return QString::fromStdString(localization::render(value.value<localization::Text>(), "en"));
            }
            if (value.metaType() == QMetaType::fromType<QVariantList>()) {
                QJsonArray array;
                for (const auto &entry : value.toList()) {
                    array.push_back(json(entry));
                }
                return array;
            }
            if (value.metaType() == QMetaType::fromType<QVariantMap>()) {
                QJsonObject object;
                const auto fields = value.toMap();
                for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
                    object.insert(it.key(), json(it.value()));
                }
                return object;
            }
            return QJsonValue::fromVariant(value);
        }
        bool property(
            QObject *object, const QString &name, QVariant &operation_output, diagnostics::Failure &operation_failure) {
            const auto key = name.toUtf8();
            if (object->metaObject()->indexOfProperty(key) < 0) {
                operation_failure = fail(qcodex::desktop::ui_message("message.ui-operations.unknown_property", {name}));
                return false;
            }
            operation_output = object->property(key);
            return true;
        }
        bool mouse_button(
            const QJsonObject &request, Qt::MouseButton &operation_output, diagnostics::Failure &operation_failure) {
            const auto name = request.value("button").toString("left");
            if (name == "left") {
                operation_output = Qt::LeftButton;
                return true;
            }
            if (name == "right") {
                operation_output = Qt::RightButton;
                return true;
            }
            if (name == "middle") {
                operation_output = Qt::MiddleButton;
                return true;
            }
            operation_failure = fail(qcodex::desktop::ui_message("message.ui-operations.unknown_mouse_button", {name}));
            return false;
        }
        bool modifiers(const QJsonObject &request,
            Qt::KeyboardModifiers &operation_output,
            diagnostics::Failure &operation_failure) {
            Qt::KeyboardModifiers result;
            for (const auto &value : request.value("modifiers").toArray()) {
                const auto name = value.toString();
                if (name == "Ctrl") {
                    result |= Qt::ControlModifier;
                } else if (name == "Shift") {
                    result |= Qt::ShiftModifier;
                } else if (name == "Alt") {
                    result |= Qt::AltModifier;
                } else if (name == "Meta") {
                    result |= Qt::MetaModifier;
                } else {
                    operation_failure =
                        fail(qcodex::desktop::ui_message("message.ui-operations.unknown_ui_modifier", {name}));
                    return false;
                }
            }
            operation_output = std::move(result);
            return true;
        }
        QList<QKeySequence> key_sequences(const QVariant &value) {
            if (value.metaType() == QMetaType::fromType<QKeySequence>()) {
                return {value.value<QKeySequence>()};
            }
            if (value.metaType().id() == QMetaType::Int) {
                return QKeySequence::keyBindings(static_cast<QKeySequence::StandardKey>(value.toInt()));
            }
            return {QKeySequence(value.toString(), QKeySequence::PortableText)};
        }
        // A render-control window has no OS activation. Dispatch the existing QML
        // Action/Shortcut declarations after focused controls get ShortcutOverride.
        bool shortcut(QQuickItem &root,
            QQuickWindow &window,
            const QKeySequence &sequence,
            bool &operation_output,
            diagnostics::Failure &operation_failure) {
            QList<QObject *> matches;
            std::set<QObject *> visited;
            std::function<void(QObject *)> walk = [&](QObject *object) {
                if (!visited.insert(object).second) {
                    return;
                }
                if (auto *item = qobject_cast<QQuickItem *>(object);
                    item && (!item->isVisible() || !item->isEnabled())) {
                    return;
                }
                const auto *meta = object->metaObject();
                if (meta->indexOfProperty("enabled") >= 0 && object->property("enabled").toBool()) {
                    const bool action = meta->indexOfProperty("shortcut") >= 0 && meta->indexOfMethod("trigger()") >= 0;
                    const bool declared =
                        meta->indexOfProperty("sequence") >= 0 && meta->indexOfSignal("activated()") >= 0;
                    QList<QKeySequence> keys;
                    if (action) {
                        keys = key_sequences(object->property("shortcut"));
                    }
                    if (declared) {
                        keys = key_sequences(object->property("sequence"));
                        for (const auto &value : object->property("sequences").toList()) {
                            keys.append(key_sequences(value));
                        }
                    }
                    if ((action || declared) && keys.contains(sequence)) {
                        matches.push_back(object);
                    }
                }
                for (auto *child : object->children()) {
                    walk(child);
                }
                if (auto *item = qobject_cast<QQuickItem *>(object)) {
                    for (auto *child : item->childItems()) {
                        walk(child);
                    }
                }
            };
            walk(&root);
            walk(window.contentItem());
            if (matches.size() > 1) {
                operation_failure = fail(qcodex::desktop::ui_message(
                    "message.ui-operations.ambiguous_ui_shortcut", {sequence.toString(QKeySequence::PortableText)}));
                return false;
            }
            if (matches.isEmpty()) {
                operation_output = bool(false);
                return true;
            }
            auto *object = matches.front();
            const auto method = object->metaObject()->indexOfProperty("shortcut") >= 0 ? "trigger" : "activated";
            if (!QMetaObject::invokeMethod(object, method, Qt::DirectConnection)) {
                operation_failure =
                    fail(qcodex::desktop::ui_message("message.ui-operations.ui_shortcut_dispatch_failed"));
                return false;
            }
            operation_output = bool(true);
            return true;
        }
        bool invoke(QObject *object,
            const QString &name,
            const QJsonArray &arguments,
            QVariant &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto *meta = object->metaObject();
            for (int i = QObject::staticMetaObject.methodCount(); i < meta->methodCount(); ++i) {
                const auto method = meta->method(i);
                if (method.name() != name.toUtf8() || method.parameterCount() != arguments.size() ||
                    method.access() != QMetaMethod::Public || method.methodType() == QMetaMethod::Signal) {
                    continue;
                }
                if (arguments.size() > 10) {
                    operation_failure = fail(qcodex::desktop::ui_message(
                        "message.ui-operations.ui_invocation_supports_up_to_ten_arguments"));
                    return false;
                }
                std::array<QVariant, 10> values;
                std::array<QGenericArgument, 10> generic;
                bool matched = true;
                for (int n = 0; n < arguments.size(); ++n) {
                    values[n] = arguments[n].toVariant();
                    const auto type = method.parameterMetaType(n);
                    if (type == QMetaType::fromType<QVariant>()) {
                        generic[n] = QGenericArgument("QVariant", &values[n]);
                    } else {
                        if (!values[n].convert(type)) {
                            matched = false;
                            break;
                        }
                        generic[n] = QGenericArgument(type.name(), values[n].constData());
                    }
                }
                if (!matched) {
                    continue;
                }
                const auto type = method.returnMetaType();
                void *result = type.isValid() && type.id() != QMetaType::Void ? type.create() : nullptr;
                const bool accepted = method.invoke(object,
                    Qt::DirectConnection,
                    result ? QGenericReturnArgument(type.name(), result) : QGenericReturnArgument{},
                    generic[0],
                    generic[1],
                    generic[2],
                    generic[3],
                    generic[4],
                    generic[5],
                    generic[6],
                    generic[7],
                    generic[8],
                    generic[9]);
                QVariant returned;
                if (result) {
                    returned = type == QMetaType::fromType<QVariant>() ? *static_cast<QVariant *>(result)
                                                                       : QVariant(type, result);
                    type.destroy(result);
                }
                if (!accepted) {
                    operation_failure =
                        fail(qcodex::desktop::ui_message("message.ui-operations.ui_method_invocation_failed", {name}));
                    return false;
                }
                operation_output = std::move(returned);
                return true;
            }
            operation_failure =
                fail(qcodex::desktop::ui_message("message.ui-operations.no_matching_public_ui_method", {name}));
            return false;
        }
        bool save_image(const QImage &image, const QString &path, diagnostics::Failure &operation_failure) {
            if (path.isEmpty()) {
                operation_failure =
                    fail(qcodex::desktop::ui_message("message.ui-operations.screenshot_requires_a_path"));
                return false;
            }
            if (QFileInfo::exists(path)) {
                operation_failure =
                    fail(qcodex::desktop::ui_message("message.ui-operations.screenshot_output_already_exists", {path}));
                return false;
            }
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly) || !image.save(&file, "PNG") || !file.commit()) {
                operation_failure =
                    fail(qcodex::desktop::ui_message("message.ui-operations.cannot_publish_ui_screenshot", {path}));
                return false;
            }
            return true;
        }
    } // namespace
    UiOperations::UiOperations(WorkbenchHost &host,
        QQuickItem &root,
        Localization &localization,
        measurement::Session &measurement,
        renderdoc::Capture *diagnostic)
        : host(host), root(root), localization(localization), measurement(measurement), diagnostic(diagnostic) {
        input_clock.start();
        bind("workbench", root);
        bind("host", host);
    }
    void UiOperations::bind(const QString &name, QObject &object) {
        this->bindings.insert(name, &object);
    }
    void UiOperations::pump() {
        QCoreApplication::sendPostedEvents();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        this->host.render();
        QCoreApplication::sendPostedEvents();
    }
    bool UiOperations::target(
        const QJsonValue &key, QObject *&operation_output, diagnostics::Failure &operation_failure) {
        if (key.isUndefined() || key.isNull()) {
            operation_output = &this->root;
            return true;
        }
        if (key.isDouble()) {
            auto object = objects.value(key.toInt());
            if (!object) {
                operation_failure =
                    fail(qcodex::desktop::ui_message("message.ui-operations.ui_object_no_longer_exists"));
                return false;
            }
            operation_output = object.data();
            return true;
        }
        const auto name = key.toString();
        if (auto object = this->bindings.value(name)) {
            operation_output = object.data();
            return true;
        }
        const auto parts = name.split('.');
        if (parts.size() > 1 && this->bindings.contains(parts[0])) {
            QObject *object = this->bindings.value(parts[0]);
            for (int n = 1; n < parts.size(); ++n) {
                if (!object) {
                    operation_failure = fail(
                        qcodex::desktop::ui_message("message.ui-operations.ui_object_property_is_unavailable", {name}));
                    return false;
                }
                QVariant value_value;
                if (!property(object, parts[n], value_value, operation_failure)) {
                    return false;
                }
                object = value_value.value<QObject *>();
            }
            if (!object) {
                operation_failure = fail(
                    qcodex::desktop::ui_message("message.ui-operations.ui_object_property_is_unavailable", {name}));
                return false;
            }
            operation_output = std::move(object);
            return true;
        }
        QList<QObject *> matches;
        std::set<QObject *> visited;
        std::function<void(QObject *)> walk = [&](QObject *object) {
            if (!visited.insert(object).second) {
                return;
            }
            if (object->objectName() == name) {
                matches.push_back(object);
            }
            for (auto *child : object->children()) {
                walk(child);
            }
            if (auto *item = qobject_cast<QQuickItem *>(object)) {
                for (auto *child : item->childItems()) {
                    walk(child);
                }
            }
        };
        walk(&this->root);
        walk(this->host.window().contentItem());
        if (matches.size() > 1) {
            QList<QObject *> visible;
            for (auto *object : matches) {
                if (auto *item = qobject_cast<QQuickItem *>(object);
                    item && item->window() == &this->host.window() && item->isVisible()) {
                    visible.push_back(object);
                }
            }
            if (visible.size() == 1) {
                operation_output = visible[0];
                return true;
            }
        }
        if (matches.size() != 1) {
            operation_failure = fail(qcodex::desktop::ui_message(
                "message.ui-operations.expected_one_ui_object_named_found", {name, matches.size()}));
            return false;
        }
        operation_output = matches[0];
        return true;
    }
    QJsonObject UiOperations::inspect(QObject *object, int depth) {
        int id = 0;
        for (auto i = objects.cbegin(); i != objects.cend(); ++i) {
            if (i.value() == object) {
                id = i.key();
                break;
            }
        }
        if (!id) {
            id = next_id++;
            objects.insert(id, object);
        }
        QJsonObject result{{"id", id},
            {"name", object->objectName()},
            {"class", QString::fromUtf8(object->metaObject()->className())}};
        if (auto *item = qobject_cast<QQuickItem *>(object)) {
            const auto p = item->mapToScene({0, 0});
            result["bounds"] = QJsonArray{p.x(), p.y(), item->width(), item->height()};
            result["visible"] = item->isVisible();
            result["enabled"] = item->isEnabled();
            result["focus"] = item->hasActiveFocus();
        }
        for (const auto *name : {"text",
                 "title",
                 "checked",
                 "currentIndex",
                 "value",
                 "error",
                 "busy",
                 "available",
                 "status",
                 "running",
                 "waiting"}) {
            if (object->metaObject()->indexOfProperty(name) >= 0) {
                result[name] = json(object->property(name));
            }
        }
        if (depth > 0) {
            QJsonArray children;
            if (auto *item = qobject_cast<QQuickItem *>(object)) {
                for (auto *child : item->childItems()) {
                    if (child->isVisible()) {
                        children.append(inspect(child, depth - 1));
                    }
                }
            } else {
                for (auto *child : object->children()) {
                    children.append(inspect(child, depth - 1));
                }
            }
            result["children"] = children;
        }
        return result;
    }
    bool UiOperations::execute(
        const QJsonObject &request, QJsonValue &operation_output, diagnostics::Failure &operation_failure) {
        const auto op = request.value("op").toString();
        if (op == "quit") {
            this->host.close();
            operation_output = QJsonObject{{"closed", this->host.closing()}};
            return true;
        }
        if (op == "resize") {
            if (!this->host.resize_window(
                    request.value("width").toInt(), request.value("height").toInt(), operation_failure)) {
                return false;
            }
            pump();
            operation_output = true;
            return true;
        }
        if (op == "screenshot") {
            pump();
            QImage captured_value;
            if (!this->host.capture(captured_value, operation_failure)) {
                return false;
            }
            const auto &image = captured_value;
            if (!save_image(image, request.value("path").toString(), operation_failure)) {
                return false;
            }
            operation_output = QJsonObject{{"path", request.value("path")},
                {"width", this->host.window().width()},
                {"height", this->host.window().height()},
                {"pixelWidth", image.width()},
                {"pixelHeight", image.height()},
                {"offscreen", true}};
            return true;
        }
        QObject *selected_value;
        if (!target(request.value("target"), selected_value, operation_failure)) {
            return false;
        }
        auto *object = selected_value;
        if (op == "inspect") {
            auto result = inspect(object, std::clamp(request.value("depth").toInt(8), 0, 32));
            if (object == &this->root) {
                QJsonArray overlays;
                for (auto *item : this->host.window().contentItem()->childItems()) {
                    if (item != &this->root && item->isVisible()) {
                        overlays.append(inspect(item, request.value("depth").toInt(8)));
                    }
                }
                result["overlays"] = overlays;
                QJsonArray bindings;
                for (auto i = this->bindings.cbegin(); i != this->bindings.cend(); ++i) {
                    bindings.append(i.key());
                }
                result["bindings"] = bindings;
            }
            operation_output = std::move(result);
            return true;
        }
        if (op == "get") {
            QJsonObject values;
            for (const auto &key : request.value("properties").toArray()) {
                QVariant value_value;
                if (!property(object, key.toString(), value_value, operation_failure)) {
                    return false;
                }
                values[key.toString()] = json(value_value);
            }
            operation_output = std::move(values);
            return true;
        }
        if (op == "set") {
            const auto name = request.value("property").toString().toUtf8();
            const auto index = object->metaObject()->indexOfProperty(name);
            if (index < 0 || !object->metaObject()->property(index).isWritable() ||
                !object->setProperty(name, request.value("value").toVariant())) {
                operation_failure = fail(qcodex::desktop::ui_message(
                    "message.ui-operations.cannot_write_ui_property", {QString::fromUtf8(name)}));
                return false;
            }
            operation_output = true;
            return true;
        }
        if (op == "invoke") {
            QVariant value_value;
            if (!invoke(object,
                    request.value("method").toString(),
                    request.value("args").toArray(),
                    value_value,
                    operation_failure)) {
                return false;
            }
            operation_output = json(value_value);
            return true;
        }
        if (op == "methods") {
            QJsonArray methods;
            const auto *meta = object->metaObject();
            for (int n = QObject::staticMetaObject.methodCount(); n < meta->methodCount(); ++n) {
                const auto method = meta->method(n);
                if (method.access() == QMetaMethod::Public && method.methodType() != QMetaMethod::Signal) {
                    methods.append(QString::fromUtf8(method.methodSignature()));
                }
            }
            operation_output = std::move(methods);
            return true;
        }
        if (op == "model") {
            const auto field = request.value("property").toString();
            QVariant value = QVariant::fromValue(object);
            if (!field.isEmpty() && !property(object, field, value, operation_failure)) {
                return false;
            }
            const int first = std::max(0, request.value("offset").toInt());
            const int limit = std::clamp(request.value("limit").toInt(100), 0, 1000);
            QJsonArray rows;
            if (auto *model = qobject_cast<QAbstractItemModel *>(value.value<QObject *>())) {
                const auto roles = model->roleNames();
                for (int n = first; n < model->rowCount() && n - first < limit; ++n) {
                    QJsonObject row{{"row", n}};
                    for (auto i = roles.cbegin(); i != roles.cend(); ++i) {
                        row[QString::fromUtf8(i.value())] = json(model->data(model->index(n, 0), i.key()));
                    }
                    rows.append(row);
                }
                operation_output = QJsonObject{{"count", model->rowCount()}, {"rows", rows}};
                return true;
            }
            if (value.canConvert<QVariantList>()) {
                const auto list = value.toList();
                for (int n = first; n < list.size() && n - first < limit; ++n) {
                    rows.append(json(list[n]));
                }
                operation_output = QJsonObject{{"count", list.size()}, {"rows", rows}};
                return true;
            }
            operation_failure =
                fail(qcodex::desktop::ui_message("message.ui-operations.ui_property_is_not_a_list_or_item_model"));
            return false;
        }
        if (op == "wait") {
            QElapsedTimer timer;
            timer.start();
            const auto timeout = request.value("timeoutMs").toInt(10000);
            const auto name = request.value("property").toString();
            const QPointer<QObject> observed = object;
            do {
                pump();
                if (!observed) {
                    operation_failure =
                        fail(qcodex::desktop::ui_message("message.ui-operations.waited_ui_object_was_destroyed"));
                    return false;
                }
                QVariant value_value;
                if (!property(observed, name, value_value, operation_failure)) {
                    return false;
                }
                if (json(value_value) == request.value("equals")) {
                    operation_output = true;
                    return true;
                }
                QThread::msleep(1);
            } while (timer.elapsed() < timeout);
            operation_failure =
                fail(qcodex::desktop::ui_message("message.ui-operations.ui_condition_timed_out", {name}));
            return false;
        }
        auto *item = qobject_cast<QQuickItem *>(object);
        if (!item || !item->isVisible() || !item->isEnabled()) {
            operation_failure = fail(
                qcodex::desktop::ui_message("message.ui-operations.ui_input_target_must_be_a_visible_enabled_item"));
            return false;
        }
        if (request.contains("target") || op == "click" || op == "drag") {
            item->forceActiveFocus(Qt::OtherFocusReason);
        }
        auto &window = this->host.window();
        const auto position = [&](const char *field, QPointF fallback) {
            const auto a = request.value(field).toArray();
            return a.size() == 2 ? QPointF(a[0].toDouble(), a[1].toDouble()) : fallback;
        };
        const auto center = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
        Qt::KeyboardModifiers parsed_modifiers_value;
        if (!modifiers(request, parsed_modifiers_value, operation_failure)) {
            return false;
        }
        const auto input_modifiers = parsed_modifiers_value;
        const auto mouse = [&](QEvent::Type type, QPointF point, Qt::MouseButton button, Qt::MouseButtons held) {
            QMouseEvent event(type, point, point, point, button, held, input_modifiers);
            event.setTimestamp(quint64(input_clock.elapsed()));
            QCoreApplication::sendEvent(&window, &event);
        };
        if (op == "pointer") {
            const auto phase = request.value("phase").toString();
            Qt::MouseButton parsed_button_value;
            if (!mouse_button(request, parsed_button_value, operation_failure)) {
                return false;
            }
            const auto button = parsed_button_value;
            const auto point = position("position", center);
            if (phase == "press") {
                mouse_buttons |= button;
                mouse(QEvent::MouseButtonPress, point, button, mouse_buttons);
            } else if (phase == "move") {
                mouse(QEvent::MouseMove, point, Qt::NoButton, mouse_buttons);
            } else if (phase == "release") {
                mouse_buttons &= ~Qt::MouseButtons(button);
                mouse(QEvent::MouseButtonRelease, point, button, mouse_buttons);
            } else {
                operation_failure =
                    fail(qcodex::desktop::ui_message("message.ui-operations.unknown_ui_pointer_phase", {phase}));
                return false;
            }
            operation_output = true;
            return true;
        }
        if (op == "click" || op == "doubleClick" || op == "drag") {
            Qt::MouseButton parsed_button_value;
            if (!mouse_button(request, parsed_button_value, operation_failure)) {
                return false;
            }
            const auto button = parsed_button_value;
            const auto from = position("from", position("position", center));
            mouse(QEvent::MouseMove, from, Qt::NoButton, {});
            mouse(QEvent::MouseButtonPress, from, button, button);
            if (op == "drag") {
                const auto to = position("to", from);
                const int steps = std::clamp(request.value("steps").toInt(12), 1, 256);
                for (int n = 1; n <= steps; ++n) {
                    mouse(QEvent::MouseMove, from + (to - from) * (double(n) / steps), Qt::NoButton, button);
                    pump();
                }
                mouse(QEvent::MouseButtonRelease, to, button, {});
            } else {
                mouse(QEvent::MouseButtonRelease, from, button, {});
                if (op == "doubleClick") {
                    mouse(QEvent::MouseButtonPress, from, button, button);
                    mouse(QEvent::MouseButtonDblClick, from, button, button);
                    mouse(QEvent::MouseButtonRelease, from, button, {});
                }
            }
            operation_output = true;
            return true;
        }
        if (op == "input") {
            if (request.value("replace").toBool(true)) {
                QKeyEvent down(QEvent::KeyPress, Qt::Key_A, Qt::ControlModifier);
                QCoreApplication::sendEvent(&window, &down);
                QKeyEvent up(QEvent::KeyRelease, Qt::Key_A, Qt::ControlModifier);
                QCoreApplication::sendEvent(&window, &up);
            }
            QInputMethodEvent event;
            event.setCommitString(request.value("text").toString());
            QCoreApplication::sendEvent(&window, &event);
            operation_output = true;
            return true;
        }
        if (op == "key") {
            const QKeySequence sequence(request.value("key").toString(), QKeySequence::PortableText);
            if (sequence.isEmpty()) {
                operation_failure = fail(qcodex::desktop::ui_message("message.ui-operations.unknown_ui_key_sequence"));
                return false;
            }
            const auto phase = request.value("phase").toString();
            if (!phase.isEmpty()) {
                if (sequence.count() != 1 || (phase != "press" && phase != "release")) {
                    operation_failure = fail(qcodex::desktop::ui_message(
                        "message.ui-operations.a_phased_key_requires_one_key_and_a_press_or_release_phase"));
                    return false;
                }
                const auto key = sequence[0];
                QKeyEvent event(phase == "press" ? QEvent::KeyPress : QEvent::KeyRelease,
                    key.key(),
                    key.keyboardModifiers(),
                    request.value("text").toString());
                QCoreApplication::sendEvent(&window, &event);
                operation_output = true;
                return true;
            }
            const auto first = sequence[0];
            QKeyEvent override(QEvent::ShortcutOverride, first.key(), first.keyboardModifiers());
            override.setAccepted(false);
            QCoreApplication::sendEvent(&window, &override);
            if (!override.isAccepted()) {
                bool dispatched_value;
                if (!shortcut(this->root, window, sequence, dispatched_value, operation_failure)) {
                    return false;
                }
                if (dispatched_value) {
                    operation_output = true;
                    return true;
                }
            }
            for (int n = 0; n < sequence.count(); ++n) {
                const auto key = sequence[n];
                QKeyEvent down(QEvent::KeyPress, key.key(), key.keyboardModifiers(), request.value("text").toString());
                QCoreApplication::sendEvent(&window, &down);
                QKeyEvent up(QEvent::KeyRelease, key.key(), key.keyboardModifiers());
                QCoreApplication::sendEvent(&window, &up);
            }
            operation_output = true;
            return true;
        }
        if (op == "wheel") {
            const auto point = position("position", center);
            QWheelEvent event(point,
                point,
                {},
                QPoint(request.value("x").toInt(), request.value("y").toInt()),
                mouse_buttons,
                input_modifiers,
                Qt::NoScrollPhase,
                false);
            QCoreApplication::sendEvent(&window, &event);
            operation_output = true;
            return true;
        }
        operation_failure = fail(qcodex::desktop::ui_message("message.ui-operations.unknown_ui_operation", {op}));
        return false;
    }
    int UiOperations::run(const UiRunOptions &options, diagnostics::Failure &failure) {
        struct Output {
            std::mutex mutex;
            std::condition_variable changed;
            std::deque<QByteArray> queue;
            bool stopping = false;
            std::atomic_bool failed = false;
            std::jthread writer{[this] {
                for (;;) {
                    QByteArray line;
                    {
                        std::unique_lock lock(mutex);
                        changed.wait(lock, [&] {
                            return stopping || !queue.empty();
                        });
                        if (queue.empty() && stopping) {
                            return;
                        }
                        line = std::move(queue.front());
                        queue.pop_front();
                    }
#ifdef _WIN32
                    const auto output = GetStdHandle(STD_OUTPUT_HANDLE);
                    DWORD written = 0;
                    qsizetype offset = 0;
                    while (offset < line.size()) {
                        if (!WriteFile(
                                output, line.constData() + offset, DWORD(line.size() - offset), &written, nullptr) ||
                            !written) {
                            failed = true;
                            return;
                        }
                        offset += written;
                    }
#else
                    std::cout.write(line.constData(), line.size());
                    std::cout.flush();
                    if (!std::cout) {
                        failed = true;
                        return;
                    }
#endif
                }
            }};
            void send(const QJsonObject &value) {
                auto line = QJsonDocument(value).toJson(QJsonDocument::Compact);
                line.append('\n');
                {
                    const std::lock_guard lock(mutex);
                    queue.push_back(std::move(line));
                }
                changed.notify_one();
            }
            ~Output() {
                {
                    const std::lock_guard lock(mutex);
                    stopping = true;
                }
                changed.notify_one();
                writer.join();
            }
        } output;
        script::Session session([this](const auto &name, const auto &parameters, const auto &context) {
            return execute_operation(name, parameters, context);
        }, [this](const auto &name, const auto &parameters, const auto &context) {
            return cancel_operation(name, parameters, context);
        });
        this->session = &session;
        const auto reset_session = qScopeGuard([this] {
            this->session = nullptr;
        });
        struct Reply {
            QJsonObject envelope;
            std::string task;
            bool snapshot = false;
            QElapsedTimer timer;
            int timeout = 0;
        };
        std::vector<Reply> replies;
        const bool live = options.script == std::filesystem::path("-");
        QJsonArray operations;
        if (!live && !options.script.empty()) {
            QFile file(QString::fromStdWString(options.script.wstring()));
            if (!file.open(QIODevice::ReadOnly)) {
                failure = fail("Cannot open UI operations file");
                return 1;
            }
            QJsonParseError error;
            const auto document = QJsonDocument::fromJson(file.readAll(), &error);
            if (error.error != QJsonParseError::NoError || !document.isArray()) {
                failure = fail("UI operations must be a JSON array");
                return 1;
            }
            operations = document.array();
        }
        if (!options.output.empty()) {
            operations.append(
                QJsonObject{{"op", "screenshot"}, {"path", QString::fromStdWString(options.output.wstring())}});
        }
        int index = 0, next = 0, exit_code = 0;
        bool ending = false;
        QByteArray pending;
        const auto encode = [](const script::Result &result) {
            if (!result.encoded_value) {
                return result.value;
            }
            return QJsonDocument::fromJson(QByteArray("[") + QByteArray::fromStdString(*result.encoded_value) + "]")
                .array()
                .at(0);
        };
        const auto send = [&](QJsonObject envelope, const script::Result &result) {
            envelope["ok"] = result.ok;
            envelope["result"] = encode(result);
            if (!result.ok) {
                envelope["code"] = QString::fromStdString(result.code);
                envelope["error"] = QString::fromStdString(localization::render(result.message, "en"));
            }
            output.send(envelope);
        };
        const auto receive = [&](const QJsonObject &operation) {
            const auto name = operation.value("op").toString();
            QJsonObject envelope{{"schema", "qcodex.ui-operation/2"}, {"index", index++}, {"op", name}};
            if (operation.contains("id")) {
                envelope["id"] = operation.value("id");
            }
            if (operation.contains("params") && !operation.value("params").isObject()) {
                send(envelope, script::Result::failure("invalid_parameters", "params must be a JSON object"));
                return;
            }
            auto params = operation.contains("params") ? operation.value("params").toObject() : operation;
            if (!operation.contains("params")) {
                params.remove("op");
                params.remove("id");
                params.remove("async");
            }
            const auto &native = params;
            if (name.startsWith("tasks.")) {
                const auto result = session.control(name.toStdString(), native);
                if (result.pending) {
                    Reply reply{envelope, native.value("taskId").toString().toStdString(), true};
                    reply.timer.start();
                    reply.timeout = native.value("timeoutMs").toInt(10000);
                    replies.push_back(std::move(reply));
                } else {
                    send(envelope, result);
                }
                return;
            }
            const auto id = operation.value("id");
            const auto request_id = id.isString()
                ? id.toString().toStdString()
                : QJsonDocument(QJsonArray{id}).toJson(QJsonDocument::Compact).toStdString();
            const auto result = session.submit(name.toStdString(), native, request_id);
            if (!result.ok) {
                send(envelope, result);
                if (!live) {
                    exit_code = 1;
                }
                return;
            }
            envelope["taskId"] = QString::fromStdString(result.task_status->task_id);
            if (operation.value("async").toBool()) {
                envelope["status"] = "accepted";
                send(envelope, result);
            } else {
                replies.push_back({envelope, result.task_status->task_id, false});
            }
        };
        const auto flush = [&] {
            for (auto it = replies.begin(); it != replies.end();) {
                const auto result = session.status(it->task);
                if (result.ok && result.task_status && !result.task_status->terminal) {
                    if (it->timeout && it->timer.elapsed() > it->timeout) {
                        send(it->envelope,
                            script::Result::failure("timeout", "Task wait timed out; the task remains active"));
                        it = replies.erase(it);
                        continue;
                    }
                    ++it;
                    continue;
                }
                if (!result.ok) {
                    send(it->envelope, result);
                } else {
                    auto envelope = it->envelope;
                    envelope["status"] = QString::fromStdString(result.task_status->status);
                    if (it->snapshot) {
                        send(envelope, result);
                    } else {
                        const auto success = result.task_status->status == "succeeded";
                        send(envelope, session.result(it->task));
                        if (!success && !live) {
                            exit_code = 1;
                        }
                    }
                }
                it = replies.erase(it);
            }
        };
        QEventLoop loop;
        QTimer timer;
        timer.setInterval(5);
        QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
            this->host.render();
            session.poll_application();
            flush();
            if (this->host.closing() || output.failed) {
                ending = true;
                session.cancel_all();
            }
            if (ending) {
                session.poll_application();
                flush();
                if (!session.active()) {
                    loop.quit();
                }
                return;
            }
            if (!live) {
                if (exit_code) {
                    ending = true;
                    session.cancel_all();
                    return;
                }
                if (replies.empty() && next < operations.size()) {
                    const auto value = operations[next++];
                    if (!value.isObject()) {
                        send({{"index", index++}},
                            script::Result::failure("invalid_request", "Each operation must be an object"));
                        exit_code = 1;
                    } else {
                        receive(value.toObject());
                    }
                } else if (next == operations.size() && replies.empty() && !session.active()) {
                    loop.quit();
                }
                return;
            }
#ifdef _WIN32
            const auto input = GetStdHandle(STD_INPUT_HANDLE);
            DWORD available = 0;
            if (GetFileType(input) != FILE_TYPE_PIPE) {
                send({}, script::Result::failure("invalid_transport", "Live UI operations require a JSONL stdin pipe"));
                exit_code = 1;
                ending = true;
                return;
            }
            if (!PeekNamedPipe(input, nullptr, 0, nullptr, &available, nullptr)) {
                if (GetLastError() != ERROR_BROKEN_PIPE) {
                    send({}, script::Result::failure("transport_error", "Cannot observe stdin"));
                    exit_code = 1;
                }
                if (!pending.trimmed().isEmpty()) {
                    send({}, script::Result::failure("invalid_request", "Incomplete JSONL request"));
                    exit_code = 1;
                }
                ending = true;
                session.cancel_all();
                return;
            }
            if (available) {
                char bytes[8192];
                DWORD count = 0;
                if (!ReadFile(input, bytes, std::min<DWORD>(available, sizeof(bytes)), &count, nullptr)) {
                    ending = true;
                    exit_code = 1;
                    return;
                }
                pending.append(bytes, int(count));
            }
#else
            send({}, script::Result::failure("unsupported_transport", "The desktop JSONL transport requires Windows"));
            ending = true;
            exit_code = 1;
#endif
            int dispatched = 0;
            while (pending.contains('\n') && dispatched++ < 16) {
                const auto end = pending.indexOf('\n');
                const auto line = pending.left(end).trimmed();
                pending.remove(0, end + 1);
                if (line.isEmpty()) {
                    continue;
                }
                QJsonParseError error;
                const auto document = QJsonDocument::fromJson(line, &error);
                if (error.error != QJsonParseError::NoError || !document.isObject()) {
                    send({}, script::Result::failure("invalid_request", "Each JSONL request must be one JSON object"));
                    continue;
                }
                receive(document.object());
            }
        });
        timer.start();
        loop.exec();
        timer.stop();
        session.cancel_all();
        session.poll_application();
        flush();
        return exit_code;
    }
} // namespace qcodex::desktop
