#pragma once

// Главный интерфейс плагина Ragdoll (спецификация § 5.1) и единственная точка
// входа при статическом подключении. update() вызывается только хостом сцены
// (source/scene/Scene.h) и только между initialize() и shutdown().

namespace ragdoll
{
    class IRagdollScene;
    class RagdollManager;

    class IRagdollPlugin
    {
    public:
        virtual ~IRagdollPlugin() = default;

        // Вызывается один раз после создания; повторный вызов без shutdown()
        // запрещён. false — инициализация не удалась.
        virtual bool initialize(IRagdollScene& scene) = 0;

        // Шаг кадра приложения в секундах. Внутри — аккумулятор времени,
        // фиксированные шаги физики, стабилизация и запись поз.
        virtual void update(double deltaTime) = 0;

        // Останавливает физику, уничтожает все экземпляры и статические тела.
        virtual void shutdown() = 0;

        virtual RagdollManager& manager() = 0;
    };

    // Единственная точка входа плагина при статическом подключении.
    // Плагин уничтожается только через destroyRagdollPlugin().
    IRagdollPlugin* createRagdollPlugin();
    void destroyRagdollPlugin(IRagdollPlugin* plugin);
} // namespace ragdoll
