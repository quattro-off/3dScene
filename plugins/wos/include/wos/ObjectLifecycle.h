#pragma once

// Жизненный цикл объектов (Classes § 4.5; Engine_Logic § 9): создание, инициализация,
// регистрация, активация, запрос удаления и окончательное освобождение. Удаление
// физических тел выполняется в безопасной фазе на границе шага, а не из callback
// столкновения: игровые операции становятся в очередь и исполняются в конце подшага
// (Engine_Logic § 5.1, п. 9). В Pause игровые очереди не исполняются — только
// явные операции редактора.

#include <cstddef>
#include <functional>
#include <vector>

#include "SceneState.h"
#include "wosTypes.h"

namespace wos
{
    class WorldObject;

    class ObjectLifecycle
    {
    public:
        // Состояния экземпляра (Classes § 4.5).
        static void activate(WorldObject& object);
        static void markPendingRemoval(WorldObject& object);

        // Игровые операции: создание по описанию (идентификатор выдаст World) и
        // удаление по идентификатору. Очередь исполняется на границе подшага.
        void queueSpawn(ObjectState state);
        void queueDestroy(ObjectID id);

        size_t pendingSpawns() const { return pendingSpawns_.size(); }
        size_t pendingDestroys() const { return pendingDestroys_.size(); }
        bool hasPending() const { return !pendingSpawns_.empty() || !pendingDestroys_.empty(); }

        // Отменяет отложенные операции (Stop, Engine_Logic § 8, п. 3).
        void cancelPending();

        // Исполняторы операций — World: снимает объект с регистрации (освобождая
        // физическое тело и коллизию) и публикует новый объект.
        struct Handlers
        {
            std::function<void(ObjectID id)> destroy;
            std::function<void(ObjectState& state)> spawn;
        };

        // Исполняет очереди: сначала удаления, затем создания. После вызова очереди пусты.
        void flush(const Handlers& handlers);

    private:
        std::vector<ObjectID> pendingDestroys_;
        std::vector<ObjectState> pendingSpawns_;
    };
} // namespace wos
