#pragma once

#include <Arduino.h>
#include <WiFiClientSecure.h>

// 1 = mostra no Monitor Serial cada frame recebido (diagnóstico).
#ifndef WS_DEBUG
#define WS_DEBUG 0
#endif

// Cliente WebSocket mínimo sobre TLS, sem bibliotecas externas.
// Mensagens recebidas são entregues em pedaços de até 1 KB, sem nunca guardar
// a mensagem inteira na memória (evita fragmentar o heap do ESP32).
class WsClient {
public:
  // `first` = primeiro pedaço de uma mensagem; `last` = último.
  typedef void (*MessageHandler)(const char *data, size_t len, bool first, bool last);

  bool connect(const char *host, uint16_t port, const char *path);
  void close();
  bool connected();

  // Envia uma mensagem de texto.
  bool sendText(const char *data, size_t len);

  // Processa os dados recebidos. Chame no loop().
  void poll();

  // Bytes prontos para leitura no socket TLS (diagnóstico).
  int available();

  void onMessage(MessageHandler handler) { handler_ = handler; }

private:
  bool readExact(uint8_t *dst, size_t len, uint32_t timeoutMs);
  bool sendFrame(uint8_t opcode, const uint8_t *data, size_t len);

  WiFiClientSecure client_;
  MessageHandler handler_ = nullptr;
  uint8_t rx_[1024];
  bool open_ = false;
};
