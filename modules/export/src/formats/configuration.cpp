#include "../source_exporter.hpp"
#include "../generic.hpp"
#include "../codec.hpp"
#include "../options/common.hpp"
#include <qcodex/asset/data.hpp>
#include <qcodex/asset/script_graph.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <unordered_set>
#include <format>

namespace qcodex::exporting::detail {
    /// @brief 简洁模式仅在键唯一且值已解释时移除标签。默认保留原始属性顺序。
    struct BundleOptions {
        bool pretty = true, typed = true;
        std::string representation = "auto";
        bool values(SettingsValue &out, diagnostics::Failure &) const {
            out = SettingsValue{{"pretty", pretty}, {"typed", typed}, {"representation", representation}};
            return true;
        }
    };
    template<> struct OptionTraits<BundleOptions> {
        static SettingsSchema schema(std::string_view format) {
            auto result = OptionTraits<StructuredConfiguration>::schema(format);
            result.fields.push_back(field(
                "typed", localization::message("message.configuration.script_tags"), "JSON", FieldType::boolean, true));
            result.fields.push_back(choices("representation",
                "ScriptBundle representation",
                "JSON",
                {{"auto", "Automatic"}, {"tree", "Tree"}, {"graph", "Graph"}},
                "auto"));
            return result;
        }
        static bool parse(const SettingsValue &input,
            std::uint32_t version,
            std::string_view format,
            Options &out,
            diagnostics::Failure &failure) {
            SettingsValue values;
            if (!option_values(schema(format), input, version, values, failure)) {
                return false;
            }
            out = owned_options(BundleOptions{values["pretty"].get<bool>(),
                                    values["typed"].get<bool>(),
                                    values["representation"].get<std::string>()},
                schema(format));
            return true;
        }
        static bool validate(const BundleOptions &, const asset::AssetRef &, std::string_view, diagnostics::Failure &) {
            return true;
        }
    };
    namespace {
        using V = asset::DataValue;
        using Table = std::shared_ptr<const asset::DataTable>;
        using Json = SettingsValue;
        /// @brief 冻结引用重读所得的完整配置正文，直到事务发布前都核验同一来源。
        struct ConfigurationSource {
            static constexpr std::string_view contract = "qcodex.native";
            std::shared_ptr<const asset::SourceRecord> record;
            const V *body = nullptr;
            std::vector<localization::Text> warnings;
            bool verify(diagnostics::Failure &failure) const {
                if (!record || !record->lease || (!body && !record->script_graph)) {
                    failure = invalid("Configuration export requires a source lease and a complete body");
                    return false;
                }
                return record->lease->verify(failure);
            }
            bool inputs(std::string &output, diagnostics::Failure &failure) const {
                wire::Reference ref;
                std::vector<wire::Component> components;
                return reference_record(record->asset, ref, failure) &&
                    component_records(record->components, components, failure) &&
                    encode_json_record(glz::arr{glz::obj{"asset",
                                           ref,
                                           "input_sha256",
                                           record->input_sha256,
                                           "adapter_revision",
                                           record->adapter_revision,
                                           "reader_revision",
                                           record->reader_revision,
                                           "components",
                                           components}},
                        output,
                        failure);
            }
        };

        bool prepare_record(const PrepareRequest &input,
            ConfigurationSource &out,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &source = input.source;
            auto &cached = input.inputs.configuration;
            input.inputs.record(bool(cached));
            if (!cached) {
                std::shared_ptr<const asset::SourceRecord> record;
                if (!source.catalog.record_shared(source.installation,
                        source.ref,
                        record,
                        failure,
                        stop,
                        asset::RecordProjection::data,
                        &input.inputs.batch)) {
                    return false;
                }
                cached = std::move(record);
            }
            out.record = cached;
            const auto &record = *out.record;
            if (record.data_failure) {
                failure = *record.data_failure;
                return false;
            }
            return true;
        }
        bool prepare_configuration(const PrepareRequest &input,
            bool table,
            ConfigurationSource &out,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (!prepare_record(input, out, failure, stop)) {
                return false;
            }
            const auto &record = *out.record;
            if (!table && record.script_graph && !record.script_graph->nodes.empty()) {
                return out.verify(failure);
            }
            const auto *fields = record.data ? std::get_if<V::Object>(&record.data->value) : nullptr;
            if (!fields || !record.configuration_field || *record.configuration_field >= fields->size()) {
                failure = invalid("The source did not provide configuration data");
                return false;
            }
            out.body = &(*fields)[*record.configuration_field].data;
            if (table ? !std::holds_alternative<Table>(out.body->value)
                      : !std::holds_alternative<V::Array>(out.body->value)) {
                failure = invalid("Unexpected configuration body");
                return false;
            }
            return out.verify(failure);
        }

        std::string hex_word(std::uint64_t word) {
            return std::format("0x{:016x}", word);
        }
        bool cancelled(std::stop_token stop, diagnostics::Failure &failure) {
            if (!stop.stop_requested()) {
                return false;
            }
            failure = diagnostics::cancellation_failure();
            return true;
        }

        /// @brief 对原始键不做名称替换，重复键及无键值保留为有序条目。
        struct JsonWriter {
            bool typed;
            diagnostics::Failure &failure;
            std::stop_token stop;
            std::size_t byte_strings = 0;
            const asset::ScriptGraph *graph = nullptr;
            std::size_t remaining = 2000000;
            bool scalar(const auto &value, Json &out) {
                if (std::holds_alternative<std::monostate>(value.value)) {
                    out = nullptr;
                } else if (auto boolean = std::get_if<bool>(&value.value)) {
                    out = *boolean;
                } else if (auto integer = std::get_if<std::int64_t>(&value.value)) {
                    if (*integer > 9007199254740991LL || *integer < -9007199254740991LL) {
                        out = std::to_string(*integer);
                    } else {
                        out = *integer;
                    }
                } else if (auto number = std::get_if<std::uint64_t>(&value.value)) {
                    out = *number;
                } else if (auto real = std::get_if<double>(&value.value)) {
                    out = *real;
                } else if (auto text_value = std::get_if<std::string>(&value.value)) {
                    if (io::valid_utf8(*text_value)) {
                        out = *text_value;
                    } else {
                        ++byte_strings;
                        out = Json::object_t{};
                        out["rawBytesHex"] = byte_hex(*text_value);
                    }
                } else if (auto symbol = std::get_if<asset::DataSymbol>(&value.value)) {
                    out = hex_word(symbol->number);
                } else {
                    failure = invalid("Unsupported configuration value");
                    return false;
                }
                return true;
            }
            template<class T> bool write(const T &v, Json &out, bool dictionary = false) {
                if (cancelled(stop, failure)) {
                    return false;
                }
                if (!remaining) {
                    failure = {"resource_limit", "ScriptBundle tree expansion exceeds the output budget"};
                    return false;
                }
                --remaining;
                if constexpr (std::same_as<T, asset::ScriptValue>) {
                    if (const auto *ref = std::get_if<asset::ScriptReference>(&v.value)) {
                        if (!graph || ref->index >= graph->nodes.size()) {
                            failure = invalid("Missing ScriptBundle node");
                            return false;
                        }
                        const auto &node = graph->nodes[ref->index];
                        return write(node, out, std::holds_alternative<typename T::Array>(node.value));
                    }
                }
                if (const auto *fields = std::get_if<typename T::Object>(&v.value)) {
                    out = Json::object_t{};
                    for (const auto &field : *fields) {
                        if (!write(field.data,
                                out[std::string(field.name)],
                                field.name == "value" && std::holds_alternative<typename T::Array>(field.data.value))) {
                            return false;
                        }
                    }
                    return true;
                }
                if (const auto *items = std::get_if<typename T::Array>(&v.value)) {
                    if (!typed && dictionary) {
                        std::unordered_set<std::uint64_t> seen;
                        bool simple = true;
                        for (const auto &item : *items) {
                            const auto *entry = std::get_if<typename T::Object>(&item.value);
                            if (!entry || entry->empty() || entry->front().name != "key" ||
                                entry->back().name != "value" ||
                                !seen.insert(std::get<asset::DataSymbol>(entry->front().data.value).number).second) {
                                simple = false;
                                break;
                            }
                        }
                        if (simple) {
                            out = Json::object_t{};
                            for (const auto &item : *items) {
                                const auto &entry = std::get<typename T::Object>(item.value);
                                const auto key = std::get<asset::DataSymbol>(entry.front().data.value).number;
                                auto &property = out[hex_word(key)];
                                const bool unknown = std::ranges::any_of(entry, [](const auto &field) {
                                    const auto *name = std::get_if<std::string>(&field.data.value);
                                    return field.name == "type" && name && *name == "unknown";
                                });
                                if (!write(unknown ? item : entry.back().data, property, !unknown)) {
                                    return false;
                                }
                            }
                            return true;
                        }
                    }
                    Json::array_t result;
                    result.reserve(items->size());
                    for (const auto &item : *items) {
                        if (!write(item, result.emplace_back())) {
                            return false;
                        }
                    }
                    out = std::move(result);
                    return true;
                }
                return scalar(v, out);
            }
            bool table(const asset::DataTable &data, Json &out) {
                if (!data.storage || data.storage->columns.size() != data.columns.size()) {
                    failure = invalid("StringTable dictionary metadata is missing");
                    return false;
                }
                out["rowCount"] = std::uint64_t(data.rows);
                out["columnCount"] = std::uint64_t(data.columns.size());
                Json::array_t auxiliary, columns;
                for (auto word : data.storage->auxiliary) {
                    auxiliary.emplace_back(hex_word(word));
                }
                out["auxiliary"] = std::move(auxiliary);
                for (std::size_t i = 0; i < data.columns.size(); ++i) {
                    auto &item = columns.emplace_back(Json::object_t{});
                    const auto &storage = data.storage->columns[i];
                    item["tag"] = std::uint64_t(storage.tag);
                    item["encoding"] = storage.encoding;
                    for (std::size_t index = 0; index < 3; ++index) {
                        const auto &source = storage.indices[index];
                        auto &field = item[std::format("indices_{}", index)];
                        if (!source) {
                            field = nullptr;
                            continue;
                        }
                        Json::array_t indices;
                        indices.reserve(source->size());
                        for (auto n : *source) {
                            indices.emplace_back(std::uint64_t(n));
                        }
                        field = std::move(indices);
                    }
                    Json::array_t values;
                    for (const auto &value : data.columns[i].values) {
                        if (cancelled(stop, failure) || !scalar(value, values.emplace_back())) {
                            return false;
                        }
                    }
                    item["values"] = std::move(values);
                }
                out["columns"] = std::move(columns);
                return true;
            }
        };

        /// @brief 只顺序写出节点定义，引用按编号写出，不递归解引用。临时文件仍由原事务发布。
        struct GraphStream {
            JsonWriter &writer;
            NewFile &file;
            std::string buffer, scalar;
            std::uint64_t written = 0;

            bool flush() {
                if (cancelled(writer.stop, writer.failure)) {
                    return false;
                }
                written += buffer.size();
                if (written > 4ull * 1024 * 1024 * 1024) {
                    writer.failure = {"resource_limit", "ScriptBundle graph exceeds the file size budget"};
                    return false;
                }
                if (!file.write(buffer, writer.failure)) {
                    return false;
                }
                buffer.clear();
                return true;
            }
            bool write(const asset::ScriptValue &v) {
                using S = asset::ScriptValue;
                if (buffer.size() >= 65536 && !flush()) {
                    return false;
                }
                if (const auto *ref = std::get_if<asset::ScriptReference>(&v.value)) {
                    if (ref->index >= writer.graph->nodes.size()) {
                        writer.failure = invalid("Missing ScriptBundle graph reference");
                        return false;
                    }
                    buffer += std::format("{{\"$ref\":\"n{}\"}}", ref->index);
                } else if (const auto *fields = std::get_if<S::Object>(&v.value)) {
                    buffer += '{';
                    for (const auto &field : *fields) {
                        if (&field != &fields->front()) {
                            buffer += ',';
                        }
                        // 字段名来自静态格式合同，原始名称只通过标量编码器写出。
                        buffer += '"';
                        buffer += field.name;
                        buffer += "\":";
                        if (!write(field.data)) {
                            return false;
                        }
                    }
                    buffer += '}';
                } else if (const auto *array = std::get_if<S::Array>(&v.value)) {
                    buffer += '[';
                    for (const auto &item : *array) {
                        if (&item != &array->front()) {
                            buffer += ',';
                        }
                        if (!write(item)) {
                            return false;
                        }
                    }
                    buffer += ']';
                } else {
                    Json value;
                    if (!writer.scalar(v, value) || !encode_json_record(value, scalar, writer.failure)) {
                        return false;
                    }
                    buffer += scalar;
                }
                return true;
            }
        };

        bool graph_file(ConfigurationSource &source, Transaction &transaction, JsonWriter &writer, bool pretty) {
            const auto &graph = *writer.graph;
            auto &failure = writer.failure;
            std::filesystem::path path, staged;
            std::unique_ptr<NewFile> file;
            if (!transaction.primary("json", path, failure) || !transaction.reserve(path, staged, failure) ||
                !NewFile::open(std::move(staged), file, failure)) {
                return false;
            }
            GraphStream stream{writer, *file};
            Json header = Json::object_t{};
            header["schema"] = "qcodex.scriptbundle.graph/1";
            header["assetKey"] = source.record->record.logical_key;
            header["type"] = source.record->record.type_name;
            header["format"] = source.record->format;
            header["root"] = Json{{"$ref", "n0"}};
            header["nodeCount"] = std::uint64_t(graph.nodes.size());
            header["edgeCount"] = std::uint64_t(graph.edges);
            header["sharedReferences"] = std::uint64_t(graph.shared);
            header["backEdges"] = std::uint64_t(graph.cycles);
            header["elementCount"] = std::uint64_t(graph.elements);
            header["maxDepth"] = std::uint64_t(graph.depth);
            if (!encode_json_record(header, stream.buffer, failure)) {
                return false;
            }
            stream.buffer.pop_back();
            stream.buffer += ",\"nodes\":{";
            for (std::size_t i = 0; i < graph.nodes.size(); ++i) {
                if (i) {
                    stream.buffer += ',';
                }
                if (pretty) {
                    stream.buffer += "\n  ";
                }
                stream.buffer += std::format("\"n{}\":", i);
                if (!stream.write(graph.nodes[i])) {
                    return false;
                }
            }
            if (writer.byte_strings) {
                source.warnings.emplace_back(
                    std::format("invalid_utf8: {} strings retained as rawBytesHex", writer.byte_strings));
            }
            stream.buffer += "},\"partial\":";
            stream.buffer += (source.record->data_partial || writer.byte_strings) ? "true}" : "false}";
            return stream.flush() && file->sync(failure) && file->close(failure) &&
                transaction.record(path, "primary", failure);
        }

        bool json_file(ConfigurationSource &source,
            bool pretty,
            bool typed,
            Transaction &transaction,
            diagnostics::Failure &failure,
            std::stop_token stop,
            std::string_view representation = "auto") {
            JsonWriter writer{typed, failure, stop};
            writer.graph = source.record->script_graph.get();
            if (writer.graph) {
                const auto &graph = *writer.graph;
                if (representation == "graph" ||
                    (representation == "auto" && (graph.elements > 100000 || graph.shared))) {
                    return graph_file(source, transaction, writer, pretty);
                }
                if (graph.cycles || graph.elements > 1000000) {
                    failure = {"resource_limit", "ScriptBundle cannot be expanded safely in tree mode"};
                    return false;
                }
            } else if (representation == "graph") {
                failure = {"unsupported_layout", "The source does not supply ScriptBundle node identities"};
                return false;
            }
            Json document = Json::object_t{};
            if (typed) {
                document["assetKey"] = source.record->record.logical_key;
                document["type"] = source.record->record.type_name;
                document["format"] = source.record->format;
                document["partial"] = source.record->data_partial;
            }
            if (writer.graph) {
                if (!writer.write(writer.graph->nodes.front(), typed ? document["entries"] : document, true)) {
                    return false;
                }
            } else if (auto table = std::get_if<Table>(&source.body->value)) {
                if (!writer.table(**table, document)) {
                    return false;
                }
            } else {
                if (!writer.write(*source.body, typed ? document["entries"] : document, true)) {
                    return false;
                }
            }
            std::filesystem::path path;
            std::string text;
            if (writer.byte_strings) {
                if (typed) {
                    document["partial"] = true;
                }
                source.warnings.emplace_back(
                    std::format("invalid_utf8: {} strings retained as rawBytesHex", writer.byte_strings));
            }
            return transaction.primary("json", path, failure) && encode_json_record(document, text, failure) &&
                encode_json(transaction, path, "primary", std::move(text), pretty, failure, stop);
        }

        void csv_text(std::string &text, std::string_view cell) {
            if (!cell.empty() && cell.find_first_of(",\"\r\n") == std::string_view::npos) {
                text += cell;
                return;
            }
            text += '"';
            for (auto ch : cell) {
                if (ch == '"') {
                    text += '"';
                }
                text += ch;
            }
            text += '"';
        }
        bool csv_file(ConfigurationSource &source,
            const NativeConfiguration &,
            Transaction &transaction,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &table = *std::get<Table>(source.body->value);
            if (table.storage) {
                for (std::size_t i = 0; i < table.storage->columns.size(); ++i) {
                    const auto &column = table.storage->columns[i];
                    if (column.encoding == "unknown") {
                        failure = {"unsupported_layout",
                            std::format(
                                "StringTable column {} has unknown tag {}. Use dictionary JSON.", i, column.tag)};
                        return false;
                    }
                }
            }
            if (!table.storage || source.record->data_partial) {
                failure =
                    invalid("StringTable contains an unsupported column. Use dictionary JSON for its raw values.");
                return false;
            }
            std::string text;
            std::size_t byte_strings = 0;
            for (std::size_t r = 0; r < table.rows; ++r) {
                if (cancelled(stop, failure)) {
                    return false;
                }
                for (std::size_t c = 0; c < table.columns.size(); ++c) {
                    if (c) {
                        text += ',';
                    }
                    auto *cell = table.cell(r, c);
                    if (!cell) {
                        failure = invalid("Missing StringTable cell");
                        return false;
                    }
                    const auto &value = cell->value;
                    if (auto text_value = std::get_if<std::string>(&value)) {
                        if (!io::valid_utf8(*text_value)) {
                            ++byte_strings;
                            csv_text(text, "@bytes:" + byte_hex(*text_value));
                        } else if (text_value->starts_with("@bytes:") || text_value->starts_with("@text:")) {
                            csv_text(text, "@text:" + *text_value);
                        } else {
                            csv_text(text, *text_value);
                        }
                    } else if (auto integer = std::get_if<std::int64_t>(&value)) {
                        text += std::to_string(*integer);
                    } else if (auto real = std::get_if<double>(&value)) {
                        text += std::format("{}", static_cast<float>(*real));
                    } else if (auto boolean = std::get_if<bool>(&value)) {
                        text += *boolean ? "true" : "false";
                    } else if (auto symbol = std::get_if<asset::DataSymbol>(&value)) {
                        text += hex_word(symbol->number);
                    } else if (!std::holds_alternative<std::monostate>(value)) {
                        failure = invalid("Unsupported StringTable cell");
                        return false;
                    }
                }
                text += "\r\n";
            }
            std::filesystem::path path;
            if (byte_strings) {
                source.warnings.emplace_back(
                    std::format("invalid_utf8: {} cells retained as @bytes:hex", byte_strings));
            }
            return transaction.primary("csv", path, failure) &&
                encode_text(transaction, path, "primary", std::move(text), failure, stop);
        }
    }

    void register_configuration(std::vector<ExportFactory> &factories) {
        const auto file = [](const PrepareRequest &input,
                              const NativeConfiguration &,
                              ConfigurationSource &out,
                              diagnostics::Failure &failure,
                              std::stop_token stop) {
            if (!prepare_record(input, out, failure, stop)) {
                return false;
            }
            if (!out.record->decoded_file || !out.record->data) {
                failure = invalid("Source has no decoded file");
                return false;
            }
            if (out.record->data_partial) {
                out.warnings.emplace_back(
                    "partial_structure: logical bytes preserved, inner file layout not fully decoded");
            }
            out.body = out.record->data.get();
            return out.verify(failure);
        };
        factories.push_back(source_factory<NativeConfiguration, ConfigurationSource>(
            {"builtin.file.decoded", "Decoded file", "qcodex.native", "bin"},
            file,
            [](ConfigurationSource &source,
                const NativeConfiguration &,
                Transaction &tx,
                diagnostics::Failure &failure,
                std::stop_token stop) {
            const auto &decoded = source.record->decoded_file;
            std::filesystem::path path;
            return tx.primary(decoded->extension, path, failure) &&
                encode_binary(tx,
                    path,
                    "primary",
                    {std::shared_ptr<const std::vector<std::uint8_t>>(decoded, &decoded->bytes),
                        0,
                        decoded->bytes.size()},
                    "null",
                    failure,
                    stop);
        }));
        factories.push_back(source_factory<NativeConfiguration, ConfigurationSource>(
            {"builtin.file.listing", "Lua instructions / GSC link map", "qcodex.native", "txt"},
            file,
            [](ConfigurationSource &source,
                const NativeConfiguration &,
                Transaction &tx,
                diagnostics::Failure &failure,
                std::stop_token stop) {
            const auto &decoded = *source.record->decoded_file;
            if (decoded.listing.empty()) {
                failure = {"unsupported_layout", "No verified listing for this payload"};
                return false;
            }
            std::filesystem::path path;
            return tx.primary(decoded.extension == "luac" ? "luasm" : "gscmap", path, failure) &&
                encode_text(tx, path, "primary", decoded.listing, failure, stop);
        }));
        factories.push_back(source_factory<NativeConfiguration, ConfigurationSource>(
            {"builtin.file.json", "File structure JSON", "qcodex.native", "json"},
            file,
            [](ConfigurationSource &source,
                const NativeConfiguration &,
                Transaction &tx,
                diagnostics::Failure &failure,
                std::stop_token stop) {
            JsonWriter writer{true, failure, stop};
            Json document;
            std::string text;
            std::filesystem::path path;
            return writer.write(*source.body, document) && tx.primary("json", path, failure) &&
                encode_json_record(document, text, failure) &&
                encode_json(tx, path, "primary", std::move(text), true, failure, stop);
        }));
        const auto table = [](const PrepareRequest &request,
                               const auto &,
                               ConfigurationSource &out,
                               diagnostics::Failure &failure,
                               std::stop_token stop) {
            return prepare_configuration(request, true, out, failure, stop);
        };
        factories.push_back(source_factory<NativeConfiguration, ConfigurationSource>(
            {"builtin.stringtable.csv", "StringTable CSV", "qcodex.native", "csv"}, table, csv_file));
        factories.push_back(source_factory<StructuredConfiguration, ConfigurationSource>(
            {"builtin.stringtable.json", "StringTable JSON", "qcodex.native", "json"},
            table,
            [](ConfigurationSource &source,
                const StructuredConfiguration &options,
                Transaction &tx,
                diagnostics::Failure &failure,
                std::stop_token stop) {
            return json_file(source, options.pretty, true, tx, failure, stop);
        }));
        factories.push_back(source_factory<BundleOptions, ConfigurationSource>(
            {"builtin.scriptbundle.json", "ScriptBundle JSON", "qcodex.native", "json"},
            [](const PrepareRequest &request,
                const BundleOptions &,
                ConfigurationSource &out,
                diagnostics::Failure &failure,
                std::stop_token stop) {
            return prepare_configuration(request, false, out, failure, stop);
        },
            [](ConfigurationSource &source,
                const BundleOptions &options,
                Transaction &tx,
                diagnostics::Failure &failure,
                std::stop_token stop) {
            return json_file(source, options.pretty, options.typed, tx, failure, stop, options.representation);
        }));
    }
}
