#pragma once

// Общие помощники тестов GUI: контекст ImGui без окна и OpenGL (headless)
// и хост сцены с панелями редактора (спецификация GUI v1.0 § 3, § 11).
// Хост стартует без скелета — как приложение: скелет загружает подсистема
// анимации через вкладку Animation (§ 11.3).

#include <ed/string.h>

#include <gtest/gtest.h>

#include <imgui.h>

#include <cmath>
#include <filesystem>
#include <memory>
#include <string>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "animation/animationPlayer.h"

#include "ragdoll/iRagdollPlugin.h"
#include "ragdoll/ragdollManager.h"
#include "ragdoll/ragdollProfile.h"
#include "ragdoll/ragdollTypes.h"
#include "ragdoll/skeletonAdapter.h"

#include "editorPanel.h"
#include "animationPanel.h"
#include "ragdollPanel.h"

#include "scene/Scene.h"

namespace test
{
    // Пути к skeleton.xml и к профилю typeV_human.xml: задаются в main()
    // из argv[1] и argv[2]; по умолчанию --- ../animations/skeleton.xml и
    // ../plugins/ragdoll/profiles/typeV_human.xml относительно рабочего
    // каталога (build/), как у приложения.
    ed::string& skeletonPath();
    ed::string& profilePath();

    inline std::string skeletonPathText()
    {
        return std::string(skeletonPath().c_str());
    }

    inline std::string profilePathText()
    {
        return std::string(profilePath().c_str());
    }

    // Каталог данных анимации --- каталог skeleton.xml (animations/): из него
    // вкладка Animation берёт список файлов скелета до первой загрузки.
    inline std::string animationDirectory()
    {
        return std::filesystem::path(skeletonPathText()).parent_path().string();
    }

    // Каталог данных приложения --- над каталогом анимации (корень
    // репозитория): в нём лежат plugins/ragdoll/profiles/.
    inline std::string dataDirectory()
    {
        return std::filesystem::path(animationDirectory()).parent_path().string();
    }

    // Поворот вокруг оси X, Y или Z на угол (радианы).
    inline osg::Quatd rot(char axis, double angle)
    {
        const double v[3] = {axis == 'x' ? 1.0 : 0.0,
                             axis == 'y' ? 1.0 : 0.0,
                             axis == 'z' ? 1.0 : 0.0};
        return osg::Quatd(angle, osg::Vec3d(v[0], v[1], v[2]));
    }

    // Две ориентации — одна и та же (кватернионы могут отличаться знаком).
    inline bool sameRotation(const osg::Quatd& a, const osg::Quatd& b)
    {
        return std::abs(a.w() * b.w() + a.x() * b.x() +
                        a.y() * b.y() + a.z() * b.z()) > 1.0 - 1e-12;
    }

    // Контекст ImGui без окна и бэкендов: NewFrame/Render работают, виджеты
    // рисуются в draw data (ImGui::GetDrawData). Шрифт по умолчанию —
    // кириллица в ProggyClean отсутствует, но на работу виджетов это не влияет.
    class ImGuiHeadless : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            ImGui::CreateContext();
            ImGuiIO& io = ImGui::GetIO();
            io.IniFilename = nullptr;          // не писать imgui.ini
            io.LogFilename = nullptr;
            io.DisplaySize = ImVec2(1600.0f, 900.0f);
            io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
            io.DeltaTime = 1.0f / 60.0f;

            // Атлас шрифтов строится бэкендом рендерера; без него ImGui
            // падает на ассерте при первом Text(). Собираем вручную.
            unsigned char* pixels = nullptr;
            int texWidth = 0, texHeight = 0;
            io.Fonts->GetTexDataAsRGBA32(&pixels, &texWidth, &texHeight);
        }

        void TearDown() override
        {
            ImGui::DestroyContext();
        }
    };

    // Хост сцены с инициализированным плагином Ragdoll и всеми панелями
    // редактора (GUI v1.0 § 3). Скелет не загружен — как у приложения на старте.
    class EditorFixture : public ImGuiHeadless
    {
    protected:
        void SetUp() override
        {
            ImGuiHeadless::SetUp();
            ASSERT_TRUE(host.initialize());
            ragdollPanel = std::make_unique<app::RagdollPanel>(host, dataDirectory());
            animationPanel = std::make_unique<app::AnimationPanel>(host, animationDirectory());
            animationPanel->attachRagdollPanel(*ragdollPanel);
            editor = std::make_unique<app::EditorPanel>(host);
            editor->attachRagdollPanel(*ragdollPanel);
            editor->attachAnimationPanel(*animationPanel);
        }

        void TearDown() override
        {
            // Панели ссылаются на хост — уничтожаем их раньше хоста
            // (порядок объявления членов ниже это обеспечивает).
            editor.reset();
            ragdollPanel.reset();
            animationPanel.reset();
            ImGuiHeadless::TearDown();
        }

        // Кадр приложения: ImGui::NewFrame → EditorPanel::draw (prepare обеих
        // панелей и виджеты активной вкладки) → Render (§ 12: панели — до
        // физического шага).
        void runFrames(int count)
        {
            for (int index = 0; index < count; ++index)
            {
                ImGui::NewFrame();
                editor->draw();
                ImGui::Render();
            }
        }

        // Стадия обновления кадра — физический шаг (§ 12).
        void stepPhysics(double deltaTime)
        {
            host.update(deltaTime);
        }

        // Один прогон с виджетами вкладки Ragdoll (в доке рисуется только
        // активная вкладка — по умолчанию Animation). Окно рисуется три кадра:
        // в первых кадрах оно авто-подгоняется и draw data может быть пуста.
        void drawRagdollTab()
        {
            for (int frame = 0; frame < 3; ++frame)
            {
                ImGui::NewFrame();
                ImGui::Begin("Ragdoll tab");
                ragdollPanel->drawSections(host.plugin()->manager());
                ImGui::End();
                ImGui::Render();
            }
        }

        // Один прогон с виджетами вкладки Animation вне дока (три кадра — как выше).
        void drawAnimationTab()
        {
            for (int frame = 0; frame < 3; ++frame)
            {
                ImGui::NewFrame();
                ImGui::Begin("Animation tab");
                animationPanel->drawSections(host);
                ImGui::End();
                ImGui::Render();
            }
        }

        // Загружает skeleton.xml через хост — то же, что кнопка «Загрузить
        // скелет...» вкладки Animation. Текст причины — в loadError.
        bool loadSkeleton()
        {
            return host.loadSkeleton(skeletonPathText(), &loadError);
        }

        // Загружает профиль typeV_human.xml и привязывает его к адаптеру
        // сцены (то же, что делает кнопка панели, но без взаимодействия
        // с ImGui). Ошибка — в profileError.
        bool loadProfile()
        {
            std::string report;
            if (!ragdoll::loadRagdollProfile(profilePathText(), *host.skeletonAdapter(0),
                                             profile, profileError, &report))
                return false;
            return host.skeletonAdapter(0)->setProfile(profile, profileError);
        }

        scene::Scene host;                    // объявлен первым — уничтожается последним
        ragdoll::RagdollProfile profile;
        std::string profileError;
        std::string loadError;
        std::unique_ptr<app::RagdollPanel> ragdollPanel;
        std::unique_ptr<app::AnimationPanel> animationPanel;
        std::unique_ptr<app::EditorPanel> editor;
    };
} // namespace test

// TEST_F собирает имя класса теста из идентификатора без пространства имён.
using ImGuiHeadless = test::ImGuiHeadless;
using EditorFixture = test::EditorFixture;
