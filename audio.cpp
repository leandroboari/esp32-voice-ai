#include "audio.h"
#include "config.h"

#include <freertos/stream_buffer.h>

static i2s_chan_handle_t micChan = nullptr;
static i2s_chan_handle_t spkChan = nullptr;

static StreamBufferHandle_t micBuf = nullptr;
static StreamBufferHandle_t spkBuf = nullptr;

static volatile bool stopRequested = false;
static volatile uint32_t lastPlayMs = 0;

// ---------------------------------------------------------------------------
// Microfone
// ---------------------------------------------------------------------------
static bool micInit() {
  i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(MIC_I2S_PORT, I2S_ROLE_MASTER);
  if (i2s_new_channel(&chanCfg, nullptr, &micChan) != ESP_OK) return false;

  i2s_std_config_t cfg = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(MIC_SAMPLE_RATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)MIC_PIN_SCK,
      .ws = (gpio_num_t)MIC_PIN_WS,
      .dout = I2S_GPIO_UNUSED,
      .din = (gpio_num_t)MIC_PIN_SD,
      .invert_flags = { .mclk_inv = false, .bclk_inv = false, .ws_inv = false },
    },
  };
  cfg.slot_cfg.slot_mask = MIC_SLOT;

  if (i2s_channel_init_std_mode(micChan, &cfg) != ESP_OK) return false;
  return i2s_channel_enable(micChan) == ESP_OK;
}

static void micTask(void *) {
  static int32_t raw[256];
  static int16_t pcm[256];
  // Filtro passa-altas simples para remover o nível DC do INMP441.
  int32_t prevIn = 0;
  int32_t prevOut = 0;

  for (;;) {
    size_t bytesRead = 0;
    if (i2s_channel_read(micChan, raw, sizeof(raw), &bytesRead, portMAX_DELAY) != ESP_OK) continue;
    size_t n = bytesRead / sizeof(int32_t);

    for (size_t i = 0; i < n; i++) {
      int32_t x = raw[i] >> MIC_SHIFT;
      int32_t y = x - prevIn + (prevOut * 252) / 256;
      prevIn = x;
      prevOut = y;
      if (y > 32767) y = 32767;
      if (y < -32768) y = -32768;
      pcm[i] = (int16_t)y;
    }
    // Se o buffer estiver cheio, o trecho é descartado.
    xStreamBufferSend(micBuf, pcm, n * sizeof(int16_t), 0);
  }
}

size_t audioReadMic(uint8_t *dst, size_t maxBytes, TickType_t wait) {
  return xStreamBufferReceive(micBuf, dst, maxBytes, wait);
}

void audioFlushMic() {
  xStreamBufferReset(micBuf);
}

// ---------------------------------------------------------------------------
// Alto-falante
// ---------------------------------------------------------------------------
static bool spkInit() {
  i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(SPK_I2S_PORT, I2S_ROLE_MASTER);
  chanCfg.auto_clear = true;  // toca silêncio quando não há dados
  if (i2s_new_channel(&chanCfg, &spkChan, nullptr) != ESP_OK) return false;

  i2s_std_config_t cfg = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SPK_SAMPLE_RATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)SPK_PIN_BCLK,
      .ws = (gpio_num_t)SPK_PIN_LRC,
      .dout = (gpio_num_t)SPK_PIN_DIN,
      .din = I2S_GPIO_UNUSED,
      .invert_flags = { .mclk_inv = false, .bclk_inv = false, .ws_inv = false },
    },
  };

  if (i2s_channel_init_std_mode(spkChan, &cfg) != ESP_OK) return false;
  return i2s_channel_enable(spkChan) == ESP_OK;
}

static void spkTask(void *) {
  static int16_t mono[256];
  static int16_t stereo[512];

  for (;;) {
    if (stopRequested) {
      xStreamBufferReset(spkBuf);
      stopRequested = false;
    }

    size_t got = xStreamBufferReceive(spkBuf, mono, sizeof(mono), pdMS_TO_TICKS(20));
    size_t n = got / sizeof(int16_t);
    if (n == 0) continue;

    // O MAX98357A sem o pino SD ligado toca a média de L e R,
    // então o mesmo sinal vai nos dois canais.
    for (size_t i = 0; i < n; i++) {
      int16_t s = (int32_t)mono[i] * SPK_VOLUME / 100;
      stereo[2 * i] = s;
      stereo[2 * i + 1] = s;
    }
    size_t written = 0;
    i2s_channel_write(spkChan, stereo, n * 2 * sizeof(int16_t), &written, portMAX_DELAY);
    lastPlayMs = millis();
  }
}

void audioPlay(const uint8_t *pcm, size_t bytes) {
  while (bytes > 0) {
    size_t sent = xStreamBufferSend(spkBuf, pcm, bytes, pdMS_TO_TICKS(100));
    pcm += sent;
    bytes -= sent;
    if (stopRequested) return;
  }
}

void audioStopPlayback() {
  stopRequested = true;
}

bool audioIsPlaying() {
  if (xStreamBufferBytesAvailable(spkBuf) > 0) return true;
  return (millis() - lastPlayMs) < ECHO_TAIL_MS;
}

// ---------------------------------------------------------------------------
bool audioBegin() {
  micBuf = xStreamBufferCreate(MIC_SAMPLE_RATE, 1);  // 0,5 s de PCM 16 bits
  spkBuf = xStreamBufferCreate(SPK_BUFFER_BYTES, 1);
  if (!micBuf || !spkBuf) {
    Serial.println("[audio] sem memória para os buffers");
    return false;
  }
  if (!micInit()) {
    Serial.println("[audio] falha ao iniciar o microfone (I2S0)");
    return false;
  }
  if (!spkInit()) {
    Serial.println("[audio] falha ao iniciar o alto-falante (I2S1)");
    return false;
  }
  xTaskCreatePinnedToCore(micTask, "mic", 4096, nullptr, 5, nullptr, 1);
  xTaskCreatePinnedToCore(spkTask, "spk", 4096, nullptr, 6, nullptr, 1);
  return true;
}
