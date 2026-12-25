#include "testGuiUtils.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <string>

#include "imgui.h"
#include "imgui_internal.h"   // ImGuiWindow::DC.StateStorage — проверка состояния узла

// Вкладка «Animation» (спецификация GUI v1.0 § 11): список файлов скелета
// (§ 11.3.1), сброс состояния панели при смене поколения (§ 11.3.3), тик
// плеера до физического шага (§ 11.7), взаимное исключение с Ragdoll
// (спецификация Ragdoll v1.2 § 16.4), скорость корневого тела (§ 11.6).
//
// Примечание: загрузка клипа кнопкой «Загрузить анимации...» и выбор в
// списках — обработка щелчков ImGui; без имитации мыши проверяются логика
// prepare()/drawSections() и её наблюдаемые эффекты (поза скелета, время
// плеера, отсчёты адаптера, UI-состояние через SCENE3D_GUI_TESTS).

namespace
{
    using anim::AnimationClip;
    using anim::AnimationSource;
    using osg::Vec3d;
}

TEST_F(EditorFixture, SkeletonSectionScansSkeletonFiles)
{
    runFrames(1);

    // Список файлов скелета сканируется секцией при первой отрисовке (§ 11.3.1).
    const auto& ui = animationPanel->uiStateForTests();
    ASSERT_FALSE(ui.skeletonFiles.empty());

    // Текущий файл скелета всегда присутствует в списке.
    const std::filesystem::path current(test::skeletonPath().c_str());
    const bool found = std::any_of(ui.skeletonFiles.begin(), ui.skeletonFiles.end(),
        [&current](const std::string& file)
        { return std::filesystem::path(file).filename() == current.filename(); });
    EXPECT_TRUE(found);
}

TEST_F(EditorFixture, GenerationChangeResetsPanelState)
{
    // § 11.3.3: при смене поколения список клипов, выбор и проигрывание
    // сбрасываются — без этого плеер держал бы недействительные ссылки.
    auto& ui = animationPanel->uiStateForTests();
    ui.clips.push_back(AnimationClip{});
    ui.clipChoice = 0;
    ui.haveVelocity = true;

    runFrames(1);                       // поколение 0 — сброса нет
    ASSERT_EQ(ui.clips.size(), 1u);

    std::string error;
    ASSERT_TRUE(host.loadSkeleton(test::skeletonPath().c_str(), &error)) << error;

    // prepare обнаруживает смену поколения и сбрасывает состояние.
    animationPanel->prepare(host);
    EXPECT_TRUE(ui.clips.empty());
    EXPECT_EQ(ui.clipChoice, 0);
    EXPECT_FALSE(ui.haveVelocity);
    EXPECT_EQ(ui.seenGeneration, 1u);
    EXPECT_EQ(ui.statusLine, "Скелет изменён: клипы и выбор сброшены");

    // Список файлов пересканируется после успешной загрузки (§ 11.3.1).
    runFrames(1);
    EXPECT_FALSE(ui.skeletonFiles.empty());
}

TEST_F(EditorFixture, PrepareTicksPlayingPlayerAndFeedsAdapter)
{
    // § 11.7: тик плеера выполняется в фазе панели до физического шага;
    // каждый тик — запись позы и отсчёт адаптеру (Animation § 6.5).
    ASSERT_TRUE(loadProfile()) << profileError;

    AnimationSource* source = host.animationSource();
    ASSERT_NE(source, nullptr);
    const AnimationClip clip = test::makeRootClip(1.0);
    source->player().setClip(&clip);
    source->player().play();

    const Vec3d rootBefore = host.skeleton(0)->world_root_position;
    runFrames(2);

    EXPECT_GT(source->player().time(), 0.0);
    EXPECT_GT((host.skeleton(0)->world_root_position - rootBefore).length(), 0.0);

    // Два отсчёта с растущим временем — readMotion доступен
    // (спецификация Ragdoll v1.2 § 10.2).
    ragdoll::SkeletonMotion motion;
    ASSERT_TRUE(host.skeletonAdapter(0)->readMotion(motion));
    EXPECT_FALSE(motion.linear.empty());
}

TEST_F(EditorFixture, VelocityFromLinearRootTrack)
{
    // § 11.6 (запасной путь без привязанного профиля): конечная разность
    // позиции корневого кости. Для линейного корневого трека (0.3 м за 1 с)
    // разность точно равна скорости трека — 0.3 м/с по X.
    AnimationSource* source = host.animationSource();
    ASSERT_NE(source, nullptr);
    const AnimationClip clip = test::makeRootClip(1.0);
    source->player().setClip(&clip);
    source->player().play();

    runFrames(3);

    const auto& ui = animationPanel->uiStateForTests();
    ASSERT_TRUE(ui.haveVelocity);
    EXPECT_NEAR(ui.velocity[0], 0.3, 1e-2);
    EXPECT_NEAR(ui.velocity[1], 0.0, 1e-2);
    EXPECT_NEAR(ui.velocity[2], 0.0, 1e-2);
}

TEST_F(EditorFixture, RagdollActiveFreezesPlayer)
{
    // спецификация Ragdoll v1.2 § 16.4 / GUI § 11.5: пока есть экземпляр
    // Active, поза принадлежит Ragdoll — prepare не тикает плеер и не пишет
    // позы в скелет.
    ASSERT_TRUE(loadProfile()) << profileError;

    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(handle.isValid()) << manager.lastError();
    ASSERT_TRUE(manager.activate(handle, nullptr)) << manager.lastError();
    ASSERT_GT(manager.activeCount(), 0u);

    AnimationSource* source = host.animationSource();
    ASSERT_NE(source, nullptr);
    const AnimationClip clip = test::makeRootClip(1.0);
    source->player().setClip(&clip);
    source->player().play();

    const double timeBefore = source->player().time();
    const Vec3d rootBefore = host.skeleton(0)->world_root_position;
    runFrames(2);

    EXPECT_DOUBLE_EQ(source->player().time(), timeBefore);
    EXPECT_EQ((host.skeleton(0)->world_root_position - rootBefore).length(), 0.0);
}

TEST_F(EditorFixture, DrawsStablyWithPlayingClip)
{
    // Дымовой прогон: кадры с играющим плеером и открытыми секциями.
    AnimationSource* source = host.animationSource();
    ASSERT_NE(source, nullptr);
    const AnimationClip clip = test::makeSpineClip(2.0);
    source->player().setClip(&clip);
    source->player().play();

    runFrames(20);
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
}

TEST_F(EditorFixture, CollapsedBoneTreeNodesKeepIdStackBalanced)
{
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