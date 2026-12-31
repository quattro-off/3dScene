#include "ragdoll/skeletonAdapter.h"

#include "skeleton.h"
#include <osg/mathCompat.h>

#include "ragdoll/poseConverter.h"
#include "ragdoll/ragdollProfile.h"
#include "ragdoll/skeletonMapping.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace ragdoll
{
    namespace
    {
        constexpr uint32_t noBone = SkeletonMapping::noBone;
        constexpr size_t npos = SkeletonMapping::npos;

        // Единичный кватернион; нулевой остаётся нулевым.
        osg::Quatd unit(const osg::Quatd& q)
        {
            osg::Quatd result = q;
            osg::normalize(result);
            return result;
        }

        // Адаптер над skel::Skeleton: держит указатель на скелет и не владеет им.
        // Мировые преобразования костей вычисляются обходом дерева от корня по тем же
        // формулам, что и skel::ChainFk (chainPosition.h): мировая ориентация кости ---
        // локальная ориентация, затем мировая ориентация родителя; сустав кости ---
        // сустав родителя плюс смещение кости, повёрнутое мировой ориентацией родителя.
        // Смещение корневой кости прибавляется к world_root_position без поворота.
        class SkeletonAdapterImpl final : public SkeletonAdapter
        {
        public:
            explicit SkeletonAdapterImpl(skel::Skeleton& skeleton)
                : skeleton_(&skeleton)
            {
                buildOrder();
                world_.assign(order_.size(), BodyTransform{});
                updateWorld();
                bind_ = world_;
            }

            const skel::Skeleton& skeleton() const override
            {
                return *skeleton_;
            }

            size_t boneCount() const override
            {
                return world_.size();
            }

            bool boneTransform(uint32_t boneIndex, BodyTransform& transform) const override
            {
                if (boneIndex >= world_.size()) return false;
                updateWorld();
                transform = world_[boneIndex];
                return true;
            }

            bool bindBoneTransform(uint32_t boneIndex, BodyTransform& transform) const override
            {
                if (boneIndex >= bind_.size()) return false;
                transform = bind_[boneIndex];
                return true;
            }

            uint32_t boneIndex(const char* id) const override
            {
                const auto found = skeleton_->bone_names.find(ed::string(id));
                if (found == skeleton_->bone_names.end() || found->second >= world_.size()) return noBone;
                return static_cast<uint32_t>(found->second);
            }

            bool setProfile(const RagdollProfile& profile, std::string& error) override
            {
                SkeletonMapping mapping;
                if (!SkeletonMapping::build(*skeleton_, profile, mapping, error)) return false;

                // Адаптер работает с собственной копией профиля: изменения профиля
                // вызывающей стороны после привязки на него не влияют.
                mapping_ = std::move(mapping);
                profile_ = std::make_unique<RagdollProfile>(profile);
                return true;
            }

            SkeletonPose readPose() const override
            {
                SkeletonPose pose;
                if (!isBound()) return pose;

                updateWorld();
                pose.resize(mapping_.bodyCount());
                for (size_t body = 0; body < pose.size(); ++body)
                    pose[body] = bodyTransform(world_, body);
                return pose;
            }

            void samplePose(double time) override
            {
                if (!std::isfinite(time) || (sampleCount_ > 0 && !(time > sampleTime_))) return;

                updateWorld();
                std::swap(previous_, current_);
                current_ = world_;
                previousTime_ = sampleTime_;
                sampleTime_ = time;
                sampleCount_ = std::min(sampleCount_ + 1, 2);
            }

            bool readMotion(SkeletonMotion& motion) const override
            {
                if (!isBound() || sampleCount_ < 2) return false;

                const double deltaTime = sampleTime_ - previousTime_;
                if (!(deltaTime > 0.0)) return false;

                const size_t count = mapping_.bodyCount();
                motion.linear.resize(count);
                motion.angular.resize(count);
                for (size_t body = 0; body < count; ++body)
                {
                    const osg::Vec3d& center = profile_->bodies[body].centerOfMass;
                    const BodyTransform before = bodyTransform(previous_, body);
                    const BodyTransform now = bodyTransform(current_, body);
                    motion.linear[body] = PoseConverter::linearVelocity(
                        before.position + before.orientation * center,
                        now.position + now.orientation * center, deltaTime);
                    motion.angular[body] = PoseConverter::angularVelocity(before.orientation,
                                                                          now.orientation, deltaTime);
                }
                return true;
            }

            void writePose(const SkeletonPose& pose) override
            {
                const size_t count = mapping_.bodyCount();
                if (!isBound() || pose.size() != count || order_.empty()) return;

                // Мировые ориентации управляющих костей по преобразованиям тел (§ 10.3).
                boneOrientations_.resize(count);
                for (size_t body = 0; body < count; ++body)
                    boneOrientations_[body] = PoseConverter::boneFromBody(
                        pose[body], profile_->bodies[body].boneToBody).orientation;

                // Корневая кость: через неё записывается мировой поворот корневого тела
                // (§ 10.5). q_driver = product * q_root, где product --- локальные
                // ориентации от управляющей кости корневого тела до корня (не включая корень).
                const uint32_t root = order_.front();
                const size_t rootBody = mapping_.rootBody();
                const uint32_t rootDriver = mapping_.driverBone(static_cast<RagdollBodyId>(rootBody));

                if (rootDriver == noBone || root >= parents_.size()) return;

                chain_.clear();
                bool attached = false;
                for (uint32_t bone = rootDriver; bone < parents_.size(); bone = parents_[bone])
                {
                    if (bone == root)
                    {
                        attached = true;
                        break;
                    }
                    chain_.push_back(bone);
                }
                if (!attached) return;

                // chain_: от корня (не включая его) вниз к управляющей кости.
                std::reverse(chain_.begin(), chain_.end());

                osg::Quatd rootOrientation = boneOrientations_[rootBody];
                if (rootDriver != root)
                {
                    // Произведение локальных ориентаций от управляющей кости вверх к корню:
                    // q_driver = local(driver) * local(...) * q_root.
                    osg::Quatd product;
                    for (auto bone = chain_.rbegin(); bone != chain_.rend(); ++bone)
                        product = product * localOrientation(*bone);
                    rootOrientation = PoseConverter::rootOrientation(boneOrientations_[rootBody], unit(product));
                }
                skeleton_->bones[root]->set_orientation(unit(rootOrientation));

                // world_root_position: мировой сустав корневого тела минус смещение от корня
                // до него при новой ориентации корня.
                osg::Quatd orientation = unit(localOrientation(root));
                osg::Vec3d offset = skeleton_->bones[root]->get_length();
                for (const uint32_t bone : chain_)
                {
                    offset += orientation * skeleton_->bones[bone]->get_length();
                    orientation = unit(localOrientation(bone) * orientation);
                }
                skeleton_->world_root_position = pose[rootBody].position - offset;

                // Обход от корня: управляющая кость получает свою мировую ориентацию через
                // локальную (q_local = q_world * inverse(q_world_parent)), остальные кости
                // сохраняют локальные ориентации и следуют за родителями.
                for (const uint32_t index : order_)
                {
                    skel::Bone* bone = skeleton_->bones[index];
                    const uint32_t parent = parents_[index];
                    if (parent == noBone)
                    {
                        world_[index].orientation = unit(bone->get_orientation());
                        continue;
                    }

                    const osg::Quatd parentOrientation = world_[parent].orientation;
                    const size_t body = mapping_.bodyOfDriver(index);
                    if (body == npos)
                    {
                        world_[index].orientation = unit(bone->get_orientation() * parentOrientation);
                        continue;
                    }

                    world_[index].orientation = boneOrientations_[body];
                    bone->set_orientation(unit(boneOrientations_[body] * unit(parentOrientation).conj()));
                }

                invalidatePoseCache();
            }

            void invalidatePoseCache() override
            {
                sampleCount_ = 0;
            }

        private:
            // Обход дерева в порядке «родитель раньше потомка»; индексы — Skeleton::bones.
            void buildOrder()
            {
                const skel::Skeleton& skeleton = *skeleton_;
                parents_.assign(skeleton.bones.size(), noBone);
                order_.clear();
                order_.reserve(skeleton.bones.size());

                std::function<void(const skel::Bone&)> walk = [&](const skel::Bone& bone)
                {
                    const auto found = skeleton.bone_names.find(bone.get_id());
                    if (found == skeleton.bone_names.end() || found->second >= parents_.size()) return;
                    const uint32_t index = static_cast<uint32_t>(found->second);
                    order_.push_back(index);

                    for (const skel::Bone& child : bone.get_child())
                    {
                        const auto childFound = skeleton.bone_names.find(child.get_id());
                        if (childFound == skeleton.bone_names.end() ||
                            childFound->second >= parents_.size())
                            continue;
                        parents_[childFound->second] = index;
                        walk(child);
                    }
                };
                walk(skeleton.skeleton);
            }

            // Мировые преобразования всех костей в текущей позе. Вызывается при каждом
            // чтении: позу скелета меняет источник позы вне адаптера, так что кэш
            // всегда считается устаревшим.
            void updateWorld() const
            {
                for (const uint32_t index : order_)
                {
                    const skel::Bone* bone = skeleton_->bones[index];
                    BodyTransform& transform = world_[index];
                    const uint32_t parent = parents_[index];
                    if (parent == noBone)
                    {
                        transform.orientation = unit(bone->get_orientation());
                        transform.position = skeleton_->world_root_position + bone->get_length();
                    }
                    else
                    {
                        transform.orientation = unit(bone->get_orientation() * world_[parent].orientation);
                        transform.position = world_[parent].position +
                                             world_[parent].orientation * bone->get_length();
                    }
                }
            }

            bool isBound() const
            {
                return profile_ != nullptr && mapping_.isValid();
            }

            osg::Quatd localOrientation(uint32_t bone) const
            {
                return skeleton_->bones[bone]->get_orientation();
            }

            // Мировое преобразование тела по мировым преобразованиям костей (§ 10.4):
            // T_world_body = T_world_bone * T_bone_body, начало --- сустав управляющей кости.
            // В записи osgMath: q_world_body = inverse(q_bone_to_body) * q_world_bone.
            BodyTransform bodyTransform(const std::vector<BodyTransform>& bones, size_t body) const
            {
                const BodyTransform& bone = bones[mapping_.driverBone(static_cast<RagdollBodyId>(body))];
                const osg::Quatd& toBody = profile_->bodies[body].boneToBody;
                return {bone.position, unit(toBody.conj() * bone.orientation)};
            }

            skel::Skeleton* skeleton_;
            std::unique_ptr<RagdollProfile> profile_;    // nullptr — профиль не привязан
            SkeletonMapping mapping_;

            std::vector<uint32_t> order_;                 // индексы костей: родитель раньше потомка
            std::vector<uint32_t> parents_;               // индекс родителя; noBone --- корень
            mutable std::vector<BodyTransform> world_;    // текущая поза, буфер
            std::vector<BodyTransform> bind_;             // bind pose (на момент создания адаптера)

            std::vector<BodyTransform> previous_;        // отсчёты позы: два последних
            std::vector<BodyTransform> current_;
            double previousTime_ = 0.0;
            double sampleTime_ = 0.0;
            int sampleCount_ = 0;

            std::vector<osg::Quatd> boneOrientations_;   // рабочие буферы записи позы
            std::vector<uint32_t> chain_;
        };
    }

    std::unique_ptr<SkeletonAdapter> createSkeletonAdapter(skel::Skeleton& skeleton)
    {
        return std::make_unique<SkeletonAdapterImpl>(skeleton);
    }
} // namespace ragdoll
