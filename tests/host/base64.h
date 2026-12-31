#include <openssl/evp.h>
namespace base64 {
inline String encode(const uint8_t *data, size_t size) {
	String result(4 * ((size + 2) / 3), '\0');
	EVP_EncodeBlock((unsigned char*)result.data(), data, size);
	return result;
}
}
