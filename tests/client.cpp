#include "WebSocketClient.h"
#include <Hash.h>
#include <base64.h>
#include <cassert>

struct Server : WiFiClient {
	bool online = false, reject = false, badKey = false, truncated = false;
	String input, output;
	int writes = 0;
	int connect(const char*, uint16_t) override { return online = !reject; }
	uint8_t connected() override { return online; }
	void stop() override { online = false; input.clear(); }
	int available() override { return input.size(); }
	int read() override {
		uint8_t c = input.front();
		input.erase(0, 1);
		return c;
	}
	size_t write(const uint8_t *data, size_t n) override {
		assert(online);
		++writes;
		output.append((const char*)data, n);
		if (output.startsWith("GET ")) {
			assert(output.startsWith("GET /chat HTTP/1.1\r\nHost: board:81\r\n"));
			String prefix = "Sec-WebSocket-Key: ";
			String key = output.substr(output.find(prefix) + prefix.size(), 24);
			assert(key.substr(22) == "==");
			uint8_t digest[20];
			sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", digest);
			input = "HTTP/1.1 101 Switching Protocols\r\nconnection: keep-alive, UPGRADE\r\n"
				"Upgrade:WebSocket\r\nSec-WebSocket-Accept: " + base64::encode(digest, 20) + "\r\n";
			if (badKey) input[input.size() - 3] = '!';
			if (!truncated) input += "\r\n";
			output.clear();
		}
		return n;
	}
	void expect(uint8_t first, String data) {
		assert(output.size() == data.size() + 6);
		assert((uint8_t)output[0] == first && (uint8_t)output[1] == (128 | data.size()));
		for (size_t i = 0; i < data.size(); ++i)
			assert((output[6+i] ^ output[2+i%4]) == data[i]);
		output.clear();
	}
};

int main() {
	Server server;
	WebSocketClient ws(server);
	auto connect = [&] { return ws.connect("board", "/chat", 81); };
	ws.setAuthorizationHeader("Bearer token\r\nExtra: invalid");
	assert(!connect() && !server.online && !server.writes);
	ws.setAuthorizationHeader("");
	assert(!ws.connect("board", "/chat", 65536));
	server.reject = true;
	assert(!connect() && !ws.isConnected());
	server.reject = false;
	server.badKey = true;
	assert(!connect() && !server.online);
	server.badKey = false;
	server.truncated = true;
	assert(!connect() && !server.online);
	server.truncated = false;
	assert(connect());
	String msg;
	unsigned long now = millis();
	assert(!ws.getMessage(msg) && millis() == now);
	assert(ws.available() == 0);
	String large(257, 'x');
	server.writes = 0;
	ws.send(large);
	assert(server.writes == 4 && server.output.size() == 265);
	assert(server.output.substr(0, 4) == "\x81\xfe\x01\x01");
	for (size_t i = 0; i < large.size(); ++i)
		assert((server.output[8+i] ^ server.output[4+i%4]) == large[i]);
	server.output.clear();
	ws.setMaxMessageSize(257);
	server.input = "\x81\x7e\x01\x01" + large;
	assert(ws.available() == 261 && ws.getMessage(msg) && msg == large);
	server.input = "\x81\x7e\x01\x02";
	assert(!ws.getMessage(msg) && !server.online && !ws.available() && millis() == now);
	assert(connect());
	ws.send("hello");
	server.expect(0x81, "hello");
	server.input = "\x89\x02hi\x81\x02ok\x88\x02\x03\xe8";
	assert(!ws.getMessage(msg));
	server.expect(0x8a, "hi");
	assert(ws.getMessage(msg) && msg == "ok");
	assert(!ws.getMessage(msg) && !ws.isConnected());
	server.expect(0x88, "\x03\xe8");
	assert(connect());
	server.input = "\x81\x02x";
	assert(!ws.getMessage(msg) && !ws.isConnected());
	assert(connect());
	ws.disconnect();
	server.expect(0x88, "\x03\xe8");
	assert(!server.online);
}
