#include <Arduino.h>
#ifdef ESP32
#include <WiFi.h>
#else
#include <ESP8266WiFi.h>
#endif
#include <WebSocketClient.h>

// Replace with the LAN address and port of your WebSocket server.
const char *host = "192.168.1.100";
const int port = 8080;
WebSocketClient ws;

void setup() {
	Serial.begin(115200);
	WiFi.begin("MyWifi", "secret");
	while (WiFi.status() != WL_CONNECTED)
		delay(500);
}

void loop() {
	if (!ws.isConnected()) {
		if (!ws.connect(host, "/", port)) {
			Serial.println("WebSocket connection failed; check host, path and port");
			delay(5000);
			return;
		}
		Serial.println("Connected");
		ws.send("hello");
	}

	String msg;
	if (ws.getMessage(msg))
		Serial.println(msg);
	delay(10);
}
