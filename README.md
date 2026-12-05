# ESP32 Voice AI

Projeto para testar conversas por voz em tempo real com IA usando um ESP32.
Inicialmente o teste será feito com o modelo **gemini-3.8-live**.

## Hardware

- ESP32 (DevKit)
- Microfone I2S **INMP441**, ligado ao periférico **I2S0**
- Amplificador I2S **MAX98357A**, ligado ao periférico **I2S1**
- Alto-falante de 40 mm, 3 W, 4 Ω

## Ligações

### Microfone INMP441 — I2S0

| Microfone | ESP32 |
|-----------|-------|
| VDD       | 3V3   |
| GND       | GND   |
| SCK       | D26   |
| WS        | D25   |
| SD        | D33   |
| L/R       | GND   |

Com L/R em GND, o microfone envia o áudio no canal esquerdo.

### Amplificador MAX98357A — I2S1

| Amplificador | ESP32                                         |
|--------------|-----------------------------------------------|
| VIN          | VIN (5 V via USB)                             |
| GND          | GND                                           |
| BCLK         | D27                                           |
| LRC          | D14                                           |
| DIN          | D22                                           |
| GAIN         | Desconectado                                  |
| SD           | Desconectado, se houver pull-up no módulo     |

Com GAIN desconectado, o ganho padrão do MAX98357A é de 9 dB.

O alto-falante é ligado aos terminais de saída (+ / −) do MAX98357A.

## Firmware (Arduino IDE)

### Requisitos

- Arduino IDE 2.x
- Core **esp32 by Espressif** 3.x ou mais recente (instale pelo Boards Manager)
- Nenhuma biblioteca externa
- Uma chave da API do Gemini (Google AI Studio)

### Arquivos

| Arquivo              | Função                                                   |
|----------------------|----------------------------------------------------------|
| `esp32-voice-ai.ino` | Wi-Fi, sessão com o Gemini e envio do microfone          |
| `config.h`           | Pinos, modelo, voz, volume e demais ajustes              |
| `audio.cpp/.h`       | Captura do INMP441 (I2S0) e reprodução no MAX98357A (I2S1) |
| `ws_client.cpp/.h`   | Cliente WebSocket mínimo sobre TLS                       |
| `secrets.h.example`  | Modelo das credenciais                                   |

### Como usar

1. Copie `secrets.h.example` para `secrets.h` e preencha o Wi-Fi e a `GEMINI_API_KEY`.
   O `secrets.h` está no `.gitignore` e não vai para o repositório.
2. Abra `esp32-voice-ai.ino` na Arduino IDE (a pasta precisa se chamar `esp32-voice-ai`).
3. Selecione a placa **ESP32 Dev Module** e a porta.
4. Compile e grave. Abra o Monitor Serial em **115200**.
5. Quando aparecer `sessão pronta, pode falar!`, fale com o microfone.
   As transcrições da sua fala e da resposta aparecem no Monitor Serial.

### Como funciona

- O microfone é lido a 16 kHz e enviado em pacotes de 100 ms (PCM 16 bits em base64)
  pelo WebSocket do Gemini Live API.
- O Gemini detecta sozinho o fim da sua fala e responde com áudio PCM de 24 kHz,
  que é tocado no MAX98357A.
- Enquanto o alto-falante toca, o microfone fica mudo (`ECHO_MUTE` em `config.h`)
  para a IA não ouvir a própria voz. Por isso não dá para interromper a resposta falando.

### Ajustes (`config.h`)

- `GEMINI_MODEL`: modelo do Live API. Padrão: `gemini-3.1-flash-live-preview`.
- `GEMINI_VOICE` e `GEMINI_SYSTEM_PROMPT`: voz e comportamento do assistente.
- `SPK_VOLUME`: volume em %. Acima de 100 passa por um limitador suave.
- `GEMINI_SILENCE_MS` e `GEMINI_END_SENSITIVITY`: quanto silêncio o Gemini espera
  para considerar que você terminou de falar (menor = resposta mais rápida).
- `ROBOT_VOICE` e `ROBOT_*`: efeito de voz de robô (modulação em anel, eco
  metálico e bitcrusher). `ROBOT_VOICE 0` volta à voz original.
- `MIC_SHIFT`: ganho do microfone (menor = mais alto).
- `MIC_SLOT`: se o microfone parecer mudo, troque para `I2S_STD_SLOT_RIGHT`.

### Problemas comuns

- **`handshake recusado`**: chave da API inválida ou nome de modelo inexistente.
- **Servidor fecha a conexão logo após o setup**: o modelo não suporta Live API ou
  algum campo do setup. A mensagem de fechamento aparece no Monitor Serial.
- **Áudio picotado**: sinal de Wi-Fi fraco, ou fonte USB fraca para o amplificador.
- **ESP32 reinicia em respostas longas ou som baixo**: queda de tensão. No boot, o
  Monitor Serial mostra o motivo do último reinício. Use uma fonte de 5 V (2 A ou mais)
  separada para o MAX98357A, com GND em comum, e um capacitor de 470–1000 µF entre
  VIN e GND perto do amplificador.
