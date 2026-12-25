#include "animationPanel.h"

#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>

#include "scene/Scene.h"
#include "skeleton.h"
#include "animation/animationLoader.h"

#if defined(SCENE3D_BUILD_RAGDOLL)
#include "ragdollPanel.h"
#include "ragdoll/iRagdollPlugin.h"
#include "ragdoll/ragdollManager.h"
#include "ragdoll/skeletonAdapter.h"
#endif

namespace app
{
    namespace
    {
        // Каталог клипов относительно рабочего каталога приложения
        // (приложение запускается из build-каталога, как и skeleton.xml).
        constexpr const char* kAnimationsDir = "../animations";

        std::string basename(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");
            return slash == std::string::npos ? path : path.substr(slash + 1);
        }

        // Дерево костей read-only и складываемое (GUI § 11.3): узел с
        // стрелкой, раскрыт по умолчанию; лист без стрелки. Отступ по
        // глубине даёт сам TreeNode.
        // TreePop вызывается только внутри if (open): TreeNodeEx пушит ID
        // лишь когда узел открыт (контракт ImGui, imgui.h «Widgets: Trees» —
        // «returns true when the node is open, in which case you need to
        // also call TreePop()»); TreePop для закрытого узла сделал бы PopID
        // без пара — underflow IDStack и ассерт «Calling PopID() too many
        // times» при сворачивании узла.
        void drawBoneTree(const skel::Bone& bone)
        {
            if (bone.get_child().empty())
            {
                ImGui::Text("%s", bone.get_id().c_str());
                return;
            }

            if (ImGui::TreeNodeEx(bone.get_id().c_str(), ImGuiTreeNodeFlags_DefaultOpen))
            {
                for (const skel::Bone& child : bone.get_child())
                    drawBoneTree(child);
                ImGui::TreePop();
            }
        }
    } // namespace

    AnimationPanel::AnimationPanel(scene::Scene& host)
        : host_(host)
    {
    }

    void AnimationPanel::resetForNewSkeleton(scene::Scene& host)
    {
        ui_.skeletonFiles.clear();
        ui_.skeletonChoice = 0;
        ui_.clipFiles.clear();
        ui_.clipFileChoice = 0;
        ui_.clips.clear();
        ui_.clipChoice = 0;
        ui_.haveVelocity = false;
        ui_.haveLastRoot = false;
        ui_.statusLine = "Скелет изменён: клипы и выбор сброшены";
        ui_.seenGeneration = host.skeletonGeneration();
    }

    void AnimationPanel::scanSkeletonFiles(scene::Scene& host)
    {
        ui_.skeletonFiles.clear();

        // Каталог текущего файла скелета (§ 11.3.1).
        const std::filesystem::path current(host.skeletonPath());
        const std::filesystem::path directory = current.parent_path();

        std::error_code ec;
        if (std::filesystem::is_directory(directory, ec))
        {
            for (const auto& entry : std::filesystem::directory_iterator(directory, ec))
            {
                if (entry.is_regular_file(ec) && entry.path().extension() == ".xml")
                    ui_.skeletonFiles.push_back(entry.path().string());
            }
        }
        std::sort(ui_.skeletonFiles.begin(), ui_.skeletonFiles.end());

        // Текущий файл всегда в списке.
        if (std::find(ui_.skeletonFiles.begin(), ui_.skeletonFiles.end(),
                      host.skeletonPath()) == ui_.skeletonFiles.end())
            ui_.skeletonFiles.push_back(host.skeletonPath());

        if (ui_.skeletonChoice >= static_cast<int>(ui_.skeletonFiles.size()))
            ui_.skeletonChoice = ui_.skeletonFiles.empty() ? 0
                                                           : static_cast<int>(ui_.skeletonFiles.size()) - 1;
    }

    void AnimationPanel::prepare(scene::Scene& host)
    {
        const auto now = std::chrono::steady_clock::now();
        double frameDt = 0.0;
        if (haveLastPrepare_)
            frameDt = std::chrono::duration<double>(now - lastPrepare_).count();
        lastPrepare_ = now;
        haveLastPrepare_ = true;

        // Смена поколения скелета: сброс клипов и выбора (GUI § 11.3.3).
        if (ui_.seenGeneration != host.skeletonGeneration())
            resetForNewSkeleton(host);

        anim::AnimationSource* source = host.animationSource();
        bool ragdollActive = false;
#if defined(SCENE3D_BUILD_RAGDOLL)
        if (ragdoll::IRagdollPlugin* plugin = host.plugin())
            ragdollActive = plugin->manager().activeCount() > 0;
#endif

        // Тик плеера до физического шага (GUI § 11.7): пока поза принадлежит
        // Ragdoll, проигрывание остановлено (§ 16.4 v1.2).
        if (source != nullptr && source->player().playing() && !ragdollActive)
            source->update(frameDt);

        updateVelocity(host, frameDt);
    }

    void AnimationPanel::updateVelocity(scene::Scene& host, double frameDt)
    {
        bool ragdollActive = false;
#if defined(SCENE3D_BUILD_RAGDOLL)
        if (ragdoll::IRagdollPlugin* plugin = host.plugin())
            ragdollActive = plugin->manager().activeCount() > 0;
#endif

        // Режим Ragdoll: конечная разность позиции корневого тела из
        // снимка отладки (GUI § 11.6; linearVelocities — требование v1.3).
        if (ragdollActive && ragdollPanel_ != nullptr)
        {
            const std::size_t rootBody =
                ragdollPanel_->rootBodyId(ragdollPanel_->profile());
            const osg::Vec3d* rootPosition = nullptr;
            for (const ragdoll::DebugBody& body : ragdollPanel_->debugData().bodies)
            {
                if (body.body == rootBody &&
                    body.state == ragdoll::InstanceState::Active)
                {
                    rootPosition = &body.transform.position;
                    break;
                }
            }
            if (rootPosition != nullptr)
            {
                if (ui_.haveLastRoot && frameDt > 0.0)
                {
                    ui_.velocity = (*rootPosition - ui_.lastRootPosition)
                                 * (1.0 / frameDt);
                    ui_.haveVelocity = true;
                }
                ui_.lastRootPosition = *rootPosition;
                ui_.haveLastRoot = true;
            }
            return;
        }

        // Режим анимации.
        anim::AnimationSource* source = host.animationSource();
        if (source == nullptr)
            return;

#if defined(SCENE3D_BUILD_RAGDOLL)
        // Реальная скорость адаптера: профиль привязан и есть два отсчёта.
        if (ragdollPanel_ != nullptr && ragdollPanel_->hasProfile())
        {
            ragdoll::SkeletonAdapter* adapter = host.skeletonAdapter(0);
            ragdoll::SkeletonMotion motion;
            const std::size_t rootBody =
                ragdollPanel_->rootBodyId(ragdollPanel_->profile());
            if (adapter != nullptr && adapter->readMotion(motion) &&
                rootBody < motion.linear.size())
            {
                ui_.velocity = motion.linear[rootBody];
                ui_.haveVelocity = true;
                return;
            }
        }
#endif

        // Запасное значение: конечная разность позы корневого кости плеера.
        anim::AnimationPlayer& player = source->player();
        if (player.clip() != nullptr)
        {
            std::vector<anim::BonePose> poses;
            player.evaluate(player.time(), poses);
            const std::size_t rootBone = player.rootBoneIndex();
            if (rootBone < poses.size())
            {
                if (ui_.haveLastRoot && frameDt > 0.0)
                {
                    ui_.velocity = (poses[rootBone].position - ui_.lastRootPosition)
                                 * (1.0 / frameDt);
                    ui_.haveVelocity = true;
                }
                ui_.lastRootPosition = poses[rootBone].position;
                ui_.haveLastRoot = true;
            }
        }
    }

    void AnimationPanel::drawSections(scene::Scene& host)
    {
        if (ImGui::CollapsingHeader("Скелет", ImGuiTreeNodeFlags_DefaultOpen))
            drawSkeletonSection(host);
        if (ImGui::CollapsingHeader("Анимации", ImGuiTreeNodeFlags_DefaultOpen))
            drawClipsSection(host);
        if (ImGui::CollapsingHeader("Проигрывание", ImGuiTreeNodeFlags_DefaultOpen))
            drawPlaybackSection(host);
        if (ImGui::CollapsingHeader("Поза и скорость", ImGuiTreeNodeFlags_DefaultOpen))
            drawPoseSection(host);
    }

    void AnimationPanel::drawSkeletonSection(scene::Scene& host)
    {
        skel::Skeleton* skeleton = host.skeleton(0);
        if (skeleton == nullptr)
        {
            ImGui::TextDisabled("Скелет не загружен");
            return;
        }

        bool ragdollActive = false;
#if defined(SCENE3D_BUILD_RAGDOLL)
        if (ragdoll::IRagdollPlugin* plugin = host.plugin())
            ragdollActive = plugin->manager().activeCount() > 0;
#endif

        ImGui::Text("%s · костей: %zu",
                    basename(host.skeletonPath()).c_str(), skeleton->bones.size());

        // Список файлов скелета; пересканируется после каждой загрузки (§ 11.3.1).
        if (ui_.skeletonFiles.empty())
            scanSkeletonFiles(host);

        // Имя в именованную строку: c_str() временного std::string повисает
        // сразу после выражения, а BeginCombo читает превью весь кадр.
        const std::string previewName =
            ui_.skeletonChoice < static_cast<int>(ui_.skeletonFiles.size())
                ? basename(ui_.skeletonFiles[ui_.skeletonChoice])
                : std::string("-");
        if (ImGui::BeginCombo("##skeleton", previewName.c_str()))
        {
            for (int index = 0; index < static_cast<int>(ui_.skeletonFiles.size()); ++index)
            {
                const bool selected = ui_.skeletonChoice == index;
                if (ImGui::Selectable(basename(ui_.skeletonFiles[index]).c_str(), selected))
                    ui_.skeletonChoice = index;
            }
            ImGui::EndCombo();
        }

        // Загрузка и перезагрузка: поза принадлежит Ragdoll — выключены (§ 16.4).
        ImGui::BeginDisabled(ragdollActive || ui_.skeletonFiles.empty());
        if (ImGui::Button("Загрузить скелет..."))
        {
            std::string error;
            if (host.loadSkeleton(ui_.skeletonFiles[ui_.skeletonChoice], &error))
                ui_.statusLine = "Скелет загружен: "
                               + basename(ui_.skeletonFiles[ui_.skeletonChoice]);
            else
                ui_.statusLine = error.empty() ? "Скелет не загружен" : error;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();

        ImGui::BeginDisabled(ragdollActive);
        if (ImGui::Button("Перезагрузить"))
        {
            std::string error;
            if (host.loadSkeleton(host.skeletonPath(), &error))
                ui_.statusLine = "Скелет перезагружен";
            else
                ui_.statusLine = error.empty() ? "Скелет не загружен" : error;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();

        anim::AnimationSource* source = host.animationSource();
        ImGui::BeginDisabled(ragdollActive || source == nullptr);
        if (ImGui::Button("Bind pose"))
        {
            source->resetToBind();
            ui_.statusLine = "Возврат к bind-позе";
        }
        ImGui::EndDisabled();

        if (!ui_.statusLine.empty())
            ImGui::TextDisabled("%s", ui_.statusLine.c_str());

        ImGui::TextDisabled("Дерево костей:");
        drawBoneTree(skeleton->skeleton);
    }

    void AnimationPanel::drawClipsSection(scene::Scene& host)
    {
        // Список файлов клипов: сканируется по требованию (§ 11.4).
        if (ui_.clipFiles.empty())
        {
            std::string error;
            anim::scanAnimationDirectory(kAnimationsDir, ui_.clipFiles, error);
            if (ui_.clipFiles.empty() && !error.empty())
                ui_.statusLine = error;
        }

        const std::string previewName =
            ui_.clipFileChoice < static_cast<int>(ui_.clipFiles.size())
                ? basename(ui_.clipFiles[ui_.clipFileChoice])
                : std::string("-");
        if (ImGui::BeginCombo("##clipFile", previewName.c_str()))
        {
            for (int index = 0; index < static_cast<int>(ui_.clipFiles.size()); ++index)
            {
                const bool selected = ui_.clipFileChoice == index;
                if (ImGui::Selectable(basename(ui_.clipFiles[index]).c_str(), selected))
                    ui_.clipFileChoice = index;
            }
            ImGui::EndCombo();
        }

        ImGui::BeginDisabled(ui_.clipFiles.empty());
        if (ImGui::Button("Загрузить анимации..."))
        {
            skel::Skeleton* skeleton = host.skeleton(0);
            anim::AnimationClip clip;
            std::string error;
            if (skeleton == nullptr)
            {
                ui_.statusLine = "Скелет не загружен";
            }
            else if (anim::loadAnimationClip(ui_.clipFiles[ui_.clipFileChoice],
                                             *skeleton, clip, error))
            {
                ui_.clips.push_back(std::move(clip));
                ui_.clipChoice = static_cast<int>(ui_.clips.size()) - 1;
                ui_.statusLine = "Клип загружен: " + clip.name;
            }
            else
            {
                ui_.statusLine = error;
            }
        }
        ImGui::EndDisabled();

        // Список загруженных клипов: имя, длительность, fps.
        if (ui_.clips.empty())
        {
            ImGui::TextDisabled("Клипов нет. Нажмите «Загрузить анимации...»");
        }
        else
        {
            for (int index = 0; index < static_cast<int>(ui_.clips.size()); ++index)
            {
                const anim::AnimationClip& clip = ui_.clips[index];
                char label[128];
                std::snprintf(label, sizeof(label), "%s  %.2f с  %d fps##%s",
                              clip.name.c_str(), clip.duration, clip.fps, clip.name.c_str());
                const bool selected = ui_.clipChoice == index;
                if (ImGui::Selectable(label, selected))
                    ui_.clipChoice = index;
            }
            if (ui_.clipChoice >= static_cast<int>(ui_.clips.size()))
                ui_.clipChoice = static_cast<int>(ui_.clips.size()) - 1;

            ImGui::BeginDisabled(ui_.clips.empty());
            if (ImGui::Button("Удалить выбранную"))
            {
                ui_.clips.erase(ui_.clips.begin() + ui_.clipChoice);
                if (ui_.clipChoice >= static_cast<int>(ui_.clips.size()))
                    ui_.clipChoice = static_cast<int>(ui_.clips.size()) - 1;
                ui_.statusLine = "Клип удалён";
            }
            ImGui::EndDisabled();
        }

        if (!ui_.statusLine.empty())
            ImGui::TextDisabled("%s", ui_.statusLine.c_str());
    }

    void AnimationPanel::drawPlaybackSection(scene::Scene& host)
    {
        anim::AnimationSource* source = host.animationSource();
        const bool available = source != nullptr && source->player().clip() != nullptr;
        bool ragdollActive = false;
#if defined(SCENE3D_BUILD_RAGDOLL)
        if (ragdoll::IRagdollPlugin* plugin = host.plugin())
            ragdollActive = plugin->manager().activeCount() > 0;
#endif
        // Поза принадлежит Ragdoll — проигрывание выключено (GUI § 11.5).
        const bool disabled = !available || ragdollActive;

        ImGui::BeginDisabled(disabled);
        {
            if (source != nullptr)
            {
                if (ImGui::Button("Пуск"))
                    source->player().play();
                ImGui::SameLine();
                if (ImGui::Button("Пауза"))
                    source->player().pause();
                ImGui::SameLine();
                if (ImGui::Button("Стоп"))
                {
                    source->player().stop();
                    source->applyAt(0.0);
                }
            }
        }
        ImGui::EndDisabled();

        const double speedMin = 0.25;
        const double speedMax = 4.0;
        ImGui::BeginDisabled(disabled);
        if (ImGui::DragScalar("Скорость", ImGuiDataType_Double, &ui_.speed,
                              0.05, &speedMin, &speedMax, "%.2f ×"))
        {
            if (source != nullptr)
                source->player().setSpeed(ui_.speed);
        }
        ImGui::EndDisabled();

        // Таймлайн: scrub задаёт время (§ 11.5).
        double time = 0.0;
        double duration = 0.0;
        if (source != nullptr)
        {
            time = source->player().time();
            duration = source->player().duration();
        }
        const double timeMin = 0.0;
        ImGui::BeginDisabled(disabled || duration <= 0.0);
        if (source != nullptr &&
            ImGui::SliderScalar("##timeline", ImGuiDataType_Double, &time,
                                &timeMin, &duration, "%.2f с"))
        {
            source->player().seek(time);
        }
        ImGui::EndDisabled();
        ImGui::Text("Время: %.2f / %.2f с", time, duration);

        ImGui::BeginDisabled(disabled);
        if (ImGui::Checkbox("Зациклить", &ui_.loop))
        {
            if (source != nullptr)
                source->player().setLoop(ui_.loop);
        }
        ImGui::EndDisabled();

        // Запустить Ragdoll: стоп анимации и симуляция из текущей позы
        // (GUI § 11.5; публичного API плагина достаточно).
#if defined(SCENE3D_BUILD_RAGDOLL)
        // plugin вне условия: нужен внутри обработчика кнопки.
        ragdoll::IRagdollPlugin* plugin = host.plugin();
        bool canStart = plugin != nullptr && !ragdollActive
                     && ragdollPanel_ != nullptr && ragdollPanel_->hasProfile();

        ImGui::BeginDisabled(!canStart);
        if (ImGui::Button("Запустить Ragdoll"))
        {
            source->player().pause();
            ragdoll::RagdollManager& manager = plugin->manager();
            const ragdoll::RagdollHandle handle =
                manager.create(ragdollPanel_->profile(), *host.skeletonAdapter(0));
            if (!handle.isValid())
                ui_.statusLine = manager.lastError();
            else if (!manager.activate(handle, nullptr))
                ui_.statusLine = manager.lastError();
            else
            {
                ui_.statusLine = "Ragdoll запущен из текущей позы";
                ui_.haveVelocity = false;
                ui_.haveLastRoot = false;
            }
        }
        ImGui::EndDisabled();
        if (!canStart)
            ImGui::TextDisabled("Нет плагина, есть экземпляр Active или профиль не загружен");
#else
        ImGui::BeginDisabled(true);
        ImGui::Button("Запустить Ragdoll");
        ImGui::EndDisabled();
        ImGui::TextDisabled("Плагин Ragdoll не собран");
#endif

        if (!ui_.statusLine.empty())
            ImGui::TextDisabled("%s", ui_.statusLine.c_str());
    }

    void AnimationPanel::drawPoseSection(scene::Scene& host)
    {
        bool ragdollActive = false;
#if defined(SCENE3D_BUILD_RAGDOLL)
        if (ragdoll::IRagdollPlugin* plugin = host.plugin())
            ragdollActive = plugin->manager().activeCount() > 0;
#endif

        // Индикатор управления позой (§ 11.6).
        if (ragdollActive)
            ImGui::TextColored(ImColor(70.0f / 255.0f, 120.0f / 255.0f, 1.0f),
                               "Управление позой:  Ragdoll");
        else
            ImGui::TextColored(ImColor(0.0f, 158.0f / 255.0f, 47.0f / 255.0f),
                               "Управление позой:  Анимация");

        // Линейная скорость корневого тела (м/с, со знаком).
        if (ui_.haveVelocity)
        {
            ImGui::Text("Линейная скорость (корневое тело):  "
                        "X: %+.2f  Y: %+.2f  Z: %+.2f  м/с",
                        ui_.velocity[0], ui_.velocity[1], ui_.velocity[2]);
        }
        else
        {
            ImGui::TextDisabled("Линейная скорость:  —");
        }
    }

#if defined(SCENE3D_GUI_TESTS)
    void AnimationPanel::drawBoneTreeForTests(scene::Scene& host)
    {
        skel::Skeleton* skeleton = host.skeleton(0);
        if (skeleton != nullptr)
            drawBoneTree(skeleton->skeleton);
    }
#endif
} // namespace app