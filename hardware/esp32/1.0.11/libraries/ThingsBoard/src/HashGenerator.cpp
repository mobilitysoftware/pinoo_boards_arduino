// Header include.
#include "HashGenerator.h"

#if THINGSBOARD_ENABLE_OTA

// Library includes.
#include <sstream>
#include <iomanip>

HashGenerator::HashGenerator() :
    m_ctx(),
    m_type(MBEDTLS_MD_NONE)
{
    // Nothing to do
}

HashGenerator::~HashGenerator(void) {
    // Ensures to clean up the mbedtls memory after it has been used
    mbedtls_md_free(&m_ctx);
}

void HashGenerator::start(const mbedtls_md_type_t& type) {
    // Pinoo: mbedtls_md_free is safe on a zeroed or freed context, so no private field check is needed.
    // (The old check broke on ESP32 core 4.x, where the mbedtls_md_context_t fields are hidden.)
    mbedtls_md_free(&m_ctx);
    m_type = type;
    // Initialize the context
    mbedtls_md_init(&m_ctx);
    // Choose the hash function
    mbedtls_md_setup(&m_ctx, mbedtls_md_info_from_type(type), 0);
    // Start the hash
    mbedtls_md_starts(&m_ctx);
}

bool HashGenerator::update(const uint8_t* data, const size_t& len) {
    return mbedtls_md_update(&m_ctx, data, len) == 0;
}

std::string HashGenerator::get_hash_string() {
    // Calculate the current hash value
    uint8_t hash[MBEDTLS_MD_MAX_SIZE];
    finish(hash);

    // Convert the hash value to a string
    std::stringstream ss;
    for (size_t i = 0; i < mbedtls_md_get_size(mbedtls_md_info_from_type(m_type)); i++)
        ss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(hash[i]);
    return ss.str();
}

void HashGenerator::finish(unsigned char *hash) {
    mbedtls_md_finish(&m_ctx, hash);
}

#endif // THINGSBOARD_ENABLE_OTA
