// Falcon's changes to Mbed TLS's configuration (MBEDTLS_USER_CONFIG_FILE). The build is only used where Windows has no TLS 1.2 of its own
// (Windows XP, src/platform/tls_mbed.cpp), so nothing here may need an API newer than that.
#undef MBEDTLS_SSL_PROTO_TLS1_3       // TLS 1.2 is what the servers need; 1.3 brings the PSA key store with it
#undef MBEDTLS_NET_C                  // the sockets are Falcon's own (Mbed TLS's need poll-like calls XP does not have)
#undef MBEDTLS_TIMING_C
#define MBEDTLS_NO_PLATFORM_ENTROPY   // its own source on Windows is bcrypt.dll, which XP does not have
#define MBEDTLS_ENTROPY_HARDWARE_ALT  // mbedtls_hardware_poll in tls_mbed.cpp (RtlGenRandom)
#define MBEDTLS_PLATFORM_GMTIME_R_ALT // its own is gmtime_s, which XP's C runtime does not have
#define MBEDTLS_PLATFORM_SNPRINTF_MACRO snprintf    // its own go through _vsnprintf_s, another XP lacks
#define MBEDTLS_PLATFORM_VSNPRINTF_MACRO vsnprintf
