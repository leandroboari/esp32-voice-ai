// ESP32 Voice AI — conversa por voz em tempo real com o Gemini Live API.
//
// Microfone INMP441 (I2S0) -> Gemini Live (WebSocket) -> MAX98357A (I2S1)
//
// Requer o core ESP32 para Arduino 3.x (Espressif). Sem bibliotecas externas.

#include <WiFi.h>
#include <mbedtls/base64.h>
#include <soc/soc.h>
#include <soc/rtc_cntl_reg.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Crie o secrets.h a partir do secrets.h.example"
#endif

#include "config.h"
#include "audio.h"
#include "ws_client.h"

#define STR_(x) #x
#define STR(x) STR_(x)

static WsClient ws;
static bool sessionReady = false;
// true do primeiro áudio da resposta até o turnComplete.
static bool modelSpeaking = false;
static uint32_t lastConnectAttempt = 0;
static uint32_t setupSentAt = 0;

// Tempo máximo esperando o setupComplete antes de reconectar.
static const uint32_t SETUP_TIMEOUT_MS = 15000;

static const size_t MIC_CHUNK_BYTES = MIC_SAMPLE_RATE * 2 * MIC_CHUNK_MS / 1000;

// ---------------------------------------------------------------------------
// Mensagens do Gemini
// ---------------------------------------------------------------------------

// Imprime o valor de "text" que vem logo depois de `key`, se existir.
static void printTranscription(const char *msg, const char *key, const char *label) {
  const char *p = strstr(msg, key);
  if (!p) return;
  p = strstr(p, "\"text\"");
  if (!p) return;
  p = strchr(p + 6, '"');
  if (!p) return;
  p++;
  const char *end = p;
  while (*end && !(*end == '"' && end[-1] != '\\')) end++;
  Serial.printf("[%s] %.*s\n", label, (int)(end - p), p);
}

// As mensagens do Gemini chegam em pedaços (ver WsClient). O áudio — campos
// "data" em base64 — é decodificado e tocado conforme chega; o resto do JSON,
// que é pequeno, fica em `msgText` (com "data":"") para ser analisado no fim.
static char msgText[4096];
static size_t msgTextLen = 0;
static char recent[16];       // últimos caracteres fora do áudio, para achar "data"
static size_t recentLen = 0;
static bool inAudioData = false;
static bool msgHadAudio = false;
static char b64[1024];        // múltiplo de 4
static size_t b64Len = 0;

static void decodeAndPlay() {
  static uint8_t pcm[sizeof(b64) / 4 * 3];
  if (b64Len == 0) return;
  size_t outLen = 0;
  if (mbedtls_base64_decode(pcm, sizeof(pcm), &outLen, (const unsigned char *)b64, b64Len) == 0) {
    modelSpeaking = true;
    audioPlay(pcm, outLen & ~1u);
  } else {
    Serial.println("[gemini] base64 inválido");
  }
  b64Len = 0;
}

// true se `recent` termina em "data": seguido da aspa recém-lida.
static bool atDataValue() {
  int i = (int)recentLen - 2;
  bool colon = false;
  while (i >= 0 && (recent[i] == ':' || recent[i] == ' ' || recent[i] == '\n' || recent[i] == '\r' || recent[i] == '\t')) {
    if (recent[i] == ':') colon = true;
    i--;
  }
  return colon && i >= 5 && memcmp(recent + i - 5, "\"data\"", 6) == 0;
}

static void onMessage(const char *msg, size_t len, bool hadAudio) {
  if (strstr(msg, "\"setupComplete\"")) {
    sessionReady = true;
    audioFlushMic();
    Serial.println("[gemini] sessão pronta, pode falar!");
    return;
  }
  if (strstr(msg, "\"interrupted\"")) {
    modelSpeaking = false;
    audioStopPlayback();
    Serial.println("[gemini] interrompido");
  }

  printTranscription(msg, "\"inputTranscription\"", "você");
  printTranscription(msg, "\"outputTranscription\"", "gemini");

  if (strstr(msg, "\"turnComplete\"")) {
    modelSpeaking = false;
    Serial.println("[gemini] fim da resposta");
  } else if (strstr(msg, "\"goAway\"")) {
    Serial.println("[gemini] o servidor vai encerrar a sessão em breve");
  } else if (strstr(msg, "\"error\"")) {
    Serial.printf("[gemini] erro: %.*s\n", (int)min(len, (size_t)500), msg);
  } else if (!hadAudio && !strstr(msg, "Transcription\"") && !strstr(msg, "\"usageMetadata\"")) {
    Serial.printf("[gemini] %.*s\n", (int)min(len, (size_t)200), msg);
  }
}

static void onFragment(const char *data, size_t len, bool first, bool last) {
  if (first) {
    msgTextLen = 0;
    recentLen = 0;
    inAudioData = false;
    msgHadAudio = false;
    b64Len = 0;
  }
  for (size_t i = 0; i < len; i++) {
    char c = data[i];
    if (inAudioData) {
      if (c != '"') {
        if (c != '\\') {  // ignora escapes como "\/"
          b64[b64Len++] = c;
          if (b64Len == sizeof(b64)) decodeAndPlay();
        }
        continue;
      }
      decodeAndPlay();  // fim do campo "data"
      inAudioData = false;
    }
    if (msgTextLen < sizeof(msgText) - 1) msgText[msgTextLen++] = c;
    if (recentLen == sizeof(recent)) memmove(recent, recent + 1, --recentLen);
    recent[recentLen++] = c;
    if (c == '"' && atDataValue()) {
      inAudioData = true;
      msgHadAudio = true;
    }
  }
  if (last) {
    msgText[msgTextLen] = 0;
    onMessage(msgText, msgTextLen, msgHadAudio);
  }
}

// ---------------------------------------------------------------------------
// Sessão
// ---------------------------------------------------------------------------
static bool sendSetup() {
  static const char setup[] =
    "{\"setup\":{"
      "\"model\":\"models/" GEMINI_MODEL "\","
      "\"generationConfig\":{"
        "\"responseModalities\":[\"AUDIO\"],"
        "\"speechConfig\":{\"voiceConfig\":{\"prebuiltVoiceConfig\":{\"voiceName\":\"" GEMINI_VOICE "\"}}}"
      "},"
      "\"systemInstruction\":{\"parts\":[{\"text\":\"" GEMINI_SYSTEM_PROMPT "\"}]},"
      "\"realtimeInputConfig\":{\"automaticActivityDetection\":{"
        "\"endOfSpeechSensitivity\":\"" GEMINI_END_SENSITIVITY "\","
        "\"silenceDurationMs\":" STR(GEMINI_SILENCE_MS)
      "}},"
      "\"inputAudioTranscription\":{},"
      "\"outputAudioTranscription\":{}"
    "}}";
  size_t len = strlen(setup);
  Serial.printf("[gemini] enviando setup (%u bytes)\n", (unsigned)len);
  return ws.sendText(setup, len);
}

static void connectGemini() {
  Serial.printf("[gemini] conectando (%s)... heap livre: %u\n", GEMINI_MODEL, ESP.getFreeHeap());
  sessionReady = false;
  modelSpeaking = false;
  if (!ws.connect(GEMINI_HOST, 443, GEMINI_PATH "?key=" GEMINI_API_KEY)) return;
  if (!sendSetup()) {
    Serial.println("[gemini] falha ao enviar o setup");
    ws.close();
    return;
  }
  setupSentAt = millis();
  Serial.println("[gemini] conectado, aguardando setupComplete");
}

static void sendMicChunk(const uint8_t *pcm, size_t bytes) {
  static const char head[] = "{\"realtimeInput\":{\"audio\":{\"mimeType\":\"audio/pcm;rate=16000\",\"data\":\"";
  static const char tail[] = "\"}}}";
  static char json[sizeof(head) + (MIC_SAMPLE_RATE * 2 * MIC_CHUNK_MS / 1000) * 4 / 3 + 8 + sizeof(tail)];

  size_t pos = sizeof(head) - 1;
  memcpy(json, head, pos);
  size_t b64Len = 0;
  mbedtls_base64_encode((unsigned char *)json + pos, sizeof(json) - pos, &b64Len, pcm, bytes);
  pos += b64Len;
  memcpy(json + pos, tail, sizeof(tail) - 1);
  pos += sizeof(tail) - 1;

  ws.sendText(json, pos);
}

// Mostra por que o ESP32 reiniciou (ajuda a separar falta de energia de travamento).
static void printResetReason() {
  const char *reason;
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  reason = "ligado na energia"; break;
    case ESP_RST_EXT:      reason = "botão de reset"; break;
    case ESP_RST_SW:       reason = "reinício por software"; break;
    case ESP_RST_PANIC:    reason = "TRAVAMENTO do firmware (panic)"; break;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      reason = "TRAVAMENTO do firmware (watchdog)"; break;
    case ESP_RST_BROWNOUT: reason = "QUEDA DE TENSÃO (brownout)"; break;
    default:               reason = "outro"; break;
  }
  Serial.printf("[boot] motivo do último reinício: %s\n", reason);
}

// ---------------------------------------------------------------------------
void setup() {
#if DISABLE_BROWNOUT
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);
#endif
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== ESP32 Voice AI ===");
  printResetReason();
#if DISABLE_BROWNOUT
  Serial.println("[boot] detector de brownout DESATIVADO");
#endif

  if (!audioBegin()) {
    Serial.println("Falha no áudio. Verifique as ligações.");
    while (true) delay(1000);
  }

  ws.onMessage(onFragment);

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // menor latência
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("[wifi] conectando a %s", WIFI_SSID);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print('.');
  }
  Serial.printf("\n[wifi] conectado, IP %s\n", WiFi.localIP().toString().c_str());
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    sessionReady = false;
    delay(500);
    return;
  }

  if (!ws.connected()) {
    sessionReady = false;
    if (millis() - lastConnectAttempt > 5000 || lastConnectAttempt == 0) {
      lastConnectAttempt = millis();
      connectGemini();
    }
    delay(10);
    return;
  }

  ws.poll();
  if (!sessionReady) {
    if (ws.connected() && millis() - setupSentAt > SETUP_TIMEOUT_MS) {
      Serial.printf("[gemini] sem setupComplete após %u s (available=%d, heap=%u). Reconectando.\n",
                    (unsigned)(SETUP_TIMEOUT_MS / 1000), ws.available(), ESP.getFreeHeap());
      ws.close();
      lastConnectAttempt = millis();
    }
    return;
  }

#if ECHO_MUTE
  if (modelSpeaking || audioIsPlaying()) {
    audioFlushMic();
    delay(5);
    return;
  }
#endif

  static uint8_t chunk[MIC_SAMPLE_RATE * 2 * MIC_CHUNK_MS / 1000];
  static size_t filled = 0;
  filled += audioReadMic(chunk + filled, MIC_CHUNK_BYTES - filled, pdMS_TO_TICKS(5));
  if (filled == MIC_CHUNK_BYTES) {
    sendMicChunk(chunk, filled);
    filled = 0;
  }
}
