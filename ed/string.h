#ifndef _ed_string_h_
#define _ed_string_h_

#include <string>

namespace ed {

template <typename T>
class basic_string : public std::basic_string<T, std::char_traits<T>> {
	static size_t std_min(size_t a, size_t b) { return a < b ? a : b; }
public:
	typedef std::basic_string<T, std::char_traits<T>> base;
	using base::at;
	using base::empty;
	using base::npos;
	using base::data;
	using base::size;
	using reference = typename base::reference;
	using const_reference = typename base::const_reference;
	using size_type = typename base::size_type;
public:
	basic_string():base(){}
	basic_string(const base& str):base(str){}
	basic_string(const base& str, size_t pos, size_t len = npos):base(str, pos, len){}
	basic_string(const T* s):base(s){}
	basic_string(const T* s, size_t n):base(s, n){}
	basic_string(size_t n, T c):base(n, c){}
	template <class InputIterator> basic_string(InputIterator first, InputIterator last):base(first, last){}
	basic_string (std::initializer_list<T> il):base(il){}
	template <class Str> explicit basic_string(const Str& t):base(t){}
	template <class Str> basic_string(const Str& t, size_type pos, size_type n):base(t, pos, n){}

	explicit basic_string(std::basic_string_view<T> v) : basic_string(v.data(), v.size()) {}

	basic_string(base&& str)noexcept:base(std::move(str)){}
	basic_string(basic_string&& str)noexcept = default;

	basic_string(const basic_string& str) = default;
	basic_string(const basic_string& str, size_t pos, size_t len = npos) :base(str, pos, len) {}

    basic_string& operator=(base&& other )noexcept{
		base::operator=(std::move(other));
        return *this;
	}

	basic_string& operator=(basic_string&& other)noexcept = default;


	basic_string& operator= (const base& str){
		base::operator=(str);
		return *this;
	}

	basic_string& operator= (const basic_string& str) = default;

	basic_string& operator= (const T* s){
		base::operator=(s);
		return *this;
	}
	basic_string& operator= (T c){
		base::operator=(c);
		return *this;
	}

	template<class Str> basic_string& operator=(const Str& t){
		base::operator=(t);
		return *this;
	}

	operator std::basic_string_view<T, std::char_traits<T>>() const noexcept{
		return std::basic_string_view<T, std::char_traits<T>>(data(), size());
	}


	/// Warning! Returned string_view isn't ended with 0!
	std::basic_string_view<T> substr_view(size_t pos = 0, size_t count = npos)const{
		if(pos > size()){
			return std::basic_string_view<T>();
		}
		return std::basic_string_view<T>(data() + pos, std_min(count, size() - pos));
	}

};

typedef basic_string<char> string;
typedef basic_string<wchar_t> wstring;

} // namespace ed

#endif /* _ed_string_h_ */
