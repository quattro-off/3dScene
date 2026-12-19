#ifndef _ed_list_h_
#define _ed_list_h_

#include <list>

namespace ed {

template<typename T>
class list : public std::list<T> {
    typedef std::list<T> base;
public:
	using base::empty;

	using value_type = typename base::value_type;
	using reference = typename base::reference;
	using const_reference = typename base::const_reference;

    // construction
    list()
        : base()
    {}

    explicit list(typename base::size_type n, const T& value=T())
        : base(n, value)
    {}

    template <class InputIterator>
    list (InputIterator first, InputIterator last)
        : base(first, last)
    {}

    // copying
    list(const list& v) : base(v) {
	}

	list(list&& other) noexcept: base(std::move(other))
	{}

    list& operator = (const list& v)
    {
        base::operator=(v);
        return *this;
    }
    
    list& operator=( list&& other )noexcept{
		base::operator=(std::move(other));
        return *this;
	}

	list& operator=(std::initializer_list<value_type> il){
		base::operator=(il);
		return *this;
	}


};

} // namespace ed

#endif /* _ed_list_h_ */
