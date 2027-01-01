import math
import os
from pathlib import Path
from urllib.error import HTTPError, URLError
from urllib.parse import quote
from urllib.request import Request, urlopen

from flask import Flask, jsonify, request


def _load_dotenv(env_path: Path) -> None:
    if not env_path.is_file():
        return
    for raw_line in env_path.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        key = key.strip()
        value = value.strip()
        if len(value) >= 2 and value[0] == value[-1] and value[0] in ("\"", "'"):
            value = value[1:-1]
        if key and key not in os.environ:
            os.environ[key] = value


_load_dotenv(Path(__file__).resolve().parent / ".env")

INFLUXDB_URL = os.environ.get("INFLUXDB_URL", "http://127.0.0.1:8181").rstrip("/")
INFLUXDB_DB = os.environ.get("INFLUXDB_DB", "iot-db")
INFLUXDB_MEASUREMENT = os.environ.get("INFLUXDB_MEASUREMENT", "sensores")
INFLUXDB_TOKEN = os.environ.get("INFLUXDB_TOKEN", "").strip()
FLASK_HOST = os.environ.get("FLASK_HOST", "0.0.0.0")
FLASK_PORT = int(os.environ.get("FLASK_PORT", "5000"))

FLOAT_FIELDS = ("temperatura_c", "humedad_pct", "presion_hpa")
INT_FIELDS = (
    "llama_detectada",
    "reflectancia_raw",
    "objeto_detectado",
    "movimiento_detectado",
)

app = Flask(__name__)


def _escape_measurement(val: str) -> str:
    return val.replace("\\", "\\\\").replace(",", "\\,").replace(" ", "\\ ")


def _escape_tag(val: str) -> str:
    return (
        val.replace("\\", "\\\\")
        .replace(",", "\\,")
        .replace("=", "\\=")
        .replace(" ", "\\ ")
    )


def _is_present(value) -> bool:
    return value is not None and str(value).strip() != ""


def build_line_protocol(payload: dict) -> str:
    id_nodo = str(payload.get("id_nodo") or "desconocido").strip() or "desconocido"
    zona = str(payload.get("zona") or "sin_zona").strip() or "sin_zona"

    fields = []
    for key in FLOAT_FIELDS:
        raw = payload.get(key)
        if not _is_present(raw):
            continue
        try:
            num = float(raw)
        except (TypeError, ValueError) as exc:
            raise ValueError(f"Campo float inválido '{key}': {raw!r}") from exc
        if not math.isfinite(num):
            raise ValueError(f"Campo float no finito '{key}': {raw!r}")
        fields.append(f"{key}={num}")

    for key in INT_FIELDS:
        raw = payload.get(key)
        if not _is_present(raw):
            continue
        try:
            num = int(raw)
        except (TypeError, ValueError) as exc:
            raise ValueError(f"Campo entero inválido '{key}': {raw!r}") from exc
        fields.append(f"{key}={num}i")

    if not fields:
        raise ValueError("No se recibieron campos numéricos válidos")

    measurement = _escape_measurement(INFLUXDB_MEASUREMENT)
    tags = f"id_nodo={_escape_tag(id_nodo)},zona={_escape_tag(zona)}"
    return f"{measurement},{tags} {','.join(fields)}"


def write_to_influx(line: str) -> None:
    url = f"{INFLUXDB_URL}/api/v3/write_lp?db={quote(INFLUXDB_DB, safe='')}"
    headers = {"Content-Type": "text/plain; charset=utf-8"}
    if INFLUXDB_TOKEN:
        headers["Authorization"] = f"Bearer {INFLUXDB_TOKEN}"
    req = Request(url, data=line.encode("utf-8"), headers=headers, method="POST")
    with urlopen(req, timeout=5) as resp:
        resp.read()


@app.route("/")
def index():
    return "<h1> Hello IoT class! </h1>"


@app.route("/sensor_values", methods=["GET", "POST"])
def read_sensors():
    if request.method == "GET":
        payload = request.args.to_dict()
    else:
        payload = request.get_json(silent=True) or {}
        if not isinstance(payload, dict):
            return jsonify({"status": "error", "detail": "JSON inválido"}), 400

    try:
        line = build_line_protocol(payload)
    except ValueError as exc:
        print(f"[BAD REQUEST] {exc} | payload={payload}")
        return jsonify({"status": "error", "detail": str(exc)}), 400

    print(f"[RX] {line}")

    try:
        write_to_influx(line)
    except HTTPError as exc:
        body = exc.read().decode("utf-8", errors="replace").strip()
        detail = f"HTTP {exc.code}: {body or exc.reason}"
        print(f"[INFLUX ERROR] {detail}")
        return jsonify({"status": "error", "detail": detail}), 502
    except URLError as exc:
        detail = f"No se pudo conectar a InfluxDB ({INFLUXDB_URL}): {exc.reason}"
        print(f"[INFLUX ERROR] {detail}")
        return jsonify({"status": "error", "detail": detail}), 502

    print(f"[INFLUX OK] db={INFLUXDB_DB}")
    return jsonify({"status": "ok", "database": INFLUXDB_DB, "line": line}), 200


if __name__ == "__main__":
    if not INFLUXDB_TOKEN:
        print(
            "[WARN] INFLUXDB_TOKEN vacío. Configúralo en flask/.env o como variable de entorno."
        )
    print(f"[START] Flask en http://{FLASK_HOST}:{FLASK_PORT} -> {INFLUXDB_URL} (db={INFLUXDB_DB})")
    app.run(host=FLASK_HOST, port=FLASK_PORT)
