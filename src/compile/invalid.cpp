// Code that should be rejected by the compiler. Compiled by test.cpp, once without any case and once with each one defined.

#include "macros.hpp"

#include <set>

DECLARE_JSON_STRUCT(Valid) {
    VALUE(int, value);
};
TypeOptions<int, std::string, bool> valid;

#ifdef DUPLICATE_TYPES
TypeOptions<int, int> invalid;
#endif

#ifdef DUPLICATE_TYPES_SEPARATED
TypeOptions<std::string, int, std::string> invalid;
#endif

#ifdef DUPLICATE_BOOLS
TypeOptions<bool, bool> invalid;
#endif

#ifdef UNSUPPORTED_TYPE
DECLARE_JSON_STRUCT(Invalid) {
    VALUE(std::set<int>, value);
};
#endif

// everything here is allowed

DECLARE_JSON_STRUCT(Field) {
    VALUE(int, a);
};
DECLARE_JSON_STRUCT(Self) {
    NAMED_VALUE(Field, self, SELF_OBJECT_NAME);
};
DECLARE_JSON_STRUCT(OtherSelf) {
    NAMED_VECTOR_DEFAULT(int, self, std::vector({1}), SELF_OBJECT_NAME);
};
struct NotJson {
    int notJson;
};
DECLARE_JSON_STRUCT(SelfWithMembers, NotJson) {
   private:
    int member;
    DESERIALIZE_FUNCTION(action) {}
    NAMED_VALUE(int, self, SELF_OBJECT_NAME);
};
DECLARE_JSON_STRUCT(DerivedWithoutFields, Self, NotJson){};
DECLARE_JSON_STRUCT(FieldsAroundSelf) {
    VALUE(int, before);
    DECLARE_JSON_STRUCT(Inner) {
        NAMED_MAP(int, self, SELF_OBJECT_NAME);
    };
    VALUE(Inner, inner);
    VECTOR(Self, after);
};
DECLARE_JSON_STRUCT(SelfAroundFields) {
    DECLARE_JSON_STRUCT(Inner) {
        KEEP_EXTRA_FIELDS;
        VALUE(int, a);
        VALUE(int, b);
    };
    NAMED_VALUE(Inner, self, SELF_OBJECT_NAME);
};

struct VirtualField : virtual Field {};
DECLARE_JSON_STRUCT(Left, VirtualField) {
    VALUE(int, left);
};
DECLARE_JSON_STRUCT(Right, VirtualField) {
    VALUE(int, right);
};
DECLARE_JSON_STRUCT(Diamond, Left, Right) {
    VALUE(int, bottom);
};

inline void UseAll() {
    WriteToString(ReadFromString<Diamond>("{}"));
    WriteToString(ReadFromString<SelfWithMembers>("1"));
    WriteToString(ReadFromString<DerivedWithoutFields>("{}"));
    WriteToString(ReadFromString<FieldsAroundSelf>("{}"));
    WriteToString(ReadFromString<SelfAroundFields>("{}"));
}

// and these aren't, even if they're never used

#ifdef DUPLICATE_BASE
DECLARE_JSON_STRUCT(Left2, Field) {
    VALUE(int, left);
};
DECLARE_JSON_STRUCT(Right2, Field) {
    VALUE(int, right);
};
DECLARE_JSON_STRUCT(Invalid, Left2, Right2) {
    VALUE(int, field);
};
#endif

#ifdef SELF_BEFORE_FIELD
DECLARE_JSON_STRUCT(Invalid) {
    NAMED_VALUE(int, self, SELF_OBJECT_NAME);
    VALUE(int, field);
};
#endif

#ifdef SELF_AFTER_FIELD
DECLARE_JSON_STRUCT(Invalid) {
    VALUE_DEFAULT(int, field, 1);
    NAMED_MAP(int, self, SELF_OBJECT_NAME);
};
#endif

#ifdef SELF_TWICE
DECLARE_JSON_STRUCT(Invalid) {
    NAMED_VALUE(int, self1, SELF_OBJECT_NAME);
    NAMED_VALUE(int, self2, SELF_OBJECT_NAME);
};
#endif

#ifdef SELF_PRIVATE
DECLARE_JSON_STRUCT(Invalid) {
   private:
    NAMED_VALUE(int, self, SELF_OBJECT_NAME);
    NAMED_VALUE(int, field, NAME_OPTS("a", "b"));
};
#endif

#ifdef SELF_INHERITS_FIELD
DECLARE_JSON_STRUCT(Invalid, Field) {
    NAMED_VALUE(int, self, SELF_OBJECT_NAME);
};
#endif

#ifdef SELF_INHERITED
DECLARE_JSON_STRUCT(Invalid, Self) {
    VALUE(int, field);
};
#endif

#ifdef SELF_INHERITED_TWICE
DECLARE_JSON_STRUCT(Invalid, DerivedWithoutFields) {
    VALUE(int, field);
};
#endif

#ifdef SELF_KEEP_EXTRA_FIELDS
DECLARE_JSON_STRUCT(Invalid) {
    KEEP_EXTRA_FIELDS;
    NAMED_VALUE(Field, self, SELF_OBJECT_NAME);
};
#endif

// without fields of its own, a struct can only be checked when it is used

#ifdef SELF_MULTIPLE_BASES
DECLARE_JSON_STRUCT(Invalid, Self, OtherSelf){};
inline void UseInvalid() {
    ReadFromString<Invalid>("{}");
}
#endif
