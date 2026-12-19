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

#include <type_traits>

#include <fmt/base.h>
#include <fmt/ranges.h>
#include <osg/osg_concepts.h>

namespace osg {

template<typename T>
struct W;

}

template<typename T>
struct fmt::formatter<osg::W<T>> : private fmt::formatter<T>
{
   using base = fmt::formatter<T>;
   using base::parse;

   template<typename FormatContext>
   constexpr auto format(const osg::W<T>& v, FormatContext& ctx) const { return base::format(v.v, ctx); }
};

template<osg::OsgVector MathVector>
struct fmt::formatter<MathVector> : private fmt::formatter<decltype(MathVector::_v)>
{
	using base = fmt::formatter<decltype(MathVector::_v)>;
	using base::parse;

	template<typename FormatContext>
	auto format(const MathVector& v, FormatContext& ctx) const { return base::format(v._v, ctx); }
};

template<typename T>
struct fmt::is_range<osg::W<T>, char> : std::false_type {};
template<osg::OsgVector MathVector>
struct fmt::is_range<MathVector, char> : std::false_type {};

template<typename T>
struct fmt::is_tuple_like<osg::W<T>> : std::false_type {};
template<osg::OsgVector MathVector>
struct fmt::is_tuple_like<MathVector> : std::false_type {};