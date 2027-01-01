#include "ragdollPanel.h"

#include "imgui.h"

#include "scene/Scene.h"
#include "panelLayout.h"
#include "dataDirectories.h"
#include "ragdoll/iRagdollPlugin.h"
#include "ragdoll/ragdollInstance.h"
#include "ragdoll/ragdollManager.h"
#include "ragdoll/skeletonAdapter.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace app
{
    namespace
    {
        // Подкаталог профилей в каталоге данных приложения (над каталогом
        // исполняемого файла).
        constexpr const char* kProfilesSubdir = "plugins/ragdoll/profiles";

        // Каталог профилей относительно рабочего каталога — запасной вариант,
        // когда каталог данных не задан (приложение запускается из build-каталога).
        constexpr const char* kProfilesDir = "../plugins/ragdoll/profiles";

#if defined(SCENE3D_BUILD_ANIMATION)
        constexpr const char* kNoSkeleton = "Сначала загрузите скелет на вкладке Animation";
#else
        constexpr const char* kNoSkeleton = "Сначала загрузите скелет (секция «Скелет»)";
#endif

        // Направления силы (спецификация GUI v1.0 § 7.1): мировые оси.
        constexpr const char* kDirectionLabels[] = {
            "Вперёд (+X)", "Назад (-X)", "Вверх (+Y)", "Вниз (-Y)",
            "Вправо (+Z)", "Влево (-Z)"
        };
        constexpr int kDirectionCount = 6;

        const osg::Vec3d kDirectionVectors[kDirectionCount] = {
            {1.0, 0.0, 0.0}, {-1.0, 0.0, 0.0},
            {0.0, 1.0, 0.0}, {0.0, -1.0, 0.0},
            {0.0, 0.0, 1.0}, {0.0, 0.0, -1.0}
        };

        std::string basename(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");
            return slash == std::string::npos ? path : path.substr(slash + 1);
        }

        unsigned long long writeTimeOf(const std::string& path)
        {
            std::error_code ec;
            const auto time = std::filesystem::last_write_time(path, ec);
            if (ec)
                return 0;
            return static_cast<unsigned long long>(time.time_since_epoch().count());
        }
    } // namespace

    RagdollPanel::RagdollPanel(scene::Scene& host, const std::string& dataDirectory)
        : host_(host),
          dataDirectory_(dataDirectory),
          profilesDirectory_(dataDirectory.empty()
                                 ? std::string(kProfilesDir)
                                 : (std::filesystem::path(dataDirectory) / kProfilesSubdir).string())
    {
#if !defined(SCENE3D_BUILD_ANIMATION)
        scanSkeletonFiles();
#endif
    }

#if !defined(SCENE3D_BUILD_ANIMATION)
    void RagdollPanel::scanSkeletonFiles()
    {
        skeletonFiles_.clear();

        // Каталог текущего файла скелета, а пока скелета нет --- каталог данных
        // анимации (animations/ в каталоге данных приложения).
        const std::string current = host_.skeletonPath();
        const std::filesystem::path directory =
            !current.empty() ? std::filesystem::path(current).parent_path()
            : (std::filesystem::path(dataDirectory_.empty() ? "." : dataDirectory_)
               / app::kAnimationsDirectory);
        std::error_code ec;
        if (std::filesystem::is_directory(directory, ec))
        {
            for (const auto& entry : std::filesystem::directory_iterator(directory, ec))
            {
                if (entry.is_regular_file(ec) && entry.path().extension() == ".xml")
                    skeletonFiles_.push_back(entry.path().string());
            }
        }
        std::sort(skeletonFiles_.begin(), skeletonFiles_.end());

        // По умолчанию --- skeleton.xml.
        skeletonChoice_ = 0;
        for (int index = 0; index < static_cast<int>(skeletonFiles_.size()); ++index)
        {
            if (basename(skeletonFiles_[index]) == "skeleton.xml")
            {
                skeletonChoice_ = index;
                break;
            }
        }
    }

    void RagdollPanel::drawSkeleton()
    {
        skel::Skeleton* skeleton = host_.skeletonCount() > 0 ? host_.skeleton(0) : nullptr;
        if (skeleton != nullptr)
        {
            ImGui::Text("%s · костей: %zu", basename(host_.skeletonPath()).c_str(),
                        skeleton->bones.size());
        }

        const std::string previewName =
            skeletonChoice_ < static_cast<int>(skeletonFiles_.size())
                ? basename(skeletonFiles_[skeletonChoice_])
                : std::string("-");
        ImGui::BeginDisabled(skeletonFiles_.empty());
        if (ImGui::BeginCombo("##skeleton", previewName.c_str()))
        {
            for (int index = 0; index < static_cast<int>(skeletonFiles_.size()); ++index)
            {
                if (ImGui::Selectable(basename(skeletonFiles_[index]).c_str(),
                                      skeletonChoice_ == index))
                    skeletonChoice_ = index;
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();

        if (skeletonFiles_.empty())
            layout::TextWrappedDisabled("Файлы скелета (*.xml) не найдены в каталоге данных приложения");

        ImGui::BeginDisabled(skeletonFiles_.empty());
        if (ImGui::Button("Загрузить скелет..."))
        {
            std::string error;
            if (host_.loadSkeleton(skeletonFiles_[skeletonChoice_], &error))
                ui_.statusLine = "Скелет загружен: " + basename(host_.skeletonPath());
            else
                ui_.statusLine = error;
            scanSkeletonFiles();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Обновить список"))
        {
            scanSkeletonFiles();
            ui_.statusLine = "Файлов скелета в каталоге: " + std::to_string(skeletonFiles_.size());
        }
    }
#endif

    ragdoll::InstanceState RagdollPanel::stateOf(ragdoll::RagdollManager& manager,
                                                 ragdoll::RagdollHandle handle)
    {
        ragdoll::RagdollInstance* instance = manager.get(handle);
        return instance != nullptr ? instance->state()
                                   : ragdoll::InstanceState::PendingRemoval;
    }

    std::size_t RagdollPanel::rootBodyId(const ragdoll::RagdollProfile& profile)
    {
        const auto& bodies = profile.bodies;
        const auto& joints = profile.joints;
        for (size_t index = 0; index < bodies.size(); ++index)
        {
            bool isParent = false;
            bool isChild = false;
            for (const ragdoll::JointSettings& joint : joints)
            {
                if (joint.parent == bodies[index].id)
                    isParent = true;
                if (joint.child == bodies[index].id)
                    isChild = true;
            }
            if (isParent && !isChild)
                return index;
        }
        return 0;
    }

    double RagdollPanel::fpsMedian() const
    {
        if (frameIntervals_.empty())
            return 0.0;

        std::vector<double> sorted = frameIntervals_;
        std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
        const double median = sorted[sorted.size() / 2];
        return median > 0.0 ? 1.0 / median : 0.0;
    }

    void RagdollPanel::scanProfiles()
    {
        ui_.profileFiles.clear();

        std::error_code ec;
        if (std::filesystem::is_directory(profilesDirectory_, ec))
        {
            for (const auto& entry : std::filesystem::directory_iterator(profilesDirectory_, ec))
            {
                if (entry.is_regular_file(ec) && entry.path().extension() == ".xml")
                    ui_.profileFiles.push_back(entry.path().string());
            }
        }
        std::sort(ui_.profileFiles.begin(), ui_.profileFiles.end());

        // Выбор остаётся на том же файле, что и был.
        if (ui_.profileChoice >= static_cast<int>(ui_.profileFiles.size()))
            ui_.profileChoice = ui_.profileFiles.empty() ? 0
                                                         : static_cast<int>(ui_.profileFiles.size()) - 1;
    }

    void RagdollPanel::loadSelectedProfile()
    {
        if (ui_.profileChoice < 0
            || ui_.profileChoice >= static_cast<int>(ui_.profileFiles.size()))
            return;

        ragdoll::SkeletonAdapter* adapter = host_.skeletonAdapter(0);
        if (adapter == nullptr)
        {
            ui_.statusLine = kNoSkeleton;
            return;
        }

        const std::string path = ui_.profileFiles[ui_.profileChoice];
        std::string error;
        if (ragdoll::loadRagdollProfile(path, *adapter, profile_, error))
        {
            profileLoaded_ = true;
            ui_.loadedPath = path;
            ui_.loadedWriteTime = writeTimeOf(path);
            ui_.statusLine = "Профиль загружен: " + basename(path);
        }
        else
        {
            // Профиль не меняется: прежний остаётся действующим.
            ui_.statusLine = error;
        }
    }

    void RagdollPanel::openExternalEditor()
    {
        if (ui_.loadedPath.empty())
        {
            ui_.statusLine = "Сначала загрузите профиль";
            return;
        }

#if defined(_WIN32)
        const std::string command = "start \"\" \"" + ui_.loadedPath + "\"";
#elif defined(__linux__) || defined(__APPLE__)
        const std::string command = "xdg-open \"" + ui_.loadedPath + "\"";
#else
        ui_.statusLine = "Внешний редактор не поддерживается на этой платформе";
        return;
#endif
        std::system(command.c_str());
        ui_.loadedWriteTime = 0;   // перечитать после правки
    }

    void RagdollPanel::rereadIfChangedExternally()
    {
        // Скелет заменён (вкладка Animation): профиль проверялся против bind pose
        // прежнего скелета, поэтому загружается заново для нового. Экземпляры
        // старого скелета к этому моменту уже уничтожены хостом.
        if (host_.skeletonGeneration() != seenGeneration_)
        {
            seenGeneration_ = host_.skeletonGeneration();

            ragdoll::SkeletonAdapter* adapter = host_.skeletonAdapter(0);
            if (adapter == nullptr || !profileLoaded_ || ui_.loadedPath.empty())
                return;

            const std::string path = ui_.loadedPath;
            std::string error;
            if (ragdoll::loadRagdollProfile(path, *adapter, profile_, error))
                ui_.statusLine = "Профиль загружен для нового скелета: " + basename(path);
            else
            {
                // Прежний профиль новому скелету не соответствует.
                profile_ = {};
                profileLoaded_ = false;
                ui_.loadedPath.clear();
                ui_.statusLine = "Профиль не подходит новому скелету: " + error;
            }
            ui_.loadedWriteTime = writeTimeOf(path);
            return;
        }

        ragdoll::SkeletonAdapter* adapter = host_.skeletonAdapter(0);
        if (adapter == nullptr || !profileLoaded_ || ui_.loadedPath.empty())
            return;

        const unsigned long long now = writeTimeOf(ui_.loadedPath);
        if (now == 0 || now == ui_.loadedWriteTime)
            return;

        ui_.loadedWriteTime = now;   // даже при ошибке: не повторять каждый кадр
        std::string error;
        if (ragdoll::loadRagdollProfile(ui_.loadedPath, *adapter, profile_, error))
            ui_.statusLine = "Профиль перечитан после внешней правки";
        else
            ui_.statusLine = "Внешняя правка не загружена: " + error;
    }

    void RagdollPanel::syncInstances(ragdoll::RagdollManager& manager)
    {
        // Список — экземпляры менеджера: создаёт их не только эта панель
        // (например, «Запустить Ragdoll» на вкладке Animation).
        std::vector<InstanceInfo> fresh;
        fresh.reserve(manager.instanceCount());
        for (size_t index = 0; index < manager.instanceCount(); ++index)
        {
            const ragdoll::RagdollInstance* instance = manager.instanceAt(index);
            if (instance == nullptr)
                continue;

            const ragdoll::RagdollHandle handle = instance->handle();
            const auto known = std::find_if(
                ui_.instances.begin(), ui_.instances.end(),
                [&handle](const InstanceInfo& info) { return info.handle == handle; });
            if (known != ui_.instances.end())
                fresh.push_back(*known);
            else
                fresh.push_back(InstanceInfo{
                    handle, "Ragdoll #" + std::to_string(ui_.nextNumber++)});
        }
        ui_.instances = std::move(fresh);

        // Выбранного экземпляра больше нет (удалён вне панели) — выделение снимается.
        if (ui_.selected.isValid() && manager.get(ui_.selected) == nullptr)
            ui_.selected = ragdoll::RagdollHandle::invalid();
    }

    void RagdollPanel::handoverToAnimation(ragdoll::RagdollManager& manager)
    {
        // § 16.3: поза активных тел записывается в скелет, экземпляры удаляются —
        // управление позой возвращается источнику (анимации). Поза — из свежего
        // снимка: отладочный собирается в начале кадра, до шага физики.
        ragdoll::RagdollDebugData snapshot;
        manager.collectDebugData(snapshot);

        std::vector<ragdoll::RagdollHandle> toDestroy;
        for (size_t index = 0; index < manager.instanceCount(); ++index)
        {
            ragdoll::RagdollInstance* instance = manager.instanceAt(index);
            if (instance == nullptr || instance->state() != ragdoll::InstanceState::Active)
                continue;

            // Профиль — экземпляра (собственная копия), а не текущий профиль панели.
            const ragdoll::RagdollHandle handle = instance->handle();
            const ragdoll::RagdollProfile& profile = instance->profile();
            ragdoll::SkeletonPose pose(profile.bodies.size());
            size_t found = 0;
            for (const ragdoll::DebugBody& body : snapshot.bodies)
            {
                if (body.instance == handle && body.body < pose.size())
                {
                    pose[body.body] = body.transform;
                    ++found;
                }
            }

            // Число преобразований должно совпадать с числом тел профиля (§ 8.2).
            if (found == pose.size())
                instance->skeleton().writePose(pose);
            toDestroy.push_back(handle);
        }

        for (const ragdoll::RagdollHandle handle : toDestroy)
            manager.destroy(handle);

        ui_.selected = ragdoll::RagdollHandle::invalid();
        ui_.statusLine = toDestroy.empty() ? "Нет экземпляров в состоянии Active"
                                           : "Управление передано анимации";
    }

    void RagdollPanel::prepare(ragdoll::IRagdollPlugin& plugin)
    {
        ragdoll::RagdollManager& manager = plugin.manager();

        // Снимок состояния: один раз за кадр (§ 12 спецификации GUI).
        debug_ = {};
        manager.collectDebugData(debug_);

        // Геометрия каждого тела снимка — из профиля его экземпляра, по значению:
        // после правки файла текущий профиль панели отличается от профиля
        // работающих экземпляров, а сам экземпляр может быть удалён ещё в этой фазе
        // виджетов. Тела в снимке идут по экземплярам в порядке перечисления
        // менеджера; геометрия тела — по его номеру в профиле.
        bodyGeometry_.assign(debug_.bodies.size(), std::nullopt);
        size_t body = 0;
        for (size_t index = 0; index < manager.instanceCount(); ++index)
        {
            const ragdoll::RagdollInstance* instance = manager.instanceAt(index);
            if (instance == nullptr)
                continue;

            const ragdoll::RagdollHandle handle = instance->handle();
            const ragdoll::RagdollProfile& profile = instance->profile();
            while (body < debug_.bodies.size() && debug_.bodies[body].instance == handle)
            {
                const ragdoll::RagdollBodyId bodyId = debug_.bodies[body].body;
                if (bodyId < profile.bodies.size())
                    bodyGeometry_[body] = debugdraw::BodyGeometry::of(profile.bodies[bodyId]);
                ++body;
            }
        }

        // Интервал между вызовами — для FPS в статистике.
        const auto now = std::chrono::steady_clock::now();
        if (haveLastDraw_)
        {
            const double interval = std::chrono::duration<double>(now - lastDraw_).count();
            frameIntervals_.push_back(interval);
            if (frameIntervals_.size() > 30)
                frameIntervals_.erase(frameIntervals_.begin());
        }
        lastDraw_ = now;
        haveLastDraw_ = true;

        settings_ = DebugDrawSettings{ui_.showBodies, ui_.showColliders, ui_.showJoints,
                                      ui_.showMassCenters, ui_.showContacts,
                                      ui_.showContactNormals};

        rereadIfChangedExternally();
    }

    void RagdollPanel::drawSections(ragdoll::RagdollManager& manager)
    {
#if !defined(SCENE3D_BUILD_ANIMATION)
        if (ImGui::CollapsingHeader("Скелет", ImGuiTreeNodeFlags_DefaultOpen))
            drawSkeleton();
#endif
        if (ImGui::CollapsingHeader("Состояние системы", ImGuiTreeNodeFlags_DefaultOpen))
            drawSystem(manager);
        if (ImGui::CollapsingHeader("Экземпляры", ImGuiTreeNodeFlags_DefaultOpen))
            drawInstances(manager);
        if (ImGui::CollapsingHeader("Профиль", ImGuiTreeNodeFlags_DefaultOpen))
            drawProfile();
        if (ImGui::CollapsingHeader("Управление", ImGuiTreeNodeFlags_DefaultOpen))
            drawControl(manager);
        if (ImGui::CollapsingHeader("Окружение (создаётся другим плагином)",
                                    ImGuiTreeNodeFlags_DefaultOpen))
            drawEnvironment();
        if (ImGui::CollapsingHeader("Визуализация", ImGuiTreeNodeFlags_DefaultOpen))
            drawVisualization();
        if (ImGui::CollapsingHeader("Статистика", ImGuiTreeNodeFlags_DefaultOpen))
            drawStats(manager);
    }

    void RagdollPanel::drawSystem(ragdoll::RagdollManager& manager)
    {
        const size_t active = manager.activeCount();
        const size_t stable = manager.stableCount();
        const size_t inactive = manager.inactiveCount();
        const std::string& error = manager.lastError();

        const ImU32 color = !error.empty() ? IM_COL32(230, 41, 55, 255)
                          : active > 0    ? IM_COL32(0, 158, 47, 255)
                                          : IM_COL32(255, 161, 0, 255);

        const ImVec2 pos = ImGui::GetCursorPos();
        const float radius = ImGui::GetFontSize() * 0.35f;
        ImGui::GetWindowDrawList()->AddCircleFilled(
            ImVec2(pos.x + radius + 4.0f, pos.y + ImGui::GetFontSize() * 0.5f), radius, color);
        ImGui::Text("  Активных: %zu   Спящих: %zu   Неактивных: %zu",
                    active, stable, inactive);

        if (!error.empty())
        {
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(230, 41, 55, 255));
            ImGui::TextWrapped("%s", error.c_str());
            ImGui::PopStyleColor();
        }
        if (!ui_.statusLine.empty())
            layout::TextWrappedDisabled(ui_.statusLine.c_str());
    }

    void RagdollPanel::drawInstances(ragdoll::RagdollManager& manager)
    {
        syncInstances(manager);

        // Адаптер — хоста (скелет загружается вкладкой Animation), профиль —
        // панели; один скелет — один экземпляр (спецификация v1.2, § 6.2).
        ragdoll::SkeletonAdapter* adapter = host_.skeletonAdapter(0);
        const bool noInstances = manager.instanceCount() == 0;

        ImGui::BeginDisabled(!(noInstances && profileLoaded_ && adapter != nullptr));
        if (ImGui::Button("Создать"))
        {
            const ragdoll::RagdollHandle handle = manager.create(profile_, *adapter);
            if (!handle.isValid())
                ui_.statusLine = manager.lastError();
            else
            {
                syncInstances(manager);     // имя выдаётся в этом же кадре
                ui_.statusLine.clear();     // строка статуса сбрасывается (§ 7.2)
            }
        }
        ImGui::EndDisabled();
        layout::SameLineIfFits("Активировать");

        const ragdoll::RagdollHandle handle = ui_.selected;
        const ragdoll::RagdollInstance* selected =
            handle.isValid() ? manager.get(handle) : nullptr;

        ImGui::BeginDisabled(selected == nullptr
                             || selected->state() != ragdoll::InstanceState::Inactive);
        if (ImGui::Button("Активировать"))
        {
            if (manager.activate(handle, nullptr))
                ui_.statusLine.clear();     // строка статуса сбрасывается (§ 7.2)
            else
                ui_.statusLine = manager.lastError().empty()
                                  ? std::string("Экземпляр не в состоянии Inactive")
                                  : manager.lastError();
        }
        ImGui::EndDisabled();
        layout::SameLineIfFits("Удалить");

        ImGui::BeginDisabled(selected == nullptr);
        if (ImGui::Button("Удалить"))
        {
            manager.destroy(handle);
            ui_.selected = ragdoll::RagdollHandle::invalid();
            ui_.statusLine = "Экземпляр удалён";
        }
        ImGui::EndDisabled();

        if (adapter == nullptr)
            layout::TextWrappedDisabled(kNoSkeleton);
        else if (!noInstances)
            layout::TextWrappedDisabled("Экземпляр уже существует: один скелет — один экземпляр.");
        else if (!profileLoaded_)
            layout::TextWrappedDisabled("Экземпляров нет. Загрузите профиль и нажмите «Создать».");
        else
            layout::TextWrappedDisabled("Экземпляров нет. Нажмите «Создать».");

        for (const InstanceInfo& info : ui_.instances)
        {
            const ragdoll::InstanceState state = stateOf(manager, info.handle);

            const char* statusText = "Inactive";
            ImU32 statusColor = IM_COL32(120, 120, 120, 255);
            if (state == ragdoll::InstanceState::Active)
            {
                statusText = "Active";
                statusColor = IM_COL32(0, 158, 47, 255);
            }
            else if (state == ragdoll::InstanceState::Stable)
            {
                statusText = "Stable";
                statusColor = IM_COL32(255, 161, 0, 255);
            }

            // Идентификатор строки — имя: номера не переиспользуются.
            const std::string label = info.name + "##" + info.name;
            if (ImGui::Selectable(label.c_str(), handle == info.handle))
                ui_.selected = info.handle;
            ImGui::SameLine();
            const float statusWidth = ImGui::CalcTextSize(statusText).x;
            ImGui::SameLine(ImGui::GetWindowWidth() - statusWidth - 8.0f);
            ImGui::TextColored(ImColor(statusColor), "%s", statusText);
        }
    }

    void RagdollPanel::drawProfile()
    {
        if (ui_.profileFiles.empty())
            scanProfiles();

        // Имя в именованную строку: c_str() временного std::string повисает
        // сразу после выражения, а BeginCombo читает превью весь кадр.
        const std::string previewName =
            ui_.profileChoice < static_cast<int>(ui_.profileFiles.size())
                ? basename(ui_.profileFiles[ui_.profileChoice])
                : std::string("-");
        if (ImGui::BeginCombo("##profile", previewName.c_str()))
        {
            for (int index = 0; index < static_cast<int>(ui_.profileFiles.size()); ++index)
            {
                const bool selected = ui_.profileChoice == index;
                if (ImGui::Selectable(basename(ui_.profileFiles[index]).c_str(), selected))
                    ui_.profileChoice = index;
            }
            ImGui::EndCombo();
        }

        // Профиль проверяется против скелета: без скелета загрузка недоступна.
        ImGui::BeginDisabled(ui_.profileFiles.empty() || host_.skeletonAdapter(0) == nullptr);
        if (ImGui::Button("Загрузить..."))
            loadSelectedProfile();
        ImGui::EndDisabled();
        layout::SameLineIfFits("Обновить список");

        // Список пересканируется по требованию (файлы добавлены в каталог).
        if (ImGui::Button("Обновить список"))
        {
            scanProfiles();
            ui_.statusLine = "Профилей в каталоге: " + std::to_string(ui_.profileFiles.size());
        }
        layout::SameLineIfFits("Редактировать...");

        ImGui::BeginDisabled(ui_.loadedPath.empty());
        if (ImGui::Button("Редактировать..."))
            openExternalEditor();
        ImGui::EndDisabled();

        if (host_.skeletonAdapter(0) == nullptr)
            layout::TextWrappedDisabled(kNoSkeleton);
        if (ui_.profileFiles.empty())
            ImGui::TextDisabled("Профилей нет в каталоге %s", profilesDirectory_.c_str());

        // В версии 1.0 профиль хранится в XML и правится внешним редактором:
        // сериализатора профиля в плагине нет, сохранение выполняет редактор.
        ImGui::BeginDisabled(true);
        ImGui::Button("Сохранить...");
        ImGui::EndDisabled();
        layout::TextWrappedDisabled("Правка — во внешнем редакторе; сохранение выполняет он.");
    }

    void RagdollPanel::drawControl(ragdoll::RagdollManager& manager)
    {
        const ragdoll::RagdollHandle handle = ui_.selected;
        const ragdoll::RagdollInstance* selected =
            handle.isValid() ? manager.get(handle) : nullptr;
        const bool active = selected != nullptr
                         && selected->state() == ragdoll::InstanceState::Active;

        bool anyActive = false;
        for (size_t index = 0; index < manager.instanceCount(); ++index)
        {
            const ragdoll::RagdollInstance* instance = manager.instanceAt(index);
            anyActive = anyActive || (instance != nullptr
                                      && instance->state() == ragdoll::InstanceState::Active);
        }

        // Тело по умолчанию — корневое тело профиля выбранного экземпляра.
        const std::size_t root = selected != nullptr ? rootBodyId(selected->profile()) : 0;

        // Подпись слева, поле фиксированной ширины: на узкой панели поле не
        // уезжает за правый край. Кнопки переносятся, если не помещаются.
        ImGui::BeginDisabled(!active);
        layout::LabelAndItemWidth("Направление", 0.6f, 140.0f);
        if (ImGui::BeginCombo("##direction", kDirectionLabels[ui_.forceDirection]))
        {
            for (int index = 0; index < kDirectionCount; ++index)
            {
                const bool isChosen = ui_.forceDirection == index;
                if (ImGui::Selectable(kDirectionLabels[index], isChosen))
                    ui_.forceDirection = index;
            }
            ImGui::EndCombo();
        }
        // Пределы DragScalar передаются указателями (const void*).
        const double magnitudeMin = 0.0;
        const double magnitudeMax = 10000.0;
        layout::LabelAndItemWidth("Величина, Н", 0.6f, 140.0f);
        ImGui::DragScalar("##magnitude", ImGuiDataType_Double, &ui_.forceMagnitude,
                          1.0, &magnitudeMin, &magnitudeMax, "%.1f");
        if (ImGui::Button("Применить"))
        {
            const osg::Vec3d force = kDirectionVectors[ui_.forceDirection]
                                   * ui_.forceMagnitude;
            if (!manager.applyForce(handle, static_cast<ragdoll::RagdollBodyId>(root), force))
                ui_.statusLine = manager.lastError().empty()
                                  ? std::string("Экземпляр не в состоянии Active")
                                  : manager.lastError();
        }
        layout::SameLineIfFits("Импульс");
        if (ImGui::Button("Импульс"))
        {
            const osg::Vec3d impulse = kDirectionVectors[ui_.forceDirection]
                                     * ui_.forceMagnitude;
            if (!manager.applyImpulse(handle, static_cast<ragdoll::RagdollBodyId>(root), impulse))
                ui_.statusLine = manager.lastError().empty()
                                  ? std::string("Экземпляр не в состоянии Active")
                                  : manager.lastError();
        }
        ImGui::EndDisabled();

        if (selected == nullptr || !active)
            layout::TextWrappedDisabled("(выберите экземпляр в состоянии Active)");

        ImGui::BeginDisabled(!anyActive);
        if (ImGui::Button("Выполнить"))
            handoverToAnimation(manager);
        ImGui::EndDisabled();
        layout::SameLineIfFits("Переход в анимацию");
        if (!anyActive)
            layout::TextWrappedDisabled("Переход в анимацию (§ 16.3)");
        else
            layout::TextWrappedDisabled("поза тел записывается в скелет");
    }

    void RagdollPanel::drawEnvironment()
    {
        // Статические тела создаёт другой плагин (§ 8 спецификации GUI):
        // секция-заглушка с зафиксированным интерфейсом перехода.
        ImGui::BeginDisabled(true);
        ImGui::Button("Перейти к редактированию...");
        ImGui::EndDisabled();
        layout::TextWrappedDisabled("Статические тела создаётся другим плагином сцены.");
    }

    void RagdollPanel::drawVisualization()
    {
        ImGui::Columns(2, "##viz");
        ImGui::Checkbox("Тела", &ui_.showBodies);
        ImGui::NextColumn();
        ImGui::Checkbox("Центры масс", &ui_.showMassCenters);
        ImGui::NextColumn();
        ImGui::Checkbox("Коллайдеры", &ui_.showColliders);
        ImGui::NextColumn();
        ImGui::Checkbox("Контакты", &ui_.showContacts);
        ImGui::NextColumn();
        ImGui::Checkbox("Суставы и оси", &ui_.showJoints);
        ImGui::NextColumn();
        ImGui::Checkbox("Нормали контактов", &ui_.showContactNormals);
        ImGui::NextColumn();
        ImGui::Columns(1);
    }

    void RagdollPanel::drawStats(ragdoll::RagdollManager& manager)
    {
        const ragdoll::RagdollStatistics& stats = manager.statistics();

        ImGui::Text("Шаг физики: %.2f мс  (%.1f FPS)",
                    stats.lastStepSeconds * 1000.0, fpsMedian());
        ImGui::Text("Контактов: %zu", stats.contactAdded);
        ImGui::Text("Стабилизация: %zu", stats.stableForcedCount);
    }

#if defined(SCENE3D_GUI_TESTS)
    bool RagdollPanel::loadProfileForTests(const std::string& path)
    {
        // Список из одного файла — как после сканирования каталога и выбора.
        ui_.profileFiles = {path};
        ui_.profileChoice = 0;
        loadSelectedProfile();
        return profileLoaded_;
    }
#endif
} // namespace app
