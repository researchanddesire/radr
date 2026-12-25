#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

// Arduino's Print, as far as the drawing code uses it.
class Print {
  public:
    virtual ~Print() = default;

    virtual std::size_t write(std::uint8_t) = 0;
    virtual std::size_t write(const std::uint8_t *buffer, std::size_t size) {
        std::size_t written = 0;
        while (size-- > 0) written += write(*buffer++);
        return written;
    }

    std::size_t print(const char *text) {
        return write(reinterpret_cast<const std::uint8_t *>(text),
                     std::strlen(text));
    }
    std::size_t print(char c) { return write(static_cast<std::uint8_t>(c)); }
    std::size_t print(int value) {
        char text[12];
        std::snprintf(text, sizeof(text), "%d", value);
        return print(text);
    }
    std::size_t println(const char *text = "") {
        return print(text) + print("\r\n");
    }
};
