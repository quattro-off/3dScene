#pragma once

#include <ed/vector.h>
#include <osg/Quatd>
#include "bone.h"
#include <osg/mathCompat.h>

namespace skel
{

    /* ------------------------------------------------------------------
     *  ChainFk - world transforms of the bones of a single chain.
     *  The chain is given as bone numbers from its first bone (index 0)
     *  toward the root. After a bone is rotated, the transforms from
     *  that bone to the beginning of the chain
     *  become stale; they are recomputed on the next access rather than
     *  on every request.
     *  The chain can end at any bone of the skeleton: rootPosition is
     *  the world position of the joint of the last bone of the chain,
     *  rootOrientation is the world orientation of its parent (identity
     *  quaternion if the last bone is the skeleton root).
     *  The bones are taken from the skeleton's vector of bone pointers
     *  (the constructor, init). A default-constructed ChainFk has no
     *  bones: every element of its chain gets the root orientation and
     *  the root position as the offset; such a chain cannot be changed.
     * ------------------------------------------------------------------*/
    class ChainFk
    {
    public:
        ChainFk() = default;

        // Binds the chain to the bones of a skeleton and sets the frame of its
        // last bone (the origin and the identity by default).
        ChainFk(const ed::vector<Bone*>& bones,
                const osg::Vec3d& rootPosition,
                const osg::Quatd& rootOrientation = osg::Quatd())
            : bones_(&bones)
            , rootPosition_(rootPosition)
            , rootOrientation_(rootOrientation)
        {
        }

        // The same for an existing object.
        void init(  const ed::vector<Bone*>& bones,
                    const osg::Vec3d& rootPosition = osg::Vec3d(),
                    const osg::Quatd& rootOrientation = osg::Quatd())
        {
            bones_ = &bones;
            rootPosition_ = rootPosition;
            rootOrientation_ = rootOrientation;
        }

        // Prepares the cache for a chain of the given length and sets the
        // frame of its last bone. All the transforms are stale and are
        // recomputed on the first access.
        void reset( size_t size,
                    const osg::Vec3d& rootPosition = osg::Vec3d(),
                    const osg::Quatd& rootOrientation = osg::Quatd())
        {
            rootPosition_ = rootPosition;
            rootOrientation_ = rootOrientation;
            orientation_.assign(size, osg::Quatd());
            position_.assign(size, osg::Vec3d());
            validFrom_ = size;
        }

        // Marks the transforms from position "position"
        // to the beginning of the chain as stale.
        void invalidate(size_t position)
        {
            validFrom_ = std::max(validFrom_, position + 1);
        }

        // Local orientation of the bone relative to its parent; index is the
        // bone number in the skeleton.
        osg::Quatd local_orientation(uint32_t index)
        {
            return bones_ ? (*bones_)[index]->get_orientation() : rootOrientation_;
        }

        // Offset of the bone's joint from the joint of its parent, in the
        // parent's frame.
        osg::Vec3d local_length(uint32_t index)
        {
            return bones_ ? (*bones_)[index]->get_length() : rootPosition_;
        }

        // Sets the local orientation of the bone (index is the number of the
        // bone in the skeleton). The world transforms of the chain from this
        // bone to the beginning of the chain become stale: the position of
        // the bone in the chain is known to the caller, so it marks them
        // with invalidate(). Without bones there is nothing to rotate.
        void set_local_orientation(uint32_t index, const osg::Quatd& orientation)
        {
            if (bones_) (*bones_)[index]->set_orientation(orientation);
        }

        // World orientation of the bone at the given position of the chain.
        const osg::Quatd& world_orientation(const ed::vector<uint32_t>& chain, size_t index)
        {
            update(chain, index);
            return orientation_[index];
        }

        // World position of the bone's joint (the bone start).
        const osg::Vec3d& world_position(const ed::vector<uint32_t>& chain, size_t index)
        {
            update(chain, index);
            return position_[index];
        }

        // World orientation of the parent of the last bone of the chain.
        const osg::Quatd& root_orientation() const
        {
            return rootOrientation_;
        }

        //const ed::vector<Bone*>& bones() const
        //{
        //    return bones_;
        //}

    private:
        // Recomputes the stale transforms down to the position "lastIndex".
        // The world orientation of a bone is its local orientation followed
        // by the world orientation of its parent; the parent of the bone
        // chain[i] is chain[i + 1], so the computation goes from the root
        // side of the chain toward its beginning. The joint position equals
        // the parent position plus the bone offset rotated by the parent's
        // world orientation. For the last bone of the chain the parent
        // orientation is rootOrientation_ and the position is rootPosition_.
        // When the parent of chain[i] is the skeleton root (index 0), the
        // tail of the root bone (from its joint to the attachment point of
        // the children) is added without rotation.
        void update(const ed::vector<uint32_t>& chain, size_t lastIndex)
        {
            if (lastIndex >= validFrom_) return;

            for (uint32_t i = validFrom_; i-- > lastIndex;)
            {
                auto bone_orientation = local_orientation(chain[i]);
                auto bone_length = local_length(chain[i]);

                if (i + 1 == orientation_.size())
                {
                    // In osgMath the product a * b means "first a,
                    // then b": world orientation = local * parent.
                    orientation_[i] = bone_orientation * rootOrientation_;
                    normalize(orientation_[i]);
                    position_[i] = rootPosition_;
                    continue;
                }

                orientation_[i] = bone_orientation * orientation_[i + 1];
                normalize(orientation_[i]);

                if (chain[i + 1] == 0)
                {
                    auto next_length = local_length(chain[i+1]);

                    position_[i] = position_[i + 1] + next_length +
                                  orientation_[i + 1] * bone_length;
                }
                else
                {
                    position_[i] = position_[i + 1] + orientation_[i + 1] * bone_length;
                }
            }

            validFrom_ = lastIndex + 1;
        }

        const ed::vector<Bone*>* bones_ = nullptr;
        osg::Vec3d rootPosition_;
        osg::Quatd rootOrientation_;
        ed::vector<osg::Quatd> orientation_;
        ed::vector<osg::Vec3d> position_;
        size_t validFrom_ = 0;
    };

}
