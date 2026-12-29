#include "../model.hpp"
#include "../source_exporter.hpp"
#include "blender_writer.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <windows.h>
#include <fstream>
#include <format>
#include <sstream>

namespace qcodex::exporting::detail {
    namespace {
        namespace fs = std::filesystem;
        /// @brief 仅通过显式绝对路径或 PATH 定位 Blender，不从项目或输出目录搜索程序。
        fs::path executable() {
            wchar_t buffer[32768];
            const auto length = GetEnvironmentVariableW(L"QCODEX_BLENDER", buffer, std::size(buffer));
            if (length >= std::size(buffer)) {
                return {};
            }
            if (length) {
                const fs::path configured(buffer);
                return configured.is_absolute() ? configured : fs::path{};
            }
            const auto path_size = GetEnvironmentVariableW(L"PATH", buffer, std::size(buffer));
            if (!path_size || path_size >= std::size(buffer)) {
                return {};
            }
            for (const auto *name : {L"blender.exe", L"blender-launcher.exe"}) {
                std::wistringstream paths(buffer);
                std::wstring folder;
                while (std::getline(paths, folder, L';')) {
                    fs::path dir(folder);
                    if (dir.is_absolute() && GetFileAttributesW((dir / name).c_str()) != INVALID_FILE_ATTRIBUTES) {
                        return dir / name;
                    }
                }
            }
            return {};
        }
        /// @brief 在私有暂存目录运行固定写入器。等待进程结束后再释放输入，取消的结果不登记。
        bool build_project(
            const fs::path &program, const fs::path &path, diagnostics::Failure &failure, std::stop_token stop) {
            const auto folder = path.parent_path();
            const auto script = folder / L"qcodex_writer.py";
            std::unique_ptr<NewFile> writer;
            if (!NewFile::open(script, writer, failure) || !writer->write(blender_writer, failure) ||
                !writer->close(failure)) {
                return false;
            }
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto command = std::format(
                L"\"{}\" --background --factory-startup --disable-autoexec --python-exit-code 1 --python \"{}\" -- \"{}\"",
                program.native(),
                script.native(),
                path.native());
            STARTUPINFOW startup{};
            startup.cb = sizeof(startup);
            PROCESS_INFORMATION process{};
            if (!CreateProcessW(program.c_str(),
                    command.data(),
                    nullptr,
                    nullptr,
                    FALSE,
                    CREATE_NO_WINDOW,
                    nullptr,
                    nullptr,
                    &startup,
                    &process)) {
                failure = {"blender_start_failed",
                    std::format("Cannot start Blender (Win32 {}). Set QCODEX_BLENDER to blender.exe", GetLastError())};
                return false;
            }
            CloseHandle(process.hThread);
            const auto wait = WaitForSingleObject(process.hProcess, INFINITE);
            DWORD code = 1;
            const bool exited = wait == WAIT_OBJECT_0 && GetExitCodeProcess(process.hProcess, &code);
            CloseHandle(process.hProcess);
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::error_code error;
            if (!exited || code || !fs::is_regular_file(path, error)) {
                std::ifstream report(folder / L"blender-error.txt");
                std::string message;
                std::getline(report, message);
                failure = {
                    "blender_failed", std::format("Blender did not create the project (exit {}): {}", code, message)};
                return false;
            }
            if (!fs::remove(script, error) || !fs::remove(folder / L"geometry.bin", error)) {
                failure = {"blender_failed", "Cannot remove temporary Blender inputs"};
                return false;
            }
            return true;
        }
        bool encode_blender(ModelExport &prepared,
            const ModelConfiguration &config,
            Transaction &transaction,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (transaction.live()) {
                return encode_project_package(prepared, config, transaction, failure, stop);
            }
            const auto program = executable();
            if (program.empty()) {
                failure = {"blender_unavailable",
                    "Set QCODEX_BLENDER to the absolute path of blender.exe or put Blender on PATH"};
                return false;
            }
            fs::path file, path;
            return transaction.primary("blend", file, failure) && transaction.reserve(file, path, failure) &&
                prepare_project(prepared, config, transaction, path.parent_path() / L"geometry.bin", failure, stop) &&
                build_project(program, path, failure, stop) &&
                transaction.record(file,
                    "primary",
                    failure,
                    glz::obj{"lod_count",
                        prepared.documents.size() / prepared.parts(),
                        "parts",
                        prepared.parts(),
                        "scale",
                        config.scale});
        }
    }
    void register_blender(std::vector<ExportFactory> &factories) {
        factories.push_back(source_factory<ModelConfiguration, ModelExport>(
            {"builtin.model.blender", "Blender", "qcodex.model", "blend"}, prepare_model, encode_blender));
        factories.push_back(source_factory<ModelConfiguration, CompositionExport>(
            {"builtin.composition.blender", "Composition Blender", "qcodex.composition", "blend"},
            prepare_composition,
            encode_blender));
    }
}
