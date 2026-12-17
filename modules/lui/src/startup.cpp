#include "execution.hpp"
#include <cmath>
#include <format>
#include <immintrin.h>

namespace qcodex::lui {
    namespace {
        /// @brief 移植 cod-3c 的 sprite_bindings.cpp 与 sprite_sheet.cpp。
        /// FF24 02b031c0 → 02baf350，返回从 1 开始的普通字符串键帧表。
        int sprite_frames(lua_State *vm) {
            std::int32_t inputs[3]{};
            for (int i = 0; i < 3; ++i) {
                if (lua_type(vm, i + 1) != LUA_TNUMBER) {
                    return luaL_error(vm, "SpriteElement requires numeric columns, rows and frame count");
                }
                inputs[i] = static_cast<std::int32_t>(_mm_cvttsd_si64(_mm_set_sd(lua_tonumber(vm, i + 1))));
            }
            const auto [columns, rows, count] = inputs;
            auto &exec = Execution::from(vm);
            if (count < 0 || (count > 0 && !columns) || count > exec.instructions / 4) {
                return luaL_error(vm, "Invalid SpriteElement frame range or budget exceeded");
            }
            note(vm, "SpriteElement.721f227a6ac722cb", "frame UV");
            lua_createtable(vm, count, 0);
            const auto u = 1.0f / static_cast<float>(columns);
            const auto v = 1.0f / static_cast<float>(rows);
            for (int i = 0; i < count; ++i) {
                if (exec.stop.stop_requested()) {
                    return luaL_error(vm, "SpriteElement interrupted");
                }
                exec.instructions -= 4;
                // 02baf422..02baf439 先按 binary32 乘倒数，再向下取整。
                const auto row = std::floor(static_cast<float>(i) * u);
                const auto col = i % columns;
                lua_createtable(vm, 0, 4);
                lua_pushnumber(vm, static_cast<float>(col) * u);
                lua_setfield(vm, -2, "uMin");
                lua_pushnumber(vm, static_cast<float>(col + 1) * u);
                lua_setfield(vm, -2, "uMax");
                lua_pushnumber(vm, row * v);
                lua_setfield(vm, -2, "vMin");
                lua_pushnumber(vm, (row + 1.0f) * v);
                lua_setfield(vm, -2, "vMax");
                lua_rawseti(vm, -2, i + 1);
            }
            return 1;
        }

        int query(lua_State *vm) {
            const bool number = lua_type(vm, lua_upvalueindex(2)) == LUA_TNUMBER;
            note(vm, lua_tostring(vm, lua_upvalueindex(1)), number ? "preview:0" : "preview:false");
            lua_pushvalue(vm, lua_upvalueindex(2));
            return 1;
        }

        int profile(lua_State *) {
            // cod-3c engine.cpp 的成对 UI 计时回调，忽略实参且没有返回值。
            return 0;
        }

        void queries(lua_State *vm, const char *name, std::initializer_list<std::uint64_t> keys) {
            lua_getglobal(vm, name);
            if (lua_isnil(vm, -1)) {
                lua_pop(vm, 1);
                lua_newtable(vm);
                lua_pushvalue(vm, -1);
                lua_setglobal(vm, name);
            }
            for (const auto key : keys) {
                lua_cod_pushhash(vm, key, 0);
                const auto label = std::format("{}.{:016x}", name, key);
                lua_pushstring(vm, label.c_str());
                if (key == 0x622eaab59aa27e9bull) {
                    lua_pushinteger(vm, 0);
                } else {
                    lua_pushboolean(vm, 0);
                }
                lua_pushcclosure(vm, query, 2);
                lua_rawset(vm, -3);
            }
            lua_pop(vm, 1);
        }

        int self_reference(lua_State *vm) {
            auto &exec = Execution::from(vm);
            if (lua_type(vm, 2) != LUA_TSTRING || lua_objlen(vm, 2) > 123) {
                return 0;
            }
            // 仅响应脚本真实的字段读取。目录 ID、已加载的模块和名称库均不改变。
            lua_pushvalue(vm, lua_upvalueindex(1));
            lua_pushvalue(vm, 2);
            lua_concat(vm, 2);
            if (!exec.matches_entry ||
                !exec.matches_entry(std::string_view(lua_tostring(vm, -1), lua_objlen(vm, -1)))) {
                return 0;
            }
            lua_pushvalue(vm, lua_upvalueindex(2));
            return 1;
        }

        bool registered(lua_State *vm) {
            lua_getfield(vm, lua_upvalueindex(1), "IsTypeRegistered");
            lua_pushvalue(vm, 1);
            lua_call(vm, 1, 1);
            const bool result = lua_toboolean(vm, -1);
            lua_pop(vm, 1);
            return result;
        }

        /// @brief 仅处理脚本传入的简单类型名。以启动清单限定作用域，只接受唯一命中，
        /// 仍由 require 复读、核验租约并执行注册，不扫描文件或使用词库标签。
        bool find_widget(Execution &exec, std::string_view type) {
            if (!exec.environment.find_module || type.empty() || type.size() > 123 ||
                type.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") !=
                    type.npos) {
                return false;
            }
            std::string leaf(type);
            for (auto &c : leaf) {
                if (c >= 'A' && c <= 'Z') {
                    c = static_cast<char>(c + 'a' - 'A');
                }
            }
            std::string match;
            for (const auto &scope : exec.widget_scopes) {
                if (exec.stop.stop_requested() || !exec.probes_left) {
                    exec.failure = {"lua_module_lookup", "Widget module lookup interrupted or limit exceeded"};
                    return false;
                }
                --exec.probes_left;
                if (scope.size() + leaf.size() > 123) {
                    continue;
                }
                const auto name = scope + leaf;
                bool found = false;
                if (!exec.environment.find_module(name, found, exec.failure)) {
                    return false;
                }
                if (found) {
                    if (!match.empty()) {
                        return false;
                    }
                    match = name;
                }
            }
            if (match.empty()) {
                return false;
            }
            exec.type_modules.emplace(match);
            exec.declared.emplace(property(type), std::move(match));
            return true;
        }

        /// @brief 仅在缺少注册时查找唯一模块，始终由原版函数复核注册状态并创建实例。
        int dispatch(lua_State *vm) {
            luaL_checkany(vm, 1);
            if (!registered(vm)) {
                auto &exec = Execution::from(vm);
                unsigned long long bits = 0;
                int type = 0;
                if (lua_type(vm, 1) == LUA_TSTRING) {
                    bits = property(lua_tostring(vm, 1));
                } else if (!lua_cod_tohash(vm, 1, &bits, &type) || type != 0) {
                    return luaL_error(vm, "Invalid widget type");
                }
                if (!exec.declared.contains(bits) && lua_type(vm, 1) == LUA_TSTRING) {
                    if (!find_widget(exec, {lua_tostring(vm, 1), lua_objlen(vm, 1)})) {
                        return luaL_error(vm, "No unique widget module for %s", lua_tostring(vm, 1));
                    }
                }
                const auto it = exec.declared.find(bits);
                if (it == exec.declared.end() || it->second.empty()) {
                    lua_pushfstring(vm, "No unique startup declaration for %s", describe(vm, 1).c_str());
                    return lua_error(vm);
                }
                lua_getglobal(vm, "require");
                lua_pushlstring(vm, it->second.data(), it->second.size());
                lua_call(vm, 1, 0);
                if (!registered(vm)) {
                    return luaL_error(
                        vm, "Module %s did not register the requested type", exec.declared.at(bits).c_str());
                }
            }
            lua_pushvalue(vm, lua_upvalueindex(2));
            lua_insert(vm, 1);
            lua_call(vm, lua_gettop(vm) - 1, LUA_MULTRET);
            return lua_gettop(vm);
        }
    }

    /// @brief 首次读取菜单辅助函数或标签配置时由清单声明加载原始模块。原版脚本直接填充同一个全局表。
    static int load_menu_support(lua_State *vm) {
        lua_pushnil(vm);
        lua_setmetatable(vm, 1);
        lua_getglobal(vm, "require");
        lua_pushvalue(vm, lua_upvalueindex(1));
        lua_call(vm, 1, 0);
        lua_pushvalue(vm, 2);
        lua_rawget(vm, 1);
        // 辅助模块可直接给共享全局表添加函数。只归属原先不存在、这次实际读到的闭包，
        // 不把共用的全局环境归到某一个模块。强引用随 VM 释放，防止指针复用。
        auto &exec = Execution::from(vm);
        if (lua_isfunction(vm, -1) && !lua_iscfunction(vm, -1)) {
            const auto module = exec.resolved.find(lua_tostring(vm, lua_upvalueindex(1)));
            if (module != exec.resolved.end()) {
                exec.sources.emplace(lua_topointer(vm, -1), module->second);
                lua_pushvalue(vm, -1);
                luaL_ref(vm, LUA_REGISTRYINDEX);
            }
        }
        return 1;
    }

    bool defer_module(lua_State *vm, std::string_view name) {
        auto &exec = Execution::from(vm);
        if (exec.active.size() != 3 || !exec.current().request.starts_with("ui.generated.requires.")) {
            return false;
        }
        const auto leaf = name.substr(name.find_last_of('.') + 1);
        // 框架提供的全局符号按清单原序初始化，文件路径只取真实 require 参数。
        if (leaf == "MenuBuilder" || leaf == "Colors" || leaf == "Swatches" || leaf == "Fonts") {
            return false;
        }
        if (leaf == "MainMenuTabUtils" || leaf == "MenuUtils" || leaf == "TabUtils") {
            const auto *table = leaf == "TabUtils" ? "TAB" : leaf == "MenuUtils" ? "MenuUtils" : "MAINMENUTABS";
            lua_getglobal(vm, table);
            lua_newtable(vm);
            lua_pushlstring(vm, name.data(), name.size());
            lua_pushcclosure(vm, load_menu_support, 1);
            lua_setfield(vm, -2, "__index");
            lua_setmetatable(vm, -2);
            lua_pop(vm, 1);
        }
        if (++exec.deferred > 4096) {
            luaL_error(vm, "Startup declaration limit exceeded");
        }
        // MenuBuilder:208..222 用模块末段匹配类型。此处只选候选，加载后仍核对实际注册。
        if (name.starts_with("ui.generated.widgets.")) {
            exec.widget_scopes.emplace(name.substr(0, name.size() - leaf.size()));
        }
        // 手写前端控件同样由清单声明。仅允许精确末段匹配，不扩展模块探测范围。
        if (name.starts_with("ui.generated.widgets.") || name.starts_with("ui.frontend.")) {
            const auto [it, added] = exec.declared.try_emplace(property(leaf), name);
            if (!added && it->second != name) {
                it->second.clear();
            }
        }
        return true;
    }

    void link_anonymous_entry(lua_State *vm) {
        auto &exec = Execution::from(vm);
        lua_getfield(vm, LUA_REGISTRYINDEX, "_LOADED");
        lua_getfield(vm, -1, exec.current().asset_id.c_str());
        if (lua_istable(vm, -1)) {
            const int entry = lua_gettop(vm);
            for (const auto &[key, module] : exec.declared) {
                if (exec.stop.stop_requested()) {
                    luaL_error(vm, "Linking anonymous entry interrupted");
                }
                if (module.empty()) {
                    continue;
                }
                const auto prefix = module.substr(0, module.find_last_of('.'));
                // 只建立清单中已经出现的命名空间，不遍历或改写名称库。
                if (luaL_findtable(vm, LUA_GLOBALSINDEX, prefix.c_str(), 0)) {
                    continue;
                }
                if (lua_getmetatable(vm, -1)) {
                    lua_pop(vm, 2);
                    continue;
                }
                lua_newtable(vm);
                lua_pushfstring(vm, "%s.", prefix.c_str());
                lua_pushvalue(vm, entry);
                lua_pushcclosure(vm, self_reference, 2);
                lua_setfield(vm, -2, "__index");
                lua_setmetatable(vm, -2);
                lua_pop(vm, 1);
            }
        }
        lua_pop(vm, 2);
    }

    void startup(lua_State *vm) {
        auto &exec = Execution::from(vm);
        if (!exec.environment.frontend) {
            exec.environment.frontend = true;
        }
        // FF24 启动与 requires 的控制流查询。关闭热加载及额外游戏服务，保留实际调用记录。
        queries(vm,
            "Engine",
            {0x15f84bcd38f63878ull,
                0x084287be93239e99ull,
                0xb74423e76dece3e4ull,
                0x6575e9c5b9aab6f4ull,
                0x5fb1b6e36abe59b8ull,
                0x11dcfafa7ce6f8d0ull,
                0x5688d9faa39ece94ull,
                0x5688d8faa39ecce1ull,
                0xec6ad5341e93dfb3ull,
                0xdca085c21fcbd7caull});
        // 大厅状态和比赛记录只提供预览查询值，不发起外部请求。
        queries(vm, "Engine", {0xfcbcf315de9b8ac6ull});
        queries(vm, "Tournament", {0xbc48ab424b715b40ull});
        queries(vm, "Game", {0xc6dd1b6ff7a0a975ull, 0x8f1eb11a1a12149bull});
        queries(vm, "Dvar", {0xf2414681ecab880full, 0xc9e5be3b4bba4e0eull, 0x622eaab59aa27e9bull});
        queries(vm, "CDNI", {0x6e5e728e3949799dull});
        queries(vm, "ShaderUpload", {0x67ad77359c50a1b9ull});
        lua_getglobal(vm, "CONDITIONS");
        lua_pushliteral(vm, "CONDITIONS.IsVirtualKeyboardEnabledOnPCSimulate");
        lua_pushboolean(vm, 0);
        lua_pushcclosure(vm, query, 2);
        lua_setfield(vm, -2, "IsVirtualKeyboardEnabledOnPCSimulate");
        lua_pop(vm, 1);
        lua_getglobal(vm, "Engine");
        for (const auto key :
            {0x420f70ae94873e0bull, 0x8fe34bb8c92cdbeeull, 0xc0d75f5e555d60e1ull, 0x64d47def7d5ed4b9ull}) {
            lua_cod_pushhash(vm, key, 0);
            lua_pushcfunction(vm, profile);
            lua_rawset(vm, -3);
        }
        lua_pop(vm, 1);
        lua_newtable(vm);
        lua_cod_pushhash(vm, 0x721f227a6ac722cbull, 0);
        lua_pushcfunction(vm, sprite_frames);
        lua_rawset(vm, -3);
        lua_setglobal(vm, "SpriteElement");

        if (exec.current().request.empty()) {
            // LUIStartup:160..168 封锁新增全局字段。在封锁前为匿名 module(...) 留出本会话入口，
            // 不提前写 package.loaded，仍由原始 require 运行目标 chunk。
            lua_newtable(vm);
            lua_setglobal(vm, exec.current().asset_id.c_str());
        }
        exec.bootstrapping = true;
        // cod-3c utils/LUI.lua:30 与 DataSourcesUtils.lua。类、过滤器和聚合函数由当前 FF 提供。
        for (const char *module :
            {"ui.std.Class", "ui.SubscriptionsHolder", "ui.utils.DataSourcesUtils", "ui.LUIMixedElementPool"}) {
            lua_getglobal(vm, "require");
            lua_pushstring(vm, module);
            lua_call(vm, 1, 0);
            if (std::string_view(module) == "ui.std.Class") {
                lua_getglobal(vm, "LUI");
                lua_getglobal(vm, "Class");
                lua_setfield(vm, -2, "Class");
                lua_pop(vm, 1);
            }
        }
        lua_getfield(vm, LUA_REGISTRYINDEX, "lui.prepareModels");
        if (exec.environment.construct->mouse_input) {
            lua_pushinteger(vm, exec.environment.construct->controller);
        } else {
            lua_pushnil(vm);
        }
        lua_call(vm, 1, 0);
        lua_getfield(vm, LUA_REGISTRYINDEX, "lui.prepareGrids");
        lua_call(vm, 0, 0);
        bind_sources(vm);
        lua_getglobal(vm, "require");
        lua_pushliteral(vm, "ui.LUIStartup");
        lua_call(vm, 1, 0);
        lua_getglobal(vm, "require");
        lua_pushliteral(vm, "ui.Fencing");
        lua_call(vm, 1, 0);
        exec.bootstrapping = false;
        note(vm,
            "LUIStartup",
            std::format("preview: {} deferred requests, {} widget keys", exec.deferred, exec.declared.size()).c_str());
        lua_getglobal(vm, "MenuBuilder");
        if (!lua_istable(vm, -1)) {
            luaL_error(vm, "Startup did not install MenuBuilder");
        }
        // 注册预览已有的原生控件类，仍由原版 MenuBuilder 调用构造函数。
        for (const char *type : {"UICountdown", "UIRadialProgressBar"}) {
            lua_getfield(vm, -1, "registerType");
            lua_cod_pushhash(vm, property(type), 0);
            lua_getglobal(vm, "LUI");
            lua_getfield(vm, -1, type);
            lua_getfield(vm, -1, "build");
            lua_remove(vm, -2);
            lua_remove(vm, -2);
            lua_call(vm, 2, 0);
        }
        observe_builder(vm);
        for (auto key : {"LoadFile", "BuildRegisteredType"}) {
            lua_pushvalue(vm, -1);
            lua_getfield(vm, -1, key);
            if (!lua_isfunction(vm, -1) || lua_iscfunction(vm, -1)) {
                luaL_error(vm, "Missing original MenuBuilder.%s", key);
            }
            lua_pushcclosure(vm, dispatch, 2);
            lua_setfield(vm, -2, key);
        }
        lua_pop(vm, 1);
    }
}
