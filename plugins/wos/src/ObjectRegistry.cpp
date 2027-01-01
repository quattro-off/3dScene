#include "wos/ObjectRegistry.h"

#include <algorithm>
#include <utility>

namespace wos
{
    std::expected<void, Error> ObjectRegistry::add(std::unique_ptr<WorldObject> object, ObjectID id)
    {
        if (object == nullptr)
            return std::unexpected(Error(ErrorCode::InvalidArgument, "registry: регистрируется пустой объект", id));
        if (!id.isValid())
            return std::unexpected(Error(ErrorCode::InvalidArgument,
                                         "registry: идентификатор должен быть назначен до регистрации"));
        if (contains(id))
            return std::unexpected(Error(ErrorCode::InvalidArgument,
                                         "registry: идентификатор уже занят", id, object->resource()));

        object->id_ = id;
        byId_.emplace(id, std::move(object));
        order_.push_back(id);
        return {};
    }

    std::unique_ptr<WorldObject> ObjectRegistry::remove(ObjectID id)
    {
        const auto found = byId_.find(id);
        if (found == byId_.end())
            return nullptr;

        std::unique_ptr<WorldObject> object = std::move(found->second);
        byId_.erase(found);
        // Регистрация снимается (объект покидает реестр); сам объект жив, пока жив владелец.
        object->lifecycleState_ = LifecycleState::PendingRemoval;
        const auto position = std::find(order_.begin(), order_.end(), id);
        if (position != order_.end())
            order_.erase(position);
        return object;
    }

    void ObjectRegistry::clear()
    {
        byId_.clear();
        order_.clear();
    }

    WorldObject* ObjectRegistry::find(ObjectID id)
    {
        const auto found = byId_.find(id);
        return found == byId_.end() ? nullptr : found->second.get();
    }

    const WorldObject* ObjectRegistry::find(ObjectID id) const
    {
        const auto found = byId_.find(id);
        return found == byId_.end() ? nullptr : found->second.get();
    }

    void ObjectRegistry::enumerate(std::vector<WorldObject*>& out) const
    {
        out.clear();
        for (const ObjectID id : order_)
        {
            const auto found = byId_.find(id);
            if (found != byId_.end())
                out.push_back(found->second.get());
        }
    }

    void ObjectRegistry::enumerate(ObjectCategory category, std::vector<WorldObject*>& out) const
    {
        out.clear();
        for (const ObjectID id : order_)
        {
            const auto found = byId_.find(id);
            if (found != byId_.end() && found->second->category() == category)
                out.push_back(found->second.get());
        }
    }
} // namespace wos
