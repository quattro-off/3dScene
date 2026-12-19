#pragma once

#include <string_view>
#include <functional>


namespace ed {

    template<typename T, typename FirstCharType = char, typename... OtherCharTypes>
	concept string_viewable = std::convertible_to<T, std::basic_string_view<FirstCharType>> || (std::convertible_to<T, std::basic_string_view<OtherCharTypes>> || ...);

    template<typename T>
    concept any_string_viewable = string_viewable<T, char, wchar_t>;

    /**
     * Declares char_type, view_type, hash_type and equal_type for a given character type.
     */
    template<typename CharType> struct char_string_traits;

    /**
     * Concept of a regular string.
     */
    template<typename T, typename CharType = char>
    concept string_view_like = requires(const T& s) {
        std::same_as<typename T::value_type, CharType>;
        { s.size() } -> std::same_as<size_t>;
        { s.data() } -> std::same_as<const CharType*>;
    };

    struct string_hash {
        using is_transparent = void; // required for std::unordered_*::find()
        constexpr size_t operator()(std::string_view v) const noexcept 
        {
            return std::hash<std::string_view>()(v); 
        }
    };

    struct string_equal : public std::equal_to<std::string_view> {
        using is_transparent = void; // required for std::unordered_*::find()
    };

    template<> struct char_string_traits<char> {
        typedef char char_type;
        typedef std::string_view view_type;
        typedef ed::string_hash hash_type;
        typedef ed::string_equal equal_type;
    };

    // wide-char versions

    struct wstring_hash {
        using is_transparent = void; // required for std::unordered_*::find()
        constexpr size_t operator()(std::wstring_view v) const noexcept 
        {
            return std::hash<std::wstring_view>()(v); 
        }
    };

    struct wstring_equal : public std::equal_to<std::wstring_view> {
        using is_transparent = void; // required for std::unordered_*::find()
    };

    template<> struct char_string_traits<wchar_t> {
        typedef wchar_t char_type;
        typedef std::wstring_view view_type;
        typedef ed::wstring_hash hash_type;
        typedef ed::wstring_equal equal_type;
    };

    /**
     * Declares char_type, view_type, hash_type and equal_type for a given string type.
     */
    //template<typename T> struct string_type_traits;
    template<any_string_viewable T> struct string_type_traits : public char_string_traits<typename T::value_type> {};
    template<typename T>
        requires(std::same_as<std::decay_t<std::remove_pointer_t<std::decay_t<T>>>, char>)
    struct string_type_traits<T> : public char_string_traits<char> {};
    template<typename T>
        requires(std::same_as<std::decay_t<std::remove_pointer_t<std::decay_t<T>>>, wchar_t>)
    struct string_type_traits<T> : public char_string_traits<wchar_t> {};

    template<typename KeyType>
    struct _hashmap_traits {
        typedef std::hash<KeyType> hash_type;
        typedef std::equal_to<KeyType> equal_type;
    };

    template<any_string_viewable KeyType>
    struct _hashmap_traits<KeyType> : public string_type_traits<KeyType> {};

    template<typename StringType>
    concept appendable_string_type = requires(StringType& s, string_type_traits<StringType>::view_type v) {
        { s.size() } -> std::same_as<size_t>;
        { s.capacity() } -> std::same_as<size_t>;
        { s.reserve(s.size()) };
        { s.append(v.data(), v.size()) };
        { s.clear() };
    };

    template<typename StringType>
    concept assignable_string_type = requires(StringType & s, string_type_traits<StringType>::view_type v) {
        { s.clear() };
        { s.assign(v.data(), v.size()) };
        { s.reserve(s.size()) };
    };

}