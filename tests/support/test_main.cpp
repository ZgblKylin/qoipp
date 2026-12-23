#include "test_framework.hpp"

#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    bool list_only = false;
    std::string filter;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--list") {
            list_only = true;
        } else if (arg == "--filter" && i + 1 < argc) {
            filter = argv[++i];
        } else {
            filter = arg;
        }
    }
    const char* env_filter = std::getenv("QOIPP_TEST_FILTER");
    if (filter.empty() && env_filter) {
        filter = env_filter;
    }

    const std::vector<qoipp_test::test_case>& cases = qoipp_test::registry();
    if (list_only) {
        for (std::size_t i = 0; i < cases.size(); ++i) {
            std::cout << cases[i].name << "\n";
        }
        return 0;
    }

    int passed = 0;
    int failed = 0;
    int skipped = 0;
    for (std::size_t i = 0; i < cases.size(); ++i) {
        const qoipp_test::test_case& tc = cases[i];
        if (!filter.empty() && std::string(tc.name).find(filter) == std::string::npos) {
            ++skipped;
            continue;
        }
        try {
            tc.fn();
            std::cout << "PASS " << tc.name << "\n";
            ++passed;
        } catch (const qoipp_test::assertion_failure& failure) {
            std::cout << "FAIL " << tc.name << ": " << failure.what() << "\n";
            ++failed;
        } catch (const std::exception& error) {
            std::cout << "FAIL " << tc.name << ": unexpected exception: " << error.what() << "\n";
            ++failed;
        } catch (...) {
            std::cout << "FAIL " << tc.name << ": unexpected non-standard exception\n";
            ++failed;
        }
    }
    std::cout << "SUMMARY " << passed << " passed, " << failed << " failed, " << skipped
              << " skipped, " << cases.size() << " total\n";
    return failed == 0 ? 0 : 1;
}
