#pragma once
#include <osg/Export>

namespace osg
{

class Vec2i;
class Vec2s;
class Vec2f;
class Vec2d;
class Vec2b;

class Vec3i;
class Vec3s;
class Vec3f;
class Vec3d;
class Vec3b;
class Vec3ub;

class Vec4i;
class Vec4s;
class Vec4f;
class Vec4d;
class Vec4b;
class Vec4ub;
class Vec4ui;

class Quatf;
class Quatd;

class Matrixf;
class Matrixd;

class Plane;
class Polytope;


// Bounding Box ------------------------------
template<typename VT> class BoundingBoxImpl;
using BoundingBoxf = BoundingBoxImpl<Vec3f>;
using BoundingBoxd = BoundingBoxImpl<Vec3d>;
#ifdef OSG_USE_FLOAT_BOUNDINGBOX
	typedef BoundingBoxf BoundingBox;
#else
	typedef BoundingBoxd BoundingBox;
#endif

// Bounding Sphere ------------------------------
template<typename VT> class BoundingSphereImpl;
using BoundingSpheref = BoundingSphereImpl<Vec3f>;
using BoundingSphered = BoundingSphereImpl<Vec3d>;
#ifdef OSG_USE_FLOAT_BOUNDINGSPHERE
    typedef BoundingSpheref BoundingSphere;
#else
    typedef BoundingSphered BoundingSphere;
#endif

// Rect ------------------------------
template<typename VT> class RectImpl;
using Rectf = RectImpl<Vec2f>;
using Rectd = RectImpl<Vec2d>;
using Recti = RectImpl<Vec2i>;
#ifdef OSG_USE_FLOAT_BOUNDINGBOX
    typedef Rectf Rect;
#else
    typedef Rectd Rect;
#endif
}