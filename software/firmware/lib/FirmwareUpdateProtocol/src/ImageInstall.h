#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

// Loads an image over a connection that may break, and puts it into the flash.
// No Arduino code in here: the native test test_firmware_update_protocol
// breaks the connection at every place it can. The connection, the checksum
// and the flash of the ESP32 are in FirmwareUpdateRuntime.h.
namespace firmware::install {

// When the answer breaks off, the next request asks for the rest (HTTP Range),
// so a gap in the Wi-Fi costs seconds and not the update. So many requests in
// a row may bring no new byte, with 1, 2, 4, 8 and 16 s in between. There is
// no limit on the whole time: a slow line gets its update too.
constexpr int TRIES = 6;
constexpr std::uint32_t FIRST_PAUSE_MS = 1000;

struct Answer {
    int status = 0;            // of HTTP; 0 without a connection
    std::int64_t length = -1;  // of what follows; negative when it isn't said
};

// Whether the same request may get another answer later.
constexpr bool mayChange(int status) {
    return status == 0 || status == 408 || status == 429 || status >= 500;
}

// Hands the `total` bytes of an image to write(bytes, size) in order, each of
// them once; write returns false to stop. Returns nullptr when all of them
// arrived, or else what went wrong.
//
// Connection:
//   Answer ask(std::uint32_t from)  a new connection: everything from that byte
//   int read(unsigned char *, std::size_t)  0 or less when it broke off
//   void close()
//   void pause(std::uint32_t ms, const char *error)
template <typename Connection, typename Write>
const char *load(Connection &connection, std::uint32_t total, Write &&write) {
    std::uint32_t arrived = 0;
    unsigned char buffer[4096];
    for (int failed = 0;;) {
        const std::uint32_t before = arrived;
        const Answer answer = connection.ask(arrived);
        // A server may send all of it again (200). What is here already is
        // passed over then.
        const bool isRest = answer.status == 206 && arrived > 0;
        std::uint32_t at = isRest ? arrived : 0;
        const char *error = nullptr;
        if (answer.status == 0) {
            error = "artifact connection failed";
        } else if (!isRest && answer.status != 200) {
            error = "artifact server refused";
        } else if (answer.length >= 0 && answer.length != total - at) {
            error = "artifact content length mismatch";
        }
        const bool isRight = error == nullptr;
        while (isRight && arrived < total) {
            const int read = connection.read(
                buffer, std::min<std::size_t>(sizeof(buffer), total - at));
            if (read <= 0) {
                error = "artifact download was incomplete";
                break;
            }
            const std::uint32_t known =
                std::min<std::uint32_t>(read, arrived - at);
            at += read;
            if (at <= arrived) continue;
            if (!write(buffer + known, read - known)) {
                connection.close();
                return "artifact write failed";
            }
            arrived = at;
        }
        connection.close();
        if (arrived == total) return nullptr;
        if (!isRight && !mayChange(answer.status)) return error;
        if (arrived > before) failed = 0;
        if (++failed == TRIES) return error;
        connection.pause(FIRST_PAUSE_MS << (failed - 1), error);
    }
}

// What the signature vouches for.
struct Image {
    std::uint32_t size;
    const std::string &sha256;
};

// Hash:
//   bool add(const unsigned char *, std::size_t)
//   std::string end()  empty when it could not be computed
template <typename Connection, typename Hash, typename Write>
const char *loadVerified(Connection &connection, Hash &hash, const Image &image,
                         Write &&write) {
    bool isHashed = true;
    const char *error = load(
        connection, image.size, [&](unsigned char *bytes, std::size_t size) {
            isHashed = hash.add(bytes, size);
            return isHashed && write(bytes, size);
        });
    if (!isHashed) return "artifact SHA-256 could not be computed";
    if (error != nullptr) return error;
    const std::string digest = hash.end();
    if (digest.empty()) return "artifact SHA-256 could not be computed";
    return digest == image.sha256 ? nullptr : "artifact SHA-256 mismatch";
}

// Whether the flash holds this image already, so that nothing has to be loaded.
// read(at, bytes, size) hands out what is there and returns false when it can't.
template <typename Hash, typename Read>
bool isThere(Hash &hash, const Image &image, Read &&read) {
    unsigned char buffer[4096];
    for (std::uint32_t at = 0; at < image.size;) {
        const std::size_t size =
            std::min<std::size_t>(sizeof(buffer), image.size - at);
        if (!read(at, buffer, size) || !hash.add(buffer, size)) return false;
        at += size;
    }
    return hash.end() == image.sha256;
}

// Writes the image to the flash while it arrives. For the firmware: it goes
// into the slot that isn't running, and nothing in there counts before end().
//
// Flash:
//   bool begin(std::uint32_t size)
//   bool write(unsigned char *, std::size_t)
//   bool end()
//   void abort()
template <typename Connection, typename Hash, typename Flash>
const char *stream(Connection &connection, Hash &hash, const Image &image,
                   Flash &flash) {
    if (!flash.begin(image.size)) return "update partition rejected artifact";
    const char *error = loadVerified(
        connection, hash, image, [&](unsigned char *bytes, std::size_t size) {
            return flash.write(bytes, size);
        });
    if (error != nullptr) {
        flash.abort();
        return error;
    }
    return flash.end() ? nullptr : "artifact finalization failed";
}

// Loads the image into `memory`, which holds all of it, and touches the flash
// only once it is complete and has the signed hash. For the device files:
// there is one partition for them and no second copy, and half an image over
// the old one can leave a remote that knows no toys.
template <typename Connection, typename Hash, typename Flash>
const char *replace(Connection &connection, Hash &hash, const Image &image,
                    unsigned char *memory, Flash &flash) {
    std::size_t at = 0;
    const char *error = loadVerified(
        connection, hash, image, [&](unsigned char *bytes, std::size_t size) {
            memcpy(memory + at, bytes, size);
            at += size;
            return true;
        });
    if (error != nullptr) return error;
    if (!flash.begin(image.size)) return "update partition rejected artifact";
    constexpr std::size_t PIECE = 16 * 1024;
    for (at = 0; at < image.size; at += PIECE) {
        if (!flash.write(memory + at,
                         std::min<std::size_t>(PIECE, image.size - at))) {
            flash.abort();
            return "artifact write failed";
        }
    }
    return flash.end() ? nullptr : "artifact finalization failed";
}

}  // namespace firmware::install
