#include "editorDock.h"

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)

#include "scene/Scene.h"

#include "dataDirectories.h"
#include "drawSkeleton.h"

#if defined(SCENE3D_BUILD_RAGDOLL)
#include "ragdollDebugDraw.h"
#endif

#include <filesystem>
#include <string>

namespace app
{
    namespace
    {
        // Каталог данных анимации — animations/ в каталоге данных приложения
        // (skeleton.xml, клипы, бленд-спейсы). Пустой каталог данных — пустая
        // строка: панель тогда сканирует рабочий каталог.
        std::string animation_directory(const std::string& dataDirectory)
        {
            if (dataDirectory.empty())
                return std::string();
            return (std::filesystem::path(dataDirectory) / kAnimationsDirectory).string();
        }
    }

    EditorDock::EditorDock(scene::Scene& host, const std::string& dataDirectory)
        : host_(host),
          editor_(host)
#if defined(SCENE3D_BUILD_RAGDOLL)
        , ragdoll_(host, dataDirectory)
#endif
#if defined(SCENE3D_BUILD_ANIMATION)
        , animation_(host, animation_directory(dataDirectory))
#endif
    {
#if defined(SCENE3D_BUILD_RAGDOLL)
        // Вкладка Ragdoll — в доке.
        editor_.attachRagdollPanel(ragdoll_);
#endif
#if defined(SCENE3D_BUILD_ANIMATION)
        // Вкладке Animation нужны профиль и снимок панели Ragdoll (кнопка
        // «Запустить Ragdoll», индикатор управления позой).
#if defined(SCENE3D_BUILD_RAGDOLL)
        animation_.attachRagdollPanel(ragdoll_);
#endif
        editor_.attachAnimationPanel(animation_);
#endif
    }

    void EditorDock::draw()
    {
        editor_.draw();
    }

    void EditorDock::drawScene(glscene::Renderer& renderer) const
    {
        // Скелет рисуется, только если он загружен; формы тел Ragdoll — по
        // профилю каждого экземпляра.
        if (host_.skeletonCount() > 0)
            DrawSkeleton(renderer, *host_.skeleton(0));
#if defined(SCENE3D_BUILD_RAGDOLL)
        DrawRagdollDebug(renderer, ragdoll_.debugData(), ragdoll_.settings(), ragdoll_.bodyGeometry());
#endif
    }
} // namespace app

#endif // SCENE3D_BUILD_RAGDOLL || SCENE3D_BUILD_ANIMATION
