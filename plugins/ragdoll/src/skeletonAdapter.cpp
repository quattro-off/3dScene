#include "ragdoll/skeletonAdapter.h"

#include "skeleton.h"

namespace ragdoll
{
    namespace
    {
        // Адаптер над skel::Skeleton: держит указатель на скелет и не владеет им.
        class SkeletonAdapterImpl final : public SkeletonAdapter
        {
        public:
            explicit SkeletonAdapterImpl(skel::Skeleton& skeleton)
                : skeleton_(&skeleton)
            {
            }

            const skel::Skeleton& skeleton() const override
            {
                return *skeleton_;
            }

            SkeletonPose readPose() const override
            {
                return {};    // TODO(этап 2): мировые преобразования тел по SkeletonMapping.
            }

            void samplePose(double /*time*/) override
            {
                // TODO(этап 2): сохранить отсчёт позы (два последних хранятся).
            }

            bool readMotion(SkeletonMotion& /*motion*/) const override
            {
                return false; // TODO(этап 2): скорости по двум последним отсчётам (§ 10.2).
            }

            void writePose(const SkeletonPose& /*pose*/) override
            {
                // TODO(этап 2): запись через корневую и управляющие кости (§ 10.5).
            }

            void invalidatePoseCache() override
            {
                // TODO(этап 2): сброс отсчётов позы и экземпляра ChainFk.
            }

        private:
            skel::Skeleton* skeleton_;
        };
    }

    std::unique_ptr<SkeletonAdapter> createSkeletonAdapter(skel::Skeleton& skeleton)
    {
        return std::make_unique<SkeletonAdapterImpl>(skeleton);
    }
} // namespace ragdoll
