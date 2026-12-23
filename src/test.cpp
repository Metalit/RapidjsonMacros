#include "test.hpp"

#include <atomic>
#include <filesystem>
#include <future>

// Structs need to be at namespace scope, since the macros define static members.
// The namespace needs to be anonymous: otherwise, every template instantiated with one of the structs gets its own sections in the object file,
// which goes over the limit for Windows and makes linking take minutes before failing with unrelated undefined references.
namespace {
    // deserialize without hiding the document, to be able to inspect what remains in it
    template <class T>
    T ReadFromDocument(rapidjson::Document& document, char const* json) {
        document.Parse(json);
        T ret;
        T::Deserialize(&ret, document);
        return ret;
    }

    std::string ToString(rapidjson::Value const& value) {
        rapidjson::StringBuffer buffer;
        rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
        value.Accept(writer);
        return buffer.GetString();
    }

    DECLARE_JSON_STRUCT(Point) {
        VALUE(int, x);
        VALUE(int, y);
    };

#pragma region type helpers
    using namespace rapidjson_macros_types;

    TEST("all_unique") {
        CHECK(all_unique<int, float, std::string, bool>);
        CHECK(!all_unique<int, int>);
        CHECK(!all_unique<std::string, std::string>);
        CHECK(!all_unique<int, bool, int>);
        CHECK(!all_unique<int, int, bool>);
        CHECK(!all_unique<bool, bool>);
    }

    TEST("best_convertible_t uses match") {
        CHECK(std::is_same_v<best_convertible_t<float, float>, float>);
        CHECK(std::is_same_v<best_convertible_t<double, double, int>, double>);
        CHECK(std::is_same_v<best_convertible_t<double, int, double>, double>);
        CHECK(std::is_same_v<best_convertible_t<int, double, int>, int>);
        CHECK(std::is_same_v<best_convertible_t<float, double, int, float>, float>);
    }

    TEST("best_convertible_t falls back to conversions") {
        CHECK(std::is_convertible_v<int, float>);
        CHECK(std::is_convertible_v<int, double>);
        CHECK(!std::is_convertible_v<int, std::string>);
        CHECK(std::is_same_v<best_convertible_t<int, float, double>, float>);
        CHECK(std::is_same_v<best_convertible_t<int, double, float>, double>);
        CHECK(std::is_same_v<best_convertible_t<int, std::string>, int>);
        CHECK(std::is_same_v<best_convertible_t<int, std::string, float>, float>);
    }

    static bool constructorRan = false;
    struct SetsConstructorRan {
        SetsConstructorRan() { constructorRan = true; }
    };
    static ConstructorRunner<SetsConstructorRan> constructorRunner;

    TEST("ConstructorRunner") {
        CHECK(constructorRan);
    }
#pragma endregion

#pragma region basic values
    DECLARE_JSON_STRUCT(Values) {
        VALUE(int, i);
        VALUE(unsigned int, u);
        VALUE(int64_t, i64);
        VALUE(uint64_t, u64);
        VALUE(bool, b);
        VALUE(float, f);
        VALUE(double, d);
        VALUE(std::string, s);
    };

    TEST("normal value") {
        auto json = R"({"i":-1,"u":4294967295,"i64":-9223372036854775808,"u64":18446744073709551615,"b":true,"f":1.5,"d":-2.25,"s":"text"})";
        auto value = ReadFromString<Values>(json);
        CHECK_EQ(value.i, -1);
        CHECK_EQ(value.u, 4294967295u);
        CHECK_EQ(value.i64, std::numeric_limits<int64_t>::min());
        CHECK_EQ(value.u64, std::numeric_limits<uint64_t>::max());
        CHECK_EQ(value.b, true);
        CHECK_EQ(value.f, 1.5f);
        CHECK_EQ(value.d, -2.25);
        CHECK_EQ(value.s, "text");
        CHECK_WRITES(value, json);
    }

    DECLARE_JSON_STRUCT(NamedValues) {
        NAMED_VALUE(int, value, "json value");
        NAMED_VALUE_DEFAULT(int, defaulted, 5, "json default");
        NAMED_VALUE_OPTIONAL(int, optional, "json optional");
        NAMED_VECTOR(int, vector, "json vector");
        NAMED_MAP(int, map, "json map");
    };

    TEST("named value") {
        auto json = R"({"json value":1,"json default":2,"json optional":3,"json vector":[4],"json map":{"a":5}})";
        auto value = ReadFromString<NamedValues>(json);
        CHECK_EQ(value.value, 1);
        CHECK_EQ(value.defaulted, 2);
        CHECK(value.optional == 3);
        CHECK(value.vector == std::vector{4});
        CHECK(value.map == StringKeyedMap<int>{{"a", 5}});
        CHECK_WRITES(value, json);
        CHECK_THROWS(ReadFromString<NamedValues>(R"({"value":1})"), ".json value was not found");
    }

    struct Convertible {
        int x;
    };
    DECLARE_JSON_STRUCT(ConvertingConstructor) {
        VALUE(int, x) = 0;
        ConvertingConstructor(Convertible const& other) {
            x = other.x;
        }
        ConvertingConstructor() = default;
    };

    DECLARE_JSON_STRUCT(Defaults) {
        VALUE_DEFAULT(int, i, 1);
        VALUE_DEFAULT(bool, b, true);
        VALUE_DEFAULT(double, d, 1.5);
        VALUE_DEFAULT(std::string, s, "default");
        VALUE_DEFAULT(ConvertingConstructor, empty, {});
        VALUE_DEFAULT(ConvertingConstructor, converted, Convertible{7});
    };

    TEST("default value") {
        auto defaults = R"({"i":1,"b":true,"d":1.5,"s":"default","empty":{"x":0},"converted":{"x":7}})";
        CHECK_WRITES(Defaults(), defaults);
        CHECK_WRITES(ReadFromString<Defaults>("{}"), defaults);

        auto json = R"({"i":2,"b":false,"d":2.5,"s":"set","empty":{"x":3},"converted":{"x":4}})";
        auto value = ReadFromString<Defaults>(json);
        CHECK_EQ(value.i, 2);
        CHECK_EQ(value.b, false);
        CHECK_EQ(value.d, 2.5);
        CHECK_EQ(value.s, "set");
        CHECK_EQ(value.empty.x, 3);
        CHECK_EQ(value.converted.x, 4);
        CHECK_WRITES(value, json);
    }

    DECLARE_JSON_STRUCT(Optionals) {
        VALUE_OPTIONAL(int, i);
        VALUE_OPTIONAL(bool, b);
        VALUE_OPTIONAL(std::string, s);
        VALUE_OPTIONAL(Point, point);
    };

    TEST("optional value") {
        auto json = R"({"i":0,"b":false,"s":"","point":{"x":1,"y":2}})";
        auto value = ReadFromString<Optionals>(json);
        CHECK(value.i == 0);
        CHECK(value.b == false);
        CHECK(value.s == "");
        CHECK(value.point && value.point->x == 1 && value.point->y == 2);
        CHECK_WRITES(value, json);

        for (auto missing : {"{}", R"({"i":null,"b":null,"s":null,"point":null})"}) {
            value = ReadFromString<Optionals>(missing);
            CHECK(!value.i);
            CHECK(!value.b);
            CHECK(!value.s);
            CHECK(!value.point);
            CHECK_WRITES(value, "{}");
        }
    }

    DECLARE_JSON_STRUCT(FloatingPoint) {
        VALUE(float, f);
        VALUE(double, d);
        VALUE_OPTIONAL(float, optional);
        VALUE_DEFAULT(double, defaulted, 0.5);
        VECTOR(float, vector);
        MAP(double, map);
    };

    TEST("floats and doubles can parse ints") {
        auto value = ReadFromString<FloatingPoint>(R"({"f":1,"d":-2,"optional":3,"defaulted":4,"vector":[5,6.5],"map":{"a":7,"b":8.5}})");
        CHECK_EQ(value.f, 1.0f);
        CHECK_EQ(value.d, -2.0);
        CHECK(value.optional == 3.0f);
        CHECK_EQ(value.defaulted, 4.0);
        CHECK(value.vector == std::vector{5.0f, 6.5f});
        CHECK(value.map == StringKeyedMap<double>{{"a", 7.0}, {"b", 8.5}});
        // but not the other way around
        CHECK_THROWS(ReadFromString<Point>(R"({"x":1.5,"y":0})"), ".x was an unexpected type (float), type expected was: int");
    }
#pragma endregion

#pragma region containers
    DECLARE_JSON_STRUCT(Vectors) {
        VECTOR(int, ints);
        VECTOR(std::string, strings);
        VECTOR(double, doubles);
    };

    TEST("vector value") {
        auto json = R"({"ints":[1,2,3],"strings":["a","b"],"doubles":[]})";
        auto value = ReadFromString<Vectors>(json);
        CHECK(value.ints == std::vector{1, 2, 3});
        CHECK(value.strings == std::vector<std::string>{"a", "b"});
        CHECK(value.doubles.empty());
        CHECK_WRITES(value, json);
        CHECK_THROWS(ReadFromString<Vectors>("{}"), ".ints was not found");
        CHECK_THROWS(ReadFromString<Vectors>(R"({"ints":{}})"), ".ints was an unexpected type (object), type expected was: std::vector<int>");
    }

    DECLARE_JSON_STRUCT(BoolVectors) {
        VECTOR(bool, bools);
        VECTOR_OPTIONAL(bool, optional);
        VECTOR_DEFAULT(bool, defaulted, std::vector({false, false, true}));
        VECTOR(std::vector<bool>, nested);
        MAP(std::vector<bool>, map);
    };

    TEST("bool vector value") {
        auto json = R"({"bools":[true,false,true],"optional":[false,true],"defaulted":[true],"nested":[[true,false],[],[false]],"map":{"a":[true]}})";
        auto value = ReadFromString<BoolVectors>(json);
        CHECK(value.bools == std::vector{true, false, true});
        CHECK(value.optional == std::vector{false, true});
        CHECK(value.defaulted == std::vector{true});
        CHECK(value.nested == std::vector<std::vector<bool>>{{true, false}, {}, {false}});
        CHECK(value.map == StringKeyedMap<std::vector<bool>>{{"a", {true}}});
        CHECK_WRITES(value, json);

        value = ReadFromString<BoolVectors>(R"({"bools":[],"nested":[],"map":{}})");
        CHECK(value.bools.empty());
        CHECK(!value.optional);
        CHECK(value.defaulted == std::vector{false, false, true});
        CHECK_THROWS(ReadFromString<BoolVectors>(R"({"bools":[1]})"), ".bools[0] was an unexpected type (int), type expected was: bool");
    }

    DECLARE_JSON_STRUCT(Maps) {
        MAP(int, ints);
        MAP(std::string, strings);
        MAP(bool, bools);
    };

    TEST("map value") {
        auto json = R"({"ints":{"a":1,"b":2,"c":3},"strings":{"":"empty key"},"bools":{}})";
        auto value = ReadFromString<Maps>(json);
        CHECK(value.ints == StringKeyedMap<int>{{"a", 1}, {"b", 2}, {"c", 3}});
        CHECK(value.strings == StringKeyedMap<std::string>{{"", "empty key"}});
        CHECK(value.bools.empty());
        CHECK_WRITES(value, json);
        CHECK_THROWS(ReadFromString<Maps>("{}"), ".ints was not found");
        CHECK_THROWS(ReadFromString<Maps>(R"({"ints":[]})"), ".ints was an unexpected type (array), type expected was: StringKeyedMap<int>");
    }

    DECLARE_JSON_STRUCT(Combinations) {
        VECTOR_OPTIONAL(int, optionalVector);
        VECTOR_DEFAULT(int, defaultVector, std::vector({0, 1, 2}));
        MAP_OPTIONAL(int, optionalMap);
        MAP_DEFAULT(int, defaultMap, StringKeyedMap<int>({{"a", 1}, {"b", 2}}));
        NAMED_VECTOR_OPTIONAL(int, namedOptionalVector, "named optional vector");
        NAMED_VECTOR_DEFAULT(int, namedDefaultVector, std::vector({3}), "named default vector");
        NAMED_MAP_OPTIONAL(std::string, namedOptionalMap, "named optional map");
        NAMED_MAP_DEFAULT(int, namedDefaultMap, StringKeyedMap<int>({{"c", 3}}), "named default map");
    };

    TEST("optional and default vectors and maps") {
        auto json =
            R"({"optionalVector":[5],"defaultVector":[6,7],"optionalMap":{"a":1,"b":2},"defaultMap":{"d":8},"named optional vector":[],"named default vector":[],"named optional map":{"c":"d"},"named default map":{}})";
        auto value = ReadFromString<Combinations>(json);
        CHECK(value.optionalVector == std::vector{5});
        CHECK(value.defaultVector == std::vector{6, 7});
        CHECK(value.optionalMap == StringKeyedMap<int>{{"a", 1}, {"b", 2}});
        CHECK(value.defaultMap == StringKeyedMap<int>{{"d", 8}});
        CHECK(value.namedOptionalVector == std::vector<int>());
        CHECK(value.namedDefaultVector.empty());
        CHECK(value.namedOptionalMap == StringKeyedMap<std::string>{{"c", "d"}});
        CHECK(value.namedDefaultMap.empty());
        CHECK_WRITES(value, json);

        auto defaults = R"({"defaultVector":[0,1,2],"defaultMap":{"a":1,"b":2},"named default vector":[3],"named default map":{"c":3}})";
        CHECK_WRITES(Combinations(), defaults);
        CHECK_WRITES(ReadFromString<Combinations>("{}"), defaults);
    }

    DECLARE_JSON_STRUCT(NestedContainers) {
        VECTOR(std::vector<int>, vectorVector);
        VECTOR(StringKeyedMap<int>, vectorMap);
        MAP(std::vector<int>, mapVector);
        MAP(StringKeyedMap<int>, mapMap);
        VECTOR_OPTIONAL(std::vector<int>, optionalVectorVector);
    };

    TEST("nested vectors and maps") {
        auto json =
            R"({"vectorVector":[[1,2],[],[3]],"vectorMap":[{"a":1},{}],"mapVector":{"a":[1,2],"b":[]},"mapMap":{"a":{"b":1},"c":{}},"optionalVectorVector":[[4]]})";
        auto value = ReadFromString<NestedContainers>(json);
        CHECK(value.vectorVector == std::vector<std::vector<int>>{{1, 2}, {}, {3}});
        CHECK(value.vectorMap == std::vector<StringKeyedMap<int>>{{{"a", 1}}, {}});
        CHECK(value.mapVector == StringKeyedMap<std::vector<int>>{{"a", {1, 2}}, {"b", {}}});
        CHECK(value.mapMap == StringKeyedMap<StringKeyedMap<int>>{{"a", {{"b", 1}}}, {"c", {}}});
        CHECK(value.optionalVectorVector == std::vector<std::vector<int>>{{4}});
        CHECK_WRITES(value, json);
    }

    DECLARE_JSON_STRUCT(Structs) {
        VALUE(Point, value);
        VALUE_OPTIONAL(Point, optional);
        VALUE_DEFAULT(Point, defaulted, ReadFromString<Point>(R"({"x":8,"y":9})"));
        VECTOR(Point, vector);
        MAP(Point, map);
        MAP_OPTIONAL(Point, optionalMap);
    };

    TEST("values that are other structs") {
        auto json =
            R"({"value":{"x":1,"y":2},"optional":{"x":3,"y":4},"defaulted":{"x":5,"y":6},"vector":[{"x":7,"y":8},{"x":9,"y":10}],"map":{"a":{"x":11,"y":12}},"optionalMap":{"b":{"x":13,"y":14}}})";
        auto value = ReadFromString<Structs>(json);
        CHECK_EQ(value.value.y, 2);
        CHECK(value.optional && value.optional->y == 4);
        CHECK_EQ(value.defaulted.y, 6);
        CHECK(value.vector.size() == 2 && value.vector[1].y == 10);
        CHECK(value.map.size() == 1 && value.map["a"].y == 12);
        CHECK(value.optionalMap && value.optionalMap->size() == 1 && value.optionalMap->at("b").y == 14);
        CHECK_WRITES(value, json);

        value = ReadFromString<Structs>(R"({"value":{"x":1,"y":2},"vector":[],"map":{}})");
        CHECK(!value.optional);
        CHECK(!value.optionalMap);
        CHECK_WRITES(value.defaulted, R"({"x":8,"y":9})");
    }
#pragma endregion

#pragma region defaults
    DECLARE_JSON_STRUCT(Absorbing) {
        VALUE_DEFAULT(int, defaultInt, 1);
        VALUE_DEFAULT(Point, defaultPoint, ReadFromString<Point>(R"({"x":1,"y":2})"));
        VECTOR_DEFAULT(int, defaultVector, std::vector({1, 2}));
        VECTOR_DEFAULT(bool, defaultBools, std::vector({true}));
        VECTOR_DEFAULT(Point, defaultPoints, {});
        MAP_DEFAULT(int, defaultMap, StringKeyedMap<int>({{"a", 1}}));
        VALUE_OPTIONAL(int, optionalInt);
        VALUE_OPTIONAL(Point, optionalPoint);
        VECTOR_OPTIONAL(int, optionalVector);
        VECTOR_OPTIONAL(bool, optionalBools);
        VECTOR_OPTIONAL(Point, optionalPoints);
        MAP_OPTIONAL(int, optionalMap);
        MAP_OPTIONAL(Point, optionalPointMap);
    };
    static auto absorbed =
        R"({"defaultInt":1,"defaultPoint":{"x":1,"y":2},"defaultVector":[1,2],"defaultBools":[true],"defaultPoints":[],"defaultMap":{"a":1}})";

    TEST("default and optional values absorb wrong types") {
        CHECK_WRITES(
            ReadFromString<Absorbing>(R"({"defaultInt":"","defaultPoint":1,"defaultVector":{},"defaultBools":1,"defaultPoints":"","defaultMap":[],
                "optionalInt":"","optionalPoint":1,"optionalVector":{},"optionalBools":1,"optionalPoints":"","optionalMap":[],"optionalPointMap":1})"),
            absorbed
        );
    }

    TEST("default and optional values absorb exceptions") {
        // the first part of each is valid, to check that no partial values are left
        CHECK_WRITES(
            ReadFromString<Absorbing>(
                R"({"defaultPoint":{"x":5},"defaultVector":[5,""],"defaultBools":[false,1],"defaultPoints":[{"x":5,"y":5},{"x":5}],"defaultMap":{"b":5,"c":""},
                "optionalPoint":{"x":5},"optionalVector":[5,""],"optionalBools":[false,1],"optionalPoints":[{"x":5,"y":5},{"x":5}],
                "optionalMap":{"a":5,"b":""},"optionalPointMap":{"a":{"x":5,"y":5},"b":{"x":5}}})"
            ),
            absorbed
        );
    }

    DECLARE_JSON_STRUCT(FancyDefaults) {
        int notJson = 2;
        VALUE_DEFAULT(int, plain, 1);
        VALUE_DEFAULT(int, fromSelf, self->notJson);
        VALUE_DEFAULT(int, fromJson, jsonValue["other"].GetInt());
        VALUE_DEFAULT(int, fromSelfWithCpp, self->notJson) = -1;
        VALUE_DEFAULT(std::string, stringFromSelf, std::to_string(self->plain));
        VECTOR_DEFAULT(int, vectorFromSelf, std::vector({self->plain, self->notJson}));
    };

    TEST("default values can use self/jsonValue") {
        FancyDefaults value;
        ReadFromString(R"({"plain":0,"fromSelf":0,"other":4})", value);
        CHECK_EQ(value.plain, 0);
        CHECK_EQ(value.fromSelf, 0);
        CHECK_EQ(value.fromJson, 4);
        CHECK_EQ(value.fromSelfWithCpp, 2);
        CHECK_EQ(value.stringFromSelf, "0");
        CHECK(value.vectorFromSelf == std::vector{0, 2});

        // evaluated every time
        value.notJson = 3;
        ReadFromString(R"({"other":5})", value);
        CHECK_EQ(value.plain, 1);
        CHECK_EQ(value.fromSelf, 3);
        CHECK_EQ(value.fromJson, 5);
        CHECK_EQ(value.fromSelfWithCpp, 3);
        CHECK_EQ(value.stringFromSelf, "1");
        CHECK(value.vectorFromSelf == std::vector{1, 3});
    }

    TEST("default values that use self/jsonValue have default c++ default values") {
        FancyDefaults value;
        CHECK_EQ(value.plain, 1);
        CHECK_EQ(value.fromSelf, 0);
        CHECK_EQ(value.fromJson, 0);
        CHECK_EQ(value.stringFromSelf, "");
        CHECK(value.vectorFromSelf.empty());
    }

    DECLARE_JSON_STRUCT(CppDefaults) {
        VALUE(int, i) = 1;
        VALUE(std::string, s) = "cpp";
        VALUE_OPTIONAL(int, optional) = 2;
        VECTOR(int, vector) = {3, 4};
        MAP(int, map) = {{"a", 5}};
        VALUE_DEFAULT(int, both, 6) = 7;
    };

    TEST("c++ only defaults work") {
        CHECK_WRITES(CppDefaults(), R"({"i":1,"s":"cpp","optional":2,"vector":[3,4],"map":{"a":5},"both":7})");
        CHECK_EQ(FancyDefaults().fromSelfWithCpp, -1);
        // they aren't used when parsing
        CHECK_THROWS(ReadFromString<CppDefaults>("{}"), ".i was not found");
        auto value = ReadFromString<CppDefaults>(R"({"i":0,"s":"","vector":[],"map":{}})");
        CHECK(!value.optional);
        CHECK_EQ(value.both, 6);
        // or modified by parsing
        CHECK_EQ(CppDefaults().both, 7);
    }
#pragma endregion

#pragma region names
    DECLARE_JSON_STRUCT(NameOptions) {
        NAMED_VALUE(int, value, NAME_OPTS("v1", "v2", "v3"));
        NAMED_VALUE_OPTIONAL(int, optional, NAME_OPTS("o1", "o2"));
        NAMED_VALUE_DEFAULT(int, defaulted, 5, NAME_OPTS("d1", "d2"));
        NAMED_VECTOR(int, vector, NAME_OPTS("vec1", "vec2"));
        NAMED_MAP(int, map, NAME_OPTS("m1", "m2"));
    };

    TEST("all name options deserialize") {
        for (std::string name : {"v1", "v2", "v3"})
            CHECK_EQ(ReadFromString<NameOptions>("{\"" + name + R"(":1,"vec1":[],"m1":{}})").value, 1);

        auto value = ReadFromString<NameOptions>(R"({"v1":1,"o1":2,"d1":3,"vec1":[4],"m1":{"a":5}})");
        CHECK(value.optional == 2);
        CHECK_EQ(value.defaulted, 3);
        CHECK(value.vector == std::vector{4});
        CHECK(value.map == StringKeyedMap<int>{{"a", 5}});
        CHECK(ReadFromString<NameOptions>(R"({"v2":1,"o2":2,"d2":3,"vec2":[4],"m2":{"a":5}})") == value);

        // earlier names have priority
        CHECK_EQ(ReadFromString<NameOptions>(R"({"v3":3,"v2":2,"vec1":[],"m1":{}})").value, 2);
    }

    TEST("name options are serialized as first option") {
        auto value = ReadFromString<NameOptions>(R"({"v3":1,"o2":2,"d2":3,"vec2":[4],"m2":{"a":5}})");
        CHECK_WRITES(value, R"({"v1":1,"o1":2,"d1":3,"vec1":[4],"m1":{"a":5}})");
    }

    DECLARE_JSON_STRUCT(SelfInt) {
        NAMED_VALUE(int, value, SELF_OBJECT_NAME);
    };
    DECLARE_JSON_STRUCT(SelfOptional) {
        NAMED_VALUE_OPTIONAL(Point, value, SELF_OBJECT_NAME);
    };
    DECLARE_JSON_STRUCT(SelfDefault) {
        NAMED_VALUE_DEFAULT(int, value, 5, SELF_OBJECT_NAME);
    };
    DECLARE_JSON_STRUCT(SelfStruct) {
        NAMED_VALUE(Point, value, SELF_OBJECT_NAME);
    };
    DECLARE_JSON_STRUCT(SelfMap) {
        NAMED_MAP(int, map, SELF_OBJECT_NAME);
    };
    DECLARE_JSON_STRUCT(SelfMapOptional) {
        NAMED_MAP_OPTIONAL(int, map, SELF_OBJECT_NAME);
    };
    DECLARE_JSON_STRUCT(SelfVector) {
        NAMED_VECTOR(int, vector, SELF_OBJECT_NAME);
    };
    DECLARE_JSON_STRUCT(SelfVectorOptional) {
        NAMED_VECTOR_OPTIONAL(int, vector, SELF_OBJECT_NAME);
    };
    DECLARE_JSON_STRUCT(SelfVectorDefault) {
        NAMED_VECTOR_DEFAULT(int, vector, std::vector({5}), SELF_OBJECT_NAME);
    };

    TEST("SELF_OBJECT_NAME works with values") {
        CHECK_EQ(ReadFromString<SelfInt>("1").value, 1);
        CHECK_WRITES(ReadFromString<SelfInt>("1"), "1");
        CHECK_EQ(ReadFromString<SelfDefault>("1").value, 1);
        CHECK_EQ(ReadFromString<SelfDefault>("{}").value, 5);

        auto json = R"({"x":1,"y":2})";
        CHECK_EQ(ReadFromString<SelfStruct>(json).value.y, 2);
        CHECK_WRITES(ReadFromString<SelfStruct>(json), json);
        CHECK_WRITES(ReadFromString<SelfOptional>(json), json);
        CHECK(!ReadFromString<SelfOptional>("{}").value);
        CHECK_WRITES(ReadFromString<SelfOptional>("{}"), "{}");
    }

    TEST("SELF_OBJECT_NAME works with maps") {
        auto json = R"({"a":1,"b":2})";
        auto value = ReadFromString<SelfMap>(json);
        CHECK(value.map == StringKeyedMap<int>{{"a", 1}, {"b", 2}});
        CHECK_WRITES(value, json);

        auto optional = ReadFromString<SelfMapOptional>(json);
        CHECK(optional.map == StringKeyedMap<int>{{"a", 1}, {"b", 2}});
        CHECK_WRITES(optional, json);
        CHECK(!ReadFromString<SelfMapOptional>("[]").map);
        CHECK_WRITES(ReadFromString<SelfMapOptional>("[]"), "{}");
    }

    TEST("SELF_OBJECT_NAME deserializes vectors") {
        CHECK(ReadFromString<SelfVector>("[1,2]").vector == std::vector{1, 2});
        CHECK(ReadFromString<SelfVectorOptional>("[1,2]").vector == std::vector{1, 2});
        CHECK(!ReadFromString<SelfVectorOptional>("{}").vector);
        CHECK(ReadFromString<SelfVectorDefault>("[1,2]").vector == std::vector{1, 2});
        CHECK(ReadFromString<SelfVectorDefault>("{}").vector == std::vector{5});
    }

    TEST("SELF_OBJECT_NAME serializes vectors") {
        SelfVector value;
        CHECK_WRITES(value, "[]");
        value.vector = {1, 2};
        CHECK_WRITES(value, "[1,2]");
        CHECK_WRITES(SelfVectorDefault(), "[5]");
    }

    TEST("SELF_OBJECT_NAME serializes optional vectors") {
        SelfVectorOptional value;
        CHECK_WRITES(value, "{}");
        value.vector = {1, 2};
        CHECK_WRITES(value, "[1,2]");
    }

    DECLARE_JSON_STRUCT(SelfVectorParent) {
        VALUE(SelfVector, child);
        VECTOR(SelfVector, vector);
    };

    TEST("structs with SELF_OBJECT_NAME can be used as fields") {
        auto json = R"({"child":[1,2],"vector":[[3],[],[4,5]]})";
        auto value = ReadFromString<SelfVectorParent>(json);
        CHECK(value.child.vector == std::vector{1, 2});
        CHECK(value.vector.size() == 3 && value.vector[2].vector == std::vector{4, 5});
        CHECK_WRITES(value, json);
    }

#pragma endregion

#pragma region exceptions
    DECLARE_JSON_STRUCT(Line) {
        VALUE(Point, start);
        NAMED_VALUE(Point, end, NAME_OPTS("end", "stop"));
    };
    DECLARE_JSON_STRUCT(Drawing) {
        VALUE(Line, line);
    };
    DECLARE_JSON_STRUCT(PointMaps) {
        MAP(Point, points);
        MAP(StringKeyedMap<int>, nested);
    };
    DECLARE_JSON_STRUCT(PointVectors) {
        VECTOR(Point, points);
        VECTOR(std::vector<int>, nested);
    };
    DECLARE_JSON_STRUCT(SelfStructParent) {
        VALUE(SelfStruct, child);
    };
    DECLARE_JSON_STRUCT(SelfMapParent) {
        VALUE(SelfMap, child);
    };

    TEST("exceptions have accurate paths") {
        CHECK_THROWS(ReadFromString<Point>("{"), "string could not be parsed as json");
        CHECK_THROWS(ReadFromString<Point>("[]"), " was an unexpected type (array) not an object");
        CHECK_THROWS(ReadFromString<Point>(R"({"x":1})"), ".y was not found");
        CHECK_THROWS(ReadFromString<Point>(R"({"x":1,"y":"2"})"), ".y was an unexpected type (string), type expected was: int");
        CHECK_THROWS(ReadFromString<Drawing>(R"({"line":{"start":{"x":1}}})"), ".line.start.y was not found");
        CHECK_THROWS(ReadFromString<Drawing>(R"({"line":{"start":1}})"), ".line.start was an unexpected type (int) not an object");
        CHECK_THROWS(
            ReadFromString<Drawing>(R"({"line":{"start":{"x":1,"y":null}}})"), ".line.start.y was an unexpected type (null), type expected was: int"
        );
    }

    TEST("exceptions have accurate paths with name options") {
        CHECK_THROWS(ReadFromString<Drawing>(R"({"line":{"start":{"x":1,"y":2}}})"), ".line.(end or stop) was not found");
        CHECK_THROWS(ReadFromString<Drawing>(R"({"line":{"start":{"x":1,"y":2},"stop":{"x":1}}})"), ".line.(end or stop).y was not found");
    }

    TEST("exceptions have accurate paths with SELF_OBJECT_NAME") {
        CHECK_THROWS(ReadFromString<SelfInt>("true"), " was an unexpected type (true), type expected was: int");
        CHECK_THROWS(ReadFromString<SelfStructParent>(R"({"child":{"x":1}})"), ".child.y was not found");
        CHECK_THROWS(ReadFromString<SelfMapParent>(R"({"child":{"a":""}})"), ".child[a] was an unexpected type (string), type expected was: int");
    }

    TEST("exceptions have accurate map indices") {
        CHECK_THROWS(ReadFromString<PointMaps>(R"({"points":{"a":{"x":1,"y":2},"b":{"x":1},"c":{"x":1,"y":2}}})"), ".points[b].y was not found");
        CHECK_THROWS(ReadFromString<PointMaps>(R"({"points":{"a":{"x":1,"y":2},"b":1}})"), ".points[b] was an unexpected type (int) not an object");
        CHECK_THROWS(
            ReadFromString<PointMaps>(R"({"points":{},"nested":{"a":{},"b":{"c":1,"d":false}}})"),
            ".nested[b][d] was an unexpected type (false), type expected was: int"
        );
    }

    TEST("exceptions have accurate array indices for the first element") {
        CHECK_THROWS(ReadFromString<PointVectors>(R"({"points":[{"x":1}]})"), ".points[0].y was not found");
        CHECK_THROWS(
            ReadFromString<PointVectors>(R"({"points":[],"nested":[[""]]})"), ".nested[0][0] was an unexpected type (string), type expected was: int"
        );
    }

    TEST("exceptions have accurate array indices for later elements") {
        CHECK_THROWS(ReadFromString<PointVectors>(R"({"points":[{"x":1,"y":2},{"x":1,"y":2},{"x":1}]})"), ".points[2].y was not found");
        CHECK_THROWS(
            ReadFromString<PointVectors>(R"({"points":[],"nested":[[1],[1,2,""]]})"),
            ".nested[1][2] was an unexpected type (string), type expected was: int"
        );
    }
#pragma endregion

#pragma region extra fields
    DECLARE_JSON_STRUCT(KeepsExtra) {
        KEEP_EXTRA_FIELDS;
        VALUE(int, a);
        VALUE_OPTIONAL(int, optional);
        VALUE_DEFAULT(int, defaulted, 1);
    };
    DECLARE_JSON_STRUCT(KeepsExtraChild) {
        KEEP_EXTRA_FIELDS;
        VALUE(KeepsExtra, keeps);
        VALUE(Point, drops);
    };

    TEST("extra fields are dropped without KEEP_EXTRA_FIELDS") {
        auto value = ReadFromString<Point>(R"({"x":1,"y":2,"z":3})");
        CHECK(!value.extraFields);
        CHECK_WRITES(value, R"({"x":1,"y":2})");
    }

    TEST("extra fields are kept with KEEP_EXTRA_FIELDS") {
        auto json = R"({"a":1,"optional":2,"defaulted":3,"b":null,"c":[1,"2",{}],"d":{"a":5}})";
        auto value = ReadFromString<KeepsExtra>(json);
        CHECK_WRITES(value, json);
        value.a = 10;
        CHECK_WRITES(value, R"({"a":10,"optional":2,"defaulted":3,"b":null,"c":[1,"2",{}],"d":{"a":5}})");
        // copies are independent and include the extra fields
        auto copy = value;
        value = ReadFromString<KeepsExtra>(R"({"a":1})");
        CHECK_WRITES(copy, R"({"a":10,"optional":2,"defaulted":3,"b":null,"c":[1,"2",{}],"d":{"a":5}})");
        // nothing needs to have been parsed
        KeepsExtra unparsed;
        unparsed.a = 1;
        CHECK_WRITES(unparsed, R"({"a":1,"defaulted":1})");
    }

    TEST("extra fields are kept or dropped separately in nested structs") {
        auto value = ReadFromString<KeepsExtraChild>(R"({"keeps":{"a":1,"defaulted":2,"extra":3},"drops":{"x":4,"y":5,"extra":6},"extra":7})");
        CHECK_WRITES(value, R"({"keeps":{"a":1,"defaulted":2,"extra":3},"drops":{"x":4,"y":5},"extra":7})");
    }

    TEST("extra fields don't include absorbed values") {
        CHECK_WRITES(ReadFromString<KeepsExtra>(R"({"a":1,"defaulted":"wrong"})"), R"({"a":1,"defaulted":1})");
        auto value = ReadFromString<KeepsExtra>(R"({"a":1,"optional":"wrong","defaulted":1})");
        value.optional = 2;
        CHECK_WRITES(value, R"({"a":1,"optional":2,"defaulted":1})");
    }
#pragma endregion

#pragma region clearing and removal
    DECLARE_JSON_STRUCT(Clearable) {
        KEEP_EXTRA_FIELDS;
        VALUE_OPTIONAL(int, optional);
        VALUE_OPTIONAL(Point, optionalPoint);
        VALUE_DEFAULT(int, defaulted, 1);
        VECTOR(int, vector);
        VECTOR(bool, bools);
        VECTOR_OPTIONAL(int, optionalVector);
        VECTOR_DEFAULT(int, defaultVector, std::vector({1}));
        MAP(int, map);
        MAP_OPTIONAL(int, optionalMap);
        MAP_DEFAULT(int, defaultMap, {});
    };
    DECLARE_JSON_STRUCT(ClearableParent) {
        VALUE(Clearable, value);
        VALUE_OPTIONAL(Clearable, optional);
        VALUE_DEFAULT(Clearable, defaulted, {});
        VECTOR(Clearable, vector);
        MAP(Clearable, map);
    };
    static std::string const fullClearable =
        R"({"optional":5,"optionalPoint":{"x":5,"y":5},"defaulted":5,"vector":[5,5],"bools":[true,true],"optionalVector":[5,5],"defaultVector":[5,5],"map":{"old":5},"optionalMap":{"old":5},"defaultMap":{"old":5},"old":5})";

    TEST("all data in a struct gets cleared") {
        auto value = ReadFromString<Clearable>(fullClearable);
        CHECK_WRITES(value, fullClearable);
        ReadFromString(R"({"vector":[],"bools":[],"map":{}})", value);
        CHECK_WRITES(value, R"({"defaulted":1,"vector":[],"bools":[],"defaultVector":[1],"map":{},"defaultMap":{}})");
    }

    TEST("all data in maps/vectors/optionals gets cleared") {
        auto value = ReadFromString<Clearable>(fullClearable);
        auto json =
            R"({"optional":6,"optionalPoint":{"x":6,"y":6},"defaulted":6,"vector":[6],"bools":[false],"optionalVector":[6],"defaultVector":[6],"map":{"new":6},"optionalMap":{"new":6},"defaultMap":{"new":6},"new":6})";
        ReadFromString(json, value);
        CHECK_WRITES(value, json);
    }

    TEST("all data in nested structs gets cleared") {
        auto const& full = fullClearable;
        auto value = ReadFromString<ClearableParent>(
            R"({"value":)" + full + R"(,"optional":)" + full + R"(,"defaulted":)" + full + R"(,"vector":[)" + full + "," + full +
            R"(],"map":{"old":)" + full + "}}"
        );
        std::string empty = R"({"defaulted":1,"vector":[],"bools":[],"defaultVector":[1],"map":{},"defaultMap":{}})";
        std::string json = R"({"value":)" + empty + R"(,"optional":)" + empty + R"(,"defaulted":)" + empty + R"(,"vector":[)" + empty +
                           R"(],"map":{"new":)" + empty + "}}";
        ReadFromString(json, value);
        CHECK_WRITES(value, json);
    }

    DECLARE_JSON_STRUCT(AllContainers) {
        KEEP_EXTRA_FIELDS;
        VECTOR(int, vector);
        VECTOR(Point, points);
        VECTOR_OPTIONAL(int, optionalVector);
        VECTOR_DEFAULT(int, defaultVector, {});
        MAP(int, map);
        MAP(std::vector<int>, nested);
        MAP_OPTIONAL(int, optionalMap);
        MAP_DEFAULT(int, defaultMap, {});
        NAMED_VECTOR(int, options, NAME_OPTS("option1", "option2"));
    };

    TEST("json members are removed when parsed into maps/vectors") {
        rapidjson::Document document;
        auto value = ReadFromDocument<AllContainers>(
            document,
            R"({"vector":[1],"points":[{"x":1,"y":2}],"optionalVector":[1],"defaultVector":[1],"map":{"a":1},"nested":{"a":[1]},"optionalMap":{"a":1},"defaultMap":{"a":1},"option2":[1],"extra":[1]})"
        );
        CHECK_EQ(ToString(document), R"({"extra":[1]})");
        CHECK(value.extraFields && ToString(*value.extraFields.document) == R"({"extra":[1]})");
        CHECK(value.vector == std::vector{1});
        CHECK(value.options == std::vector{1});

        // also when errors are absorbed
        ReadFromDocument<AllContainers>(
            document,
            R"({"vector":[],"points":[],"optionalVector":[1,""],"defaultVector":1,"map":{},"nested":{},"optionalMap":{"a":""},"defaultMap":{"a":""},"option1":[]})"
        );
        CHECK_EQ(ToString(document), "{}");
    }

    DECLARE_JSON_STRUCT(SelfSelfMap) {
        NAMED_VALUE(SelfMap, inner, SELF_OBJECT_NAME);
    };
    DECLARE_JSON_STRUCT(SelfMapDerived, SelfMap){};
    DECLARE_JSON_STRUCT(SelfKeepsExtra) {
        NAMED_VALUE(KeepsExtra, inner, SELF_OBJECT_NAME);
    };

    TEST("json members are removed when parsed with SELF_OBJECT_NAME") {
        rapidjson::Document document;
        CHECK(ReadFromDocument<SelfMap>(document, R"({"a":1,"b":2})").map == StringKeyedMap<int>{{"a", 1}, {"b", 2}});
        CHECK_EQ(ToString(document), "{}");
        // Not necessary for arrays
    }

    TEST("json members are removed when parsed with SELF_OBJECT_NAME at different levels") {
        rapidjson::Document document;
        auto json = R"({"a":1,"b":2})";
        auto nested = ReadFromDocument<SelfSelfMap>(document, json);
        CHECK(nested.inner.map == StringKeyedMap<int>{{"a", 1}, {"b", 2}});
        CHECK_EQ(ToString(document), "{}");
        CHECK_WRITES(nested, json);

        auto derived = ReadFromDocument<SelfMapDerived>(document, json);
        CHECK(derived.map == StringKeyedMap<int>{{"a", 1}, {"b", 2}});
        CHECK_EQ(ToString(document), "{}");
        CHECK_WRITES(derived, json);

        // only what is parsed by the inner struct
        json = R"({"a":1,"defaulted":2,"extra":3})";
        auto keeps = ReadFromDocument<SelfKeepsExtra>(document, json);
        CHECK_EQ(ToString(document), R"({"extra":3})");
        CHECK_WRITES(keeps, json);
    }
#pragma endregion

#pragma region equality
    DECLARE_JSON_STRUCT(Comparable) {
        VALUE_DEFAULT(int, i, 1);
        VALUE_DEFAULT(std::string, s, "s");
        VALUE_OPTIONAL(int, optional);
        VECTOR_DEFAULT(int, vector, std::vector({1, 2}));
        MAP_DEFAULT(int, map, StringKeyedMap<int>({{"a", 1}}));
        VALUE_DEFAULT(ConvertingConstructor, child, {});
    };

    TEST("default equality operator works") {
        Comparable const base;
        CHECK(base == base);
        CHECK(base == Comparable());
        CHECK(!(base != Comparable()));

        auto differs = [&base](auto const& change) {
            Comparable changed;
            change(changed);
            return changed != base && !(changed == base) && base != changed && changed == Comparable(changed);
        };
        CHECK(differs([](auto& value) { value.i = 2; }));
        CHECK(differs([](auto& value) { value.s = "other"; }));
        CHECK(differs([](auto& value) { value.optional = 1; }));
        CHECK(differs([](auto& value) { value.vector = {2, 1}; }));
        CHECK(differs([](auto& value) { value.vector.pop_back(); }));
        CHECK(differs([](auto& value) { value.map["a"] = 2; }));
        CHECK(differs([](auto& value) { value.map["b"] = 1; }));
        CHECK(differs([](auto& value) { value.child.x = 1; }));
    }
#pragma endregion

#pragma region inheritance
    DECLARE_JSON_STRUCT(Base) {
        VALUE(int, base);
        VALUE_DEFAULT(int, baseDefault, 1);
    };
    DECLARE_JSON_STRUCT(Derived, Base) {
        VALUE(int, derived);
        VALUE_DEFAULT(int, fromBase, self->base);
    };
    DECLARE_JSON_STRUCT(DerivedTwice, Derived) {
        VALUE(int, last);
    };
    DECLARE_JSON_STRUCT(DerivedParent) {
        VECTOR(Derived, values);
    };

    TEST("inheritance works") {
        auto json = R"({"base":1,"baseDefault":2,"derived":3,"fromBase":4,"last":5})";
        auto value = ReadFromString<DerivedTwice>(json);
        CHECK_EQ(value.base, 1);
        CHECK_EQ(value.baseDefault, 2);
        CHECK_EQ(value.derived, 3);
        CHECK_EQ(value.fromBase, 4);
        CHECK_EQ(value.last, 5);
        CHECK_WRITES(value, json);
        CHECK_WRITES(static_cast<Base&>(value), R"({"base":1,"baseDefault":2})");

        CHECK_WRITES(ReadFromString<Derived>(R"({"base":5,"derived":6})"), R"({"base":5,"baseDefault":1,"derived":6,"fromBase":5})");
        CHECK_THROWS(ReadFromString<DerivedParent>(R"({"values":[{"derived":1}]})"), ".values[0].base was not found");

        auto other = value;
        CHECK(value == other);
        other.base = 0;
        CHECK(value != other);
    }

    struct NotJson {
        int notJson = 5;
    };
    DECLARE_JSON_STRUCT(MultipleDerived, Base, NotJson, Point) {
        VALUE(int, derived);
    };

    TEST("multiple inheritance works") {
        auto json = R"({"base":1,"baseDefault":2,"x":3,"y":4,"derived":5})";
        auto value = ReadFromString<MultipleDerived>(json);
        CHECK_EQ(value.base, 1);
        CHECK_EQ(value.x, 3);
        CHECK_EQ(value.y, 4);
        CHECK_EQ(value.derived, 5);
        CHECK_EQ(value.notJson, 5);
        CHECK_WRITES(value, json);
        CHECK_THROWS(ReadFromString<MultipleDerived>(R"({"base":1,"x":3,"derived":5})"), ".y was not found");
    }

    // DECLARE_JSON_STRUCT can't inherit virtually itself, so go through another struct
    struct VirtualBase : virtual Base {};
    DECLARE_JSON_STRUCT(VirtualLeft, VirtualBase) {
        VALUE(int, left);
    };
    DECLARE_JSON_STRUCT(VirtualRight, VirtualBase) {
        VALUE(int, right);
    };
    DECLARE_JSON_STRUCT(Diamond, VirtualLeft, VirtualRight) {
        VALUE(int, bottom);
    };

    TEST("virtual inheritance works") {
        auto json = R"({"base":1,"baseDefault":2,"left":3})";
        auto value = ReadFromString<VirtualLeft>(json);
        CHECK_EQ(value.base, 1);
        CHECK_EQ(value.left, 3);
        CHECK_WRITES(value, json);
    }

    TEST("virtual inheritance deserializes a shared base once") {
        auto value = ReadFromString<Diamond>(R"({"base":1,"baseDefault":2,"left":3,"right":4,"bottom":5})");
        CHECK_EQ(value.base, 1);
        CHECK_EQ(value.baseDefault, 2);
        CHECK_EQ(value.left, 3);
        CHECK_EQ(value.right, 4);
        CHECK_EQ(value.bottom, 5);
    }

    TEST("virtual inheritance serializes a shared base once") {
        Diamond value;
        value.base = 1;
        value.baseDefault = 2;
        value.left = 3;
        value.right = 4;
        value.bottom = 5;
        CHECK_WRITES(value, R"({"base":1,"baseDefault":2,"left":3,"right":4,"bottom":5})");
    }
#pragma endregion

#pragma region struct contents
    DECLARE_JSON_STRUCT(Outer) {
        DECLARE_JSON_STRUCT(Inner) {
            DECLARE_JSON_STRUCT(Innermost) {
                VALUE(int, a);
            };
            VALUE(Innermost, innermost);
            VALUE_DEFAULT(int, b, 2);
        };
        VALUE(Inner, inner);
        VECTOR(Inner::Innermost, vector);
        VALUE_OPTIONAL(Inner, optional);
    };

    TEST("nested structs work") {
        auto json = R"({"inner":{"innermost":{"a":1},"b":3},"vector":[{"a":4}],"optional":{"innermost":{"a":5},"b":6}})";
        auto value = ReadFromString<Outer>(json);
        CHECK_EQ(value.inner.innermost.a, 1);
        CHECK_EQ(value.inner.b, 3);
        CHECK(value.vector.size() == 1 && value.vector[0].a == 4);
        CHECK(value.optional && value.optional->innermost.a == 5);
        CHECK_WRITES(value, json);
        CHECK_WRITES(ReadFromString<Outer::Inner>(R"({"innermost":{"a":1}})"), R"({"innermost":{"a":1},"b":2})");
        CHECK_THROWS(ReadFromString<Outer>(R"({"inner":{"innermost":{}}})"), ".inner.innermost.a was not found");
    }

    static std::vector<std::string> actionLog;

    DECLARE_JSON_STRUCT(AccessLevels) {
       private:
        VALUE(int, privateValue);
        VALUE_DEFAULT(int, privateDefault, 1);
        VECTOR(int, privateVector);
        SERIALIZE_FUNCTION(privateSerialize) {
            actionLog.emplace_back("private serialize");
        }
        DESERIALIZE_FUNCTION(privateDeserialize) {
            actionLog.emplace_back("private deserialize");
        }

       protected:
        VALUE(int, protectedValue);
        SERIALIZE_FUNCTION(protectedSerialize) {
            actionLog.emplace_back("protected serialize");
        }
        DESERIALIZE_FUNCTION(protectedDeserialize) {
            actionLog.emplace_back("protected deserialize");
        }

       public:
        VALUE(int, publicValue);
        SERIALIZE_FUNCTION(publicSerialize) {
            actionLog.emplace_back("public serialize");
        }
        DESERIALIZE_FUNCTION(publicDeserialize) {
            actionLog.emplace_back("public deserialize");
        }

        std::vector<int> GetHidden() const {
            return {privateValue, protectedValue};
        }
    };
    DECLARE_JSON_STRUCT(AccessLevelsDerived, AccessLevels) {
        VALUE_DEFAULT(int, fromProtected, self->protectedValue);
    };

    template <class T>
    concept CanAccessPrivate = requires(T value) { value.privateValue; };
    template <class T>
    concept CanAccessPrivateDefault = requires(T value) { value.privateDefault; };
    template <class T>
    concept CanAccessProtected = requires(T value) { value.protectedValue; };
    template <class T>
    concept CanAccessPublic = requires(T value) { value.publicValue; };

    TEST("public/private/protected works") {
        auto json = R"({"privateValue":1,"privateDefault":2,"privateVector":[3],"protectedValue":4,"publicValue":5})";
        auto value = ReadFromString<AccessLevels>(json);
        CHECK(value.GetHidden() == std::vector{1, 4});
        CHECK_EQ(value.publicValue, 5);
        CHECK_WRITES(value, json);
        CHECK_EQ(ReadFromString<AccessLevelsDerived>(json).fromProtected, 4);

        // the macros don't change the access of the fields
        CHECK(!CanAccessPrivate<AccessLevels>);
        CHECK(!CanAccessPrivateDefault<AccessLevels>);
        CHECK(!CanAccessProtected<AccessLevels>);
        CHECK(CanAccessPublic<AccessLevels>);
    }

    TEST("public/private/protected actions work") {
        actionLog.clear();
        auto value = ReadFromString<AccessLevels>(R"({"privateValue":1,"privateVector":[],"protectedValue":2,"publicValue":3})");
        CHECK(actionLog == std::vector<std::string>{"private deserialize", "protected deserialize", "public deserialize"});
        actionLog.clear();
        WriteToString(value);
        CHECK(actionLog == std::vector<std::string>{"private serialize", "protected serialize", "public serialize"});
    }

    DECLARE_JSON_STRUCT(Actions) {
        DESERIALIZE_FUNCTION(deserializeFirst) {
            actionLog.emplace_back("first " + std::to_string(first) + " " + std::to_string(second) + " " + ToString(jsonValue));
        }
        SERIALIZE_FUNCTION(serializeFirst) {
            actionLog.emplace_back("first " + ToString(jsonObject));
        }
        VALUE(int, first) = 0;
        DESERIALIZE_FUNCTION(deserializeMiddle) {
            actionLog.emplace_back("middle " + std::to_string(first) + " " + std::to_string(second) + " " + ToString(jsonValue));
        }
        SERIALIZE_FUNCTION(serializeMiddle) {
            actionLog.emplace_back("middle " + ToString(jsonObject));
        }
        VALUE(int, second) = 0;
        DESERIALIZE_FUNCTION(deserializeLast) {
            actionLog.emplace_back("last " + std::to_string(first) + " " + std::to_string(second) + " " + ToString(jsonValue));
        }
        SERIALIZE_FUNCTION(serializeLast) {
            actionLog.emplace_back("last " + ToString(jsonObject));
        }
    };

    TEST("actions are called and in the correct order") {
        actionLog.clear();
        auto value = ReadFromString<Actions>(R"({"first":1,"second":2})");
        // each only sees the fields before it as parsed, and the ones after it in the json
        CHECK_EQ(actionLog.size(), 3);
        CHECK(actionLog == std::vector<std::string>{R"(first 0 0 {"first":1,"second":2})", R"(middle 1 0 {"second":2})", "last 1 2 {}"});
        actionLog.clear();
        WriteToString(value);
        CHECK(actionLog == std::vector<std::string>{"first {}", R"(middle {"first":1})", R"(last {"first":1,"second":2})"});
    }

    DECLARE_JSON_STRUCT(ModifyingActions) {
        std::string custom;
        DESERIALIZE_FUNCTION(deserializeCustom) {
            if (!jsonValue.HasMember("custom"))
                throw JSONException(".custom is required");
            custom = jsonValue["custom"].GetString();
        }
        SERIALIZE_FUNCTION(serializeCustom) {
            jsonObject.AddMember("custom", rapidjson::Value(custom, allocator), allocator);
        }
    };
    DECLARE_JSON_STRUCT(ModifyingActionsParent) {
        VALUE(ModifyingActions, child);
    };

    TEST("actions can use the json value and object") {
        auto json = R"({"child":{"custom":"text"}})";
        auto value = ReadFromString<ModifyingActionsParent>(json);
        CHECK_EQ(value.child.custom, "text");
        CHECK_WRITES(value, json);
        CHECK_THROWS(ReadFromString<ModifyingActionsParent>(R"({"child":{}})"), ".child.custom is required");
    }

#define LOGGING_ACTIONS(name) \
    SERIALIZE_FUNCTION(name##Serialize) { \
        actionLog.emplace_back(#name); \
    } \
    DESERIALIZE_FUNCTION(name##Deserialize) { \
        actionLog.emplace_back(#name); \
    }

    DECLARE_JSON_STRUCT(LoggingBase1) {
        LOGGING_ACTIONS(base1);
    };
    DECLARE_JSON_STRUCT(LoggingBase2) {
        LOGGING_ACTIONS(base2);
    };
    DECLARE_JSON_STRUCT(LoggingDerived, LoggingBase1) {
        LOGGING_ACTIONS(derived);
    };
    DECLARE_JSON_STRUCT(LoggingMultiple, LoggingBase1, LoggingBase2) {
        LOGGING_ACTIONS(derived);
    };

    TEST("actions of a base are called before those of the derived struct") {
        std::vector<std::string> expected = {"base1", "derived"};
        actionLog.clear();
        auto value = ReadFromString<LoggingDerived>("{}");
        CHECK(actionLog == expected);
        actionLog.clear();
        WriteToString(value);
        CHECK(actionLog == expected);
    }

    TEST("actions of multiple bases are called in declaration order") {
        std::vector<std::string> expected = {"base1", "base2", "derived"};
        actionLog.clear();
        auto value = ReadFromString<LoggingMultiple>("{}");
        CHECK(actionLog == expected);
        actionLog.clear();
        WriteToString(value);
        CHECK(actionLog == expected);
    }

    struct VirtualLoggingBase : virtual LoggingBase1 {};
    DECLARE_JSON_STRUCT(LoggingLeft, VirtualLoggingBase) {
        LOGGING_ACTIONS(left);
    };
    DECLARE_JSON_STRUCT(LoggingRight, VirtualLoggingBase) {
        LOGGING_ACTIONS(right);
    };
    DECLARE_JSON_STRUCT(LoggingDiamond, LoggingBase2, LoggingLeft, LoggingRight) {
        LOGGING_ACTIONS(derived);
    };
    DECLARE_JSON_STRUCT(LoggingDiamondDerived, LoggingDiamond){};

    TEST("actions of a shared virtual base are called once, before those of any struct derived from it") {
        std::vector<std::string> expected = {"base2", "base1", "left", "right", "derived"};
        actionLog.clear();
        auto value = ReadFromString<LoggingDiamondDerived>("{}");
        CHECK(actionLog == expected);
        actionLog.clear();
        WriteToString(value);
        CHECK(actionLog == expected);
    }

    DECLARE_JSON_STRUCT(NonJsonFields) {
        int before = 1;
        VALUE(int, json);
        std::vector<int> between = {2, 3};
        VALUE_DEFAULT(int, defaulted, 4);
        std::string after = "5";
        static inline int shared = 6;
        int Sum() const {
            return before + json;
        }
    };

    TEST("non json fields work") {
        NonJsonFields value;
        value.before = 10;
        ReadFromString(R"({"before":-1,"json":7,"between":-1,"after":-1,"shared":-1})", value);
        CHECK_EQ(value.before, 10);
        CHECK_EQ(value.json, 7);
        CHECK(value.between == std::vector{2, 3});
        CHECK_EQ(value.after, "5");
        CHECK_EQ(NonJsonFields::shared, 6);
        CHECK_EQ(value.Sum(), 17);
        CHECK_WRITES(value, R"({"json":7,"defaulted":4})");
    }
#pragma endregion

#pragma region TypeOptions
    using IntOrBool = TypeOptions<int, bool>;
    using AnyOption = TypeOptions<int, std::string, bool, Point, std::vector<int>, StringKeyedMap<std::string>>;

    DECLARE_JSON_STRUCT(HasTypeOptions) {
        VALUE(IntOrBool, value);
        VALUE_OPTIONAL(IntOrBool, optional);
        VALUE_DEFAULT(IntOrBool, defaulted, 5);
        VECTOR_DEFAULT(IntOrBool, vector, {});
    };

    TEST("TypeOptions fails if no types match") {
        CHECK_THROWS(ReadFromString<IntOrBool>("\"\""), " was an unexpected type (string), type expected was: TypeOptions<int, bool>");
        CHECK_THROWS(
            ReadFromString<HasTypeOptions>(R"({"value":[]})"), ".value was an unexpected type (array), type expected was: TypeOptions<int, bool>"
        );
        // structs and containers need to match entirely
        auto expected = "), type expected was: " + CppTypeName(AnyOption());
        CHECK_THROWS(ReadFromString<AnyOption>("null"), " was an unexpected type (null" + expected);
        CHECK_THROWS(ReadFromString<AnyOption>("1.5"), " was an unexpected type (float" + expected);
        CHECK_THROWS(ReadFromString<AnyOption>(R"({"x":1,"y":"2"})"), " was an unexpected type (object" + expected);
        CHECK_THROWS(ReadFromString<AnyOption>(R"([1,"2"])"), " was an unexpected type (array" + expected);

        auto value = ReadFromString<HasTypeOptions>(R"({"value":1,"optional":"","defaulted":"","vector":[1,""]})");
        CHECK_WRITES(value, R"({"value":1,"defaulted":5,"vector":[]})");
    }

    TEST("TypeOptions can match any of its types") {
        auto value = ReadFromString<AnyOption>("1");
        CHECK(value.Is<int>());
        CHECK(!value.Is<std::string>());
        CHECK(!value.Is<bool>());
        CHECK(!value.Is<Point>());
        CHECK(value.GetValue<int>() == 1);
        CHECK(!value.GetValue<std::string>());

        value = ReadFromString<AnyOption>("\"text\"");
        CHECK(value.Is<std::string>());
        CHECK(!value.Is<int>());
        CHECK(value.GetValue<std::string>() == "text");

        CHECK(ReadFromString<AnyOption>("false").GetValue<bool>() == false);

        value = ReadFromString<AnyOption>(R"({"x":1,"y":2})");
        CHECK(value.Is<Point>());
        CHECK(!value.Is<StringKeyedMap<std::string>>());
        auto point = value.GetValue<Point>();
        CHECK(point && point->x == 1 && point->y == 2);

        value = ReadFromString<AnyOption>("[1,2]");
        CHECK(value.Is<std::vector<int>>());
        CHECK(value.GetValue<std::vector<int>>() == std::vector{1, 2});

        value = ReadFromString<AnyOption>(R"({"a":"b"})");
        CHECK(!value.Is<Point>());
        CHECK(value.GetValue<StringKeyedMap<std::string>>() == StringKeyedMap<std::string>{{"a", "b"}});
    }

    TEST("TypeOptions can be set to its types") {
        AnyOption value;
        CHECK(value.GetValue<int>() == 0);
        value = std::string("text");
        CHECK_WRITES(value, "\"text\"");
        value = std::vector{1, 2};
        CHECK_WRITES(value, "[1,2]");
        value = ReadFromString<Point>(R"({"x":1,"y":2})");
        CHECK_WRITES(value, R"({"x":1,"y":2})");
        value.SetValue(3);
        CHECK_WRITES(value, "3");

        CHECK(value == AnyOption(3));
        CHECK(value != AnyOption(4));
        auto copy = value;
        value = 4;
        CHECK(copy.GetValue<int>() == 3);
    }

    TEST("TypeOptions keeps the type it is set to when an earlier type is convertible") {
        IntOrBool intOrBool = true;
        CHECK(intOrBool.Is<bool>());
        CHECK_WRITES(intOrBool, "true");
        TypeOptions<int, double> intOrDouble = 1.5;
        CHECK_WRITES(intOrDouble, "1.5");
    }

    TEST("TypeOptions serializes everything it parses") {
        for (auto json : {"0", "-5", "\"\"", "\"text\"", "true", "false", "[]", "[1,2,3]", "{}", R"({"a":"b","c":"d"})", R"({"x":1,"y":2})"})
            CHECK_WRITES(ReadFromString<AnyOption>(json), json);
        // including anything the matching type doesn't use
        auto json = R"({"x":1,"y":2,"z":[null]})";
        CHECK_WRITES(ReadFromString<AnyOption>(json), json);
        json = R"({"value":true,"optional":1,"defaulted":false,"vector":[1,true,2]})";
        CHECK_WRITES(ReadFromString<HasTypeOptions>(json), json);
    }
#pragma endregion

#pragma region UnparsedJSON
    static auto anyJson = {
        "null", "true", "0", "-1.5", "18446744073709551615", "\"\"", "\"text\"", "[]", R"([1,"2",[null],{"a":{}}])", "{}", R"({"a":1,"b":[{"c":null}]})"
    };

    DECLARE_JSON_STRUCT(HasUnparsed) {
        VALUE(UnparsedJSON, value);
        VALUE_OPTIONAL(UnparsedJSON, optional);
        VECTOR_DEFAULT(UnparsedJSON, vector, {});
    };

    TEST("UnparsedJSON can parse anything and serializes everything it parses") {
        for (std::string json : anyJson) {
            CHECK_WRITES(ReadFromString<UnparsedJSON>(json), json);
            auto parent = R"({"value":)" + json + R"(,"optional":)" + json + R"(,"vector":[)" + json + "," + json + "]}";
            CHECK_WRITES(ReadFromString<HasUnparsed>(parent), parent);
        }
        CHECK_THROWS(ReadFromString<HasUnparsed>("{}"), ".value was not found");
    }

    TEST("UnparsedJSON can be parsed into structs") {
        auto value = ReadFromString<HasUnparsed>(R"({"value":{"x":1,"y":2}})");
        // more than once
        for (int i = 0; i < 2; i++) {
            auto point = value.value.Parse<Point>();
            CHECK_EQ(point.x, 1);
            CHECK_EQ(point.y, 2);
        }
        CHECK_WRITES(value, R"({"value":{"x":1,"y":2},"vector":[]})");
    }

    template <class T>
    void CheckUnparsedSet(T const& value) {
        auto expected = WriteToString(value);
        CHECK_WRITES(UnparsedJSON(value), expected);
        UnparsedJSON unparsed;
        unparsed.Set(value);
        CHECK_WRITES(unparsed, expected);
        CHECK(unparsed.Parse<T>() == value);
        // replaces what was there before
        unparsed = ReadFromString<Point>(R"({"x":1,"y":2})");
        unparsed = value;
        CHECK_WRITES(unparsed, expected);
        unparsed = T(value);
        CHECK_WRITES(unparsed, expected);
    }

    TEST("UnparsedJSON can be set to any json struct and serializes the same as it") {
        CheckUnparsedSet(ReadFromString<Point>(R"({"x":3,"y":4})"));
        CheckUnparsedSet(Defaults());
        CheckUnparsedSet(ReadFromString<Clearable>(fullClearable));
        CheckUnparsedSet(ReadFromString<DerivedTwice>(R"({"base":1,"derived":2,"last":3})"));
        CheckUnparsedSet(ReadFromString<SelfMap>(R"({"a":1})"));
        CheckUnparsedSet(ReadFromString<AnyOption>("[1,2]"));
        CheckUnparsedSet(ReadFromString<UnparsedJSON>("[1,2]"));
    }

    TEST("UnparsedJSON throws a correct exception if parse fails") {
        CHECK_THROWS(UnparsedJSON().Parse<Point>(), "UnparsedJSON<(anonymous namespace)::Point> was null");
        CHECK_THROWS(ReadFromString<UnparsedJSON>(R"({"x":1})").Parse<Point>(), "UnparsedJSON<(anonymous namespace)::Point>.y was not found");
        CHECK_THROWS(
            ReadFromString<UnparsedJSON>(R"({"line":{"start":{"x":""}}})").Parse<Drawing>(),
            "UnparsedJSON<(anonymous namespace)::Drawing>.line.start.x was an unexpected type (string), type expected was: int"
        );
        CHECK_THROWS(
            ReadFromString<UnparsedJSON>("[]").Parse<Point>(),
            "UnparsedJSON<(anonymous namespace)::Point> was an unexpected type (array) not an object"
        );
    }

    TEST("UnparsedJSON GetValue/FromValue works") {
        for (auto json : anyJson) {
            rapidjson::Document document;
            document.Parse(json);
            auto value = UnparsedJSON::FromValue(document);
            CHECK(value.GetValue() == document);
            CHECK(value == ReadFromString<UnparsedJSON>(json));
            CHECK_WRITES(value, json);
        }

        CHECK(UnparsedJSON().GetValue().IsNull());

        // both are copies
        rapidjson::Document document;
        document.Parse(R"({"x":1,"y":2})");
        auto value = UnparsedJSON::FromValue(document);
        document["x"] = 5;
        CHECK_EQ(value.Parse<Point>().x, 1);
        auto json = value.GetValue();
        json["x"] = 5;
        CHECK_EQ(value.Parse<Point>().x, 1);
    }
#pragma endregion

#pragma region compilation
    // Some things can only be tested by compiling them separately, which is done with the files in src/compile.
    // This expects g++ to be on the path, and these tests to be run from the same directory they were compiled in.

    struct CommandResult {
        bool success;
        std::string output;
    };

    CommandResult RunCommand(std::string command) {
        static std::atomic_int commands = 0;
        auto outputPath =
            std::filesystem::temp_directory_path() / ("rjmtest-" + std::to_string(getpid()) + "-" + std::to_string(commands++) + ".txt");
        command += " > \"" + outputPath.string() + "\" 2>&1";
#ifdef _WIN32
        command = "\"" + command + "\"";  // cmd removes the outermost quotes
#endif
        std::cout << std::flush;
        bool success = std::system(command.c_str()) == 0;
        std::stringstream output;
        output << std::ifstream(outputPath).rdbuf();
        std::filesystem::remove(outputPath);
        return {success, output.str()};
    }

    CommandResult Compile(std::string const& file, std::string const& options) {
        auto root = std::filesystem::path(__FILE__).parent_path() / "..";
        auto path = [&root](std::string const& relative) {
            return "\"" + (root / relative).lexically_normal().generic_string() + "\"";
        };
        return RunCommand("g++ -std=c++23 -I" + path("include") + " -I" + path("shared") + " " + path("src/compile/" + file) + " " + options);
    }

    // only the errors themselves, if there are any, since the full output for templates is very long
    std::string GetErrors(std::string const& output) {
        std::stringstream lines(output);
        std::string errors;
        for (std::string line; std::getline(lines, line);) {
            if (line.find("error: ") != std::string::npos)
                errors += "        " + line + "\n";
        }
        return errors.empty() ? output : errors;
    }

    // check that defining each of the cases in invalid.cpp causes specific errors
    void CheckInvalid(std::vector<std::string> const& cases, std::vector<std::string> const& expectedErrors) {
        std::vector<std::future<CommandResult>> results;
        for (auto& define : cases)
            results.emplace_back(std::async(std::launch::async, Compile, "invalid.cpp", "-fsyntax-only -D" + define));
        for (size_t i = 0; i < cases.size(); i++) {
            auto result = results[i].get();
            for (auto& expected : expectedErrors) {
                if (result.success)
                    testing::Fail("src/compile/invalid.cpp", 0, cases[i] + " compiled, but should have failed with: " + expected);
                else if (result.output.find(expected) == std::string::npos)
                    testing::Fail("src/compile/invalid.cpp", 0, cases[i] + " should have failed with: " + expected + "\n" + GetErrors(result.output));
            }
        }
    }

    TEST("valid types compile") {
        // makes sure that the tests below only fail to compile because of what they define
        auto result = Compile("invalid.cpp", "-fsyntax-only");
        if (!result.success)
            testing::Fail("src/compile/invalid.cpp", 0, "failed to compile (is g++ on the path?)\n" + GetErrors(result.output));
    }

    TEST("TypeOptions fails with duplicate types") {
        CheckInvalid({"DUPLICATE_TYPES", "DUPLICATE_TYPES_SEPARATED"}, {"All template arguments of TypeOptions must be unique"});
    }

    TEST("TypeOptions fails with duplicate bools") {
        CheckInvalid({"DUPLICATE_BOOLS"}, {"All template arguments of TypeOptions must be unique"});
    }

    TEST("unsupported types fail to compile") {
        CheckInvalid({"UNSUPPORTED_TYPE"}, {"Invalid type passed to DeserializeValue", "Invalid type passed to SerializeValue"});
    }

    TEST("non virtual inheritance from the same struct multiple times fails") {
        CheckInvalid({"DUPLICATE_BASE"}, {"A json struct can only be inherited from multiple times with virtual inheritance"});
    }

    TEST("SELF_OBJECT_NAME fails with other fields") {
        CheckInvalid(
            {"SELF_BEFORE_FIELD",
             "SELF_AFTER_FIELD",
             "SELF_TWICE",
             "SELF_PRIVATE",
             "SELF_INHERITS_FIELD",
             "SELF_INHERITED",
             "SELF_INHERITED_TWICE",
             "SELF_MULTIPLE_BASES"},
            {"A SELF_OBJECT_NAME field must be the only field in its struct"}
        );
        CheckInvalid({"SELF_KEEP_EXTRA_FIELDS"}, {"KEEP_EXTRA_FIELDS cannot be used in a struct with a SELF_OBJECT_NAME field"});
    }
#pragma endregion
}

int main() {
    return testing::RunTests();
}
