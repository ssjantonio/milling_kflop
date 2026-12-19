# Autotune del PID de husillo

Programa de botón: `AutotunePID.c`. Hilo **T6**, VAR 0. T1, T2 y T3 deben estar residentes.

El ensayo gira el husillo con el PID actual, aplica un escalón pequeño de S y **propone** `KP_SP`, `KI_SP` y `KD_SP`. No escribe las ganancias ni recarga T3.

## Antes de lanzarlo

1. INIT listo, sin HOME, ESTOP ni programa en marcha.
2. Marcha identificada con M109. La base `[99]` debe ser válida.
3. Herramienta sujeta. El permiso de giro es el mismo que M109: mando 54 en sujeción.
4. Asignar el botón a `AutotunePID.c` en T6.

## Qué hace

1. Pide confirmación.
2. Arranca en una S interior a la ventana de la marcha.
3. Espera estabilizar.
4. Sube S unos 80 a 180 RPM, sin salir de la ventana.
5. Mide retraso, `t63`, sobreimpulso y error residual.
6. Para el husillo y muestra la propuesta.

`DT_SP` se queda en 15 ms. Si la respuesta ya queda dentro de 10 RPM, sin sobreimpulso útil, deja las ganancias actuales.

## Después

Si acepta la propuesta, copie los valores a `MySpindleDefs.h`:

```
#define KP_SP ...
#define KI_SP ...
#define KD_SP ...
```

Recompile y recargue solo **T3**. T1 no hace falta para este cambio.

Repita el ensayo en cada marcha que use de forma habitual. La inercia de II-H no es la de una marcha baja.

La consola imprime las ganancias con todos los decimales. El diálogo muestra KP y KD con dos decimales, y KI con tres.
