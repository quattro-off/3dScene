#include "wos/SceneState.h"

#include "wos/ObjectFactory.h"
#include "wos/WorldObject.h"

namespace wos
{
    ObjectState captureObject(const WorldObject& object)
    {
        return object.capture();
    }

    std::expected<void, Error> applyObjectState(WorldObject& object, const ObjectState& state)
    {
        return ObjectFactory::apply(object, state);
    }
} // namespace wos
