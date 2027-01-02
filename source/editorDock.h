#pragma once

// Док-панель редактора с вкладками подсистем — приложение scene3d (сцена скелета
// с плагинами Animation и Ragdoll). Владеет панелями Ragdoll и Animation, связывает
// их между собой и с общим окном (app::EditorPanel) и рисует сцену хоста глазами
// редактора: скелет и отладку Ragdoll по настройкам панели. Логики подсистем
// не содержит: панели работают с плагинами через хост и их публичные API.
// Редактор объектов мира scene3d_editor этим доком не пользуется: его GUI —
// app::WorldPanel (source/worldPanel.h).
//
// Класс существует, когда собрана хотя бы одна подсистема
// (SCENE3D_BUILD_RAGDOLL или SCENE3D_BUILD_ANIMATION); без обеих приложение
// обходится без дока. Хост сцены должен жить дольше дока: панели берут у него
// адаптер скелета в каждом кадре.

#include <string>

namespace scene { class Scene; }
namespace glscene { class Renderer; }

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)

#include "editorPanel.h"
#if defined(SCENE3D_BUILD_RAGDOLL)
#include "ragdollPanel.h"
#endif
#if defined(SCENE3D_BUILD_ANIMATION)
#include "animationPanel.h"
#endif

namespace app
{
    class EditorDock
    {
    public:
        // dataDirectory — каталог данных приложения (app::dataDirectory()): в нём
        // animations/ для вкладки Animation и plugins/ragdoll/profiles/ для панели
        // Ragdoll; пуст — данные ищутся относительно рабочего каталога.
        explicit EditorDock(scene::Scene& host, const std::string& dataDirectory);

        // Фаза виджетов кадра: подготовка панелей (снимки состояния, тик
        // источника анимации — до физического шага) и отрисовка дока.
        void draw();

        // Сцена хоста: скелет (если загружен) и отладка Ragdoll — по снимку
        // и настройкам панели. Вызывать внутри кадра.
        void drawScene(glscene::Renderer& renderer) const;

#if defined(SCENE3D_BUILD_RAGDOLL)
        // Панель Ragdoll: снимок и настройки отладки.
        RagdollPanel& ragdoll() { return ragdoll_; }
        const RagdollPanel& ragdoll() const { return ragdoll_; }
#endif

    private:
        // Порядок членов — порядок уничтожения: панели, затем общий док.
        scene::Scene& host_;
        EditorPanel editor_;
#if defined(SCENE3D_BUILD_RAGDOLL)
        RagdollPanel ragdoll_;
#endif
#if defined(SCENE3D_BUILD_ANIMATION)
        AnimationPanel animation_;
#endif
    };
} // namespace app

#endif // SCENE3D_BUILD_RAGDOLL || SCENE3D_BUILD_ANIMATION
