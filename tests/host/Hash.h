#include <openssl/sha.h>
inline void sha1(const String& s, uint8_t *digest) {
	SHA1((const uint8_t*)s.data(), s.size(), digest);
}
