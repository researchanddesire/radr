#include <unity.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "ImageInstall.h"

// Loading an image over a connection that breaks, and what the flash holds
// afterwards (ImageInstall.h).

namespace {

using namespace firmware::install;
using Bytes = std::vector<unsigned char>;

Bytes someImage(std::uint32_t size) {
    Bytes image(size);
    for (std::uint32_t i = 0; i < size; ++i)
        image[i] = (i * 7 + i / 251) & 0xFF;
    return image;
}

// What happens to one request.
struct Fault {
    int status = 0;                   // instead of the right one
    bool isCut = false;               // no connection
    std::uint32_t breaksAfter = ~0u;  // so many bytes
    bool ignoresRange = false;        // sends all of it again
    std::int64_t length = 0;          // says so instead of the right one
    bool isSilent = false;            // doesn't say how long the answer is
};

struct Storage {
    Bytes image;
    std::function<void(std::size_t request, Fault &)> fault;

    std::vector<std::uint32_t> asked;   // the first byte of each request
    std::vector<std::uint32_t> pauses;  // in seconds
    std::uint32_t at = 0, left = 0;
    bool isOpen = false;

    explicit Storage(std::uint32_t size) : image(someImage(size)) {}

    Answer ask(std::uint32_t from) {
        TEST_ASSERT_FALSE(isOpen);
        Fault f;
        if (fault) fault(asked.size(), f);
        asked.push_back(from);
        if (f.isCut) return {};
        isOpen = true;
        at = f.ignoresRange ? 0 : from;
        const std::uint32_t rest = image.size() - at;
        left = std::min(rest, f.breaksAfter);
        if (f.status != 0) return {f.status, 9};
        return {at > 0 ? 206 : 200,
                f.isSilent ? -1 : (f.length != 0 ? f.length : rest)};
    }
    int read(unsigned char *bytes, std::size_t size) {
        TEST_ASSERT_TRUE(isOpen);
        const std::size_t count = std::min<std::size_t>({size, 1000, left});
        std::copy_n(image.begin() + at, count, bytes);
        at += count;
        left -= count;
        return count;
    }
    void close() { isOpen = false; }
    void pause(std::uint32_t ms, const char *error) {
        TEST_ASSERT_NOT_NULL(error);
        TEST_ASSERT_FALSE(isOpen);
        pauses.push_back(ms / 1000);
    }
};

// The checksum of a test is the text itself.
struct Hash {
    std::string text;
    bool works = true;
    bool add(const unsigned char *bytes, std::size_t size) {
        text.append(reinterpret_cast<const char *>(bytes), size);
        return works;
    }
    std::string end() const { return text; }
};

struct Flash {
    Bytes holds = {'o', 'l', 'd'};
    std::size_t takes = ~std::size_t{0};
    bool accepts = true;
    int begun = 0, ended = 0, aborted = 0;

    bool begin(std::uint32_t) {
        ++begun;
        if (accepts) holds.clear();
        return accepts;
    }
    bool write(const unsigned char *bytes, std::size_t size) {
        if (holds.size() + size > takes) return false;
        holds.insert(holds.end(), bytes, bytes + size);
        return true;
    }
    bool end() {
        ++ended;
        return true;
    }
    void abort() { ++aborted; }

    bool isUntouched() const { return begun == 0 && holds == Flash().holds; }
};

std::string checksumOf(const Bytes &image) {
    return std::string(image.begin(), image.end());
}

const char *installFirmware(Storage &storage, Flash &flash,
                            const std::string &sha256) {
    Hash hash;
    return stream(storage, hash,
                  {static_cast<std::uint32_t>(storage.image.size()), sha256},
                  flash);
}

const char *installFiles(Storage &storage, Flash &flash,
                         const std::string &sha256) {
    Hash hash;
    Bytes memory(storage.image.size());
    return replace(storage, hash,
                   {static_cast<std::uint32_t>(storage.image.size()), sha256},
                   memory.data(), flash);
}

using Install = const char *(*)(Storage &, Flash &, const std::string &);
constexpr Install kBoth[] = {installFirmware, installFiles};

void test_an_image_comes_in_one_answer() {
    for (const Install install : kBoth) {
        Storage storage(50000);
        Flash flash;
        TEST_ASSERT_NULL(install(storage, flash, checksumOf(storage.image)));
        TEST_ASSERT_TRUE(flash.holds == storage.image);
        TEST_ASSERT_EQUAL_INT(1, flash.begun);
        TEST_ASSERT_EQUAL_INT(1, flash.ended);
        TEST_ASSERT_EQUAL_UINT32(1, storage.asked.size());
    }
}

void test_it_goes_on_wherever_the_connection_breaks() {
    for (const Install install : kBoth) {
        for (std::uint32_t place = 0; place < 10000; place += 97) {
            for (const bool ignoresRange : {false, true}) {
                Storage storage(10000);
                storage.fault = [&](std::size_t request, Fault &f) {
                    if (request == 0) f.breaksAfter = place;
                    f.ignoresRange = ignoresRange;
                };
                Flash flash;
                TEST_ASSERT_NULL(
                    install(storage, flash, checksumOf(storage.image)));
                TEST_ASSERT_TRUE(flash.holds == storage.image);
                TEST_ASSERT_EQUAL_INT(1, flash.begun);
                TEST_ASSERT_EQUAL_UINT32(2, storage.asked.size());
                TEST_ASSERT_EQUAL_UINT32(place, storage.asked[1]);
            }
        }
    }
}

void test_a_gap_in_the_wifi_is_waited_out() {
    // Gone for four tries, back for a moment, gone again, then back for
    // good.
    Storage storage(10000);
    storage.fault = [](std::size_t request, Fault &f) {
        f.isCut =
            (request >= 1 && request <= 4) || (request >= 6 && request <= 9);
        if (request == 0 || request == 5) f.breaksAfter = 3000;
    };
    Flash flash;
    TEST_ASSERT_NULL(installFiles(storage, flash, checksumOf(storage.image)));
    TEST_ASSERT_TRUE(flash.holds == storage.image);
    const std::vector<std::uint32_t> pauses = {1, 2, 4, 8, 16, 1, 2, 4, 8, 16};
    TEST_ASSERT_TRUE(storage.pauses == pauses);
}

void test_it_gives_up_after_six_tries_without_a_new_byte() {
    for (const Install install : kBoth) {
        Storage storage(10000);
        storage.fault = [](std::size_t request, Fault &f) {
            f.breaksAfter = request == 0 ? 5000 : 0;
        };
        Flash flash;
        TEST_ASSERT_EQUAL_STRING(
            "artifact download was incomplete",
            install(storage, flash, checksumOf(storage.image)));
        TEST_ASSERT_EQUAL_UINT32(6, storage.asked.size());
        TEST_ASSERT_EQUAL_INT(0, flash.ended);
    }
}

// The device files that are there stay as they are, whatever goes wrong
// before the new ones are complete.
void test_the_old_files_stay_until_the_new_ones_are_complete() {
    const std::string right = checksumOf(someImage(10000));
    const std::function<void(std::size_t, Fault &)> faults[] = {
        [](std::size_t, Fault &f) { f.isCut = true; },
        [](std::size_t, Fault &f) { f.breaksAfter = 0; },
        [](std::size_t request, Fault &f) {
            if (request == 0) f.breaksAfter = 9999;
            if (request > 0) f.isCut = true;
        },
        [](std::size_t, Fault &f) { f.status = 404; },
        [](std::size_t, Fault &f) { f.status = 503; },
        [](std::size_t, Fault &f) { f.length = 9999; },
        [](std::size_t request, Fault &f) {
            if (request == 0) f.breaksAfter = 5000;
            if (request > 0) f.status = 416;
        },
    };
    for (const auto &fault : faults) {
        Storage storage(10000);
        storage.fault = fault;
        Flash flash;
        TEST_ASSERT_NOT_NULL(installFiles(storage, flash, right));
        TEST_ASSERT_TRUE(flash.isUntouched());
    }
    // All of it came, but it isn't what was signed.
    Storage storage(10000);
    storage.image[9999] ^= 1;
    Flash flash;
    TEST_ASSERT_EQUAL_STRING("artifact SHA-256 mismatch",
                             installFiles(storage, flash, right));
    TEST_ASSERT_TRUE(flash.isUntouched());
}

void test_firmware_that_is_not_the_signed_one_is_not_started() {
    Storage storage(10000);
    const std::string right = checksumOf(storage.image);
    storage.image[0] ^= 1;
    Flash flash;
    TEST_ASSERT_EQUAL_STRING("artifact SHA-256 mismatch",
                             installFirmware(storage, flash, right));
    TEST_ASSERT_EQUAL_INT(1, flash.aborted);
    TEST_ASSERT_EQUAL_INT(0, flash.ended);
}

void test_a_refusal_is_not_repeated_and_a_busy_server_is_asked_again() {
    for (const int status : {403, 404, 416, 301}) {
        Storage storage(10000);
        storage.fault = [&](std::size_t, Fault &f) { f.status = status; };
        Flash flash;
        TEST_ASSERT_EQUAL_STRING("artifact server refused",
                                 installFiles(storage, flash, ""));
        TEST_ASSERT_EQUAL_UINT32(1, storage.asked.size());
    }
    for (const int status : {408, 429, 500, 503}) {
        Storage storage(10000);
        storage.fault = [&](std::size_t request, Fault &f) {
            if (request < 2) f.status = status;
        };
        Flash flash;
        TEST_ASSERT_NULL(
            installFiles(storage, flash, checksumOf(storage.image)));
        TEST_ASSERT_EQUAL_UINT32(3, storage.asked.size());
    }
}

void test_an_answer_without_a_length_is_taken() {
    Storage storage(10000);
    storage.fault = [](std::size_t, Fault &f) { f.isSilent = true; };
    Flash flash;
    TEST_ASSERT_NULL(installFiles(storage, flash, checksumOf(storage.image)));
    TEST_ASSERT_TRUE(flash.holds == storage.image);
}

void test_a_flash_that_fails_says_so() {
    for (const Install install : kBoth) {
        Storage storage(50000);
        Flash flash;
        flash.accepts = false;
        TEST_ASSERT_EQUAL_STRING(
            "update partition rejected artifact",
            install(storage, flash, checksumOf(storage.image)));
        flash = Flash();
        flash.takes = 30000;
        TEST_ASSERT_EQUAL_STRING(
            "artifact write failed",
            install(storage, flash, checksumOf(storage.image)));
        TEST_ASSERT_EQUAL_INT(1, flash.aborted);
        TEST_ASSERT_EQUAL_INT(0, flash.ended);
        TEST_ASSERT_FALSE(storage.isOpen);
    }
}

void test_a_checksum_that_cannot_be_computed_installs_nothing() {
    Storage storage(10000);
    const std::string right = checksumOf(storage.image);
    Hash hash;
    hash.works = false;
    Bytes memory(storage.image.size());
    Flash flash;
    TEST_ASSERT_EQUAL_STRING(
        "artifact SHA-256 could not be computed",
        replace(storage, hash, {10000, right}, memory.data(), flash));
    TEST_ASSERT_TRUE(flash.isUntouched());
}

// Whether a flash with `there` in it counts as holding `wanted`.
bool holds(const Bytes &there, const Bytes &wanted, bool isReadable = true,
           bool isComputed = true) {
    Hash hash;
    hash.works = isComputed;
    const std::string sha256 = checksumOf(wanted);
    return isThere(hash, {static_cast<std::uint32_t>(wanted.size()), sha256},
                   [&](std::uint32_t at, unsigned char *to, std::size_t size) {
                       if (!isReadable || at + size > there.size())
                           return false;
                       std::copy_n(there.begin() + at, size, to);
                       return true;
                   });
}

void test_the_same_files_are_recognised() {
    for (const std::uint32_t size : {1, 4095, 4096, 4097, 10000}) {
        const Bytes image = someImage(size);
        TEST_ASSERT_TRUE(holds(image, image));
        // The partition may be longer than the image.
        Bytes longer = image;
        longer.push_back(0xFF);
        TEST_ASSERT_TRUE(holds(longer, image));
    }
}

void test_any_difference_loads_the_files() {
    const Bytes image = someImage(10000);
    for (std::size_t place = 0; place < image.size(); place += 101) {
        Bytes changed = image;
        changed[place] ^= 1;
        TEST_ASSERT_FALSE(holds(changed, image));
    }
    TEST_ASSERT_FALSE(holds(someImage(9999), image));
    TEST_ASSERT_FALSE(holds(Bytes(10000, 0xFF), image));
    TEST_ASSERT_FALSE(holds(image, image, false));
    TEST_ASSERT_FALSE(holds(image, image, true, false));
}

}  // namespace

void runInstallTests() {
    RUN_TEST(test_an_image_comes_in_one_answer);
    RUN_TEST(test_it_goes_on_wherever_the_connection_breaks);
    RUN_TEST(test_a_gap_in_the_wifi_is_waited_out);
    RUN_TEST(test_it_gives_up_after_six_tries_without_a_new_byte);
    RUN_TEST(test_the_old_files_stay_until_the_new_ones_are_complete);
    RUN_TEST(test_firmware_that_is_not_the_signed_one_is_not_started);
    RUN_TEST(test_a_refusal_is_not_repeated_and_a_busy_server_is_asked_again);
    RUN_TEST(test_an_answer_without_a_length_is_taken);
    RUN_TEST(test_a_flash_that_fails_says_so);
    RUN_TEST(test_a_checksum_that_cannot_be_computed_installs_nothing);
    RUN_TEST(test_the_same_files_are_recognised);
    RUN_TEST(test_any_difference_loads_the_files);
}
