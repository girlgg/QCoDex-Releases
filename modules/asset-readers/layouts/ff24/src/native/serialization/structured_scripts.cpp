#include "structured_scripts.hpp"
#include "source_state.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief 普通scriptbundle对象读取；tag只选择实际布局，不猜测游戏语义。
         * @note 03b03260/03b036b0/03b038a0；所有数量是原始u32，递归不建立执行器状态。
         */
        class BundleReader {
        public:
            explicit BundleReader(SourceState &source) : source(source) {}

            bool object(std::uint64_t header, std::size_t depth, diagnostics::Failure &failure) {
                std::uint64_t count;
                if (!source.value(header, 4, count, failure)) {
                    return false;
                }
                std::optional<std::uint64_t> payload;
                return source.read_array(header + 8, count, 8, 7, false, payload, failure) &&
                    source.read_array(header + 16, count, 8, 7, false, payload, failure) &&
                    source.read_fields(
                        header + 24, count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    return values(rows, count, 16, 0, depth, failure);
                }, failure);
            }

        private:
            bool values(std::uint64_t rows,
                std::size_t count,
                std::size_t stride,
                std::size_t tag_offset,
                std::size_t depth,
                diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto tagged = rows + index * stride + tag_offset;
                    if (!value(tagged, tagged + 8, depth, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 03b03540：16B记录的首qword为CString引用，其余字节原样保留。 */
            bool text_record(std::uint64_t slot, diagnostics::Failure &failure) {
                return source.read_fields(
                    slot, 1, 16, 7, false, [&](std::uint64_t record, diagnostics::Failure &failure) {
                    return source.read_string(record, failure);
                }, failure);
            }

            /** @brief 03b038a0：24B头分别拥有16B值数组及32B行数组，后者再拥有24B值行。 */
            bool arrays(std::uint64_t header, std::size_t depth, diagnostics::Failure &failure) {
                std::uint64_t first_count, second_count;
                if (!source.value(header, 4, first_count, failure) ||
                    !source.value(header + 4, 4, second_count, failure)) {
                    return false;
                }
                if (!source.read_fields(
                        header + 8, first_count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    return values(rows, first_count, 16, 0, depth, failure);
                }, failure)) {
                    return false;
                }
                return source.read_fields(
                    header + 16, second_count, 32, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < second_count; ++index) {
                        const auto row = rows + index * 32;
                        std::uint64_t count;
                        if (!source.check_cancel(failure) || !source.value(row + 8, 4, count, failure) ||
                            !source.read_fields(row + 16,
                                count,
                                24,
                                7,
                                true,
                                [&](std::uint64_t children, diagnostics::Failure &failure) {
                            return values(children, count, 24, 8, depth, failure);
                        },
                                failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            bool value(
                std::uint64_t tag_address, std::uint64_t slot, std::size_t depth, diagnostics::Failure &failure) {
                if (!source.check_cancel(failure)) {
                    return false;
                }
                if (depth >= 256) {
                    failure = {"invalid_fastfile", "FF24 script object exceeds the original nesting limit"};
                    return false;
                }
                std::uint64_t tag;
                if (!source.value(tag_address, 1, tag, failure)) {
                    return false;
                }
                switch (tag) {
                case 3:
                    // 03b26430仅在read_mode=true时取4B；本值已在父16B行内。
                    return true;
                case 4:
                case 5:
                    return source.read_fields(
                        slot, 1, 16, 7, false, [&](std::uint64_t record, diagnostics::Failure &failure) {
                        return source.read_string(record, failure);
                    }, failure);
                case 6:
                case 7:
                    return source.read_fields(
                        slot, 1, 32, 7, true, [&](std::uint64_t record, diagnostics::Failure &failure) {
                        return object(record, depth + 1, failure);
                    }, failure);
                case 8:
                    return source.read_fields(
                        slot, 1, 24, 7, true, [&](std::uint64_t record, diagnostics::Failure &failure) {
                        return arrays(record, depth + 1, failure);
                    }, failure);
                case 9:
                case 10:
                    return source.read_fields(
                        slot, 1, tag == 9 ? 24 : 16, 7, true, [&](std::uint64_t record, diagnostics::Failure &failure) {
                        return text_record(record, failure);
                    }, failure);
                default:
                    // 03b036b0：其余分支的4B/8B值已包含在父16B行，无追加载荷。
                    return true;
                }
            }

            SourceState &source;
        };
    }

    bool read_script_bundle(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return read_script_object(source, header + 16, failure);
    }

    bool read_script_object(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        BundleReader reader(source);
        return reader.object(header, 0, failure);
    }
}
