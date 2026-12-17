#include "lui_tab.hpp"
#include <qcodex/asset/display_name.hpp>
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <format>
#include <cctype>
#include <charconv>
#include <algorithm>
#include <set>
#include <cmath>
#include <limits>

namespace qcodex::desktop {
    namespace {
        void line(const std::string &s) {
            ImGui::TextWrapped("%s", s.c_str());
        }

        /// @brief 按工厂实际挂接顺序显示，重复名称通过本次构造的节点索引区分。
        void hierarchy(const lui::WidgetTree &tree,
            std::size_t &selected,
            std::string &property,
            const std::vector<std::size_t> &parents,
            bool reveal) {
            std::vector<bool> expand;
            if (reveal) {
                expand.resize(tree.nodes.size());
                for (auto i = selected; i; i = parents[i]) {
                    expand[parents[i]] = true;
                }
            }
            // 显式栈遍历展开的节点，避免原生脚本的层级深度耗尽桌面线程栈。
            std::vector<std::size_t> pending{0};
            while (!pending.empty()) {
                const auto index = pending.back();
                pending.pop_back();
                if (index == tree.nodes.size()) {
                    ImGui::TreePop();
                    continue;
                }
                const auto &node = tree.nodes[index];
                ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow;
                if (!index) {
                    flags |= ImGuiTreeNodeFlags_DefaultOpen;
                }
                if (node.children.empty()) {
                    flags |= ImGuiTreeNodeFlags_Leaf;
                }
                if (selected == index) {
                    flags |= ImGuiTreeNodeFlags_Selected;
                }
                if (reveal && expand[index]) {
                    ImGui::SetNextItemOpen(true);
                }
                const bool expanded =
                    ImGui::TreeNodeEx(reinterpret_cast<void *>(index + 1), flags, "%s", node.name.c_str());
                if (reveal && index == selected) {
                    ImGui::SetScrollHereY(0.5f);
                }
                if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
                    selected = index;
                    property.clear();
                }
                ImGui::SetItemTooltip("%s", node.type.c_str());
                if (expanded) {
                    pending.push_back(tree.nodes.size());
                    pending.insert(pending.end(), node.children.rbegin(), node.children.rend());
                }
            }
        }
    }

    LuiTab::LuiTab(std::string key,
        source::SourceContext origin,
        const catalog::CatalogEntry &entry,
        Services dependencies,
        jobs::TaskScope &scope,
        SceneView::Services renderer)
        : id(std::move(key)), title("UI · " + std::string(asset::display_name(entry.name))), source(std::move(origin)),
          asset(entry.ref), services(dependencies), requests(scope), graphics(std::move(renderer)),
          entry_label(entry.name.empty() ? entry.ref.native_key.value_or(entry.ref.asset_id) : entry.name) {
        build();
    }

    LuiTab::~LuiTab() {
        task.cancel();
        preparing.cancel();
    }

    LuiTab::Appearance::Appearance(const lui::WidgetNode &node)
        : inputs(node.inputs), text(node.text), image(node.image) {}

    bool LuiTab::Appearance::apply(const Appearance &base, lui::WidgetNode &target) const {
        bool changed = false;
        const auto copy = [&](const auto &value, const auto &initial, auto &field) {
            if (value != initial) {
                field = value;
                changed = true;
            }
        };
        for (std::size_t i = 0; i < inputs.bounds.size(); ++i) {
            if (inputs.bounds[i] != base.inputs.bounds[i]) {
                target.inputs.bounds[i] = inputs.bounds[i];
                target.inputs.written[i] = true;
                changed = true;
            }
        }
        for (std::size_t i = 0; i < image.margins.size(); ++i) {
            copy(image.margins[i], base.image.margins[i], target.image.margins[i]);
            copy(image.fractions[i], base.image.fractions[i], target.image.fractions[i]);
        }
        if (text.value != base.text.value || text.key != base.text.key) {
            target.text.value = text.value;
            target.text.key = text.key;
            target.text.arguments = text.arguments;
            changed = true;
        }
        copy(inputs.visible, base.inputs.visible, target.inputs.visible);
        copy(inputs.rgb, base.inputs.rgb, target.inputs.rgb);
        copy(inputs.brightness, base.inputs.brightness, target.inputs.brightness);
        copy(inputs.alpha, base.inputs.alpha, target.inputs.alpha);
        copy(inputs.pivot_flags, base.inputs.pivot_flags, target.inputs.pivot_flags);
        copy(inputs.scale, base.inputs.scale, target.inputs.scale);
        copy(inputs.rotation_degrees, base.inputs.rotation_degrees, target.inputs.rotation_degrees);
        copy(text.uppercase, base.text.uppercase, target.text.uppercase);
        copy(text.wrap, base.text.wrap, target.text.wrap);
        copy(text.horizontal, base.text.horizontal, target.text.horizontal);
        copy(text.vertical, base.text.vertical, target.text.vertical);
        copy(text.font, base.text.font, target.text.font);
        copy(text.size, base.text.size, target.text.size);
        copy(text.minimum, base.text.minimum, target.text.minimum);
        copy(image.key, base.image.key, target.image.key);
        copy(image.u_min, base.image.u_min, target.image.u_min);
        copy(image.u_max, base.image.u_max, target.image.u_max);
        copy(image.v_min, base.image.v_min, target.image.v_min);
        copy(image.v_max, base.image.v_max, target.image.v_max);
        copy(image.blend, base.image.blend, target.image.blend);
        copy(image.grid_enabled, base.image.grid_enabled, target.image.grid_enabled);
        copy(image.grid_contrast, base.image.grid_contrast, target.image.grid_contrast);
        copy(image.grid_size, base.image.grid_size, target.image.grid_size);
        copy(image.mask_radius, base.image.mask_radius, target.image.mask_radius);
        copy(image.auto_slice, base.image.auto_slice, target.image.auto_slice);
        return changed;
    }

    namespace {
        /// @brief 网格重复项只能在相同模型快照内按实际消费路径区分。
        std::set<std::string> row_bindings(const lui::WidgetTree &tree, std::size_t root) {
            std::set<std::string> keys;
            std::vector<std::size_t> todo{root};
            while (!todo.empty()) {
                const auto &node = tree.nodes[todo.back()];
                todo.pop_back();
                for (const auto &[key, binding] : node.bindings) {
                    keys.insert(key);
                }
                todo.insert(todo.end(), node.children.begin(), node.children.end());
            }
            return keys;
        }
        template<class Step>
        std::optional<std::size_t> unique_child(const lui::WidgetTree &tree, std::size_t parent, const Step &step) {
            std::optional<std::size_t> found;
            for (auto index : tree.nodes[parent].children) {
                const auto &node = tree.nodes[index];
                if (node.name != step.name || node.type != step.type || node.model_path != step.model_path) {
                    continue;
                }
                if (!step.row_keys.empty() && row_bindings(tree, index) != step.row_keys) {
                    continue;
                }
                if (found) {
                    return {};
                }
                found = index;
            }
            return found;
        }
    }

    LuiTab::Location LuiTab::locate(std::size_t index) const {
        Location location{generation, index, {}};
        std::vector<std::size_t> route;
        for (auto i = index; i; i = parents[i]) {
            route.push_back(i);
        }
        for (auto it = route.rbegin(); it != route.rend(); ++it) {
            const auto &node = preview.nodes[*it];
            const auto parent = parents[*it];
            Location::Step step{node.name, node.type, node.model_path, {}};
            if (preview.nodes[parent].type == "UIGrid") {
                step.row_keys = row_bindings(preview, *it);
                if (step.row_keys.empty()) {
                    location.complete = false;
                    break;
                }
            }
            if (!unique_child(preview, parent, step)) {
                location.complete = false;
                break;
            }
            location.path.push_back(std::move(step));
        }
        return location;
    }

    LuiTab::Snapshot LuiTab::snapshot() const {
        return {applied, edits, locate(selected)};
    }

    void LuiTab::remember() {
        if (undo.size() >= 64) {
            undo.erase(undo.begin());
        }
        undo.push_back(snapshot());
        redo.clear();
    }

    void LuiTab::advance_history() {
        auto &from = navigation == Navigation::undo ? undo : redo;
        auto &to = navigation == Navigation::undo ? redo : undo;
        to.push_back(snapshot());
        from.pop_back();
        navigation = Navigation::none;
    }

    void LuiTab::navigate(bool backwards) {
        auto &stack = backwards ? undo : redo;
        if (still || stack.empty() || task.valid()) {
            return;
        }
        active_edit.clear();
        drafts.clear();
        refresh_failure = {};
        navigation = backwards ? Navigation::undo : Navigation::redo;
        if (stack.back().inputs != applied) {
            overrides = stack.back().inputs;
            build(true);
            return;
        }
        const auto target = stack.back();
        advance_history();
        restore(target, true);
    }

    void LuiTab::restore(const Snapshot &state, bool same_inputs) {
        const auto resolve = [&](const Location &location) {
            if (location.generation == generation) {
                return std::pair{location.index, true};
            }
            std::size_t index = 0;
            for (const auto &step : location.path) {
                if (!same_inputs && !step.row_keys.empty()) {
                    return std::pair{index, false};
                }
                const auto child = unique_child(preview, index, step);
                if (!child) {
                    return std::pair{index, false};
                }
                index = *child;
            }
            return std::pair{index, location.complete};
        };
        const auto &original = outcome->execution.session->tree();
        for (const auto &[index, edit] : edits) {
            auto &node = preview.nodes[index];
            const auto &base = original.nodes[index];
            node.inputs = base.inputs;
            node.text = base.text;
            node.image = base.image;
        }
        edits.clear();
        selected = resolve(state.selection).first;
        reveal = true;
        property.clear();
        for (const auto &[previous, edit] : state.edits) {
            const auto [index, exact] = resolve(edit->location);
            if (!exact) {
                continue;
            }
            auto &node = preview.nodes[index];
            if (edit->value.apply(edit->base, node)) {
                edits.emplace(
                    index, std::make_shared<Edit>(locate(index), Appearance(original.nodes[index]), Appearance(node)));
            }
        }
        restore_failed = !lui::compute_layout(preview);
        if (restore_failed) {
            preview = original;
            edits.clear();
        }
        dirty = true;
    }

    void LuiTab::build(bool refresh) {
        stop_animation();
        refreshing = refresh;
        active_edit.clear();
        if (!refresh) {
            undo.clear();
            redo.clear();
            navigation = Navigation::none;
        }
        refresh_failure = {};
        if (!refresh) {
            overrides.clear();
            drafts.clear();
        }
        application::LuaRequest request{asset.asset_id, {}, asset};
        lui::Construction construction;
        construction.overrides = overrides;
        const auto &io = ImGui::GetIO();
        construction.mouse_input = io.MouseSource == ImGuiMouseSource_Mouse && ImGui::IsMousePosValid() &&
            (io.MouseClickedTime[0] >= 0 || io.MouseClickedTime[1] >= 0);
        task = requests.launch("desktop.lui-build",
            [services = services, source = source, request = std::move(request), construction](
                jobs::TaskContext &context) -> tasks::Result<std::shared_ptr<Outcome>> {
            auto result = std::make_shared<Outcome>();
            if (application::execute_lua(services.workspace.catalog,
                    services.sources.memory,
                    services.sources.dictionary,
                    source,
                    request,
                    {{}, std::nullopt, construction},
                    result->execution,
                    result->failure,
                    context.stop_token()) &&
                !application::read_lui_images(services.workspace.catalog,
                    source,
                    result->execution,
                    result->execution.session->tree(),
                    result->images,
                    result->failure,
                    context.stop_token())) {
                result->execution.session.reset();
            }
            return result;
        });
    }

    void LuiTab::poll() {
        if (!task.valid() || !task.ready()) {
            return;
        }
        auto result = task.get();
        task = {};
        std::shared_ptr<Outcome> next;
        if (result) {
            next = std::move(result).value();
        } else {
            next = std::make_shared<Outcome>();
            next->failure = result.error();
        }
        drafts.clear();
        if (refreshing && !next->execution.session) {
            refresh_failure = next->failure;
            overrides = applied;
            navigation = Navigation::none;
            return;
        }
        std::optional<Snapshot> target;
        const bool navigating = navigation != Navigation::none;
        if (refreshing) {
            if (navigating) {
                target = navigation == Navigation::undo ? undo.back() : redo.back();
                advance_history();
            } else {
                remember();
                target = undo.back();
            }
        }
        ++generation;
        scope_node = 0;
        sample_dirty = false;
        edits.clear();
        restore_failed = false;
        if (next->execution.session) {
            const auto &fields = next->execution.session->parameters();
            std::erase_if(overrides, [&](const auto &pair) {
                return !fields.contains(pair.first);
            });
        }
        applied = overrides;
        outcome = std::move(next);
        preparing.cancel();
        preparing = {};
        canvas.reset();
        pending_canvas.reset();
        dirty = false;
        preview = {};
        effects.reset();
        pointer_frame.reset();
        hovered.reset();
        pressed.reset();
        pointer_tracks.clear();
        effect_time = effect_end = 0;
        frozen = false;
        if (!refreshing) {
            zoom = 1;
            pan = {};
        }
        reveal = false;
        parents.clear();
        if (outcome->execution.session) {
            const auto &tree = outcome->execution.session->tree();
            preview = tree;
            for (const auto &clip : tree.animations) {
                if (!clip.automatic || clip.segments.empty()) {
                    continue;
                }
                effect_end = std::max(effect_end, clip.trigger + clip.duration);
                if (std::ranges::any_of(clip.segments, [](const auto &key) {
                    return key.period > 0 && key.repetitions < 0;
                })) {
                    effect_end = std::numeric_limits<double>::infinity();
                }
            }
            if (effect_end > 0) {
                effects = tree;
            }
            if (!background) {
                background = tree.nodes.front().type == "UIMenu" ? Background::dark : Background::transparent;
            }
            parents.resize(tree.nodes.size());
            for (std::size_t i = 0; i < tree.nodes.size(); ++i) {
                for (auto child : tree.nodes[i].children) {
                    parents[child] = i;
                }
            }
        }
        selected = 0;
        if (target) {
            restore(*target, navigating && target->inputs == applied);
        }
        property.clear();
        focus_history = !outcome->execution.session;
    }

    void LuiTab::draw(const std::string &language) {
        const auto text = [&](const char *k) {
            return localization::translate(k, language);
        };
        ImGui::BeginChild("##lui", {}, ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::BeginDisabled(task.valid());
        if (ImGui::Button(text("ui.Lui.build").c_str())) {
            build();
        }
        const auto history_button = [&](bool backwards) {
            ImGui::SameLine();
            ImGui::BeginDisabled(still.has_value() || (backwards ? undo.empty() : redo.empty()));
            if (ImGui::Button(text(backwards ? "ui.Lui.undo" : "ui.Lui.redo").c_str())) {
                navigate(backwards);
            }
            ImGui::EndDisabled();
        };
        history_button(true);
        history_button(false);
        ImGui::EndDisabled();
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !ImGui::GetIO().WantTextInput &&
            !ImGui::IsAnyItemActive()) {
            if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z)) {
                navigate(true);
            }
            if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y)) {
                navigate(false);
            }
        }
        if (restore_failed) {
            line(text("ui.Lui.restoreFailed"));
        }
        if (effects || still) {
            ImGui::SameLine();
            if (ImGui::Button(text(frozen ? "ui.Lui.resumeAll" : "ui.Lui.freezeAll").c_str())) {
                frozen = !frozen;
            }
        }
        if (effects) {
            ImGui::SameLine();
            if (ImGui::Checkbox(text("ui.Lui.effects").c_str(), &effects_enabled)) {
                sample_dirty = true;
            }
            if (effects_enabled && !frozen && effect_time < effect_end && canvas && !dirty && !preparing.valid() &&
                !pending_canvas) {
                effect_time = std::min(effect_end, effect_time + ImGui::GetIO().DeltaTime * 1000.);
                sample_dirty = true;
            }
        }
        if (still) {
            ImGui::SameLine();
            if (ImGui::Button(text("ui.Lui.stopPreview").c_str())) {
                stop_animation();
            }
            if (still && playing && !frozen && canvas && !dirty && !preparing.valid() && !pending_canvas) {
                const auto duration = preview.animations[clip_index].duration;
                auto next = playhead + ImGui::GetIO().DeltaTime * 1000. * rate;
                if (next >= duration) {
                    if (looping && duration > 0) {
                        next = std::fmod(next, duration);
                    } else {
                        next = duration;
                        playing = false;
                    }
                }
                sample(next);
            }
        }
        if (task.valid()) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", text("ui.Lui.working").c_str());
        } else if (outcome && outcome->execution.session) {
            ImGui::SameLine();
            ImGui::TextDisabled("FF24   ·   %s   ·   %s",
                outcome->execution.session->tree().factory.c_str(),
                text("ui.Lui.built").c_str());
        }
        ImGui::Separator();
        if (!outcome) {
            ImGui::EndChild();
            return;
        }
        if (!refresh_failure.code.empty()) {
            line(localization::render(refresh_failure.message, language));
        }
        if (!outcome->failure.code.empty()) {
            line(localization::render(outcome->failure.message, language));
        }
        const auto &execution = outcome->execution;
        if (execution.session) {
            const auto &tree = preview;
            inspect(tree, language);
            if (!task.valid() && overrides != applied) {
                build(true);
            }
            details(execution.session->report(), &tree.nodes[selected], language);
        } else {
            details(execution.diagnostics, nullptr, language);
        }
        ImGui::EndChild();
    }

    /// @brief 仅在声明了模型路径的容器及其列表上汇总行，普通控件只展示自身订阅。
    void LuiTab::draw_bindings(const std::string &language) {
        const auto &nodes = preview.nodes;
        const auto &node = nodes[selected];
        const auto &fields = outcome->execution.session->parameters();
        auto owner = selected;
        if (node.type == "UIGrid" || std::ranges::any_of(node.children, [&](auto i) {
            return nodes[i].type == "UIGrid";
        })) {
            while (owner && nodes[owner].model_path.empty()) {
                owner = parents[owner];
            }
        }
        std::set<std::string> direct;
        for (const auto &[key, binding] : node.bindings) {
            if (fields.contains(key)) {
                direct.insert(key);
            }
        }
        std::map<unsigned, std::vector<std::string>> rows;
        std::string prefix;
        if (!nodes[owner].model_path.empty()) {
            prefix = "Model/Global." + nodes[owner].model_path + ".";
            for (auto it = fields.lower_bound(prefix); it != fields.end() && it->first.starts_with(prefix); ++it) {
                if (it->second.list_size) {
                    direct.insert(it->first);
                }
            }
            if (std::ranges::any_of(direct, [&](const auto &key) {
                return key.starts_with(prefix) && fields.at(key).list_size;
            })) {
                for (auto it = fields.lower_bound(prefix); it != fields.end() && it->first.starts_with(prefix); ++it) {
                    const auto &key = it->first;
                    unsigned index = 0;
                    const auto end = key.data() + key.size();
                    const auto [p, ec] = std::from_chars(key.data() + prefix.size(), end, index);
                    if (ec == std::errc{} && p != end && *p == '.') {
                        rows[index].push_back(key);
                        direct.erase(key);
                    }
                }
            }
        }
        const auto tr = [&](const char *key) {
            return localization::translate(key, language);
        };
        if (direct.empty() || !ImGui::CollapsingHeader(tr("ui.Lui.bindings").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            return;
        }
        std::map<std::string, std::vector<std::size_t>> consumers;
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            for (const auto &[key, binding] : nodes[i].bindings) {
                auto &indices = consumers[key];
                if (indices.empty() || indices.back() != i) {
                    indices.push_back(i);
                }
            }
        }
        auto field = [&](const std::string &key) {
            const auto &param = fields.at(key);
            const auto found = overrides.find(key);
            const bool edited = found != overrides.end();
            const auto *value = edited ? &found->second : (param.original ? &*param.original : nullptr);
            ImGui::PushID(key.c_str());
            const auto &targets = consumers[key];
            const auto label = key.substr(key.rfind('.') + 1);
            const float column = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x * 0.36f;
            ImGui::AlignTextToFramePadding();
            if (targets.size() > 1) {
                ImGui::Text("%s  (%zu)", label.c_str(), targets.size());
            } else {
                ImGui::TextUnformatted(label.c_str());
            }

            if (ImGui::IsItemHovered()) {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted(key.c_str());
                for (auto i : targets) {
                    const auto [begin, end] = nodes[i].bindings.equal_range(key);
                    for (auto it = begin; it != end; ++it) {
                        const auto &b = it->second;
                        ImGui::Text("#%zu  %s  %s  %s  %s",
                            i,
                            nodes[i].name.c_str(),
                            b.property.c_str(),
                            b.source.c_str(),
                            b.path.c_str());
                    }
                }
                ImGui::EndTooltip();
            }
            if (ImGui::GetItemRectSize().x < column - ImGui::GetCursorPosX()) {
                ImGui::SameLine(column);
            }
            const float width = ImGui::GetContentRegionAvail().x;
            const float reset = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x;
            ImGui::SetNextItemWidth(std::max(60.f, width - reset));
            if (param.list_size) {
                int count = value && std::holds_alternative<double>(*value)
                    ? static_cast<int>(std::clamp(std::get<double>(*value), 0., 2048.))
                    : 0;
                auto &draft = drafts.try_emplace(key, std::to_string(count)).first->second;
                ImGui::SetNextItemWidth(std::max(36.f, width - 3 * reset));
                const bool done = ImGui::InputText(
                    "##size", &draft, ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_EnterReturnsTrue);
                if (done || ImGui::IsItemDeactivatedAfterEdit()) {
                    int size = 0;
                    auto [end, ec] = std::from_chars(draft.data(), draft.data() + draft.size(), size);
                    if (ec == std::errc{} && end == draft.data() + draft.size()) {
                        overrides[key] = static_cast<double>(std::clamp(size, 0, 2048));
                    }
                    drafts.erase(key);
                }
                for (int step : {-1, 1}) {
                    ImGui::SameLine();
                    ImGui::BeginDisabled(count + step < 0 || count + step > 2048);
                    if (ImGui::Button(step < 0 ? "-" : "+", ImVec2(ImGui::GetFrameHeight(), 0))) {
                        overrides[key] = static_cast<double>(count + step);
                    }
                    ImGui::EndDisabled();
                }
            } else if (param.original && std::holds_alternative<bool>(*param.original)) {
                bool v = std::get<bool>(std::holds_alternative<bool>(*value) ? *value : *param.original);
                if (ImGui::Checkbox("##bool", &v)) {
                    overrides[key] = v;
                }
            } else {
                const bool numeric = param.original && std::holds_alternative<double>(*param.original);
                auto [draft, inserted] = drafts.try_emplace(key);
                auto &s = draft->second;
                if (inserted && value) {
                    if (auto str = std::get_if<std::string>(value)) {
                        s = param.original ? *str : "\"" + *str + "\"";
                    } else if (auto number = std::get_if<double>(value)) {
                        s = std::format("{}", *number);
                    } else {
                        s = std::get<bool>(*value) ? "true" : "false";
                    }
                }
                const bool enter = ImGui::InputTextWithHint("##value",
                    param.original ? "" : tr("ui.Lui.literal").c_str(),
                    &s,
                    ImGuiInputTextFlags_EnterReturnsTrue);
                if (enter || ImGui::IsItemDeactivatedAfterEdit()) {
                    double number = 0;
                    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), number);
                    if ((numeric || !param.original) && ec == std::errc{} && end == s.data() + s.size() &&
                        std::isfinite(number)) {
                        overrides[key] = number;
                    } else if (numeric) {
                        drafts.erase(key);
                    } else if (!param.original && (s == "true" || s == "false")) {
                        overrides[key] = s == "true";
                    } else if (!param.original && s.empty()) {
                        overrides.erase(key);
                    } else {
                        overrides[key] = !param.original && s.size() >= 2 && s.front() == '"' && s.back() == '"'
                            ? s.substr(1, s.size() - 2)
                            : s;
                    }
                }
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(!edited);
            if (ImGui::Button("x", ImVec2(ImGui::GetFrameHeight(), 0))) {
                overrides.erase(key);
                drafts.erase(key);
            }
            ImGui::SetItemTooltip("%s", tr("ui.Lui.reset").c_str());
            ImGui::EndDisabled();
            ImGui::PopID();
        };
        for (bool size : {true, false}) {
            for (const auto &key : direct) {
                if (fields.at(key).list_size == size) {
                    field(key);
                }
            }
        }
        for (const auto &[index, keys] : rows) {
            if (ImGui::TreeNodeEx(reinterpret_cast<void *>(static_cast<std::size_t>(index) + 1),
                    ImGuiTreeNodeFlags_SpanAvailWidth,
                    "%s %u   (%zu)",
                    tr("ui.Lui.row").c_str(),
                    index,
                    keys.size())) {
                for (const auto &key : keys) {
                    field(key);
                }
                ImGui::TreePop();
            }
        }
        ImGui::Spacing();
    }

    void LuiTab::draw_properties(const std::string &language) {
        auto &node = preview.nodes[selected];
        const auto &original = outcome->execution.session->tree().nodes[selected];
        const auto tr = [&](const char *key) {
            return localization::translate(key, language);
        };
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##filter", tr("ui.Lui.filter").c_str(), &filter);
        const auto matches = [&](const std::string &label) {
            return filter.empty() || std::ranges::search(label, filter, [](unsigned char a, unsigned char b) {
                return std::tolower(a) == std::tolower(b);
            }).begin() != label.end();
        };
        const auto before_layout = node.inputs;
        const auto before_text = node.text;
        const auto before_image = node.image;
        std::string edit_key;
        if (!ImGui::IsAnyItemActive()) {
            active_edit.clear();
        }
        bool changed = false;
        bool group_match = false;
        // 属性描述由字段引用、构造值和类型编辑器组成。统一处理过滤、恢复和求值。
        const auto row = [&](const char *key, auto &value, const auto &initial, const auto &editor) {
            const auto label = tr(key);
            if (!group_match && !matches(label)) {
                return;
            }
            ImGui::PushID(key);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextWrapped("%s", label.c_str());
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            if (editor(value)) {
                edit_key = key;
                if (ImGui::IsItemActivated()) {
                    active_edit.clear();
                }
                changed = true;
            }
            ImGui::TableNextColumn();
            if (value != initial) {
                if (ImGui::SmallButton(tr("ui.Lui.revert").c_str())) {
                    value = initial;
                    changed = true;
                }
                ImGui::SetItemTooltip("%s", tr("ui.Lui.reset").c_str());
            }
            ImGui::PopID();
        };
        const auto check = [](bool &v) {
            return ImGui::Checkbox("##v", &v);
        };
        const auto number = [](float &v) {
            return ImGui::DragFloat("##v", &v, 0.25f, 0, 2048, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        };
        const auto choice = [&](std::string &value,
                                std::initializer_list<std::pair<const char *, const char *>> choices) {
            const char *current = choices.begin()->second;
            for (auto [v, k] : choices) {
                if (v == value) {
                    current = k;
                }
            }
            bool edited = false;
            if (ImGui::BeginCombo("##v", tr(current).c_str())) {
                for (auto [v, k] : choices) {
                    if (ImGui::Selectable(tr(k).c_str(), value == v)) {
                        value = v;
                        edited = true;
                    }
                }
                ImGui::EndCombo();
            }
            return edited;
        };
        const auto resource = [&](auto &value, const auto &items) {
            bool edited = false;
            const auto caption = value ? std::format("0x{:016x}", *value) : tr("ui.Lui.unset");
            if (ImGui::BeginCombo("##v", caption.c_str(), ImGuiComboFlags_HeightLarge)) {
                if (ImGui::IsWindowAppearing()) {
                    resource_filter.clear();
                }
                ImGui::SetNextItemWidth(-1);
                ImGui::InputTextWithHint("##find", tr("ui.Lui.resourceSearch").c_str(), &resource_filter);
                if constexpr (requires { items.begin()->second.ref; }) {
                    std::string_view hex = resource_filter;
                    if (hex.starts_with("0x") || hex.starts_with("0X")) {
                        hex.remove_prefix(2);
                    }
                    std::uint64_t bits = 0;
                    const auto parsed = std::from_chars(hex.data(), hex.data() + hex.size(), bits, 16);
                    if (hex.size() == 16 && parsed.ec == std::errc{} && parsed.ptr == hex.data() + hex.size() &&
                        !items.contains(bits)) {
                        if (ImGui::Selectable(std::format("Image  0x{:016x}", bits).c_str())) {
                            value = bits;
                            edited = true;
                        }
                    }
                }
                // 用源树中首个引用者辅助辨认，无需名称库，也不把控件名当成资产名。
                std::map<std::uint64_t, std::string> consumers;
                for (const auto &item : outcome->execution.session->tree().nodes) {
                    const auto key = [&] {
                        if constexpr (requires { items.begin()->second.ref; }) {
                            return item.image.key;
                        } else {
                            return item.text.font;
                        }
                    }();
                    if (key && !item.name.empty()) {
                        consumers.try_emplace(*key, item.name);
                    }
                }
                for (const auto &[id, data] : items) {
                    if constexpr (requires { data.ref; }) {
                        if (!data.ref) {
                            continue;
                        }
                    }
                    const auto description = std::format("0x{:016x}   {}", id, consumers[id]);
                    if (!resource_filter.empty() &&
                        std::ranges::search(description, resource_filter, [](unsigned char a, unsigned char b) {
                        return std::tolower(a) == std::tolower(b);
                    }).begin() == description.end()) {
                        continue;
                    }
                    if (ImGui::Selectable(description.c_str(), value == id)) {
                        value = id;
                        edited = true;
                    }
                    if constexpr (requires { data.source; }) {
                        if (data.source) {
                            ImGui::SetItemTooltip("%u × %u", data.source->image.width, data.source->image.height);
                        }
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SetItemTooltip("%s", caption.c_str());
            return edited;
        };
        auto &a = node.inputs;
        const auto &b = original.inputs;
        auto &text = node.text;
        const auto &base = original.text;
        auto &image = node.image;
        const auto &source_image = original.image;
        using G = lui::PropertyGroup;
        constexpr const char *labels[] = {"ui.Lui.textParams",
            "ui.Lui.font",
            "ui.Lui.image",
            "ui.Lui.slice",
            "ui.Lui.appearance",
            "ui.Lui.transform",
            "ui.Lui.layout"};
        for (auto group : lui::property_groups(node)) {
            const auto heading = tr(labels[static_cast<unsigned>(group)]);
            group_match = matches(heading);
            if (!filter.empty()) {
                ImGui::SetNextItemOpen(true);
            }
            if (!ImGui::CollapsingHeader(
                    heading.c_str(), group == G::slice || group == G::transform ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) {
                continue;
            }
            if (!ImGui::BeginTable(labels[static_cast<unsigned>(group)],
                    3,
                    ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) {
                continue;
            }
            ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.32f);
            ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.68f);
            ImGui::TableSetupColumn("reset", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 2.9f);
            switch (group) {
            case G::text: {
                auto value = std::pair(text.value, text.key);
                row("ui.Lui.content", value, std::pair(base.value, base.key), [&](auto &v) {
                    auto visible = v.second ? display_text(selected, language) : v.first;
                    if (ImGui::InputText("##v", &visible)) {
                        v.first = std::move(visible);
                        v.second.reset();
                        return true;
                    }
                    return false;
                });
                text.value = std::move(value.first);
                text.key = value.second;
                row("ui.Lui.upper", text.uppercase, base.uppercase, check);
                row("ui.Lui.wrap", text.wrap, base.wrap, check);
                row("ui.Lui.horizontal", text.horizontal, base.horizontal, [&](auto &v) {
                    return choice(v, {{"Left", "ui.Lui.left"}, {"Center", "ui.Lui.center"}, {"Right", "ui.Lui.right"}});
                });
                row("ui.Lui.vertical", text.vertical, base.vertical, [&](auto &v) {
                    return choice(v, {{"Top", "ui.Lui.top"}, {"Middle", "ui.Lui.center"}, {"Bottom", "ui.Lui.bottom"}});
                });
                break;
            }
            case G::font:
                row("ui.Lui.font", text.font, base.font, [&](auto &v) {
                    return resource(v, outcome->execution.text.fonts);
                });
                row("ui.Lui.size", text.size, base.size, number);
                row("ui.Lui.minimum", text.minimum, base.minimum, number);
                break;
            case G::image:
                row("ui.Lui.image", image.key, source_image.key, [&](auto &v) {
                    return resource(v, outcome->images);
                });
                row("ui.Lui.uMin", image.u_min, source_image.u_min, [](float &v) {
                    return ImGui::DragFloat("##v", &v, 0.002f);
                });
                row("ui.Lui.uMax", image.u_max, source_image.u_max, [](float &v) {
                    return ImGui::DragFloat("##v", &v, 0.002f);
                });
                row("ui.Lui.vMin", image.v_min, source_image.v_min, [](float &v) {
                    return ImGui::DragFloat("##v", &v, 0.002f);
                });
                row("ui.Lui.vMax", image.v_max, source_image.v_max, [](float &v) {
                    return ImGui::DragFloat("##v", &v, 0.002f);
                });
                row("ui.Lui.blend", image.blend, source_image.blend, [&](auto &v) {
                    return choice(
                        v, {{"", "ui.Lui.normal"}, {"multiply", "ui.Lui.multiply"}, {"addWithAlpha", "ui.Lui.add"}});
                });
                break;
            case G::slice: {
                row("ui.Lui.autoSlice", image.auto_slice, source_image.auto_slice, check);
                constexpr const char *edges[] = {"ui.Lui.left", "ui.Lui.right", "ui.Lui.top", "ui.Lui.bottom"};
                constexpr const char *ratios[] = {"ui.Lui.sliceL", "ui.Lui.sliceR", "ui.Lui.sliceT", "ui.Lui.sliceB"};
                for (int i = 0; i < 4; ++i) {
                    row(edges[i], image.margins[i], source_image.margins[i], number);
                    row(ratios[i], image.fractions[i], source_image.fractions[i], [](float &v) {
                        return ImGui::DragFloat("##v", &v, 0.002f, 0, 1, "%.3f", ImGuiSliderFlags_AlwaysClamp);
                    });
                }
                break;
            }
            case G::appearance:
                row("ui.Lui.visible", a.visible, b.visible, check);
                if (image.mask || source_image.mask_radius > 0) {
                    row("ui.Lui.roundMask", image.mask_radius, source_image.mask_radius, number);
                }
                row("ui.Lui.pixelGrid", image.grid_enabled, source_image.grid_enabled, check);
                if (image.grid_enabled) {
                    constexpr const char *dimensions[] = {
                        "ui.Lui.blockW", "ui.Lui.blockH", "ui.Lui.gutterW", "ui.Lui.gutterH"};
                    for (unsigned k = 0; k < 4; ++k) {
                        row(dimensions[k], image.grid_size[k], source_image.grid_size[k], [](int &v) {
                            return ImGui::DragInt("##v", &v, 1, 0, 255, "%d", ImGuiSliderFlags_AlwaysClamp);
                        });
                    }
                    row("ui.Lui.gridContrast", image.grid_contrast, source_image.grid_contrast, [](float &v) {
                        return ImGui::SliderFloat("##v", &v, 0, 1, "%.3f", ImGuiSliderFlags_AlwaysClamp);
                    });
                }
                row("ui.Lui.color", a.rgb, b.rgb, [](auto &v) {
                    return ImGui::ColorEdit3("##v", v.data(), ImGuiColorEditFlags_NoLabel);
                });
                row("ui.Lui.brightness", a.brightness, b.brightness, [](float &v) {
                    return ImGui::SliderFloat("##v", &v, -1, 1, "%.3f", ImGuiSliderFlags_AlwaysClamp);
                });
                row("ui.Lui.alpha", a.alpha, b.alpha, [](double &v) {
                    constexpr double low = 0, high = 1;
                    return ImGui::SliderScalar(
                        "##v", ImGuiDataType_Double, &v, &low, &high, "%.3f", ImGuiSliderFlags_AlwaysClamp);
                });
                break;
            case G::layout: {
                // 保留近边。尺寸只是远边偏移的另一种输入方式，恢复时按当前父布局反算。
                const auto &rect = node.layout.rect;
                const auto &initial_rect = original.layout.rect;
                for (int axis = 0; axis < 2; ++axis) {
                    float size = axis == 0 ? rect.right - rect.left : rect.bottom - rect.top;
                    const auto previous = size;
                    const auto normal =
                        axis == 0 ? initial_rect.right - initial_rect.left : initial_rect.bottom - initial_rect.top;
                    row(axis == 0 ? "ui.Lui.width" : "ui.Lui.height", size, normal, [](float &v) {
                        return ImGui::DragFloat("##v", &v, 0.5f, 0, 0, "%.2f");
                    });
                    a.bounds[5 + axis * 2] += size - previous;
                }
                constexpr const char *bounds[] = {"ui.Lui.anchorL",
                    "ui.Lui.anchorR",
                    "ui.Lui.anchorT",
                    "ui.Lui.anchorB",
                    "ui.Lui.offsetL",
                    "ui.Lui.offsetR",
                    "ui.Lui.offsetT",
                    "ui.Lui.offsetB"};
                for (int i = 0; i < 8; ++i) {
                    row(bounds[i], a.bounds[i], b.bounds[i], [i](double &v) {
                        return ImGui::DragScalar(
                            "##v", ImGuiDataType_Double, &v, i < 4 ? 0.002f : 0.5f, nullptr, nullptr, "%.3f");
                    });
                    a.written[i] = b.written[i] || a.bounds[i] != b.bounds[i];
                }
                break;
            }
            case G::transform:
                for (unsigned axis = 0; axis < 2; ++axis) {
                    const unsigned shift = axis * 2;
                    auto pivot = (a.pivot_flags >> shift) & 3u;
                    const auto normal = (b.pivot_flags >> shift) & 3u;
                    row(axis ? "ui.Lui.pivotY" : "ui.Lui.pivotX", pivot, normal, [&](unsigned &v) {
                        const char *options[] = {axis ? "ui.Lui.top" : "ui.Lui.left",
                            "ui.Lui.center",
                            axis ? "ui.Lui.bottom" : "ui.Lui.right",
                            "ui.Lui.unset"};
                        bool edit = false;
                        if (ImGui::BeginCombo("##v", tr(options[v]).c_str())) {
                            for (unsigned i = 0; i < 3; ++i) {
                                if (ImGui::Selectable(tr(options[i]).c_str(), i == v)) {
                                    v = i;
                                    edit = true;
                                }
                            }
                            ImGui::EndCombo();
                        }
                        return edit;
                    });
                    a.pivot_flags = (a.pivot_flags & ~(3u << shift)) | (pivot << shift);
                }
                row("ui.Lui.scale", a.scale, b.scale, [](auto &v) {
                    return ImGui::DragFloat2("##v", v.data(), 0.01f);
                });
                row("ui.Lui.rotation", a.rotation_degrees, b.rotation_degrees, [](float &v) {
                    return ImGui::DragFloat("##v", &v, 0.5f);
                });
                break;
            }
            ImGui::EndTable();
        }
        if (changed) {
            if (lui::compute_layout(preview)) {
                if (edit_key.empty() || active_edit != edit_key || active_node != selected) {
                    remember();
                }
                active_edit = ImGui::IsAnyItemActive() ? edit_key : std::string{};
                active_node = selected;
                edits[selected] = std::make_shared<Edit>(locate(selected), Appearance(original), Appearance(node));
                dirty = true;
            } else {
                node.inputs = before_layout;
                node.text = before_text;
                node.image = before_image;
                lui::compute_layout(preview);
            }
        }
    }

    void LuiTab::inspect(const lui::WidgetTree &tree, const std::string &language) {
        const auto text = [&](const char *k) {
            return localization::translate(k, language);
        };
        const auto height = std::max(ImGui::GetFrameHeight() * 5, ImGui::GetContentRegionAvail().y * 0.63f);
        if (ImGui::BeginTable("##instance-layout", 3, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("tree", ImGuiTableColumnFlags_WidthStretch, 0.23f);
            ImGui::TableSetupColumn("canvas", ImGuiTableColumnFlags_WidthStretch, 0.48f);
            ImGui::TableSetupColumn("inspector", ImGuiTableColumnFlags_WidthStretch, 0.29f);
            ImGui::TableNextColumn();
            ImGui::Text("%s  %zu", text("ui.Lui.tree").c_str(), tree.nodes.size());
            ImGui::BeginChild("hierarchy", {0, height}, 0, ImGuiWindowFlags_HorizontalScrollbar);
            hierarchy(tree, selected, property, parents, reveal);
            reveal = false;
            ImGui::EndChild();
            ImGui::TableNextColumn();
            const auto use_effects = effects && effects_enabled;
            if (use_effects && (sample_dirty || dirty || pending_canvas || preparing.valid())) {
                if (!lui::sample_effects(tree, effect_time, still ? &tree.animations[clip_index] : nullptr, *effects)) {
                    effects_enabled = false;
                    animation_error = true;
                }
            }
            draw_canvas(compose_pointer(effects && effects_enabled ? *effects : tree), language, height);
            ImGui::TableNextColumn();
            ImGui::BeginChild("inspector", {0, height + ImGui::GetFrameHeightWithSpacing()});
            ImGui::TextWrapped("%s  ·  %s", tree.nodes[selected].name.c_str(), tree.nodes[selected].type.c_str());
            ImGui::PushID(static_cast<int>(selected));
            ImGui::BeginChild("values");
            std::optional<std::size_t> pick;
            ImGui::BeginDisabled(task.valid());
            visual_properties(language);
            ImGui::EndDisabled();
            const auto &node = tree.nodes[selected];
            drawing_status(node, language, pick);
            if (still) {
                animation_details(language);
            }
            ImGui::BeginDisabled(task.valid() || still.has_value());
            draw_bindings(language);
            draw_properties(language);
            ImGui::EndDisabled();
            if (ImGui::CollapsingHeader(text("ui.Lui.computed").c_str())) {
                std::vector<std::size_t> path;
                for (auto index = selected; index; index = parents[index]) {
                    path.push_back(index);
                }
                std::string breadcrumb = tree.nodes.front().name;
                for (auto it = path.rbegin(); it != path.rend(); ++it) {
                    breadcrumb += "  /  " + tree.nodes[*it].name;
                }
                ImGui::TextWrapped("%s", breadcrumb.c_str());
                ImGui::SetItemTooltip("%s", breadcrumb.c_str());
                const auto &layout = node.layout;
                const auto &r = layout.rect;

                ImGui::Text("X %.2f    Y %.2f", r.left, r.top);
                ImGui::Text("W %.2f    H %.2f", r.right - r.left, r.bottom - r.top);
                ImGui::TextWrapped("Alpha %.3f   ·   %s",
                    layout.alpha,
                    text(layout.visible ? "ui.Lui.visible" : "ui.Lui.hidden").c_str());
                if (ImGui::TreeNode(text("ui.Lui.corners").c_str())) {
                    for (const auto &point : layout.corners) {
                        ImGui::Text("(%.2f, %.2f)", point.x, point.y);
                    }
                    ImGui::TreePop();
                }
                if (std::ranges::find(node.inputs.written, false) != node.inputs.written.end()) {
                    ImGui::TextWrapped("%s", text("ui.Lui.defaults").c_str());
                }
                image_properties(node, language);
            }
            if (ImGui::CollapsingHeader(text("ui.Lui.history").c_str())) {
                if (ImGui::BeginTable("properties",
                        2,
                        ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
                    // 相同字段只显示最后一次立即写入，完整调用顺序见下方来源。
                    for (std::string_view group : {"layout", "property", "lua"}) {
                        std::set<std::string_view> seen;
                        std::vector<const lui::WidgetCall *> rows;
                        for (auto it = node.history.rbegin(); it != node.history.rend(); ++it) {
                            if (it->group == group && seen.insert(it->method).second) {
                                rows.push_back(&*it);
                            }
                        }
                        if (rows.empty()) {
                            continue;
                        }
                        ImGui::TableNextColumn();
                        ImGui::TextDisabled("%s",
                            text(group == "layout"        ? "ui.Lui.layout"
                                    : group == "property" ? "ui.Lui.native"
                                                          : "ui.Lui.fields")
                                .c_str());
                        ImGui::TableNextColumn();
                        for (auto it = rows.rbegin(); it != rows.rend(); ++it) {
                            const auto &call = **it;
                            ImGui::TableNextColumn();
                            ImGui::PushID(&call);
                            if (ImGui::Selectable(call.method.c_str(),
                                    property == call.method,
                                    ImGuiSelectableFlags_SpanAllColumns)) {
                                property = property == call.method ? "" : call.method;
                                focus_history = true;
                            }
                            ImGui::SetItemTooltip("%s", call.method.c_str());
                            ImGui::PopID();
                            ImGui::TableNextColumn();
                            line(call.value);
                        }
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::EndChild();
            ImGui::PopID();
            ImGui::EndChild();
            ImGui::EndTable();
            if (pick) {
                selected = *pick;
                property.clear();
                reveal = true;
            }
        }
    }

    void LuiTab::details(const lui::ExecutionReport &report, const lui::WidgetNode *node, const std::string &language) {
        const auto text = [&](const char *k) {
            return localization::translate(k, language);
        };
        const auto label = [&](const lui::ModuleCall &call) -> const std::string & {
            if (call.asset_id == asset.asset_id) {
                return entry_label;
            }
            return call.path.empty() ? call.request : call.path;
        };
        // 匿名入口在执行报告中以 ID 保持身份。文件名只替换调用栈的显示文本。
        const auto stack = [&](std::string source) {
            if (!asset.asset_id.empty()) {
                const auto marker = "\n  " + asset.asset_id + ":";
                const auto display = "\n  " + entry_label + ":";
                for (auto pos = source.find(marker); pos != std::string::npos;
                    pos = source.find(marker, pos + display.size())) {
                    source.replace(pos, marker.size(), display);
                }
            }
            return source;
        };
        if (!ImGui::BeginTabBar("details")) {
            return;
        }
        const auto tab = [&](const char *key, auto content, bool focus = false) {
            if (ImGui::BeginTabItem(text(key).c_str(), nullptr, focus ? ImGuiTabItemFlags_SetSelected : 0)) {
                ImGui::BeginChild(key);
                content();
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
        };
        if (node) {
            tab("ui.Lui.history", [&] {
                if (!property.empty() && ImGui::SmallButton(text("ui.Lui.all").c_str())) {
                    property.clear();
                }
                for (const auto &call : node->history) {
                    if (property.empty() || property == call.method) {
                        line(call.method + "   " + call.value + stack(call.source));
                        ImGui::Separator();
                    }
                }
            }, focus_history);
        }
        tab("ui.Lui.references", [&] {
            for (const auto &call : report.modules) {
                const auto parent = std::ranges::find(report.modules, call.caller, &lui::ModuleCall::asset_id);
                const auto caller = parent == report.modules.end() ? std::string{} : label(*parent) + "  →  ";
                line(caller + label(call));
            }
            if (node) {
                for (const auto &call : node->history) {
                    if (call.group == "event" || call.group == "subscription" || call.group == "grid") {
                        line(call.method + "   " + call.value + stack(call.source));
                    }
                }
            }
        });
        tab("ui.Lui.factories", [&] {
            for (const auto &entry : report.entries) {
                const auto origin = std::ranges::find(report.modules, entry.asset_id, &lui::ModuleCall::asset_id);
                line(entry.kind + "   " + entry.field + "   " + entry.name);
                if (origin != report.modules.end()) {
                    ImGui::TextDisabled("%s", label(*origin).c_str());
                }
            }
        });
        if (node) {
            tab("ui.Lui.animation", [&] {
                ImGui::BeginDisabled(task.valid());
                animation_panel(language);
                ImGui::EndDisabled();
            });
            tab("ui.Lui.animationCalls", [&] {
                for (const auto &call : node->history) {
                    if (call.group == "sequence" || call.group == "request" || call.group == "state" ||
                        call.group == "tween") {
                        line(call.method + "   " + call.value + stack(call.source));
                    }
                }
            });
        }
        tab("ui.Lui.console", [&] {
            line(stack(report.traceback));
            const auto &failure = outcome->execution.names.failure;
            if (failure) {
                line(localization::render(failure->message, language));
            }
            for (const auto &call : report.calls) {
                line(call.symbol + "   " + call.action + stack(call.stack));
            }
        }, !node && focus_history);
        focus_history = false;
        ImGui::EndTabBar();
    }
}
