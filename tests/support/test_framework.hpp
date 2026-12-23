#ifndef QOIPP_TEST_FRAMEWORK_HPP
#define QOIPP_TEST_FRAMEWORK_HPP

#include <cstddef>
#include <exception>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace qoipp_test {

struct test_case {
    const char* name;
    void (*fn)();
};

inline std::vector<test_case>& registry() {
    static std::vector<test_case> cases;
    return cases;
}

struct registrar {
    registrar(const char* name, void (*fn)()) {
        registry().push_back(test_case{name, fn});
    }
};

struct assertion_failure : std::exception {
    std::string message;
    explicit assertion_failure(const std::string& text) : message(text) {}
    const char* what() const noexcept override { return message.c_str(); }
};

namespace detail {

template <class T, bool IsIntegral = std::is_integral<T>::value || std::is_enum<T>::value>
struct text_impl {
    static std::string get(const T& value) {
        std::ostringstream out;
        out << value;
        return out.str();
    }
};

template <class T>
struct text_impl<T, true> {
    static std::string get(const T& value) {
        return std::to_string(static_cast<long long>(value));
    }
};

} // namespace detail

template <class T>
std::string to_text(const T& value) {
    return detail::text_impl<T>::get(value);
}

inline std::string to_text(const char* value) {
    return value ? std::string(value) : std::string("(null)");
}

inline std::string to_text(const std::string& value) {
    return value;
}

[[noreturn]] inline void fail(const char* file, int line, const std::string& message) {
    throw assertion_failure(std::string(file) + ":" + std::to_string(line) + ": " + message);
}

template <class A, class B>
[[noreturn]] void fail_compare(const char* file, int line, const char* op,
                               const char* left_expr, const char* right_expr,
                               const A& left, const B& right) {
    fail(file, line, std::string("CHECK_") + op + " failed: " + left_expr + " " + op + " " + right_expr +
                         " (left=" + to_text(left) + ", right=" + to_text(right) + ")");
}

template <class F>
void subtest(const std::string& name, F&& fn) {
    try {
        fn();
    } catch (const assertion_failure& failure) {
        throw assertion_failure("[" + name + "] " + failure.message);
    }
}

} // namespace qoipp_test

#define QOIPP_TEST(name) \
    static void qoipp_test_case_##name(); \
    static const ::qoipp_test::registrar qoipp_test_registrar_##name(#name, &qoipp_test_case_##name); \
    static void qoipp_test_case_##name()

#define QOIPP_CHECK(condition) \
    do { \
        if (!(condition)) { \
            ::qoipp_test::fail(__FILE__, __LINE__, std::string("CHECK failed: ") + #condition); \
        } \
    } while (0)

#define QOIPP_CHECK_MSG(condition, message) \
    do { \
        if (!(condition)) { \
            ::qoipp_test::fail(__FILE__, __LINE__, (message)); \
        } \
    } while (0)

#define QOIPP_CHECK_EQ(left, right) \
    do { \
        auto&& qoipp_test_left_ = (left); \
        auto&& qoipp_test_right_ = (right); \
        if (!(qoipp_test_left_ == qoipp_test_right_)) { \
            ::qoipp_test::fail_compare(__FILE__, __LINE__, "EQ", #left, #right, qoipp_test_left_, qoipp_test_right_); \
        } \
    } while (0)

#define QOIPP_CHECK_NE(left, right) \
    do { \
        auto&& qoipp_test_left_ = (left); \
        auto&& qoipp_test_right_ = (right); \
        if (!(qoipp_test_left_ != qoipp_test_right_)) { \
            ::qoipp_test::fail_compare(__FILE__, __LINE__, "NE", #left, #right, qoipp_test_left_, qoipp_test_right_); \
        } \
    } while (0)

#define QOIPP_CHECK_LT(left, right) \
    do { \
        auto&& qoipp_test_left_ = (left); \
        auto&& qoipp_test_right_ = (right); \
        if (!(qoipp_test_left_ < qoipp_test_right_)) { \
            ::qoipp_test::fail_compare(__FILE__, __LINE__, "LT", #left, #right, qoipp_test_left_, qoipp_test_right_); \
        } \
    } while (0)

#define QOIPP_CHECK_LE(left, right) \
    do { \
        auto&& qoipp_test_left_ = (left); \
        auto&& qoipp_test_right_ = (right); \
        if (!(qoipp_test_left_ <= qoipp_test_right_)) { \
            ::qoipp_test::fail_compare(__FILE__, __LINE__, "LE", #left, #right, qoipp_test_left_, qoipp_test_right_); \
        } \
    } while (0)

#define QOIPP_CHECK_GT(left, right) \
    do { \
        auto&& qoipp_test_left_ = (left); \
        auto&& qoipp_test_right_ = (right); \
        if (!(qoipp_test_left_ > qoipp_test_right_)) { \
            ::qoipp_test::fail_compare(__FILE__, __LINE__, "GT", #left, #right, qoipp_test_left_, qoipp_test_right_); \
        } \
    } while (0)

#define QOIPP_CHECK_GE(left, right) \
    do { \
        auto&& qoipp_test_left_ = (left); \
        auto&& qoipp_test_right_ = (right); \
        if (!(qoipp_test_left_ >= qoipp_test_right_)) { \
            ::qoipp_test::fail_compare(__FILE__, __LINE__, "GE", #left, #right, qoipp_test_left_, qoipp_test_right_); \
        } \
    } while (0)

#endif
