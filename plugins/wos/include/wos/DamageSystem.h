#pragma once

// DamageSystem (Classes § 7): обрабатывает повреждения объектов, имеющих
// соответствующие компоненты. Событие содержит целевой ObjectID, величину, источник,
// тип повреждения и дополнительный контекст. Алгоритм: проверить цель → проверить
// компонент → применить повреждение → обновить состояние → сформировать событие при
// достижении порога → передать дальнейшее поведение специализированной системе.
//
// Поведение при нуле: Character (HealthComponent) — Dead и заданная политика смерти;
// PhysicalAsset (DurabilityComponent) — удаление объекта; StaticAsset и
// StructuralAsset по умолчанию не повреждаются. DamageSystem не зависит от источника
// повреждения (столкновение, внешнее воздействие, другой объект, сценарий) и не
// связан с Animation/Ragdoll напрямую (Classes § 12.9): смерть персонажа получает
// слушатель DeathEvent.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "wosTypes.h"

namespace wos
{
    class ObjectRegistry;

    struct DamageEvent
    {
        ObjectID target = ObjectID::invalid();
        double amount = 0.0;                       // конечное значение > 0
        ObjectID source = ObjectID::invalid();     // недействителен — источник не объект мира
        DamageType type = DamageType::Generic;
        std::string tag;                           // дополнительный контекст сценария
    };

    enum class DamageOutcome : uint8_t
    {
        Ignored,                                   // цель, компонент или величина не подошли
        Applied,
        Killed,                                    // Character перешёл в Dead этим событием
        Destroyed                                  // прочность PhysicalAsset достигла нуля
    };

    struct DamageResult
    {
        ObjectID target = ObjectID::invalid();
        DamageOutcome outcome = DamageOutcome::Ignored;
        double applied = 0.0;                      // фактически снятое здоровье или прочность
        std::string reason;                        // для Ignored — почему
    };

    // Смерть персонажа формируется однократно — при переходе Alive → Dead.
    struct DeathEvent
    {
        ObjectID character = ObjectID::invalid();
        ObjectID source = ObjectID::invalid();
        DamageType type = DamageType::Generic;
        DeathPolicy policy = DeathPolicy::Remain;
    };

    class DamageSystem
    {
    public:
        using DeathHandler = std::function<void(const DeathEvent&)>;
        using RemovalRequest = std::function<void(ObjectID id)>;

        // Слушатель смерти; пустой — события формируются, но никому не доставляются.
        void setDeathHandler(DeathHandler handler) { deathHandler_ = std::move(handler); }

        void queue(const DamageEvent& event) { pending_.push_back(event); }
        size_t pendingCount() const { return pending_.size(); }
        void clear() { pending_.clear(); }

        // Обрабатывает очередь по реестру. Объекты, которым предписано удаление
        // (прочность на нуле, политика Remove), передаются в requestRemoval —
        // безопасную очередь жизненного цикла, а не удаляются здесь. Результаты —
        // в порядке событий; очередь после вызова пуста.
        std::vector<DamageResult> process(ObjectRegistry& registry, const RemovalRequest& requestRemoval);

    private:
        std::vector<DamageEvent> pending_;
        DeathHandler deathHandler_;
    };
} // namespace wos
