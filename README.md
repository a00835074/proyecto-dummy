# Proyecto Dummy: clasificación de movimientos con ESP32 + MPU6050

Sistema que se coloca en el pecho de una persona y detecta qué movimiento recibió:
**GOLPE**, **EMPUJÓN**, **ESQUIVE** o **NORMAL**. El resultado se ve en tiempo real en una
página web que sirve la propia ESP32.

Proyecto de Ingeniería en Robótica y Sistemas Digitales, Tecnológico de Monterrey.

![Montaje](docs/fotos/montaje_abierto.jpg)

## Contenido del repositorio

| Carpeta | Qué contiene |
| --- | --- |
| `proyecto_dummy/` | Código de la ESP32 (`proyecto_dummy.ino`) |
| `datos/` | 127 capturas rápidas en CSV (golpes, empujones, esquives y normales) |
| `analisis/` | Simulador del clasificador en Python y sus resultados |
| `docs/fotos/` | Fotos del montaje |

## Hardware

- ESP32 DevKit (38 pines)
- Sensor MPU6050 (GY-521): acelerómetro ±16 g y giroscopio ±1000 °/s
- Protoboard y jumpers
- Caja de madera con tapa de MDF y cinta para sujetarla al pecho
- Power bank y cable USB
- Laptop con Arduino IDE y Mosquitto (para MQTT)

| MPU6050 | ESP32 |
| --- | --- |
| VCC | 3V3 |
| GND | GND |
| SDA | GPIO 21 |
| SCL | GPIO 22 |

## Cómo usarlo

1. Instalar en Arduino IDE las librerías **Adafruit MPU6050**, **Adafruit Unified Sensor** y **PubSubClient**.
2. Abrir `proyecto_dummy/proyecto_dummy.ino`.
3. (Opcional, solo para MQTT) Cambiar `WIFI_CASA`, `PASS_CASA` y `MQTT_SERVER` por tu red y la IP de la computadora con Mosquitto.
4. Subir el código a la ESP32.
5. Conectarse a la red WiFi **Dummy-ESP32** (contraseña `dummy1234`) y abrir **http://192.168.4.1**.
6. Con el sensor plano y quieto, presionar **Calibrar**.

## Página web

- **Lecturas** en tiempo real de aceleración y giro.
- **Último movimiento** detectado e historial con la hora.
- **Inclinación del torso** (lado y adelante/atrás).
- **Gráfica** de los últimos 10 s.
- **Captura rápida**: graba 1500 lecturas y las descarga como CSV.
- **Último impacto**: fuerza estimada con F = m·a en la persona y en la caja.

## Cómo clasifica

1. Espera hasta que la aceleración pase de 0.5 g o el giro pase de 120 °/s.
2. Observa el movimiento durante 0.8 s y guarda los valores más altos.
3. Aplica las reglas (versión 3, la cargada en el código):

```cpp
if (fDyn > 8 || fJerk > 2) return "GOLPE";       // aceleración muy fuerte o repentina
if (fGiro < 100)           return "NORMAL";      // casi no hubo giro
if (rgx > 2.0 || fGiro < 200) return "ESQUIVE";  // giro sobre todo en X, o giro medio
return "EMPUJON";
```

4. Espera 1.2 s antes de buscar otro movimiento.

## Simular el clasificador con las capturas

```bash
cd analisis
python simular_clasificador.py ../datos 3     # versión 1, 2 o 3
```

Muestra la matriz de confusión y los aciertos por día, y guarda `resultados_v<N>.csv`.
Requiere `numpy` y `pandas`.

## Resultados

Se probaron las 3 versiones de reglas en vivo (5 golpes, 5 empujones y 5 esquives cada una):

| Versión | Golpes | Empujones | Esquives | Total |
| --- | --- | --- | --- | --- |
| 1 | 4/5 | 3/5 | 0/5 | 7/15 |
| 2 | 2/5 | 3/5 | 4/5 | **9/15** |
| 3 | 1/5 | 2/5 | 4/5 | 7/15 |

La versión 2 dio los mejores resultados. Los detalles están en el reporte.
