"""
Proyecto Dummy - Simulacion del clasificador de la ESP32
========================================================

Pasa cada captura rapida (CSV de 1500 muestras) por una copia en Python
del clasificador que corre en la ESP32, y compara el resultado con el
movimiento real (tomado del nombre del archivo).

Uso:
    python simular_clasificador.py <carpeta_con_csv> [version]

    version = 1, 2 o 3 (por defecto 3, la cargada para la demo)

Salida:
    - Matriz de confusion en pantalla
    - Aciertos por dia (solo movimientos detectados)
    - resultados_v<version>.csv con el resultado de cada captura

Formato de los CSV (el que descarga la pagina):
    t_ms,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps
Nombre: <tipo>_<repeticion>.csv  (golpe_31.csv, empujon_12.csv, ...)
    Dia 1 = repeticiones 1-10, dia 2 = 11-29, dia 3 = 30 en adelante.
    normal_1 y normal_1_2 se excluyen: fueron pruebas con la caja en la mesa.
"""
import glob
import os
import re
import sys

import numpy as np
import pandas as pd

# ---- Parametros (iguales al codigo de la ESP32) ----
TRIG_ACEL = 0.5      # g
TRIG_GIRO = 120      # grados/s
VENTANA = 800        # ms que se observa el movimiento
ESPERA = 1200        # ms sin detectar despues de clasificar


# ---- Reglas (funcion clasificar() de la ESP32) ----
def version1(f):
    rgx = f["gx"] / (f["gy"] + 1)
    gyd = f["gy"] / max(f["dyn"], 0.01)
    if f["dyn"] < 0.9 and f["giro"] < 180:
        return "NORMAL"
    if rgx > 2.5 or (f["amax"] < 1.9 and f["giro"] > 200):
        return "ESQUIVE"
    if f["jerk"] > 0.5 or gyd > 150:
        return "GOLPE"
    return "EMPUJON"


def version2(f):
    rgx = f["gx"] / (f["gy"] + 1)
    gyd = f["gy"] / max(f["dyn"], 0.01)
    if f["jerk"] > 0.5:
        return "GOLPE"
    if f["dyn"] < 0.9 and f["giro"] < 100:
        return "NORMAL"
    if rgx > 2.5 or (f["amax"] < 1.9 and f["giro"] > 120):
        return "ESQUIVE"
    if gyd > 200:
        return "GOLPE"
    return "EMPUJON"


def version3(f):
    rgx = f["gx"] / (f["gy"] + 1)
    if f["dyn"] > 8 or f["jerk"] > 2:
        return "GOLPE"
    if f["giro"] < 100:
        return "NORMAL"
    if rgx > 2.0 or f["giro"] < 200:
        return "ESQUIVE"
    return "EMPUJON"


REGLAS = {1: version1, 2: version2, 3: version3}


def simular(df, clasificar):
    """Copia del loop() de la ESP32: linea base, disparo, ventana y espera."""
    A = df[["ax_g", "ay_g", "az_g"]].values
    G = df[["gx_dps", "gy_dps", "gz_dps"]].values
    t = df["t_ms"].values

    base = A[0].copy()
    estado = 0            # 0 = reposo, 1 = observando, 2 = espera
    dyn_prev, t_prev = 0.0, t[0]
    eventos = []

    for i in range(len(t)):
        dyn = np.linalg.norm(A[i] - base)       # distancia a la linea base (g)
        giro = np.linalg.norm(G[i])             # magnitud del giro (grados/s)
        amag = np.linalg.norm(A[i])             # |a| (g)
        dt = max(t[i] - t_prev, 0.5)
        jerk = abs(dyn - dyn_prev) / dt         # g/ms

        if estado == 0:
            base = 0.98 * base + 0.02 * A[i]    # filtro pasa-bajas
            if dyn > TRIG_ACEL or giro > TRIG_GIRO:
                estado, t0 = 1, t[i]
                f = dict(dyn=dyn, giro=giro, gx=abs(G[i, 0]), gy=abs(G[i, 1]),
                         amax=amag, jerk=0.0)
        elif estado == 1:
            f["dyn"] = max(f["dyn"], dyn)
            f["giro"] = max(f["giro"], giro)
            f["gx"] = max(f["gx"], abs(G[i, 0]))
            f["gy"] = max(f["gy"], abs(G[i, 1]))
            f["amax"] = max(f["amax"], amag)
            f["jerk"] = max(f["jerk"], jerk)
            if t[i] - t0 > VENTANA:
                eventos.append((clasificar(f), f))
                estado, t_fin = 2, t[i]
        else:
            base = 0.98 * base + 0.02 * A[i]
            if t[i] - t_fin > ESPERA:
                estado = 0

        dyn_prev, t_prev = dyn, t[i]
    return eventos


def main():
    carpeta = sys.argv[1] if len(sys.argv) > 1 else "."
    version = int(sys.argv[2]) if len(sys.argv) > 2 else 3
    clasificar = REGLAS[version]

    filas = []
    for ruta in sorted(glob.glob(os.path.join(carpeta, "*.csv"))):
        m = re.search(r"(normal|esquive|empujon|golpe)_(\d+)(_\d+)?\.csv$", os.path.basename(ruta))
        if not m:
            continue
        nombre = m.group(0)[:-4]
        if nombre in ("normal_1", "normal_1_2"):
            continue
        rep = int(m.group(2))
        dia = 1 if rep <= 10 else (2 if rep < 30 else 3)

        eventos = simular(pd.read_csv(ruta), clasificar)
        no_normales = [e for e in eventos if e[0] != "NORMAL"]
        if no_normales:
            pred, f = no_normales[0]
        elif eventos:
            pred, f = eventos[0]
        else:
            pred, f = "SIN EVENTO", None

        filas.append(dict(
            archivo=nombre, dia=dia, real=m.group(1).upper(), detectado=pred,
            acel_g=round(f["dyn"], 2) if f else "",
            giro_dps=round(f["giro"]) if f else "",
            gx_gy=round(f["gx"] / (f["gy"] + 1), 2) if f else "",
            jerk=round(f["jerk"], 2) if f else "",
        ))

    res = pd.DataFrame(filas)
    # NORMAL sin evento = correcto
    res["correcto"] = (res.real == res.detectado) | ((res.real == "NORMAL") & (res.detectado == "SIN EVENTO"))

    print(f"Reglas version {version} - {len(res)} capturas\n")
    print("Matriz de confusion (filas = real, columnas = detectado):")
    print(pd.crosstab(res.real, res.detectado), "\n")

    print("Aciertos por dia (sin contar movimientos que no se detectaron):")
    for d in sorted(res.dia.unique()):
        s = res[res.dia == d]
        det = s[(s.detectado != "SIN EVENTO") | (s.real == "NORMAL")]
        print(f"  Dia {d}: {det.correcto.sum()}/{len(det)} = {100 * det.correcto.mean():.0f} %")

    salida = f"resultados_v{version}.csv"
    res.to_csv(salida, index=False)
    print(f"\nResultado de cada captura guardado en {salida}")


if __name__ == "__main__":
    main()
