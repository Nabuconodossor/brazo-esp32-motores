// FASE 2: tres motores 28BYJ-48 controlados desde una página web local del ESP32.
// El ESP32 crea su propia red WiFi; la página queda en http://192.168.4.1
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <esp_system.h>
#include "StepperMotor.h"

// ---------- Red WiFi propia del ESP32 (cambiar la clave, mínimo 8 caracteres) ----------
const char* WIFI_SSID = "Brazo-ESP32";
const char* WIFI_PASS = "brazo1234";

// ---------- Parámetros calibrables ----------
const float STEPS_PER_REV = 4076.0;  // pasos por vuelta del motor en half-step
const float GEAR_RATIO = 1.0;        // relación de engranaje del mecanismo impreso
const float MAX_SPEED = 500.0;       // pasos/s (baja para pruebas con topes)
const float ACCELERATION = 300.0;    // pasos/s^2

// Límites de seguridad en grados respecto al cero que marca el usuario.
// AJUSTAR según el recorrido real de cada articulación del brazo.
const float LIMIT_MIN_DEG = -3600.0;  // abiertos para explorar el recorrido real
const float LIMIT_MAX_DEG = 3600.0;

// Si el navegador deja de enviar la orden de "mantener", el motor se detiene.
const unsigned long HEARTBEAT_TIMEOUT_MS = 500;

// ---------- Motores y pines (IN1, IN2, IN3, IN4) ----------
// Se evitan los pines 0, 2, 12, 15 (arranque), 6-11 (flash) y 34-39 (solo entrada).
StepperMotor motors[] = {
    StepperMotor("M1", 19, 18, 5, 17, STEPS_PER_REV, GEAR_RATIO, MAX_SPEED, ACCELERATION, LIMIT_MIN_DEG, LIMIT_MAX_DEG),
    StepperMotor("M2", 27, 26, 25, 33, STEPS_PER_REV, GEAR_RATIO, MAX_SPEED, ACCELERATION, LIMIT_MIN_DEG, LIMIT_MAX_DEG),
    StepperMotor("M3", 32, 23, 22, 21, STEPS_PER_REV, GEAR_RATIO, MAX_SPEED, ACCELERATION, LIMIT_MIN_DEG, LIMIT_MAX_DEG),
};
const int MOTOR_COUNT = sizeof(motors) / sizeof(motors[0]);

WebServer server(80);

// ---------- Registro de eventos para el reporte ----------
const int LOG_SIZE = 20;
String eventLog[LOG_SIZE];
int logHead = 0;
unsigned long requestCount = 0, rejectedCount = 0, maxLoopUs = 0;

void logEvent(const String& text) {
  eventLog[logHead] = String(millis() / 1000.0, 1) + "s " + text;
  logHead = (logHead + 1) % LOG_SIZE;
  Serial.println(text);
}

const char* resetReasonText() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "encendido normal (power-on)";
    case ESP_RST_SW: return "reinicio por software";
    case ESP_RST_PANIC: return "ERROR del programa (panic)";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "ERROR: watchdog (programa colgado)";
    case ESP_RST_BROWNOUT: return "CAIDA DE VOLTAJE (brownout)";
    case ESP_RST_EXT: return "pin EN / reset externo";
    case ESP_RST_DEEPSLEEP: return "salio de sueno profundo";
    default: return "desconocido";
  }
}
int jogMotor = -1;              // motor que se mueve en modo "mantener" (-1 = ninguno)
unsigned long lastBeat = 0;

const char PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html lang="es"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,user-scalable=no">
<title>Brazo ESP32</title>
<style>
body{font-family:sans-serif;background:#111;color:#eee;margin:0;padding:12px;max-width:480px;margin:auto}
h1{font-size:1.2em}
.tabs{display:flex;gap:6px}.tabs button{flex:1}
button{font-size:1.1em;padding:14px 8px;border:0;border-radius:8px;background:#333;color:#eee;touch-action:none;user-select:none}
button.on{background:#2a7}
.row{display:flex;gap:8px;margin:10px 0}.row button{flex:1}
.hold{background:#37a;font-size:1.4em;padding:26px 8px}
.stop{background:#c33;width:100%;font-size:1.4em;padding:22px}
.zero{background:#a73}
#pos{font-size:2em;text-align:center;margin:10px 0}
small{color:#999}
</style></head><body>
<h1>Brazo ESP32</h1>
<div class="tabs" id="tabs"></div>
<div id="pos">--</div>
<div style="text-align:center"><small id="lim"></small></div>
<div class="row">
<button class="hold" id="minus">&#9664; Mantener -</button>
<button class="hold" id="plus">Mantener + &#9654;</button>
</div>
<div class="row">
<button data-d="-90">-90&deg;</button><button data-d="-45">-45&deg;</button>
<button data-d="45">+45&deg;</button><button data-d="90">+90&deg;</button>
</div>
<div class="row">
<button data-d="-10">-10&deg;</button><button data-d="-5">-5&deg;</button><button data-d="-1">-1&deg;</button>
<button data-d="1">+1&deg;</button><button data-d="5">+5&deg;</button><button data-d="10">+10&deg;</button>
</div>
<div class="row"><button class="zero" id="zero">Marcar posici&oacute;n actual como 0</button></div>
<button class="stop" id="stop">STOP</button>
<p><a href="/report" style="color:#8cf">Ver reporte del ESP32</a></p><p><small>Mant&eacute;n apretado + o - para mover. Al soltar, se detiene.</small></p>
<script>
let m=0,timer=null;const N=%N%;
const tabs=document.getElementById('tabs');
for(let i=0;i<N;i++){const b=document.createElement('button');b.textContent='M'+(i+1);
b.onclick=()=>{m=i;draw()};tabs.appendChild(b)}
function draw(){[...tabs.children].forEach((b,i)=>b.className=i==m?'on':'')}
draw();
const api=u=>fetch(u).catch(()=>{});
function startJog(d){stopJog();const go=()=>api('/jog?m='+m+'&d='+d);go();timer=setInterval(go,150)}
function stopJog(){if(timer){clearInterval(timer);timer=null;api('/stop')}}
function hold(id,d){const e=document.getElementById(id);
e.addEventListener('pointerdown',ev=>{ev.preventDefault();startJog(d)});
['pointerup','pointerleave','pointercancel'].forEach(t=>e.addEventListener(t,stopJog))}
hold('plus',1);hold('minus',-1);
document.querySelectorAll('[data-d]').forEach(b=>b.onclick=()=>api('/move?m='+m+'&deg='+b.dataset.d));
document.getElementById('zero').onclick=()=>api('/zero?m='+m);
document.getElementById('stop').onclick=()=>api('/stop');
async function poll(){try{const r=await (await fetch('/status')).json();const s=r.motors[m];
document.getElementById('pos').textContent=s.pos.toFixed(1)+'°'+(s.moving?' (moviendo)':'');
document.getElementById('lim').textContent='Límites: '+s.min+'° a '+s.max+'°'}catch(e){}}
setInterval(poll,400);poll();
</script></body></html>
)rawliteral";

// Devuelve el índice de motor del parámetro "m", o -1 si no es válido.
int motorParam() {
  if (!server.hasArg("m")) return -1;
  int m = server.arg("m").toInt();
  return (m >= 0 && m < MOTOR_COUNT) ? m : -1;
}

// true si algún motor distinto de "except" se está moviendo (un motor a la vez).
bool otherMoving(int except) {
  for (int i = 0; i < MOTOR_COUNT; i++)
    if (i != except && motors[i].isMoving()) return true;
  return false;
}

void stopAll() {
  jogMotor = -1;
  for (int i = 0; i < MOTOR_COUNT; i++) motors[i].stopSmooth();
}

void handleRoot() {
  requestCount++;
  String page = FPSTR(PAGE);
  page.replace("%N%", String(MOTOR_COUNT));
  server.send(200, "text/html", page);
}

// Reporte de diagnóstico en texto: http://192.168.4.1/report
String buildReport() {
  String r;
  r += "=== REPORTE ESP32 ===\n";
  r += "Ultimo reinicio: " + String(resetReasonText()) + "\n";
  r += "Tiempo encendido: " + String(millis() / 1000) + " s\n";
  r += "Memoria libre: " + String(ESP.getFreeHeap()) + " bytes (minima: " + String(ESP.getMinFreeHeap()) + ")\n";
  r += "Clientes WiFi conectados: " + String(WiFi.softAPgetStationNum()) + "\n";
  r += "Peticiones recibidas: " + String(requestCount) + ", rechazadas por otro motor en movimiento: " + String(rejectedCount) + "\n";
  r += "Vuelta de loop mas lenta: " + String(maxLoopUs) + " us (si pasa de ~2000 us los pasos pueden salir irregulares)\n";
  r += "\n--- Motores ---\n";
  for (int i = 0; i < MOTOR_COUNT; i++) {
    r += String(motors[i].name()) + ": posicion " + String(motors[i].positionDeg(), 2) + " grados (" +
         String(motors[i].position()) + " pasos), destino " + String(motors[i].targetDeg(), 2) +
         ", " + (motors[i].isMoving() ? "MOVIENDO" : "detenido") + "\n";
  }
  r += "\n--- Ultimas ordenes (la mas reciente al final) ---\n";
  for (int k = 0; k < LOG_SIZE; k++) {
    const String& e = eventLog[(logHead + k) % LOG_SIZE];
    if (e.length()) r += e + "\n";
  }
  return r;
}

void handleReport() { server.send(200, "text/plain; charset=utf-8", buildReport()); }

void handleStatus() {
  String json = "{\"motors\":[";
  for (int i = 0; i < MOTOR_COUNT; i++) {
    if (i) json += ",";
    json += "{\"pos\":" + String(motors[i].positionDeg(), 2) +
            ",\"moving\":" + (motors[i].isMoving() ? "true" : "false") +
            ",\"min\":" + String(motors[i].minDeg(), 0) +
            ",\"max\":" + String(motors[i].maxDeg(), 0) + "}";
  }
  json += "]}";
  server.send(200, "application/json", json);
}

void handleJog() {
  requestCount++;
  int m = motorParam();
  if (m < 0) { server.send(400, "text/plain", "motor invalido"); return; }
  if (otherMoving(m)) { rejectedCount++; server.send(409, "text/plain", "otro motor en movimiento"); return; }
  int dir = server.arg("d").toInt() >= 0 ? 1 : -1;
  if (jogMotor != m) logEvent(String(motors[m].name()) + ": mantener " + (dir > 0 ? "+" : "-"));
  jogMotor = m;
  lastBeat = millis();
  motors[m].jog(dir);
  server.send(200, "text/plain", "ok");
}

void handleMove() {
  requestCount++;
  int m = motorParam();
  if (m < 0) { server.send(400, "text/plain", "motor invalido"); return; }
  if (otherMoving(m)) { rejectedCount++; server.send(409, "text/plain", "otro motor en movimiento"); return; }
  float deg = server.arg("deg").toFloat();
  motors[m].moveByDegrees(deg);
  logEvent(String(motors[m].name()) + ": mover " + String(deg, 1) + " grados");
  server.send(200, "text/plain", "ok");
}

void handleZero() {
  int m = motorParam();
  if (m < 0) { server.send(400, "text/plain", "motor invalido"); return; }
  motors[m].setZero();
  logEvent(String(motors[m].name()) + ": cero marcado");
  server.send(200, "text/plain", "ok");
}

void handleStop() {
  stopAll();
  logEvent("STOP");
  server.send(200, "text/plain", "ok");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("=== Fase 2: tres motores 28BYJ-48 con pagina web ===");
  Serial.printf("Ultimo reinicio: %s\n", resetReasonText());
  Serial.printf("Pasos por vuelta de la salida: %.0f\n", motors[0].stepsPerOutputRev());
  Serial.printf("Limites: %.0f a %.0f grados\n", LIMIT_MIN_DEG, LIMIT_MAX_DEG);
  for (int i = 0; i < MOTOR_COUNT; i++) motors[i].begin();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_SSID, WIFI_PASS);
  Serial.printf("WiFi: %s  -> http://%s\n", WIFI_SSID, WiFi.softAPIP().toString().c_str());

  server.on("/", handleRoot);
  server.on("/status", handleStatus);
  server.on("/report", handleReport);
  server.on("/jog", handleJog);
  server.on("/move", handleMove);
  server.on("/zero", handleZero);
  server.on("/stop", handleStop);
  server.begin();
}

void loop() {
  unsigned long loopStart = micros();
  // Pasos no bloqueantes: run() de cada motor en cada vuelta, sin delay().
  for (int i = 0; i < MOTOR_COUNT; i++) motors[i].update();
  server.handleClient();
  static unsigned long lastPrint = 0;
  if (millis() - lastPrint > 15000) {  // resumen por Serial cada 15 s
    lastPrint = millis();
    Serial.println(buildReport());
  }

  // Seguridad: si se pierde la señal de "mantener", se frena el motor.
  if (jogMotor >= 0 && millis() - lastBeat > HEARTBEAT_TIMEOUT_MS) {
    motors[jogMotor].stopSmooth();
    jogMotor = -1;
  }
  unsigned long dt = micros() - loopStart;
  if (dt > maxLoopUs) maxLoopUs = dt;
}
