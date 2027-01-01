#pragma once

// Реестр объектов (Classes § 4.3): регистрация, поиск по ObjectID, проверка
// уникальности, снятие с регистрации и перечисление по категориям. Реестр владеет
// объектами; порядок перечисления — порядок создания (устойчив и для GUI, и для
// Scene File).

#include <cstddef>
#include <expected>
#include <memory>
#include <unordered_map>
#include <vector>

#include "WorldObject.h"
#include "wosTypes.h"

namespace wos
{
    class ObjectRegistry
    {
    public:
        ObjectRegistry() = default;
        ObjectRegistry(const ObjectRegistry&) = delete;
        ObjectRegistry& operator=(const ObjectRegistry&) = delete;

        // Регистрирует объект с назначенным id; владение переходит реестру.
        // Ошибка — объекта нет или идентификатор уже занят (уникальность, Classes § 4.3);
        // тогда владение остаётся у вызывающего.
        std::expected<void, Error> add(std::unique_ptr<WorldObject> object, ObjectID id);

        // Снимает объект с регистрации и передаёт владение вызывающему;
        // nullptr — идентификатор не найден.
        std::unique_ptr<WorldObject> remove(ObjectID id);

        // Уничтожает все объекты.
        void clear();

        WorldObject* find(ObjectID id);
        const WorldObject* find(ObjectID id) const;

        template <typename T>
        T* findAs(ObjectID id)
        {
            return dynamic_cast<T*>(find(id));
        }

        template <typename T>
        const T* findAs(ObjectID id) const
        {
            return dynamic_cast<const T*>(find(id));
        }

        size_t count() const { return order_.size(); }
        bool contains(ObjectID id) const { return byId_.find(id) != byId_.end(); }

        // Перечисление в порядке создания; out очищается.
        void enumerate(std::vector<WorldObject*>& out) const;
        void enumerate(ObjectCategory category, std::vector<WorldObject*>& out) const;

        // Все объекты типа T (Character, PhysicalAsset, ...) в порядке создания.
        template <typename T>
        void enumerate(std::vector<T*>& out) const
        {
            out.clear();
            for (const ObjectID id : order_)
            {
                const auto found = byId_.find(id);
                if (found == byId_.end())
                    continue;
                WorldObject* object = found->second.get();
                if (object->category() == CategoryOf<T>::value)
                    out.push_back(static_cast<T*>(object));
            }
        }

    private:
        std::unordered_map<ObjectID, std::unique_ptr<WorldObject>, ObjectIDHash> byId_;
        std::vector<ObjectID> order_;              // в порядке регистрации
    };
} // namespace wos
