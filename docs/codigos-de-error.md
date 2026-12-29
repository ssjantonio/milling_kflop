# Códigos de error agrupados por operación

Entrega **2.8.39**. Un mismo número puede significar cosas distintas según la operación. Hay que mirar **dónde** se publicó:

| Dónde | Operación |
|---|---|
| `[157]` / `[158]` / `[159]` | Causa del bloqueo INIT |
| `[163]` | Veto de rearme INIT |
| `[183]` | Resultado HOME o M109 P0 |
| `[187]` / `[188]` | Eje y fase HOME; durante HOME también protocolo Zero |
| `[197]` | Alarma de husillo |
| `[8]` | Estado del cambio de herramienta |
| `[100]` | Resultado del buzón PC |
| `[151]` / `[154]` | Recarga en caliente T1/T2 |
| Consola `A2 motivo=` | Rechazo de orden de husillo |
| Consola `M109` / `D8` | Base y prueba de marcha |

`DiagnosticoKFLOP.c` interpreta estas tablas. Un cero **no** acredita seguridad.

---

## 1. Husillo — alarmas `[197]`

Publican macros M3/M4/S, T3 o T1. T1 consume `[197]` y clasifica.

**Operativas** (`Operativa24`): paran giro y piden Halt. **No** deshabilitan ejes.  
Códigos: 1, 2, 4, 5, 6, 7, 10, 14, 16, 24.

**Protectoras**: bloqueo INIT, ESTOP al PC, ejes inhibidos.  
Códigos: 3, 8, 9, 11, 12, 13, 15, 17, 18, 19, 20, 21, 22, 23.

| Código | Nombre | Quién lo emite | Significado | Ejes |
|---|---|---|---|---|
| 0 | Sin pendiente | — | T1 ya consumió `[197]` | — |
| 1 | S fuera de rango | Macro husillo | S no está en 0…3000 | No |
| 2 | Orden rechazada A2 | Macro husillo | Ver `A2 motivo=` en consola | No |
| 3 | Sin muestra nueva | T3 / `FreshRPM` | `[192]` quieto ≥ 0,5 s | Sí |
| 4 | Inversión sin reposo | M3/M4 | Cambio de sentido con RUN o \|RPM\| > 10 | No |
| 5 | Permiso perdido al arrancar | Macro husillo | Condición cambió antes o al poner RUN | No |
| 6 | RUN retirado en espera | Macro husillo | 62 bajó mientras se confirmaba S | No |
| 7 | No alcanzó RPM en 20 s | Macro husillo | Menos de 3 muestras en tolerancia | No |
| 8 | Condición de marcha inválida | T3 | ESTOP, bloqueo, INIT, canal 7, base o S | Sí |
| 9 | Sin lector RPM | T1 `CheckRPMService` | RUN activo y servicio T3 perdido | Sí |
| 10 | HOME o aviso ocupado | Macro husillo | `[182]` o `[186]` | No |
| 11 | Liberación 54 | Macro, T3, T1 | Tirante en mando de soltar con RUN | Sí |
| 12 | Firma de lector incompatible | `FreshRPM` | `[192]` fuera de 1640000000…1640999999 | Sí |
| 13 | Reservado | — | Reservado; esta entrega no lo emite | Sí |
| 14 | Cancelación | `FreshRPM` | ESTOP, pausa, bloqueo, INIT o sesión | No |
| 15 | Fallo VFD | Varios | Entrada 1039 | Sí |
| 16 | Base M109 inválida | Macro / T3 | `[99]` fuera de 190…3000 | No |
| 17 | Canal 7 inactivo al inicio | `FreshRPM` | `chan[7].Enable = 0` antes de RUN | Sí |
| 18 | RPM inicial inválida | `FreshRPM` | `[199]` NaN/Inf o \|RPM\| > 100000 | Sí |
| 19 | Canal 7 inactivo en espera | Macro en confirmación | Canal 7 se apagó tras RUN | Sí |
| 20 | RPM inválida en marcha | Macro o T3 | `[199]` corrupta con RUN | Sí |
| 21 | Sin pulso INIT | T3 | T1 no late o `[180]` ≠ 21804 | Sí |
| 22 | RUN al cargar T3 | T3 al arrancar | 62 ya estaba alto | Sí |
| 23 | Configuración canal 7 | T3 / `FreshRPM` | Encoder 7 mal configurado | Sí |
| 24 | S fuera de la marcha | Macro / T3 | S fuera de 0,15×base … min(base, 3000) | No |

Tolerancias de confirmación: 5 % de la S ordenada, con piso de 30 RPM; 3 muestras consecutivas; plazo 20 s. Cada orden reinicia ese plazo.

### Rechazos A2 (alarma 2)

La consola imprime `A2 motivo=`. La alarma publicada sigue siendo **2**.

| Motivo | Texto |
|---|---|
| 1 | Halt pendiente |
| 2 | Alarma previa |
| 3 | Permiso INIT no confirmado |
| 4 | M109 ocupa la base, o macro auxiliar ocupada |
| 5 | Sin consigna S positiva |
| 6 | Falla VFD durante espera |
| 7 | Cambio de herramienta ocupado |
| 8 | Sin lector RPM válido antes del arranque |

---

## 2. INIT — bloqueo `[157]` `[158]` `[159]`

Solo T1 escribe el origen. Se conserva como historial. No autoriza movimiento.

| `[157]` causa | Significado | `[158]` detalle |
|---|---|---|
| 1 | Paro 1034 | Normalmente 1034 |
| 2 | HOME sin pulso `[185]` más de 0,5 s | Último `[185]` visto |
| 3 | Alarma protectora de husillo | Código de `[197]` |
| 4 | Pérdida de Enable | Máscara: bit0 X, bit1 Y, bit2 Z, bit3 A, bit5 MPG, bit6 canal virtual de A, bit7 encoder husillo |
| 5 | Validación general o arranque en frío | 0 genérico; 56 inhibición; 188 T4 retiró Zero; u otros según línea |

`[159]` es la línea de `InitAll.c` que detectó el primer bloqueo.

Máscara causa 4: 1=X, 2=Y, 4=Z, 8=A, 32=MPG, 64=canal virtual de A, 128=canal 7. A solo cuenta si el cuarto eje está encendido. Si A cae sin trabajo ni HOME, T1 apaga el cuarto eje y no bloquea. Si solo falta el canal 7 y RUN está apagado, T1 no bloquea por esa máscara.

---

## 3. INIT — veto de rearme `[163]`

Durante la sesión de habilitación. Fase `[162]`: 0 cerrado, 1 espera, 2 paro, 3 validando, 4 confirmar.

### Motivos 1…18

| Código | Significado |
|---|---|
| 1 | Paro 1034 |
| 2 | Nueva reserva: HOME, aviso, auxiliar, buzón o `[198]` |
| 3 | Cambio de herramienta `[8]` ≠ 0 |
| 4 | Cycle Start o Feed Hold activos |
| 5 | Pulsador 1035 o tirante 54 |
| 6 | Selector de banda 1036 o soluble 1032 |
| 7 | Fallo VFD, RUN o `[197]` |
| 8 | Trabajo activo o parada en curso |
| 9 | PC, aviso, Halt o buzón ocupado |
| 10 | Retirado. 1051 = 0 (paro local MPG) ya no impide habilitar; HOME sí exige 1051 = 1 |
| 11 | No están solo T1/T2/T3, o INIT aún no configuró |
| 12 | Sin reposo de husillo o muestras T3 caducadas |
| 13 | Salidas 48, 49, 50, 53 o 63 activas |
| 14 | Pregunta de habilitación vencida (30 s) |
| 15 | Grupo de ejes sin validar, o Enable fallido |
| 16 | Inhibición 56 |
| 17 | NO o respuesta no válida a “HABILITAR EJES?” |
| 18 | Mapa de límites XYZ incompleto |

### Motivos 116…124

| Código | Significado |
|---|---|
| 116 | Reposo previo al pulso de 1034 menor de 100 ms |
| 117 | Discontinuidad de tiempo en la sesión |
| 118 | Reserva cambiada o PC ocupada |
| 120 | Estado de reservas no reconocido |
| 121 | 1034 volvió a 1 sin 100 ms libres |
| 124 | Pulsación de 1034 menor de 100 ms |

Si T6 está activo al responder SI, INIT descarta el SI, deja `[163]=11` y pide otra confirmación.

---

## 4. HOME XYZ — resultado `[183]`

Solo **`[183] = 2`** y `[196] = 1` acreditan referencia. Un éxito anterior no vale si luego se pierde Enable o se hace otro HOME.

| `[183]` | Nombre | Mensaje al operador |
|---|---|---|
| 0 | Sin resultado | — |
| 1 | En curso | HOME_RUNNING |
| 2 | Completado | HOME_OK |
| −1 | HOME_ABORT | Pausa solicitada. Repita la referencia completa |
| −2 | HOME_ESTOP | Paro o bloqueo. Revise la consola antes del rearme |
| −3 | HOME_DISABLED | Eje inactivo. Revise el driver |
| −4 | HOME_TIMEOUT | Tiempo agotado. Revise movimiento y sensores |
| −5 | HOME_TRAVEL | Recorrido agotado. Revise sensor y sentido |
| −6 | HOME_LIMIT | Revise los finales de carrera |
| −7 | HOME_CONFIG | Revise ajustes y límites en HomeAll.c |
| −8 | HOME_SERVICE | INIT sin respuesta. Solicite revisión |
| −9 | HOME_BUSY | Equipo ocupado. Revise ejes y husillo |
| −10 | HOME_STATE | Estado interno no válido |
| −11 | HOME_STOP_FAIL | Parada sin confirmar. No reinicie |

`[187]` eje: −1 general, 0 X, 1 Y, 2 Z.  
`[188]` fase, salvo detalle de configuración:

| Fase | Significado |
|---|---|
| 0 | Comprobación inicial |
| 1 | Búsqueda del sensor |
| 2 | Frenado en el sensor |
| 3 | Liberación del sensor |
| 4 | Parada tras liberar |
| 5 | Búsqueda del índice |
| 6 | Frenado en el índice |
| 7 | Referencia terminada |
| 8 | Posicionamiento final XY |
| 19 | LimitSwitchOptions ≠ 0x123, con `[183]=−7` |
| 20 | LimitSwitchNegBit incorrecto, con `[183]=−7` |
| 21 | LimitSwitchPosBit incorrecto, con `[183]=−7` |

Durante HOME activo, `[187]`/`[188]` son el protocolo Zero: saludo 390, peticiones 391/392/393, fallo 399, Zero en curso −401/−402/−403.

HOME exige T4. Si se lanza en otro hilo: −9.

---

## 5. M109 — base y prueba P0

M109 P manual no usa `[183]`. Falla con mensaje en consola y diálogo. Códigos de `Block109` son textos, no números.

P0 reutiliza códigos HOME y añade:

| Código | Nombre | Significado |
|---|---|---|
| −8 | HOME_SERVICE | Comunicación T3/T6. Ver traza D8 |
| −12 | GEAR_CANCEL | Operador canceló o vencieron 60 s |
| −13 | GEAR_INHIBIT | Giro inhibido: permiso, 54, 1039, RUN, etc. |
| −14 | GEAR_UNSTABLE | Marcha inestable o fuera de las 6 bandas |
| −15 | GEAR_NO_STOP | Husillo sin parada confirmada en 20 s |
| −16 | GEAR_PC_ERROR | Buzón PC no disponible para el diálogo |

En esta máquina P0 está inhibido: `GEAR_PERMIT_BIT = −1`. El mensaje es *P0 inhibido. Sin permiso físico de giro. Use M109 P manual.*

### Traza D8, solo si P0 termina en −8

| D8 | Causa |
|---|---|
| 1 | `[192]` fuera de rango |
| 2 | Edad de muestra ≥ 0,5 s |
| 3 | Sin ACK a tiempo, se esperaba `[198]=−2` |
| 4 | Sin PWM a tiempo, se esperaba `[198]=−5` |

Fases D8: 1 reposo inicial, 2 diálogo, 3 reposo tras confirmar, 4 espera ACK, 5 espera PWM, 6 estabilización, 7 medición, 8 reposo final.

`[198]` enlace: 0 libre, −1 preparar, −2 ACK, −3 medir, −4 fallo, −5 PWM aplicado. Un valor positivo es RPM medias × 10.

Bases manuales a 120 Hz: I-L 190, I-M 350, I-H 620, II-L 900, II-M 1700, II-H 3000.

---

## 6. Cambio de herramienta M6 y servicio ATC

M6 y el servicio **no publican un código numérico propio**. Fallan con Halt y mensaje. El estado queda en `[8]`.

| `[8]` | Nombre | Uso actual |
|---|---|---|
| 0 | T_IDLE | Reposo. Único estado que admite rearme |
| 1 | T_START | M6 pide el cambio |
| 5 | T_WAIT_ON | Espera mando 54 |
| 3 | T_WAIT_MOVE | Tras sujetar, antes de confirmar |
| 15 | T_HOME | Pedido de HOME ATC |
| 100 | T_ERROR | Cambio interrumpido. No se borra solo |

El resto del enum (`T_WAIT_UNCLAMP`, `T_WAIT_CLAMP`, …) pertenece al perfil anterior. El servicio 2.8.39 usa sobre todo 0, 1, 3, 5, 15 y 100.

M6 interrumpe si:

- RUN 62 o tirante 54
- INIT no confirma o `[194]` ocupado
- `[8]` ≠ 0
- T ≤ 0 o T > 9999
- no hay HOME XYZ
- `[193]` no avanza en 0,5 s: *sin servicio de cambio*
- el operador cancela el diálogo
- el husillo no queda en reposo 0,5 s
- falla G43, bajada Z a −4064, o el servicio pasa a 100
- al terminar, `[7]` no coincide con la herramienta pedida

Si T ya es la herramienta actual `[7]`, M6 termina en 0 sin mover.

El servicio, ante fallo: quita RUN, soluble y aire, para ATC si se mueve, pone `[8]=100` y Halt.

---

## 7. Palpado, HOME A/ATC/husillo, m110 y macros de ejes

No hay tabla numérica. Convención de `FinishAux` / `main`:

| Retorno | Significado |
|---|---|
| 0 | Éxito |
| 1 | Fallo o interrupción |

Causas habituales: `BeginAux` rechazado, INIT no late, HOME ocupado, RUN activo, `[8]` ≠ 0, palpador ya activo o desconectado, G21 ausente, recorrido o tiempo agotados, PC no confirma el origen.

Palpadores 1030 y 1031: contacto activo en **0**.

`M110` sin HOME XYZ: Halt, ventana *M110 inhibido. Haga HOME.* y retorno 1. No mueve ningún eje.

`G28`, `G30` y `G53` los resuelve KMotionCNC, no KFLOP. La protección exige la `GCodeInterpreter.dll` compilada con `interprete/g28-home.patch`. **Con la DLL original no hay protección.** Con la DLL modificada:

- `G28` y `G30` llevan solo Z a 0 de máquina. Ignoran X, Y, A, el punto intermedio y los parámetros 5161 a 5188.
- Sin HOME (`[196]` distinto de 1), `G28`, `G30` y `G53` hacen Halt y muestran *Haga HOME*.

Mensajes del cuarto eje en consola:

| Mensaje | Significado |
|---|---|
| `4o EJE=1` / `4o EJE=0` | Encendido / apagado |
| `4o EJE sin cambio...` | Botón rechazado: hay trabajo, movimiento, alarma o bloqueo. Con bloqueo solo se permite apagar |
| `HOME A inhibido...` | El cuarto eje está apagado |
| `Trabajo parado: usa A...` | El programa mueve A con el eje apagado. La alarma de pantalla muestra *4o EJE* |

HOME A, ATC y husillo usan la misma convención 0/1. Halt de programa también devuelve 0; si no pudo retirar Z, lo dice en consola.

---

## 8. Buzón PC `[100]` y `PCRequest`

| `[100]` | Significado |
|---|---|
| 0 | Libre. Única confirmación válida |
| > 0 | Orden pendiente hacia KMotionCNC |
| < 0 | Error. **No** confirma Halt |

Órdenes que usa este proyecto:

| `[100]` | Orden |
|---|---|
| 1 | PC_COMM_ESTOP |
| 2 | PC_COMM_HALT |
| 3 | PC_COMM_EXECUTE |
| 15 | PC_COMM_MSG |
| 16 | PC_COMM_GET_VARS |
| 17 | PC_COMM_SET_VARS |
| 18 | PC_COMM_MDI |
| 25 | PC_COMM_GET_MISC_SETTINGS |
| 26 | PC_COMM_GET_MACHINE_COORDS |
| 28 | PC_COMM_UPDATE_FIXTURE |

Retornos internos de `PCRequest`:

| Código | Significado |
|---|---|
| 0 | PC aceptó |
| −1 | INIT bloqueado, ESTOP o versión |
| −2 | Buzón `[190]` ocupado. M109 puede reintentar 0,2 s |
| −3 | Buzón PC ya ocupado, Halt o aviso |
| −4 | Texto ≥ 199 caracteres |
| −5 | Cancelación, plazo o condición perdida durante la espera |

`[190]`: 0 libre, 1 T1, 2 macros, 3 diálogo M109 P0.

Un plazo vencido **no** borra la orden publicada. No reintentar a ciegas.

---

## 9. Recarga en caliente T1/T2

| Variable | Valor | Significado |
|---|---|---|
| `[154]` W_RESULT | 1 | Arranque lógico. HOME conservado |
| `[154]` | −1 | Arranque en frío |
| `[154]` | −2 | Recarga en curso |
| `[151]` W_STATE | 2835035 | T2 califica reposo y HOME |
| `[151]` | −1 | Sin HOME válido observado |
| `[151]` | −2 | HOME visto, pero máquina no en reposo |
| `[151]` | −3 | Reposo inestable, aún no 3 s |

Si la recarga falla, T1 hace sesión nueva, ejes inhibidos, HOME necesario.

---

## 10. MPG T2

No publica código de error. Inhibe el volante y apaga 44 si INIT no está listo, hay bloqueo, ESTOP, pausa, Cycle Start, HOME, Halt, alarma, trabajo, `[8]` ≠ 0, canal 5 apagado, 1051 = 0, o más de un eje/factor.

1051 = 0 es paro local. 1 = libre.

---

## 11. Diagnóstico T6

| Retorno | Significado |
|---|---|
| 0 | Informe emitido |
| 1 | No se ejecutó en T6. Sin captura |

El informe no manda órdenes. T6 altera la máscara de hilos: INIT no habilita mientras el informe corre.

---

## 12. Cómo leer un fallo en consola

1. Anotar el texto: `ALARMA n`, `HOME resultado=`, `INIT espera=`, `A2 motivo=`, `M109`.
2. Ejecutar `DiagnosticoKFLOP.c` en T6, en reposo.
3. Cruzar `[197]`, `[183]`, `[157…159]`, `[163]`, `[8]`, `[100]`.
4. No rearmar si `[183]` no es 2 o si `[8]` es 100.
5. Tras alarma protectora: revisar causa, soltar 1034, confirmar habilitación y repetir HOME.
