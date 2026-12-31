#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>
#include <strings.h>

// Minimal Arduino surface for exercising the real client on a host.
inline unsigned long clockMs;
inline unsigned long millis() { return clockMs; }
inline void delay(unsigned long ms) { clockMs += ms; }
inline long secureRandom(long n) { return rand() % n; }

struct String : std::string {
	using std::string::string;
	String(std::string s) : std::string(std::move(s)) {}
	explicit String(int i) : std::string(std::to_string(i)) {}
	bool concat(char c) { push_back(c); return true; }
	bool reserve(size_t n) { std::string::reserve(n); return true; }
	int indexOf(char c, size_t start = 0) const { return (int)find(c, start); }
	String substring(size_t start, size_t end = npos) const { return substr(start, end - start); }
	bool startsWith(const char *s) const { return find(s) == 0; }
	bool equalsIgnoreCase(const String& s) const { return !strcasecmp(c_str(), s.c_str()); }
	void trim() {
		erase(find_last_not_of(" \r\n\t") + 1);
		erase(0, find_first_not_of(" \r\n\t"));
	}
};

struct WiFiClient {
	virtual ~WiFiClient() = default;
	virtual int connect(const char*, uint16_t) { return 0; }
	virtual void stop() {}
	virtual uint8_t connected() { return 0; }
	virtual int available() { return 0; }
	virtual int read() { return -1; }
	virtual size_t write(const uint8_t*, size_t) { return 0; }
	virtual size_t write(uint8_t c) { return write(&c, 1); }
};
