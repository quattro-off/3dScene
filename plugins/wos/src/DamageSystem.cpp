#include "wos/DamageSystem.h"

#include <algorithm>
#include <string>
#include <utility>

#include "wos/ObjectRegistry.h"
#include "wos/WorldObject.h"

namespace wos
{
    namespace
    {
        DamageResult ignored(const DamageEvent& event, const char* reason)
        {
            DamageResult result;
            result.target = event.target;
            result.outcome = DamageOutcome::Ignored;
            result.reason = reason;
            return result;
        }
    }

    std::vector<DamageResult> DamageSystem::process(ObjectRegistry& registry,
                                                    const RemovalRequest& requestRemoval)
    {
        // Очередь забирается целиком: обработчик смерти может поставить новые события,
        // они исполнятся в следующем проходе.
        std::vector<DamageEvent> events;
        events.swap(pending_);

        std::vector<DamageResult> results;
        results.reserve(events.size());

        for (const DamageEvent& event : events)
        {
            WorldObject* object = registry.find(event.target);
            if (object == nullptr || object->isPendingRemoval())
            {
                results.push_back(ignored(event, "цель не найдена"));
                continue;
            }
            if (!(event.amount > 0.0))
            {
                results.push_back(ignored(event, "величина урона должна быть конечной и больше нуля"));
                continue;
            }

            switch (object->category())
            {
            case ObjectCategory::Character:
            {
                Character& character = static_cast<Character&>(*object);
                if (!character.health.alive())
                {
                    results.push_back(ignored(event, "персонаж уже мёртв"));
                    break;
                }

                DamageResult result;
                result.target = event.target;
                result.applied = std::min(event.amount, character.health.currentHealth);
                if (character.health.applyDamage(event.amount))
                {
                    // Смерть — однократно: для Dead следующие события отклоняются выше.
                    result.outcome = DamageOutcome::Killed;
                    if (deathHandler_)
                        deathHandler_(DeathEvent{event.target, event.source, event.type, character.deathPolicy});
                    if (character.deathPolicy == DeathPolicy::Remove && requestRemoval)
                        requestRemoval(event.target);
                }
                else
                {
                    result.outcome = DamageOutcome::Applied;
                }
                results.push_back(result);
                break;
            }
            case ObjectCategory::PhysicalAsset:
            {
                PhysicalAsset& asset = static_cast<PhysicalAsset&>(*object);
                if (asset.durability.exhausted())
                {
                    results.push_back(ignored(event, "прочность уже на нуле"));
                    break;
                }

                DamageResult result;
                result.target = event.target;
                result.applied = std::min(event.amount, asset.durability.currentDurability);
                if (asset.durability.applyDamage(event.amount))
                {
                    // Удаляются регистрация, физическое тело и коллизия — в безопасной фазе.
                    result.outcome = DamageOutcome::Destroyed;
                    if (requestRemoval)
                        requestRemoval(event.target);
                }
                else
                {
                    result.outcome = DamageOutcome::Applied;
                }
                results.push_back(result);
                break;
            }
            case ObjectCategory::StaticAsset:
            case ObjectCategory::StructuralAsset:
                results.push_back(ignored(event, "категория не повреждается"));
                break;
            }
        }
        return results;
    }
} // namespace wos
