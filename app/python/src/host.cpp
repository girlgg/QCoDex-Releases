#include <Python.h>
#include <qcodex/python/host.hpp>
#include <qcodex/automation/channel.hpp>
#include <condition_variable>
#include <thread>
#include <variant>

namespace qcodex::python {
    namespace {
        /// @brief 内置模块函数与标准库交互解释器共享同一 Python 命名空间。
        constexpr auto bootstrap = R"py(
import code as _code
import contextlib as _contextlib
import json as _json
import tokenize as _tokenize
import traceback as _traceback

class EditorError(RuntimeError):
    def __init__(self, code, message, current=None):
        super().__init__(message)
        self.code = code
        self.current = current

def _invoke(name, arguments):
    ok, text = _call(name, _json.dumps(arguments, ensure_ascii=False, allow_nan=False))
    data = _json.loads(text)
    if not ok:
        raise EditorError(data['code'], data['message'], data.get('current'))
    return data

def asset_search(text='', *, source_id='', type_ids=(), limit=25, cursor=''):
    """Search the current installation and return asset references."""
    return _invoke('asset_search', dict(text=text, source_id=source_id, type_ids=type_ids, limit=limit, cursor=cursor))

def preview_open(asset_ref):
    """Open the asset returned by asset_search in the current editor."""
    return _invoke('preview_open', dict(asset_ref=asset_ref))

def sequence_get():
    """Read the current sequence and its revision, including unsaved edits."""
    return _invoke('sequence_get', {})

def _sequence_target(sequence):
    return dict(document_id=sequence['document_id'], edit_session=sequence['edit_session'],
                expected_revision=sequence['revision'])

def sequence_move_clip(sequence, clip_id, start_seconds):
    """Move a clip and return the new sequence state. Pass a sequence_get result."""
    return _invoke('sequence_move_clip', dict(_sequence_target(sequence), clip_id=str(clip_id), start_seconds=start_seconds))

def sequence_undo(sequence):
    """Undo the latest edit and return the new sequence state."""
    return _invoke('sequence_undo', _sequence_target(sequence))

def sequence_save(sequence):
    """Save the sequence to its document path and return the saved state."""
    return _invoke('sequence_save', _sequence_target(sequence))

class _Output:
    encoding = 'utf-8'
    def write(self, text):
        _write(text)
        return len(text)
    def flush(self):
        pass

_output = _Output()
_console = _code.InteractiveConsole({'__name__': '__console__'})

def _push(line):
    with _contextlib.redirect_stdout(_output), _contextlib.redirect_stderr(_output):
        try:
            return _console.push(line)
        except SystemExit:
            _console.resetbuffer()
            return False

def _run_file(path):
    with _contextlib.redirect_stdout(_output), _contextlib.redirect_stderr(_output):
        try:
            with _tokenize.open(path) as source:
                exec(compile(source.read(), path, 'exec'), _console.locals)
        except SystemExit:
            pass
        except BaseException:
            _traceback.print_exc()

def run_script(path):
    """Run a local Python file in the current console namespace."""
    _run_file(path)
)py";
    }

    struct Host::State {
        using Command = std::variant<std::string, std::filesystem::path>;

        State(std::filesystem::path home, automation::Channel &channel)
            : home(std::move(home)), channel(channel), worker([this](std::stop_token stop) {
                  run(stop);
              }) {}

        static State &owner(PyObject *module) {
            return **static_cast<State **>(PyModule_GetState(module));
        }

        static PyObject *write(PyObject *module, PyObject *argument) {
            Py_ssize_t length = 0;
            const char *text = PyUnicode_AsUTF8AndSize(argument, &length);
            if (!text) {
                return nullptr;
            }
            owner(module).append(std::string_view(text, static_cast<std::size_t>(length)));
            Py_RETURN_NONE;
        }

        static PyObject *call(PyObject *module, PyObject *arguments) {
            const char *name = nullptr;
            const char *json = nullptr;
            if (!PyArg_ParseTuple(arguments, "ss", &name, &json)) {
                return nullptr;
            }
            const auto action = automation::action_named(name);
            automation::Value parameters;
            if (!action || glz::read<serialization::JsonReadOptions{}>(parameters, std::string_view(json)) ||
                !parameters.is_object()) {
                PyErr_SetString(PyExc_ValueError, "Invalid editor action or arguments");
                return nullptr;
            }
            auto &state = owner(module);
            auto object = std::move(parameters.get<automation::Value::object_t>());
            auto *thread = PyEval_SaveThread();
            auto reply = state.channel.invoke({*action, std::move(object)}, state.worker_stop);
            PyEval_RestoreThread(thread);
            const bool ok = reply.failure.code.empty();
            if (!ok) {
                reply.result = automation::Value::object_t{{"code", reply.failure.code},
                    {"message", localization::render(reply.failure.message)},
                    {"current", std::move(reply.result)}};
            }
            std::string result;
            if (glz::write<serialization::JsonWriteOptions{}>(reply.result, result)) {
                PyErr_SetString(PyExc_RuntimeError, "Could not encode the editor response");
                return nullptr;
            }
            return Py_BuildValue(
                "(Os#)", ok ? Py_True : Py_False, result.data(), static_cast<Py_ssize_t>(result.size()));
        }

        static PyObject *module() {
            static PyMethodDef methods[]{
                {"_call", call, METH_VARARGS, nullptr}, {"_write", write, METH_O, nullptr}, {}};
            static PyModuleDef definition{PyModuleDef_HEAD_INIT,
                "qcodex",
                "Operate the current QCoDex editor.",
                sizeof(State *),
                methods,
                nullptr,
                nullptr,
                nullptr,
                nullptr};
            return PyModule_Create(&definition);
        }

        void append(std::string_view text) {
            std::lock_guard lock(mutex);
            constexpr std::size_t limit = 256 * 1024;
            output.append(text.substr(0, limit));
            if (output.size() > limit) {
                auto first = output.size() - limit;
                while (first < output.size() && (static_cast<unsigned char>(output[first]) & 0xc0) == 0x80) {
                    ++first;
                }
                output.erase(0, first);
            }
        }

        bool start() {
            PyConfig config;
            PyConfig_InitIsolatedConfig(&config);
            config.site_import = 0;
            config.write_bytecode = 0;
            config.module_search_paths_set = 1;
            auto status = PyConfig_SetString(&config, &config.home, home.c_str());
            if (!PyStatus_Exception(status)) {
                status = PyWideStringList_Append(&config.module_search_paths, (home / L"python314.zip").c_str());
            }
            if (!PyStatus_Exception(status)) {
                status = PyWideStringList_Append(&config.module_search_paths, home.c_str());
            }
            if (!PyStatus_Exception(status) && PyImport_AppendInittab("qcodex", module) == 0) {
                status = Py_InitializeFromConfig(&config);
            }
            const std::string error = status.err_msg ? status.err_msg : "Could not initialize bundled CPython";
            PyConfig_Clear(&config);
            if (PyStatus_Exception(status) || !Py_IsInitialized()) {
                append(error + "\n");
                return false;
            }
            return true;
        }

        void run(std::stop_token stop) {
            worker_stop = stop;
            if (!start()) {
                std::lock_guard lock(mutex);
                failed = true;
                running = false;
                return;
            }
            auto *built_in = PyImport_ImportModule("qcodex");
            if (built_in) {
                *static_cast<State **>(PyModule_GetState(built_in)) = this;
                auto *scope = PyModule_GetDict(built_in);
                auto *configured = PyRun_String(bootstrap, Py_file_input, scope, scope);
                if (configured) {
                    Py_DECREF(configured);
                    append("Python " + std::string(Py_GetVersion()) + "\n");
                    execute(built_in, stop);
                } else {
                    append("Could not initialize the QCoDex Python console\n");
                    PyErr_Clear();
                }
                Py_DECREF(built_in);
            } else {
                append("Could not load the built-in qcodex module\n");
                PyErr_Clear();
            }
            Py_FinalizeEx();
            std::lock_guard lock(mutex);
            failed = true;
            running = false;
        }

        void execute(PyObject *module, std::stop_token stop) {
            auto *thread = PyEval_SaveThread();
            for (;;) {
                Command command;
                {
                    std::unique_lock lock(mutex);
                    running = false;
                    ready.wait(lock, stop, [this] {
                        return pending.has_value();
                    });
                    if (stop.stop_requested()) {
                        break;
                    }
                    running = true;
                    command = std::move(*pending);
                    pending.reset();
                }
                PyEval_RestoreThread(thread);
                PyObject *result = nullptr;
                if (const auto *line = std::get_if<std::string>(&command)) {
                    append(std::string(more ? "... " : ">>> ") + *line + "\n");
                    result =
                        PyObject_CallMethod(module, "_push", "s#", line->data(), static_cast<Py_ssize_t>(line->size()));
                } else {
                    const auto &path = std::get<std::filesystem::path>(command);
                    auto *py_path = PyUnicode_FromWideChar(path.c_str(), static_cast<Py_ssize_t>(path.native().size()));
                    if (py_path) {
                        result = PyObject_CallMethod(module, "_run_file", "O", py_path);
                        Py_DECREF(py_path);
                    }
                }
                if (!result) {
                    append("Could not execute Python input\n");
                    PyErr_Clear();
                }
                const bool continuation = result == Py_True;
                Py_XDECREF(result);
                thread = PyEval_SaveThread();
                std::lock_guard lock(mutex);
                if (std::holds_alternative<std::string>(command)) {
                    more = continuation;
                }
            }
            PyEval_RestoreThread(thread);
        }

        bool enqueue(Command command) {
            std::lock_guard lock(mutex);
            if (failed || running || pending) {
                return false;
            }
            pending = std::move(command);
            ready.notify_one();
            return true;
        }

        std::filesystem::path home;
        automation::Channel &channel;
        std::stop_token worker_stop;
        mutable std::mutex mutex;
        std::condition_variable_any ready;
        std::optional<Command> pending;
        std::string output;
        bool running = true;
        bool more = false;
        bool failed = false;
        std::jthread worker;
    };

    Host::Host(std::filesystem::path home, automation::Channel &channel)
        : state(std::make_unique<State>(std::move(home), channel)) {}

    Host::~Host() = default;

    bool Host::submit(std::string line) {
        return state->enqueue(std::move(line));
    }

    bool Host::run_file(std::filesystem::path path) {
        return state->enqueue(std::move(path));
    }

    std::string Host::take_output() {
        std::lock_guard lock(state->mutex);
        return std::exchange(state->output, {});
    }

    bool Host::busy() const {
        std::lock_guard lock(state->mutex);
        return state->running || state->pending.has_value();
    }

    bool Host::continuation() const {
        std::lock_guard lock(state->mutex);
        return state->more;
    }

    bool Host::available() const {
        std::lock_guard lock(state->mutex);
        return !state->failed;
    }
}
