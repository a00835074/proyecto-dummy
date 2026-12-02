//---------LIBRERIAS---------------
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <PubSubClient.h>

Adafruit_MPU6050 mpu; //Sensor acelerometro y giroscopio
WebServer server(80); //Servidor web

// ---------- CONFIGURACION DE LA RED ----------
const char* WIFI_CASA = "PONER TU WIFI"; //CAMBIAR A TU RED
const char* PASS_CASA = "PONER TU PASSWORD"; //USAR SU CONTRASEÑA
const char* MQTT_SERVER = "192.168.1.142";

WiFiClient espClient;
PubSubClient mqtt(espClient);
unsigned long ultimoMQTT = 0;
unsigned long ultimoIntento = 0;
// ---------- LECTURAS DEL SENSOR ----------
float axG = 0, ayG = 0, azG = 0;  //aceleracion en g
unsigned long ultimaLectura = 0; //Tiempo ultima lectura

// ---------- CALIBRACION ----------
float offX = 0, offY = 0, offZ = 0; //Offsets del acelerometro 
float offGX = 0, offGY = 0, offGZ = 0; //Offsets del giroscopio
float gxD = 0, gyD = 0, gzD = 0;

// ---------- CAPTURA RAPIDA ----------
const int N_CAP = 1500; //muestras x captura
float capAx[N_CAP], capAy[N_CAP], capAz[N_CAP]; //Aceleracion de cada muestra
float capGx[N_CAP], capGy[N_CAP], capGz[N_CAP]; //Giro de cada muestra
unsigned long capT[N_CAP]; //Tiempo de cada muestra
int idxCap = 0; //Indice siguiente captura
bool capturando = false; //VERDADERO mientras grabamos
bool capturaLista = false; //VERDADERO cuando ya hay CSV para descargar 
unsigned long inicioCap = 0; //Empieza a grabar

// ---- Clasificador de movimientos ----
const float TRIG_ACEL = 0.5; // Si la aceleracion pasa de 0.5 g, empieza un movimiento
const float TRIG_GIRO = 120;  // Si el giro pasa de 120 grados/s, empieza un movimiento
const unsigned long VENTANA = 800; // Cuanto tiempo se observa el movimiento 
const unsigned long ESPERA = 1200; // Cuanto se espera antes de buscar otro 
float baseX = 0, baseY = 0, baseZ = 0; // Datos del sensor cuando la persona esta quieta
bool baseLista = false;
int estadoMov = 0; // 0 = esperando, 1 = observando, 2 = descansando
unsigned long tIniMov = 0, tFinMov = 0, tPrevMov = 0; // Tiempos para medir el movimiento
float fDyn = 0, fGiro = 0, fGx = 0, fGy = 0, fJerk = 0;
float dynPrev = 0; // Aceleracion de la lectura anterior para el jerk
String ultimoMov = "-";
int contMov = 0;   // Cuantos movimientos se han detectado


// ---------- CONFIGURACION DE LA PAGINA WEB ----------
void paginaPrincipal() {
  String html = R"rawliteral(
<!DOCTYPE html>
<html><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Proyecto Dummy</title>
</head><body style="font-family:sans-serif">
<h1>Proyecto Dummy</h1>


<!-- VALORES SENSOR TIEMPO REAL -->
<p>ax: <b id="ax">-</b> g &nbsp; ay: <b id="ay">-</b> g &nbsp; az: <b id="az">-</b> g</p>
<p>|a|: <b id="am">-</b> g</p>
<p>Giro: gx <b id="gx">-</b> &nbsp; gy <b id="gy">-</b> &nbsp; gz <b id="gz">-</b> °/s</p>

<!-- ULTIMO MOVIMIENTO DETECTADO -->
<h2>Ultimo movimiento</h2>
<p style="font-size:32px;margin:5px 0"><b id="mov">-</b></p>
<p style="font-size:13px;color:#555">
 acel <span id="fdyn">-</span> g &nbsp; giro <span id="fgiro">-</span> °/s &nbsp;
 gx/gy <span id="frgx">-</span> &nbsp; jerk <span id="fjerk">-</span></p>
<p>Historial:</p>
<ol id="hist" style="font-size:14px"></ol>


<!-- INCLINACION DEL TORSO -->
<h2>Inclinacion del torso</h2>
<p>Lado: <b id="roll">-</b>° &nbsp; Adelante/Atras: <b id="pitch">-</b>°</p>
<div style="width:120px;height:120px;border:2px solid #333;border-radius:50%;position:relative;margin:10px">
  <div id="burbuja" style="width:20px;height:20px;background:#1976d2;border-radius:50%;position:absolute;left:50px;top:50px"></div>
</div>

<!-- CALIBRAR EL SENSOR -->
<p><button onclick="calibrar()">Calibrar (sensor plano y quieto)</button>
<span id="cal"></span></p>

<!-- GRAFICA 10 SEGUNDOS -->
<canvas id="grafica" width="350" height="200" style="border:1px solid #ccc"></canvas>
<p style="font-size:12px">
 <span style="color:red">X</span>
 <span style="color:green">Y</span>
 <span style="color:blue">Z</span> (escala -2 g a +2 g)
</p>
<!-- CAPTURA RAPIDA -->
<h2>Captura rapida (3 s a 500 Hz)</h2>
<p>Movimiento:
<select id="tipo">
  <option>golpe</option>
  <option>empujon</option>
  <option>esquive</option>
  <option>normal</option>
</select>
&nbsp; Repeticion: <input id="rep" type="number" value="1" style="width:50px"></p>
<p><button onclick="capturar()">Capturar</button> <span id="capmsg"></span></p>
<p><a id="linkcap" href="/captura.csv" download="captura.csv">Descargar captura</a></p>

<!-- FUERZA APROXIMADA DEL ULTIMO GOLPE/EMPUJON DETECTADO -->
<h2>Ultimo impacto</h2>
<p>Masa del torso: <input id="mtorso" type="number" value="30" style="width:60px"> kg
&nbsp; Masa de la caja: <input id="mcaja" type="number" value="100" style="width:60px"> g</p>
<p>Golpes: <b id="ngolpes">0</b> &nbsp; Empujones: <b id="nempujes">0</b></p>
<p>Tipo: <b id="itipo">-</b></p>
<p>Intensidad: <b id="gint">-</b> g &nbsp; (<b id="gms">-</b> m/s²)</p>
<p>Fuerza en la persona (estimada): <b id="gFp">-</b> N</p>
<p>Fuerza en la caja: <b id="gFc">-</b> N</p>
<p>Nivel: <b id="gnivel">-</b></p>

<script>
let historial = []; //Ultimas 100 lecturas para la grafica

let ultimoNmov = 0; 
let nGolpes = 0, nEmpujes = 0; //Contador de empujones y golpes
const colorMov = {NORMAL:'gray', ESQUIVE:'green', EMPUJON:'orange', GOLPE:'red'};

// ---------- GRAFICA ----------
function dibujar() {
  const c = document.getElementById('grafica');
  const ctx = c.getContext('2d');
  ctx.clearRect(0, 0, c.width, c.height);

  ctx.strokeStyle = '#ccc';
  ctx.beginPath(); ctx.moveTo(0, 100); ctx.lineTo(350, 100); ctx.stroke();

  const colores = ['red', 'green', 'blue'];
  for (let eje = 0; eje < 3; eje++) {
    ctx.strokeStyle = colores[eje];
    ctx.beginPath();
    for (let i = 0; i < historial.length; i++) {
      const x = i * 350 / 100;
      const y = 100 - historial[i][eje] * 50;
      if (i == 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    }
    ctx.stroke();
  }
}

// ---------- CALCULA LA FUERZA ----------
function mostrarImpacto(d) {
  const a = parseFloat(d.fdyn); // Aceleracion del golpe                             
  const ams = a * 9.81;                                                 
  const mt = parseFloat(document.getElementById('mtorso').value); //Masa del torso      
  const mc = parseFloat(document.getElementById('mcaja').value) / 1000; //Masa de la caja

  if (d.mov == 'GOLPE') nGolpes++; else nEmpujes++;
// Que tan fuerte fue: menos de 8 g LEVE, de 8 a 15 g MEDIO, 15 g o mas FUERTE
  let nivel = 'LEVE';
  if (a >= 15) nivel = 'FUERTE';
  else if (a >= 8) nivel = 'MEDIO';

  document.getElementById('ngolpes').textContent = nGolpes;
  document.getElementById('nempujes').textContent = nEmpujes;
  document.getElementById('itipo').textContent = d.mov;
  document.getElementById('itipo').style.color = colorMov[d.mov];
  document.getElementById('gint').textContent = a.toFixed(2);
  document.getElementById('gms').textContent = ams.toFixed(1);
  document.getElementById('gFp').textContent = (mt * ams).toFixed(0);
  document.getElementById('gFc').textContent = (mc * ams).toFixed(2);
  document.getElementById('gnivel').textContent = nivel;
}

// ---------- DATOS DE LA ESP32 PARA ACTUALIZAR LA PAGINA ----------
async function actualizar() {
  const respuesta = await fetch('/data');
  const d = await respuesta.json();

  document.getElementById('ax').textContent = d.ax.toFixed(2);
  document.getElementById('ay').textContent = d.ay.toFixed(2);
  document.getElementById('az').textContent = d.az.toFixed(2);
  document.getElementById('gx').textContent = d.gx.toFixed(0);
  document.getElementById('gy').textContent = d.gy.toFixed(0);
  document.getElementById('gz').textContent = d.gz.toFixed(0);

  // Si el contador subio, hubo un movimiento nuevo: lo muestra y lo agrega al historial
    if (d.nmov != ultimoNmov && d.nmov > 0) {
    ultimoNmov = d.nmov;
    const m = document.getElementById('mov');
    m.textContent = d.mov;
    m.style.color = colorMov[d.mov] || 'black';
    document.getElementById('fdyn').textContent = d.fdyn;
    document.getElementById('fgiro').textContent = d.fgiro;
    document.getElementById('frgx').textContent = d.frgx;
    document.getElementById('fjerk').textContent = d.fjerk;
    const li = document.createElement('li');
    li.textContent = new Date().toLocaleTimeString() + ' - ' + d.mov +
      ' (a=' + d.fdyn + ' g=' + d.fgiro + ' gx/gy=' + d.frgx + ' j=' + d.fjerk + ')';
    li.style.color = colorMov[d.mov] || 'black';
    document.getElementById('hist').prepend(li);
    if (d.mov == 'GOLPE' || d.mov == 'EMPUJON') mostrarImpacto(d);
  }

  const msg = document.getElementById('capmsg');
  if (d.cap > 0 && !d.lista) {
    msg.textContent = 'Grabando... ' + Math.round(d.cap * 100 / 1500) + '%';
  }
  if (d.lista && msg.textContent.startsWith('Grabando')) {
    const nombre = document.getElementById('tipo').value + '_' + document.getElementById('rep').value + '.csv';
    document.getElementById('linkcap').download = nombre;
    msg.textContent = 'Listo: ' + nombre;
  }
  // Aceleracion total juntando los 3 ejes
  const am = Math.sqrt(d.ax*d.ax + d.ay*d.ay + d.az*d.az);
  document.getElementById('am').textContent = am.toFixed(2);

  // Inclinacion: se calcula con la gravedad que mide el sensor
  const lado   = Math.atan2(d.ay, Math.sqrt(d.ax*d.ax + d.az*d.az)) * 180 / Math.PI;
  const frente = Math.atan2(d.az, Math.sqrt(d.ax*d.ax + d.ay*d.ay)) * 180 / Math.PI;
  document.getElementById('roll').textContent = lado.toFixed(1);
  document.getElementById('pitch').textContent = frente.toFixed(1);

  // Mueve la bolita mapa del sensor en la pagina, si te inclinas 45 grados o mas, llega a la orilla del circulo
  const bx = 50 + Math.max(-50, Math.min(50, lado * 50 / 45));
  const by = 50 + Math.max(-50, Math.min(50, -frente * 50 / 45));
  document.getElementById('burbuja').style.left = bx + 'px';
  document.getElementById('burbuja').style.top = by + 'px';
  
  // Agrega la lectura a la grafica y borra la mas vieja si ya hay 100
  historial.push([d.ax, d.ay, d.az]);
  if (historial.length > 100) historial.shift();
  dibujar();

}

// ---------- BOTON PARA CALIBRAR EL SENSOR ----------
function calibrar() {
  document.getElementById('cal').textContent = 'Calibrando...';
  fetch('/calibrar').then(r => r.json()).then(o => {
    document.getElementById('cal').textContent =
      'Offset X=' + o.offX + ' Y=' + o.offY + ' Z=' + o.offZ +
      ' | Giro X=' + o.offGX + ' Y=' + o.offGY + ' Z=' + o.offGZ;
  });
}

// ---------- BOTON PARA CAPTURAR Y GRABAR ----------
function capturar() {
  let n = 3;
  const msg = document.getElementById('capmsg');
  msg.textContent = 'Empieza en ' + n + '...';
  const timer = setInterval(() => {
    n--;
    if (n > 0) {
      msg.textContent = 'Empieza en ' + n + '...';
    } else {
      clearInterval(timer);
      msg.textContent = 'AHORA!';
      fetch('/capturar');
    }
  }, 1000);
}

setInterval(actualizar, 100);
</script>
</body></html>
)rawliteral";

  server.send(200, "text/html", html);
}

// ---------- DATOS PARA LA PAGINA WEB ----------
void enviarDatos() {
  String json = "{";
  json += "\"ax\":" + String(axG, 3) + ",";
  json += "\"ay\":" + String(ayG, 3) + ",";
  json += "\"az\":" + String(azG, 3) + ",";
  json += "\"gx\":" + String(gxD, 1) + ",";
  json += "\"gy\":" + String(gyD, 1) + ",";
  json += "\"gz\":" + String(gzD, 1) + ",";
  json += "\"cap\":" + String(idxCap) + ","; // Cuantas lecturas lleva la captura
  json += "\"lista\":" + String(capturaLista ? 1 : 0) + ","; // 1 si la captura ya termino
  json += "\"mov\":\"" + ultimoMov + "\","; //Ultimo movimiento
  json += "\"nmov\":" + String(contMov) + ","; //Contador de movimientos
  json += "\"fdyn\":" + String(fDyn, 2) + ","; //Valor del ultimo movimiento
  json += "\"fgiro\":" + String(fGiro, 0) + ",";
  json += "\"frgx\":" + String(fGx / (fGy + 1), 2) + ",";
  json += "\"fjerk\":" + String(fJerk, 2);
  json += "}";

  server.send(200, "application/json", json);
}

// ---------- CALIBRAR CON EL SENSOR QUIETO Y PLANO ----------
void calibrar() {
  float sumX = 0, sumY = 0, sumZ = 0;
  float sumGX = 0, sumGY = 0, sumGZ = 0;
  const int N = 500;

  for (int i = 0; i < N; i++) {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);
    sumX += a.acceleration.x / 9.81;
    sumY += a.acceleration.y / 9.81;
    sumZ += a.acceleration.z / 9.81;
    sumGX += g.gyro.x * 57.2958;
    sumGY += g.gyro.y * 57.2958;
    sumGZ += g.gyro.z * 57.2958;
    delay(2);
  }

  offX = sumX / N;
  offY = sumY / N;
  offZ = sumZ / N - 1.0;
  offGX = sumGX / N;
  offGY = sumGY / N;
  offGZ = sumGZ / N;

  // Le manda los resultados a la pagina
  String json = "{\"offX\":" + String(offX, 3) +
                ",\"offY\":" + String(offY, 3) +
                ",\"offZ\":" + String(offZ, 3) +
                ",\"offGX\":" + String(offGX, 1) +
                ",\"offGY\":" + String(offGY, 1) +
                ",\"offGZ\":" + String(offGZ, 1) + "}";
  server.send(200, "application/json", json);

  Serial.println("Calibrado: " + json);
}

// ---------- SE CONECTA A MOSQUITTO PARA MANDAR LOS DATOS A LA LAPTOP ----------
void conectarMQTT() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqtt.connected()) return;
  if (millis() - ultimoIntento < 5000) return;
  ultimoIntento = millis();

  Serial.print("Conectando a MQTT... ");
  if (mqtt.connect("dummy-esp32")) {
    Serial.println("conectado");
    mqtt.publish("dummy/estado", "ESP32 conectado");
  } else {
    Serial.print("fallo, codigo = ");
    Serial.println(mqtt.state());
  }
}

// ---------- CAPTURA RAPIDA ----------
// Boton Capturar: empieza a grabar desde cero
void iniciarCaptura() {
  idxCap = 0;
  capturaLista = false;
  capturando = true;
  server.send(200, "text/plain", "Capturando");
  Serial.println("Captura iniciada");
}

// ---------- CSV ----------
// Link Descargar manda las lecturas como archivo CSV.
void descargarCaptura() {
  if (!capturaLista) {
    server.send(200, "text/plain", "No hay captura lista");
    return;
  }
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");
  server.sendContent("t_ms,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps\n");

  String bloque = "";
  for (int i = 0; i < N_CAP; i++) {
    bloque += String(capT[i] / 1000.0, 1) + ",";
    bloque += String(capAx[i], 3) + "," + String(capAy[i], 3) + "," + String(capAz[i], 3) + ",";
    bloque += String(capGx[i], 1) + "," + String(capGy[i], 1) + "," + String(capGz[i], 1) + "\n";
    if (bloque.length() > 1000) {
      server.sendContent(bloque);
      bloque = "";
    }
  }
  if (bloque.length() > 0) server.sendContent(bloque);
  server.sendContent("");
}

// ---------- CLASIFICADOR ----------
String clasificar() {
  float rgx = fGx / (fGy + 1); // Compara el giro en X contra el giro en Y
  if (fDyn > 8 || fJerk > 2) return "GOLPE";  // Aceleracion muy fuerte o muy repentina
  if (fGiro < 100) return "NORMAL"; // El torso casi no giro
  if (rgx > 2.0 || fGiro < 200) return "ESQUIVE"; // Giro sobre todo en X, o giro medio
  return "EMPUJON";  // Si no fue ninguno de los anteriores
}

// ---------- SETUP SE EJECUTA SOLO UNA VEZ AL PRENDER LA ESP32 ----------
void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  

  if (!mpu.begin()) {
    Serial.println("No se encontro el MPU6050");
    while (true) delay(500);
  }
  Serial.println("MPU6050 OK");
  
  Wire.setClock(400000);
  mpu.setAccelerometerRange(MPU6050_RANGE_16_G);
  mpu.setGyroRange(MPU6050_RANGE_1000_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_94_HZ); // Filtro que quita ruido de las lecturas

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP("Dummy-ESP32", "dummy1234"); // Red propia la pagina queda en 192.168.4.1

  WiFi.begin(WIFI_CASA, PASS_CASA);
  Serial.print("Conectando al WiFi de casa");
  for (int i = 0; i < 20 && WiFi.status() != WL_CONNECTED; i++) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi casa OK, IP del ESP32: ");
    Serial.println(WiFi.localIP());
  } else {
    // Si no pudo, se queda solo con su propia red (la pagina sigue funcionando)
    Serial.println("No se pudo conectar al WiFi de casa");
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP);
    WiFi.softAP("Dummy-ESP32", "dummy1234");
  }

  mqtt.setServer(MQTT_SERVER, 1883);
  mqtt.setSocketTimeout(2);
  Serial.print("Abre: http://");
  Serial.println(WiFi.softAPIP());

  server.on("/", paginaPrincipal); // La pagina
  server.on("/data", enviarDatos);  // Los datos nuevos
  server.on("/calibrar", calibrar); // Boton Calibrar
  server.on("/capturar", iniciarCaptura); // Boton Capturar
  server.on("/captura.csv", descargarCaptura); // Link Descargar captura
  server.begin();
}

// ---------- LOOP SE REPITE MIENTRAS LA ESP32 ESTE ENCENDIDA ----------
void loop() {
  server.handleClient(); // Contesta a la pagina
  conectarMQTT();  // Se reconecta a MQTT si se desconecto
  mqtt.loop();  // Mantiene la conexion MQTT

  // Cada 0.5 s manda la aceleracion por MQTT, 
  if (!capturando && mqtt.connected() && millis() - ultimoMQTT >= 500) {
    ultimoMQTT = millis();
    float mag = sqrt(axG*axG + ayG*ayG + azG*azG);
    String msg = "{\"ax\":" + String(axG, 3) +
                 ",\"ay\":" + String(ayG, 3) +
                 ",\"az\":" + String(azG, 3) +
                 ",\"mag\":" + String(mag, 3) + "}";
    mqtt.publish("dummy/datos", msg.c_str());
  }
  
  //Leer el sensor
  if (micros() - ultimaLectura >= 2000) {
    ultimaLectura = micros();

    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);
    
    // Aceleracion: se pasa a g y se le resta el error de calibracion
    axG = a.acceleration.x / 9.81 - offX;
    ayG = a.acceleration.y / 9.81 - offY;
    azG = a.acceleration.z / 9.81 - offZ;

    // Giro: se pasa a grados/s y se le resta el error de calibracion
    gxD = g.gyro.x * 57.2958 - offGX;
    gyD = g.gyro.y * 57.2958 - offGY;
    gzD = g.gyro.z * 57.2958 - offGZ;
    float giro = sqrt(gxD*gxD + gyD*gyD + gzD*gzD);

     //Captura rapida si esta grabando, guarda esta lectura
        if (capturando) {
      if (idxCap == 0) inicioCap = micros();
      capT[idxCap]  = micros() - inicioCap; // Tiempo desde que empezo a grabar
      capAx[idxCap] = axG;
      capAy[idxCap] = ayG;
      capAz[idxCap] = azG;
      capGx[idxCap] = gxD;
      capGy[idxCap] = gyD;
      capGz[idxCap] = gzD;
      idxCap++;
      if (idxCap >= N_CAP) { // Cuando llega a 1500, deja de grabar
        capturando = false;
        capturaLista = true;
        Serial.println("Captura lista");
      }
    }

    // ---- Clasificador de movimientos ----
    if (!baseLista) {
      baseX = axG; baseY = ayG; baseZ = azG;
      baseLista = true;
    }

    // Cuanto cambio la aceleracion comparada con estar quieta
    float dX = axG - baseX, dY = ayG - baseY, dZ = azG - baseZ;
    float dynMov = sqrt(dX*dX + dY*dY + dZ*dZ);

    // Jerk que tan rapido cambio la aceleracion desde la lectura anterior
    float dtMov = max((micros() - tPrevMov) / 1000.0, 0.5);
    float jerk = fabs(dynMov - dynPrev) / dtMov;
    dynPrev = dynMov;
    tPrevMov = micros();
    unsigned long ahora = millis();

    if (estadoMov == 0) {
      // PASO 0 - Esperando un movimiento
      // Actualiza poco a poco la referencia de quieta
      baseX = 0.98 * baseX + 0.02 * axG;
      baseY = 0.98 * baseY + 0.02 * ayG;
      baseZ = 0.98 * baseZ + 0.02 * azG;

      // Si la aceleracion o el giro pasan el limite, empezo un movimiento
      if (dynMov > TRIG_ACEL || giro > TRIG_GIRO) {
        estadoMov = 1;
        tIniMov = ahora;
        fDyn = dynMov; fGiro = giro; fJerk = 0;
        fGx = fabs(gxD); fGy = fabs(gyD);
      }
    }
    else if (estadoMov == 1) {
      // PASO 1 - Observando el movimiento durante 0.8 s
      // Se va quedando con los valores mas altos
      fDyn = max(fDyn, dynMov);
      fGiro = max(fGiro, giro);
      fGx = max(fGx, fabs(gxD));
      fGy = max(fGy, fabs(gyD));
      fJerk = max(fJerk, jerk);
      // Cuando pasan los 0.8 s, decide que movimiento fue
      if (ahora - tIniMov > VENTANA) {
        ultimoMov = clasificar();
        contMov++;
        estadoMov = 2;
        tFinMov = ahora;
        Serial.printf("Movimiento %d: %s (acel=%.2f g, giro=%.0f, gx/gy=%.2f, jerk=%.2f)\n",
                      contMov, ultimoMov.c_str(), fDyn, fGiro, fGx / (fGy + 1), fJerk);
      }
    }
    else {
      // PASO 2 - Descansa 1.2 s antes de buscar otro movimiento para no contar el mismo movimiento dos veces.
      baseX = 0.98 * baseX + 0.02 * axG;
      baseY = 0.98 * baseY + 0.02 * ayG;
      baseZ = 0.98 * baseZ + 0.02 * azG;
      if (ahora - tFinMov > ESPERA) estadoMov = 0;
    }
  }
}
