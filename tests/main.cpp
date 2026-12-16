#include <cstdio>
#include <string>
#include <vector>

#include "harness.h"

namespace test {
namespace {

struct Failure {
    std::string where;
    std::string message;
};

std::vector<Failure>& failures() {
    static std::vector<Failure> list;
    return list;
}

}  // namespace

std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

Registrar::Registrar(const char* name, void (*function)()) {
    registry().push_back(Case{name, function});
}

void recordFailure(const char* file, int line, const std::string& message) {
    std::string where = file;
    where += ':';
    where += std::to_string(line);
    failures().push_back(Failure{where, message});
    std::printf("  FAIL %s: %s\n", where.c_str(), message.c_str());
}

int failureCount() { return static_cast<int>(failures().size()); }
int caseCount() { return static_cast<int>(registry().size()); }

}  // namespace test

int main() {
    std::printf("running %d test cases\n", test::caseCount());
    for (const auto& testCase : test::registry()) {
        const int before = test::failureCount();
        testCase.function();
        const int after = test::failureCount();
        std::printf("%s %s\n", before == after ? "ok  " : "FAIL", testCase.name);
    }
    const int total = test::failureCount();
    if (total == 0) {
        std::printf("all tests passed\n");
        return 0;
    }
    std::printf("%d failure(s)\n", total);
    return 1;
}
