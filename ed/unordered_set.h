#ifndef _ed_unordered_set_h_
#define _ed_unordered_set_h_


#include <unordered_set>


namespace ed {

// TODO: remove the Alloc argument. It is kept for backward compatibility only
template<typename T>
class unordered_set : public std::unordered_set<T>
{
public:
	using base_type::unordered_set;

    // copying
	unordered_set(const unordered_set &x)
        : base_type::unordered_set(x)
    {
	}
	// constructor(const &) shadows base_type constructor(&&), thus we define it again
	unordered_set(unordered_set&& x) noexcept
		: base_type::unordered_set(std::forward<unordered_set>(x))
	{
	}


	using base_type::operator =;

    unordered_set& operator = (const unordered_set &x)
    {
		base_type::operator=(x);
        return *this;
    }
	// operator = (const &) shadows base_type::operator=(&&), thus we define it again
	unordered_set& operator = (unordered_set&& x) noexcept
	{
		base_type::operator=(std::forward<unordered_set>(x));
		return *this;
	}

	using typename base_type::size_type;
	using base_type::find;
	using base_type::erase;
	using base_type::end;


};


} // namespace ed

#endif /* _ed_unordered_set_h_ */
