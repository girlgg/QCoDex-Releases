#include "script_transport.hpp"
#include <qcodex/io/file.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <iostream>
#include <Windows.h>

namespace qcodex::desktop {
    bool ScriptTransport::open(const std::filesystem::path &path, diagnostics::Failure &failure) {
        pipe = path == L"-";
        if (pipe) {
            if (GetFileType(GetStdHandle(STD_INPUT_HANDLE)) != FILE_TYPE_PIPE) {
                failure = {"invalid_transport", "Live UI operations require a JSONL stdin pipe"};
                return false;
            }
            return true;
        }
        io::ReadOnlyFile file;
        std::string json;
        if (!io::ReadOnlyFile::open(path, file, failure) || !io::load_text_utf8(file, json, failure, 64ull << 20)) {
            return false;
        }
        if (const auto error = glz::read<serialization::JsonReadOptions{}>(operations, json)) {
            failure = {"invalid_script", glz::format_error(error, json)};
            return false;
        }
        return file.verify(failure);
    }

    ScriptTransport::Read ScriptTransport::decode(Value source, Request &output, diagnostics::Failure &failure) {
        Request request;
        request.index = index++;
        if (!source.is_object()) {
            output = std::move(request);
            failure = {"invalid_request", "Each desktop operation must be a JSON object"};
            return Read::invalid;
        }
        request.fields = std::move(source.get<Value::object_t>());
        const auto op = request.fields.find("op");
        if (op == request.fields.end() || !op->second.is_string() || op->second.get<std::string>().empty()) {
            output = std::move(request);
            failure = {"invalid_request", "Desktop operation requires a nonempty op"};
            return Read::invalid;
        }
        request.operation = op->second.get<std::string>();
        output = std::move(request);
        return Read::request;
    }

    ScriptTransport::Read ScriptTransport::next(Request &output, diagnostics::Failure &failure) {
        if (!pipe) {
            return next_operation == operations.size()
                ? Read::finished
                : decode(std::move(operations[next_operation++]), output, failure);
        }
        if (!pending.contains('\n')) {
            const auto input = GetStdHandle(STD_INPUT_HANDLE);
            DWORD available = 0;
            if (!PeekNamedPipe(input, nullptr, 0, nullptr, &available, nullptr)) {
                if (GetLastError() != ERROR_BROKEN_PIPE) {
                    failure = {"transport_error", "Cannot observe desktop script stdin"};
                    output.index = index++;
                    return Read::invalid;
                }
                if (!pending.empty()) {
                    pending.clear();
                    output.index = index++;
                    failure = {"invalid_request", "Incomplete JSONL request"};
                    return Read::invalid;
                }
                return Read::finished;
            }
            if (!available) {
                return Read::waiting;
            }
            char bytes[8192];
            DWORD received = 0;
            if (!ReadFile(input, bytes, std::min<DWORD>(available, sizeof(bytes)), &received, nullptr)) {
                output.index = index++;
                failure = {"transport_error", "Cannot read desktop script stdin"};
                return Read::invalid;
            }
            pending.append(bytes, received);
        }
        const auto end = pending.find('\n');
        if (end == pending.npos) {
            return Read::waiting;
        }
        const auto line = pending.substr(0, end);
        pending.erase(0, end + 1);
        if (line.find_first_not_of(" \t\r\n") == line.npos) {
            return Read::waiting;
        }
        Value object;
        if (const auto error = glz::read<serialization::JsonReadOptions{}>(object, line)) {
            output.index = index++;
            failure = {"invalid_request", glz::format_error(error, line)};
            return Read::invalid;
        }
        return decode(std::move(object), output, failure);
    }

    void ScriptTransport::respond(const Request &request, Value result, const diagnostics::Failure *failure) const {
        Value::object_t fields{{"index", request.index}, {"op", request.operation}, {"ok", !failure}};
        if (const auto id = request.fields.find("id"); id != request.fields.end()) {
            fields.emplace("id", id->second);
        }
        if (failure) {
            fields.emplace("error",
                Value::object_t{{"code", failure->code}, {"message", localization::render(failure->message, "en")}});
        } else {
            fields.emplace("result", std::move(result));
        }
        std::string json;
        if (!glz::write<serialization::JsonWriteOptions{}>(fields, json)) {
            std::cout << json << '\n' << std::flush;
        }
    }
}
