#include "testGuiUtils.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>

#include "editorDock.h"
#include "imgui.h"

// Док-панель редактора (спецификация GUI v1.0 § 3): общее окно, вкладки
// Animation/Ragdoll, кнопка настроек. Панель Ragdoll (§ 5–§ 7, § 13): снимок
// состояния, список экземпляров из менеджера, профиль при замене скелета,
// переход в анимацию. app::EditorDock — док в той сборке, в какой его собирают
// приложения scene3d и scene3d_editor.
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

    // Хост сцены с доком приложений (app::EditorDock): те же панели в той же
    // сборке, что у scene3d и scene3d_editor. Скелет не загружен — как у
    // приложения на старте.
    class DockFixture : public test::ImGuiHeadless
    {
    protected:
        void SetUp() override
        {
            ImGuiHeadless::SetUp();
            ASSERT_TRUE(host.initialize());
            dock = std::make_unique<app::EditorDock>(host, test::dataDirectory());
        }

        void TearDown() override
        {
            // Док ссылается на хост — уничтожается раньше него.
            dock.reset();
            ImGuiHeadless::TearDown();
        }

        // Кадр приложения без отрисовки: ImGui::NewFrame → EditorDock::draw →
        // Render.
        void runFrames(int count)
        {
            for (int index = 0; index < count; ++index)
            {
                ImGui::NewFrame();
                dock->draw();
                ImGui::Render();
            }
        }

        scene::Scene host;                    // объявлен первым — уничтожается последним
        std::unique_ptr<app::EditorDock> dock;
    };

    // Временный COLLADA-файл скелета; удаляется в деструкторе.
    class TempSkeletonFile
    {
    public:
        explicit TempSkeletonFile(const std::string& contents)
        {
            static unsigned counter = 0;
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            path_ = std::filesystem::temp_directory_path()
                  / ("scene3d_gui_" + std::to_string(stamp) + "_"
                     + std::to_string(counter++) + ".xml");

            FILE* file = nullptr;
            errno_t opened = fopen_s(&file, path_.string().c_str(), "wb");
            if (opened == 0 && file != nullptr)
            {
                std::fputs(contents.c_str(), file);
                std::fclose(file);
            }
        }

        ~TempSkeletonFile() { std::error_code ec; std::filesystem::remove(path_, ec); }

        TempSkeletonFile(const TempSkeletonFile&) = delete;
        TempSkeletonFile& operator=(const TempSkeletonFile&) = delete;

        std::string path() const { return path_.string(); }

    private:
        std::filesystem::path path_;
    };

    // Скелет из одного узла: профилю typeV_human.xml не соответствует.
    std::string singleBoneSkeleton()
    {
        return "<COLLADA><library_visual_scenes><visual_scene>"
               "<node id=\"Root\" type=\"JOINT\"><matrix>1 0 0 0  0 1 0 0  0 0 1 0  0 0 0 1"
               "</matrix></node>"
               "</visual_scene></library_visual_scenes></COLLADA>";
    }

    // Геометрия тела снимка — точная копия настроек тела профиля.
    bool isCopyOf(const app::debugdraw::BodyGeometry& geometry,
                  const ragdoll::BodySettings& settings)
    {
        return geometry.collider.type == settings.collider.type
            && geometry.collider.halfExtents == settings.collider.halfExtents
            && geometry.collider.radius == settings.collider.radius
            && geometry.collider.position == settings.collider.position
            && geometry.segmentLength == settings.segmentLength
            && geometry.centerOfMass == settings.centerOfMass;
    }
}

TEST_F(EditorFixture, DockDrawsWithEmptyScene)
{
    // На старте скелета нет: док рисует вкладки с подсказками (§ 3, § 1.2).
    runFrames(5);

    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
    EXPECT_EQ(host.skeletonCount(), 0u);
}

TEST_F(EditorFixture, DockDrawsBothTabs)
{
    ASSERT_TRUE(loadSkeleton()) << loadError;
    runFrames(5);
    drawRagdollTab();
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
    // Сцена пуста: секция «Скелет» предлагает загрузку и рисует без падения.
    app::AnimationPanel panel(host, test::animationDirectory());
    editor.attachAnimationPanel(panel);

    runFrames(3);
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
    EXPECT_EQ(host.skeletonCount(), 0u);
    EXPECT_EQ(host.animationSource(), nullptr);
}

TEST_F(DockFixture, DockDrawsEmptySceneLikeApps)
{
    // Док в сборке приложений: на старте скелета нет, рисуются вкладки с
    // подсказками (§ 3, § 1.2) — то же, что и у панелей, собранных вручную.
    runFrames(5);

    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
    EXPECT_EQ(host.skeletonCount(), 0u);
    EXPECT_NE(host.plugin(), nullptr);
}

TEST_F(DockFixture, DockPreparesPanelsEachFrame)
{
    // draw() дока — prepare обеих панелей (GUI § 12): экземпляр, созданный вне
    // панели, попадает в снимок Ragdoll, по которому приложения рисуют отладку.
    std::string loadError;
    ASSERT_TRUE(host.loadSkeleton(test::skeletonPathText(), &loadError)) << loadError;

    ragdoll::RagdollProfile profile;
    std::string profileError;
    std::string report;
    ASSERT_TRUE(ragdoll::loadRagdollProfile(test::profilePathText(), *host.skeletonAdapter(0),
                                            profile, profileError, &report)) << profileError;
    ASSERT_TRUE(host.skeletonAdapter(0)->setProfile(profile, profileError)) << profileError;

    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(handle.isValid()) << manager.lastError();
    ASSERT_TRUE(manager.activate(handle, nullptr)) << manager.lastError();

    // До первого кадра снимка нет; кадр дока его собирает.
    EXPECT_TRUE(dock->ragdoll().debugData().bodies.empty());
    runFrames(1);
    EXPECT_EQ(dock->ragdoll().debugData().bodies.size(), profile.bodies.size());
    EXPECT_EQ(dock->ragdoll().bodyGeometry().size(), profile.bodies.size());
}

TEST_F(EditorFixture, RagdollPanelCollectsDebugDataForInstances)
{
    // Снимок prepare(): тела экземпляра и геометрия каждого тела — копия
    // настроек тела из профиля экземпляра (отладочная отрисовка форм
    // коллайдеров).
    ASSERT_TRUE(loadSkeleton()) << loadError;
    ASSERT_TRUE(loadProfile()) << profileError;

    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(handle.isValid()) << manager.lastError();
    ASSERT_TRUE(manager.activate(handle, nullptr)) << manager.lastError();

    ragdollPanel->prepare(*host.plugin());

    const ragdoll::RagdollDebugData& debug = ragdollPanel->debugData();
    ASSERT_EQ(debug.bodies.size(), profile.bodies.size());
    ASSERT_EQ(ragdollPanel->bodyGeometry().size(), debug.bodies.size());

    const ragdoll::RagdollProfile& instanceProfile = manager.get(handle)->profile();
    for (size_t body = 0; body < debug.bodies.size(); ++body)
    {
        ASSERT_TRUE(ragdollPanel->bodyGeometry()[body].has_value()) << body;
        EXPECT_TRUE(isCopyOf(*ragdollPanel->bodyGeometry()[body], instanceProfile.bodies[body]))
            << body;
        EXPECT_EQ(debug.bodies[body].body, body) << body;
        EXPECT_EQ(debug.bodies[body].state, ragdoll::InstanceState::Active) << body;
    }

    runFrames(1);                       // вкладка рисуется с экземпляром
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
}

TEST_F(EditorFixture, RagdollPanelSnapshotOutlivesDestroyedInstance)
{
    // Регрессия: снимок отрисовки хранил указатели на профиль экземпляра. Кнопка
    // «Удалить» (как передача в анимацию и замена скелета) уничтожает экземпляр в
    // той же фазе виджетов, где снимок собран, а кадр рисует приложение после — и
    // читал профиль из освобождённой памяти. Снимок хранит геометрию тел по
    // значению и остаётся читаемым после удаления экземпляра.
    ASSERT_TRUE(loadSkeleton()) << loadError;
    ASSERT_TRUE(loadProfile()) << profileError;

    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(handle.isValid()) << manager.lastError();
    ASSERT_TRUE(manager.activate(handle, nullptr)) << manager.lastError();

    ragdollPanel->prepare(*host.plugin());

    // Эталон — копия профиля, снятая до удаления.
    const ragdoll::RagdollProfile reference = manager.get(handle)->profile();

    manager.destroy(handle);            // как «Удалить» — до отрисовки кадра
    EXPECT_EQ(manager.instanceCount(), 0u);

    // Тела удалённого экземпляра уходят из снимка следующим prepare(); в этом
    // кадре геометрия каждого из них та же, что была в профиле экземпляра.
    ASSERT_EQ(ragdollPanel->debugData().bodies.size(), reference.bodies.size());
    const auto& geometry = ragdollPanel->bodyGeometry();
    ASSERT_EQ(geometry.size(), reference.bodies.size());
    for (size_t body = 0; body < geometry.size(); ++body)
    {
        ASSERT_TRUE(geometry[body].has_value()) << body;
        EXPECT_TRUE(isCopyOf(*geometry[body], reference.bodies[body])) << body;
    }

    ragdollPanel->prepare(*host.plugin());
    EXPECT_TRUE(ragdollPanel->debugData().bodies.empty());
    EXPECT_TRUE(ragdollPanel->bodyGeometry().empty());
}

TEST_F(EditorFixture, RagdollPanelFollowsInstancesCreatedOutside)
{
    // Список экземпляров — из менеджера: экземпляр, созданный вне панели
    // («Запустить Ragdoll», другой код), появляется в списке с именем;
    // номер не переиспользуется (GUI § 5.2, § 13.2).
    ASSERT_TRUE(loadSkeleton()) << loadError;
    ASSERT_TRUE(loadProfile()) << profileError;

    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle first = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(first.isValid()) << manager.lastError();

    drawRagdollTab();
    {
        const auto& ui = ragdollPanel->uiStateForTests();
        ASSERT_EQ(ui.instances.size(), 1u);
        EXPECT_EQ(ui.instances[0].handle, first);
        EXPECT_EQ(ui.instances[0].name, "Ragdoll #1");
        EXPECT_FALSE(ui.selected.isValid());       // без действия оператора ничего не выбрано
    }

    manager.destroy(first);
    stepPhysics(1.0 / 60.0);                       // удаление завершается в update()
    drawRagdollTab();
    EXPECT_EQ(ragdollPanel->uiStateForTests().instances.size(), 0u);

    const ragdoll::RagdollHandle second = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(second.isValid()) << manager.lastError();
    ASSERT_TRUE(manager.activate(second, nullptr)) << manager.lastError();

    drawRagdollTab();
    {
        const auto& ui = ragdollPanel->uiStateForTests();
        ASSERT_EQ(ui.instances.size(), 1u);
        EXPECT_EQ(ui.instances[0].handle, second);
        EXPECT_EQ(ui.instances[0].name, "Ragdoll #2");
    }
}

TEST_F(EditorFixture, RagdollPanelReloadsProfileForNewSkeleton)
{
    // Профиль проверяется против bind pose скелета: после замены скелета
    // (вкладка Animation) тот же файл загружается заново для нового скелета.
    ASSERT_TRUE(loadSkeleton()) << loadError;
    ASSERT_TRUE(ragdollPanel->loadProfileForTests(test::profilePathText()))
        << ragdollPanel->uiStateForTests().statusLine;
    EXPECT_TRUE(ragdollPanel->hasProfile());

    ASSERT_TRUE(loadSkeleton()) << loadError;
    ragdollPanel->prepare(*host.plugin());

    EXPECT_TRUE(ragdollPanel->hasProfile());
    EXPECT_EQ(ragdollPanel->uiStateForTests().statusLine,
              "Профиль загружен для нового скелета: typeV_human.xml");

    // Профиль пригоден для нового скелета: экземпляр создаётся.
    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle =
        manager.create(ragdollPanel->profile(), *host.skeletonAdapter(0));
    EXPECT_TRUE(handle.isValid()) << manager.lastError();
}

TEST_F(EditorFixture, RagdollPanelDropsProfileThatDoesNotFitNewSkeleton)
{
    // Новый скелет не соответствует профилю: профиль выгружается, причина —
    // в строке статуса; панели рисуют пустое состояние без падения.
    ASSERT_TRUE(loadSkeleton()) << loadError;
    ASSERT_TRUE(ragdollPanel->loadProfileForTests(test::profilePathText()));

    TempSkeletonFile other(singleBoneSkeleton());
    ASSERT_TRUE(std::filesystem::exists(other.path())) << other.path();
    std::string error;
    ASSERT_TRUE(host.loadSkeleton(other.path(), &error)) << error;

    ragdollPanel->prepare(*host.plugin());
    EXPECT_FALSE(ragdollPanel->hasProfile());

    const std::string status = ragdollPanel->uiStateForTests().statusLine;
    EXPECT_EQ(status.compare(0, std::string("Профиль не подходит новому скелету").size(),
                             "Профиль не подходит новому скелету"), 0) << status;

    EXPECT_EQ(host.plugin()->manager().instanceCount(), 0u);
    runFrames(3);
    drawRagdollTab();
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
}

TEST_F(EditorFixture, DrawSurvivesSkeletonReloadWithActiveInstance)
{
    // Регрессия: панель хранила ссылку на адаптер скелета; после замены скелета
    // адаптер пересоздаётся, и прежняя ссылка повисала бы. Адаптер берётся у
    // хоста в каждом кадре (GUI § 13.2).
    ASSERT_TRUE(loadSkeleton()) << loadError;
    ASSERT_TRUE(loadProfile()) << profileError;
    ASSERT_TRUE(ragdollPanel->loadProfileForTests(test::profilePathText()));

    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(handle.isValid()) << manager.lastError();
    ASSERT_TRUE(manager.activate(handle, nullptr)) << manager.lastError();

    runFrames(2);
    drawRagdollTab();
    ASSERT_FALSE(ragdollPanel->debugData().bodies.empty());

    // Замена скелета: экземпляры старого уничтожаются, адаптер пересоздан.
    ASSERT_TRUE(loadSkeleton()) << loadError;
    EXPECT_EQ(manager.instanceCount(), 0u);
    EXPECT_TRUE(ragdollPanel->hasProfile());

    ragdollPanel->prepare(*host.plugin());
    EXPECT_TRUE(ragdollPanel->debugData().bodies.empty());
    EXPECT_TRUE(ragdollPanel->bodyGeometry().empty());

    runFrames(3);
    drawRagdollTab();
    drawAnimationTab();
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
}

TEST_F(EditorFixture, HandoverWritesFinalPoseAndReturnsControl)
{
    // § 7.2 / спецификация Ragdoll v1.2 § 16.3: поза активных тел из свежего
    // снимка записывается в скелет, экземпляры удаляются; профиль — экземпляра,
    // а не текущий профиль панели (здесь панель профиль не загружала).
    ASSERT_TRUE(loadSkeleton()) << loadError;
    ASSERT_TRUE(loadProfile()) << profileError;

    ragdoll::SkeletonAdapter* adapter = host.skeletonAdapter(0);
    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle = manager.create(profile, *adapter);
    ASSERT_TRUE(handle.isValid()) << manager.lastError();
    ASSERT_TRUE(manager.activate(handle, nullptr)) << manager.lastError();

    skel::Skeleton* skeleton = host.skeleton(0);
    const osg::Vec3d rootBind = skeleton->world_root_position;
    for (int step = 0; step < 60; ++step)
        stepPhysics(1.0 / 60.0);
    ASSERT_NE(skeleton->world_root_position, rootBind) << "физика не меняла позу скелета";

    // Эталон — свежий снимок перед передачей.
    ragdoll::RagdollDebugData before;
    manager.collectDebugData(before);
    ASSERT_EQ(before.bodies.size(), profile.bodies.size());

    ASSERT_FALSE(ragdollPanel->hasProfile());
    ragdollPanel->handoverToAnimationForTests(manager);

    EXPECT_EQ(manager.instanceCount(), 0u);
    EXPECT_EQ(ragdollPanel->uiStateForTests().statusLine, "Управление передано анимации");

    // Скелет стоит в последней позе физики: поза тел совпадает со снимком.
    // Ориентации тел записываются точно; положения строятся прямой кинематикой
    // по длинам костей, поэтому несут остаточные зазоры суставов решателя
    // (микрометры) --- допуск 0,1 мм.
    const ragdoll::SkeletonPose posed = adapter->readPose();
    ASSERT_EQ(posed.size(), before.bodies.size());
    for (size_t body = 0; body < posed.size(); ++body)
    {
        EXPECT_LT((posed[body].position - before.bodies[body].transform.position).length(),
                  1e-4) << body;
        EXPECT_TRUE(test::sameRotation(posed[body].orientation,
                                       before.bodies[body].transform.orientation)) << body;
    }

    // Управление вернулось источнику позы: доступен возврат в bind-позу.
    ASSERT_NE(host.animationSource(), nullptr);
    host.animationSource()->resetToBind();
    EXPECT_EQ(skeleton->world_root_position, rootBind);
}

TEST_F(EditorFixture, HandoverKeepsInactiveInstances)
{
    // Передача касается только Active: экземпляр Inactive остаётся.
    ASSERT_TRUE(loadSkeleton()) << loadError;
    ASSERT_TRUE(loadProfile()) << profileError;

    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(handle.isValid()) << manager.lastError();

    ragdollPanel->handoverToAnimationForTests(manager);

    EXPECT_EQ(manager.instanceCount(), 1u);
    EXPECT_NE(manager.get(handle), nullptr) << "экземпляр не должен быть удалён";
    EXPECT_EQ(ragdollPanel->uiStateForTests().statusLine,
              "Нет экземпляров в состоянии Active");
}
