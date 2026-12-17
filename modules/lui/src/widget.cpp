#include "execution.hpp"
#include <algorithm>
#include <format>
#include <span>

namespace qcodex::lui {
    namespace {
        // 仅保留构造所需的 UI 合同。未求值的字体、图片、模型以及动画字段用原始引用表示。
        void copy_table(lua_State *vm, int source, int depth) {
            auto &exec = Execution::from(vm);
            if (depth >= 16 || !lua_checkstack(vm, 6)) {
                luaL_error(vm, "DeepCopy depth exceeded");
            }
            lua_newtable(vm);
            const int target = lua_gettop(vm);
            lua_pushnil(vm);
            while (lua_next(vm, source)) {
                if (--exec.instructions <= 0 || exec.stop.stop_requested()) {
                    luaL_error(vm, "DeepCopy interrupted");
                }
                lua_pushvalue(vm, -2);
                if (lua_istable(vm, -2)) {
                    copy_table(vm, lua_gettop(vm) - 1, depth + 1);
                } else {
                    lua_pushvalue(vm, -2);
                }
                lua_rawset(vm, target);
                lua_pop(vm, 1);
            }
        }

        int deep_copy(lua_State *vm) {
            luaL_checktype(vm, 1, LUA_TTABLE);
            copy_table(vm, 1, 0);
            return 1;
        }

        int controller(lua_State *vm) {
            if (lua_isnumber(vm, 2)) {
                lua_pushvalue(vm, 2);
            } else {
                lua_pushinteger(vm, Execution::from(vm).environment.construct->controller);
            }
            return 1;
        }

        int reference(lua_State *vm) {
            luaL_checkany(vm, 1);
            lua_pushvalue(vm, 1);
            return 1;
        }

        int boolean_preview(lua_State *vm) {
            const bool flag = lua_toboolean(vm, lua_upvalueindex(2));
            const char *key = lua_tostring(vm, lua_upvalueindex(1));
            if (std::string_view(key).starts_with("CONDITIONS.") &&
                Execution::from(vm).push_input(vm, std::string("Query/") + key, flag)) {
                note(vm, key, "override");
                return 1;
            }
            note(vm, lua_tostring(vm, lua_upvalueindex(1)), flag ? "preview:true" : "preview:false");
            lua_pushboolean(vm, flag);
            return 1;
        }

        int project(lua_State *vm) {
            // 与 FF24 模块选择的 Enum 分支一致，预览不访问游戏全局状态。
            note(vm, "Engine.647e265b6cad4442", "preview:2");
            lua_pushinteger(vm, 2);
            return 1;
        }

        int localize(lua_State *vm) {
            note(vm, lua_tostring(vm, lua_upvalueindex(1)), "text reference");
            if (lua_isnoneornil(vm, 1)) {
                lua_pushliteral(vm, "");
                return 1;
            }
            auto key = describe(vm, 1);
            unsigned long long bits = 0;
            int type = 0;
            if (lua_cod_tohash(vm, 1, &bits, &type) && type == 2) {
                auto &localized = Execution::from(vm).localized;
                Execution::LocalizedCall call{bits & 0x7fffffffffffffffull, {}};
                if (lua_gettop(vm) > 1) {
                    key += "#" + std::to_string(localized.size());
                    for (int i = 2; i <= lua_gettop(vm) && i <= 10; ++i) {
                        call.arguments.push_back(lua_isnil(vm, i) ? std::string{} : describe(vm, i));
                    }
                }
                localized.emplace(key, std::move(call));
            }
            lua_pushlstring(vm, key.data(), key.size());
            return 1;
        }

        /// @brief ui/Fonts.lua 的 GetFont 传入原始 File，也可能直接传入字体表。
        int register_font(lua_State *vm) {
            if (lua_istable(vm, 1)) {
                lua_getfield(vm, 1, "File");
                return 1;
            }
            return reference(vm);
        }

        int font(lua_State *vm) {
            luaL_checktype(vm, 1, LUA_TUSERDATA);
            lua_getfield(vm, 1, "SetFont");
            lua_pushvalue(vm, 1);
            lua_getfield(vm, 2, "File");
            lua_call(vm, 2, 0);
            return 0;
        }

        /// @brief 将双参数 ACTIONS 调用交给已有的控件属性或序列登记绑定。
        int element_action(lua_State *vm) {
            lua_getfield(vm, 1, lua_tostring(vm, lua_upvalueindex(1)));
            lua_pushvalue(vm, 1);
            lua_pushvalue(vm, 2);
            lua_call(vm, 2, 0);
            return 0;
        }

        void action(lua_State *vm, const char *name, const char *method) {
            lua_pushstring(vm, method);
            lua_pushcclosure(vm, element_action, 1);
            lua_setfield(vm, -2, name);
        }

        int empty_table(lua_State *vm) {
            if (lua_isnoneornil(vm, 1)) {
                lua_pushboolean(vm, 1);
            } else {
                luaL_checktype(vm, 1, LUA_TTABLE);
                lua_pushnil(vm);
                lua_pushboolean(vm, !lua_next(vm, 1));
            }
            return 1;
        }

        int empty_string(lua_State *vm) {
            lua_pushboolean(vm, lua_isnoneornil(vm, 1) || (lua_type(vm, 1) == LUA_TSTRING && !lua_objlen(vm, 1)));
            return 1;
        }

        int empty_loadout(lua_State *vm) {
            note(vm, "LOADOUT.GetLoadoutSquadMember", "preview:empty");
            lua_newtable(vm);
            lua_newtable(vm);
            lua_setfield(vm, -2, "killstreakSetups");
            return 1;
        }

        int model(lua_State *vm) {
            lua_pushvalue(vm, lua_upvalueindex(1));
            return 1;
        }

        int theme(lua_State *vm) {
            if (lua_type(vm, 2) != LUA_THASH) {
                lua_pushnil(vm);
                return 1;
            }
            lua_newtable(vm);
            lua_pushvalue(vm, 2);
            lua_pushcclosure(vm, model, 1);
            lua_setfield(vm, -2, "GetModel");
            lua_pushvalue(vm, 2);
            lua_pushvalue(vm, -2);
            lua_rawset(vm, 1);
            return 1;
        }

        int packed(lua_State *vm) {
            // 保留 TweenProperty.lua 的属性与可选字段。初始化只求终点，不使用缓动曲线。
            if (lua_istable(vm, 2)) {
                lua_pushvalue(vm, 2);
            } else {
                lua_newtable(vm);
                lua_pushvalue(vm, 2);
                lua_setfield(vm, -2, "property");
                lua_pushinteger(vm, 0);
                lua_setfield(vm, -2, "flags");
            }
            if (lua_isnumber(vm, 1)) {
                lua_pushvalue(vm, 1);
                lua_setfield(vm, -2, "flags");
            }
            return 1;
        }

        void function(lua_State *vm, const char *name, lua_CFunction callback) {
            lua_pushcfunction(vm, callback);
            lua_setfield(vm, -2, name);
        }

        void tokens(lua_State *vm, std::initializer_list<const char *> fields) {
            for (const char *name : fields) {
                lua_pushstring(vm, name);
                lua_setfield(vm, -2, name);
            }
        }

        void group(lua_State *vm, const char *name, std::initializer_list<const char *> fields) {
            lua_newtable(vm);
            tokens(vm, fields);
            lua_setfield(vm, -2, name);
        }

        void define(lua_State *vm, const char *name, std::initializer_list<const char *> fields) {
            lua_newtable(vm);
            tokens(vm, fields);
            lua_setglobal(vm, name);
        }

        void hash_call(lua_State *vm, const char *owner, std::uint64_t key, lua_CFunction callback) {
            lua_cod_pushhash(vm, key, 0);
            const auto label = std::format("{}.{:016x}", owner, key);
            lua_pushstring(vm, label.c_str());
            lua_pushcclosure(vm, callback, 1);
            lua_rawset(vm, -3);
        }

        int tab_state(lua_State *vm) {
            note(vm, lua_tostring(vm, lua_upvalueindex(1)), "preview:disabled");
            lua_pushliteral(vm, "DISABLED");
            return 1;
        }

        void predicate(lua_State *vm, const char *key, const char *label) {
            lua_pushstring(vm, label);
            lua_pushboolean(vm, 0);
            lua_pushcclosure(vm, boolean_preview, 2);
            lua_setfield(vm, -2, key);
        }

        int empty_ids(lua_State *vm) {
            note(vm, lua_tostring(vm, lua_upvalueindex(1)), "preview:empty");
            lua_newtable(vm);
            return 1;
        }

        int blocked(lua_State *vm) {
            note(vm, lua_tostring(vm, lua_upvalueindex(1)), "blocked");
            return 0;
        }

        /// @brief 场景对象在 Lua 中只保留不透明引用，不能进入二维控件树。
        int scene_reference(lua_State *vm) {
            note(vm, lua_tostring(vm, lua_upvalueindex(1)), "blocked:scene");
            lua_newuserdata(vm, 1);
            luaL_newmetatable(vm, scene_reference_type);
            lua_setmetatable(vm, -2);
            return 1;
        }

        int empty_text(lua_State *vm) {
            lua_pushliteral(vm, "");
            return 1;
        }

        int player_data(lua_State *vm) {
            note(vm, "LOADOUT.GetLoadoutPlayerData", "preview:empty");
            lua_newtable(vm);
            lua_newtable(vm);
            function(vm, "get", empty_text);
            lua_setfield(vm, -2, "name");
            return 1;
        }

        int favorite(lua_State *vm) {
            note(vm, "LOADOUT.GetFavoriteLoadoutIndex", "preview:0");
            lua_pushinteger(vm, 0);
            return 1;
        }

        /// @brief 按 cod-3c FlowManager.lua:203..229、250 的登记规则保留菜单栈、门禁和回调。
        /// 每种操作独立持有一张按菜单索引的表，预览不执行入栈、跳转或联网检查。
        int register_flow(lua_State *vm) {
            const auto *symbol = lua_tostring(vm, lua_upvalueindex(1));
            const int arguments = lua_gettop(vm);
            luaL_checkany(vm, 2);
            note(vm, symbol, std::format("register:{}", describe(vm, 1)).c_str());
            const int store = lua_upvalueindex(2);
            lua_pushvalue(vm, 1);
            if (std::string_view(symbol).ends_with("Behaviour")) {
                luaL_checktype(vm, 2, LUA_TFUNCTION);
                lua_rawget(vm, store);
                if (lua_isnil(vm, -1)) {
                    lua_pop(vm, 1);
                    lua_newtable(vm);
                    lua_pushvalue(vm, 1);
                    lua_pushvalue(vm, -2);
                    lua_rawset(vm, store);
                }
                lua_pushvalue(vm, 2);
                lua_rawseti(vm, -2, static_cast<int>(lua_objlen(vm, -2)) + 1);
            } else {
                lua_newtable(vm);
                for (int i = 2; i <= arguments; ++i) {
                    lua_pushvalue(vm, i);
                    lua_rawseti(vm, -2, i - 1);
                }
                lua_rawset(vm, store);
            }
            return 0;
        }

        int fullscreen(lua_State *vm) {
            lua_getfield(vm, 1, "SetAnchorsAndPosition");
            lua_pushvalue(vm, 1);
            for (int i = 0; i < 8; ++i) {
                lua_pushinteger(vm, 0);
            }
            lua_call(vm, 9, 0);
            return 0;
        }

        int options_property(lua_State *vm) {
            if (!lua_istable(vm, 1) || lua_isnoneornil(vm, 2)) {
                lua_pushboolean(vm, 0);
            } else {
                lua_pushvalue(vm, 2);
                lua_gettable(vm, 1);
                lua_pushboolean(vm, lua_toboolean(vm, -1));
            }
            return 1;
        }

        int resolve_option(lua_State *vm) {
            if (lua_isfunction(vm, 1)) {
                lua_call(vm, lua_gettop(vm) - 1, 1);
            } else {
                lua_settop(vm, 1);
            }
            return 1;
        }

        int unavailable(lua_State *vm) {
            const char *key = lua_tostring(vm, lua_upvalueindex(1));
            if (Execution::from(vm).push_input(vm, std::string("Query/") + key)) {
                note(vm, key, "override");
                return 1;
            }
            note(vm, lua_tostring(vm, lua_upvalueindex(1)), "unavailable");
            return 0;
        }

        /// @brief 只有被大厅 UI 调用的函数才从原始模块发布。其余操作仍使用离线绑定。
        constexpr const char *lobby_ui[] = {"SetupOptionalButtons",
            "RefreshOptionalButtonsList",
            "BuildFocusArrowWidget",
            "GetMapNameAndImage",
            "GetStatusString"};

        /// @brief 原脚本在第一个参数上保存候选数组，实际加入列表的控件仍由刷新函数决定。
        int setup_optional_buttons(lua_State *vm) {
            const int count = lua_gettop(vm);
            luaL_checkany(vm, 1);
            lua_pushvalue(vm, 1);
            lua_insert(vm, 1);
            lua_pushvalue(vm, lua_upvalueindex(1));
            lua_insert(vm, 2);
            lua_call(vm, count, 0);
            lua_getfield(vm, 1, "_availableButtons");
            if (lua_istable(vm, -1)) {
                note(vm, "Lobby.SetupOptionalButtons", std::format("candidates:{}", lua_objlen(vm, -1)).c_str());
            }
            return 0;
        }

        constexpr const char *playlist_ui[] = {"GetPublicPlaylistDatasources",
            "FindPlaylistDataSourceFromID",
            "FindCategoryDataSourceFromID",
            "FindCategoryDataSourceFromPlaylistID",
            "GetCategoryAndPlaylistIndex",
            "GetPlaylistDataSourceFromID",
            "GetRecentPlaylistID",
            "GetRecentPlaylistIDAndCategory"};

        /// @brief 按需执行原模块，校验 UI 函数后再发布。游戏接口继续走离线绑定。
        int load_lobby_ui(lua_State *vm) {
            const bool playlist = lua_toboolean(vm, lua_upvalueindex(2));
            const char *owner = playlist ? "PlaylistUtils" : "Lobby";
            using Names = std::span<const char *const>;
            const auto keys = playlist ? Names(playlist_ui) : Names(lobby_ui);
            const int count = lua_gettop(vm);
            lua_getglobal(vm, "require");
            lua_pushstring(vm, playlist ? "ui.utils.PlaylistUtils" : "ui.utils.MPLobbyUtils");
            lua_call(vm, 1, 0);
            lua_getfield(vm, LUA_REGISTRYINDEX, playlist ? "lui.playlist.environment" : "lui.lobby.environment");
            if (!lua_istable(vm, -1)) {
                return luaL_error(vm, "Missing %s UI environment", owner);
            }
            const int environment = lua_gettop(vm);
            lua_getfield(vm, environment, owner);
            const int original = lua_gettop(vm);
            lua_getglobal(vm, owner);
            const int target = lua_gettop(vm);
            if (!lua_rawequal(vm, original, target)) {
                for (const char *key : keys) {
                    lua_getfield(vm, original, key);
                    if (!lua_isfunction(vm, -1) || lua_iscfunction(vm, -1)) {
                        return luaL_error(vm, "Missing original %s.%s", owner, key);
                    }
                    lua_pop(vm, 1);
                }
                for (const char *key : keys) {
                    lua_getfield(vm, original, key);
                    if (std::string_view(key) == "SetupOptionalButtons") {
                        lua_pushcclosure(vm, setup_optional_buttons, 1);
                    }
                    lua_setfield(vm, target, key);
                }
                // 只复制查询需要的原版常量。查询缓存留在当前构造 VM 中。
                if (playlist) {
                    for (const auto *field : {"USE_FILTERED_PLAYLIST_ID", "INVALID_PLAYLIST_ID", "CategoryID"}) {
                        lua_getfield(vm, original, field);
                        lua_setfield(vm, target, field);
                    }
                } else {
                    // PrelobbyMainTab:214..228 用原版条件表为开始按钮登记界面订阅。
                    for (const auto *field :
                        {"GameModeAndLobbyStartButtonConditions", "GameModeAndLobbyStartButtonConditionsData"}) {
                        lua_getfield(vm, original, field);
                        lua_setfield(vm, target, field);
                    }
                }
                lua_pushvalue(vm, target);
                lua_setfield(vm, environment, owner);
            }
            lua_getfield(vm, target, lua_tostring(vm, lua_upvalueindex(1)));
            lua_insert(vm, 1);
            lua_settop(vm, count + 1);
            lua_call(vm, count, LUA_MULTRET);
            return lua_gettop(vm);
        }

        int offline_zero(lua_State *vm) {
            note(vm, lua_tostring(vm, lua_upvalueindex(1)), "preview:0");
            lua_pushinteger(vm, 0);
            return 1;
        }

        /// @brief 离线等待状态沿用 LobbyFlowWidget 的分支键，由脚本选择页面。
        int lobby_state(lua_State *vm) {
            if (Execution::from(vm).push_input(
                    vm, "Query/Lobby.GetCurrentState", std::string("waitingForMatchmaking"))) {
                note(vm, "Lobby.GetCurrentState", "override");
                return 1;
            }
            note(vm, "Lobby.GetCurrentState", "preview:waitingForMatchmaking");
            lua_pushliteral(vm, "waitingForMatchmaking");
            return 1;
        }

        int empty_setting(lua_State *vm) {
            note(vm, lua_tostring(vm, lua_upvalueindex(1)), "preview:empty");
            lua_pushliteral(vm, "");
            return 1;
        }

        void offline_call(lua_State *vm, const char *owner, const char *name, lua_CFunction callback) {
            lua_pushfstring(vm, "%s.%s", owner, name);
            lua_pushcclosure(vm, callback, 1);
            lua_setfield(vm, -2, name);
        }

        void block(lua_State *vm, const char *owner, const char *name) {
            offline_call(vm, owner, name, blocked);
        }

        void bind_source(lua_State *vm, const char *name, const char *path) {
            lua_getglobal(vm, "LUI");
            lua_getfield(vm, -1, "DataSourceInGlobalModel");
            lua_getfield(vm, -1, "new");
            lua_remove(vm, -2);
            lua_remove(vm, -2);
            lua_pushstring(vm, path);
            lua_call(vm, 1, 1);
            lua_setfield(vm, -2, name);
        }

        /// @brief 只提供离线档案中脚本实际读取的计数，不创建玩家或触发服务请求。
        int empty_party(lua_State *vm) {
            note(vm, lua_tostring(vm, lua_upvalueindex(1)), "preview:empty");
            lua_newtable(vm);
            lua_pushinteger(vm, 0);
            lua_setfield(vm, -2, "onlineCount");
            return 1;
        }

        int empty_player(lua_State *vm) {
            note(vm, "PlayercardUtils.GetDataSources", "preview:empty");
            lua_newtable(vm);
            return 1;
        }

        /// @brief 栈顶为 LUI 表。共享一个预览菜单描述，保留生命周期登记和局部数据。
        void menu_flow(lua_State *vm) {
            lua_newtable(vm);
            for (const char *name : {"RequestSetStack",
                     "RegisterFenceGroup",
                     "RegisterStackPushBehaviour",
                     "RegisterStackPopBehaviour",
                     "RegisterPreNavGroup"}) {
                lua_pushfstring(vm, "LUI.FlowManager.%s", name);
                lua_newtable(vm);
                if (std::string_view(name).ends_with("Behaviour")) {
                    lua_pushvalue(vm, -1);
                    lua_setfield(vm, LUA_REGISTRYINDEX, name);
                }
                lua_pushcclosure(vm, register_flow, 2);
                lua_setfield(vm, -2, name);
            }
            lua_newtable(vm);
            lua_pushcclosure(vm, model, 1);
            lua_setfield(vm, -2, "GetScopedData");
            // 独立预览只打开当前入口，没有其他菜单栈帧。
            const auto in_stack = [](lua_State *state) {
                const auto &factory = Execution::from(state).tree.factory;
                const int index = lua_istable(state, 1) ? 2 : 1;
                lua_pushboolean(state, !factory.empty() && describe(state, index) == factory);
                return 1;
            };
            function(vm, "IsInStack", in_stack);
            lua_newtable(vm);
            function(vm, "StackContains", in_stack);
            lua_newtable(vm);
            lua_pushboolean(vm, 0);
            lua_setfield(vm, -2, "isPopup");
            lua_pushvalue(vm, -1);
            lua_setfield(vm, LUA_REGISTRYINDEX, "preview.activeMenu");
            lua_pushvalue(vm, -1);
            lua_pushcclosure(vm, model, 1);
            lua_setfield(vm, -3, "GetTopMostOpenMenuInfo");
            lua_pushcclosure(vm, model, 1);
            lua_setfield(vm, -2, "GetStackTop");
            lua_getglobal(vm, "Engine");
            lua_cod_pushhash(vm, 0x3ee6f69fea944b13ull, 0);
            lua_newtable(vm);
            lua_pushvalue(vm, -4);
            lua_setfield(vm, -2, "flowManager");
            lua_pushcclosure(vm, model, 1);
            lua_rawset(vm, -3);
            lua_pop(vm, 1);
            lua_pushcclosure(vm, model, 1);
            lua_setfield(vm, -2, "GetFlowManager");

            for (const char *key : {"TriggerSlideInRight", "TriggerSlideInLeft", "TriggerSlideInBottom"}) {
                block(vm, "LUI.FlowManager", key);
            }
            lua_setfield(vm, -2, "FlowManager");
            lua_newtable(vm);
            lua_newtable(vm);
            predicate(vm, "ShouldBeVisible", "AspectRatioFadeFrameLayer.ShouldBeVisible");
            lua_pushcclosure(vm, model, 1);
            lua_setfield(vm, -2, "GetInstance");
            lua_setfield(vm, -2, "AspectRatioFadeFrameLayer");
        }

        /// @brief 菜单只读取空预览档案。外部初始化、连接与回调调度均不进入游戏。
        void preview_services(lua_State *vm) {
            lua_newtable(vm);
            function(vm, "IsOptionsPropertyTrue", options_property);
            lua_setglobal(vm, "WIDGETOPTIONS");
            lua_newtable(vm);
            lua_pushliteral(vm, "GL_HACK.UseNewMainMenuTabs");
            lua_pushboolean(vm, 1);
            lua_pushcclosure(vm, boolean_preview, 2);
            lua_setfield(vm, -2, "UseNewMainMenuTabs");
            predicate(vm, "TestAARCheck", "GL_HACK.TestAARCheck");
            predicate(vm, "IsSkippingRestrictionInUse", "GL_HACK.IsSkippingRestrictionInUse");
            function(vm, "IsLocalizedText", [](lua_State *state) {
                lua_pushboolean(state, lua_type(state, 1) == LUA_THASH);
                return 1;
            });
            lua_setglobal(vm, "GL_HACK");
            lua_newtable(vm);
            block(vm, "MLG", "ArbitrarilySetCDLRuleset");
            predicate(vm, "IsCDLActive", "MLG.IsCDLActive");
            lua_setglobal(vm, "MLG");
            lua_newtable(vm);
            predicate(vm, "IsMatchClientDataAvailable", "AAR.IsMatchClientDataAvailable");
            predicate(vm, "ShowAAREnabled", "AAR.ShowAAREnabled");
            block(vm, "AAR", "CheckAndShowZeusUpsellEventPopup");
            block(vm, "AAR", "CheckAndShowBRPostGameCelebration");
            lua_setglobal(vm, "AAR");
            lua_newtable(vm);
            // 该调用提供额外的叠加材质，5.3 只绘制控件的基础图片。
            hash_call(vm, "Rendering", 0x8e9fc8f673615afcull, blocked);
            lua_setglobal(vm, "Rendering");
            // MainMenuTabUtils 使用原版 Layouts 和 TabData。离线环境无赛季或商店状态。
            define(vm, "SEASONAL_EVENT", {"EVENT_PLUS_MENU"});
            lua_newtable(vm);
            predicate(vm, "IsValidSeason", "SEASON.IsValidSeason");
            lua_setglobal(vm, "SEASON");
            lua_newtable(vm);
            group(vm, "VISIBILITY", {"HIDDEN", "DISABLED"});
            for (auto *name : {"GetWeaponTabState",
                     "GetOperatorsTabState",
                     "GetCustomizeTabState",
                     "GetStoreTabState",
                     "GetBattlemapTabState"}) {
                lua_pushfstring(vm, "TAB.%s", name);
                lua_pushcclosure(vm, tab_state, 1);
                lua_setfield(vm, -2, name);
            }
            lua_setglobal(vm, "TAB");
        }

        /// @brief FF24 前端离线输入。未还原名称的原生键使用脚本中实际传递的完整哈希。
        void offline_services(lua_State *vm) {
            lua_newtable(vm);
            hash_call(vm, "Dvar", 0x254084d7ca2317bbull, empty_setting);
            hash_call(vm, "Dvar", 0xef237da69bb64ef6ull, empty_setting);
            hash_call(vm, "Dvar", 0x2edcfc612b39e0c0ull, offline_zero);
            hash_call(vm, "Dvar", 0xe1fab6d9a30481f8ull, unavailable);
            lua_setglobal(vm, "Dvar");
            lua_newtable(vm);
            hash_call(vm, "Streaming", 0x6e493c1b436663f6ull, blocked);
            lua_setglobal(vm, "Streaming");
            lua_newtable(vm);
            hash_call(vm, "Playlist", 0x97b3b2b73b53eb34ull, unavailable);
            hash_call(vm, "Playlist", 0x3d78924ad23de66bull, unavailable);
            hash_call(vm, "Playlist", 0x4222c03529e12ec9ull, blocked);
            hash_call(vm, "Playlist", 0xabf09a4a52a40a4eull, unavailable);
            hash_call(vm, "Playlist", 0x10a25b2b90ca675eull, unavailable);
            hash_call(vm, "Playlist", 0xd51bd000e00a13d3ull, unavailable);
            hash_call(vm, "Playlist", 0xb3670bba6c58b32bull, unavailable);
            hash_call(vm, "Playlist", 0x76822d16acd1e4ffull, unavailable);
            lua_setglobal(vm, "Playlist");
            define(vm,
                "PartyUIRoot",
                {"MP_PUBLIC_MATCH_LOBBY",
                    "LP_PUBLIC_MATCH_LOBBY",
                    "LP_BR_PUBLIC_MATCH_LOBBY",
                    "BATTLE_ROYALE_MENU_PUBLIC_LOBBY"});
            define(vm, "MouseCursorType", {"CURSOR_TYPE_ARROW_NORMAL"});
            lua_newtable(vm);
            lua_cod_pushhash(vm, 0x20f71dba24eb4212ull, 0);
            lua_pushvalue(vm, -1);
            lua_rawset(vm, -3);
            lua_setglobal(vm, "FONT_STYLES");
            lua_newtable(vm);
            block(vm, "OPTIONS", "ShowGamepadPrimaryButtonOnCommonWidget");
            function(vm, "ReturnOrCallFunction", resolve_option);
            lua_setglobal(vm, "OPTIONS");
            lua_newtable(vm);
            function(vm, "GetDataSources", empty_player);
            lua_setglobal(vm, "PlayercardUtils");
            lua_newtable(vm);
            predicate(vm, "CanAccessSocialMenus", "SOCIAL.CanAccessSocialMenus");
            block(vm, "SOCIAL", "SetContextualSocialAndPartyButton");
            function(vm, "WrapClanTag", [](lua_State *state) {
                lua_pushfstring(state, "[%s]", luaL_checkstring(state, 1));
                return 1;
            });
            lua_setglobal(vm, "SOCIAL");
            lua_newtable(vm);
            block(vm, "FRIENDS", "SetupLobbyMemberContextualMenu");
            lua_setglobal(vm, "FRIENDS");
            lua_newtable(vm);
            hash_call(vm, "Social", 0xddc2bb9f425af400ull, empty_party);
            // MPLobbyUtils:815，队伍人数变化后查询外部状态。预览不提供社交服务。
            hash_call(vm, "Social", 0x85038770483500ceull, unavailable);
            lua_setglobal(vm, "Social");
            lua_newtable(vm);
            hash_call(vm, "Lobby", 0xbfd1ed6ba4cf64ddull, blocked);
            hash_call(vm, "Lobby", 0x02043ff221ed6a77ull, blocked);
            for (const char *name : lobby_ui) {
                lua_pushstring(vm, name);
                lua_pushboolean(vm, 0);
                lua_pushcclosure(vm, load_lobby_ui, 2);
                lua_setfield(vm, -2, name);
            }
            block(vm, "Lobby", "PreloadViewHandsForLocalPlayer");
            block(vm, "Lobby", "DisplayNvidiaHighlightsButton");
            group(vm, "LobbyFlowState", {"waitingForMatchmaking", "searchingForLobby", "loadingMap", "countingdown"});
            function(vm, "GetCurrentState", lobby_state);
            // MPLobbyUtils.lua:4..5 原始模型路径，未绑定玩家会话。
            lua_pushliteral(vm, "alwaysLoaded.activeParty.squadMembers");
            lua_setfield(vm, -2, "SquadMembersPath");
            // MPLobbyUtils:4388。原生 057faf70 与 02ac2970 读取相邻的两个运行时字节。
            hash_call(vm, "Lobby", 0xf63537242f1d48ffull, unavailable);
            hash_call(vm, "Lobby", 0x96957722ef74f5d2ull, unavailable);

            block(vm, "Lobby", "SetUpCharacterUpdateSubscriptions");
            predicate(vm, "IsSonyBoostActive", "Lobby.IsSonyBoostActive");
            offline_call(vm, "Lobby", "GetLocalPlayerSubPartySize", offline_zero);
            lua_pushliteral(vm, "alwaysLoaded.activeParty.members");
            lua_setfield(vm, -2, "AllMembersPath");
            offline_call(vm, "Lobby", "GetLobbyMaxSquadSize", offline_zero);
            // LobbyGamertagPlayerLong.lua:119,145。成员显示条件依赖游戏查询，离线不执行。
            hash_call(vm, "Lobby", 0x15f08ae99089e550ull, blocked);
            block(vm, "Lobby", "SetupLobbyMemberContextualMenu");
            hash_call(vm, "Lobby", 0xfe282396c3a4c54bull, unavailable);
            predicate(vm, "CanLeaveLobby", "Lobby.CanLeaveLobby");
            offline_call(vm, "Lobby", "GetGameModeNameAndImage", empty_setting);

            hash_call(vm, "Lobby", 0xbd67892d7e4dfe53ull, unavailable);
            offline_call(vm, "Lobby", "GameModeAndLobbyStartButtonGetDisabledPopup", unavailable);
            group(vm, "PartyUIData", {"PLAYLIST_ID", "PLAYLIST_CATEGORY"});
            hash_call(vm, "Lobby", 0x4b92da1948edb47dull, unavailable);
            hash_call(vm, "Lobby", 0xa44f7f2f6c939138ull, blocked);
            offline_call(vm, "Lobby", "ShouldWakeParty", unavailable);
            lua_setglobal(vm, "Lobby");
            lua_newtable(vm);
            block(vm, "LeaguePlayUtils", "LoadCDLMatchRulesForPlaylist");
            lua_setglobal(vm, "LeaguePlayUtils");
            lua_newtable(vm);
            for (const char *name : {"GetPromotedPlaylistData", "GetFeaturedPlaylistData"}) {
                offline_call(vm, "PLAY_MENU", name, [](lua_State *state) {
                    note(state, lua_tostring(state, lua_upvalueindex(1)), "unavailable");
                    lua_newtable(state);
                    return 1;
                });
            }
            offline_call(vm, "PLAY_MENU", "GetBundleByRef", unavailable);
            offline_call(vm, "PLAY_MENU", "GetIcon", unavailable);
            offline_call(vm, "PLAY_MENU", "GetName", empty_setting);
            block(vm, "PLAY_MENU", "UpdateLastPlayedWithCurrent");
            lua_setglobal(vm, "PLAY_MENU");
            lua_newtable(vm);
            block(vm, "OPERATOR", "UpdateFavoritePlayerCardCacheLoadout");
            lua_setglobal(vm, "OPERATOR");
            lua_newtable(vm);
            predicate(vm, "IsElderRank", "PROGRESSION.IsElderRank");
            predicate(vm, "IsElder", "PROGRESSION.IsElder");
            lua_setglobal(vm, "PROGRESSION");
            lua_newtable(vm);
            function(vm, "GetBattlePassTabMenuName", empty_text);
            lua_setglobal(vm, "BATTLEMAP");
            lua_newtable(vm);
            for (const char *name : playlist_ui) {
                lua_pushstring(vm, name);
                lua_pushboolean(vm, 1);
                lua_pushcclosure(vm, load_lobby_ui, 2);
                lua_setfield(vm, -2, name);
            }
            lua_setglobal(vm, "PlaylistUtils");
            lua_newtable(vm);
            block(vm, "FrontEndScene", "HideAllLobbyCharactersPastIndex");
            block(vm, "FrontEndScene", "HideAllCharacters");
            block(vm, "FrontEndScene", "SetExclusiveWeaponModels");
            lua_newtable(vm);
            lua_setfield(vm, -2, "ClientWeapons");
            lua_setglobal(vm, "FrontEndScene");
            lua_newtable(vm);
            // 离线容器使用连续的本地索引，仅供脚本访问同一组 UI 行。
            lua_newtable(vm);
            int index = 0;
            for (const char *name : {"DAILY", "EXFIL", "TRACKED", "WEEKLY", "TOTAL_CHALLENGE_TYPES"}) {
                lua_pushinteger(vm, ++index);
                lua_setfield(vm, -2, name);
            }
            lua_setfield(vm, -2, "CHALLENGE_CONTAINER_TYPE");
            lua_pushinteger(vm, 3600);
            lua_setfield(vm, -2, "SECONDS_PER_HOUR");
            block(vm, "Challenge", "SetupDailyResetTimer");
            offline_call(vm, "Challenge", "GetWinChallengeList", empty_ids);
            offline_call(vm, "Challenge", "GetDailyChallenges", empty_ids);
            block(vm, "Challenge", "GetAEKindID");
            group(vm, "BonusType", {"CORE", "CP", "BR", "ZM"});
            group(vm, "ChallengeItemType", {"BONUS", "NORMAL"});
            block(vm, "Challenge", "CreateBonusChallengeButton");
            predicate(vm, "IsWinChallengesUnlocked", "Challenge.IsWinChallengesUnlocked");
            lua_setglobal(vm, "Challenge");
            lua_newtable(vm);
            predicate(vm, "IsLocalPlayerPartyQueuing", "PARTY.IsLocalPlayerPartyQueuing");
            lua_setglobal(vm, "PARTY");
            lua_newtable(vm);
            predicate(vm, "NeedToShowRaidOnboardingMenu", "CP.NeedToShowRaidOnboardingMenu");
            lua_setglobal(vm, "CP");
            lua_newtable(vm);
            predicate(vm, "WasCompleted", "Onboarding.WasCompleted");
            group(vm, "tutorials", {"GLOBAL_PANEL_INTRO", "MAP_VOTING"});
            lua_newtable(vm);
            predicate(vm, "WasCompleted", "Onboarding.DailyChallengesIntro.WasCompleted");
            block(vm, "Onboarding.DailyChallengesIntro", "MarkCompleted");
            lua_setfield(vm, -2, "DailyChallengesIntro");
            group(vm, "Tips", {"FIRST_TIME_BOOT_DAILY_CHALLENGES"});
            offline_call(vm, "Onboarding", "GetOnboardingForGametype", unavailable);
            lua_setglobal(vm, "Onboarding");
            lua_newtable(vm);
            block(vm, "TIP", "CreateTips");
            lua_setglobal(vm, "TIP");
            lua_newtable(vm);
            predicate(vm, "IsSPGametype", "SPSharedUtils.IsSPGametype");
            lua_setglobal(vm, "SPSharedUtils");
            lua_newtable(vm);
            predicate(vm, "IsMenuEnabled", "NOTIFICATIONS.IsMenuEnabled");
            lua_setglobal(vm, "NOTIFICATIONS");
            lua_newtable(vm);
            block(vm, "GLOBAL_PANEL", "SetPlayerContextualMenu");
            block(vm, "GLOBAL_PANEL", "SetPanelPromptContextualMenu");
            block(vm, "GLOBAL_PANEL", "SetOptionsContextualMenu");
            lua_setglobal(vm, "GLOBAL_PANEL");
            lua_newtable(vm);
            block(vm, "SURVEY", "OpenPostGameSurveyIfRequired");
            lua_setglobal(vm, "SURVEY");

            lua_newtable(vm);
            offline_call(vm, "GAMEMODE_SCRIPTBUNDLE_UTILS", "GetMusicState", empty_setting);
            lua_setglobal(vm, "GAMEMODE_SCRIPTBUNDLE_UTILS");
            lua_newtable(vm);
            group(vm, "itemTypes", {"STREAK", "VEHICLE_CAMO", "VEHICLE_HORN", "VEHICLE_TRACK"});
            predicate(vm, "IsCategoryNew", "LOOT.IsCategoryNew");
            block(vm, "LOOT", "AttachFence");
            predicate(vm, "IsDoubleXPActive", "LOOT.IsDoubleXPActive");
            predicate(vm, "IsDoubleWeaponXPActive", "LOOT.IsDoubleWeaponXPActive");
            predicate(vm, "IsDoubleBattlePassXPActive", "LOOT.IsDoubleBattlePassXPActive");
            lua_setglobal(vm, "LOOT");
            lua_newtable(vm);
            predicate(vm, "AreWeaponsInitialized", "WEAPON.AreWeaponsInitialized");
            offline_call(vm, "WEAPON", "GetNewWeaponIDs", empty_ids);
            block(vm, "WEAPON", "WaitForInitWeapons");
            offline_call(vm, "WEAPON", "GetWeaponModel", scene_reference);
            lua_setglobal(vm, "WEAPON");
            lua_newtable(vm);
            predicate(vm, "AreKillstreaksRestricted", "Restrictions.AreKillstreaksRestricted");
            predicate(vm, "AreBarebonesRulesInUse", "Restrictions.AreBarebonesRulesInUse");
            lua_setglobal(vm, "Restrictions");
            lua_newtable(vm);
            // Fencing.lua:579..585。原生查询没有可用状态时不返回结果，后续服务请求保持隔离。
            hash_call(vm, "Fences", 0xb06c6d08978b8c65ull, [](lua_State *state) {
                note(state,
                    "Fences.Query",
                    std::format("unavailable: {} {}", describe(state, 1), describe(state, 2)).c_str());
                return 0;
            });
            hash_call(vm, "Fences", 0x05d874d3bfe6fcb3ull, blocked);
            hash_call(vm, "Fences", 0x7a7d80c060789546ull, blocked);
            lua_setglobal(vm, "Fences");
        }

        void conditions(lua_State *vm) {
            preview_services(vm);
            offline_services(vm);
            lua_newtable(vm);
            for (const char *name : {"AlwaysTrue",
                     "AreCDLRulesActive",
                     "IsMatchSimToolEnabled",
                     "IsMapVotingEnabled",
                     "IsJupPublicBetaBuildEnabled",
                     "AreFrontendTipsEnabled",
                     "FrontendShouldShowTrackedChallenges",
                     "IsExfilMissionsWidgetEnabled",
                     "IsBRORDMZ",
                     "InGameMP",
                     "InGame",
                     "InFrontend",
                     "IsWZCODESplashEnabled",
                     "IsSpookyUI",
                     "IsBattlePassEnabled",
                     "IsBenchmarkLobby",
                     "IsTrainingCourseLobby",
                     "IsSplitscreen",
                     "IsLaunchChunk",
                     "IsOnlineAndSignedIn",
                     "IsSingleplayer",
                     "IsSocialMenuEnabled",
                     "IsChannelsEnabled",
                     "IsAARFullViewEnabled",
                     "AreWeeklyChallengeBreadcrumbsEnabled",
                     "IsGamepad",
                     "IsMouseNavigation",
                     "IsJupNexusBuildEnabled",
                     "IsIW9",
                     "IsSquadFillEnabled",
                     "IsToastNotificationButton",
                     "IsTimerLockedButton",
                     "IsSeasonalEventsTabEnabled",
                     "IsSimpleLoadScreenActive",
                     "IsCIABuildEnabled",
                     "IsUserSignedInDemonware",
                     "IsJup",
                     "IsPC",
                     "IsCer",
                     "IsInDropdown",
                     "IsScrollbarExpandLeft",
                     "IsScrollbarExpandRight",
                     "InFrontendMPOrCP",
                     "IsJupRedGlowEnabled",
                     "IsGLGunsmithEnabled",
                     "IsBRLeaguePlay",
                     "IsValidSeason",
                     "ShowDisplayFreeGameTrialTitleBannner",
                     "IsOutbreakGametype",
                     "GameProjectDebugTextEnabled",
                     "ShouldDisplayDebugPremiumInfo",
                     "IsMobileOrMobileSim",
                     "IsWinTokenPurchasingEnabled",
                     "IsWZ2",
                     "IsRenderWeaponIconEnabled",
                     "IsDMZMatch",
                     "IsLeaguePlay",
                     "IsCorePrivateMatch",
                     "IsInOfflineMenus",
                     "IsThirdGameMode",
                     "IsBRGameType",
                     "UsingFreeMelee",
                     "IsFrontendFiringRangeEnabled",
                     "DvarBoolExistsAndIsEnabled",
                     "IsT10",
                     "IsWaveGameType",
                     "IsMagmaGameMode",
                     "StreaksTabletEnabled",
                     "IsSystemLink"}) {
                lua_pushfstring(vm, "CONDITIONS.%s", name);
                const std::string_view condition = name;
                const auto &frontend = Execution::from(vm).environment.frontend;
                lua_pushboolean(vm,
                    condition == "AlwaysTrue" || condition == "IsJup" ||
                        ((condition == "InFrontendMPOrCP" || condition == "InFrontend") && frontend.value_or(true)));
                lua_pushcclosure(vm, boolean_preview, 2);
                lua_setfield(vm, -2, name);
            }
            lua_cod_pushhash(vm, 0x64a020c7b018b3baull, 0);
            lua_pushliteral(vm, "CONDITIONS.64a020c7b018b3ba");
            lua_pushboolean(vm, 0);
            lua_pushcclosure(vm, boolean_preview, 2);
            lua_rawset(vm, -3);
            for (const auto *name : {"InPrivatePartyAndNotHost",
                     "IsPrivatePartyHost",
                     "ShouldDisplayFreeGameTrialUpsellWidget",
                     "IsOperatorsTabEnabled",
                     "UsePerGameTypeLobby",
                     "IsOnboardingMissionButtonEnabled",
                     "IsLobbyButtonEnabled",
                     "IsPrivateMatchCondition",
                     "IsLFPEnabled",
                     "IsDvarBoolEnabled",
                     "IsTelescopeEventDeeplinkEnabled",
                     "IsDMZGametype",
                     "UseOptimizedPlaylistDatasourceRetrieval",
                     "IsBRTDMGameType"}) {
                offline_call(vm, "CONDITIONS", name, unavailable);
            }
            lua_setglobal(vm, "CONDITIONS");
            lua_newtable(vm);
            lua_pushliteral(vm, "LOADOUT.IsActiveArmoryEnabled");
            lua_pushboolean(vm, 0);
            lua_pushcclosure(vm, boolean_preview, 2);
            lua_setfield(vm, -2, "IsActiveArmoryEnabled");
            function(vm, "GetLoadoutSquadMember", empty_loadout);
            function(vm, "GetFavoriteLoadoutIndex", favorite);
            function(vm, "GetLoadoutPlayerData", player_data);
            lua_newtable(vm);
            predicate(vm, "IsThereARestrictedLoadout", "LOADOUT.MATCHRULES.IsThereARestrictedLoadout");
            predicate(vm, "IsThereAPartialRestrictedLoadout", "LOADOUT.MATCHRULES.IsThereAPartialRestrictedLoadout");
            lua_setfield(vm, -2, "MATCHRULES");
            lua_setglobal(vm, "LOADOUT");
            lua_getglobal(vm, "pairs");
            lua_setglobal(vm, "ddlpairs");
            lua_newtable(vm);
            lua_pushliteral(vm, "CoD.IsDMZMatch");
            lua_pushboolean(vm, 0);
            lua_pushcclosure(vm, boolean_preview, 2);
            lua_setfield(vm, -2, "IsDMZMatch");
            block(vm, "CoD", "GetButtonForCurrentInput");
            group(vm, "PauseMenu", {"MP_PAUSE_MENU"});
            group(vm, "PauseMenuName", {"MP_PAUSE_MENU"});
            lua_setglobal(vm, "CoD");
            for (const char *name : {"IsLanguageItalian",
                     "IsLanguagePolish",
                     "IsLanguagePortuguese",
                     "IsLanguageGerman",
                     "IsLanguageChinese",
                     "IsLanguageKorean",
                     "IsLanguageJapanese",
                     "IsLanguageSpanish",
                     "IsLanguageEnglish",
                     "IsLanguageArabic",
                     "IsLanguageRussian",
                     "IsLanguageFrench",
                     "IsLanguageThai"}) {
                lua_pushstring(vm, name);
                lua_pushboolean(vm, std::string_view(name) == "IsLanguageEnglish");
                lua_pushcclosure(vm, boolean_preview, 2);
                lua_setglobal(vm, name);
            }
            lua_newtable(vm);
            function(vm, "IsNilOrEmpty", empty_string);
            lua_setglobal(vm, "String");
            lua_newtable(vm);
            function(vm, "IsNilOrEmpty", empty_table);
            lua_setglobal(vm, "Table");

            lua_getglobal(vm, "Engine");
            for (const char *name : {"IsCoreMode", "IsMultiplayer"}) {
                lua_cod_pushhash(vm, property(name), 0);
                lua_pushfstring(vm, "Engine.%s", name);
                lua_pushboolean(vm, std::string_view(name) == "IsMultiplayer");
                lua_pushcclosure(vm, boolean_preview, 2);
                lua_rawset(vm, -3);
            }
            hash_call(vm, "Engine", property("GetControllerForLocalClient"), controller);
            hash_call(vm, "Engine", 0x647e265b6cad4442ull, project);
            hash_call(vm, "Engine", 0xaf13d4623d3f6d4eull, controller);
            hash_call(vm, "Engine", 0x78cee785c0d63d7eull, blocked);
            hash_call(vm, "Engine", 0x06991337ae950f99ull, offline_zero);
            hash_call(vm, "Engine", 0x07d3158a9539a355ull, localize);
            hash_call(vm, "Engine", 0x770187fe84ae61fdull, offline_zero);
            hash_call(vm, "Engine", 0x1c4146ba76d0f982ull, blocked);
            hash_call(vm, "Engine", 0x5685ae31deda30a4ull, blocked);
            // FF24 MPWeaponMenu 入口的无返回值外部调用，仅记录原始键。
            hash_call(vm, "Engine", 0x76055c55456f05dfull, blocked);
            hash_call(vm, "Engine", 0xfcbcf315de9b8ac6ull, unavailable);
            hash_call(vm, "Engine", property("Localize"), localize);
            hash_call(vm, "Engine", property("ToUpperCase"), localize);
            lua_pop(vm, 1);
        }
    }

    void bind_elements(lua_State *vm) {
        bind_classes(vm);
        lua_getglobal(vm, "LUI");
        const bool mouse = Execution::from(vm).environment.construct->mouse_input;
        lua_pushliteral(vm, "LUI.IsKBMActiveInputMethodForPrompts");
        lua_pushboolean(vm, mouse);
        lua_pushcclosure(vm, boolean_preview, 2);
        lua_setfield(vm, -2, "IsKBMActiveInputMethodForPrompts");
        lua_newtable(vm);
        lua_setglobal(vm, "MAINMENUTABS");
        lua_newtable(vm);
        block(vm, "MenuUtils", "SetupSceneChangeCallback");
        lua_setglobal(vm, "MenuUtils");
        menu_flow(vm);
        block(vm, "LUI", "AddUIHoldButtonLogic");
        lua_getfield(vm, -1, "TabManager");
        tokens(vm, {"TAB_SWITCH_EVENT"});
        lua_pop(vm, 1);
        function(vm, "ValidateControllerIndex", controller);
        function(vm, "DeepCopy", deep_copy);
        lua_newtable(vm);
        lua_pushinteger(vm, 0);
        lua_setfield(vm, -2, "Visible");
        lua_pushinteger(vm, 1);
        lua_setfield(vm, -2, "Hidden");
        lua_setfield(vm, -2, "Visibility");
        lua_getfield(vm, -1, "UIGrid");
        group(vm, "ScrollbarExpandDirection", {"Left", "Right"});
        lua_pop(vm, 1);
        lua_newtable(vm);
        group(vm, "ActiveBehaviorType", {"NONE"});
        lua_setglobal(vm, "GRID_AND_LIST");
        lua_getglobal(vm, "Enum");
        // 离线 UI 仅保留原始枚举键，用于传递滚动选项和比较投票状态。
        for (const auto [key, value] : {std::pair{0x4092a69278394394ull, 0xbedf5c0f5ccface1ull},
                 std::pair{0x26898cf1a0f3b21eull, 0x44c11cb1fc7fca39ull},
                 std::pair{0xdcae0b3d8e7c6a19ull, 0x6b42bc2ff497b44cull}}) {
            lua_cod_pushhash(vm, key, 0);
            lua_newtable(vm);
            if (key == 0x26898cf1a0f3b21eull) {
                // 未知的枚举值保留原始键，避免缺失的状态与缺失的枚举因 nil == nil 而误命中。
                lua_newtable(vm);
                lua_pushcfunction(vm, [](lua_State *state) {
                    if (lua_type(state, 2) != LUA_THASH) {
                        return 0;
                    }
                    lua_pushvalue(state, 2);
                    return 1;
                });
                lua_setfield(vm, -2, "__index");
                lua_setmetatable(vm, -2);
            }
            lua_cod_pushhash(vm, value, 0);
            lua_cod_pushhash(vm, value, 0);
            lua_rawset(vm, -3);
            lua_rawset(vm, -3);
        }
        lua_pop(vm, 1);
        group(vm, "DIRECTION", {"horizontal", "vertical"});
        group(vm, "Alignment", {"Left", "Center", "Right", "Top", "Middle", "Bottom"});
        lua_newtable(vm);
        for (const char *name : {"button_stickr_leftright_noswap", "button_alt2", "button_secondary"}) {
            lua_newtable(vm);
            lua_pushstring(vm, name);
            lua_setfield(vm, -2, "ui_button");
            lua_setfield(vm, -2, name);
        }
        lua_setglobal(vm, "ButtonMap");
        define(vm, "FocusType", {"MouseOver", "Gamepad", "MenuFlow"});
        lua_newtable(vm);
        lua_pushinteger(vm, 0);
        lua_setfield(vm, -2, "Left");
        lua_pushinteger(vm, 1);
        lua_setfield(vm, -2, "Center");
        lua_pushinteger(vm, 2);
        lua_setfield(vm, -2, "Right");
        lua_setfield(vm, -2, "HorizontalPivot");
        lua_newtable(vm);
        lua_pushinteger(vm, 0);
        lua_setfield(vm, -2, "Top");
        lua_pushinteger(vm, 1);
        lua_setfield(vm, -2, "Center");
        lua_pushinteger(vm, 2);
        lua_setfield(vm, -2, "Bottom");
        lua_setfield(vm, -2, "VerticalPivot");
        function(vm, "StringIsNilOrEmpty", empty_string);
        predicate(vm, "IsGamepadActiveInputMethodForPrompts", "LUI.IsGamepadActiveInputMethodForPrompts");
        lua_pushliteral(vm, "LUI.IsLastInputKeyboardMouse");
        lua_pushboolean(vm, mouse);
        lua_pushcclosure(vm, boolean_preview, 2);
        lua_setfield(vm, -2, "IsLastInputKeyboardMouse");
        predicate(vm, "IsLastInputGamepad", "LUI.IsLastInputGamepad");
        lua_newtable(vm);
        lua_newtable(vm);
        block(vm, "LUI.WebViewManager.Instance", "TryAutoPopupOnboardingMission");
        lua_pushcclosure(vm, model, 1);
        lua_setfield(vm, -2, "Instance");
        group(vm, "ONBOARDING_MISSION_POPUP_SOURCE", {"BACK_FROM_BOOTCAMP", "FROM_WZ_PLAYLIST_MENU"});
        predicate(vm, "FTUEVideoEnable", "LUI.WebViewManager.FTUEVideoEnable");
        lua_setfield(vm, -2, "WebViewManager");
        group(vm, "CaseStyle", {"Uppercase"});
        // cod-3c utils/LUI.lua，关键帧字段按 Lua 序号访问。
        lua_newtable(vm);
        int field = 0;
        for (const char *name : {"property", "easing", "value", "duration", "onComplete", "child"}) {
            lua_pushinteger(vm, ++field);
            lua_setfield(vm, -2, name);
        }
        lua_setfield(vm, -2, "ANIMATION_FIELDS");
        group(vm,
            "EASING",
            {"snap", "outQuartic", "outSine", "inOutQuartic", "outQuadratic", "inQuadratic", "inOutQuadratic"});
        lua_getfield(vm, -1, "UIStyledText");
        group(vm, "AutoScrollStyle", {"ScrollH", "ScrollV"});
        lua_pop(vm, 2);
        lua_newtable(vm);
        function(vm, "Pack", packed);
        lua_setglobal(vm, "Bit");
        lua_pushliteral(vm, "NUM_FIELDS_BIT_POSITION");
        lua_setglobal(vm, "NUM_FIELDS_BIT_POSITION");
        lua_pushliteral(vm, "TWEEN_PROPERTY_NUM_BITS");
        lua_setglobal(vm, "TWEEN_PROPERTY_NUM_BITS");
        define(vm,
            "TWEEN_PROPERTY",
            {"Scale",
                "Tracking",
                "Text_Style_Font",
                "Border_Thickness_Left",
                "Border_Thickness_Right",
                "Border_Thickness_Top",
                "Border_Thickness_Bottom",
                "Alpha",
                "RGB",
                "Material",
                "Left",
                "Right",
                "Top",
                "Bottom",
                "Left_Anchor",
                "Right_Anchor",
                "Top_Anchor",
                "Bottom_Anchor",
                "Visibility",
                "U_Min",
                "U_Max",
                "V_Min",
                "V_Max",
                "Text_Size",
                "Text_Style_Horizontal_Alignment",
                "Brightness",
                "Saturation",
                "Z_Rotation",
                "Glitch_Amount",
                "ScrollingOverlayAlpha",
                "Shadow_Color",
                "Text_Style_Vertical_Alignment",
                "Text",
                "Blend_Mode"});
        define(vm, "BLEND_MODE", {"blend", "multiply", "addWithAlpha"});
        define(vm, "COLOR_OP", {"saturation"});
        define(vm, "AUTOSCROLL", {"enabled", "enabled_default"});
        lua_newtable(vm);
        group(vm, "default", {"deny", "action"});
        group(vm,
            "mpMainMenu",
            {"matchSearch",
                "matchFound",
                "tabPlay",
                "tabOperators",
                "tabWeapons",
                "tabStore",
                "tabBattlepass",
                "tabChallenges",
                "tabBarracks"});
        lua_setglobal(vm, "SOUND_SETS");
        lua_newtable(vm);
        for (const char *key : {"SecondaryLight",
                 "SecondaryMedium",
                 "SecondaryRegular",
                 "SecondaryUltraLight",
                 "PrimaryBold",
                 "PrimaryRegular"}) {
            lua_newtable(vm);
            lua_pushfstring(vm, "FONTS.%s.File", key);
            lua_setfield(vm, -2, "File");
            lua_setfield(vm, -2, key);
        }
        function(vm, "GetFont", reference);

        lua_setglobal(vm, "FONTS");
        lua_pushcfunction(vm, register_font);
        lua_setglobal(vm, "RegisterFont");
        lua_pushnumber(vm, 1.2);
        lua_setglobal(vm, "_PT");
        lua_pushcfunction(vm, reference);
        lua_setglobal(vm, "ToUpperCase");
        lua_newtable(vm);
        // CODUI.lua:1712。固定 16:9 参考画布符合标准宽高比，原版缩放增量为零。
        function(vm, "AspectRatioScaleAdjustment", [](lua_State *state) {
            lua_getfield(state, 2, "SetScale");
            lua_pushvalue(state, 2);
            lua_pushnumber(state, 0);
            lua_call(state, 2, 0);
            return 0;
        });
        action(vm, "AnimateSequenceOnTextBacking", "AnimateSequence");
        action(vm, "AnimateSequence", "AnimateSequence");
        function(vm, "ScaleFullscreen", fullscreen);
        block(vm, "ACTIONS", "SkipFocusableElement");
        block(vm, "ACTIONS", "RemoveSkipFocusableElement");
        block(vm, "ACTIONS", "GridScrollbarExpandLeft");
        block(vm, "ACTIONS", "GridScrollbarExpandRight");
        function(vm, "ScaleStretchAnchorFullscreen", fullscreen);
        function(vm, "SetFont", font);
        action(vm, "SetFontTracking", "SetFontTracking");
        action(vm, "SetFontSize", "SetFontSize");
        lua_getfield(vm, LUA_REGISTRYINDEX, "lui.bindFocus");
        lua_pushvalue(vm, -2);
        lua_call(vm, 1, 0);
        lua_setglobal(vm, "ACTIONS");
        conditions(vm);
        lua_getglobal(vm, "Game");
        if (lua_isnil(vm, -1)) {
            lua_pop(vm, 1);
            lua_newtable(vm);
            lua_pushvalue(vm, -1);
            lua_setglobal(vm, "Game");
        }
        hash_call(vm, "Game", 0xe16dc23db3dc4fd1ull, unavailable);
        hash_call(vm, "Game", 0xa1a12629d8c05778ull, unavailable);
        lua_pop(vm, 1);
    }

    void prepare_lobby_module(lua_State *vm) {
        // 两个模块同时声明 UI 和游戏行为，仅在当前 VM 的独立环境中运行顶层声明。
        lua_newtable(vm);
        auto &exec = Execution::from(vm);
        exec.sources[lua_topointer(vm, -1)] = exec.active.back();
        lua_newtable(vm);
        lua_pushvalue(vm, LUA_GLOBALSINDEX);
        lua_setfield(vm, -2, "__index");
        lua_setmetatable(vm, -2);
        if (exec.current().request == "ui.utils.PlaylistUtils") {
            lua_newtable(vm);
            lua_setfield(vm, -2, "PlaylistUtils");
            lua_pushvalue(vm, -1);
            lua_setfield(vm, LUA_REGISTRYINDEX, "lui.playlist.environment");
            lua_setfenv(vm, -2);
            return;
        }
        lua_newtable(vm);
        lua_setfield(vm, -2, "Lobby");
        lua_newtable(vm);
        offline_call(vm, "LeaguePlayUtils", "GetRequiredRank", unavailable);
        lua_setfield(vm, -2, "LeaguePlayUtils");
        // MPLobbyUtils:3927 对名称取长度。缺少地图时以空字符串进入脚本自己的模型回退。
        lua_newtable(vm);
        offline_call(vm, "MP", "GetLobbyMapName", empty_setting);
        offline_call(vm, "MP", "GetLobbyMapImage", unavailable);
        lua_setfield(vm, -2, "MP");
        for (const char *name : {"IsPrivateMatch", "IsPublicMatch"}) {
            lua_pushstring(vm, name);
            lua_pushcclosure(vm, unavailable, 1);
            lua_setfield(vm, -2, name);
        }
        lua_pushvalue(vm, -1);
        lua_setfield(vm, LUA_REGISTRYINDEX, "lui.lobby.environment");
        lua_setfenv(vm, -2);
    }
    void bind_sources(lua_State *vm) {
        lua_newtable(vm);
        lua_newtable(vm);
        lua_newtable(vm);
        lua_newtable(vm);
        function(vm, "__index", theme);
        lua_setmetatable(vm, -2);
        lua_setfield(vm, -2, "themes");
        lua_newtable(vm);
        bind_source(vm, "party", "alwaysLoaded.customColors.party");
        lua_setfield(vm, -2, "customColors");
        lua_newtable(vm);
        bind_source(vm, "count", "alwaysLoaded.privateParty.count");
        lua_setfield(vm, -2, "privateParty");
        lua_newtable(vm);
        bind_source(vm, "memberCount", "alwaysLoaded.activeParty.members.memberCount");
        bind_source(vm, "memberMaxCount", "alwaysLoaded.activeParty.memberMaxCount");
        lua_setfield(vm, -2, "activeParty");
        lua_setfield(vm, -2, "alwaysLoaded");
        lua_newtable(vm);
        lua_newtable(vm);
        for (const char *field : {"mapImage", "mapName", "missionName", "gameType"}) {
            bind_source(vm, field, std::format("frontEnd.lobby.{}", field).c_str());
        }
        bind_source(vm, "splitscreenPromptText", "frontEnd.lobby.splitscreenPromptText");
        lua_setfield(vm, -2, "lobby");
        lua_setfield(vm, -2, "frontEnd");
        lua_setglobal(vm, "DataSources");
    }
}
