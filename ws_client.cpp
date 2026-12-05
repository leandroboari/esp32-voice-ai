#include "ws_client.h"

#include <mbedtls/base64.h>

// Tamanho máximo de uma mensagem recebida.
static const size_t WS_MAX_MESSAGE = 512 * 1024;

bool WsClient::connect(const char *host, uint16_t port, const char *path) {
  close();
  client_.setInsecure();  // sem verificação de certificado (suficiente para testes)
  client_.setTimeout(10000);  // ms
  if (!client_.connect(host, port)) {
    Serial.println("[ws] falha na conexão TLS");
    return false;
  }

  uint8_t keyRaw[16];
  for (int i = 0; i < 16; i++) keyRaw[i] = (uint8_t)esp_random();
  unsigned char key[32];
  size_t keyLen = 0;
  mbedtls_base64_encode(key, sizeof(key), &keyLen, keyRaw, sizeof(keyRaw));
  key[keyLen] = 0;

  client_.printf(
    "GET %s HTTP/1.1\r\n"
    "Host: %s\r\n"
    "Upgrade: websocket\r\n"
    "Connection: Upgrade\r\n"
    "Sec-WebSocket-Key: %s\r\n"
    "Sec-WebSocket-Version: 13\r\n"
    "\r\n",
    path, host, (const char *)key);

  String status = client_.readStringUntil('\n');
  if (status.indexOf(" 101") < 0) {
    Serial.printf("[ws] handshake recusado: %s\n", status.c_str());
    // Mostra o corpo da resposta, útil para erros de chave ou modelo.
    uint32_t start = millis();
    while (millis() - start < 2000 && client_.connected()) {
      while (client_.available()) Serial.write(client_.read());
      delay(10);
    }
    Serial.println();
    client_.stop();
    return false;
  }
  // Ignora os demais cabeçalhos.
  for (;;) {
    String line = client_.readStringUntil('\n');
    if (line.length() <= 1) break;
  }

  open_ = true;
  return true;
}

void WsClient::close() {
  if (open_ && client_.connected()) sendFrame(0x8, nullptr, 0);
  client_.stop();
  open_ = false;
  resetMessage();
}

bool WsClient::connected() {
  return open_ && client_.connected();
}

void WsClient::resetMessage() {
  free(msg_);
  msg_ = nullptr;
  msgLen_ = 0;
}

bool WsClient::readExact(uint8_t *dst, size_t len, uint32_t timeoutMs) {
  uint32_t start = millis();
  while (len > 0) {
    int n = client_.read(dst, len);
    if (n > 0) {
      dst += n;
      len -= n;
      start = millis();
      continue;
    }
    if (!client_.connected() || millis() - start > timeoutMs) return false;
    delay(1);
  }
  return true;
}

bool WsClient::sendFrame(uint8_t opcode, const uint8_t *data, size_t len) {
  uint8_t header[14];
  size_t h = 0;
  header[h++] = 0x80 | opcode;  // FIN + opcode
  if (len < 126) {
    header[h++] = 0x80 | len;   // cliente sempre mascara
  } else if (len < 65536) {
    header[h++] = 0x80 | 126;
    header[h++] = len >> 8;
    header[h++] = len & 0xFF;
  } else {
    header[h++] = 0x80 | 127;
    for (int i = 7; i >= 0; i--) header[h++] = (uint64_t)len >> (8 * i);
  }
  uint8_t mask[4];
  uint32_t r = esp_random();
  memcpy(mask, &r, 4);
  memcpy(header + h, mask, 4);
  h += 4;
  if (client_.write(header, h) != h) return false;

  uint8_t chunk[512];
  size_t off = 0;
  while (off < len) {
    size_t n = min(sizeof(chunk), len - off);
    for (size_t i = 0; i < n; i++) chunk[i] = data[off + i] ^ mask[(off + i) & 3];
    size_t done = 0;
    while (done < n) {
      size_t w = client_.write(chunk + done, n - done);
      if (w == 0) return false;
      done += w;
    }
    off += n;
  }
  return true;
}

bool WsClient::sendText(const char *data, size_t len) {
  if (!connected()) return false;
  return sendFrame(0x1, (const uint8_t *)data, len);
}

void WsClient::poll() {
  while (connected() && client_.available() >= 2) {
    uint8_t hdr[2];
    if (!readExact(hdr, 2, 5000)) break;

    bool fin = hdr[0] & 0x80;
#if WS_DEBUG
    Serial.printf("[ws] frame op=%u fin=%u len7=%u\n", hdr[0] & 0x0F, fin ? 1 : 0, hdr[1] & 0x7F);
#endif
    uint8_t opcode = hdr[0] & 0x0F;
    bool masked = hdr[1] & 0x80;
    uint64_t len = hdr[1] & 0x7F;

    if (len == 126) {
      uint8_t ext[2];
      if (!readExact(ext, 2, 5000)) break;
      len = ((uint16_t)ext[0] << 8) | ext[1];
    } else if (len == 127) {
      uint8_t ext[8];
      if (!readExact(ext, 8, 5000)) break;
      len = 0;
      for (int i = 0; i < 8; i++) len = (len << 8) | ext[i];
    }
    uint8_t mask[4] = {0, 0, 0, 0};
    if (masked && !readExact(mask, 4, 5000)) break;

    if (opcode >= 0x8) {
      // Frames de controle: no máximo 125 bytes.
      uint8_t ctrl[125];
      if (len > sizeof(ctrl) || !readExact(ctrl, len, 5000)) break;
      if (opcode == 0x9) {
        sendFrame(0xA, ctrl, len);  // ping -> pong
      } else if (opcode == 0x8) {
        if (len >= 2) {
          uint16_t code = (ctrl[0] << 8) | ctrl[1];
          Serial.printf("[ws] servidor fechou a conexão (%u): %.*s\n", code, (int)len - 2, ctrl + 2);
        } else {
          Serial.println("[ws] servidor fechou a conexão");
        }
        client_.stop();
        open_ = false;
        resetMessage();
        return;
      }
      continue;
    }

    // Texto (0x1), binário (0x2) ou continuação (0x0).
    if (msgLen_ + len > WS_MAX_MESSAGE) {
      Serial.printf("[ws] mensagem grande demais (%u bytes)\n", (unsigned)(msgLen_ + len));
      close();
      return;
    }
    char *buf = (char *)realloc(msg_, msgLen_ + len + 1);
    if (!buf) {
      Serial.printf("[ws] sem memória para %u bytes\n", (unsigned)(msgLen_ + len));
      close();
      return;
    }
    msg_ = buf;
    if (!readExact((uint8_t *)msg_ + msgLen_, len, 10000)) {
      Serial.println("[ws] tempo esgotado lendo mensagem");
      close();
      return;
    }
    if (masked) {
      for (size_t i = 0; i < len; i++) msg_[msgLen_ + i] ^= mask[i & 3];
    }
    msgLen_ += len;

    if (fin) {
      msg_[msgLen_] = 0;
#if WS_DEBUG
      Serial.printf("[ws] mensagem %u bytes: %.120s\n", (unsigned)msgLen_, msg_);
#endif
      if (handler_) handler_(msg_, msgLen_);
      resetMessage();
    }
  }

  if (open_ && !client_.connected()) {
    Serial.println("[ws] conexão perdida");
    open_ = false;
    resetMessage();
  }
}

int WsClient::available() {
  return client_.available();
}
