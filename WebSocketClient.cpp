#include "WebSocketClient.h"
#include <WiFiClientSecure.h>
#include <base64.h>
#ifdef ESP32
#include <mbedtls/md.h>
#include <esp_system.h>
#else
#include <Hash.h>
#endif

static const uint8_t WS_TEXT = 1, WS_BINARY = 2, WS_CLOSE = 8, WS_PING = 9, WS_PONG = 10;
static const unsigned long READ_TIMEOUT_MS = 5000;

WebSocketClient::WebSocketClient(bool secure)
	: ownedClient(secure ? new WiFiClientSecure : new WiFiClient), client(ownedClient.get()) {}

WebSocketClient::WebSocketClient(WiFiClient& transport) : client(&transport) {}

WebSocketClient::~WebSocketClient() {
	if (websocketEstablished)
		disconnect();
}

void WebSocketClient::setAuthorizationHeader(String header) {
	authorizationHeader = header;
}

// Don't let a sketch's randomSeed() make nonces or masks predictable.
static uint8_t randomByte() {
#ifdef ESP32
	return (uint8_t)esp_random();
#else
	return (uint8_t)secureRandom(256);
#endif
}

static bool containsToken(const String& value, const String& token) {
	int start = 0;
	while (true) {
		int end = value.indexOf(',', start);
		String item = end < 0 ? value.substring(start) : value.substring(start, end);
		item.trim();
		if (item.equalsIgnoreCase(token))
			return true;
		if (end < 0)
			return false;
		start = end + 1;
	}
}

static bool singleLine(const String& value) {
	return value.indexOf('\r') < 0 && value.indexOf('\n') < 0;
}

bool WebSocketClient::connect(String host, String path, int port) {
	if (websocketEstablished)
		disconnect();
	if (!host.length() || !path.startsWith("/") || port < 1 || port > 65535 ||
		!singleLine(host) || !singleLine(path) || !singleLine(authorizationHeader))
		return false;
	if (!client->connect(host.c_str(), port) || !handshake(host, path, port)) {
		stop();
		return false;
	}
	websocketEstablished = true;
	return true;
}

bool WebSocketClient::handshake(const String& host, const String& path, int port) {
	uint8_t nonce[16];
	for (auto& byte : nonce)
		byte = randomByte();
	String key = base64::encode(nonce, sizeof(nonce));
	if (key.length() != 24)
		return false;
	String request = "GET " + path + " HTTP/1.1\r\n"
		"Host: " + host + ":" + String(port) + "\r\n"
		"Connection: Upgrade\r\n"
		"Upgrade: websocket\r\n"
		"Sec-WebSocket-Version: 13\r\n"
		"Sec-WebSocket-Key: " + key + "\r\n";
	if (authorizationHeader.length())
		request += "Authorization: " + authorizationHeader + "\r\n";
	request += "\r\n";
	if (client->write((const uint8_t*)request.c_str(), request.length()) != request.length())
		return false;

	key += "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
	uint8_t digest[20];
#ifdef ESP32
	if (mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA1),
			(const uint8_t*)key.c_str(), key.length(), digest) != 0)
		return false;
#else
	sha1(key, digest);
#endif
	String expected = base64::encode(digest, sizeof(digest));
	if (expected.length() != 28)
		return false;
	bool status = false, upgrade = false, websocket = false, accepted = false;
	unsigned long start = millis();
	String line;
	while (true) {
		int c = timedRead(start);
		if (c < 0)
			return false;
		if (c != '\n') {
			if (line.length() >= 1024 || !line.concat((char)c))
				return false;
			continue;
		}
		line.trim();
		if (!status) {
			if (line != "HTTP/1.1 101" && !line.startsWith("HTTP/1.1 101 "))
				return false;
			status = true;
		} else if (!line.length()) {
			return upgrade && websocket && accepted;
		} else {
			int colon = line.indexOf(':');
			if (colon < 1)
				return false;
			String name = line.substring(0, colon);
			String value = line.substring(colon + 1);
			value.trim();
			if (name.equalsIgnoreCase("Connection"))
				upgrade |= containsToken(value, "upgrade");
			else if (name.equalsIgnoreCase("Upgrade"))
				websocket |= containsToken(value, "websocket");
			else if (name.equalsIgnoreCase("Sec-WebSocket-Accept")) {
				if (accepted || value != expected)
					return false;
				accepted = true;
			}
		}
		line = "";
	}
}

bool WebSocketClient::isConnected() {
	return websocketEstablished && client->connected();
}

int WebSocketClient::available() {
	return isConnected() ? client->available() : 0;
}

void WebSocketClient::stop() {
	websocketEstablished = false;
	client->stop();
}

void WebSocketClient::disconnect() {
	if (isConnected())
		sendFrame(WS_CLOSE, "\x03\xe8"); // 1000: normal closure
	stop();
}

void WebSocketClient::send(const String& str) {
	if (isConnected() && !sendFrame(WS_TEXT, str))
		stop();
}

bool WebSocketClient::sendFrame(uint8_t opcode, const String& payload) {
	size_t size = payload.length();
	if (size > 65535)
		return false;
	uint8_t header[8];
	size_t n = 0;
	header[n++] = 0x80 | opcode; // FIN
	if (size > 125) {
		header[n++] = 0x80 | 126;
		header[n++] = size >> 8;
		header[n++] = size & 0xff;
	} else {
		header[n++] = 0x80 | size;
	}
	uint8_t *mask = header + n;
	for (int i = 0; i < 4; ++i)
		mask[i] = randomByte();
	if (client->write(header, n + 4) != n + 4)
		return false;
	// Batch writes without allocating a second copy of the message on the heap.
	uint8_t chunk[128];
	for (size_t offset = 0; offset < size; offset += sizeof(chunk)) {
		size_t count = size - offset;
		if (count > sizeof(chunk))
			count = sizeof(chunk);
		for (size_t i = 0; i < count; ++i)
			chunk[i] = payload[offset + i] ^ mask[(offset + i) % 4];
		if (client->write(chunk, count) != count)
			return false;
	}
	return true;
}

int WebSocketClient::timedRead(unsigned long start) {
	while (millis() - start < READ_TIMEOUT_MS) {
		if (client->available())
			return client->read();
		if (!client->connected())
			break;
		delay(1);
	}
	return -1;
}

bool WebSocketClient::getMessage(String& message) {
	if (available() <= 0)
		return false;

	unsigned long start = millis();
	int first = timedRead(start);
	int length = timedRead(start);
	int opcode = first & 0x0f;
	// Only complete, unmasked server frames are supported.
	if (first < 0 || (first & 0xf0) != 0x80 || length < 0 || length > 126 ||
		(opcode >= WS_CLOSE && length > 125)) {
		stop();
		return false;
	}
	if (length == 126) {
		int high = timedRead(start);
		int low = timedRead(start);
		if (high < 0 || low < 0 || (high == 0 && low < 126)) {
			stop();
			return false;
		}
		length = high * 256 + low;
	}

	if ((opcode < WS_CLOSE && length > maxMessageSize) || (opcode == WS_CLOSE && length == 1)) {
		stop();
		return false;
	}

	String payload;
	if (length && !payload.reserve(length)) {
		stop();
		return false;
	}
	for (int i = 0; i < length; ++i) {
		int c = timedRead(start);
		if (c < 0 || !payload.concat((char)c)) {
			stop();
			return false;
		}
	}
	switch (opcode) {
	case WS_TEXT:
	case WS_BINARY:
		message = std::move(payload);
		return true;
	case WS_PING:
		if (!sendFrame(WS_PONG, payload))
			stop();
		break;
	case WS_PONG:
		break;
	case WS_CLOSE:
		sendFrame(WS_CLOSE, payload);
		stop();
		break;
	default:
		stop();
	}
	return false;
}
