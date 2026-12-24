#pragma once

#include "FirmwareUpdateProtocol.h"
#include "FirmwareProvenance.h"
#include "ImageInstall.h"

#if defined(ARDUINO_ARCH_ESP32)

#include <Arduino.h>
#include <Update.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <esp_partition.h>
#include <mbedtls/sha256.h>

#include <memory>

#if defined(FIRMWARE_USE_IDF_CRT_BUNDLE)
extern "C" esp_err_t esp_crt_bundle_attach(void *configuration);
#define FIRMWARE_CRT_BUNDLE_ATTACH esp_crt_bundle_attach
#else
#define FIRMWARE_CRT_BUNDLE_ATTACH arduino_esp_crt_bundle_attach
#endif

namespace firmware {

// `answered` tells a server that sent something else than a decision from one
// that could not be reached.
inline bool postCheck(const char *apiBaseUrl, const DeviceReport &report,
                      Decision &decision, String &error,
                      bool *answered = nullptr) {
    String url = apiBaseUrl;
    if (url.endsWith("/")) url.remove(url.length() - 1);
    url += "/api/firmware/v1/check";
    const std::string body = serializeReport(report);

    esp_http_client_config_t config = {};
    config.url = url.c_str();
    config.method = HTTP_METHOD_POST;
    config.timeout_ms = 30000;
    config.buffer_size = 4096;
    config.buffer_size_tx = 2048;
    config.crt_bundle_attach = FIRMWARE_CRT_BUNDLE_ATTACH;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == nullptr) {
        error = "failed to initialize HTTPS client";
        return false;
    }
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "Accept-Encoding", "identity");
    esp_http_client_set_header(client, "X-RAD-Firmware-Provenance-Capability",
                               "1");
    if (!report.firmwareProvenance.empty()) {
        const std::string provenanceId =
            provenance::tokenId(report.firmwareProvenance);
        esp_http_client_set_header(client, "X-RAD-Firmware-Provenance",
                                   report.firmwareProvenance.c_str());
        if (!provenanceId.empty()) {
            esp_http_client_set_header(client, "X-RAD-Firmware-Provenance-ID",
                                       provenanceId.c_str());
        }
    }
    if (!report.firmwareHash.empty())
        esp_http_client_set_header(client, "X-RAD-Firmware-Image-SHA256",
                                   report.firmwareHash.c_str());

    bool success = false;
    const esp_err_t openResult = esp_http_client_open(client, body.size());
    if (openResult != ESP_OK) {
        error = "firmware check connection failed: " +
                String(esp_err_to_name(openResult));
    } else if (esp_http_client_write(client, body.data(), body.size()) !=
               static_cast<int>(body.size())) {
        error = "firmware check request write failed";
    } else {
        esp_http_client_fetch_headers(client);
        const int status = esp_http_client_get_status_code(client);
        if (answered != nullptr) *answered = status > 0;
        String response;
        char buffer[512];
        int read = 0;
        while ((read = esp_http_client_read(client, buffer, sizeof(buffer))) > 0) {
            if (response.length() + read > 32768) {
                error = "firmware response is too large";
                response.clear();
                break;
            }
            response.concat(buffer, read);
        }
        if (status != 200) {
            error = "firmware check returned HTTP " + String(status);
        } else if (!response.isEmpty()) {
            std::string parseError;
            success = parseDecision(response.c_str(), report.deviceType,
                                    decision, parseError);
            if (!success) error = parseError.c_str();
        }
    }

    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    if (success && !decisionMatchesReport(report, decision)) {
        error = "firmware response does not match device report";
        return false;
    }
    return success;
}

inline std::string sha256Hex(const unsigned char digest[32]) {
    static const char HEX_DIGITS[] = "0123456789abcdef";
    std::string output(64, '0');
    for (std::size_t index = 0; index < 32; ++index) {
        output[index * 2] = HEX_DIGITS[(digest[index] >> 4) & 0x0f];
        output[index * 2 + 1] = HEX_DIGITS[digest[index] & 0x0f];
    }
    return output;
}

// The ESP32's parts for ImageInstall.h.
class ImageConnection {
  public:
    explicit ImageConnection(const std::string &url) : url_(url) {}
    ~ImageConnection() { close(); }
    ImageConnection(const ImageConnection &) = delete;
    ImageConnection &operator=(const ImageConnection &) = delete;

    install::Answer ask(std::uint32_t from) {
        close();
        status_ = 0;
        esp_http_client_config_t config = {};
        config.url = url_.c_str();
        config.method = HTTP_METHOD_GET;
        config.timeout_ms = 20000;
        config.buffer_size = 4096;
        config.crt_bundle_attach = FIRMWARE_CRT_BUNDLE_ATTACH;
        client_ = esp_http_client_init(&config);
        if (client_ == nullptr) return {};
        esp_http_client_set_header(client_, "Accept-Encoding", "identity");
        if (from > 0) {
            char range[32];
            snprintf(range, sizeof(range), "bytes=%lu-",
                     static_cast<unsigned long>(from));
            esp_http_client_set_header(client_, "Range", range);
        }
        if (esp_http_client_open(client_, 0) != ESP_OK) return {};
        const std::int64_t length = esp_http_client_fetch_headers(client_);
        if (length < 0) return {};
        status_ = esp_http_client_get_status_code(client_);
        // It says 0 when the answer doesn't name its length.
        return {status_, length > 0 ? length : -1};
    }

    int read(unsigned char *bytes, std::size_t size) {
        return esp_http_client_read(client_, reinterpret_cast<char *>(bytes),
                                    size);
    }

    void close() {
        if (client_ == nullptr) return;
        esp_http_client_close(client_);
        esp_http_client_cleanup(client_);
        client_ = nullptr;
    }

    void pause(std::uint32_t ms, const char *error) {
        ESP_LOGW("UPDATE", "%s (HTTP %d), trying again in %lu ms", error,
                 status_, static_cast<unsigned long>(ms));
        delay(ms);
    }

    int status() const { return status_; }  // of the last answer

  private:
    const std::string url_;
    esp_http_client_handle_t client_ = nullptr;
    int status_ = 0;
};

class ImageHash {
  public:
    ImageHash() {
        mbedtls_sha256_init(&sha_);
        works_ = mbedtls_sha256_starts_ret(&sha_, 0) == 0;
    }
    ~ImageHash() { mbedtls_sha256_free(&sha_); }
    ImageHash(const ImageHash &) = delete;
    ImageHash &operator=(const ImageHash &) = delete;

    bool add(const unsigned char *bytes, std::size_t size) {
        return works_ && mbedtls_sha256_update_ret(&sha_, bytes, size) == 0;
    }

    std::string end() {
        unsigned char digest[32] = {};
        if (!works_ || mbedtls_sha256_finish_ret(&sha_, digest) != 0) return {};
        return sha256Hex(digest);
    }

  private:
    mbedtls_sha256_context sha_;
    bool works_ = false;
};

class FlashWriter {
  public:
    explicit FlashWriter(int updateCommand) : command_(updateCommand) {}

    bool begin(std::uint32_t size) {
        hasBegun_ = Update.begin(size, command_);
        return hasBegun_;
    }
    bool write(unsigned char *bytes, std::size_t size) {
        return Update.write(bytes, size) == size;
    }
    bool end() { return Update.end(true); }
    void abort() { Update.abort(); }
    bool hasBegun() const { return hasBegun_; }

  private:
    const int command_;
    bool hasBegun_ = false;
};

// Whether this remote has these device files already. Nothing writes to them
// while the remote runs, so their partition is the image they came in, and
// pack_device_files.py makes the same image of the same files.
inline bool hasDeviceFiles(const install::Image &image) {
    const esp_partition_t *partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
    if (partition == nullptr) return false;
    ImageHash hash;
    return install::isThere(
        hash, image,
        [&](std::uint32_t at, unsigned char *bytes, std::size_t size) {
            return esp_partition_read(partition, at, bytes, size) == ESP_OK;
        });
}

// Installs one image of an offer whose provenance verified
// (provenance::stageUpdate). `signedSha256` and `signedSizeBytes` are the
// values the signature vouches for, never the answer's: an offered image that
// differs from them is refused before anything is downloaded, and the
// download is checked against them. After a failure, `hasWritten` tells whether
// the flash may hold a part of the image.
inline bool installSignedArtifact(const Artifact &artifact,
                                  const std::string &signedSha256,
                                  std::uint32_t signedSizeBytes,
                                  int updateCommand, String &error,
                                  bool *hasWritten = nullptr) {
    if (!isSha256(signedSha256) || signedSizeBytes == 0 ||
        artifact.sha256 != signedSha256 ||
        artifact.sizeBytes != signedSizeBytes) {
        error = "image is not the signed image";
        return false;
    }
    const install::Image image{signedSizeBytes, signedSha256};
    if (updateCommand == U_SPIFFS && hasDeviceFiles(image)) {
        ESP_LOGI("UPDATE", "The device files are the same, nothing to load");
        return true;
    }
    // The device files wait in PSRAM until all of them are there. Without
    // enough of it (a remote has 8 MB, the files take 3.4) they go straight into
    // the flash, like the firmware into its second slot.
    std::unique_ptr<unsigned char, decltype(&heap_caps_free)> memory(
        updateCommand == U_SPIFFS
            ? static_cast<unsigned char *>(
                  heap_caps_malloc(signedSizeBytes, MALLOC_CAP_SPIRAM))
            : nullptr,
        heap_caps_free);
    ImageConnection connection(artifact.url);
    ImageHash hash;
    FlashWriter flash(updateCommand);
    const char *failure =
        memory != nullptr
            ? install::replace(connection, hash, image, memory.get(), flash)
            : install::stream(connection, hash, image, flash);
    if (hasWritten != nullptr) *hasWritten = flash.hasBegun();
    if (failure == nullptr) return true;
    error = String(failure) + " (HTTP " + String(connection.status()) + ")";
    return false;
}

}  // namespace firmware

#endif
