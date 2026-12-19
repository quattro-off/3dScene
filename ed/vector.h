#ifndef _ed_vector_h_
#define _ed_vector_h_

#include <vector>

#include <initializer_list>

namespace ed {

template<typename T>
class vector : public std::vector<T> {
    typedef std::vector<T> base;

	static size_t std_min(size_t a, size_t b) { return a < b ? a : b; }
public:
	using base::at;
	using base::empty;
	using base::shrink_to_fit;
	using base::clear;
	using base::end;
	using base::size;
	using base::resize;
	using base::push_back;
	using base::emplace_back;
	using reference = typename base::reference;
	using const_reference = typename base::const_reference;
	using value_type = typename base::value_type;
	using size_type = typename base::size_type;
	using iterator = typename base::iterator;
	using const_iterator = typename base::const_iterator;
public:
	using base::base;

	vector(std::initializer_list<T> il):base(il){}

    // copying
    vector(const vector& v) : base(v)   
	{
	}

	vector(vector&& other) noexcept : base(std::move(other))
	{}

    vector& operator = (const vector& v)
    {
        base::operator=(v);
        return *this;
    }

    vector& operator=( vector&& other ) noexcept {
		base::operator=(std::move(other));
        return *this;
	}

	vector& operator=(std::initializer_list<value_type> il){
		base::operator=(il);
		return *this;
	}


	bool operator==(const vector &v)const
	{
		return std::operator==(*this, v);
	}

	/// Removes all appearences of elements satisfying specific criteria by replacing it by the last elements.
	/// Returns the number of removed elements.
	/// Warning! Unlike std::remove this method decreases physical size of vector.
	size_t unstable_remove(const T& value){
		size_t c = 0;
		
		for(auto it = this->begin(); it != this->end();){
			if(*it == value){
				++c;
				if(it != (this->end() - 1)){
					*it = std::move(*(this->end() - 1));
					this->pop_back();
				}else{
					this->pop_back();
					break;
				}
			}else{
				++it;
			}
		}

		return c;
	}

	/// Removes first appearence of given value by replacing it by the last element.
	/// Returns the number of removed elements.
	/// Warning! Unlike std::remove_if thish metods decreased physical size of vector.
	template<class UnaryPredicate> bool unstable_remove_if(UnaryPredicate cond){
		size_t c = 0;

		for(auto it = this->begin(); it != this->end();){
			if(cond(*it)){
				++c;
				if(it != (this->end() - 1)){
					*it = std::move(*(this->end() - 1));
					this->pop_back();
				}else{
					this->pop_back();
					break;
				}
			}else{
				++it;
			}
		}

		return c;
	}

	/// Removes first appearence of element satisfying specific criteria by replacing it by the last element.
	/// Returns if element was removed.
	bool unstable_remove_first(const T& value){
		for(auto it = this->begin(); it != this->end(); ++it){
			if(*it == value){
				if(it != (this->end() - 1)){
					*it = std::move(*(this->end() - 1));
				}
				
				this->pop_back();
				return true;
			}
		}

		return false;
	}

	/// Removes first appearence of given value by replacing it by the last element.
	/// Returns if element was removed.
	/// Warning! Unlike std::remove_if thish metods decreased physical size of vector.
	template<class UnaryPredicate> bool unstable_remove_first_if(UnaryPredicate cond){
		for(auto it = this->begin(); it != this->end(); ++it){
			if(cond(*it)){
				if(it != (this->end() - 1)){
					*it = std::move(*(this->end() - 1));
				}
				
				this->pop_back();
				return true;
			}
		}

		return false;
	}

	template<typename Value> bool contains(const Value& value) const
	{
		for (typename base::const_iterator it = this->begin(); it != this->end(); ++it)
		{
			if (*it == value)
				return true;
		}

		return false;
	}

	template<typename Fun> bool contains_if(Fun eq) const{
		for(typename base::const_iterator it = this->begin(); it != this->end(); ++it){
			if(eq(*it))
				return true;
		}

		return false;
	}

	template<typename Fun> iterator find_or_add(const T& value, Fun eq)
	{
		for (typename base::iterator it = this->begin(); it != this->end(); ++it)
		{
			if(eq(*it)){
				return it;
			}
		}

		push_back(value);
		return end() - 1;
	}

	iterator find_or_add(const T& value)
	{
		for (typename base::iterator it = this->begin(); it != this->end(); ++it)
		{
			if((*it) == value){
				return it;
			}
		}

		push_back(value);
		return end() - 1;
	}

	template<typename Fun> iterator replace_or_add(const T& value, Fun eq)
	{
		for(auto it = this->begin(); it != this->end(); ++it){
			if(eq(*it)){
				*it = value;
				return it;
			}
		}

		push_back(value);
		return end() - 1;
	}

	iterator replace_or_add(const T& value)
	{
		for(auto it = this->begin(); it != this->end(); ++it){
			if((*it) == value){
				*it = value;
				return it;
			}
		}

		push_back(value);
		return end() - 1;
	}

	template<typename Fun> iterator replace_or_add(T &&value, Fun eq)
	{
		for(auto it = this->begin(); it != this->end(); ++it){
			if(eq(*it)){
				*it = std::move(value);
				return it;
			}
		}

		emplace_back(std::move(value));
		return end() - 1;
	}

	iterator replace_or_add(T &&value)
	{
		for(auto it = this->begin(); it != this->end(); ++it){
			if((*it) == value){
				*it = std::move(value);
				return it;
			}
		}

		emplace_back(std::move(value));
		return end() - 1;
	}


	bool replace(const T &src, const T &dst)
	{
		for(auto it = this->begin(); it != this->end(); ++it){
			if((*it) == src){
				*it = dst;
				return true;
			}
		}

		return false;
	}

	template<typename Fun> bool replace_if(const T &dst, Fun eq)
	{
		for(auto it = this->begin(); it != this->end(); ++it){
			if(eq(*it)){
				*it = dst;
				return true;
			}
		}

		return false;
	}

	/// Clears also used memory.
	void mem_clear(){
		clear();
		shrink_to_fit();
	}

	size_type size_bytes()const{
		return size() * sizeof(T);
	}


};

template<class T>
bool operator==(const vector<T> & lhs, const vector<T>& rhs)
{
	return std::operator==(lhs, rhs);
}

} // namespace ed

#endif /* _ed_vector_h_ */
