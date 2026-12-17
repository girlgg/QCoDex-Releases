#pragma once
#include <qcodex/asset/asset_ref.hpp>
#include <array>
#include <cstring>
#include <span>

namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 分区中单个光照状态的只读缓冲目录，偏移和长度以字节为单位。 */
    struct ProbeField {
        std::array<float, 3> minimum{}, maximum{};
        std::array<std::uint32_t, 3> cells{};
        /// @brief 定点查询的小数位数，旧布局由状态行提供，归一化布局为 12。
        std::uint32_t cell_shift = 12;
        std::uint32_t partition = 0, state = 0;
        struct Range {
            std::uint32_t offset = 0, size = 0;
        };
        /// @brief t0 至 t9。独立索引布局占用十个槽，交错布局占用九个。
        std::array<Range, 10> ranges{};

        /** @brief 完成全部来源校验后一次性复制，不保留对原包的借用。 */
        asset::ProviderPayload freeze(const std::array<std::span<const std::uint8_t>, 10> &buffers) const {
            asset::ProviderPayload result{"native", "ff.probe_field", 1};
            auto header = *this;
            std::size_t size = sizeof(header);
            for (std::size_t i = 0; i < buffers.size(); ++i) {
                if (buffers[i].size() > UINT32_MAX - size) {
                    return {};
                }
                header.ranges[i] = {static_cast<std::uint32_t>(size), static_cast<std::uint32_t>(buffers[i].size())};
                size += buffers[i].size();
            }
            auto &bytes = result.bytes;
            bytes.resize(size);
            std::memcpy(bytes.data(), &header, sizeof(header));
            for (std::size_t i = 0; i < buffers.size(); ++i) {
                if (!buffers[i].empty()) {
                    std::memcpy(bytes.data() + header.ranges[i].offset, buffers[i].data(), buffers[i].size());
                }
            }
            return result;
        }
    };
    static_assert(sizeof(ProbeField) == 128 && std::is_trivially_copyable_v<ProbeField>);
}
