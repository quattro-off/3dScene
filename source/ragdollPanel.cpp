#include "ragdollPanel.h"

#include "imgui.h"

#include "ragdoll/iRagdollPlugin.h"
#include "ragdoll/ragdollInstance.h"
#include "ragdoll/ragdollManager.h"
#include "ragdoll/skeletonAdapter.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace app
{
    namespace
    {
        // Каталог профилей относительно рабочего каталога приложения
        // (приложение запускается из build-каталога, как и skeleton.xml).
        constexpr const char* kProfilesDir = "../plugins/ragdoll/profiles";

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

    RagdollPanel::RagdollPanel(ragdoll::SkeletonAdapter& skeleton)
        : skeleton_(skeleton)
    {
    }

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
        if (std::filesystem::is_directory(kProfilesDir, ec))
        {
            for (const auto& entry : std::filesystem::directory_iterator(kProfilesDir, ec))
            {
                if (entry.is_regular_file(ec) && entry.path().extension() == ".xml")
                    ui_.profileFiles.push_back(entry.path().string());
            }
        }
        std::sort(ui_.profileFiles.begin(), ui_.profileFiles.end());

        if (ui_.profileFiles.empty())
            ui_.statusLine = "Профилей нет в каталоге " + std::string(kProfilesDir);
        if (ui_.profileChoice >= static_cast<int>(ui_.profileFiles.size()))
            ui_.profileChoice = ui_.profileFiles.empty() ? 0
                                                         : static_cast<int>(ui_.profileFiles.size()) - 1;
    }

    void RagdollPanel::loadSelectedProfile()
    {
        if (ui_.profileChoice < 0
            || ui_.profileChoice >= static_cast<int>(ui_.profileFiles.size()))
            return;

        const std::string path = ui_.profileFiles[ui_.profileChoice];
        std::string error;
        if (ragdoll::loadRagdollProfile(path, skeleton_, profile_, error))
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
        if (!profileLoaded_ || ui_.loadedPath.empty())
            return;

        const unsigned long long now = writeTimeOf(ui_.loadedPath);
        if (now == 0 || now == ui_.loadedWriteTime)
            return;

        ui_.loadedWriteTime = now;   // даже при ошибке: не повторять каждый кадр
        std::string error;
        if (ragdoll::loadRagdollProfile(ui_.loadedPath, skeleton_, profile_, error))
            ui_.statusLine = "Профиль перечитан после внешней правки";
        else
            ui_.statusLine = "Внешняя правка не загружена: " + error;
    }

    void RagdollPanel::handoverToAnimation(ragdoll::RagdollManager& manager)
    {
        std::vector<ragdoll::RagdollHandle> toDestroy;
        for (const InstanceInfo& info : ui_.instances)
        {
            if (stateOf(manager, info.handle) == ragdoll::InstanceState::Active)
                toDestroy.push_back(info.handle);
        }
        if (toDestroy.empty())
            return;

        // § 16.3: поза физических тел записывается в скелет, экземпляры удаляются —
        // управление позой возвращается источнику (анимации).
        for (const ragdoll::RagdollHandle handle : toDestroy)
        {
            ragdoll::SkeletonPose pose;
            for (const ragdoll::DebugBody& body : debug_.bodies)
            {
                if (body.instance == handle)
                    pose.push_back(body.transform);
            }
            if (pose.size() == profile_.bodies.size())
                skeleton_.writePose(pose);
            manager.destroy(handle);
        }

        // Записи удалённых экземпляров убираем из списка.
        std::erase_if(ui_.instances, [&](const InstanceInfo& info)
                      {
                          return std::find(toDestroy.begin(), toDestroy.end(),
                                           info.handle) != toDestroy.end();
                      });
        ui_.selected = -1;
        ui_.statusLine = "Управление передано анимации";
    }

    void RagdollPanel::prepare(ragdoll::IRagdollPlugin& plugin)
    {
        ragdoll::RagdollManager& manager = plugin.manager();

        // Снимок состояния: один раз за кадр (§ 12 спецификации GUI).
        debug_ = {};
        manager.collectDebugData(debug_);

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
            ImGui::TextDisabled("%s", ui_.statusLine.c_str());
    }

    void RagdollPanel::drawInstances(ragdoll::RagdollManager& manager)
    {
        // Записи исчезнувших экземпляров (удалены вне панели) убираем из списка.
        std::erase_if(ui_.instances, [&](const InstanceInfo& info)
                      {
                          return manager.get(info.handle) == nullptr;
                      });
        ui_.selected = std::min(ui_.selected, static_cast<int>(ui_.instances.size()) - 1);

        const bool hasSelected = ui_.selected >= 0
                              && ui_.selected < static_cast<int>(ui_.instances.size());
        const ragdoll::InstanceState selectedState =
            hasSelected ? stateOf(manager, ui_.instances[ui_.selected].handle)
                        : ragdoll::InstanceState::PendingRemoval;

        ImGui::BeginDisabled(!(ui_.instances.empty() && profileLoaded_));
        if (ImGui::Button("Создать"))
        {
            const ragdoll::RagdollHandle handle = manager.create(profile_, skeleton_);
            if (!handle.isValid())
                ui_.statusLine = manager.lastError();
            else
            {
                ui_.instances.push_back(
                    InstanceInfo{handle, "Ragdoll #" + std::to_string(ui_.nextNumber++)});
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();

        ImGui::BeginDisabled(!(hasSelected && selectedState == ragdoll::InstanceState::Inactive));
        if (ImGui::Button("Активировать"))
        {
            const bool ok = manager.activate(ui_.instances[ui_.selected].handle, nullptr);
            if (!ok)
                ui_.statusLine = manager.lastError().empty()
                                  ? "Экземпляр не в состоянии Inactive"
                                  : manager.lastError();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();

        ImGui::BeginDisabled(!(hasSelected && selectedState != ragdoll::InstanceState::PendingRemoval));
        if (ImGui::Button("Удалить"))
        {
            manager.destroy(ui_.instances[ui_.selected].handle);
            ui_.instances.erase(ui_.instances.begin() + ui_.selected);
            ui_.selected = -1;
            ui_.statusLine = "Экземпляр удалён";
        }
        ImGui::EndDisabled();

        if (ui_.instances.empty())
        {
            ImGui::TextDisabled("Экземпляров нет. Загрузите профиль и нажмите «Создать».");
            return;
        }

        for (int index = 0; index < static_cast<int>(ui_.instances.size()); ++index)
        {
            const InstanceInfo& info = ui_.instances[index];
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

            const bool selected = ui_.selected == index;
            if (ImGui::Selectable((info.name + "##" + info.name).c_str(), selected))
                ui_.selected = index;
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

        ImGui::BeginDisabled(ui_.profileFiles.empty());
        if (ImGui::Button("Загрузить..."))
            loadSelectedProfile();
        ImGui::EndDisabled();
        ImGui::SameLine();

        ImGui::BeginDisabled(ui_.loadedPath.empty());
        if (ImGui::Button("Редактировать..."))
            openExternalEditor();
        ImGui::EndDisabled();

        // В версии 1.0 профиль хранится в XML и правится внешним редактором:
        // сериализатора профиля в плагине нет, сохранение выполняет редактор.
        ImGui::BeginDisabled(true);
        ImGui::Button("Сохранить...");
        ImGui::EndDisabled();
        ImGui::TextDisabled("Правка — во внешнем редакторе; сохранение выполняет он.");
    }

    void RagdollPanel::drawControl(ragdoll::RagdollManager& manager)
    {
        const bool hasSelected = ui_.selected >= 0
                              && ui_.selected < static_cast<int>(ui_.instances.size());
        const ragdoll::RagdollHandle handle =
            hasSelected ? ui_.instances[ui_.selected].handle
                        : ragdoll::RagdollHandle::invalid();
        const bool active = hasSelected
                         && stateOf(manager, handle) == ragdoll::InstanceState::Active;

        bool anyActive = false;
        for (const InstanceInfo& info : ui_.instances)
            anyActive = anyActive || stateOf(manager, info.handle)
                                     == ragdoll::InstanceState::Active;

        const std::size_t root = rootBodyId(profile_);

        ImGui::BeginDisabled(!active);
        if (ImGui::BeginCombo("##direction", kDirectionLabels[ui_.forceDirection]))
        {
            for (int index = 0; index < kDirectionCount; ++index)
            {
                const bool selected = ui_.forceDirection == index;
                if (ImGui::Selectable(kDirectionLabels[index], selected))
                    ui_.forceDirection = index;
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        // Пределы DragScalar передаются указателями (const void*).
        const double magnitudeMin = 0.0;
        const double magnitudeMax = 10000.0;
        ImGui::DragScalar("Магнитуда", ImGuiDataType_Double, &ui_.forceMagnitude,
                          1.0, &magnitudeMin, &magnitudeMax, "%.1f");
        if (ImGui::Button("Применить"))
        {
            const osg::Vec3d force = kDirectionVectors[ui_.forceDirection]
                                   * ui_.forceMagnitude;
            if (!manager.applyForce(handle, static_cast<ragdoll::RagdollBodyId>(root), force))
                ui_.statusLine = manager.lastError().empty()
                                  ? "Экземпляр не в состоянии Active"
                                  : manager.lastError();
        }
        ImGui::SameLine();
        if (ImGui::Button("Импульс"))
        {
            const osg::Vec3d impulse = kDirectionVectors[ui_.forceDirection]
                                     * ui_.forceMagnitude;
            if (!manager.applyImpulse(handle, static_cast<ragdoll::RagdollBodyId>(root), impulse))
                ui_.statusLine = manager.lastError().empty()
                                  ? "Экземпляр не в состоянии Active"
                                  : manager.lastError();
        }
        ImGui::EndDisabled();

        if (!hasSelected || !active)
            ImGui::TextDisabled("(выберите экземпляр в состоянии Active)");

        ImGui::BeginDisabled(!anyActive);
        if (ImGui::Button("Выполнить"))
            handoverToAnimation(manager);
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (!anyActive)
            ImGui::TextDisabled("Переход в анимацию (§ 16.3)");
        else
            ImGui::TextDisabled("поза тел записывается в скелет");
    }

    void RagdollPanel::drawEnvironment()
    {
        // Статические тела создаёт другой плагин (§ 8 спецификации GUI):
        // секция-заглушка с зафиксированным интерфейсом перехода.
        ImGui::BeginDisabled(true);
        ImGui::Button("Перейти к редактированию...");
        ImGui::EndDisabled();
        ImGui::TextDisabled("Статические тела создаётся другим плагином сцены.");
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
} // namespace app