#pragma once
// The parts of Arduino's String the update library uses, over std::string.
#include <cstdint>
#include <string>
#include <utility>

// Nothing is logged or waited for on the host.
template <typename... Values>
void ESP_LOGW(const char *, const char *, Values...) {}
template <typename... Values>
void ESP_LOGI(const char *, const char *, Values...) {}
inline void delay(std::uint32_t) {}

class String {
    std::string value;

public:
    String() = default;
    String(const char *text) : value(text ? text : "") {}
    String(const std::string &text) : value(text) {}
    explicit String(int number) : value(std::to_string(number)) {}
    bool endsWith(const char *suffix) const {
        const std::string end(suffix);
        return value.size() >= end.size() &&
               value.compare(value.size() - end.size(), end.size(), end) == 0;
    }
    void remove(size_t from) { value.erase(from); }
    size_t length() const { return value.size(); }
    void clear() { value.clear(); }
    bool concat(const char *text, size_t count) {
        value.append(text, count);
        return true;
    }
    bool isEmpty() const { return value.empty(); }
    const char *c_str() const { return value.c_str(); }
    String &operator+=(const char *text) {
        value += text;
        return *this;
    }
    friend String operator+(const char *left, const String &right) {
        return String(std::string(left) + right.value);
    }
    friend String operator+(const String &left, const char *right) {
        return String(left.value + right);
    }
    friend String operator+(const String &left, const String &right) {
        return String(left.value + right.value);
    }
};
