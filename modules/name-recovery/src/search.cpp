#include "compute.hpp"
#include <algorithm>
#include <map>
#include <thread>
#include <format>
#include <unordered_map>
namespace qcodex::recovery {
    namespace {
        bool ready(Progress &progress, diagnostics::Failure &failure, std::stop_token stop) {
            while (progress.paused && !stop.stop_requested()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
            }
            if (stop.stop_requested()) {
                failure = {"cancelled", "Name search cancelled"};
                return false;
            }
            return true;
        }
    }
    bool search(const Corpus &input,
        Hash hash,
        render::DeviceCache *device,
        Progress &progress,
        Resume &resume,
        std::vector<Hit> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (input.targets.empty() || input.seeds.empty()) {
            return true;
        }
        std::map<std::string, std::size_t> counts;
        std::set<std::string> heads;
        for (const auto &seed : input.seeds) {
            if (!ready(progress, failure, stop)) {
                return false;
            }
            if (seed.size() > 512) {
                continue;
            }
            for (std::size_t i = 1; i < seed.size(); ++i) {
                if (seed[i] != '_' && seed[i] != '.' &&
                    !(seed[i] >= '0' && seed[i] <= '9' && (seed[i - 1] < '0' || seed[i - 1] > '9'))) {
                    continue;
                }
                auto tail = seed.substr(i);
                if (tail.size() > 32 || !std::ranges::all_of(tail, [](unsigned char c) {
                    return c >= 32 && c < 127 && c != '/' && c != '\\';
                })) {
                    continue;
                }
                heads.insert(seed.substr(0, i));
                for (auto &c : tail) {
                    if (c >= 'A' && c <= 'Z') {
                        c += 32;
                    }
                }
                ++counts[tail];
            }
        }
        if (heads.empty()) {
            return true;
        }
        std::vector<std::string> tails;
        for (const auto &[tail, count] : counts) {
            tails.push_back(tail);
        }
        std::ranges::sort(tails, [&](const auto &a, const auto &b) {
            return counts.at(a) > counts.at(b) || (counts.at(a) == counts.at(b) && a < b);
        });
        if (tails.size() > progress.options.tail_limit) {
            tails.resize(progress.options.tail_limit);
        }
        for (unsigned n = 0; n < 100; ++n) {
            auto number = std::format("{:02}", n);
            if (std::ranges::find(tails, number) == tails.end()) {
                tails.push_back(number);
            }
        }
        if (!progress.options.suffix.empty()) {
            auto suffix = progress.options.suffix;
            if (suffix.size() > 32 || !std::ranges::all_of(suffix, [](unsigned char c) {
                return c >= 32 && c < 127 && c != '/' && c != '\\';
            })) {
                failure = {"invalid_suffix", "Use up to 32 printable ASCII characters without path separators"};
                return false;
            }
            for (auto &c : suffix) {
                if (c >= 'A' && c <= 'Z') {
                    c += 32;
                }
            }
            tails = {std::move(suffix)};
        }
        std::vector<names::Key> targets(input.targets.begin(), input.targets.end());
        std::vector<std::string> stems(heads.begin(), heads.end());
        std::vector<names::Key> prefix;
        for (const auto &stem : stems) {
            prefix.push_back(hash(stem));
        }
        auto emit = [&](std::size_t i, std::size_t j) {
            auto name = stems[i] + tails[j];
            const auto key = hash(name);
            if (input.targets.contains(key)) {
                output.push_back({key, std::move(name)});
                ++progress.hits;
                return true;
            }
            return false;
        };
        // 已知后缀的逆向状态只依赖目标低 63 位。保存所有同状态后缀，避免碰撞丢解。
        if (targets.size() * 8 < stems.size() && targets.size() * tails.size() <= 500000) {
            std::unordered_multimap<names::Key, std::size_t> inverse;
            for (auto key : targets) {
                if (!ready(progress, failure, stop)) {
                    return false;
                }
                for (std::size_t j = 0; j < tails.size(); ++j) {
                    auto state = key;
                    for (auto byte = tails[j].rbegin(); byte != tails[j].rend(); ++byte) {
                        state = ((state * 0x4e965057aff6957bULL) ^ static_cast<unsigned char>(*byte)) & INT64_MAX;
                    }
                    inverse.emplace(state, j);
                }
                progress.cpu += tails.size();
            }
            for (std::size_t i = 0; i < stems.size(); ++i) {
                if (!ready(progress, failure, stop)) {
                    return false;
                }
                const auto [first, last] = inverse.equal_range(prefix[i]);
                for (auto it = first; it != last; ++it) {
                    emit(i, it->second);
                }
            }
            progress.cpu += stems.size();
            return true;
        }
        const auto offset = output.size();
        bool restored = resume.next <= stems.size();
        for (auto index : resume.indices) {
            if (!restored || index / tails.size() >= resume.next || !emit(index / tails.size(), index % tails.size())) {
                restored = false;
                break;
            }
        }
        if (!restored) {
            progress.hits -= output.size() - offset;
            output.resize(offset);
            resume.next = 0;
            resume.indices.clear();
        }
        progress.resumed += resume.next;
        Buffers buffers;
        double gpu_share = 0.875;
        for (std::size_t begin = resume.next; begin < stems.size();) {
            if (!ready(progress, failure, stop)) {
                return false;
            }
            const auto end = std::min(begin + 1024, stems.size());
            auto cpu = [&](std::size_t start, std::size_t finish) {
                for (auto i = start; i < finish && !stop.stop_requested(); ++i) {
                    for (std::size_t j = 0; j < tails.size(); ++j) {
                        auto value = prefix[i];
                        for (unsigned char c : tails[j]) {
                            value = (value ^ c) * 0x100000001b3ULL;
                        }
                        if (input.targets.contains(value & INT64_MAX)) {
                            if (emit(i, j)) {
                                resume.indices.push_back(i * tails.size() + j);
                            }
                        }
                    }
                    progress.cpu += tails.size();
                }
            };
            const auto split = device && !progress.fallback && end - begin >= 32 && targets.size() <= 2000000
                ? begin + static_cast<std::size_t>((end - begin) * gpu_share)
                : begin;
            if (split == begin) {
                cpu(begin, end);
            } else {
                bool ran = false;
                std::vector<std::uint32_t> matches;
                diagnostics::Failure issue;
                const auto start = std::chrono::steady_clock::now();
                auto cpu_end = start;
                bool ok =
                    dispatch(buffers, *device, std::span(prefix).subspan(begin, split - begin), tails, targets, [&] {
                    ran = true;
                    cpu(split, end);
                    cpu_end = std::chrono::steady_clock::now();
                }, matches, issue, stop);
                if (!ran) {
                    cpu(split, end);
                }
                if (ok) {
                    const auto elapsed = std::chrono::steady_clock::now() - start;
                    const auto busy = cpu_end - start;
                    if (elapsed.count() > 0) {
                        gpu_share = std::clamp(gpu_share + (busy * 10 >= elapsed * 9 ? 0.02 : -0.04), 0.25, 0.97);
                    }
                    const auto retained = output.size();
                    const auto saved = resume.indices.size();
                    for (auto index : matches) {
                        if (index >= (split - begin) * tails.size() ||
                            !emit(begin + index / tails.size(), index % tails.size())) {
                            progress.hits -= output.size() - retained;
                            output.resize(retained);
                            resume.indices.resize(saved);
                            ok = false;
                            break;
                        }
                        resume.indices.push_back(begin * tails.size() + index);
                    }
                }
                if (!ok) {
                    progress.fallback = true;
                    cpu(begin, split);
                } else {
                    progress.gpu += (split - begin) * tails.size();
                }
            }
            if (stop.stop_requested()) {
                return ready(progress, failure, stop);
            }
            resume.next = end;
            if (resume.save && (end == stems.size() || end % 8192 == 0 || progress.paused)) {
                resume.save();
            }
            begin = end;
        }
        return ready(progress, failure, stop);
    }
}
