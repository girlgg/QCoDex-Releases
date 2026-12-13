#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/serialization/json.hpp>
#include <filesystem>

namespace qcodex::desktop {
    /** @brief 桌面操作的 UTF-8 JSON 文件与 JSONL 管道传输。管道读取不阻塞窗口线程。 */
    class ScriptTransport final {
    public:
        using Value = glz::generic_sorted_u64;
        struct Request {
            std::uint64_t index = 0;
            std::string operation;
            Value::object_t fields;
        };
        enum class Read {
            waiting,
            request,
            finished,
            invalid
        };
        bool open(const std::filesystem::path &, diagnostics::Failure &);
        Read next(Request &, diagnostics::Failure &);
        void respond(const Request &, Value result, const diagnostics::Failure * = nullptr) const;
        bool live() const {
            return pipe;
        }

    private:
        Read decode(Value, Request &, diagnostics::Failure &);
        Value::array_t operations;
        std::size_t next_operation = 0;
        std::uint64_t index = 0;
        std::string pending;
        bool pipe = false;
    };
}
