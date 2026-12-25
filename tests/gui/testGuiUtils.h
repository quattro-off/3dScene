#pragma once

// Общие помощники тестов GUI: контекст ImGui без окна и OpenGL (headless)
// и хост сцены с панелями редактора (спецификация GUI v1.0 § 3, § 11).

#include <ed/string.h>

#include <gtest/gtest.h>

#include <imgui.h>

#include <memory>
#include <numbers>
#include <string>

#include <osg/Vec3d>

#include "animation/animationTypes.h"

#include "ragdoll/iRagdollPlugin.h"
#include "ragdoll/ragdollManager.h"
#include "ragdoll/ragdollProfile.h"
#include "ragdoll/skeletonAdapter.h"

#include "editorPanel.h"
#include "animationPanel.h"
#include "ragdollPanel.h"

#include "scene/Scene.h"

namespace test
{
    // Пути к skeleton.xml и к профилю typeV_human.xml: задаются в main()
    // из argv[1] и argv[2]; по умолчанию файлы ищутся относительно каталога
    // приложения.
    ed::string& skeletonPath();
    ed::string& profilePath();

    inline std::string profilePathText()
    {
        return std::string(profilePath().c_str());
    }

    // Поворот вокруг оси X, Y или Z на угол (радианы).
    inline osg::Quatd rot(char axis, double angle)
    {
        const double v[3] = {axis == 'x' ? 1.0 : 0.0,
                             axis == 'y' ? 1.0 : 0.0,
                             axis == 'z' ? 1.0 : 0.0};
        return osg::Quatd(angle, osg::Vec3d(v[0], v[1], v[2]));
    }

    // Клип с корневым треком: смещение 0 → 0.3 м по X за `duration` секунд,
    // линейно (конечная разность позиции корня даёт скорость 0.3 м/с).
    inline anim::AnimationClip makeRootClip(double duration)
    {
        anim::AnimationClip clip;
        clip.name = "root_clip";
        clip.fps = 30;
        anim::Keyframe start;
        start.time = 0.0;
        anim::Keyframe end;
        end.time = duration;
        end.translation = osg::Vec3d(0.3, 0.0, 0.0);
        clip.root = {start, end};
        clip.duration = duration;
        return clip;
    }

    // Клип с треком typeV_Spine: единичная ориентация → поворот на 90° вокруг Z.
    inline anim::AnimationClip makeSpineClip(double duration)
    {
        anim::AnimationClip clip;
        clip.name = "spine_clip";
        clip.fps = 30;
        anim::BoneTrack track;
        track.boneId = "typeV_Spine";
        anim::Keyframe start;
        start.time = 0.0;   // единичная
        anim::Keyframe end;
        end.time = duration;
        end.rotation = rot('z', 0.5 * std::numbers::pi);
        track.keys = {start, end};
        clip.tracks = {track};
        clip.duration = duration;
        return clip;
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
            io.DeltaTime = 1.0 / 60.0;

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

    // Хост сцены с загруженным скелетом, инициализированным плагином Ragdoll
    // и всеми тремя панелями редактора (GUI v1.0 § 3).
    class EditorFixture : public ImGuiHeadless
    {
    protected:
        void SetUp() override
        {
            ImGuiHeadless::SetUp();
            ASSERT_TRUE(host.addSkeleton(skeletonPath().c_str()));
            ASSERT_TRUE(host.initialize());
            ragdollPanel = std::make_unique<app::RagdollPanel>(*host.skeletonAdapter(0));
            animationPanel = std::make_unique<app::AnimationPanel>(host);
            animationPanel->attachRagdollPanel(*ragdollPanel);
            editor = std::make_unique<app::EditorPanel>(host);
            editor->attachRagdollPanel(*ragdollPanel);
            editor->attachAnimationPanel(*animationPanel);
        }

        void TearDown() override
        {
            // Панели ссылаются на скелет и адаптер хоста — уничтожаем их
            // раньше хоста (порядок объявления членов ниже это обеспечивает).
            editor.reset();
            ragdollPanel.reset();
            animationPanel.reset();
            ImGuiHeadless::TearDown();
        }

        // Кадр приложения: ImGui::NewFrame → EditorPanel::draw (prepare обеих
        // панелей и виджеты) → Render (§ 12: панели — до физического шага).
        void runFrames(int count)
        {
            for (int index = 0; index < count; ++index)
            {
                ImGui::NewFrame();
                editor->draw();
                ImGui::Render();
            }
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
        std::unique_ptr<app::RagdollPanel> ragdollPanel;
        std::unique_ptr<app::AnimationPanel> animationPanel;
        std::unique_ptr<app::EditorPanel> editor;
    };
} // namespace test

// TEST_F собирает имя класса теста из идентификатора без пространства имён.
using ImGuiHeadless = test::ImGuiHeadless;
using EditorFixture = test::EditorFixture;