#include <qcodex/automation/channel.hpp>
#include <array>

namespace qcodex::automation {
    namespace {
        constexpr std::array names{std::string_view("asset_search"),
            std::string_view("preview_open"),
            std::string_view("sequence_get"),
            std::string_view("sequence_move_clip"),
            std::string_view("sequence_undo"),
            std::string_view("sequence_save")};
    }

    std::string_view name(Action action) {
        return names[static_cast<std::size_t>(action)];
    }

    std::optional<Action> action_named(std::string_view name) {
        const auto found = std::ranges::find(names, name);
        if (found == names.end()) {
            return {};
        }
        return static_cast<Action>(found - names.begin());
    }

    std::future<Reply> Channel::submit(Request request, std::stop_token stop) {
        Call call{std::move(request), stop, {}};
        auto result = call.reply.get_future();
        std::lock_guard lock(mutex);
        if (closed) {
            call.reply.set_value(failed("editor_unavailable", "The editor session is closing"));
        } else {
            pending.push_back(std::move(call));
        }
        return result;
    }

    Reply Channel::invoke(Request request, std::stop_token stop) {
        auto result = submit(std::move(request), stop);
        while (result.wait_for(std::chrono::milliseconds(20)) != std::future_status::ready) {
            if (stop.stop_requested()) {
                return failed("cancelled", "The caller stopped waiting for the editor");
            }
        }
        return result.get();
    }

    std::deque<Call> Channel::take() {
        std::lock_guard lock(mutex);
        return std::exchange(pending, {});
    }

    void Channel::close() {
        std::deque<Call> abandoned;
        {
            std::lock_guard lock(mutex);
            closed = true;
            abandoned = std::exchange(pending, {});
        }
        for (auto &call : abandoned) {
            call.reply.set_value(failed("editor_unavailable", "The editor session is closing"));
        }
    }

    const Value *field(const Value::object_t &object, std::string_view key) {
        const auto found = object.find(std::string(key));
        return found == object.end() ? nullptr : &found->second;
    }

    std::string_view string_field(const Value::object_t &object, std::string_view key) {
        const auto *value = field(object, key);
        return value && value->is_string() ? std::string_view(value->get<std::string>()) : std::string_view{};
    }

    Reply failed(std::string code, std::string detail) {
        return {nullptr, diagnostics::Failure{std::move(code), std::move(detail)}};
    }
}
