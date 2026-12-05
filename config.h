#pragma once

#include <driver/i2s_std.h>

// ---------------------------------------------------------------------------
// Modelo
// ---------------------------------------------------------------------------
// Nome do modelo do Gemini Live API (sem o prefixo "models/").
#define GEMINI_MODEL "gemini-3.1-flash-live-preview"

// Voz pré-definida usada na resposta (ex.: Puck, Charon, Kore, Fenrir, Aoede).
#define GEMINI_VOICE "Puck"

// Instrução de sistema enviada no início da sessão.
#define GEMINI_SYSTEM_PROMPT \
  "Você é um assistente de voz rodando em um ESP32. " \
  "Responda sempre em português do Brasil, de forma curta e natural."

#define GEMINI_HOST "generativelanguage.googleapis.com"
#define GEMINI_PATH "/ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent"

// ---------------------------------------------------------------------------
// Microfone INMP441 — I2S0
// ---------------------------------------------------------------------------
#define MIC_I2S_PORT     I2S_NUM_0
#define MIC_PIN_SCK      26
#define MIC_PIN_WS       25
#define MIC_PIN_SD       33
#define MIC_SAMPLE_RATE  16000          // exigido pelo Gemini Live
// L/R em GND = canal esquerdo. Se o áudio vier mudo, troque para I2S_STD_SLOT_RIGHT.
#define MIC_SLOT         I2S_STD_SLOT_LEFT
// O INMP441 entrega 24 bits em palavra de 32. Deslocamento menor = mais ganho.
#define MIC_SHIFT        14

// Duração de cada pacote de áudio enviado ao Gemini (ms).
#define MIC_CHUNK_MS     100

// ---------------------------------------------------------------------------
// Amplificador MAX98357A — I2S1
// ---------------------------------------------------------------------------
#define SPK_I2S_PORT     I2S_NUM_1
#define SPK_PIN_BCLK     27
#define SPK_PIN_LRC      14
#define SPK_PIN_DIN      22
#define SPK_SAMPLE_RATE  24000          // saída do Gemini Live
// Volume de 0 a 100.
#define SPK_VOLUME       60

// Buffer de reprodução (bytes de PCM 16 bits mono a 24 kHz; 48000 = 1 s).
#define SPK_BUFFER_BYTES 32000

// ---------------------------------------------------------------------------
// Eco
// ---------------------------------------------------------------------------
// Enquanto o alto-falante toca, o microfone não é enviado, para a IA não ouvir
// a própria voz. Isso desativa a interrupção por voz (barge-in).
#define ECHO_MUTE        1
// Tempo extra (ms) de microfone mudo depois que o áudio termina.
#define ECHO_TAIL_MS     400
