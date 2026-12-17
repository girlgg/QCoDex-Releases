#include "execution.hpp"
#include "initialization.hpp"
#include "models.hpp"
#include "grids.hpp"
#include <algorithm>
#include <cmath>
#include <charconv>
#include <format>
#include <ranges>

namespace qcodex::lui {
    namespace {
        constexpr char metatable[] = "QCoDex.LUIElement";
        constexpr std::size_t limit = 7500;

        constexpr char model_metatable[] = "QCoDex.LUIModel";
        constexpr char image_metatable[] = "QCoDex.LUIImage";
        struct ImageHandle {
            std::uint64_t key;
            bool enabled;
        };

        /// @brief FF24 RegisterMaterial 接受类型 2 哈希或原始名称，保留原始参数供来源面板查看。
        std::uint64_t image_key(lua_State *vm, int index) {
            unsigned long long bits = 0;
            int type = 0;
            if (lua_cod_tohash(vm, index, &bits, &type) && type == 2) {
                return bits & 0x7fffffffffffffffull;
            }
            const auto hash = Execution::from(vm).image_key;
            if (hash && lua_isstring(vm, index)) {
                std::size_t length = 0;
                const auto *name = lua_tolstring(vm, index, &length);
                return hash({name, length});
            }
            luaL_error(vm, "Expected an image name or type 2 hash");
            return 0;
        }

        /// @brief cod-3c material_bindings.cpp 029beea0。同一参数复用句柄，名称与哈希分别保留调用证据，按原生键共享图片。
        int register_material(lua_State *vm) {
            if (lua_gettop(vm) < 1 || lua_gettop(vm) > 2) {
                return luaL_error(vm, "Invalid RegisterMaterial arguments");
            }
            const auto key = image_key(vm, 1);
            if (!key) {
                return 0;
            }
            const bool enabled = lua_toboolean(vm, 2) != 0;
            lua_pushvalue(vm, 1);
            lua_rawget(vm, lua_upvalueindex(1));
            if (lua_isnil(vm, -1)) {
                lua_pop(vm, 1);
                auto *handle = static_cast<ImageHandle *>(lua_newuserdata(vm, sizeof(ImageHandle)));
                handle->key = key;
                luaL_getmetatable(vm, image_metatable);
                lua_setmetatable(vm, -2);
                lua_newtable(vm);
                lua_pushvalue(vm, 1);
                lua_rawseti(vm, -2, 1);
                lua_setfenv(vm, -2);
                lua_pushvalue(vm, 1);
                lua_pushvalue(vm, -2);
                lua_rawset(vm, lua_upvalueindex(1));
            }
            static_cast<ImageHandle *>(lua_touserdata(vm, -1))->enabled = enabled;
            return 1;
        }

        /// @brief cod-3c color_property_bindings.cpp，029b5a20 / 029b5cd0。整数采用 0xRRGGBB。
        std::array<float, 3> read_rgb(lua_State *vm) {
            if (lua_isnumber(vm, 2)) {
                const auto value = static_cast<std::uint32_t>(lua_tointeger(vm, 2));
                constexpr float unit = 1.f / 255.f;
                return {float((value >> 16) & 255) * unit, float((value >> 8) & 255) * unit, float(value & 255) * unit};
            }
            luaL_checktype(vm, 2, LUA_TTABLE);
            std::array<float, 3> result{};
            int channel = 0;
            for (const char *name : {"r", "g", "b"}) {
                lua_getfield(vm, 2, name);
                result[channel++] = static_cast<float>(luaL_checknumber(vm, -1));
                lua_pop(vm, 1);
            }
            return result;
        }

        int slot(lua_State *vm, int index, bool allow_closed = false) {
            const int id = *static_cast<int *>(luaL_checkudata(vm, index, metatable));
            const auto &pool = Execution::from(vm).elements;
            if (id < 0 || static_cast<std::size_t>(id) >= pool.size() || (pool[id].closed && !allow_closed)) {
                luaL_error(vm, "Invalid or released LUI element");
            }
            return id;
        }

        Element &element(lua_State *vm, int index = 1) {
            return Execution::from(vm).elements[slot(vm, index)];
        }

        void trace(lua_State *vm, Element &object, std::string group, std::string method, std::string value) {
            auto &exec = Execution::from(vm);
            auto stack = exec.stack(vm);
            exec.trace_bytes += stack.size() + method.size() + value.size();
            if (++exec.writes > 32768 || exec.trace_bytes > 16 * 1024 * 1024) {
                luaL_error(vm, "Widget operation limit reached");
            }
            if (!exec.active_subscriptions.empty() && (group == "property" || group == "layout" || group == "tween")) {
                const auto index = static_cast<std::size_t>(&object - exec.elements.data());
                exec.subscription_writes[exec.active_subscriptions.back()].emplace(index, method);
            }
            object.node.history.push_back({std::move(group), std::move(method), std::move(value), std::move(stack)});
        }

        int create(lua_State *vm) {
            auto &exec = Execution::from(vm);
            if (exec.elements.size() >= limit) {
                return luaL_error(vm, "Widget element pool exhausted");
            }
            const char *type = lua_tostring(vm, lua_upvalueindex(1));
            const auto index = static_cast<int>(exec.elements.size());
            auto &item = exec.elements.emplace_back();
            item.node.type = type;
            item.node.name = type;
            auto *id = static_cast<int *>(lua_newuserdata(vm, sizeof(int)));
            *id = index;
            luaL_getmetatable(vm, metatable);
            lua_setmetatable(vm, -2);
            lua_newtable(vm);
            if (item.node.type == "TabManager" && lua_istable(vm, 1)) {
                lua_pushvalue(vm, 1);
                lua_setfield(vm, -2, "tabOptions");
            }
            lua_setfenv(vm, -2);
            lua_pushvalue(vm, -1);
            item.ref = luaL_ref(vm, LUA_REGISTRYINDEX);
            trace(vm, item, "create", "ConstructLUIElement", type);
            if (item.node.type == "UIMenu") {
                // cod-3c LUIMenu.lua，UIMenu.CreateData 标记菜单实例。
                lua_pushboolean(vm, 1);
                lua_setfield(vm, -2, "_isMenu");
            }
            return 1;
        }

        // FF24 029bebb0 / 029c8080。动态字段按原生键读取，找不到才回退到方法。
        int lookup(lua_State *vm) {
            slot(vm, 1, true);
            lua_getfenv(vm, 1);
            push_key(vm, 2);
            lua_rawget(vm, -2);
            if (lua_isnil(vm, -1)) {
                lua_pushvalue(vm, 2);
                lua_rawget(vm, lua_upvalueindex(1));
            }
            return 1;
        }

        int assign(lua_State *vm) {
            auto &item = element(vm);
            lua_getfenv(vm, 1);
            push_key(vm, 2);
            unsigned long long bits = 0;
            int type = 0;
            const bool hashed = lua_cod_tohash(vm, -1, &bits, &type);
            if (hashed && type == 0 && bits == property("_modelPath")) {
                item.node.model_path = lua_type(vm, 3) == LUA_TSTRING ? describe(vm, 3) : std::string{};
            }
            if (hashed && type == 0 && bits == property("id") && lua_type(vm, 3) == LUA_TSTRING) {
                item.node.name = describe(vm, 3);
                if (item.node.type == "UIMenu" && Execution::from(vm).elements.front().ref == item.ref) {
                    lua_getfield(vm, LUA_REGISTRYINDEX, "preview.activeMenu");
                    lua_pushvalue(vm, 3);
                    lua_setfield(vm, -2, "name");
                    lua_pop(vm, 1);
                }
            }
            trace(vm, item, "lua", describe(vm, 2), describe(vm, 3));
            // 保留状态表中的闭包键。状态注册与序列播放分别记录。
            if (hashed && type == 0 && bits == 0x6bd5d934d3cd91e5ull && lua_istable(vm, 3)) {
                lua_pushnil(vm);
                while (lua_next(vm, 3)) {
                    if (lua_isfunction(vm, -1)) {
                        trace(vm, item, "state", "States", describe(vm, -2));
                    }
                    lua_pop(vm, 1);
                }
            }
            lua_pushvalue(vm, 3);
            lua_rawset(vm, -3);
            return 0;
        }

        void detach(lua_State *vm, int id) {
            auto &items = Execution::from(vm).elements;
            auto &child = items[id];
            if (child.parent >= 0) {
                auto &parent = items[child.parent].node;
                std::erase(parent.children, static_cast<std::size_t>(id));
                trace(vm, items[child.parent], "tree", "removeChild", child.node.name);
                trace(vm, child, "tree", "removeElement", parent.name);
                child.parent = -1;
            }
        }

        // 029c1890 普通挂接优先级升序，相同优先级稳定。相对插入按目标兄弟定位。
        void attach(lua_State *vm, int parent, int child, int sibling, bool after) {
            auto &items = Execution::from(vm).elements;
            if (parent < 0 || items[child].parent >= 0 || items[parent].closed) {
                luaL_error(vm, "Invalid LUI parent or duplicate child");
            }
            for (int p = parent; p >= 0; p = items[p].parent) {
                if (p == child) {
                    luaL_error(vm, "LUI hierarchy cycle");
                }
            }
            auto &children = items[parent].node.children;
            auto at = children.end();
            if (sibling >= 0) {
                at = std::ranges::find(children, static_cast<std::size_t>(sibling));
                if (at == children.end()) {
                    luaL_error(vm, "LUI sibling mismatch");
                }
                if (after) {
                    ++at;
                }
            } else {
                at = std::ranges::find_if(children, [&](auto other) {
                    return items[other].priority > items[child].priority;
                });
            }
            children.insert(at, child);
            items[child].parent = parent;
            trace(vm, items[child], "tree", lua_tostring(vm, lua_upvalueindex(1)), items[parent].node.name);
        }

        int relation(lua_State *vm) {
            const std::string_view method = lua_tostring(vm, lua_upvalueindex(1));
            auto &pool = Execution::from(vm).elements;
            const int id = slot(vm, 1, method == "IsClosed" || method == "close" || method == "closeTree");
            auto &item = pool[id];
            const auto &children = item.node.children;
            int result = -1;
            if (method == "IsClosed") {
                lua_pushboolean(vm, item.closed);
            } else if (method == "closeTree") {
                // 从最末叶子向上释放，不在宿主栈递归遍历 Lua 层级。
                int cursor = id;
                while (!pool[cursor].closed) {
                    auto &branch = pool[cursor];
                    if (!branch.node.children.empty()) {
                        cursor = static_cast<int>(branch.node.children.back());
                        continue;
                    }
                    const int parent = branch.parent;
                    detach(vm, cursor);
                    branch.closed = true;
                    if (cursor == id) {
                        break;
                    }
                    cursor = parent;
                }
                return 0;
            } else if (method == "close") {
                if (!item.closed) {
                    detach(vm, id);
                    while (!children.empty()) {
                        detach(vm, static_cast<int>(children.back()));
                    }
                    item.closed = true;
                }
                return 0;
            } else if (method == "addElement" || method == "addElementToC") {
                if (luaL_testudata(vm, 2, scene_reference_type)) {
                    trace(vm, item, "request", "SkippedSceneReference", std::string(method));
                    return 0;
                }
                attach(vm, id, slot(vm, 2), -1, false);
                return 0;
            } else if (method == "removeElement" || method == "removeElementFromC") {
                const int child = slot(vm, 2);
                if (pool[child].parent != id) {
                    return luaL_error(vm, "Element is not attached to this parent");
                }
                detach(vm, child);
                return 0;
            } else if (method.starts_with("addElement")) {
                const int other = slot(vm, 2);
                attach(vm, pool[other].parent, id, other, method.starts_with("addElementAfter"));
                return 0;
            } else if (method == "setPriority") {
                const int value = luaL_checkint(vm, 2);
                const int parent = item.parent;
                if (item.priority != value) {
                    detach(vm, id);
                    item.priority = value;
                    if (parent >= 0) {
                        attach(vm, parent, id, -1, false);
                    }
                }
                trace(vm, item, "property", "Priority", std::to_string(value));
                return 0;
            } else if (method == "getPriority") {
                lua_pushinteger(vm, item.priority);
            } else if (method == "getNumChildren") {
                lua_pushinteger(vm, children.size());
            } else {
                if (method == "getParent") {
                    result = item.parent;
                } else if (method == "getFirstChild" || method == "getLastChild") {
                    if (!children.empty()) {
                        result = static_cast<int>(method == "getFirstChild" ? children.front() : children.back());
                    }
                } else if (item.parent >= 0) {
                    const auto &siblings = pool[item.parent].node.children;
                    const auto at = std::ranges::find(siblings, static_cast<std::size_t>(id));
                    if (at != siblings.end()) {
                        if (method == "getNextSibling" && at + 1 != siblings.end()) {
                            result = static_cast<int>(*(at + 1));
                        } else if (method == "getPreviousSibling" && at != siblings.begin()) {
                            result = static_cast<int>(*(at - 1));
                        }
                    }
                }
                if (result < 0) {
                    lua_pushnil(vm);
                } else {
                    lua_rawgeti(vm, LUA_REGISTRYINDEX, pool[result].ref);
                }
            }
            return 1;
        }

        std::string arguments(lua_State *vm, int first) {
            std::string result;
            for (int i = first; i <= lua_gettop(vm) && i < first + 12; ++i) {
                if (i != first) {
                    result += ", ";
                }
                result += describe(vm, i);
            }
            if (lua_gettop(vm) >= first + 12) {
                result += ", …";
            }
            return result;
        }

        constexpr const char *fields[] = {
            "LeftAnchor", "RightAnchor", "TopAnchor", "BottomAnchor", "Left", "Right", "Top", "Bottom"};

        /// @brief 记录原始锚点、偏移及带时长目标，不在构造期间推进时间。
        int layout(lua_State *vm) {
            auto &item = element(vm);
            const auto *method = lua_tostring(vm, lua_upvalueindex(1));
            const std::string_view name = method;
            if (name == "GetAnchorsAndPosition") {
                lua_createtable(vm, 0, 8);
                for (int i = 0; i < 8; ++i) {
                    lua_pushnumber(vm, item.node.inputs.bounds[i]);
                    std::string key = fields[i];
                    key[0] = static_cast<char>(key[0] + 32);
                    lua_setfield(vm, -2, key.c_str());
                }
                return 1;
            }
            int first = 0;
            int count = name == "SetAnchorsAndPosition" ? 8 : 4;
            if (name != "SetAnchors" && count != 8) {
                for (; first < 8 && name.substr(3) != fields[first]; ++first) {
                }
                if (first == 8) {
                    return luaL_error(vm, "Unsupported layout setter");
                }
                count = 1;
            }
            if (lua_gettop(vm) < count + 1 || lua_gettop(vm) > count + 3) {
                return luaL_error(vm, "Invalid layout arguments");
            }
            const auto duration = luaL_optint(vm, count + 2, 0);
            for (int i = 0; i < count; ++i) {
                const double value = i < 4 && count >= 4 && lua_isboolean(vm, i + 2) ? lua_toboolean(vm, i + 2)
                                                                                     : luaL_checknumber(vm, i + 2);
                if (!std::isfinite(value)) {
                    return luaL_error(vm, "Non-finite layout value");
                }
                if (duration <= 0) {
                    item.node.inputs.bounds[first + i] = value;
                    item.node.inputs.written[first + i] = true;
                }
                trace(vm, item, duration > 0 ? "tween" : "layout", fields[first + i], std::format("{}", value));
            }
            trace(vm, item, duration > 0 ? "tween" : "setter", method, arguments(vm, 2));
            return 0;
        }

        /// @brief cod-3c tween_bindings.cpp，02dfe6b0。等待句柄仅暴露已登记的完成回调，不直接执行。
        int completion(lua_State *vm) {
            if (std::string_view(luaL_checkstring(vm, 2)) == "onComplete") {
                auto &item = element(vm, lua_upvalueindex(1));
                trace(vm, item, "tween", "onComplete", describe(vm, 3));
                lua_getfenv(vm, 1);
                lua_pushvalue(vm, 3);
                lua_setfield(vm, -2, "onComplete");
            }
            return 0;
        }

        /// @brief TabManager.lua:35..49、93..105。由原版回调构造可见的静态页签，保留数据和索引。
        /// 不派发焦点切换或打开子页面。Lua 回调可能扩容元素池，跨调用只保留索引。
        int set_tabs(lua_State *vm) {
            const int owner = slot(vm, 1);
            luaL_checktype(vm, 2, LUA_TTABLE);
            lua_getfenv(vm, 1);
            lua_getfield(vm, -1, "tabOptions");
            luaL_checktype(vm, -1, LUA_TTABLE);
            const int options = lua_gettop(vm);
            const auto count = lua_objlen(vm, 2);
            if (count > limit) {
                return luaL_error(vm, "Too many tab definitions");
            }
            lua_getfield(vm, options, "spacing");
            const float spacing = static_cast<float>(luaL_optnumber(vm, -1, 0));
            if (!std::isfinite(spacing)) {
                return luaL_error(vm, "Invalid tab spacing");
            }
            lua_pop(vm, 1);
            lua_pushvalue(vm, 2);
            lua_setfield(vm, -3, "tabData");
            auto &pool = Execution::from(vm).elements;
            // TabManager.lua:56..63。重复设置只拆除本管理器先前生成的页签。
            lua_getfield(vm, options - 1, "tabElements");
            if (lua_istable(vm, -1)) {
                const int previous = static_cast<int>(lua_objlen(vm, -1));
                for (int i = 1; i <= previous; ++i) {
                    lua_rawgeti(vm, -1, i);
                    const auto child = slot(vm, -1, true);
                    if (pool[child].parent == owner) {
                        detach(vm, child);
                    }
                    lua_pop(vm, 1);
                }
            }
            lua_pop(vm, 1);
            lua_newtable(vm);
            lua_pushvalue(vm, -1);
            lua_setfield(vm, options - 1, "tabElements");
            const int tabs = lua_gettop(vm);
            if (!pool[owner].node.inputs.tab_spacing) {
                pool[owner].node.inputs.tab_spacing = spacing;
            }
            trace(vm, pool[owner], "property", "SetTabs", std::to_string(count));
            for (std::size_t i = 0; i < count; ++i) {
                if (Execution::from(vm).stop.stop_requested()) {
                    return luaL_error(vm, "Tab construction interrupted");
                }
                lua_settop(vm, tabs);
                lua_rawgeti(vm, 2, static_cast<int>(i + 1));
                const int data = lua_gettop(vm);
                luaL_checktype(vm, data, LUA_TTABLE);
                lua_getfield(vm, data, "isVisible");
                if (lua_isboolean(vm, -1) && !lua_toboolean(vm, -1)) {
                    continue;
                }
                lua_getfield(vm, data, "buildSpecificTab");
                if (lua_isfunction(vm, -1)) {
                    lua_call(vm, 0, 1);
                } else {
                    lua_getfield(vm, options, "buildTab");
                    lua_pushinteger(vm, static_cast<int>(i));
                    lua_call(vm, 1, 1);
                }
                const int tab = lua_gettop(vm);
                const int child = slot(vm, tab);
                auto &tab_node = pool[child].node;
                tab_node.tab_index = static_cast<int>(i);
                // 只读原始行内的函数来源，不调用选页逻辑，也不把闭包猜成工厂。
                lua_pushliteral(vm, "focusFunction");
                lua_rawget(vm, data);
                if (lua_isfunction(vm, -1)) {
                    lua_Debug info{};
                    if (lua_getinfo(vm, ">S", &info) && info.source) {
                        tab_node.tab_reference =
                            std::format("{}:{}", std::string_view(info.source).substr(0, 160), info.linedefined);
                    }
                } else {
                    lua_pop(vm, 1);
                }
                lua_pushfstring(vm, "tab%d", static_cast<int>(i));
                lua_setfield(vm, tab, "id");
                lua_pushinteger(vm, static_cast<int>(i));
                lua_setfield(vm, tab, "index");
                lua_pushvalue(vm, tab);
                lua_rawseti(vm, tabs, static_cast<int>(lua_objlen(vm, tabs)) + 1);
                attach(vm, owner, child, -1, false);
                lua_getfield(vm, tab, "Setup");
                if (lua_isfunction(vm, -1)) {
                    lua_pushvalue(vm, tab);
                    lua_pushvalue(vm, data);
                    lua_call(vm, 2, 0);
                }
                lua_getfield(vm, data, "disabled");
                if (lua_isboolean(vm, -1) && lua_toboolean(vm, -1)) {
                    pool[child].disabled = true;
                }
            }
            return 0;
        }

        int current_menu(lua_State *vm) {
            auto &items = Execution::from(vm).elements;
            for (int id = slot(vm, 1); id >= 0; id = items[id].parent) {
                if (items[id].node.type == "UIMenu") {
                    lua_rawgeti(vm, LUA_REGISTRYINDEX, items[id].ref);
                    return 1;
                }
            }
            lua_pushnil(vm);
            return 1;
        }

        /// @brief TabManager.lua 151..184、1094..1114。只触发静态标签的首次聚焦。
        /// Lua 的数据行从 1 起，焦点回调的 index 从 0 起；回调可扩容控件池。
        int focus_initial_tab(lua_State *vm) {
            auto &exec = Execution::from(vm);
            const int owner = slot(vm, 1);
            lua_getfenv(vm, 1);
            lua_getfield(vm, 2, "tabData");
            lua_getfield(vm, 2, "tabElements");
            if (!lua_istable(vm, 3) || !lua_istable(vm, 4)) {
                return 0;
            }
            const int controller = exec.environment.construct->controller;
            const auto count = lua_objlen(vm, 4);
            int selected = -1;
            for (std::size_t i = 0; i < count; ++i) {
                lua_settop(vm, 4);
                lua_rawgeti(vm, 4, static_cast<int>(i + 1));
                const auto &tab = element(vm, 5);
                if (tab.disabled || !tab.node.inputs.visible || tab.parent != owner) {
                    continue;
                }
                lua_getfield(vm, 5, "index");
                const int index = luaL_checkint(vm, -1);
                if (index < 0 || static_cast<std::size_t>(index) >= lua_objlen(vm, 3)) {
                    return luaL_error(vm, "Invalid tab index");
                }
                lua_rawgeti(vm, 3, index + 1);
                lua_getfield(vm, -1, "hasDefaultFocus");
                if (lua_isfunction(vm, -1)) {
                    lua_pushvalue(vm, 1);
                    lua_pushinteger(vm, controller);
                    lua_call(vm, 2, 1);
                }
                if (lua_toboolean(vm, -1)) {
                    selected = index;
                    break;
                }
                if (selected < 0) {
                    selected = index;
                }
            }
            if (selected < 0) {
                return 0;
            }
            lua_settop(vm, 4);
            lua_rawgeti(vm, 3, selected + 1);
            lua_getfield(vm, -1, "focusFunction");
            if (!lua_isfunction(vm, -1)) {
                return 0;
            }
            lua_pushinteger(vm, selected);
            lua_setfield(vm, 1, "_currentTab");
            exec.elements[owner].node.active_tab = selected;
            trace(vm, exec.elements[owner], "event", "FocusTab", std::to_string(selected));
            lua_pushvalue(vm, 1);
            lua_pushinteger(vm, controller);
            lua_pushinteger(vm, selected);
            lua_getglobal(vm, "FocusType");
            lua_getfield(vm, -1, "MenuFlow");
            lua_remove(vm, -2);
            lua_pushnil(vm);
            lua_pushnil(vm);
            lua_call(vm, 6, 0);
            return 0;
        }

        /// @brief 构造期仅返回当前设计偏移。完整锚点在树构造结束后统一换算。
        int layout_metric(lua_State *vm) {
            const auto &b = element(vm).node.inputs.bounds;
            const std::string_view name = lua_tostring(vm, lua_upvalueindex(1));
            lua_pushnumber(vm, name == "GetElementLeft" ? b[4] : name == "GetElementWidth" ? b[5] - b[4] : b[7] - b[6]);
            return 1;
        }

        int set_height(lua_State *vm) {
            const double top = element(vm).node.inputs.bounds[6];
            const double height = luaL_checknumber(vm, 2);
            lua_getfield(vm, 1, "SetBottom");
            lua_pushvalue(vm, 1);
            lua_pushnumber(vm, top + height);
            lua_call(vm, 2, 0);
            return 0;
        }

        int content_size(lua_State *vm) {
            const auto &b = element(vm).node.inputs.bounds;
            lua_pushnumber(vm, std::max(0., double(b[5] - b[4])));
            lua_pushnumber(vm, std::max(0., double(b[7] - b[6])));
            return 2;
        }

        /// @brief 文字排版接入前用控件自身的设计宽度扣除文本左右留白。
        int text_width(lua_State *vm) {
            const auto &text = element(vm);
            const auto &pool = Execution::from(vm).elements;
            const auto &b = text.node.inputs.bounds;
            double width = b[5] - b[4];
            if (text.parent >= 0) {
                const auto &parent = pool[text.parent].node.inputs.bounds;
                width += (1 - b[0] - b[1]) * (parent[5] - parent[4]);
            }
            note(vm, "LAYOUT.GetTextWidth", "preview:layout width");
            lua_pushnumber(vm, std::max(width, 0.0));
            return 1;
        }

        /// @brief cod-3c font_bindings.cpp 029c81e0，type 2 的字体引用按低 63 位选取。
        void text_property(lua_State *vm, TextState &text, std::string_view name) {
            const auto get_font = [&](int at) {
                unsigned long long bits = 0;
                int type = 0;
                text.font.reset();
                if (lua_cod_tohash(vm, at, &bits, &type) && type == 2) {
                    text.font = bits & 0x7fffffffffffffffull;
                }
            };
            if (name == "SetFont") {
                get_font(2);
            } else if (name == "SetFontStyle" && lua_istable(vm, 2)) {
                lua_pushliteral(vm, "size");
                lua_rawget(vm, 2);
                text.size = static_cast<float>(lua_tonumber(vm, -1));
                lua_pop(vm, 1);
                lua_cod_pushhash(vm, 0x0287ae838afa4b96ull, 0);
                lua_rawget(vm, 2);
                get_font(-1);
                lua_pop(vm, 1);
            } else if (name == "SetFontSize") {
                text.size = static_cast<float>(lua_tonumber(vm, 2));
            } else if (name == "SetMinFontSize") {
                text.minimum = static_cast<float>(lua_tonumber(vm, 2));
            } else if (name == "SetAlignment") {
                text.horizontal = describe(vm, 2);
            } else if (name == "SetVerticalAlignment") {
                text.vertical = describe(vm, 2);
            } else if (name == "setCaseStyle") {
                text.uppercase = describe(vm, 2) == "Uppercase";
            } else if (name == "SetWordWrap") {
                text.wrap = lua_toboolean(vm, 2);
            }
        }

        /// @brief 分别处理可读属性、写入、事件、订阅与动画注册，不调度游戏回调。
        int attribute(lua_State *vm) {
            auto &item = element(vm);
            const auto *method = lua_tostring(vm, lua_upvalueindex(1));
            const std::string_view name = method;
            if (name == "GetNumChildren") {
                lua_pushinteger(vm, static_cast<lua_Integer>(item.node.children.size()));
                return 1;
            }
            if (name == "GetFocusPositionIndex") {
                lua_pushnil(vm);
                return 1;
            }
            // cod-3c LUIElement.lua:1760 的注册事件只保留来源，静态预览不派发输入。
            if (name == "RegisterActionable" || name == "UnregisterActionable" || name == "closeChildren" ||
                name == "restoreFocusFromSaveData") {
                trace(vm, item, "event", method, arguments(vm, 2));
                return 0;
            }
            if (name == "Wait") {
                luaL_checknumber(vm, 2);
                trace(vm, item, "tween", method, arguments(vm, 2));
                lua_newuserdata(vm, 1);
                lua_newtable(vm);
                lua_setfenv(vm, -2);
                lua_newtable(vm);
                lua_pushvalue(vm, 1);
                lua_pushcclosure(vm, completion, 1);
                lua_getfenv(vm, -3);
                lua_setfield(vm, -3, "__index");
                lua_setfield(vm, -2, "__newindex");
                lua_setmetatable(vm, -2);
                lua_pushvalue(vm, -1);
                item.callbacks.push_back(luaL_ref(vm, LUA_REGISTRYINDEX));
                return 1;
            }
            if (name == "GetImage") {
                lua_getfenv(vm, 1);
                lua_getfield(vm, -1, "image");
                return 1;
            }
            if (name == "IsVisible") {
                lua_pushboolean(vm, item.node.inputs.visible);
                return 1;
            }
            if (name == "IsDisabled") {
                lua_pushboolean(vm, item.disabled);
                return 1;
            }
            // LUIButton.lua:566。预览记录切换与目标状态，不派发游戏事件。
            if (name == "SetButtonDisabled") {
                luaL_checkany(vm, 2);
                const bool disabled = lua_toboolean(vm, 2);
                if (item.disabled != disabled) {
                    trace(vm, item, "event", "processEvent", disabled ? "disable" : "enable");
                    item.disabled = disabled;
                }
                trace(vm, item, "property", "Disabled", disabled ? "true" : "false");
                return 0;
            }
            if (name == "SetDisabled") {
                item.disabled = lua_toboolean(vm, 2);
            }
            auto &inputs = item.node.inputs;
            if (item.node.type == "TabManager") {
                if (name == "SetAlignment") {
                    inputs.center_tabs =
                        lua_type(vm, 2) == LUA_TSTRING && std::string_view(lua_tostring(vm, 2)) == "Center";
                } else if (name == "SetTabSpacing") {
                    const float spacing = static_cast<float>(luaL_checknumber(vm, 2));
                    if (!std::isfinite(spacing)) {
                        return luaL_error(vm, "Invalid tab spacing");
                    }
                    inputs.tab_spacing = spacing;
                }
            }
            if (name == "GetHorizontalPivot" || name == "GetVerticalPivot") {
                lua_pushinteger(vm,
                    name == "GetHorizontalPivot" ? int(inputs.pivot_flags & 3)
                                                 : (static_cast<std::int8_t>(inputs.pivot_flags) >> 2));
                return 1;
            }
            if (name == "GetAlpha") {
                lua_pushnumber(vm, item.node.inputs.alpha);
                return 1;
            }
            if (name == "getText") {
                lua_pushlstring(vm, item.text.data(), item.text.size());
                return 1;
            }
            // 只在收到安装请求的控件上登记后续调用，保留参数，不运行场景逻辑。
            if (name == "SetupFrontendCameraMover") {
                lua_getfenv(vm, 1);
                for (const char *request :
                    {"SetLimits", "SetSwayValues", "SetVelocity", "SetPanMouse", "SetZoomWheel"}) {
                    lua_cod_pushhash(vm, property(request), 0);
                    lua_pushstring(vm, request);
                    lua_pushcclosure(vm, [](lua_State *state) {
                        trace(state,
                            element(state),
                            "request",
                            lua_tostring(state, lua_upvalueindex(1)),
                            arguments(state, 2));
                        return 0;
                    }, 1);
                    lua_rawset(vm, -3);
                }
                lua_pop(vm, 1);
            }
            if (name == "AnimateSequence" || name == "AnimateLoop" || name == "RefreshAnimation" ||
                name == "SetState" || name == "SetupFrontendCameraMover") {
                trace(vm, item, "request", method, arguments(vm, 2));
                return 0;
            }
            if (name == "ValidateAnimationState" || name == "UpdateAnimationState") {
                trace(vm, item, "state", method, "");
                return 0;
            }
            if (name.ends_with("EventHandler") || name == "registerOmnvarHandler" ||
                name == "AddGamepadEventCallback" || name == "SetPostSetupFunc" ||
                name == "RegisterAnimationSequence") {
                const char *group = name == "RegisterAnimationSequence" ? "sequence" : "event";
                trace(vm, item, group, method, arguments(vm, 2));
                // 回调只保留在当前 VM，不向游戏注册，也不在检查阶段调度。
                for (int i = 2; i <= lua_gettop(vm); ++i) {
                    if (lua_isfunction(vm, i) || lua_istable(vm, i)) {
                        lua_pushvalue(vm, i);
                        item.callbacks.push_back(luaL_ref(vm, LUA_REGISTRYINDEX));
                    }
                }
                return 0;
            }
            if (name == "SetChildMargin") {
                auto &bounds = element(vm, 2).node.inputs;
                const int axis = item.node.type == "UIVerticalStackedLayout" ? 4 : 3;
                bounds.leading_margin = static_cast<float>(lua_tonumber(vm, axis));
                bounds.trailing_margin = static_cast<float>(lua_tonumber(vm, axis + 2));
                trace(vm, item, "layout", method, arguments(vm, 2));
                return 0;
            }
            if (name == "SetSpacing") {
                inputs.spacing = static_cast<float>(luaL_checknumber(vm, 2));
            }
            const bool vertical = item.node.type == "UIVerticalStackedLayout" || item.node.type == "UIVerticalList";
            if (vertical || item.node.type == "UIHorizontalStackedLayout" || item.node.type == "UIHorizontalList") {
                if (name == "SetPadding") {
                    inputs.stack_padding = static_cast<float>(lua_tonumber(vm, vertical ? 3 : 2));
                } else if (name == "SetIgnoreInvisibleChildren") {
                    inputs.ignore_invisible = lua_toboolean(vm, 2);
                } else if (name == (vertical ? "SetVerticalAlignment" : "SetAlignment") && lua_isstring(vm, 2)) {
                    const std::string_view align = lua_tostring(vm, 2);
                    inputs.stack_alignment = align == "Right" || align == "Bottom" ? 1.f
                        : align == "Middle" || align == "Center"                   ? 0.5f
                                                                                   : 0.f;
                }
            }
            if (name == "SetRenderChildrenFirst") {
                // cod-3c lui_element_bindings.cpp，029b5fe0。仅布尔 true 置位。
                inputs.children_first = lua_isboolean(vm, 2) && lua_toboolean(vm, 2);
                trace(vm, item, "property", method, inputs.children_first ? "true" : "false");
                return 0;
            }
            if (lua_gettop(vm) < 2) {
                return luaL_error(vm, "Expected a property value for %s", method);
            }
            const bool is_text = name == "setText" || name == "setTextInC" || name == "setTextNoUpdate" ||
                name == "setTextAndUpdateIfChanged";
            auto &image = item.node.image;
            if (name == "SetPixelGridEnabled") {
                image.grid_enabled = lua_toboolean(vm, 2) != 0;
            } else if (name == "SetupMaskCornerSize" || name.starts_with("SetPixelGrid")) {
                const auto value = static_cast<float>(luaL_checknumber(vm, 2));
                if (!std::isfinite(value)) {
                    return luaL_error(vm, "Invalid UI layer parameter");
                }
                if (name == "SetupMaskCornerSize") {
                    image.mask_radius = std::max(0.f, value);
                } else if (name == "SetPixelGridContrast") {
                    image.grid_contrast = value;
                } else {
                    constexpr std::array<std::string_view, 4> dimensions{"SetPixelGridBlockWidth",
                        "SetPixelGridBlockHeight",
                        "SetPixelGridGutterWidth",
                        "SetPixelGridGutterHeight"};
                    const auto pos = std::ranges::find(dimensions, name);
                    if (pos != dimensions.end()) {
                        image.grid_size[pos - dimensions.begin()] = static_cast<int>(lua_tointeger(vm, 2));
                    }
                }
            }
            float *uv = nullptr;
            if (name == "SetUMin") {
                uv = &image.u_min;
            } else if (name == "SetUMax") {
                uv = &image.u_max;
            } else if (name == "SetVMin") {
                uv = &image.v_min;
            } else if (name == "SetVMax") {
                uv = &image.v_max;
            }
            const bool tweenable = name == "SetAlpha" || name == "SetRGB" || name == "setImage" || name == "setText" ||
                name == "SetScale" || name == "SetZRotation" || name == "SetRGBFromInt" || name == "SetRGBFromTable" ||
                name == "SetBrightness" || name == "SetScrollingOverlayAlpha";
            const bool animated = (uv || tweenable) && lua_isnumber(vm, 3) && lua_tonumber(vm, 3) > 0;
            if (name == "SetBrightness" || name == "SetScrollingOverlayAlpha") {
                const float value = static_cast<float>(luaL_checknumber(vm, 2));
                if (!std::isfinite(value)) {
                    return luaL_error(vm, "Non-finite UI effect value");
                }
                if (!animated) {
                    if (name == "SetBrightness") {
                        // cod-3c render_property_bindings.cpp，02af3430 → 029b1350。
                        inputs.brightness = std::clamp(value, -1.f, 1.f);
                    } else {
                        image.scrolling_overlay_alpha = value;
                    }
                }
            } else if (name == "SetParentHasFocus") {
                item.node.text.parent_focused = lua_toboolean(vm, 2) != 0;
            } else if (name == "SetBlendMode") {
                image.blend = describe(vm, 2);
            } else if (name == "setUseStencil") {
                image.stencil = lua_toboolean(vm, 2) != 0;
            } else if (name == "Setup9SliceImage" || name == "SetupNonUniform9SliceImage" ||
                name == "Setup3SliceHorizontalImage" || name == "Setup3SliceVerticalImage") {
                // cod-3c image_border_bindings.cpp 02b8ad60，边距和 UV 各占一个字节。
                const bool separate = name == "SetupNonUniform9SliceImage";
                const bool nine = separate || name == "Setup9SliceImage";
                const int count = separate ? 4 : nine ? 2 : 1;
                image.auto_slice = nine && lua_tonumber(vm, 2) == 0 && !separate;
                for (int i = 0; i < 4; ++i) {
                    const int arg = 2 + (separate ? i : nine ? i / 2 : 0);
                    const bool active = nine || (i < 2) == (name == "Setup3SliceHorizontalImage");
                    const double size = lua_tonumber(vm, arg), fraction = lua_tonumber(vm, arg + count);
                    if (!std::isfinite(size) || !std::isfinite(fraction)) {
                        return luaL_error(vm, "Invalid slice");
                    }
                    image.margins[i] = active ? float(std::trunc(std::clamp(size, 0., 255.))) : 0;
                    image.fractions[i] = active ? float(std::trunc(std::clamp(fraction, 0., 1.) * 255.) / 255.) : 0;
                }
            } else if (name == "SetMask") {
                image.mask_node = slot(vm, 2);
                // cod-3c mask_bindings.cpp，02c16e80 将第二个控件改为专用遮罩绘制角色。
                element(vm, 2).node.image.mask = true;
            } else if (!animated && uv) {
                // render_property_bindings.cpp，属性 19 至 22。带时长的写入只登记目标。
                *uv = static_cast<float>(luaL_checknumber(vm, 2));
                if (!std::isfinite(*uv)) {
                    return luaL_error(vm, "Non-finite image UV");
                }
            } else if (!animated && (name == "SetRGB" || name == "SetRGBFromInt" || name == "SetRGBFromTable")) {
                inputs.rgb = read_rgb(vm);
                if (item.node.type == "UIImage" && !image.key) {
                    image.solid = true;
                }
            } else if (!animated && name == "setImage") {
                image.solid = false;
                if (lua_isnil(vm, 2)) {
                    image.key.reset();
                } else if (const auto *handle = static_cast<ImageHandle *>(luaL_testudata(vm, 2, image_metatable))) {
                    image.key = handle->key;
                } else {
                    image.key = image_key(vm, 2);
                }
                lua_getfenv(vm, 1);
                lua_pushvalue(vm, 2);
                lua_setfield(vm, -2, "image");
                lua_pop(vm, 1);
            }
            // cod-3c transform_property_bindings.cpp，029c0bb0。表分量按原始整数索引读取。
            if (!animated && name == "SetScale") {
                if (lua_istable(vm, 2)) {
                    for (int axis = 0; axis < 2; ++axis) {
                        lua_rawgeti(vm, 2, axis + 1);
                        inputs.scale[axis] = static_cast<float>(lua_tonumber(vm, -1));
                        lua_pop(vm, 1);
                    }
                } else {
                    inputs.scale.fill(static_cast<float>(luaL_checknumber(vm, 2)));
                }
            } else if (!animated && name == "SetZRotation") {
                inputs.rotation_degrees = static_cast<float>(luaL_checknumber(vm, 2));
            } else if (name == "SetHorizontalPivot") {
                inputs.pivot_flags = (inputs.pivot_flags & 0xfc) | (unsigned(luaL_checkinteger(vm, 2)) & 0xff);
            } else if (name == "SetVerticalPivot") {
                inputs.pivot_flags = (inputs.pivot_flags & 3) | ((unsigned(luaL_checkinteger(vm, 2)) << 2) & 0xff);
            } else if (name == "SetVisible") {
                inputs.visible = lua_toboolean(vm, 2) != 0;
            } else if (name == "SetVisibility") {
                // element.cpp 029b92c0 写入 bit24，draw.cpp 029ab152 遇到该位即跳过。
                inputs.visible = static_cast<std::uint8_t>(lua_tointeger(vm, 2)) != 1;
            } else if (!animated && name == "SetAlpha") {
                item.node.inputs.alpha = luaL_checknumber(vm, 2);
            } else if (!animated && is_text) {
                item.text = lua_isnoneornil(vm, 2) ? std::string{} : describe(vm, 2);
                auto &text = item.node.text;
                text.value = item.text;
                text.key.reset();
                const auto &refs = Execution::from(vm).localized;
                if (auto it = refs.find(item.text); it != refs.end()) {
                    text.key = it->second.key;
                    text.arguments = it->second.arguments;
                } else {
                    text.arguments.clear();
                }
            } else if (!animated && (item.node.type == "UIStyledText" || item.node.type == "UIText")) {
                text_property(vm, item.node.text, name);
            }
            if (animated) {
                trace(vm, item, "tween", method, arguments(vm, 2));
            } else if (tweenable || is_text) {
                // 调用保留时长与缓动参数，属性只表示立即生效的值。同一文本的不同写法共用一行。
                trace(vm, item, "setter", method, arguments(vm, 2));
                trace(vm, item, "property", is_text ? "Text" : std::string(name.substr(3)), describe(vm, 2));
            } else {
                trace(vm, item, "property", method, arguments(vm, 2));
            }
            return 0;
        }

        /// @brief Lua 先登记调用，再按属性提交片段。仅采集标量和颜色，不持有脚本对象。
        int capture_animation(lua_State *vm) {
            auto &exec = Execution::from(vm);
            auto &clips = exec.tree.animations;
            if (luaL_testudata(vm, 1, metatable)) {
                if (clips.size() >= 8192) {
                    lua_pushinteger(vm, 0);
                    return 1;
                }
                const auto kind = std::string_view(luaL_checkstring(vm, 4));
                auto &clip = clips.emplace_back();
                clip.owner = slot(vm, 1);
                clip.name = describe(vm, 2);
                clip.trigger = lua_tonumber(vm, 3);
                clip.source = exec.stack(vm);
                clip.dormant = kind == "registered";
                clip.direct = kind == "direct";
                clip.automatic = kind == "loop" || kind == "sprite";
                const auto original = lua_tointeger(vm, 5);
                if (original > 0 && static_cast<std::size_t>(original) < clips.size()) {
                    clips[original - 1].name.clear();
                }
                lua_pushinteger(vm, static_cast<lua_Integer>(clips.size()));
                return 1;
            }
            const auto id = static_cast<std::size_t>(lua_tointeger(vm, 1));
            if (!id || id > clips.size()) {
                return 0;
            }
            if (lua_type(vm, 2) == LUA_TSTRING) {
                auto &clip = clips[id - 1];
                const auto operation = std::string_view(lua_tostring(vm, 2));
                if (operation == "tab") {
                    clip.tab_focus = true;
                } else if (operation == "nested" && clip.dormant) {
                    clip.name.clear();
                } else if (operation == "cycle") {
                    const auto index = static_cast<std::size_t>(lua_tointeger(vm, 3));
                    const double period = lua_tonumber(vm, 4);
                    if (index > 0 && index <= clip.segments.size() && period > 0 && period <= 60000) {
                        auto &segment = clip.segments[index - 1];
                        segment.period = period;
                        segment.repetitions = static_cast<int>(lua_tointeger(vm, 5));
                    }
                } else if (operation == "duration") {
                    const auto end = lua_tonumber(vm, 3);
                    if (std::isfinite(end) && end <= 60000) {
                        clip.duration = std::max(clip.duration, end);
                    }
                }
                return 0;
            }
            if (!luaL_testudata(vm, 2, metatable) || exec.animation_segments >= 32768) {
                return 0;
            }
            auto &clip = clips[id - 1];
            const double start = lua_tonumber(vm, 5), duration = lua_tonumber(vm, 6);
            if (!std::isfinite(start + duration) || start < 0 || duration < 0 || start + duration > 60000) {
                return 0;
            }
            const auto target = slot(vm, 2, true);
            if (exec.elements[target].closed) {
                return 0;
            }
            ++exec.animation_segments;
            auto &segment = clip.segments.emplace_back();
            segment.target = target;
            segment.property = describe(vm, 3);
            segment.raw = describe(vm, 4);
            segment.start = start;
            segment.duration = duration;
            segment.callback = lua_toboolean(vm, 8) != 0;
            segment.discrete = segment.property == "Visibility" || lua_toboolean(vm, 9);
            segment.continuation = lua_toboolean(vm, 10) != 0;
            segment.origin = lua_tonumber(vm, 11);
            segment.period = lua_tonumber(vm, 12);
            segment.repetitions = static_cast<int>(lua_tointeger(vm, 13));
            if (!(segment.origin >= 0 && segment.origin <= start && segment.period > 0 && segment.period <= 60000)) {
                segment.period = 0;
                segment.repetitions = 1;
            }
            if (lua_type(vm, 7) == LUA_TNUMBER) {
                segment.easing = static_cast<int>(lua_tointeger(vm, 7));
            }
            clip.duration = std::max(clip.duration, start + duration);
            auto &node = exec.elements[target].node;
            const auto channels = animation_value(node, segment.property, segment.from);
            if (!channels) {
                return 0;
            }
            if (segment.property == "Blend_Mode") {
                if (auto mode = blend_index(segment.raw)) {
                    segment.channels = 1;
                    segment.discrete = true;
                    segment.to[0] = *mode;
                }
                return 0;
            }
            if (lua_type(vm, 4) == LUA_TNUMBER || lua_isboolean(vm, 4)) {
                const auto v = lua_isboolean(vm, 4) ? double(lua_toboolean(vm, 4)) : lua_tonumber(vm, 4);
                if (!std::isfinite(v)) {
                    return 0;
                }
                if (channels == 3) {
                    if (v < 0 || v > 0xffffff) {
                        return 0;
                    }
                    const auto rgb = static_cast<unsigned>(v);
                    for (unsigned i = 0; i < 3; ++i) {
                        segment.to[i] = ((rgb >> (16 - 8 * i)) & 255) / 255.;
                    }
                } else {
                    segment.to.fill(v);
                }
                segment.channels = channels;
            } else if (lua_istable(vm, 4) && channels > 1) {
                for (unsigned i = 0; i < channels; ++i) {
                    if (channels == 3) {
                        lua_pushstring(vm, i == 0 ? "r" : i == 1 ? "g" : "b");
                        lua_rawget(vm, 4);
                    } else {
                        lua_rawgeti(vm, 4, i + 1);
                    }
                    if (!lua_isnumber(vm, -1) || !std::isfinite(lua_tonumber(vm, -1))) {
                        return 0;
                    }
                    segment.to[i] = lua_tonumber(vm, -1);
                    lua_pop(vm, 1);
                }
                segment.channels = channels;
            }
            lua_pushinteger(vm, static_cast<lua_Integer>(clip.segments.size()));
            return 1;
        }

        // 与 cod-3c LUIElement.SetState 和 HasAnimationSequence 一样按 XHash 键查找。
        std::string sequence_key(const std::string &name) {
            return name.starts_with("hash:") ? name : std::format("hash:0:{:016x}", property(name));
        }

        /// @brief 只读最终实例表，未调用的状态构造函数不会被试运行。
        void inspect_states(lua_State *vm, Element &object) {
            auto &node = object.node;
            node.disabled = object.disabled;
            lua_rawgeti(vm, LUA_REGISTRYINDEX, object.ref);
            lua_getfenv(vm, -1);
            lua_cod_pushhash(vm, property("_currentAnimationState"), 0);
            lua_rawget(vm, -2);
            if (!lua_isnil(vm, -1)) {
                node.active_state = describe(vm, -1);
            }
            lua_pop(vm, 1);
            for (const auto field : {"__states", "_sequences"}) {
                lua_cod_pushhash(vm, property(field), 0);
                lua_rawget(vm, -2);
                if (lua_istable(vm, -1)) {
                    lua_pushnil(vm);
                    while (lua_next(vm, -2)) {
                        if (lua_isfunction(vm, -1)) {
                            const auto name = describe(vm, -2);
                            if (std::string_view(field) == "__states") {
                                node.states.push_back(name);
                            } else {
                                node.sequences.emplace(sequence_key(name), name);
                            }
                        }
                        lua_pop(vm, 1);
                    }
                }
                lua_pop(vm, 1);
            }
            lua_pop(vm, 2);
            std::ranges::sort(node.states);
            for (const auto &call : node.history) {
                if (call.method == "AnimateSequence" || call.method == "AnimateLoop") {
                    const auto name = call.value.substr(0, call.value.find(','));
                    if (!name.empty() && !name.starts_with("hash:")) {
                        node.sequences.insert_or_assign(sequence_key(name), name);
                    }
                }
            }
        }

        /// @brief 仅将同一父控件、同一时刻、同一序列键的不同子实例同步展示。
        void publish_animations(Execution &exec, const std::vector<std::optional<std::size_t>> &published) {
            auto input = std::move(exec.tree.animations);
            auto &clips = exec.tree.animations;
            clips.clear();
            std::map<std::tuple<int, std::string, double, bool, bool>, std::size_t> groups;
            for (auto &clip : input) {
                if (clip.name.empty() || !published[clip.owner]) {
                    continue;
                }
                const auto parent = exec.elements[clip.owner].parent;
                clip.owner = *published[clip.owner];
                std::erase_if(clip.segments, [&](auto &segment) {
                    return !published[segment.target];
                });

                std::ranges::stable_sort(clip.segments, {}, &AnimationSegment::start);
                std::map<std::pair<std::size_t, std::string>, std::array<double, 3>> previous;
                for (auto &segment : clip.segments) {
                    segment.owner = clip.owner;
                    segment.source = clip.source;
                    if (segment.channels) {
                        const auto id = std::pair{segment.target, segment.property};
                        if (const auto it = previous.find(id); it != previous.end()) {
                            segment.from = it->second;
                        }
                        previous[id] = segment.to;
                    }
                    segment.target = *published[segment.target];
                    clip.duration = std::max(clip.duration, segment.start + segment.duration);
                    if (segment.period > 0) {
                        clip.duration = std::max(clip.duration,
                            std::min(60000., segment.origin + segment.period * std::max(1, segment.repetitions)));
                    }
                }
                if (!clip.automatic && !clip.direct && parent >= 0 && published[parent] && !clip.segments.empty()) {
                    const auto key = std::make_tuple(parent, clip.name, clip.trigger, clip.dormant, clip.tab_focus);
                    if (const auto it = groups.find(key); it != groups.end()) {
                        auto &group = clips[it->second];
                        const bool overlaps = std::ranges::any_of(clip.segments, [&](const auto &item) {
                            return std::ranges::any_of(group.segments, [&](const auto &other) {
                                return other.target == item.target;
                            });
                        });
                        if (!overlaps) {
                            group.owner = *published[parent];
                            group.duration = std::max(group.duration, clip.duration);
                            group.segments.insert(group.segments.end(),
                                std::make_move_iterator(clip.segments.begin()),
                                std::make_move_iterator(clip.segments.end()));
                            continue;
                        }
                    }
                    groups[key] = clips.size();
                }
                clips.push_back(std::move(clip));
            }
            const auto triggered = std::stable_partition(clips.begin(), clips.end(), [](const auto &clip) {
                return clip.automatic;
            });
            std::stable_partition(triggered, clips.end(), [](const auto &clip) {
                return !clip.dormant;
            });
            auto &nodes = exec.tree.nodes;
            std::vector<std::size_t> parents(nodes.size());
            for (std::size_t i = 0; i < nodes.size(); ++i) {
                for (auto child : nodes[i].children) {
                    parents[child] = i;
                }
            }
            for (std::size_t i = 0; i < clips.size(); ++i) {
                auto &clip = clips[i];
                if (clip.direct || clip.automatic || !std::ranges::any_of(clip.segments, [](const auto &key) {
                    return key.channels != 0;
                })) {
                    continue;
                }
                auto &node = nodes[clip.owner];
                const auto key = sequence_key(clip.name);
                const auto parent = parents[clip.owner];
                if (clip.owner && nodes[parent].sequences.contains(key) && !node.sequences.contains(key)) {
                    nodes[parent].visual_clips.insert_or_assign(nodes[parent].sequences.at(key), i);
                }
                if (node.sequences.contains(key) || node.tab_index || clip.owner == clip.segments.front().owner) {
                    node.visual_clips.insert_or_assign(
                        node.sequences.contains(key) ? node.sequences.at(key) : clip.name, i);
                }
            }
            // cod-3c LUIButton.GainFocus/LoseFocus。事件名和序列键分别验证。
            for (auto &node : nodes) {
                if (node.visual_clips.empty() || node.disabled) {
                    continue;
                }
                const auto event = [&](std::string_view name) {
                    const auto hash = sequence_key(std::string(name));
                    return std::ranges::any_of(node.history, [&](const auto &call) {
                        const auto id = std::string_view(call.value).substr(0, call.value.find(','));
                        return call.group == "event" && call.method.ends_with("EventHandler") &&
                            (id == name || id == hash);
                    });
                };
                const auto find = [&](const char *name) -> std::optional<std::size_t> {
                    const auto hash = sequence_key(name);
                    for (const auto &[label, index] : node.visual_clips) {
                        if (sequence_key(label) == hash) {
                            return index;
                        }
                    }
                    return {};
                };
                if (event("button_over") || event("mouseenter")) {
                    node.hover_clip = find("ButtonOver");
                    if (event("button_up") || event("mouseleave")) {
                        node.release_clip = find("ButtonUp");
                    }
                    if (!node.hover_clip && node.tab_index && event("mouseenter") && event("mouseleave")) {
                        node.hover_clip = find("Focused");
                        node.release_clip = find("Unfocused");
                    }
                }
                if (event("leftmousedown") && event("button_pressed")) {
                    node.press_clip = find("ButtonPressed");
                }
            }
        }

        void methods(lua_State *vm, lua_CFunction callback, std::initializer_list<const char *> names) {
            for (const char *name : names) {
                lua_pushstring(vm, name);
                lua_pushcclosure(vm, callback, 1);
                lua_setfield(vm, -2, name);
            }
        }
    }

    std::string describe(lua_State *vm, int index) {
        unsigned long long bits = 0;
        int type = 0;
        if (lua_cod_tohash(vm, index, &bits, &type)) {
            return std::format("hash:{}:{:016x}", type, bits);
        }
        if (lua_type(vm, index) == LUA_TNUMBER) {
            return std::format("{}", lua_tonumber(vm, index));
        }
        if (lua_type(vm, index) == LUA_TSTRING) {
            return std::string(lua_tostring(vm, index), std::min<std::size_t>(lua_objlen(vm, index), 512));
        }
        if (lua_isboolean(vm, index)) {
            return lua_toboolean(vm, index) ? "true" : "false";
        }
        if (lua_type(vm, index) == LUA_TUSERDATA && luaL_testudata(vm, index, image_metatable)) {
            lua_getfenv(vm, index);
            lua_rawgeti(vm, -1, 1);
            auto original = describe(vm, -1);
            lua_pop(vm, 2);
            return original;
        }
        if (lua_type(vm, index) == LUA_TUSERDATA && luaL_testudata(vm, index, metatable)) {
            return element(vm, index).node.name;
        }
        if (lua_type(vm, index) == LUA_TUSERDATA && luaL_testudata(vm, index, model_metatable)) {
            lua_getfenv(vm, index);
            lua_rawgeti(vm, -1, 1);
            std::string path = lua_tostring(vm, -1);
            lua_pop(vm, 2);
            return path;
        }
        if (lua_istable(vm, index)) {
            const int at = index < 0 ? lua_gettop(vm) + index + 1 : index;
            std::string rgb;
            for (const char *key : {"r", "g", "b", "a"}) {
                lua_pushstring(vm, key);
                lua_rawget(vm, at);
                if (lua_isnumber(vm, -1)) {
                    rgb += std::format("{}={} ", key, static_cast<float>(lua_tonumber(vm, -1)));
                }
                lua_pop(vm, 1);
            }
            if (!rgb.empty()) {
                return rgb;
            }
        }
        return lua_typename(vm, lua_type(vm, index));
    }

    void bind_classes(lua_State *vm) {
        luaL_newmetatable(vm, image_metatable);
        lua_pushcfunction(vm, [](lua_State *state) {
            const auto *a = static_cast<ImageHandle *>(luaL_checkudata(state, 1, image_metatable));
            const auto *b = static_cast<ImageHandle *>(luaL_checkudata(state, 2, image_metatable));
            lua_pushboolean(state, a->key == b->key);
            return 1;
        });
        lua_setfield(vm, -2, "__eq");
        lua_pop(vm, 1);
        lua_newtable(vm);
        lua_pushcclosure(vm, register_material, 1);
        lua_setglobal(vm, "RegisterMaterial");
        luaL_newmetatable(vm, metatable);
        lua_newtable(vm);
        methods(vm,
            relation,
            {"IsClosed",
                "close",
                "closeTree",
                "addElement",
                "addElementToC",
                "removeElement",
                "removeElementFromC",
                "addElementBefore",
                "addElementBeforeInC",
                "addElementAfter",
                "addElementAfterInC",
                "getParent",
                "getFirstChild",
                "getLastChild",
                "getNextSibling",
                "getPreviousSibling",
                "getNumChildren",
                "getPriority",
                "setPriority"});
        methods(vm,
            layout,
            {"SetAnchorsAndPosition",
                "SetAnchors",
                "GetAnchorsAndPosition",
                "SetLeft",
                "SetRight",
                "SetTop",
                "SetBottom",
                "SetLeftAnchor",
                "SetRightAnchor",
                "SetTopAnchor",
                "SetBottomAnchor"});
        methods(vm,
            attribute,
            {"Wait",
                "SetRenderChildrenFirst",
                "SetVisibility",
                "SetHorizontalPivot",
                "SetVerticalPivot",
                "GetHorizontalPivot",
                "GetVerticalPivot",
                "GetImage",
                "SetEllipsesEnabled",
                "SetBorderThicknessRight",
                "SetBorderThicknessBottom",
                "IsDisabled",
                "SetButtonDisabled",
                "SetDisabled",
                "SetAlpha",
                "GetAlpha",
                "SetRGB",
                "SetRGBFromInt",
                "SetRGBFromTable",
                "SetScale",
                "SetZRotation",
                "SetXRotation",
                "SetYRotation",
                "SetVisible",
                "SetParallaxMotionAmount",
                "SetGlitchDistortRangeUMax",
                "SetGlitchHeightMax",
                "SetGlitchWidthMax",
                "SetGlitchAmount",
                "SetShadowRGB",
                "SetFullscreen",
                "SetDecodeLetterLength",
                "SetDecodeMaxRandChars",
                "SetDecodeUpdatesPerLetter",
                "IsVisible",
                "SetState",
                "AnimateLoop",
                "setEndTime",
                "SetLimitTabWidth",
                "SetTabSpacing",
                "SetTabBackers",
                "SetSendEventOnTabChange",
                "SetPostSetupFunc",
                "AddGamepadEventCallback",
                "setTextNoUpdate",
                "SetFocusable",
                "SetParentHasFocus",
                "SetOnLeaveCallback",
                "SetupAnchoredElement",
                "SetupFrontendCameraMover",
                "SetupImageTableStreamer",
                "RegisterActionable",
                "UnregisterActionable",
                "SetHandleTouchInput",
                "SetProgress",
                "setGainFocusAllSFX",
                "registerAndCallEventHandler",
                "AddTooltipData",
                "RefreshAnimation",
                "SetHandleMouseButton",
                "dispatchEventToParent",
                "processEvent",
                "SetNotifyOnLayoutInit",
                "OverrideMouseCursorType",
                "Setup3SliceHorizontalImage",
                "SetOutlineRGB",
                "SetFontStyle",
                "UpdateAnimationState",
                "SetDirectionalInputEnabled",
                "dispatchEventToRoot",
                "dispatchEventToChildren",
                "SetIgnoreInvisibleChildren",
                "SetupMaskCornerSize",
                "SetBackingType",
                "SetBackingLeftPadding",
                "SetBackingTopPadding",
                "SetBackingRightPadding",
                "SetBackingBottomPadding",
                "SetBackingElementFitText",
                "SetBackingUVMapToTextBox",
                "SetBackingIgnoreParentColor",
                "SetBackingColorFromSwatch",
                "SetBackingWidget",
                "SetSDFRenderingEnabled",
                "SetBlurStrength",
                "SetBorderThicknessLeft",
                "SetBorderThicknessTop",
                "SetHueLuminance",
                "SetShadowMaxDistance",
                "SetShadowMinDistance",
                "SetShadowUOffset",
                "SetShadowVOffset",
                "SetPadding",
                "registerOmnvarHandler",
                "SetMouseFocusBlocker",
                "SetShadowOpacity",
                "SetChildMargin",
                "AddScrollbar",
                "SetCollapsableScrollbarOnTouch",
                "GetNumChildren",
                "GetFocusPositionIndex",
                "closeChildren",
                "restoreFocusFromSaveData",
                "SetAutoNavOptions",
                "SetBlendMode",
                "SetColorOp",
                "SetColorOpParam",
                "SetBrightness",
                "SetScrollingOverlayAlpha",
                "SetMask",
                "setUseStencil",
                "SetSaturationCorrection",
                "SetUMin",
                "SetUMax",
                "SetVMin",
                "SetVMax",
                "setImage",
                "Setup9SliceImage",
                "SetupNonUniform9SliceImage",
                "Setup3SliceVerticalImage",
                "SetContrastValue",
                "SetPixelGridEnabled",
                "SetPixelGridContrast",
                "SetPixelGridBlockWidth",
                "SetPixelGridBlockHeight",
                "SetPixelGridGutterWidth",
                "SetPixelGridGutterHeight",
                "SetSpacing",
                "setText",
                "setTextInC",
                "getText",
                "setTextAndUpdateIfChanged",
                "setCaseStyle",
                "SetFont",
                "SetFontSize",
                "SetFontTracking",
                "SetMinFontSize",
                "SetMaxFontSize",
                "SetLeading",
                "SetTracking",
                "SetWordWrap",
                "SetAlignment",
                "SetVerticalAlignment",
                "SetAutoScroll",
                "SetAutoScrollStyle",
                "SetStartupDelay",
                "SetLineHoldTime",
                "SetAnimMoveTime",
                "SetAnimMoveSpeed",
                "SetEndDelay",
                "SetCrossfadeTime",
                "SetFadeInTime",
                "SetFadeOutTime",
                "SetMaxVisibleLines",
                "SetOptOutRightToLeftAlignmentFlip",
                "SetTintFontIcons",
                "SetHandleMouse",
                "setActionDisabledSFX",
                "setGainFocusSFX",
                "addEventHandler",
                "registerEventHandler",
                "replaceEventHandler",
                "RegisterAnimationSequence",
                "AnimateSequence",
                "ValidateAnimationState"});
        methods(vm, content_size, {"GetContentSize"});
        methods(vm, current_menu, {"GetCurrentMenu"});
        methods(vm, set_tabs, {"SetTabs"});
        lua_newtable(vm);
        lua_pushcfunction(vm, text_width);
        lua_setfield(vm, -2, "GetTextWidth");
        for (const char *name : {"GetElementWidth", "GetElementHeight", "GetElementLeft"}) {
            lua_pushstring(vm, name);
            lua_pushcclosure(vm, layout_metric, 1);
            lua_setfield(vm, -2, name);
        }
        lua_pushcfunction(vm, set_height);
        lua_setfield(vm, -2, "SetHeight");
        // LayoutUtils.lua 的大尺寸遮罩比例。预览参考画布为 16:9。
        lua_newtable(vm);
        lua_pushnumber(vm, 0.4);
        lua_setfield(vm, -2, "FADEFRAME_LARGE");
        lua_setfield(vm, -2, "AspectRatioImageScalePct");
        lua_setglobal(vm, "LAYOUT");
        if (luaL_loadbufferx(vm, initialization, sizeof(initialization) - 1, "@LUI/Initialization", "t") != 0) {
            lua_error(vm);
        }
        lua_pushvalue(vm, -2);
        lua_pushcfunction(vm, [](lua_State *state) {
            push_key(state, 1);
            return 1;
        });
        lua_pushcfunction(vm, [](lua_State *state) {
            const auto *name = luaL_checkstring(state, 2);
            trace(state,
                element(state),
                (std::string_view(name).ends_with("Keyframe") || std::string_view(name) == "UnresolvedColor") ? "tween"
                                                                                                              : "event",
                name,
                arguments(state, 3));
            return 0;
        });
        if (luaL_loadbufferx(vm, model_bindings, sizeof(model_bindings) - 1, "@LUI/Models", "t") != 0) {
            lua_error(vm);
        }
        // 初始化绑定的前三个参数依次是方法表、属性键转换、事件记录。
        const int element_methods = lua_gettop(vm) - 3;
        lua_pushvalue(vm, element_methods);
        lua_pushvalue(vm, element_methods + 1);
        lua_pushcfunction(vm, [](lua_State *state) {
            const auto *method = luaL_checkstring(state, 2);
            trace(state, element(state), "subscription", method, arguments(state, 3));
            return 0;
        });
        lua_pushcfunction(vm, [](lua_State *state) {
            const auto name = describe(state, 1);
            lua_pushlstring(state, name.data(), name.size());
            return 1;
        });
        lua_pushcfunction(vm, [](lua_State *state) {
            // cod-3c model_bindings.cpp 02d9b8f0，以单精度差值区分整数和浮点。
            const auto value = luaL_checknumber(state, 1);
            const float single = static_cast<float>(value);
            if (!std::isfinite(single)) {
                return luaL_error(state, "Invalid model number");
            }
            if (value >= INT32_MIN && value <= INT32_MAX &&
                std::abs(single - static_cast<float>(static_cast<int>(value))) <= 0.001f) {
                lua_pushinteger(state, static_cast<int>(value));
            } else {
                lua_pushnumber(state, single);
            }
            return 1;
        });
        lua_cod_pushhash(vm, 0xf74e5feadea773fdull, 0);
        lua_cod_pushhash(vm, 0x190b1fa96032b9ddull, 0);
        luaL_newmetatable(vm, model_metatable);
        lua_pushcfunction(vm, [](lua_State *state) {
            luaL_checktype(state, 1, LUA_TSTRING);
            lua_newuserdata(state, 1);
            luaL_getmetatable(state, model_metatable);
            lua_setmetatable(state, -2);
            lua_newtable(state);
            lua_pushvalue(state, 1);
            lua_rawseti(state, -2, 1);
            lua_setfenv(state, -2);
            return 1;
        });
        lua_pushcfunction(vm, [](lua_State *state) {
            note(state, "DataModel", luaL_checkstring(state, 1));
            return 0;
        });
        lua_pushcfunction(vm, [](lua_State *state) {
            std::optional<ParameterValue> original;
            if (lua_isboolean(state, 2)) {
                original = lua_toboolean(state, 2) != 0;
            } else if (lua_type(state, 2) == LUA_TNUMBER) {
                original = lua_tonumber(state, 2);
            } else if (lua_type(state, 2) == LUA_TSTRING) {
                original = std::string(lua_tostring(state, 2), lua_objlen(state, 2));
            }
            if (!Execution::from(state).push_input(
                    state, luaL_checkstring(state, 1), std::move(original), lua_toboolean(state, 3) != 0)) {
                lua_pushvalue(state, 2);
            }
            return 1;
        });
        lua_cod_pushhash(vm, 0x10ee58fa8f81e28aull, 0);
        if (luaL_loadbufferx(vm, grid_bindings, sizeof(grid_bindings) - 1, "@LUI/Grid", "t") != 0) {
            lua_error(vm);
        }
        lua_pushvalue(vm, element_methods);
        lua_pushcfunction(vm, [](lua_State *state) {
            note(state, "UIGrid", luaL_checkstring(state, 1));
            return 0;
        });
        lua_pushcfunction(vm, [](lua_State *state) {
            trace(state, element(state), "grid", luaL_checkstring(state, 2), arguments(state, 3));
            return 0;
        });
        lua_call(vm, 3, 2);
        lua_insert(vm, -2);
        lua_setfield(vm, LUA_REGISTRYINDEX, "lui.prepareGrids");
        lua_pushcfunction(vm, [](lua_State *state) {
            auto &exec = Execution::from(state);
            if (lua_gettop(state) == 0) {
                exec.active_subscriptions.pop_back();
                return 0;
            }
            const auto *entry = lua_topointer(state, 1);
            if (lua_gettop(state) == 1) {
                exec.active_subscriptions.push_back(entry);
                exec.subscription_writes[entry].clear();
                return 0;
            }
            const std::string key = luaL_checkstring(state, 2);
            if (!exec.parameters.contains(key)) {
                return 0;
            }
            WidgetNode::Binding binding;
            if (luaL_testudata(state, 5, metatable)) {
                binding.source = element(state, 5).node.name;
            }
            if (lua_isstring(state, 6)) {
                binding.path = describe(state, 6);
            }
            if (luaL_testudata(state, 3, metatable)) {
                if (lua_isstring(state, 4)) {
                    binding.property = describe(state, 4);
                }
                element(state, 3).node.bindings.emplace(key, binding);
            }
            if (const auto it = exec.subscription_writes.find(entry); it != exec.subscription_writes.end()) {
                for (const auto &[index, method] : it->second) {
                    auto &bindings = exec.elements[index].node.bindings;
                    binding.property = method;
                    bindings.emplace(key, binding);
                }
            }
            return 0;
        });
        lua_call(vm, 14, 2);
        lua_setfield(vm, LUA_REGISTRYINDEX, "lui.prepareModels");
        lua_pushcfunction(vm, [](lua_State *state) {
            note(state, "DeferredFence", luaL_checkstring(state, 1));
            return 0;
        });
        lua_pushcfunction(vm, capture_animation);
        lua_call(vm, 6, 3);
        lua_setfield(vm, LUA_REGISTRYINDEX, "lui.initialize");
        lua_setfield(vm, LUA_REGISTRYINDEX, "lui.flushUpdates");
        lua_setfield(vm, LUA_REGISTRYINDEX, "lui.bindFocus");
        lua_pushcclosure(vm, lookup, 1);
        lua_setfield(vm, -2, "__index");
        lua_pushcfunction(vm, assign);
        lua_setfield(vm, -2, "__newindex");
        lua_pop(vm, 1);

        lua_newtable(vm);
        for (const char *type : {"UIElement",
                 "ButtonHelperText",
                 "TabManager",
                 "UIMenu",
                 "UIImage",
                 "UIButton",
                 "UIHorizontalStackedLayout",
                 "UIBlur",
                 "UIVerticalStackedLayout",
                 "UIGrid",
                 "UIScrollbar",
                 "UIHorizontalNavigator",
                 "UIVerticalNavigator",
                 "UIHorizontalList",
                 "UIVerticalList",
                 "UIStyledText",
                 "UIText",
                 "UITimer",
                 "UIRadialProgressBar",
                 "UICountdown",
                 "UITechyDigits",
                 "UIBorder"}) {
            lua_newtable(vm);
            lua_pushstring(vm, type);
            lua_pushcclosure(vm, create, 1);
            lua_pushvalue(vm, -1);
            lua_setfield(vm, -3, "build");
            lua_setfield(vm, -2, "new");
            methods(vm, attribute, {"ValidateAnimationState"});
            lua_setfield(vm, -2, type);
        }
        lua_getfield(vm, -1, "UIElement");
        lua_pushcfunction(vm, current_menu);
        lua_setfield(vm, -2, "GetFirstMenuFromElement");
        lua_pop(vm, 1);
        lua_setglobal(vm, "LUI");
        lua_pushliteral(vm, "UIElement");
        lua_pushcclosure(vm, create, 1);
        lua_setglobal(vm, "ConstructLUIElement");
    }

    std::vector<PropertyGroup> property_groups(const WidgetNode &node) {
        // LUIStyledText.lua:8、LUIText.lua:9、LUIImage.lua:9。Class 指定父类，setup 决定原生能力。
        using G = PropertyGroup;
        struct Class {
            std::string_view name, parent;
            std::vector<G> groups;
        };
        static const Class classes[] = {{"UIStyledText", "UIText", {}},
            {"UIText", "UIElement", {G::text, G::font}},
            {"UIImage", "UIElement", {G::image, G::slice}},
            {"UIElement", "", {G::appearance, G::layout, G::transform}}};
        std::vector<G> result;
        std::string_view type = node.type;
        while (!type.empty()) {
            const auto it = std::ranges::find(classes, type, &Class::name);
            const auto &entry = it == std::end(classes) ? classes[std::size(classes) - 1] : *it;
            result.insert(result.end(), entry.groups.begin(), entry.groups.end());
            type = entry.parent;
        }
        return result;
    }

    void construct_widget(lua_State *vm) {
        auto &exec = Execution::from(vm);
        const auto &options = *exec.environment.construct;
        const auto &entries = exec.report.entries;
        // 同一个菜单文件可登记多个变体。优先选取唯一同时声明压栈与退栈行为的入口。
        std::size_t chosen = entries.size();
        int best_priority = -1;
        bool ambiguous = false;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            const auto &entry = entries[i];
            if (entry.kind != "widget" || entry.asset_id != exec.current().asset_id ||
                (!options.factory.empty() && entry.name != options.factory && entry.field != options.factory)) {
                continue;
            }
            bool lifecycle = options.factory.empty();
            for (const auto *key : {"RegisterStackPushBehaviour", "RegisterStackPopBehaviour"}) {
                lua_getfield(vm, LUA_REGISTRYINDEX, key);
                lua_rawgeti(vm, LUA_REGISTRYINDEX, exec.functions[i].key);
                lua_rawget(vm, -2);
                lifecycle = lifecycle && lua_istable(vm, -1);
                lua_pop(vm, 2);
            }
            // 同级无完整生命周期时，模块直接导出的唯一具名工厂优先于匿名变体。
            const int priority = lifecycle ? 2 : (options.factory.empty() && !entry.field.empty() ? 1 : 0);
            if (priority > best_priority) {
                chosen = i;
                best_priority = priority;
                ambiguous = false;
            } else if (best_priority == priority) {
                ambiguous = true;
            }
        }
        if (chosen == entries.size()) {
            luaL_error(vm, "Selected LuaFile did not register the requested Widget constructor");
        }
        if (ambiguous) {
            luaL_error(vm, "Choose one of the registered Widget types");
        }
        const auto &entry = entries[chosen];
        exec.tree.factory = entry.field.empty() ? entry.name : entry.field;
        const int factory = exec.functions[chosen].key;
        lua_getglobal(vm, "MenuBuilder");
        lua_getfield(vm, -1, "BuildRegisteredType");
        lua_rawgeti(vm, LUA_REGISTRYINDEX, factory);
        lua_newtable(vm);
        lua_pushinteger(vm, options.controller);
        lua_setfield(vm, -2, "controllerIndex");
        std::string_view flags = options.flags;
        while (!flags.empty()) {
            if (flags.front() == ' ') {
                flags.remove_prefix(1);
                continue;
            }
            const auto pair = flags.substr(0, flags.find(' '));
            std::uint64_t key = 0;
            if ((pair.size() != 21 && pair.size() != 22) ||
                (pair.substr(16) != "=true" && pair.substr(16) != "=false") ||
                std::from_chars(pair.data(), pair.data() + 16, key, 16).ptr != pair.data() + 16) {
                luaL_error(vm, "Expected 16 hexadecimal digits followed by =true or =false");
            }
            lua_cod_pushhash(vm, key, 0);
            lua_pushboolean(vm, pair.substr(16) == "=true");
            lua_rawset(vm, -3);
            flags.remove_prefix(pair.size());
        }
        lua_call(vm, 2, 1);
        const int root = slot(vm, -1);
        if (exec.elements[root].parent >= 0) {
            luaL_error(vm, "Widget did not return a root element");
        }
        if (exec.elements[root].node.type == "UIMenu") {
            const auto initial = exec.elements.size();
            for (std::size_t i = 0; i < initial; ++i) {
                if (exec.elements[i].closed || exec.elements[i].node.type != "TabManager") {
                    continue;
                }
                int ancestor = exec.elements[i].parent;
                while (ancestor >= 0 && ancestor != root) {
                    ancestor = exec.elements[ancestor].parent;
                }
                if (ancestor == root) {
                    lua_pushcfunction(vm, focus_initial_tab);
                    lua_rawgeti(vm, LUA_REGISTRYINDEX, exec.elements[i].ref);
                    lua_call(vm, 1, 0);
                }
            }
        }
        // 尚未显式 RefreshContent 的网格也要在控件初始化之前构造首屏。
        lua_getfield(vm, LUA_REGISTRYINDEX, "lui.flushUpdates");
        lua_call(vm, 0, 0);
        // 原始闭包可更新其他节点，全部初始化结束后再移动控件。
        for (std::size_t i = 0; i < exec.elements.size(); ++i) {
            if (exec.elements[i].closed) {
                continue;
            }
            auto ancestor = static_cast<int>(i);
            while (ancestor >= 0 && ancestor != root) {
                ancestor = exec.elements[ancestor].parent;
            }
            if (ancestor != root) {
                continue;
            }
            lua_getfield(vm, LUA_REGISTRYINDEX, "lui.initialize");
            lua_rawgeti(vm, LUA_REGISTRYINDEX, exec.elements[i].ref);
            lua_pushinteger(vm, options.controller);
            const auto parent = exec.elements[i].parent;
            if (parent >= 0 && exec.elements[parent].node.type == "TabManager") {
                lua_rawgeti(vm, LUA_REGISTRYINDEX, exec.elements[parent].ref);
                lua_getfield(vm, -1, "_currentTab");
                lua_remove(vm, -2);
            } else {
                lua_pushnil(vm);
            }
            lua_call(vm, 3, 0);
        }
        lua_getfield(vm, LUA_REGISTRYINDEX, "lui.initialize");
        lua_call(vm, 0, 0);
        if (exec.elements[root].closed || exec.elements[root].parent >= 0) {
            luaL_error(vm, "Initialization replaced widget root");
        }
        // 按实际树重新编号，只发布根可达的存活对象。
        std::vector<int> order{root};
        std::vector<std::optional<std::size_t>> published(exec.elements.size());
        for (std::size_t i = 0; i < order.size(); ++i) {
            published[order[i]] = i;
            auto &object = exec.elements[order[i]];
            inspect_states(vm, object);
            auto &node = exec.tree.nodes.emplace_back(std::move(object.node));
            for (auto &id : node.children) {
                const auto &child = exec.elements[id];
                if (child.closed || child.parent != order[i] || order.size() >= exec.elements.size()) {
                    luaL_error(vm, "Inconsistent widget hierarchy");
                }
                order.push_back(static_cast<int>(id));
                id = order.size() - 1;
            }
        }
        publish_animations(exec, published);
        // 用父路径和同名兄弟序号区分列表行。发布前应用文字覆盖，保留脚本写入历史。
        std::vector<std::string> paths(order.size());
        paths[0] = "Text/" + exec.tree.factory;
        for (std::size_t index = 0; index < order.size(); ++index) {
            auto &node = exec.tree.nodes[index];
            const auto &path = paths[index];
            if (path.empty()) {
                continue;
            }
            std::map<std::string, std::size_t> occurrences;
            for (auto child : node.children) {
                const auto &item = exec.tree.nodes[child];
                auto label = item.name.empty() ? item.type : item.name;
                std::string escaped;
                for (char c : label) {
                    if (c == '/' || c == '#' || c == '\\') {
                        escaped += '\\';
                    }
                    escaped += c;
                }
                auto &ordinal = occurrences[label];
                if (path.size() + escaped.size() < 4080) {
                    paths[child] = path + "/" + escaped;
                    if (++ordinal > 1) {
                        paths[child] += std::format("#{}", ordinal);
                    }
                }
            }
            if (node.type == "UIText" || node.type == "UIStyledText" || node.text.key || !node.text.value.empty()) {
                if (const auto *value = exec.parameter(path, {node.text.value, index})) {
                    if (const auto *label = std::get_if<std::string>(value)) {
                        node.text.value = *label;
                        node.text.arguments.clear();
                        node.text.key.reset();
                    }
                }
            }
        }
        for (auto &node : exec.tree.nodes) {
            if (auto &mask = node.image.mask_node; mask) {
                mask = published[*mask];
            }
        }
    }
}
