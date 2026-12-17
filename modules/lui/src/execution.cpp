#include "execution.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <cstdlib>
extern "C" {
#include <lualib.h>
#include <luajit.h>
}

namespace qcodex::lui {
    namespace {
        constexpr std::size_t memory_limit = 128 * 1024 * 1024;
        constexpr int interval = 1000;

        void budget(lua_State *vm, lua_Debug *) {
            auto &exec = Execution::from(vm);
            exec.instructions -= interval;
            if (exec.instructions <= 0 || exec.stop.stop_requested()) {
                // 超限后即使 Lua 捕获异常也不能恢复正常执行。
                lua_sethook(vm, budget, LUA_MASKCOUNT, 1);
                luaL_error(vm, "Lua execution interrupted");
            }
        }

        int traceback(lua_State *vm) {
            auto &exec = Execution::from(vm);
            const auto *message = lua_tostring(vm, 1);
            if (exec.report.traceback.empty()) {
                exec.report.traceback = (message ? std::string(message, std::min<std::size_t>(lua_objlen(vm, 1), 1024))
                                                 : "Lua initialization error") +
                    exec.stack(vm);
            }
            return 1;
        }

        // 只在内置 require 确认缓存未命中时进入。在同一个 VM 栈顶交付函数。
        bool read_dependency(Execution &exec) {
            auto &call = exec.current();
            Script script;
            if (!(*exec.reader)(call.request, script, exec.failure)) {
                return false;
            }
            call.asset_id = script.asset.asset_id;
            call.path = script.module_path;
            for (const auto index : exec.active) {
                const auto &ancestor = exec.report.modules[index];
                if (&ancestor != &call && ancestor.asset_id == call.asset_id) {
                    exec.failure = {"lua_module_cycle", "Recursive reference to the same LuaFile"};
                    return false;
                }
            }
            return exec.session->load(script, exec.failure, exec.stop);
        }

        int search(lua_State *vm) {
            auto &exec = Execution::from(vm);
            if (!exec.reader || exec.active.empty() || !exec.failure.code.empty()) {
                return luaL_error(vm, "Inactive LuaFile reader");
            }
            auto &call = exec.current();
            call.cached = false;
            if (exec.active.size() == 1) {
                lua_rawgeti(vm, LUA_REGISTRYINDEX, exec.root);
            } else if (exec.session->modules().size() >= 512) {
                return luaL_error(vm, "LuaFile module limit exceeded");
            } else if (!read_dependency(exec)) {
                return luaL_error(vm, "%s: %s", exec.failure.code.c_str(), call.request.c_str());
            }
            if (exec.constructing &&
                (call.request == "ui.utils.MPLobbyUtils" || call.request == "ui.utils.PlaylistUtils") &&
                exec.active.size() > 1) {
                prepare_lobby_module(vm);
            }
            exec.resolved[call.request] = exec.active.back();
            return 1;
        }

        // 保留 LuaJIT 对返回 nil、显式 package.loaded、false 和循环哨兵的处理。
        int require_module(lua_State *vm) {
            auto &exec = Execution::from(vm);
            std::size_t len = 0;
            const char *name = luaL_checklstring(vm, 1, &len);
            if (!exec.reader || exec.active.empty() || !len || len > 123 ||
                std::string_view(name, len).find('\0') != std::string_view::npos) {
                return luaL_error(vm, "Invalid LuaFile module request");
            }
            auto &modules = exec.report.modules;
            if (exec.stop.stop_requested() || exec.active.size() >= 64 || modules.size() >= 4096) {
                return luaL_error(vm, "LuaFile request interrupted or limit exceeded");
            }
            if (exec.bootstrapping && defer_module(vm, std::string_view(name, len))) {
                return 0;
            }
            const auto index = modules.size();
            modules.push_back({exec.current().asset_id, std::string(name, len), {}, {}, true});
            modules[index].type_lookup = exec.type_modules.contains(modules[index].request);
            modules[index].initialization = exec.initializing && exec.active.size() == 1;
            exec.active.push_back(index);
            if (const auto it = exec.resolved.find(name); it != exec.resolved.end()) {
                modules[index].asset_id = modules[it->second].asset_id;
                modules[index].path = modules[it->second].path;
            }
            lua_pushcfunction(vm, traceback);
            const int handler = lua_gettop(vm);
            lua_pushvalue(vm, lua_upvalueindex(1));
            lua_pushvalue(vm, 1);
            const int status = lua_pcall(vm, 1, 1, handler);
            if (status != 0) {
                modules[index].cached = false;
                exec.active.pop_back();
                return lua_error(vm);
            }
            if (modules[index].initialization && modules[index].asset_id.empty()) {
                return luaL_error(vm, "Initialization requires an FF24 LuaFile");
            }
            if (!modules[index].cached && lua_isfunction(vm, -1) && !lua_iscfunction(vm, -1)) {
                exec.retain(vm, -1, "return", "export");
            }
            if (exec.bootstrapping && !modules[index].cached && lua_istable(vm, -1)) {
                exec.sources[lua_topointer(vm, -1)] = index;
            }
            modules[index].completed = true;
            exec.active.pop_back();
            return 1;
        }

        void remove_field(lua_State *vm, int table, const char *key) {
            lua_pushnil(vm);
            lua_setfield(vm, table, key);
        }

        /** @brief 保留原生 require 和带诊断的包装函数在栈顶，分别供入口和预加载使用。 */
        void libraries(lua_State *vm) {
            lua_pushboolean(vm, 1);
            lua_setfield(vm, LUA_REGISTRYINDEX, "LUA_NOENV");
            for (auto open :
                {luaopen_base, luaopen_math, luaopen_string, luaopen_table, luaopen_bit, luaopen_package}) {
                lua_pushcfunction(vm, open);
                lua_call(vm, 0, 0);
            }
            for (const char *name : {"load",
                     "loadstring",
                     "loadfile",
                     "dofile",
                     "getfenv",
                     "setfenv",
                     "newproxy",
                     "collectgarbage",
                     "print",
                     "coroutine"}) {
                remove_field(vm, LUA_GLOBALSINDEX, name);
            }
            lua_getglobal(vm, "string");
            remove_field(vm, lua_gettop(vm), "dump");
            lua_pop(vm, 1);

            lua_getglobal(vm, "package");
            const int package = lua_gettop(vm);
            for (const char *name : {"loadlib", "searchpath", "searchers", "path", "cpath", "preload"}) {
                remove_field(vm, package, name);
            }
            lua_getfield(vm, package, "loaded");
            remove_field(vm, lua_gettop(vm), "coroutine");
            lua_pop(vm, 1);
            lua_newtable(vm);
            lua_pushcfunction(vm, search);
            lua_rawseti(vm, -2, 1);
            lua_setfield(vm, package, "loaders");
            // 原 require 持有私有 package 环境。脚本只需共享 loaded 和 seeall。
            lua_newtable(vm);
            for (const char *name : {"loaded", "seeall"}) {
                lua_getfield(vm, -2, name);
                lua_setfield(vm, -2, name);
            }
            lua_getfield(vm, -1, "loaded");
            lua_pushvalue(vm, -2);
            lua_setfield(vm, -2, "package");
            lua_pop(vm, 1);
            lua_setglobal(vm, "package");
            lua_pop(vm, 1);
            lua_getglobal(vm, "require");
            lua_pushvalue(vm, -1);
            lua_pushcclosure(vm, require_module, 1);
            lua_pushvalue(vm, -1);
            lua_setglobal(vm, "require");
        }

        int initialize(lua_State *vm) {
            auto &exec = Execution::from(vm);
            exec.root = luaL_ref(vm, LUA_REGISTRYINDEX);
            libraries(vm);
            bind_ff24(vm);
            exec.initializing = true;
            if (exec.environment.construct) {
                startup(vm);
            }
            for (const auto &name : exec.environment.initialization) {
                lua_pushvalue(vm, -1);
                lua_pushlstring(vm, name.data(), name.size());
                lua_call(vm, 1, 0);
            }
            lua_pop(vm, 1);
            exec.initializing = false;
            // 按 ID 打开的 chunk 也可能调用 module(..., package.seeall)。
            // 用本次资产 ID 作为匿名模块键，不将它解释为文件名或名称候选。
            lua_pushstring(
                vm, exec.current().request.empty() ? exec.current().asset_id.c_str() : exec.current().request.c_str());
            lua_call(vm, 1, 1);
            if (!exec.resolved.contains(exec.current().request)) {
                return luaL_error(vm, "Entry name already occupied in package.loaded");
            }
            if (lua_isfunction(vm, -1) && !lua_iscfunction(vm, -1)) {
                exec.retain(vm, -1, "return", "export");
            }
            exec.current().completed = true;
            if (exec.environment.construct) {
                if (exec.current().request.empty() && exec.matches_entry) {
                    link_anonymous_entry(vm);
                }
                exec.constructing = true;
                construct_widget(vm);
            }
            luaL_unref(vm, LUA_REGISTRYINDEX, exec.root);
            return 0;
        }
    }

    void *Execution::allocate(void *data, void *ptr, std::size_t before, std::size_t after) {
        auto &bytes = static_cast<Execution *>(data)->memory;
        if (after == 0) {
            std::free(ptr);
            bytes -= before;
            return nullptr;
        }
        if (after > before && after - before > memory_limit - bytes) {
            return nullptr;
        }
        void *block = std::realloc(ptr, after);
        if (block) {
            bytes = bytes - before + after;
        }
        return block;
    }

    const ParameterValue *Execution::parameter(std::string key, Parameter original) {
        if (!environment.construct || key.size() > 4096) {
            return nullptr;
        }
        if (parameters.size() >= 8192 && !parameters.contains(key)) {
            return nullptr;
        }
        const auto &values = environment.construct->overrides;
        const auto found = values.find(key);
        parameters.insert_or_assign(std::move(key), std::move(original));
        return found == values.end() ? nullptr : &found->second;
    }

    bool Execution::push_input(lua_State *vm, std::string key, std::optional<ParameterValue> fallback, bool list_size) {
        const auto *value = parameter(std::move(key), {std::move(fallback), {}, list_size});
        if (!value) {
            return false;
        }
        if (const auto *s = std::get_if<std::string>(value)) {
            lua_pushlstring(vm, s->data(), s->size());
        } else if (const auto *number = std::get_if<double>(value)) {
            lua_pushnumber(vm, *number);
        } else {
            lua_pushboolean(vm, std::get<bool>(*value));
        }
        return true;
    }

    Execution &Execution::from(lua_State *vm) {
        void *data = nullptr;
        lua_getallocf(vm, &data);
        return *static_cast<Execution *>(data);
    }

    // FF24 chunk 的调试来源可以为空。只显示 Lua 帧，用实际模块链补充来源，隐藏宿主地址。
    std::string Execution::stack(lua_State *vm) const {
        std::string text;
        auto cursor = active.size();
        if (cursor > 1 && report.modules[active.back()].asset_id.empty()) {
            --cursor;
        }
        // FF24 成员调用的常量可为原生 Hash，构造阶段不要求 LuaJIT 将其猜成函数名。
        lua_Debug frame{};
        for (int level = 1; level <= 48 && lua_getstack(vm, level, &frame); ++level) {
            if (!lua_getinfo(vm, environment.construct ? "Sl" : "Sln", &frame) || !frame.what || frame.what[0] == 'C') {
                continue;
            }
            if (frame.source &&
                (std::string_view(frame.source) == "@LUI/Initialization" ||
                    std::string_view(frame.source) == "@LUI/Models")) {
                continue;
            }
            if (cursor) {
                auto index = active[cursor - 1];
                if (constructing && lua_getinfo(vm, "f", &frame)) {
                    auto position = sources.find(lua_topointer(vm, -1));
                    if (position == sources.end()) {
                        lua_getfenv(vm, -1);
                        position = sources.find(lua_topointer(vm, -1));
                        lua_pop(vm, 1);
                    }
                    if (position != sources.end()) {
                        index = position->second;
                    }
                    lua_pop(vm, 1);
                }
                const auto &call = report.modules[index];
                text += "\n  " + (call.path.empty() ? call.asset_id : call.path);
                if (frame.what[0] == 'm') {
                    --cursor;
                }
            }
            text += ":" + std::to_string(frame.currentline);
            if (!environment.construct && frame.name) {
                text += " in ";
                text.append(std::string_view(frame.name).substr(0, 128));
            }
        }
        return text;
    }

    ModuleCall &Execution::current() {
        return report.modules[active.back()];
    }

    void Execution::retain(lua_State *vm, int index, std::string name, std::string kind) {
        lua_pushvalue(vm, index);
        functions.push_back({luaL_ref(vm, LUA_REGISTRYINDEX)});
        report.entries.push_back({current().asset_id, std::move(name), std::move(kind)});
    }

    bool Execution::run(lua_State *vm,
        Session &owner,
        std::string_view module,
        const ModuleReader &read,
        PreviewInputs inputs,
        diagnostics::Failure &error,
        std::stop_token cancel) {
        started = true;
        session = &owner;
        reader = &read;
        stop = cancel;
        environment = std::move(inputs);
        const auto &first = owner.modules().front();
        report.modules.push_back({{}, std::string(module), first.asset.asset_id, first.module_path});
        active.push_back(0);
        luaJIT_setmode(vm, 0, LUAJIT_MODE_ENGINE | LUAJIT_MODE_OFF);
        lua_sethook(vm, budget, LUA_MASKCOUNT, interval);
        lua_pushcfunction(vm, traceback);
        lua_insert(vm, 1);
        lua_pushcfunction(vm, initialize);
        lua_insert(vm, 2);
        const int status = lua_pcall(vm, 1, 0, 1);
        lua_sethook(vm, nullptr, 0, 0);
        active.clear();
        environment.initialization = {};
        environment.find_module = {};
        matches_entry = {};
        reader = nullptr;
        session = nullptr;
        if (stop.stop_requested()) {
            error = diagnostics::cancellation_failure();
        } else if (instructions <= 0 || status == LUA_ERRMEM) {
            error = {"resource_limit", "Lua execution budget exhausted"};
        } else if (!failure.code.empty()) {
            error = failure;
        } else if (status || !report.traceback.empty()) {
            // 依赖初始化失败时，即使上层脚本捕获了错误，也不交付半初始化的模块。
            const auto message = report.traceback.substr(0, report.traceback.find('\n'));
            error = {"lua_execution_failed", message.empty() ? "Lua initialization failed" : message};
        } else if (environment.construct && !compute_layout(tree)) {
            error = {"lui_layout_invalid", "Invalid or non-finite widget geometry"};
        } else {
            lua_settop(vm, 0);
            return true;
        }
        lua_settop(vm, 0);
        tree = {};
        report.entries.clear();
        return false;
    }
}
