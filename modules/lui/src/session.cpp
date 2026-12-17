#include "execution.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <lua_bytecode.hpp>
#include <algorithm>
#include <stdexcept>

namespace qcodex::lui {
    struct Session::State {
        Execution execution;
        std::unique_ptr<lua_State, decltype(&lua_close)> vm{lua_newstate(Execution::allocate, &execution), lua_close};
        std::vector<Module> loaded;
    };

    bool Session::execute(std::string_view module,
        const ModuleReader &reader,
        PreviewInputs inputs,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (state->loaded.size() != 1 || state->execution.started || !reader) {
            failure = {"invalid_lua_session", "Execution requires one fresh LuaFile and a module reader"};
            return false;
        }
        return state->execution.run(state->vm.get(), *this, module, reader, inputs, failure, stop);
    }

    const ExecutionReport &Session::report() const {
        return state->execution.report;
    }

    const Parameters &Session::parameters() const {
        return state->execution.parameters;
    }

    const WidgetTree &Session::tree() const {
        return state->execution.tree;
    }

    Session::Session() : state(std::make_unique<State>()) {}
    Session::~Session() = default;

    std::span<const Module> Session::modules() const {
        return state->loaded;
    }

    namespace {
        void count_constant(const cod::LuaConstant &value, Module &module) {
            using Kind = cod::LuaConstant::Kind;
            module.strings += value.kind == Kind::String;
            module.hashes += value.kind == Kind::Hash;
            for (const auto &item : value.array) {
                count_constant(item, module);
            }
            for (const auto &[key, item] : value.entries) {
                count_constant(key, module);
                count_constant(item, module);
            }
        }

        // 复用定制 VM 的同一份原型读取器。先核对原始流，限制分配投影的递归深度。
        bool inspect(const Script &script, Module &module, diagnostics::Failure &failure, std::stop_token stop) try {
            const auto model = cod::read_original_bytecode(script.bytecode);
            module.version = model.version;
            module.flags = model.flags;
            module.prototypes = model.prototypes.size();
            std::vector<unsigned> depths;
            for (const auto &prototype : model.prototypes) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                module.instructions += prototype.instructions.size();
                module.upvalues += prototype.upvalues.size();
                unsigned depth = 1;
                for (const auto &value : prototype.gc_constants) {
                    if (value.kind == cod::LuaConstant::Kind::Child) {
                        if (value.child >= depths.size() || depths[value.child] >= 200) {
                            failure = {"invalid_lua_prototype", "Invalid or excessive Lua prototype nesting"};
                            return false;
                        }
                        depth = std::max(depth, depths[value.child] + 1);
                    }
                    count_constant(value, module);
                }
                depths.push_back(depth);
            }
            return true;
        } catch (const std::invalid_argument &error) {
            failure = {"invalid_lua_bytecode", error.what()};
            return false;
        } catch (const std::runtime_error &error) {
            failure = {"invalid_lua_bytecode", error.what()};
            return false;
        }
    }

    bool Session::load(const Script &script, diagnostics::Failure &failure, std::stop_token stop) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (state->execution.started && !state->execution.reader) {
            failure = {"invalid_lua_session", "Cannot load into a finished session"};
            return false;
        }
        const auto &bytes = script.bytecode;
        if (bytes.size() < 5 || bytes[0] != 0x1b || bytes[1] != 'L' || bytes[2] != 'J' || bytes[3] != 0x83) {
            failure = {"unsupported_lua_bytecode", "Expected FF24 LuaJIT bytecode version 0x83"};
            return false;
        }
        if (!script.lease) {
            failure = {"missing_source", "LuaFile has no source lease"};
            return false;
        }
        Module module;
        module.asset = script.asset;
        module.lease = script.lease;
        module.module_path = script.module_path;
        module.compressed = script.compressed;
        module.stored_bytes = script.stored_bytes;
        module.bytecode_bytes = bytes.size();
        if (!inspect(script, module, failure, stop) ||
            !crypto::sha256(std::as_bytes(std::span(bytes)), module.sha256, failure, stop)) {
            return false;
        }
        auto *vm = state->vm.get();
        if (!vm || !lua_checkstack(vm, 1)) {
            failure = {"resource_limit", "No Lua stack space for the module"};
            return false;
        }
        // 在向 VM 栈压入函数前为元数据保留空间，保证二者按相同顺序交付。
        if (state->loaded.size() == state->loaded.capacity()) {
            state->loaded.reserve(state->loaded.size() * 2 + 1);
        }
        const auto top = lua_gettop(vm);
        const auto &label = script.module_path.empty() ? script.asset.asset_id : script.module_path;
        if (luaL_loadbufferx(vm, reinterpret_cast<const char *>(bytes.data()), bytes.size(), label.c_str(), "b") != 0) {
            const auto *message = lua_tostring(vm, -1);
            failure = {"lua_load_failed", message ? message : "Lua bytecode load failed"};
            lua_settop(vm, top);
            return false;
        }
        if (lua_gettop(vm) != top + 1 || !lua_isfunction(vm, -1)) {
            lua_settop(vm, top);
            failure = {"lua_load_failed", "Lua loader did not return a function"};
            return false;
        }
        if (!module.lease->verify(failure)) {
            lua_settop(vm, top);
            return false;
        }
        if (stop.stop_requested()) {
            lua_settop(vm, top);
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (state->loaded.empty()) {
            state->execution.matches_entry = script.matches_module;
            state->execution.image_key = script.image_key;
        }
        state->loaded.push_back(std::move(module));
        return true;
    }
}
