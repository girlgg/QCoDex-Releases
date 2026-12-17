#include "execution.hpp"
#include <format>

namespace qcodex::lui {
    // FF24 属性键 029bebb0，带符号字节折叠 ASCII 大写，保留完整 64 位。
    std::uint64_t property(std::string_view name) {
        if (name.empty() || !name.front() || name.starts_with("#x")) {
            return 0;
        }
        std::uint64_t bits = 0xcbf29ce484222325ull;
        for (unsigned char c : name) {
            if (!c) {
                break;
            }
            const auto folded = c >= 'A' && c <= 'Z' ? c + 32 : static_cast<int>(static_cast<signed char>(c));
            bits = (bits ^ static_cast<std::uint64_t>(folded)) * 0x100000001b3ull;
        }
        return bits;
    }

    void push_key(lua_State *vm, int index) {
        if (lua_type(vm, index) != LUA_TSTRING) {
            lua_pushvalue(vm, index);
            return;
        }
        const std::string_view name(lua_tostring(vm, index), lua_objlen(vm, index));
        if (name.starts_with("#x0")) {
            luaL_error(vm, "Unsupported external XHash literal");
        }
        lua_cod_pushhash(vm, property(name), 0);
    }

    void note(lua_State *vm, const char *symbol, const char *action) {
        auto &exec = Execution::from(vm);
        if (exec.report.calls.size() >= 4096) {
            luaL_error(vm, "Native call limit exceeded");
        }
        const int arguments = lua_gettop(vm);
        exec.report.calls.push_back({exec.current().asset_id, symbol, action, exec.stack(vm), arguments});
    }

    namespace {
        /// @brief 已核实的接口键。未提供 Hash 时按原始字符串注册。
        struct Binding {
            const char *name;
            std::optional<std::uint64_t> key;
            lua_CFunction callback;
        };

        void record(lua_State *vm, const char *action) {
            note(vm, lua_tostring(vm, lua_upvalueindex(1)), action);
        }

        // FF24 02a00740 / 02a00890。保留传入的带类型键，字符串通过属性规则转换。
        void convert_key(lua_State *vm) {
            if (lua_type(vm, 2) == LUA_TSTRING) {
                lua_pushliteral(vm, "__assertfn");
                lua_rawget(vm, 1);
                if (lua_isfunction(vm, -1)) {
                    lua_call(vm, 0, 0);
                } else {
                    lua_pop(vm, 1);
                }
                push_key(vm, 2);
                lua_replace(vm, 2);
            }
        }

        int lookup(lua_State *vm) {
            if (lua_gettop(vm) != 2 || !lua_istable(vm, 1)) {
                return luaL_error(vm, "Invalid XHash lookup");
            }
            convert_key(vm);
            lua_rawget(vm, 1);
            return 1;
        }

        void convert_table(lua_State *vm, int depth, int assertion);

        int insert(lua_State *vm) {
            if (lua_gettop(vm) != 3 || !lua_istable(vm, 1)) {
                return luaL_error(vm, "Invalid XHash assignment");
            }
            convert_key(vm);
            if (lua_istable(vm, 3)) {
                lua_pushliteral(vm, "__levels");
                lua_rawget(vm, 1);
                const auto depth = lua_tointeger(vm, -1);
                lua_pop(vm, 1);
                if (depth > 16) {
                    return luaL_error(vm, "XHash depth exceeded");
                }
                if (depth > 0) {
                    lua_pushliteral(vm, "__assertfn");
                    lua_rawget(vm, 1);
                    lua_insert(vm, 3);
                    convert_table(vm, static_cast<int>(depth - 1), 3);
                    lua_remove(vm, 3);
                }
            }
            lua_rawset(vm, 1);
            return 0;
        }

        // 02a5c3b0 将输入复制为自动转换键的表。只递归到指定层数，不展开任意依赖。
        void convert_table(lua_State *vm, int depth, int assertion) {
            if (depth > 16 || !lua_checkstack(vm, 8)) {
                luaL_error(vm, "XHash depth exceeded");
            }
            const int source = lua_gettop(vm);
            lua_newtable(vm);
            const int result = lua_gettop(vm);
            lua_pushnil(vm);
            auto &exec = Execution::from(vm);
            while (lua_next(vm, source)) {
                if (--exec.instructions <= 0 || exec.stop.stop_requested()) {
                    luaL_error(vm, "XHash conversion interrupted");
                }
                if (lua_type(vm, -2) == LUA_TSTRING) {
                    push_key(vm, -2);
                    lua_replace(vm, -3);
                }
                lua_pushvalue(vm, -2);
                lua_insert(vm, -2);
                if (depth > 0 && lua_istable(vm, -1)) {
                    convert_table(vm, depth - 1, assertion);
                }
                lua_rawset(vm, result);
            }
            if (depth > 0) {
                lua_pushinteger(vm, depth);
                lua_setfield(vm, result, "__levels");
            }
            if (assertion && lua_isfunction(vm, assertion)) {
                lua_pushvalue(vm, assertion);
                lua_setfield(vm, result, "__assertfn");
            }
            if (luaL_newmetatable(vm, "AutoXHashTable")) {
                lua_pushcfunction(vm, lookup);
                lua_setfield(vm, -2, "__index");
                lua_pushcfunction(vm, insert);
                lua_setfield(vm, -2, "__newindex");
            }
            lua_setmetatable(vm, result);
            lua_replace(vm, source);
        }

        int auto_hash(lua_State *vm) {
            if (!lua_istable(vm, 1) || lua_gettop(vm) > 3) {
                return luaL_error(vm, "Expected XHash table, optional depth and assertion");
            }
            record(vm, "convert");
            const auto depth = lua_type(vm, 2) == LUA_TNUMBER ? lua_tointeger(vm, 2) : 0;
            if (depth > 16) {
                return luaL_error(vm, "XHash depth exceeded");
            }
            lua_pushvalue(vm, 1);
            convert_table(vm, depth > 0 ? static_cast<int>(depth) : 0, lua_isfunction(vm, 3) ? 3 : 0);
            return 1;
        }

        // FF24 02a576d7..02a57766。原配色加载器按这个 Enum 分支选择模块内的闭包。
        void bind_enum(lua_State *vm) {
            lua_newtable(vm);
            lua_cod_pushhash(vm, 0xefa786ccc4be4587ull, 0);
            lua_newtable(vm);
            constexpr std::pair<std::uint64_t, int> values[] = {{0x2be5705c42a81bd0ull, 0},
                {0x5e892719485e0402ull, 1},
                {0x2bbeb0192beef290ull, 2},
                {0x08244119177f60d3ull, 3},
                {0x454072193a3e68f8ull, 4},
                {0x256361660c629a20ull, 4}};
            for (const auto &[key, value] : values) {
                lua_cod_pushhash(vm, key, 0);
                lua_pushinteger(vm, value);
                lua_rawset(vm, -3);
            }
            lua_rawset(vm, -3);
            lua_setglobal(vm, "Enum");
        }

        // 原模块在注册前将工厂写入自己的环境。只按函数对象相等关联可读字段，绝不用于路径推算。
        std::string function_field(lua_State *vm, int function) {
            std::string field;
            int remaining = 4096;
            lua_getfenv(vm, function);
            lua_pushnil(vm);
            while (lua_next(vm, -2)) {
                if (--remaining < 0) {
                    lua_pop(vm, 3);
                    return {};
                }
                if (lua_rawequal(vm, -1, function) && lua_type(vm, -2) == LUA_TSTRING && lua_objlen(vm, -2) <= 256) {
                    if (!field.empty()) {
                        lua_pop(vm, 3);
                        return {};
                    }
                    field.assign(lua_tostring(vm, -2), lua_objlen(vm, -2));
                }
                lua_pop(vm, 1);
            }
            lua_pop(vm, 1);
            return field;
        }

        int register_type(lua_State *vm) {
            auto &exec = Execution::from(vm);
            if (lua_gettop(vm) != 2 || !lua_isfunction(vm, 2) || lua_iscfunction(vm, 2)) {
                return luaL_error(vm, "Expected a Lua Widget constructor and its type key");
            }
            unsigned long long bits = 0;
            int type = 0;
            if (lua_isfunction(vm, lua_upvalueindex(2))) {
                lua_pushvalue(vm, lua_upvalueindex(2));
                lua_pushvalue(vm, 1);
                lua_pushvalue(vm, 2);
                lua_call(vm, 2, 0);
            }
            record(vm, "register");
            if (lua_cod_tohash(vm, 1, &bits, &type)) {
                exec.retain(vm, 2, std::format("hash:{}:{:016x}", type, bits), "widget");
            } else if (lua_type(vm, 1) == LUA_TSTRING && lua_objlen(vm, 1) <= 512) {
                exec.retain(vm, 2, std::string(lua_tostring(vm, 1), lua_objlen(vm, 1)), "widget");
            } else {
                return luaL_error(vm, "Invalid Widget type key");
            }
            lua_getfenv(vm, 2);
            exec.sources[lua_topointer(vm, -1)] = exec.active.back();
            lua_pop(vm, 1);
            exec.report.entries.back().field = function_field(vm, 2);
            if (exec.environment.construct) {
                lua_pushvalue(vm, 1);
                exec.functions.back().key = luaL_ref(vm, LUA_REGISTRYINDEX);
            } else {
                lua_pushvalue(vm, 1);
                lua_pushvalue(vm, 2);
                lua_rawset(vm, lua_upvalueindex(2));
            }
            return 0;
        }

        // 只支持已注册类型。请求键是控件类型，不能当作路径哈希去定位文件。
        int load_type(lua_State *vm) {
            if (lua_gettop(vm) != 1 || (lua_type(vm, 1) != LUA_THASH && lua_type(vm, 1) != LUA_TSTRING)) {
                return luaL_error(vm, "MenuBuilder.LoadFile expects a Widget key");
            }
            lua_pushvalue(vm, 1);
            lua_rawget(vm, lua_upvalueindex(2));
            const bool registered = lua_isfunction(vm, -1);
            lua_pop(vm, 1);
            record(vm, registered ? "registered" : "unavailable");
            if (!registered) {
                return luaL_error(vm, "Widget type has not been registered");
            }
            return 0;
        }

        int reject_field(lua_State *vm) {
            // FF24 静态 Widget 的构造器首次运行时才填充这两个模块字段。
            if (lua_toboolean(vm, lua_upvalueindex(1)) && Execution::from(vm).constructing &&
                lua_type(vm, 2) == LUA_TSTRING) {
                const std::string_view field = lua_tostring(vm, 2);
                if (field == "StaticData" || field == "WidgetInstancesCounter") {
                    lua_rawset(vm, 1);
                    return 0;
                }
            }
            return luaL_error(vm, "Attempt to extend a locked module");
        }

        // 预览只限制模块表新增字段，保持 module(..., package.seeall) 设置的 __index。
        int lock_table(lua_State *vm) {
            if (lua_gettop(vm) != 1 || !lua_istable(vm, 1)) {
                return luaL_error(vm, "Expected a module table");
            }
            record(vm, "lock");
            if (!lua_getmetatable(vm, 1)) {
                lua_newtable(vm);
            }
            lua_pushliteral(vm, "__newindex");
            lua_pushboolean(vm, std::string_view(lua_tostring(vm, lua_upvalueindex(1))) == "LockStaticWidgetModule");
            lua_pushcclosure(vm, reject_field, 1);
            lua_rawset(vm, -3);
            lua_setmetatable(vm, 1);
            return 0;
        }

        int in_frontend(lua_State *vm) {
            auto &exec = Execution::from(vm);
            if (lua_gettop(vm) != 0 || !exec.environment.frontend) {
                record(vm, "unavailable");
                return luaL_error(vm, "Engine.InFrontend requires zero arguments and a preview frontend value");
            }
            record(vm, *exec.environment.frontend ? "preview:true" : "preview:false");
            lua_pushboolean(vm, *exec.environment.frontend);
            return 1;
        }

        // 02aec5c0 → 02a48700，原接口接收一个布尔量并修改客户端输入掩码，无返回值。
        int block_input_mask(lua_State *vm) {
            if (lua_gettop(vm) != 1 || !lua_isboolean(vm, 1)) {
                return luaL_error(vm, "Client input mask expects one boolean");
            }
            record(vm, "blocked");
            return 0;
        }

        void install(lua_State *vm, const char *owner, std::initializer_list<Binding> functions, int registry = 0) {
            lua_newtable(vm);
            for (const auto &binding : functions) {
                if (binding.key) {
                    lua_cod_pushhash(vm, *binding.key, 0);
                } else {
                    lua_pushstring(vm, binding.name);
                }
                lua_pushfstring(vm, "%s.%s", owner, binding.name);
                if (registry) {
                    lua_pushvalue(vm, registry);
                }
                lua_pushcclosure(vm, binding.callback, registry ? 2 : 1);
                lua_rawset(vm, -3);
            }
            lua_setglobal(vm, owner);
        }
    }

    void observe_builder(lua_State *vm) {
        lua_pushliteral(vm, "MenuBuilder.registerType");
        lua_getfield(vm, -2, "registerType");
        if (!lua_isfunction(vm, -1) || lua_iscfunction(vm, -1)) {
            luaL_error(vm, "Missing original MenuBuilder.registerType");
        }
        lua_pushcclosure(vm, register_type, 2);
        lua_setfield(vm, -2, "registerType");
    }

    void bind_ff24(lua_State *vm) {
        for (const char *name : {"LockTable", "LockStaticWidgetModule"}) {
            lua_pushstring(vm, name);
            lua_pushcclosure(vm, lock_table, 1);
            lua_setglobal(vm, name);
        }
        bind_enum(vm);
        install(vm, "XHash", {{"SetAutoXHashMetatable", std::nullopt, auto_hash}});
        install(vm,
            "Engine",
            {{"InFrontend", property("InFrontend"), in_frontend},
                {"0x1a0f090aeec9c553", 0x1a0f090aeec9c553ull, block_input_mask}});
        if (Execution::from(vm).environment.construct) {
            bind_elements(vm);
            return;
        }
        lua_newtable(vm);
        install(vm,
            "MenuBuilder",
            {{"registerType", std::nullopt, register_type}, {"LoadFile", std::nullopt, load_type}},
            lua_gettop(vm));
        lua_pop(vm, 1);
    }
}
