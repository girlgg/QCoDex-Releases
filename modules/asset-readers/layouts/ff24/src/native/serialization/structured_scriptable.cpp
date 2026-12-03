#include "structured_scriptable.hpp"
#include "source_state.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief 解释scriptable私有状态、条件表达式及事件union；其他资产正文回到统一typed入口。 */
        class ScriptableReader {
        public:
            ScriptableReader(SourceState &source, diagnostics::Failure &failure) : source(source), failure(failure) {}

            bool root(std::uint64_t header) {
                std::uint64_t part_count = 0, total_count = 0, model_count = 0;
                if (!source.read_asset(header + 16, 77, failure) || !raw(header, 40, 32, 4, 1, 0) ||
                    !source.value(header + 68, 1, part_count, failure) ||
                    !source.read_fields(header + 48,
                        part_count,
                        104,
                        7,
                        false,
                        [&](std::uint64_t rows, diagnostics::Failure &) {
                    for (std::size_t index = 0; index < part_count; ++index) {
                        if (!part(rows + index * 104)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !raw(header, 56, 97, 1, 1, 0) || !source.value(header + 70, 1, total_count, failure)) {
                    return false;
                }
                const auto byte_count = total_count == part_count ? 0 : total_count;
                if (!bytes(header + 72, byte_count, 1, 0, false) ||
                    !source.value(header + 140, 4, model_count, failure) ||
                    !source.read_fields(
                        header + 144, model_count, 8, 7, false, [&](std::uint64_t rows, diagnostics::Failure &) {
                    return assets(rows, model_count, 9);
                }, failure)) {
                    return false;
                }
                return source.read_asset(header + 160, 39, failure);
            }

        private:
            SourceState &source;
            diagnostics::Failure &failure;

            bool bytes(
                std::uint64_t slot, std::size_t count, std::size_t element_bytes, std::size_t mask, bool presence) {
                std::optional<std::uint64_t> data;
                return source.read_array(slot, count, element_bytes, mask, presence, data, failure);
            }

            bool raw(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t count_width,
                std::size_t element_bytes,
                std::size_t mask) {
                std::uint64_t count;
                return source.value(header + count_offset, count_width, count, failure) &&
                    bytes(header + pointer_offset, count, element_bytes, mask, false);
            }

            bool assets(std::uint64_t first, std::size_t count, std::uint32_t kind) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(first + index * 8, kind, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 03b05370：176B事件行已一次读入，union位于+24，u32选择字段位于+16。 */
            bool events(
                std::uint64_t header, std::size_t pointer_offset, std::size_t count_offset, std::size_t depth = 0) {
                if (!source.check_cancel(failure)) {
                    return false;
                }
                if (depth >= 256) {
                    failure = {"invalid_fastfile", "FF24 scriptable events exceed the serialization nesting limit"};
                    return false;
                }
                std::uint64_t count;
                return source.value(header + count_offset, 4, count, failure) &&
                    source.read_fields(
                        header + pointer_offset, count, 176, 7, false, [&](std::uint64_t rows, diagnostics::Failure &) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!event(rows + index * 176, depth)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            /** @brief 03b03af0/03b03b80：40B条件表达式行，tag2为presence子数组，tag3含CString。 */
            bool expressions(std::uint64_t header, std::size_t depth) {
                if (!source.check_cancel(failure)) {
                    return false;
                }
                if (depth >= 256) {
                    failure = {
                        "invalid_fastfile", "FF24 scriptable expression exceeds the serialization nesting limit"};
                    return false;
                }
                std::uint64_t count;
                return source.value(header + 12, 4, count, failure) &&
                    source.read_fields(
                        header + 16, count, 40, 7, true, [&](std::uint64_t rows, diagnostics::Failure &) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 40;
                        std::uint64_t selector;
                        if (!source.value(row, 4, selector, failure)) {
                            return false;
                        }
                        if (selector == 2) {
                            if (!expressions(row, depth + 1)) {
                                return false;
                            }
                        } else if (selector == 3 && !source.read_string(row + 8, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            /** @brief 03b06b70：32B分支行的字符串、固定脚本索引与递归事件数组。 */
            bool event_branches(std::uint64_t payload, std::size_t depth) {
                std::uint64_t count;
                return source.value(payload + 8, 4, count, failure) &&
                    source.read_fields(
                        payload + 16, count, 32, 7, false, [&](std::uint64_t rows, diagnostics::Failure &) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 32;
                        if (!source.read_string(row + 8, failure) || !events(row, 24, 20, depth + 1)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            /** @brief 03b053d0：仅真实的69种union分支有可选16B公共记录，其余值没有追加IO。 */
            bool event(std::uint64_t row, std::size_t depth) {
                std::uint64_t selector;
                if (!source.value(row + 16, 4, selector, failure)) {
                    return false;
                }
                if (selector > 70 || selector == 53 || selector == 55) {
                    return true;
                }
                const auto payload = row + 24;
                if (!bytes(payload, 1, 16, 7, false)) {
                    return false;
                }
                switch (selector) {
                case 2:
                    return expressions(payload, depth + 1);
                case 3:
                    return expressions(payload, depth + 1) && events(payload, 32, 24, depth + 1) &&
                        events(payload, 48, 40, depth + 1);
                case 4:
                    return events(payload, 16, 12, depth + 1) && events(payload, 32, 24, depth + 1);
                case 5:
                case 13:
                case 50:
                    return source.read_string(payload + 8, failure);
                case 6: {
                    std::uint64_t asset_selector;
                    if (!source.value(payload + 8, 1, asset_selector, failure)) {
                        return false;
                    }
                    if (asset_selector == 2) {
                        if (!source.read_asset(payload + 16, 119, failure)) {
                            return false;
                        }
                    } else if (asset_selector == 1 && !source.read_asset(payload + 16, 9, failure)) {
                        return false;
                    }
                    return source.read_asset(payload + 24, 89, failure);
                }
                case 7:
                    return source.read_string(payload + 16, failure) && source.read_asset(payload + 32, 9, failure);
                case 8:
                case 22:
                case 31:
                    return source.read_string(payload + 16, failure);
                case 9:
                    return source.read_asset(payload + 16, 9, failure);
                case 10:
                    return source.read_asset(payload + 8, 7, failure) && events(payload, 48, 44, depth + 1);
                case 11:
                    return source.read_string(payload + 8, failure) && source.read_string(payload + 24, failure);
                case 14:
                    return event_branches(payload, depth);
                case 15:
                    return source.read_asset(payload + 16, 9, failure) && source.read_string(payload + 32, failure) &&
                        source.read_string(payload + 48, failure) && source.read_string(payload + 120, failure) &&
                        source.read_asset(payload + 128, 62, failure);
                case 16:
                    return raw(payload, 32, 13, 1, 4, 3) && raw(payload, 48, 12, 1, 4, 3) &&
                        source.read_string(payload + 64, failure) && source.read_string(payload + 80, failure) &&
                        source.read_asset(payload + 88, 62, failure);
                case 17:
                    return source.read_asset(payload + 56, 200, failure);
                case 18:
                    return source.read_string(payload + 8, failure) && source.read_asset(payload + 24, 61, failure);
                case 19:
                    return source.read_asset(payload + 16, 142, failure) &&
                        source.read_asset(payload + 40, 142, failure) &&
                        source.read_asset(payload + 72, 142, failure) && source.read_asset(payload + 96, 142, failure);
                case 20:
                    return source.read_asset(payload + 24, 142, failure) &&
                        source.read_asset(payload + 56, 142, failure) && source.read_asset(payload + 80, 142, failure);
                case 21:
                    return source.read_string(payload + 16, failure) && source.read_string(payload + 32, failure) &&
                        source.read_asset(payload + 40, 90, failure);
                case 24:
                    return source.read_asset(payload + 8, 10, failure);
                case 28:
                    return events(payload, 16, 8, depth + 1) && events(payload, 32, 24, depth + 1);
                case 29:
                    return events(payload, 24, 16, depth + 1) && events(payload, 40, 32, depth + 1);
                case 30:
                    return source.read_string(payload + 24, failure) && events(payload, 40, 32, depth + 1) &&
                        events(payload, 56, 48, depth + 1);
                case 32:
                    return source.read_string(payload + 8, failure) && source.read_asset(payload + 24, 9, failure);
                case 37:
                    return assets(payload + 16, 17, 11);
                case 39:
                    return source.read_asset(payload + 16, 142, failure);
                case 40:
                    return source.read_asset(payload + 16, 106, failure);
                case 42:
                    return source.read_string(payload + 8, failure) && source.read_string(payload + 24, failure) &&
                        source.read_asset(payload + 40, 95, failure) && source.read_asset(payload + 48, 95, failure);
                case 44:
                    return events(payload, 40, 36, depth + 1);
                case 46:
                    return source.read_asset(payload + 104, 21, failure) &&
                        source.read_string(payload + 112, failure) && source.read_string(payload + 120, failure) &&
                        source.read_string(payload + 128, failure) && source.read_string(payload + 136, failure);
                case 54:
                    return source.read_asset(payload + 16, 151, failure);
                case 56: {
                    std::uint64_t count;
                    return source.value(payload + 16, 4, count, failure) &&
                        source.read_fields(
                            payload + 8, count, 16, 7, false, [&](std::uint64_t rows, diagnostics::Failure &) {
                        return assets(rows, count * 2, 11);
                    }, failure);
                }
                case 57:
                    return source.read_asset(payload + 8, 11, failure);
                case 61:
                    return source.read_asset(payload + 8, 61, failure) && source.read_asset(payload + 24, 11, failure);
                case 66:
                    return source.read_asset(payload + 8, 89, failure);
                default:
                    return true;
                }
            }

            /** @brief 03b09730：已读取的32B公共状态记录，只有+24事件数组需要追加读取。 */
            bool state_common(std::uint64_t header) {
                return events(header, 24, 20);
            }

            bool state_pointer(std::uint64_t slot) {
                return source.read_fields(slot, 1, 32, 7, false, [&](std::uint64_t header, diagnostics::Failure &) {
                    return state_common(header);
                }, failure);
            }

            /** @brief 208B状态的公共32B头先处理，再解释+40的0至4种内嵌union。 */
            bool state(std::uint64_t header) {
                std::uint64_t selector;
                if (!state_common(header) || !source.value(header + 32, 4, selector, failure)) {
                    return false;
                }
                const auto payload = header + 40;
                if (selector > 4) {
                    return true;
                }
                if (!state_pointer(payload)) {
                    return false;
                }
                if (selector == 1) {
                    std::uint64_t count;
                    return raw(payload, 88, 80, 4, 4, 3) && source.value(payload + 96, 4, count, failure) &&
                        source.read_fields(
                            payload + 104, count, 8, 7, false, [&](std::uint64_t rows, diagnostics::Failure &) {
                        return assets(rows, count, 61);
                    }, failure);
                }
                if (selector == 3) {
                    return source.read_string(payload + 104, failure) && source.read_string(payload + 112, failure) &&
                        source.read_string(payload + 120, failure) && source.read_asset(payload + 128, 21, failure);
                }
                return true;
            }

            /** @brief 03b09460：104B部件行含CString、208B状态数组及两组presence载荷。 */
            bool part(std::uint64_t header) {
                std::uint64_t count, name_count;
                return source.read_string(header + 32, failure) && source.value(header + 44, 4, count, failure) &&
                    source.read_fields(header + 48,
                        count,
                        208,
                        7,
                        false,
                        [&](std::uint64_t rows, diagnostics::Failure &) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!state(rows + index * 208)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) &&
                    source.read_counted_payload(header, 72, 64, 4, 1, 0, failure) &&
                    source.value(header + 80, 4, name_count, failure) &&
                    source.read_fields(
                        header + 88, name_count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &) {
                    for (std::size_t index = 0; index < name_count; ++index) {
                        if (!source.read_string(rows + index * 16, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }
        };
    }

    bool read_scriptable(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return ScriptableReader(source, failure).root(header);
    }
}
