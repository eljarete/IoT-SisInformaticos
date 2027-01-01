# Sistemas Informáticos en IoT — Nodo de Sensores ESP32 + Flask + InfluxDB 3 + Grafana

Proyecto IoT completo que lee sensores ambientales y de detección desde un **ESP32**, envía los datos por HTTP a un **servidor Flask** ejecutado en el equipo anfitrión y los almacena en **InfluxDB 3 Core** (desplegado junto con **InfluxDB 3 Explorer** y **Grafana** mediante Docker Compose).

## Arquitectura

```text
+-----------------------------------+
|  ESP32 (control_sensores.ino)     |
|  - BME280 (T / H / P)             |
|  - KY-026 (llama)                 |
|  - TCRT5000 / IR-08H (objeto/IR)  |
|  - HC-SR602 PIR (movimiento)      |
+-----------------+-----------------+
                  |  Wi-Fi  |  GET /sensor_values?...
                  v
+-----------------------------------+
|  Servidor Flask (host Windows)    |
|  flask/ServidorFlask.py (:5000)   |
|  HTTP -> Line Protocol (stdlib)   |
+-----------------+-----------------+
                  |  POST /api/v3/write_lp?db=jar-iot-db
                  v
+-----------------------------------------------------------+
|  Stack Docker (docker/docker-compose.yaml)                |
|                                                           |
|  InfluxDB 3 Core (127.0.0.1:8181)                         |
|    ^                          ^                           |
|    |                          |                           |
|  Explorer (127.0.0.1:8888)  Grafana (127.0.0.1:3003)      |
+-----------------------------------------------------------+
```

## Estructura del repositorio

| Ruta | Descripción |
| --- | --- |
| `control_sensores.ino` | Firmware principal del ESP32 (lectura de sensores, filtrado y envío HTTP). |
| `platformio.ini` | Configuración de PlatformIO orientada a `control_sensores.ino` con entornos para `esp32doit-devkit-v1` y `esp32dev`. |
| `config_local.h.example` | Plantilla para sobreescribir Wi-Fi, servidor e IDs localmente sin tocar `control_sensores.ino`. |
| `flask/ServidorFlask.py` | Servidor HTTP de ingesta que transforma las lecturas a Line Protocol y las envía a InfluxDB 3 Core. |
| `flask/.env.example` | Plantilla de variables de entorno para Flask. |
| `flask/requirements.txt` | Dependencias Python (`flask`). |
| `docker/docker-compose.yaml` | Definición del stack InfluxDB 3 Core + InfluxDB 3 Explorer + Grafana. |
| `.gitignore` | Ignora artefactos de compilación, entornos virtuales, credenciales locales y volúmenes de datos. |

---

## Firmware ESP32 (`control_sensores.ino`)

Compatible con **DOIT ESP32 DEVKIT V1** (`esp32_devkit`) y **ESP32 Dev Module** (`esp32_dev_module`). Requiere únicamente la librería externa **`SparkFun BME280`** (`^2.0.9`), además de las librerías integradas del core de ESP32 (`WiFi`, `HTTPClient`, `Wire`).

### Conexiones de hardware

> **Importante:** alimentar todos los sensores a **3.3 V** (`3V3`), **no a 5 V**, para no dañar los GPIOs del ESP32.

| Sensor | Función | Pin del sensor | Pin del ESP32 | Lógica / notas |
| --- | --- | --- | --- | --- |
| **KY-026** | Llama | `DO` | `GPIO 27` (`PIN_LLAMA`) | `HIGH` = llama (`INPUT_PULLDOWN`). |
| **TCRT5000 / IR-08H** | Proximidad / objeto | `DO` / `OUT` | `GPIO 26` (`PIN_IR`) | `LOW` = objeto cerca (`INPUT_PULLUP`). |
| **TCRT5000** *(opcional)* | Reflectancia analógica | `AO` | `GPIO 35` (`PIN_TCRT_AO`) | ADC `0..4095`. Si no se conecta, leerá ruido flotante. |
| **HC-SR602 (PIR)** | Movimiento | `OUT` | `GPIO 25` (`PIN_PIR`) | `HIGH` = movimiento (`INPUT_PULLDOWN`). |
| **BME280** | Temp., humedad y presión | `SDA` / `SCL` | `GPIO 21` / `GPIO 22` | Bus I2C; prueba direcciones `0x76` y `0x77`. |

### Características principales

- **Confirmación y retención de llama (`KY-026`):** tolera parpadeos de hasta `300 ms` (`LLAMA_HUECO_MS`), exige detección sostenida durante `500 ms` (`LLAMA_CONFIRMAR_MS`) para disparar alarma y retiene el estado `2000 ms` (`LLAMA_RETENER_MS`) tras dejar de ver llama.
- **Antirrebote IR (`TCRT5000` / `IR-08H`):** el estado solo cambia si se mantiene estable durante `200 ms` (`IR_ESTABLE_MS`).
- **Calentamiento PIR (`HC-SR602`):** ignora falsos positivos durante los primeros `20 s` (`PIR_CALENTAR_MS`) tras el arranque.
- **Validación y reconexión del BME280:** descarta lecturas fuera de rango o con `chip_id` inválido (omite `temperatura_c`, `humedad_pct` y `presion_hpa` cuando son `NAN` para no guardar ceros falsos) y tras `3` fallos consecutivos reintenta inicializarlo cada `10 s`.
- **Wi-Fi no bloqueante:** al arrancar espera un máximo de `5 s` (`WIFI_ESPERA_MS`); si no conecta, los sensores siguen funcionando y reintenta cada `15 s` (`WIFI_REINTENTO_MS`).
- **Envío HTTP sin bloqueo de `loop()`:**
  - Envía cada `5 s` (`ENVIO_MS`) y de forma inmediata cuando cambia `llama_detectada`, `objeto_detectado` o `movimiento_detectado`.
  - Utiliza `connectTimeout` de `800 ms` y `timeout` de `1000 ms`, actualiza `ultimoEnvio = millis()` **después** de terminar la petición y espacia los reintentos a `15 s` (`HTTP_REINTENTO_MS`) si el servidor no responde (evitando bloquear los temporizadores de llama/IR).
- **Monitor serie:** imprime eventos (`[EVENTO] ...`), estado HTTP y una línea JSON por segundo a **`115200` baudios**.
- **Configuración local opcional (`config_local.h`):** mediante `#if defined(__has_include) && __has_include("config_local.h")`, incluye `config_local.h` si existe y usa valores por defecto `#ifndef CFG_*` dentro de `control_sensores.ino` en caso contrario. Funciona tanto en **PlatformIO** como en **Arduino IDE** sin scripts adicionales.

> **Nota sobre alimentación por batería:** el regulador interno de la placa DOIT ESP32 DevKit requiere al menos **~4.5 V en `VIN`** para mantener `3.3 V` estables durante los picos de transmisión Wi-Fi. Una caída de tensión en `3V3` puede provocar fallos de I2C en el BME280 aunque el resto del nodo siga enviando.

---

## Servidor Flask (`flask/ServidorFlask.py`)

Actúa como puente entre el ESP32 e InfluxDB 3 Core. Solo requiere **`flask`** (ver `flask/requirements.txt`); realiza las escrituras HTTP a InfluxDB usando exclusivamente la librería estándar de Python (`urllib.request`).

### Variables de entorno (`flask/.env`)

Al iniciarse, carga automáticamente `flask/.env` si existe (sin sobreescribir variables ya definidas en el entorno del sistema):

| Variable | Valor por defecto | Descripción |
| --- | --- | --- |
| `INFLUXDB_URL` | `http://127.0.0.1:8181` | URL base de InfluxDB 3 Core. |
| `INFLUXDB_DB` | `jar-iot-db` | Nombre de la base de datos destino en InfluxDB 3. |
| `INFLUXDB_MEASUREMENT` | `sensores` | Nombre de la tabla / measurement. |
| `INFLUXDB_TOKEN` | *(vacío)* | Token Bearer de InfluxDB 3 (**obligatorio** para escribir). |
| `FLASK_HOST` | `0.0.0.0` | Interfaz de escucha (`0.0.0.0` permite acceso desde la LAN). |
| `FLASK_PORT` | `5000` | Puerto TCP del servidor Flask. |

### Endpoints y formato de datos

- `GET /` — Página básica de estado (`Hello IoT class!`).
- `GET /sensor_values` / `POST /sensor_values` — Acepta parámetros por query string (`GET`, usado por el ESP32) o cuerpo JSON (`POST`).

Convierte los parámetros a **InfluxDB Line Protocol** manteniendo tipos estrictos (`float` para magnitudes continuas e `int` con sufijo `i` para valores discretos):

- **Tags:** `id_nodo` (por defecto `desconocido`), `zona` (por defecto `sin_zona`).
- **Fields float (opcionales, se omiten si faltan):** `temperatura_c`, `humedad_pct`, `presion_hpa`.
- **Fields enteros (`i`, opcionales):** `llama_detectada`, `reflectancia_raw`, `objeto_detectado`, `movimiento_detectado`.

Ejemplo de línea enviada a `POST {INFLUXDB_URL}/api/v3/write_lp?db=jar-iot-db`:

```text
sensores,id_nodo=esp32_sens_cocina_01,zona=cocina temperatura_c=23.4,humedad_pct=48.2,presion_hpa=1012.3,llama_detectada=0i,reflectancia_raw=120i,objeto_detectado=0i,movimiento_detectado=1i
```

**Respuestas HTTP:**
- `200 OK` — Escrito en InfluxDB (`{"status": "ok", "database": "...", "line": "..."}`).
- `400 Bad Request` — Payload vacío o con campos numéricos inválidos.
- `502 Bad Gateway` — Error HTTP o de conexión contra InfluxDB (p. ej. `401 Unauthorized` si falta o es incorrecto `INFLUXDB_TOKEN`).

---

## Stack Docker (`docker/docker-compose.yaml`)

Despliega la base de datos de series temporales y las herramientas de consulta/visualización enlazadas a `127.0.0.1` en el equipo anfitrión:

| Servicio | Imagen | Contenedor | Puerto local | Persistencia | Notas |
| --- | --- | --- | --- | --- | --- |
| `influxdb` | `influxdb:3.12.0-core` | `influxdb3` | `127.0.0.1:8181` | `./data` | Almacenamiento en disco (`--object-store=file`, `--node-id=pc-iot`). |
| `explorer` | `influxdata/influxdb3-ui:1.11.0` | `influxdb3-explorer` | `http://127.0.0.1:8888` | `./explorer-data` | Modo admin; requiere `SESSION_SECRET_KEY` en `docker/.env`. |
| `grafana` | `grafana/grafana:latest` | `grafana` | `http://127.0.0.1:3003` | volumen `grafana-storage` | Visualización de métricas y paneles. |

---

## Puesta en marcha en local

### Prerrequisitos

- **Docker Desktop** (o Docker Engine con Docker Compose).
- **Python 3** (con soporte para `venv`).
- **VS Code + extensión PlatformIO** (recomendado) o **Arduino IDE** con la librería `SparkFun BME280`.

### 1. Levantar el stack de Docker (InfluxDB 3 + Explorer + Grafana)

1. Crea `docker/.env` definiendo una clave secreta para Explorer:
   ```dotenv
   SESSION_SECRET_KEY=cambia_esto_por_una_clave_aleatoria_larga
   ```
2. Inicia los servicios desde la carpeta `docker/`:
   ```powershell
   cd docker
   docker compose up -d
   ```
3. Genera un token de administración en InfluxDB 3 (si aún no tienes uno guardado):
   ```powershell
   docker exec influxdb3 influxdb3 create token --admin
   ```
   Guarda el token devuelto (`apiv3_...`); lo necesitarás para Flask, Explorer y Grafana.
4. Accede a los paneles locales:
   - **InfluxDB 3 Explorer:** `http://127.0.0.1:8888` (crea la base de datos `jar-iot-db` si no existe).
   - **Grafana:** `http://127.0.0.1:3003` (configura la fuente de datos apuntando a InfluxDB 3 en `http://influxdb:8181` si Grafana consulta desde dentro de la red Docker, usando el token y la base de datos `jar-iot-db`).

### 2. Configurar y ejecutar el servidor Flask

1. Copia `flask/.env.example` a `flask/.env` y pega tu token en `INFLUXDB_TOKEN`:
   ```powershell
   Copy-Item flask\.env.example flask\.env
   ```
   ```dotenv
   INFLUXDB_URL=http://127.0.0.1:8181
   INFLUXDB_DB=jar-iot-db
   INFLUXDB_MEASUREMENT=sensores
   INFLUXDB_TOKEN=apiv3_tu_token_aqui
   FLASK_HOST=0.0.0.0
   FLASK_PORT=5000
   ```
2. Crea el entorno virtual e instala dependencias:
   ```powershell
   python -m venv flask\.venv
   .\flask\.venv\Scripts\python.exe -m pip install -r flask\requirements.txt
   ```
3. Arranca el servidor:
   ```powershell
   .\flask\.venv\Scripts\python.exe flask\ServidorFlask.py
   ```
   *(Al ejecutarlo desde el botón **F5** si tienes la configuración `Debug Flask + Docker` en el archivo `.code-workspace`, Docker se levantará automáticamente antes de lanzar Flask y seguirá activo al detener el depurador.)*
4. **Firewall / Red local (Windows):** asegúrate de permitir conexiones entrantes **TCP en el puerto `5000`** para redes privadas en el Firewall de Windows (y habilita el acceso a red local si usas una VPN).

### 3. Configurar, compilar y flashear el ESP32

1. Averigua la IPv4 local de tu PC (`ipconfig` en Windows) en la misma red Wi-Fi a la que se conectará el ESP32.
2. Copia `config_local.h.example` a `config_local.h` y completa tus datos:
   ```powershell
   Copy-Item config_local.h.example config_local.h
   ```
   ```cpp
   #pragma once

   #define CFG_WIFI_SSID   "your_wifi_name"
   #define CFG_WIFI_PASS   "your_wifi_password"
   #define CFG_SERVER_HOST "192.168.50.40"
   #define CFG_SERVER_PORT 5000
   #define CFG_NODE_ID     "esp32_sens_cocina_01"
   #define CFG_ZONA        "cocina"
   ```
   *(Si no creas `config_local.h`, el firmware compilará igualmente usando los valores por defecto definidos en `control_sensores.ino`.)*
3. Compila y carga el firmware con **PlatformIO**:
   - Desde VS Code: selecciona el entorno `esp32_devkit` (o `esp32_dev_module` si tu placa es genérica) y pulsa **Upload and Monitor**.
   - Desde CLI:
     ```powershell
     pio run -e esp32_devkit -t upload
     pio device monitor -b 115200
     ```
   - Si se queda en `Connecting...`, mantén pulsado el botón **BOOT** del ESP32 hasta que comience la escritura.
4. *(Alternativa con Arduino IDE):* abre `control_sensores.ino`, instala **`SparkFun BME280`** desde el Gestor de Librerías, selecciona tu placa ESP32, sube el código y abre el Monitor Serie a `115200`.

### Verificación rápida

- En el **Monitor Serie** del ESP32 deberías ver lecturas JSON cada segundo y mensajes `[HTTP] 200  http://<IP>:5000/sensor_values?...`.
- En la **consola de Flask** deberías ver líneas `[RX] sensores,id_nodo=...` seguidas de `[INFLUX OK] db=jar-iot-db`.
- En **InfluxDB 3 Explorer** (`http://127.0.0.1:8888`) podrás consultar los registros recién guardados en la base de datos `jar-iot-db`, tabla `sensores`.

---

## Seguridad y archivos ignorados en Git

El archivo `.gitignore` excluye automáticamente secretos, entornos locales y volúmenes persistentes para evitar subirlos al repositorio:

- `config_local.h` (credenciales Wi-Fi e IP local del ESP32)
- `flask/.env` (token de InfluxDB 3) y `flask/.venv/` / `flask/__pycache__/`
- `docker/.env` (`SESSION_SECRET_KEY`), `docker/data/` y `docker/explorer-data/`
- `.pio/` y `.vscode/`
- `Práctica 0/`, `Práctica 1/` y `Práctica 2/` (excluidas del repositorio; permanecen solo en local si existen)
