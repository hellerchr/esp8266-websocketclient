#ifndef WEBSOCKETCLIENT_H
#define WEBSOCKETCLIENT_H

#include <WiFiClient.h>
#include <memory>

class WebSocketClient {
public:
	WebSocketClient(bool secure = false);
	// The caller owns the transport and must keep it alive for this client's lifetime.
	explicit WebSocketClient(WiFiClient& transport);
	~WebSocketClient();

	bool connect(String host, String path, int port);
	bool isConnected();
	int available();
	void setMaxMessageSize(uint16_t bytes) { maxMessageSize = bytes; }
	void disconnect();
	void send(const String& str);
	bool getMessage(String& message);
	void setAuthorizationHeader(String header);

private:
	bool handshake(const String& host, const String& path, int port);
	int timedRead(unsigned long start);
	bool sendFrame(uint8_t opcode, const String& payload);
	void stop();

	std::unique_ptr<WiFiClient> ownedClient;
	WiFiClient *client;
	String authorizationHeader;
	uint16_t maxMessageSize = 65535;
	bool websocketEstablished = false;
};

#endif // WEBSOCKETCLIENT_H
