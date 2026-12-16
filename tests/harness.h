#pragma once

#include <sstream>
#include <string>
#include <vector>

namespace test {

struct Case {
    const char* name;
    void (*function)();
};

std::vector<Case>& registry();
void recordFailure(const char* file, int line, const std::string& message);
int failureCount();
int caseCount();

struct Registrar {
    Registrar(const char* name, void (*function)());
};

template <typename A, typename B>
void checkEqual(const char* file, int line, const A& left, const B& right,
                const char* leftText, const char* rightText) {
    if (!(left == right)) {
        std::ostringstream message;
        message << leftText << " == " << rightText << " (" << left << " vs " << right << ")";
        recordFailure(file, line, message.str());
    }
}

template <typename A, typename B>
void checkClose(const char* file, int line, const A& left, const B& right, double tolerance,
                const char* leftText, const char* rightText) {
    const double difference = static_cast<double>(left) - static_cast<double>(right);
    if (difference > tolerance || difference < -tolerance) {
        std::ostringstream message;
        message << leftText << " ~= " << rightText << " (" << left << " vs " << right
                << ", tolerance " << tolerance << ")";
        recordFailure(file, line, message.str());
    }
}

}  // namespace test

#define TEST(name)                                                           \
    static void name();                                                      \
    static ::test::Registrar registrar_##name(#name, &name);                 \
    static void name()

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            ::test::recordFailure(__FILE__, __LINE__, #condition);           \
        }                                                                    \
    } while (false)

#define CHECK_EQ(left, right)                                                \
    ::test::checkEqual(__FILE__, __LINE__, (left), (right), #left, #right)

#define CHECK_CLOSE(left, right, tolerance)                                  \
    ::test::checkClose(__FILE__, __LINE__, (left), (right), (tolerance), #left, #right)
