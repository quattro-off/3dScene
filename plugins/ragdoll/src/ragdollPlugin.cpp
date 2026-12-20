#include "ragdoll/iRagdollPlugin.h"

#include "ragdoll/ragdollManager.h"

namespace ragdoll
{
    namespace
    {
        // Плагин при статическом подключении (спецификация § 5.1). Стадии: создание,
        // инициализация, активная работа, остановка, освобождение ресурсов.
        // Плагин владеет менеджером; manager() доступен с создания, но экземпляры
        // имеет смысл создавать только после initialize().
        class RagdollPlugin final : public IRagdollPlugin
        {
        public:
            RagdollPlugin() = default;

            ~RagdollPlugin() override
            {
                shutdown();
            }

            bool initialize(IRagdollScene& scene) override
            {
                // Повторная инициализация без shutdown() запрещена.
                if (initialized_)
                    return false;

                scene_ = &scene;
                initialized_ = true;
                return true;
            }

            void update(double deltaTime) override
            {
                // update() имеет смысл только между initialize() и shutdown().
                if (!initialized_)
                    return;

                manager_.update(deltaTime);
            }

            void shutdown() override
            {
                if (!initialized_)
                    return;

                // Экземпляры и статические тела уничтожаются, пока скелеты сцены ещё существуют.
                manager_.clear();
                scene_ = nullptr;
                initialized_ = false;
            }

            RagdollManager& manager() override
            {
                return manager_;
            }

        private:
            RagdollManager manager_;
            IRagdollScene* scene_ = nullptr;    // сцена, к которой плагин подключён
            bool initialized_ = false;
        };
    }

    IRagdollPlugin* createRagdollPlugin()
    {
        return new RagdollPlugin();
    }

    void destroyRagdollPlugin(IRagdollPlugin* plugin)
    {
        delete plugin;
    }
} // namespace ragdoll
