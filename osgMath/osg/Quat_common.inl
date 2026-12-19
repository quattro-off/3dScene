#include <cmath>

namespace osg{
/// Set the elements of the Quat_implementation to represent a rotation of angle
/// (radians) around the axis (x,y,z)
inline void Quat_implementation::makeRotate( value_type angle, value_type x, value_type y, value_type z )
{
    const value_type epsilon = (value_type)0.0000001;

    value_type length = std::sqrt( x*x + y*y + z*z );
    if (length < epsilon)
    {
        // ~zero length axis, so reset rotation to zero.
        *this = Quat_implementation();
        return;
    }

    value_type inversenorm  = 1/length;
    value_type coshalfangle = std::cos(value_type(0.5)*angle );
    value_type sinhalfangle = std::sin(value_type(0.5)*angle );

    _v[0] = x * sinhalfangle * inversenorm;
    _v[1] = y * sinhalfangle * inversenorm;
    _v[2] = z * sinhalfangle * inversenorm;
    _v[3] = coshalfangle;
}


inline void Quat_implementation::makeRotate( value_type angle, const Vec3f& vec )
{
    makeRotate( angle, vec[0], vec[1], vec[2] );
}
inline void Quat_implementation::makeRotate( value_type angle, const Vec3d& vec )
{
    makeRotate( angle, vec[0], vec[1], vec[2] );
}


inline void Quat_implementation::makeRotate ( value_type angle1, const Vec3f& axis1, 
                        value_type angle2, const Vec3f& axis2,
                        value_type angle3, const Vec3f& axis3)
{
    makeRotate(angle1,Vec3d(axis1),
               angle2,Vec3d(axis2),
               angle3,Vec3d(axis3));
}                        

inline void Quat_implementation::makeRotate ( value_type angle1, const Vec3d& axis1, 
                        value_type angle2, const Vec3d& axis2,
                        value_type angle3, const Vec3d& axis3)
{
    Quat_implementation q1; q1.makeRotate(angle1,axis1);
    Quat_implementation q2; q2.makeRotate(angle2,axis2);
    Quat_implementation q3; q3.makeRotate(angle3,axis3);

    *this = q1*q2*q3;
}                        


inline void Quat_implementation::makeRotate( const Vec3f& from, const Vec3f& to )
{
    makeRotate( Vec3d(from), Vec3d(to) );
}

inline void Quat_implementation::getRotate( value_type& angle, Vec3f& vec ) const
{
    value_type x,y,z;
    getRotate(angle,x,y,z);
    vec[0]=x;
    vec[1]=y;
    vec[2]=z;
}

inline void Quat_implementation::getRotate( value_type& angle, Vec3d& vec ) const
{
    value_type x,y,z;
    getRotate(angle,x,y,z);
    vec[0]=x;
    vec[1]=y;
    vec[2]=z;
}

// Get the angle of rotation and axis of this Quat_implementation object.
// Won't give very meaningful results if the Quat_implementation is not associated
// with a rotation!
inline void Quat_implementation::getRotate( value_type& angle, value_type& x, value_type& y, value_type& z ) const
{
    value_type sinhalfangle = std::sqrt( _v[0]*_v[0] + _v[1]*_v[1] + _v[2]*_v[2] );

    angle = 2.0 * std::atan2( sinhalfangle, _v[3] );
    if(sinhalfangle)
    {
        x = _v[0] / sinhalfangle;
        y = _v[1] / sinhalfangle;
        z = _v[2] / sinhalfangle;
    }
    else
    {
        x = 0;
        y = 0;
        z = 1;
    }

}

/// Spherical Linear Interpolation
/// As t goes from 0 to 1, the Quat_implementation object goes from "from" to "to"
/// Reference: Shoemake at SIGGRAPH 89
/// See also
/// http://www.gamasutra.com/features/programming/19980703/quaternions_01.htm
inline void Quat_implementation::slerp( value_type t, const Quat_implementation& from, const Quat_implementation& to )
{
    const value_type epsilon = (value_type)0.00001;
    value_type omega, cosomega, sinomega, scale_from, scale_to ;
    
    osg::Quat_implementation quatTo(to);
    // this is a dot product
    
    cosomega = from.asVec4() * to.asVec4();
    
    if ( cosomega <0 )
    { 
        cosomega = -cosomega; 
        quatTo = -to;
    }

    if( (1 - cosomega) > epsilon )
    {
        omega= std::acos(cosomega) ;  // 0 <= omega <= Pi (see man acos)
        sinomega = std::sin(omega) ;  // this sinomega should always be +ve so
        // could try sinomega=sqrt(1-cosomega*cosomega) to avoid a sin()?
        scale_from = std::sin((1-t)*omega)/sinomega ;
        scale_to = std::sin(t*omega)/sinomega ;
    }
    else
    {
        /* --------------------------------------------------
           The ends of the vectors are very close
           we can use simple linear interpolation - no need
           to worry about the "spherical" interpolation
           -------------------------------------------------- */
        scale_from = 1 - t ;
        scale_to = t ;
    }

    *this = (from*scale_from) + (quatTo*scale_to);
    
    // so that we get a Vec4
}

}