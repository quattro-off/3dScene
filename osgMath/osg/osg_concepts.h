/* -*-c++-*- OpenSceneGraph - Copyright (C) 1998-2004 Robert Osfield
 *
 * This library is open source and may be redistributed and/or modified under
 * the terms of the OpenSceneGraph Public License (OSGPL) version 0.0 or
 * (at your option) any later version.  The full license is in LICENSE file
 * included with this distribution, and on the openscenegraph.org website.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * OpenSceneGraph Public License for more details.
*/

#pragma once

#include <concepts>
#include <type_traits>

namespace detailOsg {
// It uses Argument-dependent lookup. If T is from osg, then osg::_FromOsgNamespaceHelper will be found.
template<typename T> concept OsgNamespaceType = requires(const T & t) { _FromOsgNamespaceHelper(t); };
}

namespace osg {

template<typename T>
consteval void _FromOsgNamespaceHelper(const T&) {}
template<typename T> concept OsgNamespaceType = detailOsg::OsgNamespaceType<T>;

namespace internal{
	struct OMC{};
}

template<typename T> concept OsgMatrixCompat = requires(T){
	{T::OSG_MATRIX_COMPATIBLE} -> std::convertible_to<internal::OMC>;
};

template<typename T> concept OsgVector =
	OsgNamespaceType<T> &&
	std::is_bounded_array_v<decltype(std::declval<const T&>()._v)>
	&& std::is_convertible_v<decltype(std::declval<const T&>()._v[0]), const typename T::value_type&>;
}