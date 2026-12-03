#pragma once
#include "file_result.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <span>
#include <stop_token>
#include <cstdint>

namespace qcodex::io::detail {
    struct Event {
        HANDLE handle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        ~Event() {
            if (handle) {
                CloseHandle(handle);
            }
        }
    };
    /** @brief 单次调用独立的偏移、事件与取消结算；调用返回前内核不再借用缓冲区。 */
    inline bool transfer(HANDLE handle,
        std::uint64_t offset,
        std::span<std::byte> bytes,
        bool writing,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        QCODEX_MEASURE_SCOPE(io_range_transfer);
        if (offset > INT64_MAX || bytes.size() > INT64_MAX - offset) {
            failure = {"file_range", "File range exceeds signed 64-bit byte offsets"};
            return false;
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (bytes.empty()) {
            return true;
        }
        Event completion;
        if (!completion.handle) {
            failure = win32_failure("CreateEventW");
            return false;
        }
        while (!bytes.empty()) {
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            ResetEvent(completion.handle);
            OVERLAPPED request{};
            request.Offset = static_cast<DWORD>(offset);
            request.OffsetHigh = static_cast<DWORD>(offset >> 32);
            request.hEvent = completion.handle;
            const auto count = static_cast<DWORD>((std::min)(bytes.size(), std::size_t{1024 * 1024}));
            const BOOL issued = writing ? WriteFile(handle, bytes.data(), count, nullptr, &request)
                                        : ReadFile(handle, bytes.data(), count, nullptr, &request);
            const DWORD error = issued ? ERROR_SUCCESS : GetLastError();
            if (!issued && error != ERROR_IO_PENDING) {
                failure = win32_failure(writing ? "WriteFile" : "ReadFile", error);
                return false;
            }
            DWORD transferred = 0;
            DWORD completion_error = ERROR_SUCCESS;
            {
                // 注册发生在提交之后：已请求的停止会立即取消此 request，不影响同句柄的其他请求。
                // callback 的析构等待其退出，request 与缓冲区始终活到 GetOverlappedResult 结算之后。
                std::stop_callback cancellation(cancel, [&]() {
                    CancelIoEx(handle, &request);
                });
                if (!GetOverlappedResult(handle, &request, &transferred, TRUE)) {
                    completion_error = GetLastError();
                }
            }
            if (writing) {
                QCODEX_MEASURE_COUNT(io_written_bytes, transferred);
            } else {
                QCODEX_MEASURE_COUNT(io_read_bytes, transferred);
            }
            if (completion_error != ERROR_SUCCESS) {
                if (completion_error == ERROR_OPERATION_ABORTED && cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                } else {
                    failure = win32_failure(writing ? "WriteFile completion" : "ReadFile completion", completion_error);
                }
                return false;
            }
            if (!transferred) {
                failure = {
                    "file_short_transfer", "File transfer made no progress before the requested range was complete"};
                return false;
            }
            offset += transferred;
            bytes = bytes.subspan(transferred);
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        return true;
    }
    inline bool read_at(HANDLE handle,
        std::uint64_t offset,
        std::span<std::byte> bytes,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        return transfer(handle, offset, bytes, false, failure, cancel);
    }
    inline bool write_at(HANDLE handle,
        std::uint64_t offset,
        std::span<const std::byte> bytes,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        // WriteFile 借用 const 输入；内核写入方向不会修改输入存储。
        return transfer(handle, offset, {const_cast<std::byte *>(bytes.data()), bytes.size()}, true, failure, cancel);
    }
}
