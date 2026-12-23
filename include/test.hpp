#pragma once

// A minimal test framework: every TEST runs even if earlier ones fail, and every failed CHECK is reported.

#include <csignal>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace testing {
    // deliberately not a JSONException, so that the library can't absorb it
    struct AssertionError : std::logic_error {
        using std::logic_error::logic_error;
    };
}

// Turn failed rapidjson assertions into exceptions, so that they only fail the current test instead of aborting the whole run
#define TEST_STRINGIFY_IMPL(x) #x
#define TEST_STRINGIFY(x) TEST_STRINGIFY_IMPL(x)
#define RAPIDJSON_ASSERT_THROWS
#define RAPIDJSON_ASSERT(x) \
    ((x) ? (void) 0 : throw testing::AssertionError("rapidjson assertion failed: " #x " (" __FILE__ ":" TEST_STRINGIFY(__LINE__) ")"))

#include "macros.hpp"

namespace testing {
    struct Test {
        char const* name;
        void (*run)();
    };

    inline std::vector<Test>& Tests() {
        static std::vector<Test> tests;
        return tests;
    }

    inline char const* currentTest = "(startup)";
    inline int currentFailures = 0;

    struct Registrar {
        Registrar(char const* name, void (*run)()) { Tests().push_back({name, run}); }
    };

    // line can be 0 if not known
    inline void Fail(char const* file, int line, std::string const& message) {
        currentFailures++;
        std::cout << "    " << file << (line ? ":" + std::to_string(line) : "") << ": " << message << std::endl;
    }

    template <class T>
    std::string Show(T const& value) {
        if constexpr (requires(std::ostream& out) { out << value; }) {
            std::ostringstream out;
            out << std::boolalpha << value;
            return out.str();
        } else
            return "(unprintable)";
    }

    template <class A, class B>
    void CheckEqual(A const& actual, B const& expected, char const* expression, char const* file, int line) {
        if (!(actual == expected))
            Fail(file, line, std::string(expression) + "\n        expected: " + Show(expected) + "\n        actual:   " + Show(actual));
    }

    inline void CheckJson(std::string const& actual, std::string const& expected, char const* expression, char const* file, int line) {
        rapidjson::Document actualJson, expectedJson;
        actualJson.Parse(actual);
        expectedJson.Parse(expected);
        // ignores member order. expected must be on the left for duplicate keys in actual to be noticed
        if (actualJson.HasParseError() || expectedJson.HasParseError() || !(expectedJson == actualJson))
            Fail(file, line, std::string(expression) + "\n        expected: " + expected + "\n        actual:   " + actual);
    }

    template <class F>
    void CheckThrows(F const& run, std::string const& expected, char const* expression, char const* file, int line) {
        try {
            run();
        } catch (JSONException const& e) {
            if (e.what() != expected)
                Fail(file, line, std::string(expression) + "\n        expected exception: " + expected + "\n        actual exception:   " + e.what());
            return;
        }
        Fail(file, line, std::string(expression) + "\n        expected exception: " + expected + "\n        but nothing was thrown");
    }

    // a crash can't be recovered from, but at least say where it happened and exit with a failure
    inline void OnCrash(int signal) {
        std::cout << "[CRASH] " << currentTest << " (signal " << signal << "), remaining tests were not run" << std::endl;
        std::_Exit(1);
    }

    // returns the exit code for the program
    inline int RunTests() {
        std::signal(SIGSEGV, OnCrash);
        std::signal(SIGABRT, OnCrash);

        std::vector<char const*> failed;
        for (auto& test : Tests()) {
            currentTest = test.name;
            currentFailures = 0;
            try {
                test.run();
            } catch (std::exception const& e) {
                Fail(test.name, 0, std::string("unexpected exception: ") + e.what());
            } catch (...) {
                Fail(test.name, 0, "unexpected unknown exception");
            }
            std::cout << (currentFailures ? "[FAIL] " : "[ ok ] ") << test.name << std::endl;
            if (currentFailures)
                failed.push_back(test.name);
        }

        std::cout << "\n" << Tests().size() - failed.size() << " of " << Tests().size() << " tests passed" << std::endl;
        if (!failed.empty()) {
            std::cout << failed.size() << " failed:" << std::endl;
            for (auto name : failed)
                std::cout << "    " << name << std::endl;
        }
        return failed.empty() && !Tests().empty() ? 0 : 1;
    }
}

#define TEST_CONCAT_IMPL(a, b) a##b
#define TEST_CONCAT(a, b) TEST_CONCAT_IMPL(a, b)

// define and register a test
#define TEST(name) \
    static void TEST_CONCAT(Test_, __LINE__)(); \
    static testing::Registrar TEST_CONCAT(TestRegistrar_, __LINE__)(name, TEST_CONCAT(Test_, __LINE__)); \
    static void TEST_CONCAT(Test_, __LINE__)()

// all checks let the test continue on failure
#define CHECK(...) \
    ((__VA_ARGS__) ? (void) 0 : testing::Fail(__FILE__, __LINE__, "check failed: " #__VA_ARGS__))
#define CHECK_EQ(actual, ...) \
    testing::CheckEqual(actual, __VA_ARGS__, #actual, __FILE__, __LINE__)
// check that the serialized form of a struct is equivalent to a json string
#define CHECK_WRITES(value, expected) \
    testing::CheckJson(WriteToString(value), expected, "WriteToString(" #value ")", __FILE__, __LINE__)
// check that an expression throws a JSONException with exactly the message provided
#define CHECK_THROWS(expression, message) \
    testing::CheckThrows([&]() { (void) (expression); }, message, #expression, __FILE__, __LINE__)
