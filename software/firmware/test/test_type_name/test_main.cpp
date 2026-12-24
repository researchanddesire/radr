#include <unity.h>

#include <string>

#include "../../include/boost/sml.hpp"
#include "utils/typeName.h"

// The state machine's log names each event. The names stay in flash
// (utils/typeName.h) and read as Boost.SML's own.

void setUp() {}
void tearDown() {}

namespace {
struct Offered {};
template <class T>
struct Queue {
    struct Entry {};
};
auto atNamespaceScope = []() { return true; };

template <class T>
std::string named() {
    constexpr TypeName name = typeName<T>();
    return std::string(name.text, name.length);
}

// The log reads as it did with Boost.SML's names.
template <class T>
void readsAsBefore() {
    TEST_ASSERT_EQUAL_STRING(boost::sml::aux::get_type_name<T>(),
                             named<T>().c_str());
}
}  // namespace

void test_a_name_is_the_type_alone() {
    TEST_ASSERT_EQUAL_STRING("int", named<int>().c_str());
    static_assert(typeName<int>().length == 3, "known when the firmware is built");
}

void test_names_read_as_before() {
    readsAsBefore<int>();
    readsAsBefore<Offered>();
    readsAsBefore<Queue<int[3]>::Entry>();
    readsAsBefore<const Queue<Offered> &>();
    readsAsBefore<decltype(atNamespaceScope)>();
    const auto inFunction = [](const Offered &) { return false; };
    readsAsBefore<decltype(inFunction)>();
    readsAsBefore<boost::sml::back::initial>();
}

void test_a_name_points_into_the_compilers_own_text() {
    const TypeName whole = typeText<Offered>();
    const TypeName name = typeName<Offered>();
    TEST_ASSERT_TRUE(name.text > whole.text);
    TEST_ASSERT_TRUE(name.text + name.length < whole.text + whole.length);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_a_name_is_the_type_alone);
    RUN_TEST(test_names_read_as_before);
    RUN_TEST(test_a_name_points_into_the_compilers_own_text);
    return UNITY_END();
}
