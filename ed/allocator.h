#ifndef _ed_allocator_h_
#define _ed_allocator_h_


#include <cstddef>
#include <stdlib.h>

namespace ed {

// STL-compatible allocator
template <typename T>
class allocator_base {
public:
    typedef std::size_t      size_type;
    typedef std::ptrdiff_t   difference_type;
    typedef T           value_type;

	//for compatibility with google::dense_hash_map, not used in STL
	typedef T*          pointer;
	//for compatibility with google::dense_hash_map, not used in STL
	typedef const T*    const_pointer;
	//for compatibility with google::dense_hash_map, not used in STL
	typedef T&          reference;
	//for compatibility with google::dense_hash_map, not used in STL
	typedef const T&    const_reference;

	//for compatibility with google::dense_hash_map, not used in STL
	size_type max_size() const{
		return (~(size_type(0))) / sizeof(T);
	}

    // override THIS part to change memory management
    T* allocate(size_type num) {
    	return static_cast<T*>(malloc(num * sizeof(T)));
    }

	//for compatibility with google::dense_hash_map, not used in STL
	T* reallocate(T* p, size_type num) {
	    return (T*)realloc(p, num * sizeof(T));
	}

    void deallocate(T* p, size_type num){
        ++num;
		free(p);
    }
}; // class allocator_base

template <typename T>
class allocator : public allocator_base<T> {
public:
    allocator() {}
    allocator(const allocator&) {}
    template <typename U>
    allocator(const allocator<U>&) {}

    template <typename U>
    struct rebind {
        typedef allocator<U> other;
    };
}; // class allocator<T>

template <typename T>
class allocator<const T> : public allocator_base<const T> {
public:
    allocator() {}
    allocator(const allocator&) {}
    template <typename U>
    allocator(const allocator<U>&) {}

    template <typename U>
    struct rebind {
        typedef allocator<U> other;
    };
}; // class allocator<const T>

//for compatibility with google::dense_hash_map, not used in STL
template<>
class allocator<void>{
public:
	typedef void*        pointer;
	typedef const void*    const_pointer;
	typedef void        value_type;
	template <class U>
	struct rebind{
		typedef allocator<U> other;
	};
}; // class allocator<void>

template <class T1, class T2> inline
bool operator == (const allocator<T1>&, const allocator<T2>&) {
    return true;
}

template <class T1, class T2> inline
bool operator != (const allocator<T1>&, const allocator<T2>&) {
    return false;
}

} // namespace ed

#endif /* _ed_allocator_h_ */
