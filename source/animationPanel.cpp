#include "animationPanel.h"

#include "imgui.h"

#include <algorithm>
#include <filesystem>
#include <string>

#include "scene/Scene.h"
#include "panelLayout.h"
#include "skeleton.h"
#include "animation/animationSource.h"

#if defined(SCENE3D_BUILD_RAGDOLL)
#include "ragdollPanel.h"
#include "ragdoll/iRagdollPlugin.h"
#include "ragdoll/ragdollInstance.h"
#include "ragdoll/ragdollManager.h"
#include "ragdoll/skeletonAdapter.h"
#endif

namespace app
{
    namespace
    {
        // Файл скелета, выбираемый в списке до первой загрузки.
        constexpr const char* kDefaultSkeletonFile = "skeleton.xml";

        std::string basename(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");
            return slash == std::string::npos ? path : path.substr(slash + 1);
        }

        // Один и тот же файл: каталоги из разных источников могут отличаться
        // разделителем и записью пути.
        bool samePath(const std::string& a, const std::string& b)
        {
            if (a.empty() || b.empty())
                return false;
            return std::filesystem::path(a).lexically_normal()
                == std::filesystem::path(b).lexically_normal();
        }

#if defined(SCENE3D_BUILD_RAGDOLL)
        // Поза принадлежит Ragdoll: есть экземпляр в состоянии Active
        // (спецификация Ragdoll v1.2 § 16.4).
        bool ragdollOwnsPose(scene::Scene& host)
        {
            ragdoll::IRagdollPlugin* plugin = host.plugin();
            if (plugin == nullptr)
                return false;

            ragdoll::RagdollManager& manager = plugin->manager();
            for (size_t index = 0; index < manager.instanceCount(); ++index)
            {
                const ragdoll::RagdollInstance* instance = manager.instanceAt(index);
                if (instance != nullptr && instance->state() == ragdoll::InstanceState::Active)
                    return true;
            }
            return false;
        }
#else
        bool ragdollOwnsPose(scene::Scene&) { return false; }
#endif

        // Дерево костей read-only и складываемое (GUI § 11.3): узел с
        // стрелкой, раскрыт по умолчанию; лист без стрелки. Отступ по
        // глубине даёт сам TreeNode.
        // TreePop вызывается только внутри if (open): TreeNodeEx пушит ID
        // лишь когда узел открыт (контракт ImGui, imgui.h «Widgets: Trees» —
        // «returns true when the node is open, in which case you need to
        // also call TreePop()»); TreePop для закрытого узла сделал бы PopID
        // без пары — underflow IDStack и ассерт «Calling PopID() too many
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

    AnimationPanel::AnimationPanel(scene::Scene& host, const std::string& animationDirectory)
        : host_(host), animationDirectory_(animationDirectory)
    {
        // Список файлов готов к первому кадру: скелет загружается только здесь.
        scanSkeletonFiles(host);
    }

    void AnimationPanel::syncGeneration(scene::Scene& host)
    {
        if (ui_.seenGeneration == host.skeletonGeneration())
            return;

        // Скелет загружен или заменён вне панели: список файлов — каталог
        // нового скелета, отсчёты скорости — заново (GUI § 11.3.3).
        ui_.seenGeneration = host.skeletonGeneration();
        ui_.haveVelocity = false;
        ui_.haveLastRoot = false;
        scanSkeletonFiles(host);
        ui_.statusLine = host.skeletonCount() > 0
                             ? "Скелет изменён: " + basename(host.skeletonPath())
                             : std::string("Скелет не загружен");
    }

    void AnimationPanel::scanSkeletonFiles(scene::Scene& host)
    {
        ui_.skeletonFiles.clear();

        // Каталог данных анимации (§ 11.3.1), пока скелет не загружен ---
        // animations/ в каталоге данных приложения: skeleton.xml, клипы, бленд-спейсы.
        const std::string current = host.skeletonPath();
        const std::filesystem::path directory =
            !current.empty() ? std::filesystem::path(current).parent_path()
            : std::filesystem::path(animationDirectory_.empty() ? "." : animationDirectory_);
        ui_.skeletonDirectory = directory.string();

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

        // Выбор в списке: текущий файл скелета; до первой загрузки — skeleton.xml,
        // а если его нет — первый в списке.
        ui_.skeletonChoice = 0;
        for (int index = 0; index < static_cast<int>(ui_.skeletonFiles.size()); ++index)
        {
            const bool isCurrent = !current.empty() && samePath(ui_.skeletonFiles[index], current);
            const bool isDefault = current.empty()
                                && basename(ui_.skeletonFiles[index]) == kDefaultSkeletonFile;
            if (isCurrent || isDefault)
            {
                ui_.skeletonChoice = index;
                break;
            }
        }
    }

    bool AnimationPanel::loadSkeletonFile(scene::Scene& host, const std::string& path)
    {
        const bool sameFile = samePath(path, host.skeletonPath());

        // Замену выполняет хост (GUI § 11.3.2): при ошибке сцена остаётся прежней.
        std::string error;
        if (!host.loadSkeleton(path, &error))
        {
            ui_.statusLine = error.empty() ? "Скелет не загружен: " + path : error;
            return false;
        }

        // Поколение уже новое: syncGeneration не должен затирать строку статуса.
        ui_.seenGeneration = host.skeletonGeneration();
        ui_.haveVelocity = false;
        ui_.haveLastRoot = false;
        scanSkeletonFiles(host);

        const skel::Skeleton* skeleton = host.skeleton(0);
        ui_.statusLine = std::string(sameFile ? "Скелет перезагружен: " : "Скелет загружен: ")
                       + basename(host.skeletonPath())
                       + " · костей: "
                       + std::to_string(skeleton != nullptr ? skeleton->bones.size() : 0u);
        return true;
    }

    void AnimationPanel::prepare(scene::Scene& host)
    {
        const auto now = std::chrono::steady_clock::now();
        double frameDt = 0.0;
        if (haveLastPrepare_)
            frameDt = std::chrono::duration<double>(now - lastPrepare_).count();
        lastPrepare_ = now;
        haveLastPrepare_ = true;

        syncGeneration(host);

        // Тик источника позы — до физического шага кадра (GUI § 11.7). Пока поза
        // принадлежит Ragdoll, источник не вызывается (§ 16.4 v1.2). В шаблоне
        // update() позу не меняет (TODO анимации).
        anim::AnimationSource* source = host.animationSource();
        if (source != nullptr && source->player().playing() && !ragdollOwnsPose(host))
            source->update(frameDt);

        updateVelocity(host, frameDt);
    }

    void AnimationPanel::updateVelocity(scene::Scene& host, double frameDt)
    {
        ui_.haveVelocity = false;

        // Режим скелета (анимации): поза в шаблоне неподвижна — скорость не определена.
        if (!ragdollOwnsPose(host))
        {
            ui_.haveLastRoot = false;
            return;
        }

#if defined(SCENE3D_BUILD_RAGDOLL)
        // Режим Ragdoll: конечная разность положения корневого тела первого
        // активного экземпляра между соседними снимками (GUI § 11.6). Тело — по
        // профилю экземпляра; снимок собирает панель Ragdoll один раз за кадр.
        ragdoll::IRagdollPlugin* plugin = host.plugin();
        if (plugin == nullptr || ragdollPanel_ == nullptr)
            return;

        ragdoll::RagdollManager& manager = plugin->manager();
        for (size_t index = 0; index < manager.instanceCount(); ++index)
        {
            const ragdoll::RagdollInstance* instance = manager.instanceAt(index);
            if (instance == nullptr || instance->state() != ragdoll::InstanceState::Active)
                continue;

            const ragdoll::RagdollHandle handle = instance->handle();
            const ragdoll::RagdollBodyId rootBody =
                static_cast<ragdoll::RagdollBodyId>(RagdollPanel::rootBodyId(instance->profile()));
            for (const ragdoll::DebugBody& body : ragdollPanel_->debugData().bodies)
            {
                if (body.instance != handle || body.body != rootBody)
                    continue;

                const osg::Vec3d& position = body.transform.position;
                if (ui_.haveLastRoot && frameDt > 0.0)
                {
                    ui_.velocity = (position - ui_.lastRootPosition) * (1.0 / frameDt);
                    ui_.haveVelocity = true;
                }
                ui_.lastRootPosition = position;
                ui_.haveLastRoot = true;
                break;
            }
            break;
        }
#else
        (void)host;
        (void)frameDt;
#endif
    }

    void AnimationPanel::drawSections(scene::Scene& host)
    {
        if (ImGui::CollapsingHeader("Скелет", ImGuiTreeNodeFlags_DefaultOpen))
            drawSkeletonSection(host);
        if (ImGui::CollapsingHeader("Анимации", ImGuiTreeNodeFlags_DefaultOpen))
            drawClipsSection();
        if (ImGui::CollapsingHeader("Проигрывание", ImGuiTreeNodeFlags_DefaultOpen))
            drawPlaybackSection(host);
        if (ImGui::CollapsingHeader("Поза и скорость", ImGuiTreeNodeFlags_DefaultOpen))
            drawPoseSection(host);
    }

    void AnimationPanel::drawSkeletonSection(scene::Scene& host)
    {
        skel::Skeleton* skeleton = host.skeleton(0);
        const bool ragdollActive = ragdollOwnsPose(host);

        if (skeleton == nullptr)
        {
            // Сцена пуста: скелет загружается только здесь — подсистемой анимации.
            layout::TextWrappedDisabled("Скелет не загружен");
        }
        else
        {
            ImGui::Text("%s · костей: %zu",
                        basename(host.skeletonPath()).c_str(), skeleton->bones.size());
        }

        // Список файлов скелета: каталог текущего файла (§ 11.3.1), пересканируется
        // после каждой загрузки — каталог может измениться вместе с файлом.
        // Имя в именованную строку: c_str() временного std::string повисает
        // сразу после выражения, а BeginCombo читает превью весь кадр.
        const std::string previewName =
            ui_.skeletonChoice < static_cast<int>(ui_.skeletonFiles.size())
                ? basename(ui_.skeletonFiles[ui_.skeletonChoice])
                : std::string("-");
        ImGui::BeginDisabled(ragdollActive || ui_.skeletonFiles.empty());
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
        ImGui::EndDisabled();

        if (ui_.skeletonFiles.empty())
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("В каталоге %s нет файлов *.xml",
                                ui_.skeletonDirectory.c_str());
            ImGui::PopStyleColor();
            if (ImGui::Button("Обновить список"))
            {
                scanSkeletonFiles(host);
                ui_.statusLine = "Скелет не загружен";
            }
            return;
        }

        // Поза принадлежит Ragdoll — загрузка и смена скелета выключены (§ 16.4 v1.2):
        // замена скелета уничтожила бы живой экземпляр.
        ImGui::BeginDisabled(ragdollActive);
        if (ImGui::Button("Загрузить скелет..."))
            loadSkeletonFile(host, ui_.skeletonFiles[ui_.skeletonChoice]);
        ImGui::EndDisabled();
        layout::SameLineIfFits("Перезагрузить");

        ImGui::BeginDisabled(ragdollActive || skeleton == nullptr);
        if (ImGui::Button("Перезагрузить"))
            loadSkeletonFile(host, host.skeletonPath());
        ImGui::EndDisabled();
        layout::SameLineIfFits("Обновить список");

        // Список пересканируется по требованию (файлы добавлены в каталог).
        if (ImGui::Button("Обновить список"))
        {
            scanSkeletonFiles(host);
            ui_.statusLine = "Файлов скелета в каталоге: "
                           + std::to_string(ui_.skeletonFiles.size());
        }
        layout::SameLineIfFits("Bind pose");

        anim::AnimationSource* source = host.animationSource();
        ImGui::BeginDisabled(ragdollActive || source == nullptr);
        if (ImGui::Button("Bind pose"))
        {
            source->resetToBind();
            ui_.statusLine = "Возврат к bind-позе";
        }
        ImGui::EndDisabled();

        if (!ui_.statusLine.empty())
            layout::TextWrappedDisabled(ui_.statusLine.c_str());

        if (skeleton != nullptr)
        {
            layout::TextWrappedDisabled("Дерево костей:");
            drawBoneTree(skeleton->skeleton);
        }
    }

    void AnimationPanel::drawClipsSection()
    {
        // Заглушка шаблона: список клипов и выбор — стадия 3 (Animation § 8).
        // Загрузчик клипов в ядре реализован (anim::scanAnimationDirectory,
        // anim::loadAnimationClip, Animation § 4.2), но панель его не вызывает;
        // компоновка секции зафиксирована.
        ImGui::BeginDisabled(true);
        ImGui::Button("Загрузить анимации...");
        ImGui::EndDisabled();
        layout::TextWrappedDisabled("Не реализовано: плагин анимации собран как шаблон.");
    }

    void AnimationPanel::drawPlaybackSection(scene::Scene& host)
    {
        anim::AnimationSource* source = host.animationSource();

        // Транспорт плеера — заглушка: секция «Анимации» не загружает клипы
        // (стадия 3), пускать нечего. Время и длительность — реальные значения плеера.
        ImGui::BeginDisabled(true);
        ImGui::Button("Пуск");
        layout::SameLineIfFits("Пауза");
        ImGui::Button("Пауза");
        layout::SameLineIfFits("Стоп");
        ImGui::Button("Стоп");
        ImGui::EndDisabled();

        double time = 0.0;
        double duration = 0.0;
        if (source != nullptr)
        {
            time = source->player().time();
            duration = source->player().duration();
        }

        // Таймлайн (§ 11.5): показывает время плеера, перетаскивание выключено.
        double shown = time;
        const double timeMin = 0.0;
        ImGui::BeginDisabled(true);
        if (duration > 0.0)
            ImGui::SliderScalar("##timeline", ImGuiDataType_Double, &shown,
                                &timeMin, &duration, "%.2f с");
        ImGui::EndDisabled();
        ImGui::Text("Время: %.2f / %.2f с", time, duration);
        layout::TextWrappedDisabled("Не реализовано: плагин анимации собран как шаблон.");

        // Запустить Ragdoll: симуляция из текущей позы скелета (GUI § 11.5;
        // публичного API плагина достаточно) — переход к плагину Ragdoll, работает.
#if defined(SCENE3D_BUILD_RAGDOLL)
        ragdoll::IRagdollPlugin* plugin = host.plugin();
        ragdoll::SkeletonAdapter* adapter = host.skeletonAdapter(0);
        const bool ragdollActive = ragdollOwnsPose(host);
        const bool canStart = plugin != nullptr && adapter != nullptr && !ragdollActive
                              && ragdollPanel_ != nullptr && ragdollPanel_->hasProfile();

        ImGui::BeginDisabled(!canStart);
        if (ImGui::Button("Запустить Ragdoll"))
        {
            // Запись поз источником останавливается (§ 16.4 v1.2).
            if (source != nullptr)
                source->player().pause();

            ragdoll::RagdollManager& manager = plugin->manager();
            const ragdoll::RagdollHandle handle =
                manager.create(ragdollPanel_->profile(), *adapter);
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

        const char* hint = nullptr;
        if (plugin == nullptr)
            hint = "Плагин Ragdoll не инициализирован";
        else if (adapter == nullptr)
            hint = "Сначала загрузите скелет";
        else if (ragdollActive)
            hint = "Поза принадлежит Ragdoll";
        else if (ragdollPanel_ == nullptr || !ragdollPanel_->hasProfile())
            hint = "Загрузите профиль на вкладке Ragdoll";
        if (hint != nullptr)
            layout::TextWrappedDisabled(hint);
#else
        ImGui::BeginDisabled(true);
        ImGui::Button("Запустить Ragdoll");
        ImGui::EndDisabled();
        layout::TextWrappedDisabled("Плагин Ragdoll не собран");
#endif

        if (!ui_.statusLine.empty())
            layout::TextWrappedDisabled(ui_.statusLine.c_str());
    }

    void AnimationPanel::drawPoseSection(scene::Scene& host)
    {
        const bool ragdollActive = ragdollOwnsPose(host);

        // Индикатор управления позой (§ 11.6): нет Active — позой управляет
        // источник позы (анимация).
        if (ragdollActive)
            ImGui::TextColored(ImColor(70.0f / 255.0f, 120.0f / 255.0f, 1.0f),
                               "Управление позой:  Ragdoll");
        else
            ImGui::TextColored(ImColor(0.0f, 158.0f / 255.0f, 47.0f / 255.0f),
                               "Управление позой:  Анимация");

        // Линейная скорость корневого тела (м/с, со знаком) — в режиме Ragdoll.
        if (ui_.haveVelocity)
        {
            ImGui::Text("Линейная скорость (корневое тело):  "
                        "X: %+.2f  Y: %+.2f  Z: %+.2f  м/с",
                        ui_.velocity[0], ui_.velocity[1], ui_.velocity[2]);
        }
        else
        {
            layout::TextWrappedDisabled("Линейная скорость:  —");
        }
        if (!ragdollActive)
            layout::TextWrappedDisabled("Скорость показывается в режиме Ragdoll.");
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
