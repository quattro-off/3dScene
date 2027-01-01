#include "testGuiUtils.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <string>

#include "imgui.h"
#include "imgui_internal.h"   // ImGuiWindow::DC.StateStorage — проверка состояния узла

#include <ed/string.h>

#include <osg/mathCompat.h>

// Вкладка «Animation» — GUI шаблона подсистемы анимации (спецификация GUI
// v1.0 § 11; Animation_Plugin_v1.0.md § 2.4): пустая сцена на старте, список
// файлов скелета (§ 11.3.1), приведение состояния панели к новому скелету
// (§ 11.3.3), возврат в bind-позу, заглушки секций анимации, индикатор
// управления позой и скорость в режиме Ragdoll (§ 11.6).
//
// Примечание: щелчки по кнопкам ImGui не имитируются — загрузка скелета и
// профиля выполняется теми же вызовами хоста и менеджера, что и в обработчиках;
// проверяются prepare()/drawSections() и их наблюдаемые эффекты (сцена, поза
// скелета, UI-состояние через SCENE3D_GUI_TESTS).

namespace
{
    using anim::AnimationSource;
    using osg::Vec3d;
}

TEST_F(EditorFixture, FramesDoNotLoadSkeletonByThemselves)
{
    // На старте сцена пуста: скелет не загружается автоматически — только
    // подсистемой анимации по действию оператора (GUI § 11.3).
    runFrames(5);

    EXPECT_EQ(host.skeletonCount(), 0u);
    EXPECT_EQ(host.skeletonGeneration(), 0u);
    EXPECT_EQ(host.animationSource(), nullptr);
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
}

TEST_F(EditorFixture, SkeletonListStartsFromDataDirectory)
{
    // § 11.3.1: пока скелет не загружен, список — *.xml каталога данных
    // анимации (animations/); по умолчанию выбран skeleton.xml.
    const auto& ui = animationPanel->uiStateForTests();
    ASSERT_FALSE(ui.skeletonFiles.empty());

    const auto defaultFile = std::find_if(
        ui.skeletonFiles.begin(), ui.skeletonFiles.end(),
        [](const std::string& file)
        { return std::filesystem::path(file).filename() == "skeleton.xml"; });
    ASSERT_NE(defaultFile, ui.skeletonFiles.end());
    ASSERT_LT(ui.skeletonChoice, static_cast<int>(ui.skeletonFiles.size()));
    EXPECT_EQ(ui.skeletonFiles[ui.skeletonChoice], *defaultFile);

    // Каталог списка — каталог данных анимации, а не рабочий каталог.
    const std::filesystem::path listed(*defaultFile);
    EXPECT_EQ(listed.parent_path().lexically_normal(),
              std::filesystem::path(test::animationDirectory()).lexically_normal());
}

TEST_F(EditorFixture, SkeletonLoadedOutsidePanelResetsPanelState)
{
    // § 11.3.3: скелет загружен или заменён вне панели (другой код, тест) —
    // prepare приводит состояние панели к новому скелету.
    auto& ui = animationPanel->uiStateForTests();
    ASSERT_TRUE(loadSkeleton()) << loadError;

    animationPanel->prepare(host);
    EXPECT_EQ(ui.seenGeneration, host.skeletonGeneration());
    EXPECT_EQ(ui.statusLine, "Скелет изменён: skeleton.xml");
    EXPECT_FALSE(ui.haveVelocity);

    // Список файлов — каталог текущего скелета; текущий файл выбран.
    ASSERT_LT(ui.skeletonChoice, static_cast<int>(ui.skeletonFiles.size()));
    const std::filesystem::path chosen(ui.skeletonFiles[ui.skeletonChoice]);
    const std::filesystem::path current(host.skeletonPath());
    EXPECT_EQ(chosen.lexically_normal(), current.lexically_normal());

    // Повторный prepare того же поколения состояние не трогает.
    const std::string status = ui.statusLine;
    animationPanel->prepare(host);
    EXPECT_EQ(ui.statusLine, status);

    runFrames(5);
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
}

TEST_F(EditorFixture, BindPoseReturnsToLoadedSkeletonAfterReload)
{
    // Рабочая возможность шаблона: возврат к bind-позе загруженного скелета.
    // Источник пересоздаётся при замене скелета — возврат идёт к новому скелету.
    ASSERT_TRUE(loadSkeleton()) << loadError;
    ASSERT_TRUE(loadSkeleton()) << loadError;
    ASSERT_EQ(host.skeletonGeneration(), 2u);

    AnimationSource* source = host.animationSource();
    ASSERT_NE(source, nullptr);
    skel::Skeleton* skeleton = host.skeleton(0);
    ASSERT_EQ(source->bindOrientations().size(), skeleton->bones.size());
    EXPECT_EQ(skeleton->world_root_position, source->bindRootPosition());

    const auto spineBone = skeleton->bone_names.find(ed::string("typeV_Spine"));
    ASSERT_NE(spineBone, skeleton->bone_names.end());
    const size_t spine = spineBone->second;

    // Поза изменена — как это делает запись позы Ragdoll.
    skeleton->world_root_position += Vec3d(0.5, -0.2, 0.1);
    skeleton->bones[spine]->set_orientation(test::rot('z', 0.3));
    EXPECT_NE(skeleton->world_root_position, source->bindRootPosition());

    source->resetToBind();

    EXPECT_EQ(skeleton->world_root_position, source->bindRootPosition());
    for (size_t index = 0; index < skeleton->bones.size(); ++index)
    {
        ASSERT_TRUE(test::sameRotation(skeleton->bones[index]->get_orientation(),
                                       source->bindOrientations()[index]))
            << skeleton->bones[index]->get_id().c_str();
    }
}

TEST_F(EditorFixture, TemplateSectionsDoNotChangeThePose)
{
    // «Анимации» и «Проигрывание» — заглушки: кадры с открытыми секциями и
    // запущенным транспортом плеера не меняют позу скелета (клипов нет,
    // источник позы в шаблоне ничего не пишет).
    ASSERT_TRUE(loadSkeleton()) << loadError;
    skel::Skeleton* skeleton = host.skeleton(0);
    AnimationSource* source = host.animationSource();
    ASSERT_NE(source, nullptr);

    const Vec3d rootBefore = skeleton->world_root_position;
    anim::AnimationClip clip;
    clip.name = "transport";
    clip.duration = 1.0;
    source->player().setClip(&clip);
    source->player().play();

    runFrames(20);

    EXPECT_EQ(skeleton->world_root_position, rootBefore);
    for (size_t index = 0; index < skeleton->bones.size(); ++index)
    {
        ASSERT_TRUE(test::sameRotation(skeleton->bones[index]->get_orientation(),
                                       source->bindOrientations()[index]))
            << skeleton->bones[index]->get_id().c_str();
    }

    // В режиме скелета скорость позы не определена.
    EXPECT_FALSE(animationPanel->uiStateForTests().haveVelocity);
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
}

TEST_F(EditorFixture, DrawsStablyWithActiveRagdoll)
{
    // § 16.4: пока есть экземпляр Active, секция «Скелет» рисуется
    // с выключенными загрузкой и заменой скелета — без падения.
    ASSERT_TRUE(loadSkeleton()) << loadError;
    ASSERT_TRUE(loadProfile()) << profileError;

    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(handle.isValid()) << manager.lastError();
    ASSERT_TRUE(manager.activate(handle, nullptr)) << manager.lastError();

    runFrames(5);
    drawAnimationTab();
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
    EXPECT_EQ(host.skeletonGeneration(), 1u);
}

TEST_F(EditorFixture, VelocityIsShownOnlyInRagdollMode)
{
    // § 11.6: линейная скорость корневого тела — конечная разность положения
    // корневого тела активного экземпляра между соседними снимками; в режиме
    // скелета (анимации) не определена.
    ASSERT_TRUE(loadSkeleton()) << loadError;
    ASSERT_TRUE(loadProfile()) << profileError;
    auto& ui = animationPanel->uiStateForTests();

    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(handle.isValid()) << manager.lastError();
    ASSERT_TRUE(manager.activate(handle, nullptr)) << manager.lastError();

    ragdollPanel->prepare(*host.plugin());
    animationPanel->prepare(host);          // первый отсчёт
    EXPECT_FALSE(ui.haveVelocity);

    stepPhysics(1.0 / 60.0);
    ragdollPanel->prepare(*host.plugin());
    animationPanel->prepare(host);          // второй отсчёт — есть разность
    EXPECT_TRUE(ui.haveVelocity);
    EXPECT_TRUE(osg::isFinite(ui.velocity));

    // Конец Ragdoll: скорость снова не определена.
    manager.destroy(handle);
    ragdollPanel->prepare(*host.plugin());
    animationPanel->prepare(host);
    EXPECT_FALSE(ui.haveVelocity);
}

TEST_F(EditorFixture, CollapsedBoneTreeNodesKeepIdStackBalanced)
{
    ASSERT_TRUE(loadSkeleton()) << loadError;

    // Регрессия: ошибка «Calling PopID() too many times» при сворачивании
    // узла дерева костей. TreeNodeEx пушит ID лишь когда узел открыт,
    // поэтому TreePop допустим только если узел был открыт (контракт ImGui,
    // imgui.h «Widgets: Trees»: «returns true when the node is open, in
    // which case you need to also call TreePop()»).
    //
    // SetNextItemOpen вызывается внутри кадра (разыменовывает CurrentWindow,
    // между кадрами он nullptr) и непосредственно перед деревом: ItemAdd
    // очищает флаги NextItemData у каждого элемента, поэтому обёртка
    // drawBoneTreeForTests рисует дерево без промежуточных виджетов секции.
    // Проверка — по состоянию узла в хранилище окна: в первом кадре окно
    // ещё авто-подгоняется, и TreeNodeEx невидимых узлов ничего не рисует,
    // поэтому draw data здесь не проверяется.
    const auto drawTreeFrame = [this](int openState)
    {
        ImGui::NewFrame();
        ImGui::Begin("Animation tab");
        if (openState == 1)
            ImGui::SetNextItemOpen(false, ImGuiCond_Always);   // кадр 2: корень закрыт
        else if (openState == 2)
            ImGui::SetNextItemOpen(true, ImGuiCond_Always);    // кадр 3: снова открыт
        animationPanel->drawBoneTreeForTests(host);
        ImGui::End();
        ImGui::Render();
    };

    drawTreeFrame(0);   // кадр 1: хранилище инициализировано, дерево открыто

    drawTreeFrame(1);   // кадр 2: корень закрыт — нет ни пуша, ни TreePop
    ImGuiWindow* window = ImGui::FindWindowByName("Animation tab");
    ASSERT_NE(window, nullptr);
    EXPECT_EQ(window->DC.StateStorage->GetInt(window->GetID("RootNode"), -1), 0)
        << "корень дерева не закрылся — тест не проверяет регрессию";

    drawTreeFrame(2);   // кадр 3: снова открыт — дерево рисуется как обычно
    EXPECT_EQ(window->DC.StateStorage->GetInt(window->GetID("RootNode"), -1), 1);
}
