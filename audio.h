#pragma once

#include <Arduino.h>

// Inicializa microfone (I2S0), alto-falante (I2S1) e as tarefas de áudio.
bool audioBegin();

// Lê até `maxBytes` de PCM 16 bits mono a 16 kHz capturado do microfone.
// Retorna o número de bytes lidos (0 se não houver dados).
size_t audioReadMic(uint8_t *dst, size_t maxBytes, TickType_t wait);

// Descarta o áudio de microfone acumulado.
void audioFlushMic();

// Enfileira PCM 16 bits mono a 24 kHz para tocar. Bloqueia se o buffer estiver cheio.
void audioPlay(const uint8_t *pcm, size_t bytes);

// Para a reprodução e descarta o que estiver no buffer.
void audioStopPlayback();

// true enquanto há áudio tocando (ou tocou há menos de ECHO_TAIL_MS).
bool audioIsPlaying();
