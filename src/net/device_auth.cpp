#include "device_auth.h"
#include <Preferences.h>
#include <esp_random.h>
#include "mbedtls/md.h"
#include "mbedtls/pkcs5.h"
#include "safe_serial.h"   // Serial that never waits (see the header)

static const uint32_t ITERATIONS = 4000;   // about a quarter of a second on the ESP32-S3
static const size_t SALT_LEN = 16, HASH_LEN = 32;

static bool derive(const String &pw, const uint8_t *salt, uint32_t iterations, uint8_t *out) {
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);
    bool ok = mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1) == 0 &&
              mbedtls_pkcs5_pbkdf2_hmac(&ctx, (const unsigned char *)pw.c_str(), pw.length(), salt, SALT_LEN,
                                        iterations, HASH_LEN, out) == 0;
    mbedtls_md_free(&ctx);
    return ok;
}

bool authHasPassword() {
    Preferences p;
    p.begin("auth", true);
    bool has = p.getBytesLength("hash") == HASH_LEN && p.getBytesLength("salt") == SALT_LEN;
    p.end();
    return has;
}

bool authSetPassword(const String &pw) {
    if (pw.length() < PASSWORD_MIN || pw.length() > PASSWORD_MAX) return false;
    uint8_t salt[SALT_LEN], hash[HASH_LEN];
    esp_fill_random(salt, sizeof(salt));
    if (!derive(pw, salt, ITERATIONS, hash)) return false;
    Preferences p;
    p.begin("auth", false);
    p.putBytes("salt", salt, sizeof(salt));
    p.putBytes("hash", hash, sizeof(hash));
    p.putUInt("iter", ITERATIONS);
    p.end();
    Serial.println("auth: deck password set");
    return true;
}

bool authCheckPassword(const String &pw) {
    if (pw.length() == 0 || pw.length() > PASSWORD_MAX) return false;
    uint8_t salt[SALT_LEN], stored[HASH_LEN], hash[HASH_LEN];
    Preferences p;
    p.begin("auth", true);
    bool have = p.getBytes("salt", salt, SALT_LEN) == SALT_LEN && p.getBytes("hash", stored, HASH_LEN) == HASH_LEN;
    uint32_t iterations = p.getUInt("iter", ITERATIONS);
    p.end();
    if (!have || !derive(pw, salt, iterations, hash)) return false;
    uint8_t diff = 0;   // compare every byte, so timing doesn't hint at how close a guess was
    for (size_t i = 0; i < HASH_LEN; i++) diff |= hash[i] ^ stored[i];
    return diff == 0;
}

void authClearPassword() {
    Preferences p;
    p.begin("auth", false);
    p.clear();
    p.end();
    Serial.println("auth: deck password cleared");
}

const char *authPasswordProblem(const String &pw, const String &confirm) {
    if (pw.length() < PASSWORD_MIN) return "The deck password needs at least 6 characters.";
    if (pw.length() > PASSWORD_MAX) return "The deck password can be at most 64 characters.";
    if (pw != confirm) return "The two deck passwords don't match.";
    return nullptr;
}
