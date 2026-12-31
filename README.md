# esp8266-websocketclient

An Arduino WebSocket client for ESP8266 and ESP32, supporting `ws://` and `wss://`.

## Run the example

1. Start a WebSocket server on your LAN. For a local echo test with Node.js, run
   these commands in a temporary directory on your computer:

   ```sh
   npm install ws
   node -e 'const {WebSocketServer} = require("ws"); new WebSocketServer({port: 8080}).on("connection", s => s.on("message", m => s.send(m.toString())))'
   ```

2. Open [WebsocketSample](examples/WebsocketSample/WebsocketSample.ino). Set
   the Wi-Fi credentials and replace `192.168.1.100` with your computer's LAN IP.
   `localhost` on the board refers to the board itself. Allow TCP port 8080
   through your firewall on the LAN if necessary.
3. Upload and open the serial monitor at 115200 baud. Expect `Connected` and
   then `hello`. Stop the Node server with Ctrl+C when finished.

For a Links2004 `WebSocketsServer` on another board, use that board's IP and
its configured port, e.g. `ws.connect("192.168.1.42", "/", 81)`. Run
`webSocket.loop()` regularly on the server. Pass the hostname **without** a
scheme or port, and supply the endpoint path and port separately. The sample
uses plain TCP; don't send secrets over it.

## TLS (wss://)

Use a configured `WiFiClientSecure` rather than the plain sample client.
`WebSocketClient ws(true)` selects TLS but does not install a trusted CA.
On cores that require trust configuration the connection will fail. Use the
server's DNS name as it appears on the certificate, not an IP address.

```cpp
#include <WiFiClientSecure.h>
#include <WebSocketClient.h>
#include <time.h>

// Replace the placeholder with your server's issuing root CA in PEM format.
static const char rootCA[] = R"PEM(-----BEGIN CERTIFICATE-----
...
-----END CERTIFICATE-----
)PEM";
WiFiClientSecure tls;
WebSocketClient ws(tls);  // The transport must outlive ws.

bool connectSecure() {  // call after Wi-Fi connects
    configTime(0, 0, "pool.ntp.org");
    unsigned long start = millis();
    while (time(nullptr) < 1700000000) {
        if (millis() - start >= 15000) return false;
        delay(100);
    }
#ifdef ESP8266
    static BearSSL::X509List anchors(rootCA);
    tls.setTrustAnchors(&anchors);
#else
    tls.setCACert(rootCA);
#endif
    return ws.connect("example.com", "/socket", 443);
}
```

TLS also works on nonstandard ports: use the port your server listens on.
Check the clock, certificate chain, host, port and path if `connect()` fails.

## Reading and closing

Call `getMessage(msg)` regularly, even if you don't expect data. It returns
`false` immediately when idle, handles ping/pong and close frames internally,
and returns `true` for a complete text or binary message. Check `isConnected()`
to distinguish idle from disconnected. Call `disconnect()` to send a close frame
and stop the transport.

`ws.available()` reports buffered transport bytes, including frame headers and
control frames. It does not guarantee a complete message. To limit RAM use,
call `ws.setMaxMessageSize(8192)` before connecting. Oversized incoming data
frames close the connection before payload allocation. Control frames are
unaffected.

The client supports unfragmented messages up to 65535 bytes, subject to free
RAM. The HTTP upgrade response and each started frame have a five-second read
deadline. Failed handshakes and incomplete frames close the socket; you can
retry with the same client.

## Dependencies

The library uses only components supplied by the Arduino board core. Tested
with ESP8266 core 3.1.2 and Arduino-ESP32 4.0.0. Node.js and the `ws` package
are only needed for the optional local echo server.

## Native regression tests

With a C++17 compiler and OpenSSL development headers, run from the repo root:

```sh
c++ -std=c++17 -Itests/host -I. WebSocketClient.cpp tests/client.cpp -lcrypto -o /tmp/ws-test
/tmp/ws-test
```

## License

[MIT](LICENSE)
