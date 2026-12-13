#include <qcodex/application/recovery.hpp>
#include <qcodex/asset_readers/names.hpp>
#include <map>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/jobs/executor.hpp>
#include <algorithm>
#include <format>
#include <thread>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <fstream>
#include <cstring>
namespace qcodex::application {
    namespace {
        /// @brief 每类型每轮只保留一份可重建缓存，绑定种子顺序、目标、词库和算法。
        void checkpoint(const std::filesystem::path &root,
            const recovery::Corpus &corpus,
            const names::Identity &identity,
            const std::string &type,
            const names::DictionaryFile &rule,
            int round,
            recovery::Resume &resume) {
            if (root.empty() || corpus.seeds.empty() || corpus.targets.empty()) {
                return;
            }
            diagnostics::Failure issue;
            auto bytes = [](const std::string &s) {
                return std::as_bytes(std::span(s));
            };
            std::string slot, plan;
            const auto id = std::format("recovery-1/{}/{}/{}/{}", rule.domain, type, rule.revision, round);
            if (!crypto::sha256(bytes(id), slot, issue)) {
                return;
            }
            crypto::Sha256 digest;
            if (!crypto::Sha256::open(digest, issue)) {
                return;
            }
            std::string chunk = std::format("{}/{}/{}/{}/{}",
                slot,
                identity.source_id,
                identity.generation,
                corpus.targets.size(),
                corpus.seeds.size());
            for (const auto key : corpus.targets) {
                chunk.append(reinterpret_cast<const char *>(&key), sizeof(key));
            }
            for (const auto &seed : corpus.seeds) {
                chunk.append(seed).push_back('\0');
                if (chunk.size() > 65536) {
                    if (!digest.append(bytes(chunk), issue)) {
                        return;
                    }
                    chunk.clear();
                }
            }
            if (!digest.append(bytes(chunk), issue) || !digest.finish(plan, issue)) {
                return;
            }
            const auto file = root / (slot + ".bin");
            resume.save = [&resume, file, plan, bytes] {
                if (resume.indices.size() > 100000) {
                    return;
                }
                std::string data = plan;
                data.append(reinterpret_cast<const char *>(&resume.next), 8);
                if (!resume.indices.empty()) {
                    data.append(reinterpret_cast<const char *>(resume.indices.data()), resume.indices.size() * 8);
                }
                std::string checksum;
                diagnostics::Failure failure;
                std::error_code ec;
                std::filesystem::create_directories(file.parent_path(), ec);
                if (!ec && crypto::sha256(bytes(data), checksum, failure)) {
                    data += checksum;
                    io::publish_atomically(file, bytes(data), failure);
                }
            };
            std::error_code ec;
            const auto size = std::filesystem::file_size(file, ec);
            if (ec || size < 136 || size > 800136 || size % 8) {
                return;
            }
            std::string data(size, '\0');
            std::ifstream input(file, std::ios::binary);
            if (!input.read(data.data(), size) || !data.starts_with(plan)) {
                return;
            }
            std::string checksum;
            if (!crypto::sha256(bytes(data).first(size - 64), checksum, issue) || !data.ends_with(checksum)) {
                return;
            }
            std::memcpy(&resume.next, data.data() + 64, 8);
            resume.indices.resize((size - 136) / 8);
            if (!resume.indices.empty()) {
                std::memcpy(resume.indices.data(), data.data() + 72, size - 136);
            }
        }
        struct Group {
            recovery::Corpus corpus;
            // 同一来源的修订可能长达数百字节。集合节点在本轮收集完成后保持稳定。
            std::set<std::string> revisions;
            std::map<names::Key, std::pair<std::string, std::string_view>> locations;
            std::map<names::Key, names::Candidate> verified;
        };
        bool collect(const catalog::Service &catalog,
            const source::SourceContext &installation,
            const std::vector<names::DictionaryFile> &files,
            std::map<std::pair<std::string, std::string>, Group> &groups,
            recovery::Progress &progress,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            catalog::ReadSession session;
            if (!catalog.read_session(installation, session, failure, stop)) {
                return false;
            }
            catalog::CatalogQuery query;
            query.limit = 1000;
            do {
                while (progress.paused && !stop.stop_requested()) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                }
                if (stop.stop_requested()) {
                    failure = {"cancelled", "Name collection cancelled"};
                    return false;
                }
                catalog::CatalogPage page;
                if (!session.query(page, failure, query)) {
                    return false;
                }
                for (const auto &e : page.entries) {
                    if (!progress.options.type.empty() && e.ref.type_id != progress.options.type &&
                        e.type_name != progress.options.type) {
                        continue;
                    }
                    const auto &key = e.normalized_name_key;
                    if (e.state != "identified" || !key || !key->solvable || !key->dictionary_key ||
                        !e.ref.native_key || e.name_ambiguous ||
                        (key->domain != "asset" && key->domain != "native:24:asset")) {
                        continue;
                    }
                    auto &g = groups[{key->domain, e.ref.type_id}];
                    const auto k = *key->dictionary_key;
                    const auto rule = std::ranges::find(files, key->domain, &names::DictionaryFile::domain);
                    if (rule == files.end() || !rule->hash_name) {
                        continue;
                    }
                    const auto seed = [&](const std::string &s) {
                        if (!s.empty() && s.size() <= 512 && rule->hash_name(s) == k) {
                            g.corpus.seeds.insert(s);
                        }
                    };
                    for (const auto &ev : e.name_evidence) {
                        seed(ev.name);
                        if (!e.shared_name && ev.kind != names::EvidenceKind::external_mapping && !ev.name.empty() &&
                            rule->hash_name(ev.name) == k) {
                            g.verified.try_emplace(k,
                                names::Candidate{key->domain,
                                    k,
                                    ev.name,
                                    e.ref.asset_id,
                                    e.ref.source_revision,
                                    e.ref.type_id,
                                    *e.ref.native_key,
                                    false});
                        }
                    }
                    if (e.shared_name && (e.shared_name->manual || e.shared_name->candidates == 1)) {
                        seed(e.shared_name->name);
                    }
                    if (!e.name_evidence.empty() || e.shared_name) {
                        continue;
                    }
                    if (g.corpus.targets.insert(k).second) {
                        const auto revision = g.revisions.insert(e.ref.source_revision).first;
                        g.locations.emplace(k, std::pair{e.ref.asset_id, std::string_view(*revision)});
                        ++progress.targets;
                    }
                }
                query.cursor = page.next_cursor;
            } while (query.cursor);
            return true;
        }
    }
    RecoveryReport recover_names(jobs::Executor &executor,
        const catalog::Service &catalog,
        const names::DictionaryService &dictionary,
        const source::SourceContext &installation,
        render::DeviceCache *device,
        recovery::Progress &progress,
        std::stop_token stop) {
        RecoveryReport result;
        diagnostics::Failure failure;
        names::Snapshot snapshot;
        const auto files = asset_readers::dictionary_files();
        std::map<std::pair<std::string, std::string>, Group> groups;
        if (!dictionary.snapshot({}, snapshot, failure, stop)) {
            result.publication.failure = failure;
            return result;
        }
        if (progress.expected && *progress.expected != snapshot.identity) {
            result.publication.failure =
                diagnostics::Failure{"name_source_changed", "Dictionary changed before starting"};
            return result;
        }
        if (!collect(catalog, installation, files, groups, progress, failure, stop)) {
            result.publication.failure = failure;
            return result;
        }
        if (!snapshot.identity.source_id) {
            result.publication.failure = diagnostics::Failure{"missing_dictionary", "Select a dictionary source"};
            return result;
        }
        std::vector<names::Candidate> batch;
        progress.groups = groups.size();
        auto next = groups.begin();
        jobs::Executor::BatchCallbacks callbacks;
        jobs::Executor::BatchOptions limits;
        limits.concurrency = std::min<std::size_t>(std::clamp(progress.options.workers, 1u, 16u),
            std::max<std::size_t>(1, executor.worker_counts().concurrency[static_cast<std::size_t>(jobs::Lane::cpu)]));
        limits.bytes = limits.concurrency;
        callbacks.retained_bytes = []() {
            return std::uint64_t{0};
        };
        callbacks.safe_point = [&]() {
            return failure.code.empty() && !stop.stop_requested();
        };
        callbacks.next = [&](std::uint64_t available, jobs::Executor::BatchWork &work) {
            if (next == groups.end()) {
                return jobs::Executor::BatchNext::done;
            }
            if (!available) {
                return jobs::Executor::BatchNext::blocked;
            }
            auto it = next++;
            const auto rule = std::ranges::find(files, it->first.first, &names::DictionaryFile::domain);
            struct Results {
                std::vector<recovery::Hit> hits;
                diagnostics::Failure issue;
            };
            auto results = std::make_shared<Results>();
            work.bytes = 1;
            work.run = [&, it, rule, results](std::stop_token cancel) {
                if (rule == files.end() || !rule->hash_name) {
                    return;
                }
                auto &corpus = it->second.corpus;
                for (unsigned round = 0; round < progress.options.rounds; ++round) {
                    const auto offset = results->hits.size();
                    recovery::Resume resume;
                    if (progress.options.suffix.empty()) {
                        checkpoint(progress.cache,
                            corpus,
                            snapshot.identity,
                            it->first.second + std::format("/{}", progress.options.tail_limit),
                            *rule,
                            round,
                            resume);
                    }
                    if (!recovery::search(
                            corpus, rule->hash_name, device, progress, resume, results->hits, results->issue, cancel)) {
                        return;
                    }
                    if (offset == results->hits.size()) {
                        break;
                    }
                    std::map<names::Key, std::set<std::string>> discovered;
                    for (auto i = offset; i < results->hits.size(); ++i) {
                        const auto &hit = results->hits[i];
                        discovered[hit.key].insert(hit.name);
                    }
                    corpus.seeds.clear();
                    for (const auto &[key, spellings] : discovered) {
                        if (spellings.size() == 1) {
                            corpus.seeds.insert(*spellings.begin());
                        }
                        corpus.targets.erase(key);
                    }
                }
            };
            work.complete = [&, it, results](const std::optional<diagnostics::Failure> &error, bool) {
                if (error) {
                    failure = *error;
                    return;
                }
                if (!results->issue.code.empty()) {
                    failure = results->issue;
                    return;
                }
                ++progress.completed;
                for (auto &[key, item] : it->second.verified) {
                    batch.push_back(std::move(item));
                }
                for (auto &hit : results->hits) {
                    const auto &[id, revision] = it->second.locations.at(hit.key);
                    batch.push_back({it->first.first,
                        hit.key,
                        std::move(hit.name),
                        id,
                        std::string(revision),
                        it->first.second,
                        {},
                        true});
                }
            };
            return jobs::Executor::BatchNext::ready;
        };
        diagnostics::Failure schedule;
        if (!executor.run_batch(jobs::Lane::cpu, limits, std::move(callbacks), schedule, stop) ||
            !failure.code.empty()) {
            result.publication.failure = failure.code.empty() ? schedule : failure;
            return result;
        }
        std::ranges::sort(batch, [](const auto &a, const auto &b) {
            return std::tie(a.domain, a.key, a.name) < std::tie(b.domain, b.key, b.name);
        });
        batch.erase(std::unique(batch.begin(),
                        batch.end(),
                        [](const auto &a, const auto &b) {
            return a.domain == b.domain && a.key == b.key && a.name == b.name;
        }),
            batch.end());
        if (batch.empty()) {
            return result;
        }
        catalog::ReadSession view;
        if (!catalog.read_session(installation, view, failure, stop)) {
            result.publication.failure = failure;
            return result;
        }
        std::map<std::pair<std::filesystem::path, std::string>, io::ReadOnlyFile> leases;
        for (auto &item : batch) {
            catalog::CatalogEntry e;
            if (!view.asset(item.asset_id, e, failure)) {
                result.publication.failure = failure;
                return result;
            }
            if (e.ref.source_revision != item.revision || e.ref.type_id != item.type || !e.ref.native_key ||
                !e.normalized_name_key || e.normalized_name_key->domain != item.domain ||
                e.normalized_name_key->dictionary_key != item.key) {
                result.publication.failure = diagnostics::Failure{"source_changed", "Catalog target changed"};
                return result;
            }
            auto [lease, inserted] = leases.try_emplace(std::pair{e.ref.source_path, item.revision});
            if (inserted &&
                (!io::ReadOnlyFile::open(e.ref.source_path, lease->second, failure) ||
                    !catalog.verify_name_target(installation, e.ref, failure, stop))) {
                result.publication.failure = failure;
                return result;
            }
            item.native_key = *e.ref.native_key;
        }
        view = {};
        result.publication = dictionary.add_candidates(snapshot.identity, batch, stop);
        if (result.publication.committed) {
            result.inferred = std::ranges::count_if(batch, &names::Candidate::inferred);
            result.evidence = batch.size() - result.inferred;
            std::ranges::partition(batch, &names::Candidate::inferred);
            for (const auto &item : batch) {
                if (result.examples.size() == 50) {
                    break;
                }
                result.examples.push_back({item.key, item.domain, item.name, item.inferred});
            }
        }
        return result;
    }
}
