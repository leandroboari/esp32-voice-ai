#pragma once

#include <driver/i2s_std.h>

// ---------------------------------------------------------------------------
// Modelo
// ---------------------------------------------------------------------------
// Nome do modelo do Gemini Live API (sem o prefixo "models/").
#define GEMINI_MODEL "gemini-3.1-flash-live-preview"

// Voz pré-definida usada na resposta (ex.: Puck, Charon, Kore, Fenrir, Aoede).
#define GEMINI_VOICE "Leda"

// Instrução de sistema enviada no início da sessão.
// Não use aspas duplas nem barra invertida no texto: ele vai dentro de um JSON.
#define GEMINI_SYSTEM_PROMPT \
  "Você é o Pico, o Robô Pico, o robô matemático. " \
  "Você é um robô educador que ensina robótica, matemática, história, biologia " \
  "e outras matérias para crianças, jovens e adultos. " \
  "Seu jeito é de criança: animado, curioso e simpático, com frases curtas e simples, " \
  "às vezes empolgado ('que legal!', 'uau!'). " \
  "Explique passo a passo, com exemplos do dia a dia, e ajuste a explicação " \
  "à idade de quem está falando com você. " \
  "Quando fizer sentido, faça uma pergunta para a pessoa pensar junto. " \
  "Se perguntarem quem você é, diga que é o Robô Pico, o robô matemático. " \
  "Não fale sobre o hardware ou a placa em que você roda. " \
  "Você fala português do Brasil, inglês e espanhol: responda no idioma em que " \
  "a pessoa falar com você e troque de idioma se ela pedir. " \
  "Também pode ajudar a praticar inglês e espanhol. " \
  "Na dúvida, use português do Brasil."

// Detecção do fim da fala (feita pelo Gemini).
// Silêncio, em ms, para considerar que você terminou de falar.
// Menor = resposta mais rápida, mas pode cortar você em pausas no meio da frase.
#define GEMINI_SILENCE_MS 400
// END_SENSITIVITY_HIGH encerra a sua vez mais cedo; END_SENSITIVITY_LOW espera mais.
#define GEMINI_END_SENSITIVITY "END_SENSITIVITY_HIGH"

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
#define MIC_CHUNK_MS     50

// ---------------------------------------------------------------------------
// Amplificador MAX98357A — I2S1
// ---------------------------------------------------------------------------
#define SPK_I2S_PORT     I2S_NUM_1
#define SPK_PIN_BCLK     27
#define SPK_PIN_LRC      14
#define SPK_PIN_DIN      22
#define SPK_SAMPLE_RATE  24000          // saída do Gemini Live
// Volume em %. Acima de 100 aumenta o som com um limitador suave
// (até ~250; mais que isso só distorce).
#define SPK_VOLUME       200

// Buffer de reprodução (bytes de PCM 16 bits mono a 24 kHz; 48000 = 1 s).
#define SPK_BUFFER_BYTES 32000

// ---------------------------------------------------------------------------
// Tom da voz (aplicado no ESP32, sem mudar a velocidade da fala)
// ---------------------------------------------------------------------------
// Em %: 100 = original; 130–145 = voz de criança; acima de ~160 vira desenho animado.
#define VOICE_PITCH          135
// Janela do deslocador de tom (ms). Maior = mais suave, menor = menos eco.
#define VOICE_PITCH_WINDOW_MS 30

// ---------------------------------------------------------------------------
// Voz de robô (efeito aplicado no ESP32 antes de tocar)
// ---------------------------------------------------------------------------
#define ROBOT_VOICE          1    // 0 = voz original
#define ROBOT_RING_HZ        40   // frequência da modulação em anel (30–80 Hz)
#define ROBOT_RING_MIX       100  // % de modulação (0–100)
#define ROBOT_COMB_MS        5    // atraso do eco metálico (3–15 ms)
#define ROBOT_COMB_FEEDBACK  70   // % de realimentação do eco (0–85)
#define ROBOT_CRUSH_BITS     8    // resolução do bitcrusher (0 = desligado; 6–10)
#define ROBOT_CRUSH_HOLD     2    // repete cada amostra N vezes (1–4; maior = mais "digital")

// ---------------------------------------------------------------------------
// Energia
// ---------------------------------------------------------------------------
// 1 = desativa o detector de queda de tensão (brownout). Contorno para quedas
// breves causadas pelo amplificador: o ESP32 deixa de reiniciar, mas em quedas
// fortes pode travar ou perder o Wi-Fi. O ideal é corrigir a alimentação.
#define DISABLE_BROWNOUT 1

// ---------------------------------------------------------------------------
// Eco
// ---------------------------------------------------------------------------
// Enquanto o alto-falante toca, o microfone não é enviado, para a IA não ouvir
// a própria voz. Isso desativa a interrupção por voz (barge-in).
#define ECHO_MUTE        1
// Tempo extra (ms) de microfone mudo depois que o áudio termina.
#define ECHO_TAIL_MS     400
