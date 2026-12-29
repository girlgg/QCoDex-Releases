#include "source_visibility.hpp"
#include "patch.hpp"
#include "package.hpp"
#include "../model_record.hpp"
#include "../read_progress.hpp"
#include <set>
#include "zone/zone.hpp"
#include "../../catalog/occurrence.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/fields.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <bit>
#include <format>
#include <utility>
#include <unordered_map>
#include <unordered_set>
#include <windows.h>

namespace qcodex::asset_readers::ff25::native::fastfile {
    namespace {
        constexpr std::array<std::string_view, 4> first_prefixes = {"ww", "jp", "sa", ""};
        /** @brief 追踪已核验候选的原顺序、路径及来源修订；仅记录摘要。 */
        void trace_visible_sources(std::span<const std::shared_ptr<const RangedSource>> sources) {
            if (!measurement::detail::recording.load(std::memory_order_relaxed)) {
                return;
            }
            io::FieldWriter identity;
            identity.number(sources.size());
            diagnostics::Failure ignored;
            for (const auto &entry : sources) {
                const auto &receipt = entry->input.receipt;
                std::string path;
                if (!io::encode_path(io::path_key(receipt.path), path, ignored)) {
                    return;
                }
                identity.text(path);
                identity.text(receipt.input_sha256);
                identity.optional(receipt.observation_key);
            }
            std::string digest;
            if (crypto::sha256(std::as_bytes(std::span(identity.bytes)), digest, ignored)) {
                const auto message = std::format("Ff25::VisibilitySources count={} digest={}", sources.size(), digest);
                TracyMessage(message.data(), message.size());
            }
        }
        // SP 8B03A80→B7A92F0、MP 87E41A0→B067F40：独立核验24项×40B原表+8，越界回eng。
        constexpr std::array<std::string_view, 24> second_prefixes = {"eng",
            "ens",
            "fra",
            "deu",
            "ita",
            "spa",
            "ruf",
            "rup",
            "pof",
            "pop",
            "kof",
            "kop",
            "jpf",
            "jpp",
            "sch",
            "tch",
            "chs",
            "ara",
            "cze",
            "sna",
            "por",
            "tha",
            "tur",
            "scp"};

        /** @brief 按当前CPU实际ffotd/ffotd_tu4_*生成文法识别关联输入，不用名称前缀给定义排序。 */
        bool ffotd_name(std::string logical) {
            std::ranges::transform(logical, logical.begin(), [](unsigned char c) {
                return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
            });
            const auto family = [](std::string_view value) {
                return value == "ffotd" || value.starts_with("ffotd_tu4_");
            };
            if (family(logical)) {
                return true;
            }
            const auto prefixed = [&](std::string_view prefix) {
                const auto head = std::string(prefix) + "_";
                return logical.starts_with(head) && family(std::string_view(logical).substr(head.size()));
            };
            return std::ranges::any_of(first_prefixes, prefixed) || std::ranges::any_of(second_prefixes, prefixed);
        }

        /** @brief 只枚举原生ffotd生成域的FF/FP/FC成员；完整成员快照用于排除新出现的前序来源。 */
        bool ffotd_members(const std::filesystem::path &directory,
            std::set<std::filesystem::path> &output,
            diagnostics::Failure &failure) {
            std::error_code error;
            std::filesystem::directory_iterator at(directory, error), end;
            if (error) {
                failure = {"dependency_visibility_unavailable",
                    "Cannot enumerate native FFOTD request membership: " + error.message()};
                return false;
            }
            std::set<std::filesystem::path> result;
            for (; at != end; at.increment(error)) {
                if (error) {
                    failure = {"dependency_visibility_unavailable",
                        "Cannot enumerate native FFOTD request membership: " + error.message()};
                    return false;
                }
                const auto &path = at->path();
                if (!io::filename_equals(path.extension(), L".ff") && !io::filename_equals(path.extension(), L".fp") &&
                    !io::filename_equals(path.extension(), L".fc")) {
                    continue;
                }
                std::string logical;
                if (!io::encode_path(path.stem(), logical, failure)) {
                    return false;
                }
                if (ffotd_name(std::move(logical))) {
                    result.insert(io::path_key(path));
                }
            }
            if (error) {
                failure = {"dependency_visibility_unavailable",
                    "Cannot complete native FFOTD request membership: " + error.message()};
                return false;
            }
            output = std::move(result);
            return true;
        }

        /** @brief 固定未知启用配置下仍可能进入原生ffotd请求的实际目录成员，不假定其默认关闭。 */
        class FfotdMembership final : public asset::ISourceLease {
        public:
            std::filesystem::path directory;
            std::set<std::filesystem::path> members;
            bool relation_inputs(asset::RelationInputs &inputs) const override {
            inputs.directories.insert(directory);
            return true;
        }
        bool verify(diagnostics::Failure &failure) const override {
                std::set<std::filesystem::path> current;
                if (!ffotd_members(directory, current, failure)) {
                    return false;
                }
                if (current != members) {
                    failure = {"source_changed", "Native FFOTD request membership changed"};
                    return false;
                }
                return true;
            }
        };

        /// @brief 用 Windows 文件名的序数比较匹配长名称和 8.3 别名。
        struct FilenameLess {
            bool operator()(const std::wstring &left, const std::wstring &right) const {
                return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
            }
        };

        /** @brief 单次枚举用于批量判定普通文件名缺席；已存在或无法确认的路径仍按原方式核对。 */
        class DirectoryNames final {
        public:
            explicit DirectoryNames(const std::filesystem::path &directory) : directory(directory) {
                QCODEX_MEASURE_SCOPE(Ff25::EnumerateVisibilityDirectory);
                WIN32_FIND_DATAW entry{};
                const auto pattern = directory / L"*";
                const auto search = FindFirstFileW(pattern.c_str(), &entry);
                if (search == INVALID_HANDLE_VALUE) {
                    return;
                }
                const FindHandle handle{search};
                do {
                    names.emplace(entry.cFileName);
                    if (entry.cAlternateFileName[0]) {
                        names.emplace(entry.cAlternateFileName);
                    }
                } while (FindNextFileW(search, &entry));
                complete = GetLastError() == ERROR_NO_MORE_FILES;
            }

            bool exists(const std::filesystem::path &path, bool &present, diagnostics::Failure &failure) const {
                const auto filename = path.filename();
                if (complete && ordinary_child(directory, path, filename.native()) &&
                    !names.contains(filename.native())) {
                    present = false;
                    return true;
                }
                std::filesystem::file_status status;
                if (!io::query_status(path, status, failure)) {
                    return false;
                }
                present = std::filesystem::exists(status);
                return true;
            }

            /// @brief 枚举完整时借用长名称和实际登记的别名，不承诺文件属性或内容仍有效。
            const std::set<std::wstring, FilenameLess> *entries() const {
                return complete ? &names : nullptr;
            }

            /// @brief 只为直接 ASCII 主名排除整个后缀组。长名或短名可能匹配时仍走逐文件检查。
            bool excludes(std::string_view stem) const {
                if (!complete || !ordinary_stem(stem)) {
                    return false;
                }
                std::wstring prefix(stem.begin(), stem.end());
                prefix.push_back(L'.');
                const auto it = names.lower_bound(prefix);
                const auto length = static_cast<int>(prefix.size());
                return it == names.end() || it->size() < prefix.size() ||
                    CompareStringOrdinal(it->data(), length, prefix.data(), length, TRUE) != CSTR_EQUAL;
            }

            static bool ordinary_child(
                const std::filesystem::path &directory, const std::filesystem::path &path, std::wstring_view filename) {
                return path.parent_path() == directory && ordinary_name(filename);
            }

        private:
            struct FindHandle {
                HANDLE value;
                ~FindHandle() {
                    FindClose(value);
                }
            };
            static bool ordinary_character(auto ch) {
                return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' ||
                    ch == '-';
            }
            static bool ordinary_stem(auto stem) {
                return stem.size() >= 5 && stem.size() <= MAX_PATH && std::ranges::all_of(stem, [](auto ch) {
                    return ordinary_character(ch);
                });
            }
            static bool ordinary_name(std::wstring_view filename) {
                const auto dot = filename.find(L'.');
                return dot != std::wstring_view::npos && filename.size() - dot == 3 &&
                    ordinary_stem(filename.substr(0, dot)) && ordinary_character(filename[dot + 1]) &&
                    ordinary_character(filename[dot + 2]);
            }

            const std::filesystem::path &directory;
            std::set<std::wstring, FilenameLess> names;
            bool complete = false;
        };

        /// @brief 一次请求内按精确拼写去重。预查关联不代表已经处理过该候选。
        struct RequestObservations {
            struct State {
                bool visited = false;
                std::uint8_t missing = 0;
            };
            static constexpr std::uint8_t association = 1, base = 2, patch = 4;
            using Index = std::unordered_map<std::string, State>;
            Index names;
            /// @brief 借用节点至冻结。插入可重排桶，但不会移动节点。
            std::vector<const Index::value_type *> order;
            std::set<std::wstring> special;
            /// @brief 已记录普通主名的 ASCII 总字节数，用于一次性分配冻结字符区。
            std::size_t bytes = 0;
            std::size_t observed = 0;
            std::size_t visited = 0;
            std::size_t excluded = 0;

            void mark(const std::string &stem, std::uint8_t mask) {
                const auto it = names.try_emplace(stem).first;
                if (!it->second.missing) {
                    order.push_back(&*it);
                    bytes += it->first.size();
                }
                it->second.missing |= mask;
            }
        };

        /** @brief 请求边实际消费的来源和缺席条件。不保留目录借用与构建索引。 */
        class RequestInputs final : public asset::ISourceLease {
        public:
            std::filesystem::path directory;
            std::vector<std::shared_ptr<const asset::ISourceLease>> sources;
            void append_absent(std::filesystem::path path, RequestObservations &seen, std::uint8_t mask) {
                const auto filename = path.filename();
                if (DirectoryNames::ordinary_child(directory, path, filename.native())) {
                    const auto &text = filename.native();
                    std::string narrow;
                    narrow.reserve(text.size() - 3);
                    for (const auto ch : std::wstring_view(text).substr(0, text.size() - 3)) {
                        narrow.push_back(static_cast<char>(ch));
                    }
                    seen.mark(narrow, mask);
                } else if (seen.special.insert(path.native()).second) {
                    other_absent.push_back(std::move(path));
                }
            }

            /// @brief 仅冻结已检查的条件，按主名稳定排序，同组保留首次观察顺序。
            void freeze(RequestObservations &seen) {
                QCODEX_MEASURE_SCOPE(Ff25::FreezeRequestObservations);
                std::size_t count = 0;
                stems.reserve(seen.bytes);
                absent_children.reserve(seen.order.size());
                for (const auto *entry : seen.order) {
                    const auto mask = entry->second.missing;
                    absent_children.push_back({stems.size(), static_cast<std::uint32_t>(entry->first.size()), mask});
                    stems.append(entry->first);
                    count += std::popcount(mask);
                }
                QCODEX_MEASURE_QUEUE(Ff25::VisibilityCandidatesObserved, seen.observed);
                QCODEX_MEASURE_QUEUE(Ff25::DirectoryExcludedStems, seen.excluded);
                QCODEX_MEASURE_QUEUE(Ff25::MissingNames, count);
                QCODEX_MEASURE_QUEUE(Ff25::OtherMissingPaths, other_absent.size());
                QCODEX_MEASURE_QUEUE(Ff25::MissingStems, absent_children.size());
                QCODEX_MEASURE_QUEUE(
                    Ff25::MissingStorageBytes, stems.capacity() + 1 + absent_children.capacity() * sizeof(Child));
                // 排序工作区和构建时的完整去重索引不必同时存活。
                seen = {};
                QCODEX_MEASURE_SCOPE(Ff25::SortMissingNames);
                // 普通主名限 ASCII，按 Windows 序数大写顺序比较，保留原拼写供精确复核。
                const auto upper = [](char ch) {
                    return ch >= 'a' && ch <= 'z' ? ch - 'a' + 'A' : int(ch);
                };
                std::ranges::stable_sort(absent_children, [&](const Child &a, const Child &b) {
                    return std::ranges::lexicographical_compare(stem(a), stem(b), std::less<>{}, upper, upper);
                });
            }

            bool relation_inputs(asset::RelationInputs &inputs) const override {
                inputs.directories.insert(directory);
                inputs.absent.insert(other_absent.begin(), other_absent.end());
                for (const auto &source : sources) {
                    if (!inputs.collect(source)) {
                        return false;
                    }
                }
                return true;
            }
            bool verify(diagnostics::Failure &failure) const override {
                std::unordered_set<const asset::ISourceLease *> verified;
                return verify_visibility_input(*this, verified, failure);
            }
            /// @brief 核验当前请求记录，沿用上层来源租约的本次去重集合。
            bool verify_inputs(
                std::unordered_set<const asset::ISourceLease *> &verified, diagnostics::Failure &failure) const {
                QCODEX_MEASURE_SCOPE(Ff25::VerifyVisibilityInputs);
                QCODEX_MEASURE_QUEUE(Ff25::VisibilityPhysicalInputs, sources.size());
                QCODEX_MEASURE_QUEUE(Ff25::VisibilityAbsentStems, absent_children.size());
                for (const auto &source : sources) {
                    if (!verify_visibility_input(*source, verified, failure)) {
                        return false;
                    }
                }
                for (const auto &path : other_absent) {
                    if (!verify_absent(path, failure)) {
                        return false;
                    }
                }
                const DirectoryNames names(directory);
                const auto *entries = names.entries();
                if (!entries) {
                    for (const auto &child : absent_children) {
                        if (!verify_child(child, child.mask, failure)) {
                            return false;
                        }
                    }
                    return true;
                }
                // 目录项可包含非 ASCII 字符或 8.3 别名，交集仍按 Windows 序数查找。
                std::wstring scratch;
                for (const auto &name : *entries) {
                    if (name.size() < 8 || name[name.size() - 3] != L'.') {
                        continue;
                    }
                    const auto length = static_cast<int>(name.size() - 3);
                    const auto matches = [&](const wchar_t *extension) {
                        return CompareStringOrdinal(name.data() + length, 3, extension, 3, TRUE) == CSTR_EQUAL;
                    };
                    const std::uint8_t mask = matches(L".fc") ? RequestObservations::association
                        : matches(L".ff")                     ? RequestObservations::base
                        : matches(L".fp")                     ? RequestObservations::patch
                                                              : 0;
                    if (!mask) {
                        continue;
                    }
                    const auto compare = [&](const Child &child) {
                        const auto value = stem(child);
                        scratch.assign(value.begin(), value.end());
                        return CompareStringOrdinal(
                            scratch.data(), static_cast<int>(scratch.size()), name.data(), length, TRUE);
                    };
                    auto it = std::ranges::partition_point(absent_children, [&](const Child &child) {
                        return compare(child) == CSTR_LESS_THAN;
                    });
                    for (; it != absent_children.end() && compare(*it) == CSTR_EQUAL; ++it) {
                        if ((it->mask & mask) && !verify_child(*it, mask, failure)) {
                            return false;
                        }
                    }
                }
                return true;
            }

        private:
            /// @brief 主名在连续 ASCII 字符区内的范围及需要保持缺席的后缀集合。
            struct Child {
                std::size_t offset;
                std::uint32_t length;
                std::uint8_t mask;
            };
            std::string_view stem(const Child &child) const {
                return std::string_view(stems).substr(child.offset, child.length);
            }
            bool verify_child(const Child &child, std::uint8_t mask, diagnostics::Failure &failure) const {
                const auto value = stem(child);
                const std::wstring name(value.begin(), value.end());
                return (!(mask & RequestObservations::association) ||
                           verify_absent(directory / (name + L".fc"), failure)) &&
                    (!(mask & RequestObservations::base) || verify_absent(directory / (name + L".ff"), failure)) &&
                    (!(mask & RequestObservations::patch) || verify_absent(directory / (name + L".fp"), failure));
            }
            static bool verify_absent(const std::filesystem::path &path, diagnostics::Failure &failure) {
                std::filesystem::file_status status;
                if (!io::query_status(path, status, failure)) {
                    return false;
                }
                if (std::filesystem::exists(status)) {
                    failure = {"source_changed", "FastFile request metadata association changed"};
                    return false;
                }
                return true;
            }

            std::string stems;
            std::vector<Child> absent_children;
            std::vector<std::filesystem::path> other_absent;
        };

        /** @brief 复用原生 NUL 结尾名称的 LOW63 规则，核验候选文本，不解释显示名称。 */
        bool logical_identity(
            const std::string &text, std::uint64_t &key, diagnostics::Failure &failure, std::stop_token cancel) {
            return zone::name_identity(
                ByteSpan(reinterpret_cast<const std::uint8_t *>(text.data()), text.size() + 1), key, failure, cancel);
        }

        /** @brief 将有效 FF/FP 目录的实际槽绑定到冻结完整引用，避免按同名文件接受替代输入。 */
        bool input_matches(const SourceInput &input, const asset::AssetRef &ref, diagnostics::Failure &failure) {
            catalog_detail::Occurrence occurrence;
            if (!catalog_detail::occurrence(ref, occurrence, failure)) {
                return false;
            }
            const auto &receipt = input.receipt;
            if (occurrence.region || receipt.identity != ref.identity ||
                receipt.adapter_revision != ref.adapter_revision || receipt.reader_revision != ref.reader_revision ||
                receipt.input_sha256 != ref.source_revision ||
                (ref.source_observation && receipt.observation_key != ref.source_observation) ||
                occurrence.ordinal >= input.directory.assets.size()) {
                failure = {"source_changed", "FastFile map owner differs from its frozen occurrence"};
                return false;
            }
            const auto &record = input.directory.assets[occurrence.ordinal];
            if (record.type_hash != occurrence.type || ref.native_key != std::format("0x{:016x}", record.key)) {
                failure = {"source_changed", "FastFile map owner native identity changed"};
                return false;
            }
            return true;
        }

        /** @brief 当前 .fc 读取选择尚未实施；缺席才允许采用有效 FF/FP metadata，并保留缺席租约。 */
        bool no_cache_association(const DirectoryNames &directory,
            const std::filesystem::path &path,
            RequestInputs &inputs,
            RequestObservations &observations,
            diagnostics::Failure &failure) {
            auto associated = path;
            associated.replace_extension(L".fc");
            bool present;
            if (!directory.exists(associated, present, failure)) {
                return false;
            }
            if (present) {
                failure = {"dependency_visibility_unavailable",
                    "FastFile request metadata uses an unsupported .fc association"};
                return false;
            }
            inputs.append_absent(std::move(associated), observations, RequestObservations::association);
            return true;
        }

        /** @brief 将原生五槽名称batch的登记prefix及越界回退替代纳入集合；保留不确定配置的真实歧义。 */
        void request_names(const MapSourceFlags &policy,
            std::string_view logical,
            std::uint64_t flags,
            std::vector<std::string> &output) {
            // SP A8D6530→B7AA4E0、MP A293390→B069130：三登记值，越界返回空串。
            if (logical.starts_with("srv_") || logical.starts_with("techsets_") || (flags & policy.plain_mask)) {
                output.emplace_back(logical);
                return;
            }
            for (const auto prefix : first_prefixes) {
                output.push_back(std::format("{}_{}", prefix, logical));
            }
            for (const auto prefix : second_prefixes) {
                output.push_back(std::format("{}_{}", prefix, logical));
            }
            output.emplace_back(logical);
            if ((flags & policy.techsets_mask) || logical == "global" || logical == "ingame") {
                output.push_back(std::format("techsets_{}", logical));
            }
        }

        /** @brief 为闭包准备的真实失败附上请求阶段和完整来源身份，不改错误码或隔离规则。 */
        void request_failure_context(
            const asset::SourceReceipt &source, std::string_view phase, diagnostics::Failure &failure) {
            failure.message += std::format(" [visibility_phase={}, source={}, source_revision={}]",
                phase,
                io::path_scope(source.path),
                source.input_sha256);
        }

        /// @brief 记录生成候选名的父发生项，命中后仅回溯实际选择链。
        struct RequestEdge {
            std::size_t source, ordinal;
        };

        /// @brief 只在构建阶段保留已接受路径以及索引需要的目录内容。
        struct RequestCandidates {
            std::unordered_set<std::filesystem::path> accepted;
            std::vector<std::shared_ptr<const RangedSource>> inputs;
        };

        /** @brief 固定实际存在的请求源完整目录；缺席文件同样成为最终发布的租约条件。 */
        bool request_input(const source::SourceContext &installation,
            const SourceInputLoader &loader,
            const std::filesystem::path &directory,
            const DirectoryNames &directory_names,
            const std::string &logical,
            RequestInputs &leases,
            RequestObservations &observations,
            SourceVisibility &visibility,
            RequestCandidates &candidates,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            const bool required = logical == "code_pre_gfx" || logical == "code_post_gfx";
            if (!required && directory_names.excludes(logical)) {
                ++observations.observed;
                ++observations.excluded;
                observations.mark(
                    logical, RequestObservations::association | RequestObservations::base | RequestObservations::patch);
                return true;
            }
            std::filesystem::path relative;
            if (!io::decode_path(logical + ".ff", relative, failure)) {
                return false;
            }
            const auto path = directory / relative;
            if (candidates.accepted.contains(io::path_key(path))) {
                return true;
            }
            ++observations.observed;
            if (!no_cache_association(directory_names, path, leases, observations, failure)) {
                return false;
            }
            bool present;
            if (!directory_names.exists(path, present, failure)) {
                return false;
            }
            if (!present) {
                if (required) {
                    failure = {"input_missing", "FastFile SP startup request source is absent"};
                    return false;
                }
                auto patch = path;
                patch.replace_extension(L".fp");
                bool patch_present;
                if (!directory_names.exists(patch, patch_present, failure)) {
                    return false;
                }
                if (patch_present) {
                    failure = {
                        "dependency_visibility_unavailable", "Native request has an FP input without its FF base"};
                    return false;
                }
                leases.append_absent(path, observations, RequestObservations::base);
                leases.append_absent(std::move(patch), observations, RequestObservations::patch);
                return true;
            }
            std::shared_ptr<const RangedSource> input;
            if (!loader.range_source(installation, path, {}, input, failure, cancel, {})) {
                failure.message += std::format(
                    " [visibility_phase=request_input, logical={}, source={}]", logical, io::path_scope(path));
                return false;
            }
            leases.sources.push_back(input->input.receipt.lease);
            auto input_path = io::path_key(input->input.receipt.path);
            candidates.accepted.insert(input_path);
            visibility.directory_paths.push_back(std::move(input_path));
            candidates.inputs.push_back(std::move(input));
            return true;
        }
    }

    bool frozen_visibility_input(const asset::ISourceLease &lease) {
        return dynamic_cast<const RequestInputs *>(&lease) != nullptr;
    }
    bool verify_visibility_input(const asset::ISourceLease &lease,
        std::unordered_set<const asset::ISourceLease *> &verified,
        diagnostics::Failure &failure) {
        if (!verified.insert(&lease).second) {
            return true;
        }
        if (const auto *request = dynamic_cast<const RequestInputs *>(&lease)) {
            return request->verify_inputs(verified, failure);
        }
        return lease.verify(failure);
    }

    bool source_visibility(const source::SourceContext &installation,
        const PackageLoader &packages,
        const catalog::IReferences &references,
        const asset::SourceReceipt &origin,
        std::optional<EmbeddedRegion> region,
        SourceVisibility &output,
        diagnostics::Failure &failure,
        std::stop_token cancel,
        const asset::GeometryReadProgressSink &progress,
        const std::filesystem::path &target,
        std::shared_ptr<const asset::ISourceLease> &rejected_inputs) {
        QCODEX_MEASURE_SCOPE(Ff25::BuildSourceVisibility);
        rejected_inputs.reset();
        const auto &loader = packages.inputs();
        SourceVisibility result;
        // MP/SP生产者分别核验；目录只限定来源投影域，不给同键候选排优先级。
        const bool cod25 = io::filename_equals(origin.path.parent_path().filename(), L"cod25");
        const bool client_mp = cod25 || io::filename_equals(origin.path.parent_path().filename(), L"cod26");
        if (region || !io::filename_equals(origin.path.extension(), L".ff") ||
            (!client_mp && !io::filename_equals(origin.path.parent_path().filename(), L"sp26"))) {
            output = std::move(result);
            return true;
        }
        const auto profile = packages.model_configuration(installation);
        if (!profile->feature_failure.code.empty()) {
            failure = profile->feature_failure;
            return false;
        }
        const auto &policy = cod25 ? profile->features.cod25_sources : profile->features.default_sources;
        ReadStage candidate_progress(progress, asset::GeometryReadPhase::dependency_candidates);

        catalog::CatalogQuery query;
        query.type_ids = {"native:25:02dbd7a1"};
        query.source_directory = origin.path.parent_path();
        query.limit = 500;
        const auto origin_path = io::path_key(origin.path);
        const auto origin_name = origin_path.filename().native();
        const auto prefix_end = origin_name.find(L'_');
        // 直接地图名称组的名称前缀均为单段；此后用正向原生名称展开核对候选。
        const auto map_group_suffix = prefix_end == std::wstring::npos
            ? std::wstring_view{}
            : std::wstring_view(origin_name).substr(prefix_end + 1);
        std::string logical;
        std::filesystem::path entities_path;
        std::uint64_t entities_key = 0;
        bool origin_is_owner = false;
        bool ambiguous_map_group = false;
        do {
            catalog::CatalogPage page;
            if (!references.query(page, failure, query)) {
                return false;
            }
            for (const auto &entry : page.entries) {
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &ref = entry.ref;
                if (ref.object_key || !io::filename_equals(ref.source_path.extension(), L".ff")) {
                    continue;
                }
                // 原生 logical-name→"%s%s"/".ff" 的逆向候选，必须由真实 gfx_map key 核验。
                std::string candidate;
                if (!io::encode_path(ref.source_path.stem(), candidate, failure)) {
                    return false;
                }
                const auto entities = candidate + "_entities";
                std::filesystem::path generated;
                if (!io::decode_path(entities + ".ff", generated, failure)) {
                    return false;
                }
                const auto child_path = ref.source_path.parent_path() / generated;
                const bool owner_origin = io::path_key(ref.source_path) == origin_path;
                const bool possible_member = client_mp
                    ? !origin_is_owner && io::filename_equals(ref.source_path, map_group_suffix)
                    : io::path_key(child_path) == origin_path;
                if (entities.size() >= 64 || (!owner_origin && !possible_member)) {
                    continue;
                }
                std::uint64_t map_key, child_key;
                if (!logical_identity(candidate, map_key, failure, cancel) ||
                    !logical_identity(entities, child_key, failure, cancel)) {
                    return false;
                }
                if (ref.native_key != std::format("0x{:016x}", map_key)) {
                    continue;
                }
                if (client_mp && !owner_origin) {
                    // 21D53A0 的地图请求经 23E9EA0 展开本地图直接名称组，使用同一原生展开规则核对物理来源。
                    std::vector<std::string> map_names;
                    request_names(policy, candidate, 0x400, map_names);
                    bool requested = false;
                    for (const auto &name : map_names) {
                        if (!io::decode_path(name + ".ff", generated, failure)) {
                            return false;
                        }
                        if (io::filename_equals(origin_path, generated.native())) {
                            requested = true;
                            break;
                        }
                    }
                    if (!requested) {
                        continue;
                    }
                }
                if (result.map_owner && *result.map_owner != ref) {
                    if (client_mp && !owner_origin) {
                        ambiguous_map_group = true;
                        continue;
                    }
                    if (!client_mp || origin_is_owner) {
                        failure = {"ambiguous_dependency", "FastFile scene request has different native map owners"};
                        return false;
                    }
                    // 独立读取持有自己的 gfx_map 时，沿已登记的本图直接入口。
                }
                result.map_owner = ref;
                logical = std::move(candidate);
                entities_path = child_path;
                entities_key = child_key;
                origin_is_owner = owner_origin;
            }
            query.cursor = page.next_cursor;
        } while (query.cursor);
        if (ambiguous_map_group && !origin_is_owner) {
            failure = {"ambiguous_dependency", "FastFile source belongs to different native map request name groups"};
            return false;
        }
        if (!result.map_owner) {
            output = std::move(result);
            return true;
        }

        auto inputs = std::make_shared<RequestInputs>();
        RequestObservations observations;
        RequestCandidates candidates;
        const auto directory = origin.path.parent_path();
        inputs->directory = directory;
        const DirectoryNames directory_names(directory);
        const auto prepare_candidate = [&](const std::string &name) {
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (std::exchange(observations.names[name].visited, true)) {
                return true;
            }
            if (!request_input(installation,
                    loader,
                    directory,
                    directory_names,
                    name,
                    *inputs,
                    observations,
                    result,
                    candidates,
                    failure,
                    cancel)) {
                return false;
            }
            candidate_progress.update(++observations.visited, name);
            return true;
        };
        const auto &owner = *result.map_owner;
        if (!no_cache_association(directory_names, owner.source_path, *inputs, observations, failure)) {
            return false;
        }
        asset::AssetRef current;
        if (!references.reference(owner.asset_id, current, failure)) {
            return false;
        }
        if (current != owner) {
            failure = {"source_changed", "FastFile native map owner changed during visibility selection"};
            return false;
        }

        std::shared_ptr<const RangedSource> base, entities;
        if (!loader.range_source(installation, owner.source_path, owner.source_revision, base, failure, cancel, {}) ||
            !input_matches(base->input, owner, failure)) {
            return false;
        }
        MetadataHeader metadata;
        if (!metadata_header(base->input.payload.metadata, logical, metadata, failure, cancel)) {
            return false;
        }
        // MP 21C8600的D4CB9F1B分支写+6138；23EDF60→23EE140按名称缓存并测试mask。
        // MP 21D53A0和SP 22DC9A0均先请求owner，bit0才追加entities。
        // 此处是明确的本产品来源策略，未观察原游戏配置byte+28或任意会话队列。
        const auto mask = metadata.map_source_mask();
        if ((cod25 && metadata.source_changelist() != profile->features.cod25_source_changelist) ||
            metadata.digest_matches == false || (!client_mp && !(mask & 1))) {
            failure = {
                "dependency_visibility_unavailable", "FastFile native map metadata does not qualify its source policy"};
            return false;
        }
        if (mask & 0x40) {
            failure = {"dependency_visibility_unavailable",
                "FastFile map metadata requests an unresolved configured source name"};
            return false;
        }
        if (mask & 1) {
            if (!no_cache_association(directory_names, entities_path, *inputs, observations, failure) ||
                !loader.range_source(installation,
                    entities_path,
                    !client_mp && !origin_is_owner ? origin.input_sha256 : std::string{},
                    entities,
                    failure,
                    cancel,
                    {})) {
                return false;
            }
            if (!std::ranges::any_of(entities->input.directory.assets, [&](const AssetRange &asset) {
                return asset.type_hash == 0xaca3479b && (asset.key & zone::name_mask) == entities_key;
            })) {
                failure = {"dependency_visibility_unavailable",
                    "FastFile entities source has no matching native map_game_objects identity"};
                return false;
            }
            inputs->sources.push_back(entities->input.receipt.lease);
        }
        // 原生 producer 先请求 owner 自身再生成 entities；两种入口均凭完整 owner/key 资格化，
        // MP 地图名称组的独立入口在请求批次读入真实 FF/FP 后核对来源收据。
        // 请求mask和参与来源身份来自实际固定读取；发布前也须核验，不能只保留稍后重读。
        inputs->sources.push_back(base->input.receipt.lease);
        // 当前 SP 2.0.455.17154 映像 SHA256 b4e9f11e2e09b581455a5239fadb3ead79037a04724fb8c6dfc32264e1b4f07e。
        // 022CF400 将 D4CB9F1B 的前 min(length,4) 字节写 +6138；现有 parser 保留短/重复 tag 规则。
        // 024C23E0→024C25C0→024C2750 检查 bit0；022DC9A0 先写 base，再按 "%s_entities" 追加。
        // 原游戏配置门要求 byte+28==1；这里实施显式 map 来源读取策略，不声明观测了该配置值。
        // digest 相等保留为完整性事实，不声明 RSA 验证或整个运行时加载集合已恢复。
        // SP A39AC60/81AEEA0、MP 9E0CFA0/8003220均有boot三请求的独立正边。
        // SP 24BCD10、MP 23E9EA0按实际枚举表扩展名称；所有合法prefix替代仍保持歧义。
        std::vector<std::string> names;
        for (const auto common : {"code_pre_gfx", "automation", "code_post_gfx"}) {
            request_names(policy, common, 1, names);
        }
        for (const auto &name : names) {
            if (!prepare_candidate(name)) {
                return false;
            }
        }
        names.clear();
        // SP A47C100、MP 9ED3F00静态表正面配置global/frontend_ui_boot/frontend_ui。
        for (const auto initial : {"global", "frontend_ui_boot", "frontend_ui", "ingame"}) {
            request_names(policy, initial, 0x400, names);
        }
        // SP 7BD97A0、MP 7A85EE0均有这两项静态请求；不据可选调用状态选胜者。
        request_names(policy, "mp_codcaster", 2, names);
        request_names(policy, "mp_codcaster_br", 2, names);
        request_names(policy, logical, 0x400, names);
        if (mask & 1) {
            request_names(policy, logical + "_entities", policy.entities, names);
        }
        if (mask & 4) {
            request_names(policy, logical + "_subset_terrain", 0x400, names);
        }
        if (mask & 2) {
            if (client_mp) {
                // 23EE2F0的incoming mask=2；21D5957生成client的真实AI subset请求。
                request_names(policy, logical + "_subset_ai", policy.ai, names);
            } else {
                request_names(policy, "srv_" + logical, 0x200000000, names);
            }
        }
        // SP A48A580、MP 9EDAAC0/87EB4F0只有ffotd或ffotd_tu4_*生成域，保留未知启用替代。
        auto ffotd = std::make_shared<FfotdMembership>();
        ffotd->directory = origin.path.parent_path();
        if (!ffotd_members(ffotd->directory, ffotd->members, failure)) {
            return false;
        }
        request_names(policy, "ffotd", 0x2000, names);
        for (const auto &path : ffotd->members) {
            std::string stem;
            if (!io::encode_path(path.stem(), stem, failure)) {
                return false;
            }
            names.push_back(std::move(stem));
        }
        inputs->sources.push_back(std::move(ffotd));
        PackageLoader::RequestBatch pending;
        std::size_t prepared = 0;
        // 只保留本轮非空声明及其原有预算，按需重放目标优先遍历。
        std::vector<std::pair<std::size_t, SourceRequestFields>> wave;
        std::map<std::size_t, RequestEdge> parents;
        const auto expand = [&] {
            QCODEX_MEASURE_SCOPE(Ff25::ExpandRequestFields);
            while (prepared < candidates.inputs.size()) {
                const auto index = prepared++;
                const auto &input = candidates.inputs[index];
                if (std::ranges::none_of(input->input.directory.assets, [](const auto &asset) {
                    return asset.type_hash == 0x29c39002 || asset.type_hash == 0xe4ea2a5f;
                })) {
                    continue;
                }
                SourceRequestFields fields;
                if (!packages.open_source_requests(installation, input, pending, fields, failure, cancel)) {
                    QCODEX_MEASURE_QUEUE(Ff25::PendingRequestsAtFailure, pending.records.size());
                    if (failure.code == "dependency_visibility_unsupported_layout" && target.empty() &&
                        !cancel.stop_requested()) {
                        // 失败包未产生完整字段。只提交此前已闭合的单源记录，沿用批次的逐收据复核。
                        packages.flush_requests(pending, cancel);
                        inputs->freeze(observations);
                        trace_visible_sources(candidates.inputs);
                        rejected_inputs = inputs;
                    }
                    request_failure_context(input->input.receipt, "source_request_fields", failure);
                    return false;
                }
                inputs->sources.push_back(fields.lease);
                std::size_t logical_count = 0;
                for (const auto &field : fields.records) {
                    logical_count += field.names.size();
                }
                if (logical_count) {
                    QCODEX_MEASURE_QUEUE(Ff25::PackageLogicalNames, logical_count);
                    wave.emplace_back(index, std::move(fields));
                } else {
                    QCODEX_MEASURE_COUNT(Ff25::EmptyRequestPackages, 1);
                }
            }
            return true;
        };
        const auto resolve_names = [&](bool targets_only) {
            std::size_t count = 0;
            const auto visit = [&](const std::string &name, RequestEdge edge) {
                ++count;
                if (targets_only) {
                    if (cancel.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    std::filesystem::path relative;
                    if (!io::decode_path(name + ".ff", relative, failure)) {
                        return false;
                    }
                    const auto path = io::path_key(directory / relative);
                    if (path != target && path != origin_path) {
                        return true;
                    }
                }
                const auto source = candidates.inputs.size();
                if (!prepare_candidate(name)) {
                    return false;
                }
                if (!target.empty() && source != candidates.inputs.size() && edge.source != SIZE_MAX) {
                    parents.emplace(source, edge);
                }
                return true;
            };
            for (const auto &name : names) {
                if (!visit(name, {SIZE_MAX, 0})) {
                    return false;
                }
            }
            // 每个包先处理 gamemodeinit 再处理 streaminginfo，保持原始发生顺序。
            std::vector<std::string> variants;
            for (const auto &[index, fields] : wave) {
                for (auto type : {0x29c39002u, 0xe4ea2a5fu}) {
                    for (const auto &field : fields.records) {
                        if (field.type_hash != type) {
                            continue;
                        }
                        for (const auto &logical_name : field.names) {
                            variants.clear();
                            request_names(policy, logical_name, 4, variants);
                            for (const auto &name : variants) {
                                if (!visit(name, {index, field.ordinal})) {
                                    return false;
                                }
                            }
                        }
                    }
                }
            }
            if (!targets_only) {
                QCODEX_MEASURE_QUEUE(Ff25::RequestNames, count);
            }
            return true;
        };
        if (!target.empty() && !expand()) {
            return false;
        }
        while (!names.empty() || !wave.empty()) {
            if (!target.empty()) {
                if (!resolve_names(true)) {
                    return false;
                }
                if (candidates.accepted.contains(target) &&
                    (origin_is_owner || !client_mp || candidates.accepted.contains(origin_path))) {
                    result.proof_origin = origin;
                    result.proof_target = target;
                    QCODEX_MEASURE_COUNT(Ff25::TargetVisibilityProof, 1);
                    break;
                }
            }
            {
                QCODEX_MEASURE_SCOPE(Ff25::ResolveRequestNames);
                if (!resolve_names(false)) {
                    return false;
                }
            }
            names.clear();
            wave.clear();
            if (!expand()) {
                return false;
            }
        }
        wave.clear();
        if (result.proof_origin) {
            auto source = static_cast<std::size_t>(
                std::ranges::find(result.directory_paths, target) - result.directory_paths.begin());
            while (parents.contains(source)) {
                const auto &edge = parents.at(source);
                source = edge.source;
                const auto &input = candidates.inputs[source]->input;
                const auto &record = input.directory.assets[edge.ordinal];
                catalog::CatalogQuery producer;
                producer.source_paths = {input.receipt.path};
                producer.type_ids = {std::format("native:25:{:08x}", record.type_hash)};
                producer.native_key = std::format("0x{:016x}", record.key);
                producer.references_only = true;
                bool matched = false;
                do {
                    catalog::CatalogPage page;
                    if (!references.query(page, failure, producer)) {
                        return false;
                    }
                    for (const auto &entry : page.entries) {
                        catalog_detail::Occurrence occurrence;
                        if (!catalog_detail::occurrence(entry.ref, occurrence, failure)) {
                            return false;
                        }
                        if (!occurrence.region && occurrence.ordinal == edge.ordinal) {
                            if (!input_matches(input, entry.ref, failure)) {
                                return false;
                            }
                            result.declarations.push_back(entry.ref);
                            matched = true;
                            break;
                        }
                    }
                    producer.cursor = std::move(page.next_cursor);
                } while (!matched && producer.cursor);
                if (!matched) {
                    failure = {"dependency_index_incomplete", "Native request declaration missing from frozen catalog"};
                    return false;
                }
            }
        }
        packages.flush_requests(pending, cancel);
        const asset::SourceReceipt *origin_input = nullptr;
        if (origin_is_owner) {
            origin_input = &base->input.receipt;
        } else if (!client_mp) {
            origin_input = &entities->input.receipt;
        } else {
            const auto member = std::ranges::find(result.directory_paths, origin_path);
            if (member != result.directory_paths.end()) {
                const auto index = static_cast<std::size_t>(member - result.directory_paths.begin());
                origin_input = &candidates.inputs[index]->input.receipt;
            }
        }
        if (!origin_input || origin_input->identity != origin.identity ||
            origin_input->adapter_revision != origin.adapter_revision ||
            origin_input->reader_revision != origin.reader_revision ||
            origin_input->input_sha256 != origin.input_sha256 ||
            origin_input->observation_key != origin.observation_key) {
            failure = {"source_changed", "FastFile scene origin input changed during visibility selection"};
            return false;
        }
        {
            QCODEX_MEASURE_SCOPE(Ff25::IndexVisibleDirectories);
            ReadStage indexes(progress, asset::GeometryReadPhase::dependency_directories, candidates.inputs.size());
            for (std::size_t source = 0; source < candidates.inputs.size(); ++source) {
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &assets = candidates.inputs[source]->input.directory.assets;
                for (std::size_t ordinal = 0; ordinal < assets.size(); ++ordinal) {
                    const auto &asset = assets[ordinal];
                    result.directory_matches[asset.type_hash].push_back({asset.key & zone::name_mask, source, ordinal});
                }
                indexes.update(source + 1);
            }
            for (auto &[type, matches] : result.directory_matches) {
                std::ranges::sort(matches, {}, &SourceVisibility::DirectoryMatch::key);
            }
        }
        inputs->freeze(observations);
        QCODEX_MEASURE_COUNT(Ff25::VisibilitySourcesAccepted, candidates.inputs.size());
        if (progress) {
            progress({asset::GeometryReadPhase::verification});
        }
        if (!inputs->verify(failure)) {
            return false;
        }
        trace_visible_sources(candidates.inputs);
        // QCoDex普通standalone SP读取实际没有外部argv加载列表或游戏PSO预备文件枚举。
        // 13BAC00/13BBE80只重用已登记zone名；13C02C0的声明来自上方streaminginfo闭包。
        // 该策略是本产品请求事实与CPU规则的重建，不声称观察了任意游戏会话的配置/队列。
        // MP 21D5A4A..58仅在caller flags.bit1置位时进入server/module/配置地图臂；
        // QCoDex此入口明确为fresh client-map，无server argv、active gametype或游戏PSO请求。
        // MP自身boot/group、23E9EA0名称batch、21E9AA0声明均由上方保守闭包固定。
        result.policy = cod25 ? "qcodex.ff25.cod25-client-map-source/1"
            : client_mp       ? "qcodex.ff25.MP-fresh-client-map-source/1"
                              : "qcodex.ff25.SP-ordinary-standalone-source/1";
        result.established = true;
        result.permitted_paths = std::move(candidates.accepted);
        result.lease = std::move(inputs);
        output = std::move(result);
        return true;
    }

    std::span<const SourceVisibility::DirectoryMatch> SourceVisibility::declared(
        std::uint32_t type, std::uint64_t key) const {
        const auto found = directory_matches.find(type);
        if (found == directory_matches.end()) {
            return {};
        }
        const auto matches = std::ranges::equal_range(found->second, key, {}, &DirectoryMatch::key);
        return {matches.begin(), matches.end()};
    }
}
