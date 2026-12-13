#include <qcodex/mcp/stdio.hpp>
#include <qcodex/automation/pipe.hpp>
#include <atomic>
#include <istream>
#include <list>
#include <ostream>
#include <thread>

namespace qcodex::mcp {
    namespace {
        using automation::Action;
        using automation::field;
        using automation::string_field;
        using Value = automation::Value;
        using Object = Value::object_t;
        using Array = Value::array_t;
        constexpr std::string_view legacy_version = "2025-11-25", modern_version = "2026-07-28";
        constexpr std::string_view version_key = "io.modelcontextprotocol/protocolVersion";

        Object object_field(const Object &object, std::string_view key) {
            const auto *value = field(object, key);
            return value && value->is_object() ? value->get<Object>() : Object{};
        }

        bool same_id(const Value &left, const Value &right) {
            if (left.is_string()) {
                return right.is_string() && left.get<std::string>() == right.get<std::string>();
            }
            if (left.is_uint64()) {
                return right.is_uint64() && left.get<std::uint64_t>() == right.get<std::uint64_t>();
            }
            return left.is_int64() && right.is_int64() && left.get<std::int64_t>() == right.get<std::int64_t>();
        }

        Object schema(Object properties, Array required = {}) {
            return {{"type", "object"},
                {"properties", std::move(properties)},
                {"required", std::move(required)},
                {"additionalProperties", false}};
        }

        Object tool(Action action, std::string description, Object input, bool read_only) {
            return {{"name", std::string(automation::name(action))},
                {"description", std::move(description)},
                {"inputSchema", std::move(input)},
                {"outputSchema", Object{{"type", "object"}}},
                {"annotations", Object{{"readOnlyHint", read_only}, {"openWorldHint", false}}}};
        }

        Array tools() {
            const Object string{{"type", "string"}};
            const Object target{{"document_id", string}, {"edit_session", string}, {"expected_revision", string}};
            const Array target_fields{"document_id", "edit_session", "expected_revision"};
            auto move = target;
            move.emplace("clip_id", string);
            move.emplace("start_seconds", Object{{"type", "number"}, {"minimum", 0}});
            auto move_fields = target_fields;
            move_fields.emplace_back("clip_id");
            move_fields.emplace_back("start_seconds");
            return {tool(Action::asset_search,
                        "Search the selected installation's indexed assets. Pass an asset_ref to preview_open.",
                        schema({{"text", string},
                            {"source_id", string},
                            {"cursor", string},
                            {"limit", Object{{"type", "integer"}, {"minimum", 1}, {"maximum", 100}}},
                            {"type_ids", Object{{"type", "array"}, {"items", string}}}}),
                        true),
                tool(Action::preview_open,
                    "Open the exact asset in the editor and report source preparation status.",
                    schema({{"asset_ref", string}}, {"asset_ref"}),
                    false),
                tool(Action::sequence_get,
                    "Read the open sequence, including unsaved changes and edit revision.",
                    schema({}),
                    true),
                tool(Action::sequence_move_clip,
                    "Move a clip to an absolute time in seconds. Read the sequence first.",
                    schema(std::move(move), std::move(move_fields)),
                    false),
                tool(Action::sequence_undo,
                    "Undo the latest edit in the current sequence.",
                    schema(target, target_fields),
                    false),
                tool(Action::sequence_save,
                    "Save the current sequence to its existing document path.",
                    schema(target, target_fields),
                    false)};
        }

        struct Output {
            std::ostream &stream;
            Object identity;
            std::mutex mutex;

            void write(Object envelope) {
                envelope["jsonrpc"] = "2.0";
                std::string encoded;
                if (!glz::write<serialization::JsonWriteOptions{}>(Value(std::move(envelope)), encoded)) {
                    std::lock_guard lock(mutex);
                    stream << encoded << '\n' << std::flush;
                }
            }

            void result(const Value &id, Object content, bool modern) {
                if (modern) {
                    content["resultType"] = "complete";
                    content["_meta"] = Object{{"io.modelcontextprotocol/serverInfo", identity}};
                }
                write({{"id", id}, {"result", std::move(content)}});
            }

            void error(const Value &id, std::int64_t code, std::string message, Object data = {}) {
                Object error{{"code", code}, {"message", std::move(message)}};
                if (!data.empty()) {
                    error["data"] = std::move(data);
                }
                write({{"id", id}, {"error", std::move(error)}});
            }

            void tool_result(const Value &id, automation::Reply reply, bool modern) {
                const bool failed = !reply.failure.code.empty();
                if (failed) {
                    Object error{
                        {"code", reply.failure.code}, {"message", localization::render(reply.failure.message)}};
                    if (reply.result.is_object()) {
                        error["current"] = std::move(reply.result);
                    }
                    reply.result = std::move(error);
                }
                std::string text;
                if (glz::write<serialization::JsonWriteOptions{}>(reply.result, text)) {
                    error(id, -32603, "Could not encode the editor reply");
                    return;
                }
                Object result{{"content", Array{Object{{"type", "text"}, {"text", std::move(text)}}}},
                    {"isError", failed},
                    {"structuredContent", std::move(reply.result)}};
                this->result(id, std::move(result), modern);
            }
        };

        struct Running {
            Value id;
            std::atomic_bool finished = false;
            std::jthread worker;
        };
    }

    int run(std::istream &input, std::ostream &output, std::string_view product_version, std::stop_token stop) {
        Output stream{output, {{"name", "qcodex"}, {"version", std::string(product_version)}}, {}};
        const Object capabilities{{"tools", Object{}}};
        const Array supported{std::string(modern_version), std::string(legacy_version)};
        const std::string instructions =
            "Operates the current QCoDex editor. Enable local automation in its View menu. Read the sequence before editing.";
        std::list<Running> running;
        std::string line;
        bool legacy = false, initialized = false;
        while (!stop.stop_requested() && std::getline(input, line)) {
            std::erase_if(running, [](const Running &call) {
                return call.finished.load();
            });
            Value message;
            if (line.size() > 4 * 1024 * 1024 || glz::read<serialization::JsonReadOptions{}>(message, line)) {
                stream.error(nullptr, -32700, "Invalid JSON message");
                continue;
            }
            if (!message.is_object()) {
                stream.error(nullptr, -32600, "Expected a JSON-RPC request object");
                continue;
            }
            const auto &object = message.get<Object>();
            const auto method = string_field(object, "method");
            const auto *id = field(object, "id");
            if (string_field(object, "jsonrpc") != "2.0" || method.empty() ||
                (id && !id->is_string() && !id->is_int64() && !id->is_uint64())) {
                stream.error(nullptr, -32600, "Invalid JSON-RPC request");
                continue;
            }
            const auto parameters = object_field(object, "params");
            if (!id) {
                if (method == "notifications/initialized" && legacy) {
                    initialized = true;
                } else if (method == "notifications/cancelled") {
                    const auto *cancel = field(parameters, "requestId");
                    for (auto &call : running) {
                        if (cancel && same_id(call.id, *cancel)) {
                            call.worker.request_stop();
                        }
                    }
                }
                continue;
            }
            if (method == "initialize") {
                legacy = true;
                stream.result(*id,
                    {{"protocolVersion", std::string(legacy_version)},
                        {"serverInfo", stream.identity},
                        {"capabilities", capabilities},
                        {"instructions", instructions}},
                    false);
                continue;
            }
            const auto meta = object_field(parameters, "_meta");
            const auto version = string_field(meta, version_key);
            if (method == "server/discover") {
                stream.result(*id,
                    {{"supportedVersions", supported},
                        {"capabilities", capabilities},
                        {"instructions", instructions},
                        {"cacheScope", "private"},
                        {"ttlMs", std::uint64_t{0}}},
                    true);
                continue;
            }
            const bool modern = version == modern_version;
            if (!version.empty() && !modern) {
                stream.error(*id, -32022, "Unsupported protocol version", {{"supported", supported}});
            } else if (!modern && !initialized && method != "ping") {
                stream.error(*id, -32002, "Initialize the MCP connection or provide a supported protocol version");
            } else if (method == "tools/list") {
                Object result{{"tools", tools()}};
                if (modern) {
                    result["cacheScope"] = "private";
                    result["ttlMs"] = std::uint64_t{0};
                }
                stream.result(*id, std::move(result), modern);
            } else if (method == "ping" && !modern) {
                stream.result(*id, {}, false);
            } else if (method == "tools/call") {
                const auto action = automation::action_named(string_field(parameters, "name"));
                const auto *arguments = field(parameters, "arguments");
                if (!action || (arguments && !arguments->is_object())) {
                    stream.error(*id, -32602, "Expected a listed tool name and an arguments object");
                    continue;
                }
                if (running.size() >= 16) {
                    stream.tool_result(*id, automation::failed("editor_busy", "Too many pending editor calls"), modern);
                    continue;
                }
                auto &call = running.emplace_back();
                call.id = *id;
                call.worker = std::jthread([&call,
                                               &stream,
                                               modern,
                                               request = automation::Request{*action,
                                                   object_field(parameters, "arguments")}](std::stop_token cancel) {
                    auto reply = automation::send(request, cancel);
                    if (!cancel.stop_requested()) {
                        stream.tool_result(call.id, std::move(reply), modern);
                    }
                    call.finished.store(true);
                });
            } else {
                stream.error(*id, -32601, "Method not found");
            }
        }
        for (auto &call : running) {
            call.worker.request_stop();
        }
        return input.bad() ? 1 : 0;
    }
}
