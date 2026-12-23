#pragma once

#define RAPIDJSON_HAS_STDSTRING 1

#include "rapidjson/include/rapidjson/document.h"

#include <concepts>
#include <map>
#include <optional>
#include <vector>
#include <cxxabi.h>

class JSONException : public std::exception {
   private:
    std::string message;

   public:
    explicit JSONException(std::string const& message) : message(message) {}
    char const* what() const noexcept override { return message.c_str(); }
};

template <class T>
concept JSONStruct = requires(T t, rapidjson::Document d) {
    T::Deserialize(&t, d);
    T::Serialize(&t, d.GetAllocator()).IsObject();
};

template <class T>
concept JSONBasicType = requires { rapidjson::internal::TypeHelper<rapidjson::Value, std::decay_t<T>>::Is; };

template <class T>
using StringKeyedMap = std::map<std::string, T>;

namespace rapidjson_macros_types {

    template <class From, class T>
    concept with_constructible = std::is_constructible_v<T, From>;

    template <typename T>
    concept callable = requires(T t) { t(); };

    template <typename T>
    concept is_optional = std::same_as<T, std::optional<typename T::value_type>>;

    template <bool B, class T>
    struct remove_optional_impl {
        using type = T;
    };
    template <class T>
    struct remove_optional_impl<true, T> {
        using type = typename T::value_type;
    };

    template <class T>
    using remove_optional_t = typename remove_optional_impl<is_optional<T>, T>::type;

    template <class T, class U, class... Ts>
    struct uniq_impl {
        static constexpr bool value = !std::is_same_v<T, U> && (!std::is_same_v<T, Ts> && ...) && uniq_impl<U, Ts...>::value;
    };
    template <class T, class U>
    struct uniq_impl<T, U> {
        static constexpr bool value = !std::is_same_v<T, U>;
    };
    template <class T>
    struct uniq_impl<T, void> {
        static constexpr bool value = true;
    };

    template <class... Ts>
    concept all_unique = uniq_impl<Ts...>::value;

    template <class From, class U, class... Ts>
    struct first_convertible_impl {
        using type = std::conditional_t<std::is_convertible_v<From, U>, U, typename first_convertible_impl<From, Ts...>::type>;
    };
    template <class From, class U>
    struct first_convertible_impl<From, U> {
        using type = std::conditional_t<std::is_convertible_v<From, U>, U, From>;
    };
    template <class From, class U, class... Ts>
    struct first_match_impl {
        using type = std::conditional_t<std::is_same_v<From, U>, U, typename first_match_impl<From, Ts...>::type>;
        static constexpr bool valid = std::is_same_v<From, U> || first_match_impl<From, Ts...>::valid;
    };
    template <class From, class U>
    struct first_match_impl<From, U> {
        using type = U;
        static constexpr bool valid = std::is_same_v<From, U>;
    };

    template <class From, class... Ts>
    using best_convertible_t = std::conditional_t<
        first_match_impl<From, Ts...>::valid,
        typename first_match_impl<From, Ts...>::type,
        typename first_convertible_impl<From, Ts...>::type>;

    template <class T>
    struct container_impl {
        static constexpr bool has_type = false;
    };
    template <class T>
    struct container_impl<std::vector<T>> {
        static constexpr bool has_type = true;
        static constexpr rapidjson::Type type = rapidjson::kArrayType;
    };
    template <class T>
    struct container_impl<StringKeyedMap<T>> {
        static constexpr bool has_type = true;
        static constexpr rapidjson::Type type = rapidjson::kObjectType;
    };

    template <class T>
    constexpr bool has_container_v = container_impl<T>::has_type;
    template <class T>
    constexpr rapidjson::Type container_t = container_impl<T>::type;

    struct SelfValueType {};

    struct CopyableValue {
        std::unique_ptr<rapidjson::Document> document;
        // constructors
        CopyableValue() = default;
        CopyableValue(rapidjson::Value const& val) { operator=(val); }
        CopyableValue(CopyableValue const& copyable) { operator=(copyable); }
        // assignment
        void operator=(rapidjson::Value const& val) {
            Emplace();
            document->CopyFrom(val, document->GetAllocator());
        }
        void operator=(CopyableValue const& copyable) {
            if (copyable) {
                Emplace();
                document->CopyFrom(*copyable.document, document->GetAllocator());
            } else
                Clear();
        }
        // comparison
        bool operator==(CopyableValue const& rhs) const {
            return document == rhs.document || (document && rhs.document && *document == *rhs.document);
        };
        operator bool() const { return (bool) document; }
        // helpers
        rapidjson::Value GetCopy(rapidjson::Document::AllocatorType& allocator) const {
            rapidjson::Value ret;
            if (document)
                ret.CopyFrom(*document, allocator);
            return ret;
        }
        void Emplace() {
            if (document)
                document->SetNull();
            else
                document = std::make_unique<rapidjson::Document>();
        }
        void Clear() { document.reset(); }
    };

    template <class T>
    struct ConstructorRunner {
        ConstructorRunner() { T(); }
    };

    // stores the functions as a single type, to avoid instantiating a vector (and std::function) for every struct and reduce compile time/size
    template <class... Args>
    class FunctionList {
        std::vector<void (*)()> functions;

       public:
        void emplace_back(void (*function)(Args...)) { functions.emplace_back(reinterpret_cast<void (*)()>(function)); }
        void Run(Args... args) const {
            for (auto function : functions)
                reinterpret_cast<void (*)(Args...)>(function)(args...);
        }
    };

    template <class T>
    using SerializersT = FunctionList<T const*, rapidjson::Value&, rapidjson::Document::AllocatorType&>;
    template <class T>
    using DeserializersT = FunctionList<T*, rapidjson::Value&>;

    template <class... Ts>
    struct type_list {};

    // appends the types in the second list that aren't already in the first
    template <class L1, class L2>
    struct append_unique_impl {
        using type = L1;
    };
    template <class... Ts, class U, class... Us>
    struct append_unique_impl<type_list<Ts...>, type_list<U, Us...>> {
        using appended = std::conditional_t<(std::is_same_v<Ts, U> || ...), type_list<Ts...>, type_list<Ts..., U>>;
        using type = typename append_unique_impl<appended, type_list<Us...>>::type;
    };

    // combines the hierarchies of all bases in the order they are declared, skipping any that aren't json structs
    template <class L, class... Ps>
    struct hierarchy_impl {
        using type = L;
    };
    template <class L, class P, class... Ps>
    struct hierarchy_impl<L, P, Ps...> {
        using type = typename hierarchy_impl<L, Ps...>::type;
    };
    template <class L, class P, class... Ps>
    requires requires { typename P::SelfHierarchy; }
    struct hierarchy_impl<L, P, Ps...> {
        using type = typename hierarchy_impl<typename append_unique_impl<L, typename P::SelfHierarchy>::type, Ps...>::type;
    };

    // all json structs that T is made of, with bases before the structs derived from them, and shared virtual bases only included once
    template <class T, class... Ps>
    using hierarchy_t = typename append_unique_impl<typename hierarchy_impl<type_list<>, Ps...>::type, type_list<T>>::type;

    template <class T, class... Ss>
    constexpr bool has_unique_bases(type_list<Ss...>) {
        return (std::is_convertible_v<T*, Ss*> && ...);
    }

    template <class N, class U>
    using self_field_t = std::conditional_t<std::is_same_v<std::remove_cvref_t<N>, SelfValueType>, SelfValueType, U>;

    // the field macros declare friend functions, which are used here to detect duplicates and the presence of SelfValueType
    template <class T>
    struct FieldSearch {};

    template <class S>
    struct FieldOf {
        template <class T>
        requires(std::is_base_of_v<S, T>)
        FieldOf(FieldSearch<T>);
    };

    // return type must be anything different from the return type in the macros, which is void
    int _JSONSelfField(...);
    template <class T>
    concept has_self_field = !requires(FieldSearch<T> search, SelfValueType* self) {
        { _JSONSelfField(search, self) } -> std::same_as<int>;
    };
    // the call is ambiguous with more than one field
    template <class T>
    concept has_one_field = requires(FieldSearch<T> search) { _JSONField(search, nullptr); };

    template <class T, class... Ps>
    struct Parent : Ps... {
        static rapidjson::Value Serialize(T const* self, rapidjson::Document::AllocatorType& allocator) {
            rapidjson::Value jsonObject(rapidjson::kObjectType);
            if (T::keepExtraFields && self->extraFields)
                jsonObject.CopyFrom(*self->extraFields.document, allocator);
            RunSerializers(self, jsonObject, allocator, SelfHierarchy());
            return jsonObject;
        }
        static void Deserialize(T* self, rapidjson::Value& jsonValue) {
            RunDeserializers(self, jsonValue, SelfHierarchy());
            if (T::keepExtraFields)
                self->extraFields = jsonValue;
        }
        static inline constexpr bool keepExtraFields = false;
        rapidjson_macros_types::CopyableValue extraFields;
        bool operator==(Parent<T, Ps...> const& rhs) const {
            // if only I could do a default operator== outside of the class :(
            rapidjson::MemoryPoolAllocator<rapidjson::CrtAllocator> allocator;
            return T::Serialize((T*) this, allocator) == T::Serialize((T*) &rhs, allocator);
        };
        using SelfType = T;
        using SelfHierarchy = hierarchy_t<T, Ps...>;

       protected:
        template <class S, class... Bs>
        friend struct Parent;

        // only the functions of T itself, not including any bases
        static inline SerializersT<T>& serializers() {
            static SerializersT<T> instance;
            return instance;
        }
        static inline DeserializersT<T>& deserializers() {
            static_assert(
                !has_self_field<T> || has_one_field<T>, "A SELF_OBJECT_NAME field must be the only field in its struct, including inherited fields"
            );
            static_assert(!has_self_field<T> || !T::keepExtraFields, "KEEP_EXTRA_FIELDS cannot be used in a struct with a SELF_OBJECT_NAME field");
            static_assert(has_unique_bases<T>(SelfHierarchy()), "A json struct can only be inherited from multiple times with virtual inheritance");
            static DeserializersT<T> instance;
            return instance;
        }

       private:
        template <class... Ss>
        static void RunSerializers(T const* self, rapidjson::Value& jsonObject, rapidjson::Document::AllocatorType& allocator, type_list<Ss...>) {
            (Ss::serializers().Run(self, jsonObject, allocator), ...);
        }
        template <class... Ss>
        static void RunDeserializers(T* self, rapidjson::Value& jsonValue, type_list<Ss...>) {
            (Ss::deserializers().Run(self, jsonValue), ...);
        }
    };

    template <class T>
    inline std::string CppTypeName(T const& var) {
        char* realname = abi::__cxa_demangle(typeid(var).name(), 0, 0, 0);
        std::string s(realname);
        free(realname);
        return s;
    }
    template <class T>
    requires(std::is_convertible_v<T, std::string>)
    inline std::string CppTypeName(T const& var) {
        return "std::string";
    }
    template <class T>
    inline std::string CppTypeName(std::vector<T> const& var) {
        return "std::vector<" + CppTypeName(T()) + ">";
    }
    template <class T>
    inline std::string CppTypeName(StringKeyedMap<T> const& var) {
        return "StringKeyedMap<" + CppTypeName(T()) + ">";
    }
    inline std::string JsonTypeName(rapidjson::Value const& jsonValue) {
        auto type = jsonValue.GetType();
        switch (type) {
            case rapidjson::kNullType:
                return "null";
            case rapidjson::kFalseType:
                return "false";
            case rapidjson::kTrueType:
                return "true";
            case rapidjson::kObjectType:
                return "object";
            case rapidjson::kArrayType:
                return "array";
            case rapidjson::kStringType:
                return "string";
            case rapidjson::kNumberType:
                if (jsonValue.IsInt())
                    return "int";
                if (jsonValue.IsUint())
                    return "uint";
                if (jsonValue.IsInt64())
                    return "int64";
                if (jsonValue.IsUint64())
                    return "uint64";
                if (jsonValue.IsFloat())
                    return "float";
                if (jsonValue.IsDouble())
                    return "double";
                return "number";
            default:
                return "unknown";
        }
    }

    template <class T, class R, std::size_t N = 0>
    inline R GetJSONString(T const& string, rapidjson::Document::AllocatorType& allocator);

    template <class T, std::size_t N = 0>
    requires(std::is_convertible_v<T, std::string>)
    inline rapidjson::Value GetJSONString(T const& string, rapidjson::Document::AllocatorType& allocator) {
        return rapidjson::Value(string, allocator);
    }
    template <std::size_t N = 0>
    inline rapidjson::Value::StringRefType GetJSONString(char const (&string)[N], rapidjson::Document::AllocatorType& allocator) {
        return rapidjson::Value::StringRefType(string);
    }
    template <std::size_t N = 0>
    inline SelfValueType GetJSONString(SelfValueType const& string, rapidjson::Document::AllocatorType& allocator) {
        return string;
    }

    template <class T>
    inline rapidjson::Value CreateJSONValue(T& value, rapidjson::Document::AllocatorType& allocator) {
        return rapidjson::Value(value);
    }
    template <>
    inline rapidjson::Value CreateJSONValue(std::string const& value, rapidjson::Document::AllocatorType& allocator) {
        return rapidjson::Value(value, allocator);
    }

    template <class T>
    inline T GetValueType(rapidjson::Value const& jsonValue, T const& _) {
        return jsonValue.Get<T>();
    }

    template <class T>
    inline T GetValueType(rapidjson::Value const& jsonValue, std::optional<T> const& _) {
        return jsonValue.Get<T>();
    }

    template <class T>
    inline bool GetIsType(rapidjson::Value const& jsonValue, T const& _) {
        if constexpr (std::is_same_v<T, float> || std::is_same_v<T, double>)
            return jsonValue.IsNumber();
        return jsonValue.Is<T>();
    }

    template <class T>
    inline bool GetIsType(rapidjson::Value const& jsonValue, std::optional<T> const& _) {
        if constexpr (std::is_same_v<T, float> || std::is_same_v<T, double>)
            return jsonValue.IsNumber();
        return jsonValue.Is<T>();
    }

    template <class T>
    struct EmplaceWrapper {
        T* reference;

        T& ref() { return *reference; }
        EmplaceWrapper(std::vector<T>& vector) { reference = &vector.emplace_back(); }
        void finish() {}
    };

    template <>
    struct EmplaceWrapper<bool> {
        bool* reference;
        bool value = false;
        std::vector<bool>& vec;

        bool& ref() { return *reference; }
        EmplaceWrapper(std::vector<bool>& vector) : vec(vector) { reference = &value; }
        // don't use destructor to avoid adding on exceptions
        void finish() { vec.emplace_back(value); }
    };
}
