# Control de 3 motores 28BYJ-48 con ESP32 (página web local)

ESP32 DevKit de 30 pines (ESP32-WROOM-32, USB-C), 3 motores 28BYJ-48 (5 V) con drivers ULN2003.
PlatformIO, framework Arduino, librería AccelStepper (HALF4WIRE). Control desde una página web
que crea el propio ESP32 (red WiFi `Brazo-ESP32`, clave `brazo1234`, página `http://192.168.4.1`).

## Conexión de señal (ESP32 → ULN2003, en orden IN1..IN4)

| Motor | IN1 | IN2 | IN3 | IN4 |
|---|---|---|---|---|
| 1 | GPIO 19 | GPIO 18 | GPIO 5 | GPIO 17 |
| 2 | GPIO 27 | GPIO 26 | GPIO 25 | GPIO 33 |
| 3 | GPIO 32 | GPIO 23 | GPIO 22 | GPIO 21 |

Se evitan pines de arranque (0, 2, 12, 15), de flash (6–11) y solo entrada (34–39).
El orden especial IN1, IN3, IN2, IN4 lo maneja el código; los cables van en orden normal.

## Alimentación (alimentaciones separadas, GND común)

- Motores: fuente de 5 V (HW-131 o fuente 5 V / 2 A) → «+» y «−» de las tres ULN2003.
  Un condensador de 470–1000 µF entre + y − ayuda con los picos.
- ESP32: por USB-C, con un cargador de 5 V aparte. No usar VIN.
- GND del ESP32 unido al «−» de la fuente de los motores (imprescindible).
- Nunca USB y VIN al mismo tiempo.
- Para programar: conectar el USB al PC (el riel de motores puede quedar encendido).

## Uso de la página

1. Conectar el celular a la red `Brazo-ESP32` y abrir `http://192.168.4.1`.
2. Elegir motor, dejar el brazo en un punto seguro y pulsar «Marcar posición actual como 0».
3. Probar con ±1° y ±5°, luego «Mantener + / −» (al soltar, frena en < 0,5 s).
4. `http://192.168.4.1/report`: motivo del último reinicio, tiempo encendido, memoria,
   estado de cada motor y últimas órdenes (sirve para diagnosticar caídas).

## Ajustes (src/main.cpp)

`STEPS_PER_REV` (~4076), `GEAR_RATIO`, `MAX_SPEED`, `ACCELERATION`, `LIMIT_MIN_DEG`/`LIMIT_MAX_DEG`
(hoy ±3600°, abiertos para explorar; fijar al recorrido real de cada tope), `WIFI_SSID`/`WIFI_PASS`.

## Lista de verificación

- [ ] Compila y sube (`pio run -t upload`; si falla el flasher, `upload_speed = 115200`).
- [ ] La red `Brazo-ESP32` aparece y la página abre.
- [ ] Motor 1, 2 y 3 giran con ±5° y con «Mantener».
- [ ] Los LED de la ULN2003 se apagan al detenerse (bobinas desactivadas).
- [ ] Un motor a la vez: la página rechaza mover otro mientras uno se mueve.
- [ ] Tras 10 min de uso, `/report` muestra «Tiempo encendido» creciendo, sin brownout.
- [ ] Límites definitivos ajustados a los topes reales del brazo.
