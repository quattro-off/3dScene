#include "testGuiUtils.h"

#include <gtest/gtest.h>

#include "imgui.h"

// Док-панель редактора (спецификация GUI v1.0 § 3): общее окно, вкладки
// Animation/Ragdoll, кнопка настроек; снимок состояния панели Ragdoll.
//
// Примечание: порядок вкладок (Animation — первая, GUI § 11.8.7) фиксирован
// порядком BeginTabItem в EditorPanel::draw; публичного запроса активной
// вкладки у ImGui нет, поэтому проверяется отрисовка, а не порядок.

namespace
{
    // Сцена без скелета и без плагина: панели рисуют заглушки (§ 3).
    class BareSceneFixture : public test::ImGuiHeadless
    {
    protected:
        void runFrames(int count)
        {
            for (int index = 0; index < count; ++index)
            {
                ImGui::NewFrame();
                editor.draw();
                ImGui::Render();
            }
        }

        scene::Scene host;              // объявлен первым — уничтожается последним
        app::EditorPanel editor{host};
    };
}

TEST_F(EditorFixture, DockDrawsBothTabs)
{
    runFrames(5);
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
}

TEST_F(EditorFixture, RagdollPanelCollectsDebugDataForInstances)
{
    ASSERT_TRUE(loadProfile()) << profileError;

    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(handle.isValid()) << manager.lastError();
    ASSERT_TRUE(manager.activate(handle, nullptr)) << manager.lastError();

    // prepare делает снимок состояния: тела экземпляра присутствуют.
    ragdollPanel->prepare(*host.plugin());
    EXPECT_FALSE(ragdollPanel->debugData().bodies.empty());

    runFrames(1);                       // вкладка рисуется с экземпляром
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
}

TEST_F(BareSceneFixture, DockDrawsWithoutSkeletonAndPlugin)
{
    runFrames(3);
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
    EXPECT_EQ(host.skeletonCount(), 0u);
    EXPECT_EQ(host.plugin(), nullptr);
}

TEST_F(BareSceneFixture, AnimationPanelDrawsWithoutSkeleton)
{
    app::AnimationPanel panel(host);
    editor.attachAnimationPanel(panel);

    runFrames(3);                       // «Скелет не загружен» — без падения
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
    EXPECT_EQ(host.animationSource(), nullptr);
}