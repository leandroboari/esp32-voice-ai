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
