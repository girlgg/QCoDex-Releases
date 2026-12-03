#include "model_cloth.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <format>

namespace qcodex::asset_readers::ff24::native::model_cloth {
    namespace {
        bool invalid(diagnostics::Failure &failure, std::string message) {
            failure = {"invalid_content", std::move(message)};
            return false;
        }
        class ClothRelations {
        public:
            ClothRelations(SourceDocument &document, diagnostics::Failure &failure, std::stop_token stop)
                : document(document), failure(failure), stop(stop) {}

            bool cloth_relations() {
                for (std::size_t id = 1; id < document.items.size(); ++id) {
                    const auto &item = document.items[id];
                    if (document.types[item.type].name != "hclClothData") {
                        continue;
                    }
                    for (std::uint32_t index = 0; index < item.count; ++index) {
                        if (!check_stop()) {
                            return false;
                        }
                        SourceCloth cloth;
                        cloth.item = std::uint32_t(id);
                        cloth.index = index;
                        std::vector<std::uint32_t> states;
                        if (!pointer_array(std::uint32_t(id), index, "simClothDatas", cloth.simulations) ||
                            !pointer_array(std::uint32_t(id), index, "bufferDefinitions", cloth.buffers) ||
                            !pointer_array(std::uint32_t(id), index, "transformSetDefinitions", cloth.transform_sets) ||
                            !pointer_array(std::uint32_t(id), index, "operators", cloth.operators) ||
                            !pointer_array(std::uint32_t(id), index, "clothStateDatas", states) ||
                            !pointer_array(std::uint32_t(id), index, "stateTransitions", cloth.transitions) ||
                            !pointer_array(std::uint32_t(id), index, "actions", cloth.actions)) {
                            return false;
                        }
                        for (const auto state : states) {
                            if (!state || document.types[document.items[state].type].name != "hclClothState" ||
                                document.items[state].count != 1) {
                                return invalid(
                                    failure, "FF24 cloth state list does not reference individual source states");
                            }
                            SourceState prepared;
                            if (!state_operators(state, std::uint32_t(cloth.operators.size()), prepared)) {
                                return false;
                            }
                            cloth.states.push_back(std::move(prepared));
                        }
                        document.cloths.push_back(std::move(cloth));
                    }
                }
                return true;
            }

        private:
            bool check_stop() {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                return true;
            }

            bool array_item(std::uint32_t owner, std::uint32_t index, std::string_view name, std::uint32_t &target) {
                ByteSpan bytes;
                std::uint32_t type;
                if (!tag0::member(document, owner, index, name, bytes, type, failure)) {
                    return false;
                }
                const auto format = tag0::type_format(document, type);
                if (!format || (*format & 31) != 8 || (*format >> 8) || bytes.size() != 16) {
                    return invalid(
                        failure, std::format("FF24 cloth required member {} is not its source dynamic array", name));
                }
                return tag0::referenced_item(
                    document, std::uint32_t(bytes.data() - document.data.data()), target, failure);
            }
            bool pointer_array(
                std::uint32_t owner, std::uint32_t index, std::string_view name, std::vector<std::uint32_t> &output) {
                std::uint32_t target;
                if (!array_item(owner, index, name, target)) {
                    return false;
                }
                if (!target) {
                    return true;
                }
                const auto &item = document.items[target];
                const auto format = tag0::type_format(document, item.type);
                const auto extent = tag0::type_extent(document, item.type);
                if (!format || (*format & 31) != 6 || extent != 8) {
                    return invalid(
                        failure, std::format("FF24 cloth {} source elements are not pointer references", name));
                }
                for (std::uint32_t item_index = 0; item_index < item.count; ++item_index) {
                    std::uint32_t source;
                    if (!tag0::referenced_item(document, item.offset + item_index * 8, source, failure)) {
                        return false;
                    }
                    output.push_back(source);
                }
                return true;
            }
            bool state_operators(std::uint32_t state, std::uint32_t operator_count, SourceState &output) {
                std::uint32_t target;
                if (!array_item(state, 0, "operators", target)) {
                    return false;
                }
                output.item = state;
                if (!target) {
                    return true;
                }
                const auto &item = document.items[target];
                const auto format = tag0::type_format(document, item.type);
                const auto extent = tag0::type_extent(document, item.type);
                if (!format || (*format & 31) != 4 || extent != 4) {
                    return invalid(failure, "FF24 cloth state operator source is not its integer array");
                }
                for (std::uint32_t index = 0; index < item.count; ++index) {
                    std::uint32_t operation;
                    if (!u32(document.data, std::size_t(item.offset) + std::size_t(index) * 4, operation, failure)) {
                        return false;
                    }
                    if (operation >= operator_count) {
                        return invalid(
                            failure, "FF24 cloth state operation exceeds the original ClothData operator list");
                    }
                    output.operators.push_back(operation);
                }
                return true;
            }
            SourceDocument &document;
            diagnostics::Failure &failure;
            std::stop_token stop;
        };
    }
    bool read_source(ByteSpan blob, SourceDocument &output, diagnostics::Failure &failure, std::stop_token stop) {
        SourceDocument document;
        if (!tag0::read_source(blob, tag0::Profile::cloth, document, failure, stop)) {
            return false;
        }
        ClothRelations relations(document, failure, stop);
        if (!relations.cloth_relations()) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        output = std::move(document);
        return true;
    }
}
