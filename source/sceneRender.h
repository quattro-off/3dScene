#pragma once

// Окно SDL3 с контекстом OpenGL 3.3 Core, Dear ImGui и орбитальной камерой.
// ЛКМ — вращение; СКМ — панорамирование; колесо — масштаб.
//
// Кадр: PollEvents → BeginFrame → виджеты панели → update(deltaTime) → камера →
// RenderScene → Present. Пока мышь над окном ImGui (io.WantCaptureMouse), камера
// не управляется. RunSceneDemo собирает кадры в цикл приложения.
//
// Зависимости: SDL3, glad, Dear ImGui (бэкенды SDL3 и OpenGL3), glScene.h.
// SDL_opengl.h не подключается: системные заголовки OpenGL конфликтовали бы
// с glad.

#include <SDL3/SDL.h>

#include <glad/gl.h>

#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"

#include "glScene.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace scene
{
    // Орбитальная камера: положение задаётся расстоянием до цели и углами
    // (yaw — вокруг вертикали, pitch — наклон).
    class OrbitCamera
    {
    public:
        // Стартовое положение (4, 3, 5), взгляд в начало координат.
        osg::Vec3d target{0.0, 0.0, 0.0};
        float distance = 7.0710678f;
        float yaw = 0.6747409f;
        float pitch = 0.4373370f;
        float fovy = 45.0f;                 // угол обзора по вертикали, градусы

        // Чувствительность управления и пределы изменения.
        float rotateSensitivity = 0.005f;
        float panSensitivity = 0.002f;
        float zoomSensitivity = 0.12f;
        float minDistance = 1.5f;
        float maxDistance = 30.0f;
        float minPitch = -1.55f;
        float maxPitch = 1.55f;

        // Положение камеры в мире.
        osg::Vec3d Position() const
        {
            const float cosPitch = std::cos(pitch);
            return target + osg::Vec3d(distance * std::sin(yaw) * cosPitch,
                                       distance * std::sin(pitch),
                                       distance * std::cos(yaw) * cosPitch);
        }

        // Матрица вида для рендерера: вверх — ось Y.
        glscene::Mat4 View() const
        {
            return glscene::LookAt(Position(), target, osg::Vec3d(0.0, 1.0, 0.0));
        }

        // Управление с мыши; allowMouseControl = false блокирует его.
        void Update(bool allowMouseControl)
        {
            const ImGuiIO& io = ImGui::GetIO();

            if (allowMouseControl && io.MouseDown[ImGuiMouseButton_Left] &&
                !io.MouseDown[ImGuiMouseButton_Middle])
            {
                yaw -= io.MouseDelta.x * rotateSensitivity;
                pitch -= io.MouseDelta.y * rotateSensitivity;
                pitch = std::clamp(pitch, minPitch, maxPitch);
            }

            if (allowMouseControl && io.MouseDown[ImGuiMouseButton_Middle])
            {
                // Смещение мыши переводится в мировое базисом камеры;
                // масштаб — от расстояния до цели.
                osg::Vec3d forward = target - Position();
                osg::Vec3d worldUp(0.0, 1.0, 0.0);
                osg::Vec3d right = forward ^ worldUp;
                osg::Vec3d up = right ^ forward;
                forward.normalize();
                right.normalize();
                up.normalize();

                const double scale = distance * panSensitivity;
                target = target + right * (-io.MouseDelta.x * scale)
                               + up * (io.MouseDelta.y * scale);
            }

            if (allowMouseControl && io.MouseWheel != 0.0f)
            {
                distance *= std::exp(-io.MouseWheel * zoomSensitivity);
                distance = std::clamp(distance, minDistance, maxDistance);
            }
        }
    };

    // Окно приложения: SDL3, контекст OpenGL, Dear ImGui и рендерер сцены.
    class SceneApp
    {
    public:
        // Настройки окна. width и height — при масштабе 1; умножаются на
        // масштаб содержимого дисплея (DPI). hidden — окно не показывается,
        // кадры собираются как обычно (сбор снимков).
        struct Config
        {
            const char* title = "3D scene";
            int width = 1280;
            int height = 800;
            bool hidden = false;
        };

        SceneApp() = default;
        SceneApp(const SceneApp&) = delete;
        SceneApp& operator=(const SceneApp&) = delete;

        // Ресурсы освобождает Shutdown(); в деструкторе контекста OpenGL
        // может уже не быть.
        ~SceneApp() = default;

        // Создаёт окно, контекст и ImGui. При ошибке возвращает false и
        // выводит её текст в stderr.
        bool Init(const Config& config = {})
        {
            config_ = config;

            if (!SDL_Init(SDL_INIT_VIDEO))
            {
                std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
                return false;
            }
            sdlInitialized_ = true;

            // Контекст OpenGL 3.3 Core со сглаживанием (MSAA ×4).
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
            SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
            SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
            SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
            SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
            SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);

            // Масштаб интерфейса: окно и элементы интерфейса увеличиваются на него.
            scale_ = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
            if (!(scale_ > 0.0f))
                scale_ = 1.0f;

            SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                                    SDL_WINDOW_HIGH_PIXEL_DENSITY;
            if (config_.hidden)
                flags |= SDL_WINDOW_HIDDEN;

            window_ = SDL_CreateWindow(config_.title,
                                       static_cast<int>(config_.width * scale_),
                                       static_cast<int>(config_.height * scale_),
                                       flags);
            if (window_ == nullptr)
            {
                std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
                return false;
            }

            context_ = SDL_GL_CreateContext(window_);
            if (context_ == nullptr)
            {
                std::fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
                return false;
            }
            SDL_GL_MakeCurrent(window_, context_);

            // Вертикальная синхронизация - без разрывов кадра; если она
            // недоступна, частоту ограничит задержка. Скрытое окно никто не
            // видит: его кадры не синхронизируются и не ограничиваются.
            if (!config_.hidden && !SDL_GL_SetSwapInterval(1))
                std::fprintf(stderr, "Vertical sync is not available: %s\n", SDL_GetError());
            frameRateLimited_ = !config_.hidden;

            const int version =
                gladLoadGL(reinterpret_cast<GLADloadfunc>(SDL_GL_GetProcAddress));
            if (GLAD_VERSION_MAJOR(version) < 3)
            {
                std::fprintf(stderr, "OpenGL 3.3 is not available (gladLoadGL: %d)\n", version);
                return false;
            }

            if (!InitImGui())
                return false;

            // Линии сцены — той же толщины в пикселях, что при масштабе 1.
            if (!renderer_.Init(kLineWidth * scale_))
                return false;

            if (!config_.hidden)
            {
                SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
                SDL_ShowWindow(window_);
            }
            return true;
        }

        // Освобождает ресурсы; после Init с ошибкой освобождает созданное.
        void Shutdown()
        {
            renderer_.Shutdown();

            if (imguiContext_ != nullptr)
            {
                ImGui_ImplOpenGL3_Shutdown();
                ImGui_ImplSDL3_Shutdown();
                ImGui::DestroyContext(imguiContext_);
                imguiContext_ = nullptr;
            }

            if (context_ != nullptr)
            {
                SDL_GL_DestroyContext(context_);
                context_ = nullptr;
            }
            if (window_ != nullptr)
            {
                SDL_DestroyWindow(window_);
                window_ = nullptr;
            }
            if (sdlInitialized_)
            {
                SDL_Quit();
                sdlInitialized_ = false;
            }
        }

        // Обрабатывает события, в том числе ввод ImGui. false — окно закрыто.
        bool PollEvents()
        {
            SDL_Event event;
            while (SDL_PollEvent(&event))
            {
                ImGui_ImplSDL3_ProcessEvent(&event);

                if (event.type == SDL_EVENT_QUIT)
                    return false;
                if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                    event.window.windowID == SDL_GetWindowID(window_))
                    return false;
            }
            return true;
        }

        // Окно свёрнуто: кадр можно пропустить.
        bool IsMinimized() const
        {
            return (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED) != 0;
        }

        // Начало кадра ImGui; после него вызываются виджеты панели.
        void BeginFrame()
        {
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
        }

        // Масштаб интерфейса (DPI).
        float Scale() const
        {
            return scale_;
        }

        glscene::Renderer& Renderer()
        {
            return renderer_;
        }

        // Текст подсказки управления в левом верхнем углу (под FPS); живёт, пока живёт приложение.
        void SetHint(const char* _hint)
        {
            hint_ = _hint;
        }

        // Строки статуса камеры в левом нижнем углу окна и отладочные строки Locomotion
        // в левом верхнем (под подсказкой). Задаются каждый кадр перед Present; рисуются
        // тем же шрифтом, что подсказка, на светлой полупрозрачной подложке - текст читается
        // и на тёмном полу, и на светлом фоне. Пустой список - ничего не рисуется.
        void SetStatusLines(const std::vector<std::string>& _lines)
        {
            statusLines_ = _lines;
        }

        void SetDebugLines(const std::vector<std::string>& _lines)
        {
            debugLines_ = _lines;
        }

        // 3D-сцена с орбитальной камерой: очистка кадра, сетка и то, что нарисует drawCallback
        // (примитивы glscene::Renderer).
        template <typename DrawCallback>
        void RenderScene(const OrbitCamera& camera, DrawCallback&& drawCallback)
        {
            RenderScene(camera.View(), camera.fovy * kDegToRad, std::forward<DrawCallback>(drawCallback));
        }

        // То же с произвольной камерой: матрица вида и вертикальный угол обзора в радианах
        // (камера игрока - source/playerCamera.h).
        template <typename DrawCallback>
        void RenderScene(const glscene::Mat4& _view, float _fovy, DrawCallback&& drawCallback)
        {
            RenderScene(_view, _fovy, 0.0f, std::forward<DrawCallback>(drawCallback));
        }

        // То же с высотой сетки: пол сцены на y = _gridHeight (floor_height WOS,
        // редактор scene3d_editor), а не на y = 0.
        template <typename DrawCallback>
        void RenderScene(const glscene::Mat4& _view, float _fovy, float _gridHeight, DrawCallback&& drawCallback)
        {
            int width = 0;
            int height = 0;
            SDL_GetWindowSizeInPixels(window_, &width, &height);
            if (width <= 0 || height <= 0)
                return;

            const glscene::Mat4 projection = glscene::Perspective(
                _fovy, static_cast<float>(width) / static_cast<float>(height),
                kNearPlane, kFarPlane);

            renderer_.Begin(_view, projection, width, height);
            renderer_.DrawGrid(kGridSlices, kGridSpacing, _gridHeight);
            drawCallback(renderer_);
            renderer_.End();
        }

        // Конец кадра: подписи сцены, FPS и подсказка управления — слоем под
        // окнами ImGui (панель закрывает их собой), затем вывод ImGui и смена
        // буферов.
        void Present()
        {
            ImGuiIO& io = ImGui::GetIO();
            ImDrawList* background = ImGui::GetBackgroundDrawList();

            // Подписи сцены — в пикселях кадра, ImGui работает в экранных единицах.
            const float scale = scale_;
            const ImVec2 framebufferScale = io.DisplayFramebufferScale;
            for (const glscene::Renderer::Label& label : renderer_.Labels())
            {
                const float x = label.x / framebufferScale.x;
                const float y = label.y / framebufferScale.y;
                const ImVec2 textSize = ImGui::CalcTextSize(label.text.c_str());
                background->AddText(
                    ImVec2(x - textSize.x * 0.5f, y - textSize.y - kLabelGap * scale),
                    ImColor(label.color.r, label.color.g, label.color.b, label.color.a),
                    label.text.c_str());
            }

            // FPS (цвет как у DrawFPS в raylib) и подсказка управления - одним
            // шрифтом.
            const int fps = static_cast<int>(io.Framerate + 0.5f);
            const ImColor fpsColor = fps < 15 ? ImColor(230.0f / 255.0f, 41.0f / 255.0f, 55.0f / 255.0f)
                                    : fps < 30 ? ImColor(255.0f / 255.0f, 161.0f / 255.0f, 0.0f)
                                               : ImColor(0.0f, 158.0f / 255.0f, 47.0f / 255.0f);
            char fpsText[32];
            std::snprintf(fpsText, sizeof(fpsText), "%d FPS", fps);

            ImGui::PushFont(nullptr, kHintFontSize);
            background->AddText(ImVec2(kOverlayMargin * scale, kOverlayMargin * scale),
                                fpsColor, fpsText);
            background->AddText(ImVec2(kOverlayMargin * scale, kHintOffsetY * scale),
                                ImColor(80.0f / 255.0f, 80.0f / 255.0f, 80.0f / 255.0f),
                                hint_);

            // Отладка Locomotion - под подсказкой; статус камеры - у нижнего края окна.
            // Строки заполняет приложение каждый кадр (источник строк - cameraStatus.h).
            // Шаг строк - в масштабе DPI, как шрифт (FontScaleDpi).
            const float lineStep = kOverlayLineStep * scale;
            DrawOverlayLines(background, debugLines_
                             , (kHintOffsetY + kHintFontSize + kOverlayGap) * scale);
            DrawOverlayLines(background, statusLines_
                             , io.DisplaySize.y - kOverlayMargin * scale
                               - static_cast<float>(statusLines_.size()) * lineStep);
            ImGui::PopFont();

            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            SDL_GL_SwapWindow(window_);
            LimitFrameRate();
        }

    private:
        // Одна группа строк оверлея: светлая полупрозрачная подложка и текст шрифтом подсказки.
        // _top - Y первой строки в экранных единицах; шаг строк - kOverlayLineStep в масштабе
        // DPI (шрифт масштабируется FontScaleDpi); пустая группа не рисуется.
        // Вызывается под PushFont(nullptr, kHintFontSize).
        void DrawOverlayLines(ImDrawList* _background, const std::vector<std::string>& _lines, float _top)
        {
            if (_lines.empty())
                return;

            constexpr float   kPad = 6.0f;         // отступ текста от краёв подложки
            const ImColor     textColor(70.0f / 255.0f, 74.0f / 255.0f, 82.0f / 255.0f, 1.0f);
            const float       x = kOverlayMargin * scale_;
            const float       lineStep = kOverlayLineStep * scale_;
            const float       lineHeight = kHintFontSize * scale_;

            // Подложка - по ширине самой длинной строки.
            float width = 0.0f;
            for (const std::string& line : _lines)
                width = std::max(width, ImGui::CalcTextSize(line.c_str()).x);

            const float height = static_cast<float>(_lines.size() - 1) * lineStep + lineHeight;
            _background->AddRectFilled(ImVec2(x - kPad * scale_, _top - kPad * scale_)
                                       , ImVec2(x + width + kPad * scale_, _top + height + kPad * scale_)
                                       , ImColor(1.0f, 1.0f, 1.0f, 0.8f));

            for (std::size_t i = 0; i < _lines.size(); ++i)
                _background->AddText(ImVec2(x, _top + static_cast<float>(i) * lineStep)
                                     , textColor, _lines[i].c_str());
        }

        // Контекст ImGui, стиль и шрифт.
        bool InitImGui()
        {
            IMGUI_CHECKVERSION();
            ImGui::CreateContext();
            imguiContext_ = ImGui::GetCurrentContext();

            ImGuiIO& io = ImGui::GetIO();
            // Без imgui.ini в рабочем каталоге: панель каждый раз у правого
            // верхнего угла.
            io.IniFilename = nullptr;

            // Тёмная палитра редактора (эталонный скриншот): тёмный фон,
            // синие полосы сворачиваемых секций, серые кнопки, синий
            // флажок. Базовая тёмная схема ImGui + переопределения цветов.
            ImGui::StyleColorsDark();
            ImGuiStyle& style = ImGui::GetStyle();
            style.Colors[ImGuiCol_WindowBg]      = ImVec4(0.10f, 0.10f, 0.12f, 1.00f);
            style.Colors[ImGuiCol_Header]        = ImVec4(0.10f, 0.17f, 0.33f, 1.00f);
            style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.14f, 0.22f, 0.42f, 1.00f);
            style.Colors[ImGuiCol_HeaderActive]  = ImVec4(0.17f, 0.27f, 0.50f, 1.00f);
            style.Colors[ImGuiCol_Button]        = ImVec4(0.26f, 0.26f, 0.28f, 1.00f);
            style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.34f, 0.34f, 0.37f, 1.00f);
            style.Colors[ImGuiCol_ButtonActive]  = ImVec4(0.40f, 0.40f, 0.44f, 1.00f);
            style.Colors[ImGuiCol_FrameBg]       = ImVec4(0.16f, 0.16f, 0.18f, 1.00f);
            style.Colors[ImGuiCol_CheckMark]     = ImVec4(0.35f, 0.60f, 0.95f, 1.00f);

            // Масштаб интерфейса (DPI) применяется один раз при старте: к
            // размерам элементов (ScaleAllSizes) и к шрифту (FontScaleDpi).
            // Базовый размер шрифта при этом остаётся при масштабе 1.
            style.ScaleAllSizes(scale_);
            style.FontScaleDpi = scale_;

            // Шрифт панели: латиница и кириллица (встроенный в ImGui шрифт
            // кириллицы не содержит). Файл лежит рядом с exe. Размер задаётся
            // явно: style.FontSizeBase до первого кадра ещё не определён.
            char fontPath[1024];
            std::snprintf(fontPath, sizeof(fontPath), "%s%s", SDL_GetBasePath(), kFontFile);
            if (SDL_GetPathInfo(fontPath, nullptr))
            {
                io.Fonts->AddFontFromFileTTF(fontPath, kFontSize, nullptr,
                                             io.Fonts->GetGlyphRangesCyrillic());
            }
            else
            {
                std::fprintf(stderr, "Font not found, using the default one: %s\n", fontPath);
                ImFontConfig config;
                config.SizePixels = kFontSize;
                io.Fonts->AddFontDefault(&config);
            }

            if (!ImGui_ImplSDL3_InitForOpenGL(window_, context_))
                return false;
            if (!ImGui_ImplOpenGL3_Init())
                return false;
            return true;
        }

        // Не быстрее kTargetFps кадров в секунду (как SetTargetFPS(60) в
        // raylib). Вертикальная синхронизация убирает разрывы кадра, но на
        // дисплее с частотой выше 60 Гц сама по себе частоту не ограничивает,
        // поэтому кадр, закончившийся раньше 1/60 с, дополняется задержкой.
        void LimitFrameRate()
        {
            if (frameRateLimited_)
            {
                const Uint64 elapsed = SDL_GetTicks() - frameStartTicks_;
                if (elapsed < kFrameTicks)
                    SDL_Delay(static_cast<Uint32>(kFrameTicks - elapsed));
            }
            frameStartTicks_ = SDL_GetTicks();
        }

        static constexpr const char* kFontFile = "Roboto-Medium.ttf";
        static constexpr float kFontSize = 16.0f;       // шрифт панели при масштабе интерфейса 1
        static constexpr int kTargetFps = 60;
        static constexpr Uint64 kFrameTicks = 1000 / kTargetFps;
        static constexpr int kGridSlices = 20;
        static constexpr float kGridSpacing = 1.0f;
        static constexpr float kNearPlane = 0.05f;
        static constexpr float kFarPlane = 500.0f;
        static constexpr float kLineWidth = 1.0f;
        static constexpr float kOverlayMargin = 20.0f;
        static constexpr float kHintOffsetY = 50.0f;
        static constexpr float kHintFontSize = 18.0f;
        static constexpr float kOverlayGap = 8.0f;                        // от подсказки до отладочных строк
        static constexpr float kOverlayLineStep = kHintFontSize + 4.0f;   // шаг строк оверлея
        static constexpr float kLabelGap = 4.0f;
        static constexpr float kDegToRad = 1.7453292519943295769236907684889e-2f;

        Config config_{};
        const char* hint_ = "LMB: rotate | MMB: pan | Mouse wheel: zoom";
        std::vector<std::string>   statusLines_;     // статус камеры: левый нижний угол
        std::vector<std::string>   debugLines_;      // отладка Locomotion: левый верхний угол
        SDL_Window* window_ = nullptr;
        SDL_GLContext context_ = nullptr;
        ImGuiContext* imguiContext_ = nullptr;
        glscene::Renderer renderer_;
        bool sdlInitialized_ = false;
        bool frameRateLimited_ = false;
        float scale_ = 1.0f;
        Uint64 frameStartTicks_ = 0;
    };
} // namespace scene

// Пустая панель ImGui — для RunSceneDemo без интерфейса.
struct NoPanel
{
    void Draw() const {}
};

// Цикл приложения: окно, камера и кадры. drawCallback(renderer) рисует
// 3D-сцену после сетки, guiCallback.Draw() — панель и её действия,
// updateCallback(deltaTime) — стадия обновления: шаг кадра в секундах по
// монотонному таймеру SDL, вызывается после панели и до камеры (физика и другие
// подсистемы сцены). Пока окно свёрнуто, кадры не считаются и обновление не
// вызывается. Возвращает false, если окно или контекст создать не удалось.
template <typename DrawCallback, typename GuiCallback, typename UpdateCallback>
inline bool RunSceneDemo(DrawCallback&& drawCallback, GuiCallback&& guiCallback,
                         UpdateCallback&& updateCallback)
{
    scene::SceneApp app;
    if (!app.Init())
        return false;

    scene::OrbitCamera camera;
    Uint64 previousFrameTicks = SDL_GetTicksNS();
    while (app.PollEvents())
    {
        if (app.IsMinimized())
        {
            SDL_Delay(10);
            // Время свёртки в шаг кадра после разворота не входит.
            previousFrameTicks = SDL_GetTicksNS();
            continue;
        }

        // Шаг кадра — по монотонному таймеру SDL, в секундах.
        const Uint64 frameTicks = SDL_GetTicksNS();
        const double deltaTime = static_cast<double>(frameTicks - previousFrameTicks) * 1.0e-9;
        previousFrameTicks = frameTicks;

        app.BeginFrame();
        guiCallback.Draw();
        updateCallback(deltaTime);

        // Пока мышь над окном ImGui, камера не управляется.
        camera.Update(!ImGui::GetIO().WantCaptureMouse);

        app.RenderScene(camera, drawCallback);
        app.Present();
    }

    app.Shutdown();
    return true;
}

// Цикл приложения без стадии обновления: drawCallback(renderer) рисует 3D-сцену
// после сетки, guiCallback.Draw() — панель и её действия.
// Возвращает false, если окно или контекст создать не удалось.
template <typename DrawCallback, typename GuiCallback>
inline bool RunSceneDemo(DrawCallback&& drawCallback, GuiCallback&& guiCallback)
{
    struct NoUpdate
    {
        void operator()(double) const {}
    };

    return RunSceneDemo(std::forward<DrawCallback>(drawCallback),
                        std::forward<GuiCallback>(guiCallback), NoUpdate{});
}

// Цикл приложения без панели и без стадии обновления: drawCallback(renderer)
// рисует 3D-сцену после сетки. Возвращает false, если окно или контекст создать
// не удалось.
template <typename DrawCallback>
inline bool RunSceneDemo(DrawCallback&& drawCallback)
{
    return RunSceneDemo(std::forward<DrawCallback>(drawCallback), NoPanel{});
}
