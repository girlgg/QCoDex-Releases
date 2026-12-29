#include <qcodex/io/path.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/render/environment_input.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
namespace qcodex::render {
    bool load_environment(const std::optional<std::filesystem::path> &path,
        std::shared_ptr<memory::Budget> cpu,
        EnvironmentInput &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        int studio) {
        if (path) {
            studio = 0;
        }
        EnvironmentInput out;
        out.studio = studio;
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        memory::Lease input_memory, preparation;
        // 固定 512 × 256 的棚拍环境无需预留外部 HDR 解码的最大工作集。
        const std::uint64_t workspace = (studio ? 16ull : 1024ull) * 1024 * 1024;
        if (!cpu->reserve(workspace, preparation, operation_failure)) {
            return false;
        }
        preparation.observe(workspace, true);
        std::vector<std::byte> bytes;
        if (path) {
            std::filesystem::path canonical;
            if (!io::resolve_path(*path, canonical, operation_failure)) {
                return false;
            }
            out.path = std::move(canonical);
            io::ReadOnlyFile read_1;
            if (!io::ReadOnlyFile::open(*out.path, read_1, operation_failure)) {
                return false;
            }
            out.file = std::make_shared<io::ReadOnlyFile>(std::move(read_1));
            const auto size = out.file->opened_observation().size;
            if (!cpu->reserve(size, input_memory, operation_failure)) {
                return false;
            }
            input_memory.observe(size);
            bytes.resize(std::size_t(size));
            for (std::size_t offset = 0; offset < bytes.size(); offset += 65536) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!out.file->read_into(offset,
                        std::span(bytes).subspan(offset, std::min(std::size_t(65536), bytes.size() - offset)),
                        operation_failure,
                        stop)) {
                    return false;
                }
            }
            if (!out.verify(operation_failure)) {
                return false;
            }

        } else if (!studio) {
            static const unsigned char bundled[] = {
#include "environment_bytes.inc"
            };
            const auto view = std::as_bytes(std::span(bundled));
            if (!cpu->reserve(view.size(), input_memory, operation_failure)) {
                return false;
            }
            input_memory.observe(view.size());
            bytes.assign(view.begin(), view.end());
        }

        Environment read_2;
        if (!render::prepare_environment(bytes, workspace, read_2, operation_failure, stop, studio)) {
            return false;
        }
        std::uint64_t cost = sizeof(Environment) + read_2.source_sha256.capacity() +
            read_2.background.rgba16.capacity() + read_2.specular.capacity() * sizeof(EnvironmentMip);
        for (const auto &mip : read_2.specular) {
            cost += mip.rgba16.capacity();
        }
        preparation.observe(cost, true);
        preparation.shrink(cost);
        preparation.retain();
        struct Prepared {
            memory::Lease memory;
            Environment environment;
        };
        auto owned = std::make_shared<Prepared>(std::move(preparation), std::move(read_2));
        out.environment = std::shared_ptr<const Environment>(owned, &owned->environment);
        if (!out.verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::render
