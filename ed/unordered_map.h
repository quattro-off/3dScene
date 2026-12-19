#ifndef _ed_unordered_map_h_
#define _ed_unordered_map_h_

#include "allocator.h"
#include "string_traits.h"
#include <unordered_map>
#include <string_view>


namespace ed {
	

template<typename Key, typename T, typename Hash = typename _hashmap_traits<Key>::hash_type, typename Pred = typename _hashmap_traits<Key>::equal_type>
class unordered_map : public std::unordered_map<Key, T, Hash, Pred, ed::allocator<std::pair<const Key, T>>>
{
	typedef std::unordered_map<Key, T, Hash, Pred, ed::allocator<std::pair<const Key, T>>> base_type;
public:
	using base_type::unordered_map;
};

/// string-key specialization
template<any_string_viewable Key, typename T>
class unordered_map<Key, T, typename _hashmap_traits<Key>::hash_type, typename _hashmap_traits<Key>::equal_type>
	: public std::unordered_map<Key, T, typename _hashmap_traits<Key>::hash_type, typename _hashmap_traits<Key>::equal_type, ed::allocator<std::pair<const Key, T>>>
{
	typedef std::unordered_map<Key, T, typename _hashmap_traits<Key>::hash_type, typename _hashmap_traits<Key>::equal_type, ed::allocator<std::pair<const Key, T>>> base_type;
	typedef typename ed::string_type_traits<Key>::view_type key_view_type;
public:
	using base_type::unordered_map;

	using typename base_type::mapped_type;
	using typename base_type::size_type;
	using base_type::find;
	using base_type::erase;
	using base_type::end;
	using base_type::emplace;

#ifndef __cpp_lib_associative_heterogeneous_erasure
	template<std::convertible_to<key_view_type> K>
	size_type erase(const K& k)
	{
		if (auto i = find(k); i != end())
		{
			base_type::erase(i);
			return 1;
		}
		else
			return 0;
	}
#endif

#ifndef __cpp_lib_associative_heterogeneous_insertion
	template<std::convertible_to<key_view_type> K>
	mapped_type& operator[](K&& k)
	{
		if (auto i = find(k); i != end())
			return i->second;
		else // NOTE: std::forward, not std::move!
			return emplace(std::forward<K>(k), mapped_type()).first->second;
	}
#endif
};



} // namespace ed

#endif /* _ed_unordered_map_h_ */
