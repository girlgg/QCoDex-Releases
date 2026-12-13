#include "native_desktop.hpp"
#include "imgui_vulkan.hpp"
#include "offscreen_canvas.hpp"
#include "theme.hpp"
#include <SDL3/SDL.h>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_vulkan.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <Windows.h>
#include <dwmapi.h>
#include <unordered_map>

namespace qcodex::desktop {
    namespace {
        float native_scale(SDL_Window *window) {
            const float scale = window ? SDL_GetWindowDisplayScale(window) : 1.0F;
            return scale > 0.0F ? scale : 1.0F;
        }

        SDL_Rect startup_work_area(SDL_DisplayID &display) {
            float x = 0, y = 0;
            SDL_GetGlobalMouseState(&x, &y);
            const SDL_Point cursor{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y))};
            display = SDL_GetDisplayForPoint(&cursor);
            if (!display) {
                display = SDL_GetPrimaryDisplay();
            }
            SDL_Rect area{};
            if (display && (SDL_GetDisplayUsableBounds(display, &area) || SDL_GetDisplayBounds(display, &area)) &&
                area.w > 0 && area.h > 0) {
                return area;
            }
            return {0, 0, 1360, 860};
        }

        int startup_extent(int available, int preferred, int default_minimum, int native_minimum, float scale) {
            const double limit = available;
            if (preferred > 0) {
                return static_cast<int>(std::lround(std::clamp(static_cast<double>(preferred) * scale,
                    std::min(static_cast<double>(native_minimum), limit),
                    limit)));
            }
            const double ideal = std::max(available / 2.0, static_cast<double>(default_minimum) * scale);
            return static_cast<int>(std::lround(std::min(ideal, limit)));
        }

        SDL_Window *viewport_window(const ImGuiViewport &viewport) {
            const auto id = static_cast<SDL_WindowID>(reinterpret_cast<std::uintptr_t>(viewport.PlatformHandle));
            return id ? SDL_GetWindowFromID(id) : nullptr;
        }

        std::unique_ptr<ImTextureData> load_application_icon() {
            constexpr int size = 128;
            const auto icon = static_cast<HICON>(
                LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, size, size, LR_SHARED));
            ICONINFO source{};
            if (!icon || !GetIconInfo(icon, &source)) {
                return {};
            }
            auto texture = std::make_unique<ImTextureData>();
            texture->Create(ImTextureFormat_RGBA32, size, size);
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = size;
            info.bmiHeader.biHeight = -size;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            int lines = 0;
            if (const auto dc = GetDC(nullptr)) {
                lines = GetDIBits(dc, source.hbmColor, 0, size, texture->GetPixels(), &info, DIB_RGB_COLORS);
                ReleaseDC(nullptr, dc);
            }
            DeleteObject(source.hbmColor);
            DeleteObject(source.hbmMask);
            if (lines != size) {
                return {};
            }
            for (int index = 0; index < texture->GetSizeInBytes(); index += 4) {
                std::swap(texture->Pixels[index], texture->Pixels[index + 2]);
            }
            ImGui::RegisterUserTexture(texture.get());
            return texture;
        }

        void round_borderless_window(HWND hwnd) {
            const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
            DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
        }

        void install_tool_title_bar(SDL_Window *window, SDL_Rect &drag_region) {
            const auto hwnd = static_cast<HWND>(
                SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
            if (hwnd) {
                round_borderless_window(hwnd);
            }
            SDL_SetWindowHitTest(window, [](SDL_Window *, const SDL_Point *point, void *region) {
                return SDL_PointInRect(point, static_cast<const SDL_Rect *>(region)) ? SDL_HITTEST_DRAGGABLE
                                                                                     : SDL_HITTEST_NORMAL;
            }, &drag_region);
        }
    }

    struct NativeDesktop::State {
        explicit State(std::shared_ptr<vulkan::Context> context) : context(std::move(context)) {}
        ~State();

        bool initialize(Options, diagnostics::Failure &);
        static SDL_HitTestResult SDLCALL main_window_hit_test(SDL_Window *, const SDL_Point *, void *);
        static bool SDLCALL observe_window_resize(void *, MSG *);
        void remember_window_size(SDL_Point before);
        void update_appearance(bool dark);
        void set_viewport_scale(float);
        static float viewport_scale(ImGuiViewport *);
        static void changed_viewport(ImGuiViewport *);
        static State &current();
        static void create_viewport(ImGuiViewport *);
        static void destroy_viewport(ImGuiViewport *);
        static void render_viewport(ImGuiViewport *, void *);
        WindowPresentation::Draw make_frame(ImDrawData &, VkFormat);
        void finish_capture(const WindowPresentation::Draw &);
        void render(WindowPresentation &, ImDrawData &, diagnostics::Failure &);
        WindowPresentation *find_window(ImGuiID) const;
        VkPipeline pipeline(VkFormat);

        std::shared_ptr<vulkan::Context> context;
        std::shared_ptr<WindowPresentation::Monitor> monitor;
        /** @brief 原 viewport 可立即删除。提交退休前保留后端缓冲和 SDL 窗口，按依赖逆序释放。 */
        struct ClosingWindow {
            std::unique_ptr<WindowPresentation> presentation;
            ImGuiViewport host;

            ~ClosingWindow() {
                presentation.reset();
                detach_imgui_viewport(host);
                ImGui::GetPlatformIO().Platform_DestroyWindow(&host);
            }
        };
        std::vector<std::unique_ptr<ClosingWindow>> closing;
        std::unique_ptr<ImTextureData> icon;
        bool icon_attempted = false;
        SDL_Window *main_window = nullptr;
        HWND main_hwnd = nullptr;
        ImGuiContext *imgui = nullptr;
        std::unique_ptr<WindowPresentation> presentation;
        std::unique_ptr<OffscreenCanvas> canvas;
        Options options;
        SDL_Rect title_bar_drag{};
        SDL_Point preferred_size{};
        std::optional<SDL_Point> sizing_start;
        ImGuiStyle theme;
        float style_scale = 0.0F;
        // ImGui 接管浮窗时可以更换 viewport ID，平台 viewport 对象保持原身份。
        std::unordered_map<const ImGuiViewport *, std::unique_ptr<WindowPresentation>> windows;
        std::unordered_map<const ImGuiViewport *, SDL_Rect> tool_title_bars;
        std::unordered_map<const ImGuiViewport *, std::uint64_t> presented_floating;
        std::unordered_map<VkFormat, VkPipeline> pipelines;
        std::unordered_map<const ImGuiViewport *, std::vector<WindowPresentation::Prepare>> recorders;
        std::unordered_map<const ImGuiViewport *, std::shared_ptr<WindowPresentation::Capture>> captures;
        std::pair<const ImGuiViewport *, std::shared_ptr<GpuCapture>> gpu_capture;
        diagnostics::Failure viewport_failure;
        std::uint64_t frames = 0;
        std::vector<char> system_font;
        bool sdl = false;
        bool platform_backend = false;
        bool vulkan_backend = false;
    };

    NativeDesktop::State::~State() {
        if (main_hwnd) {
            SDL_SetWindowsMessageHook(nullptr, nullptr);
        }
        gpu_capture = {};
        if (imgui) {
            ImGui::SetCurrentContext(imgui);
        }
        canvas.reset();
        if (vulkan_backend) {
            ImGui::DestroyPlatformWindows();
        }
        closing.clear();
        presentation.reset();
        recorders.clear();
        for (const auto &[format, pipeline] : pipelines) {
            context->api().vkDestroyPipeline(context->device(), pipeline, nullptr);
        }
        if (vulkan_backend) {
            ImGui_ImplVulkan_Shutdown();
        }
        if (platform_backend) {
            ImGui_ImplSDL3_Shutdown();
        }
        if (imgui) {
            ImGui::DestroyContext(imgui);
        }
        if (main_window) {
            SDL_DestroyWindow(main_window);
        }
        if (sdl) {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }
    }

    bool NativeDesktop::State::initialize(Options requested, diagnostics::Failure &failure) {
        options = requested;
        if (options.offscreen) {
            canvas = std::make_unique<OffscreenCanvas>(context,
                VkExtent2D{static_cast<std::uint32_t>(options.width * options.pixel_ratio),
                    static_cast<std::uint32_t>(options.height * options.pixel_ratio)});
        } else {
            if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
                failure = {"desktop_start", SDL_GetError()};
                return false;
            }
            sdl = true;
            preferred_size = {options.width, options.height};
            SDL_DisplayID display = 0;
            const auto area = startup_work_area(display);
            const float display_scale = display ? SDL_GetDisplayContentScale(display) : 1.0F;
            const float scale = display_scale > 0.0F ? display_scale : 1.0F;
            constexpr SDL_Point default_minimum{1280, 720};
            const SDL_Point minimum{std::min(920, area.w), std::min(600, area.h)};
            const int width = startup_extent(area.w, preferred_size.x, default_minimum.x, minimum.x, scale);
            const int height = startup_extent(area.h, preferred_size.y, default_minimum.y, minimum.y, scale);
            const auto flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_BORDERLESS |
                SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;
            main_window = SDL_CreateWindow("QCoDex", width, height, flags);
            if (!main_window) {
                failure = {"desktop_window", SDL_GetError()};
                return false;
            }
            if (!SDL_SetWindowPosition(main_window, area.x + (area.w - width) / 2, area.y + (area.h - height) / 2)) {
                failure = {"desktop_window", SDL_GetError()};
                return false;
            }
            main_hwnd = static_cast<HWND>(SDL_GetPointerProperty(
                SDL_GetWindowProperties(main_window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
            if (main_hwnd) {
                // 圆角由 DWM 合成，SDL 窗口的客户区与命中测试仍使用原有坐标。
                round_borderless_window(main_hwnd);
                SDL_SetWindowsMessageHook(&observe_window_resize, this);
            }
            SDL_SetWindowMinimumSize(main_window, minimum.x, minimum.y);
            if (!SDL_SetWindowHitTest(main_window, &main_window_hit_test, this)) {
                failure = {"desktop_window", SDL_GetError()};
                return false;
            }
            monitor = WindowPresentation::start_monitor();
            presentation = WindowPresentation::open(context, *main_window, *monitor, failure);
            if (!presentation) {
                return false;
            }
        }
        IMGUI_CHECKVERSION();
        imgui = ImGui::CreateContext();
        auto &io = ImGui::GetIO();
        io.UserData = this;
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;
        if (main_window) {
            io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
        } else {
            io.DisplaySize = {static_cast<float>(options.width), static_cast<float>(options.height)};
            io.DisplayFramebufferScale = {options.pixel_ratio, options.pixel_ratio};
        }
        io.ConfigDpiScaleFonts = true;
        wchar_t windows_directory[MAX_PATH]{};
        if (GetWindowsDirectoryW(windows_directory, MAX_PATH) < MAX_PATH && windows_directory[0]) {
            const auto fonts = std::filesystem::path(windows_directory) / L"Fonts";
            std::ifstream input(fonts / L"msyh.ttc", std::ios::binary | std::ios::ate);
            if (!input) {
                input = std::ifstream(fonts / L"simsun.ttc", std::ios::binary | std::ios::ate);
            }
            if (input) {
                const auto size = input.tellg();
                if (size > 0 && size <= 64 * 1024 * 1024) {
                    system_font.resize(static_cast<std::size_t>(size));
                    input.seekg(0);
                    if (input.read(system_font.data(), size)) {
                        ImFontConfig config;
                        config.FontDataOwnedByAtlas = false;
                        io.FontDefault = io.Fonts->AddFontFromMemoryTTF(
                            system_font.data(), static_cast<int>(system_font.size()), ui::body_size, &config);
                    }
                }
            }
        }
        update_appearance(options.dark);
        if (main_window) {
            platform_backend = ImGui_ImplSDL3_InitForVulkan(main_window);
            if (!platform_backend) {
                failure = {"desktop_platform", "Unable to initialize the ImGui SDL3 platform."};
                return false;
            }
        }
        if (!load_imgui_vulkan(context->instance(), context->instance_loader(), main_window != nullptr)) {
            failure = {"desktop_vulkan", "Unable to load the ImGui Vulkan procedures."};
            return false;
        }

        ImGui_ImplVulkan_InitInfo info{};
        info.ApiVersion = VK_API_VERSION_1_3;
        info.Instance = context->instance();
        info.PhysicalDevice = context->physical_device();
        info.Device = context->device();
        info.QueueFamily = context->queue_family();
        info.Queue = context->queue();
        info.MinImageCount = 2;
        info.ImageCount = canvas ? 2u : std::max(2u, presentation->image_count());
        info.DescriptorPoolSize = 64;
        info.UseDynamicRendering = true;
        info.CheckVkResultFn = [](VkResult result) {
            if (result < 0) {
                vulkan::check(result, "Render ImGui workbench");
            }
        };
        auto &pipeline_info = info.PipelineInfoMain;
        const VkFormat main_format = canvas ? canvas->format() : presentation->surface_format().format;
        pipeline_info.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
        pipeline_info.PipelineRenderingCreateInfo = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        pipeline_info.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
        pipeline_info.PipelineRenderingCreateInfo.pColorAttachmentFormats = &main_format;
        vulkan_backend = ImGui_ImplVulkan_Init(&info);
        if (!vulkan_backend) {
            failure = {"desktop_vulkan", "Unable to initialize the ImGui Vulkan renderer."};
            return false;
        }
        auto &platform = ImGui::GetPlatformIO();
        if (main_window) {
            // SDL 处理 Windows 建议的跨屏窗口尺寸，ImGui 在宿主切换时更新字体与内容样式。
            platform.Platform_GetWindowDpiScale = &viewport_scale;
            platform.Platform_OnChangedViewport = &changed_viewport;
        }
        platform.Renderer_CreateWindow = &create_viewport;
        platform.Renderer_DestroyWindow = &destroy_viewport;
        platform.Renderer_SetWindowSize = nullptr;
        platform.Renderer_RenderWindow = &render_viewport;
        platform.Renderer_SwapBuffers = nullptr;
        if (main_window && !SDL_ShowWindow(main_window)) {
            failure = {"desktop_window", SDL_GetError()};
            return false;
        }
        return true;
    }

    void NativeDesktop::State::update_appearance(bool dark) {
        if (style_scale == 0.0F || options.dark != dark) {
            options.dark = dark;
            theme = ui::make_theme(dark);
            ImGui::GetStyle() = theme;
            style_scale = 0.0F;
        }
        set_viewport_scale(native_scale(main_window));
    }

    void NativeDesktop::State::set_viewport_scale(float scale) {
        if (style_scale != scale) {
            ui::apply_viewport_scale(theme, scale);
            style_scale = scale;
        }
    }

    float NativeDesktop::State::viewport_scale(ImGuiViewport *viewport) {
        if (auto *window = viewport_window(*viewport)) {
            return native_scale(window);
        }
        return viewport->DpiScale > 0.0F ? viewport->DpiScale : 1.0F;
    }

    void NativeDesktop::State::changed_viewport(ImGuiViewport *viewport) {
        current().set_viewport_scale(viewport->DpiScale);
    }

    bool SDLCALL NativeDesktop::State::observe_window_resize(void *userdata, MSG *message) {
        auto &self = *static_cast<State *>(userdata);
        if (message->hwnd == self.main_hwnd) {
            if (message->message == WM_SIZING && !self.sizing_start) {
                SDL_Point size{};
                if (SDL_GetWindowSize(self.main_window, &size.x, &size.y)) {
                    self.sizing_start = size;
                }
            } else if (message->message == WM_EXITSIZEMOVE && self.sizing_start) {
                self.remember_window_size(*self.sizing_start);
                self.sizing_start.reset();
            }
        }
        return true;
    }

    void NativeDesktop::State::remember_window_size(SDL_Point before) {
        if (SDL_GetWindowFlags(main_window) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)) {
            return;
        }
        SDL_Point size{};
        if (SDL_GetWindowSize(main_window, &size.x, &size.y) && (size.x != before.x || size.y != before.y)) {
            const float scale = native_scale(main_window);
            preferred_size = {
                static_cast<int>(std::lround(size.x / scale)), static_cast<int>(std::lround(size.y / scale))};
        }
    }

    SDL_HitTestResult SDLCALL NativeDesktop::State::main_window_hit_test(
        SDL_Window *window, const SDL_Point *point, void *user_data) {
        const auto &self = *static_cast<const State *>(user_data);
        const auto flags = SDL_GetWindowFlags(window);
        int width = 0;
        int height = 0;
        if ((flags & SDL_WINDOW_MAXIMIZED) == 0 && SDL_GetWindowSize(window, &width, &height)) {
            const int margin = std::max(5, static_cast<int>(std::ceil(5.0F * SDL_GetWindowDisplayScale(window))));
            const bool left = point->x < margin;
            const bool right = point->x >= width - margin;
            if (point->y < margin) {
                return left ? SDL_HITTEST_RESIZE_TOPLEFT : right ? SDL_HITTEST_RESIZE_TOPRIGHT : SDL_HITTEST_RESIZE_TOP;
            }
            if (point->y >= height - margin) {
                return left ? SDL_HITTEST_RESIZE_BOTTOMLEFT
                    : right ? SDL_HITTEST_RESIZE_BOTTOMRIGHT
                            : SDL_HITTEST_RESIZE_BOTTOM;
            }
            if (left || right) {
                return left ? SDL_HITTEST_RESIZE_LEFT : SDL_HITTEST_RESIZE_RIGHT;
            }
        }
        return SDL_PointInRect(point, &self.title_bar_drag) ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
    }

    NativeDesktop::State &NativeDesktop::State::current() {
        return *static_cast<State *>(ImGui::GetIO().UserData);
    }

    void NativeDesktop::State::create_viewport(ImGuiViewport *viewport) {
        auto &self = current();
        auto *window = viewport_window(*viewport);
        if (!window) {
            self.viewport_failure = {"desktop_window", SDL_GetError()};
            return;
        }
        const auto &monitors = ImGui::GetPlatformIO().Monitors;
        const auto *monitor = std::find_if(monitors.begin(), monitors.end(), [viewport](const auto &candidate) {
            return viewport->Pos.x + 48.0F > candidate.WorkPos.x &&
                viewport->Pos.x < candidate.WorkPos.x + candidate.WorkSize.x &&
                viewport->Pos.y + 24.0F > candidate.WorkPos.y &&
                viewport->Pos.y < candidate.WorkPos.y + candidate.WorkSize.y;
        });
        if (!monitors.empty() && monitor == monitors.end()) {
            const auto origin = monitors.front().WorkPos;
            SDL_SetWindowPosition(window, static_cast<int>(origin.x + 32), static_cast<int>(origin.y + 32));
            viewport->PlatformRequestMove = true;
        }
        if (const auto tool = self.tool_title_bars.find(viewport); tool != self.tool_title_bars.end()) {
            install_tool_title_bar(window, tool->second);
        }
        auto presentation = WindowPresentation::open(self.context, *window, *self.monitor, self.viewport_failure);
        if (!presentation) {
            return;
        }
        attach_imgui_viewport(*viewport);
        self.windows.emplace(viewport, std::move(presentation));
    }

    void NativeDesktop::State::destroy_viewport(ImGuiViewport *viewport) {
        auto &self = current();
        if (viewport == ImGui::GetMainViewport()) {
            self.presentation.reset();
        } else {
            if (const auto tool = self.tool_title_bars.find(viewport); tool != self.tool_title_bars.end()) {
                if (auto *window = viewport_window(*viewport)) {
                    SDL_SetWindowHitTest(window, nullptr, nullptr);
                }
                self.tool_title_bars.erase(tool);
            }
            if (const auto found = self.windows.find(viewport); found != self.windows.end()) {
                if (!found->second->drained()) {
                    if (auto *window = viewport_window(*viewport)) {
                        SDL_HideWindow(window);
                    }
                    // ImGui 接下来仍会调用平台销毁回调。移走用户数据，避免它提前释放原生窗口。
                    auto &pending = self.closing.emplace_back(std::make_unique<ClosingWindow>());
                    pending->presentation = std::move(found->second);
                    pending->host.RendererUserData = std::exchange(viewport->RendererUserData, nullptr);
                    pending->host.PlatformUserData = std::exchange(viewport->PlatformUserData, nullptr);
                    pending->host.PlatformHandle = std::exchange(viewport->PlatformHandle, nullptr);
                    pending->host.PlatformHandleRaw = std::exchange(viewport->PlatformHandleRaw, nullptr);
                }
                self.windows.erase(found);
            }
            self.presented_floating.erase(viewport);
            if (const auto found = self.captures.find(viewport); found != self.captures.end()) {
                found->second->failure = {"window_closed", "The screenshot window closed before recording"};
                self.captures.erase(found);
            }
            if (self.gpu_capture.first == viewport && self.gpu_capture.second) {
                self.gpu_capture.second->failure = {"window_closed", "The captured window closed before recording"};
                self.gpu_capture = {};
            }
        }
        detach_imgui_viewport(*viewport);
    }

    void NativeDesktop::State::render_viewport(ImGuiViewport *viewport, void *) {
        auto &self = current();
        if (!self.viewport_failure.code.empty()) {
            return;
        }
        const auto found = self.windows.find(viewport);
        if (found != self.windows.end()) {
            self.render(*found->second, *viewport->DrawData, self.viewport_failure);
        }
    }

    VkPipeline NativeDesktop::State::pipeline(VkFormat format) {
        if (format == presentation->surface_format().format) {
            return VK_NULL_HANDLE;
        }
        const auto found = pipelines.find(format);
        if (found != pipelines.end()) {
            return found->second;
        }
        const auto created = create_imgui_pipeline(format);
        pipelines.emplace(format, created);
        return created;
    }

    WindowPresentation *NativeDesktop::State::find_window(ImGuiID viewport) const {
        if (viewport == ImGui::GetMainViewport()->ID) {
            return presentation.get();
        }
        const auto found = windows.find(ImGui::FindViewportByID(viewport));
        return found == windows.end() ? nullptr : found->second.get();
    }

    WindowPresentation::Draw NativeDesktop::State::make_frame(ImDrawData &draw, VkFormat format) {
        const auto target_pipeline = canvas ? VK_NULL_HANDLE : pipeline(format);
        WindowPresentation::Draw frame;
        if (const auto found = captures.find(draw.OwnerViewport); found != captures.end()) {
            frame.capture = found->second;
        }
        if (gpu_capture.first == draw.OwnerViewport) {
            frame.gpu_capture = gpu_capture.second;
        }
        if (const auto found = recorders.find(draw.OwnerViewport); found != recorders.end()) {
            frame.prepare = [prepare = std::move(found->second)](VkCommandBuffer commands,
                                std::uint32_t slot,
                                const std::shared_ptr<const WindowPresentation::FrameCompletion> &completion) {
                for (const auto &record : prepare) {
                    record(commands, slot, completion);
                }
            };
        }
        frame.composite = [context = context, &draw, target_pipeline](VkCommandBuffer commands) {
            // ImGui 可在录制阶段提交字体纹理的上传工作。
            const std::lock_guard lock(context->submission_mutex());
            ImGui_ImplVulkan_RenderDrawData(&draw, commands, target_pipeline);
        };
        return frame;
    }

    void NativeDesktop::State::finish_capture(const WindowPresentation::Draw &frame) {
        if (frame.capture && (frame.capture->completion || !frame.capture->failure.code.empty())) {
            std::erase_if(captures, [&](const auto &entry) {
                return entry.second == frame.capture;
            });
        }
        if (frame.gpu_capture && frame.gpu_capture->finished()) {
            frame.gpu_capture->viewport = gpu_capture.first->ID;
            gpu_capture = {};
        }
    }

    void NativeDesktop::State::render(WindowPresentation &window, ImDrawData &draw, diagnostics::Failure &failure) {
        if (draw.DisplaySize.x <= 0 || draw.DisplaySize.y <= 0) {
            return;
        }
        auto frame = make_frame(draw, window.surface_format().format);
        bool presented = false;
        window.present(frame, presented, failure);
        if (frame.gpu_capture) {
            frame.gpu_capture->presented = presented;
        }
        if (presented) {
            if (&window == presentation.get()) {
                ++frames;
            } else {
                ++presented_floating[draw.OwnerViewport];
            }
        }
        finish_capture(frame);
    }

    NativeDesktop::NativeDesktop(std::unique_ptr<State> state) : state(std::move(state)) {}

    NativeDesktop::~NativeDesktop() = default;

    ImTextureData *NativeDesktop::application_icon() {
        if (!state->icon_attempted) {
            state->icon_attempted = true;
            state->icon = load_application_icon();
        }
        return state->icon.get();
    }

    std::unique_ptr<NativeDesktop> NativeDesktop::open(
        std::shared_ptr<vulkan::Context> context, Options options, diagnostics::Failure &failure) {
        auto state = std::make_unique<State>(std::move(context));
        try {
            if (!state->initialize(options, failure)) {
                return {};
            }
        } catch (const vulkan::Error &error) {
            failure = vulkan::failure(error);
            return {};
        }
        return std::unique_ptr<NativeDesktop>(new NativeDesktop(std::move(state)));
    }

    void NativeDesktop::process_events(
        bool &close_requested, const std::function<bool(std::uint32_t)> &close_floating) {
        if (state->canvas) {
            SDL_Delay(1);
            return;
        }
        SDL_Event event;
        if (!SDL_WaitEventTimeout(&event, 8)) {
            return;
        }
        do {
            if (event.type == SDL_EVENT_QUIT) {
                close_requested = true;
            }
            if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                if (event.window.windowID == SDL_GetWindowID(state->main_window)) {
                    close_requested = true;
                } else {
                    const auto handle = reinterpret_cast<void *>(static_cast<std::uintptr_t>(event.window.windowID));
                    if (const auto *viewport = ImGui::FindViewportByPlatformHandle(handle);
                        viewport && close_floating && close_floating(viewport->ID)) {
                        continue;
                    }
                }
            }
            ImGui_ImplSDL3_ProcessEvent(&event);
        } while (SDL_PollEvent(&event));
    }

    void NativeDesktop::begin_frame(bool dark) {
        state->recorders.clear();
        if (state->canvas) {
            state->canvas->collect();
        } else {
            state->presentation->collect_frames(state->viewport_failure);
        }
        for (const auto &[id, window] : state->windows) {
            if (!state->viewport_failure.code.empty() || !window->collect_frames(state->viewport_failure)) {
                break;
            }
        }
        std::erase_if(state->closing, [&](const auto &pending) {
            return state->viewport_failure.code.empty() &&
                pending->presentation->collect_frames(state->viewport_failure) && pending->presentation->drained();
        });
        ImGui_ImplVulkan_NewFrame();
        if (state->platform_backend) {
            ImGui_ImplSDL3_NewFrame();
        }
        state->update_appearance(dark);
        ImGui::NewFrame();
    }

    bool NativeDesktop::present(diagnostics::Failure &failure) {
        try {
            ImGui::Render();
            if (!state->viewport_failure.code.empty()) {
                failure = std::move(state->viewport_failure);
                return false;
            }
            if (state->canvas) {
                auto frame = state->make_frame(*ImGui::GetDrawData(), state->canvas->format());
                state->canvas->draw(frame);
                state->finish_capture(frame);
                return true;
            }
            state->render(*state->presentation, *ImGui::GetDrawData(), failure);
            if (!failure.code.empty()) {
                return false;
            }
            ImGui::UpdatePlatformWindows();
            ImGui::RenderPlatformWindowsDefault();
            if (!state->viewport_failure.code.empty()) {
                failure = std::move(state->viewport_failure);
                return false;
            }
            return true;
        } catch (const vulkan::Error &error) {
            failure = vulkan::failure(error);
            return false;
        }
    }

    void NativeDesktop::record_before_ui(std::uint32_t viewport, WindowPresentation::Prepare prepare) {
        if (const auto *owner = ImGui::FindViewportByID(viewport)) {
            state->recorders[owner].push_back(std::move(prepare));
        }
    }

    std::optional<std::uint32_t> NativeDesktop::next_frame_slot(std::uint32_t viewport) const {
        if (state->canvas) {
            return viewport == ImGui::GetMainViewport()->ID ? std::optional<std::uint32_t>{0} : std::nullopt;
        }
        if (const auto *window = state->find_window(viewport)) {
            return window->next_frame_slot();
        }
        return {};
    }

    std::shared_ptr<WindowPresentation::Capture> NativeDesktop::capture_window(std::uint32_t viewport) {
        const auto *owner = ImGui::FindViewportByID(viewport);
        if (!owner) {
            auto capture = std::make_shared<WindowPresentation::Capture>();
            capture->failure = {"window_closed", "No window is associated with the screenshot request"};
            return capture;
        }
        auto &capture = state->captures[owner];
        if (!capture) {
            capture = std::make_shared<WindowPresentation::Capture>();
        }
        return capture;
    }

    void NativeDesktop::cancel_capture(const std::shared_ptr<WindowPresentation::Capture> &capture) {
        if (capture) {
            std::erase_if(state->captures, [&](const auto &entry) {
                return entry.second == capture;
            });
        }
    }

    void NativeDesktop::capture_gpu_frame(std::uint32_t viewport, std::shared_ptr<GpuCapture> capture) {
        const auto *owner = ImGui::FindViewportByID(viewport);
        if (!owner) {
            capture->failure = {"window_closed", "No window is associated with the capture request"};
        } else {
            state->gpu_capture = {owner, std::move(capture)};
        }
    }

    void NativeDesktop::cancel_gpu_capture() {
        state->gpu_capture = {};
    }

    std::uint64_t NativeDesktop::main_frames() const {
        return state->canvas ? state->canvas->completed_frames() : state->frames;
    }

    std::uint64_t NativeDesktop::viewport_frames(std::uint32_t viewport) const {
        if (viewport == main_viewport()) {
            return main_frames();
        }
        const auto found = state->presented_floating.find(ImGui::FindViewportByID(viewport));
        return found == state->presented_floating.end() ? 0 : found->second;
    }

    std::uint32_t NativeDesktop::main_viewport() const {
        return ImGui::GetMainViewport()->ID;
    }

    std::size_t NativeDesktop::presented_floating_windows() const {
        return state->presented_floating.size();
    }

    NativeDesktop::PresentationStatus NativeDesktop::presentation_status() const {
        PresentationStatus status;
        if (state->presentation) {
            status.present_fences = state->context->info().present_fences;
            status.main_generation = state->presentation->generation();
            status.retired_chains = state->presentation->retired_count();
            for (const auto &[viewport, window] : state->windows) {
                status.retired_chains += window->retired_count();
            }
            for (const auto &pending : state->closing) {
                status.retired_chains += pending->presentation->retired_count();
            }
            status.closing_windows = state->closing.size();
        }
        return status;
    }

    bool NativeDesktop::resize(int width, int height, diagnostics::Failure &failure) {
        if (state->canvas) {
            try {
                const auto ratio = state->options.pixel_ratio;
                state->canvas = std::make_unique<OffscreenCanvas>(state->context,
                    VkExtent2D{static_cast<std::uint32_t>(width * ratio), static_cast<std::uint32_t>(height * ratio)});
                ImGui::GetIO().DisplaySize = {static_cast<float>(width), static_cast<float>(height)};
                return true;
            } catch (const vulkan::Error &error) {
                failure = vulkan::failure(error);
                return false;
            }
        }
        SDL_Point before{};
        SDL_GetWindowSize(state->main_window, &before.x, &before.y);
        if (!SDL_SetWindowSize(state->main_window, width, height)) {
            failure = {"window_size", SDL_GetError()};
            return false;
        }
        state->remember_window_size(before);
        return true;
    }


    void NativeDesktop::set_title_bar_drag_region(int left, int right, int height) {
        state->title_bar_drag = {left, 0, std::max(0, right - left), height};
    }

    void NativeDesktop::set_tool_title_bar(std::uint32_t id, int width, int height) {
        const auto *viewport = ImGui::FindViewportByID(id);
        if (!viewport || viewport == ImGui::GetMainViewport()) {
            return;
        }
        const auto [tool, inserted] = state->tool_title_bars.insert_or_assign(viewport, SDL_Rect{0, 0, width, height});
        if (inserted) {
            if (auto *window = viewport_window(*viewport)) {
                install_tool_title_bar(window, tool->second);
            }
        }
    }

    void NativeDesktop::raise_window(std::uint32_t id) {
        if (const auto *viewport = ImGui::FindViewportByID(id)) {
            if (auto *window = viewport_window(*viewport)) {
                SDL_RaiseWindow(window);
            }
        }
    }

    void NativeDesktop::minimize_main_window() {
        if (state->main_window) {
            SDL_MinimizeWindow(state->main_window);
        }
    }

    bool NativeDesktop::main_window_maximized() const {
        return state->main_window && (SDL_GetWindowFlags(state->main_window) & SDL_WINDOW_MAXIMIZED) != 0;
    }

    void NativeDesktop::toggle_main_window_maximized() {
        if (main_window_maximized()) {
            SDL_RestoreWindow(state->main_window);
        } else if (state->main_window) {
            SDL_MaximizeWindow(state->main_window);
        }
    }

    void NativeDesktop::raise_main_window() {
        SDL_RaiseWindow(state->main_window);
    }

    void NativeDesktop::preferred_main_window_size(int &width, int &height) const {
        width = state->preferred_size.x;
        height = state->preferred_size.y;
    }
}
