# Inventario de bits KFLOP y Konnect

Entrega de firmware: **2.8.39** (`F:\cnc`).  
Fuente: código del proyecto y mapa oficial Dynomotion de KFLOP / Konnect.

**Libre** significa que este proyecto no lee ni escribe el bit. Un pin puede seguir ocupado por encoder, paso/dirección o el bus Konnect aunque el C no haga `ReadBit`.

InitAll usa `AddKonnect` en **JP6**. JP4 queda disponible como GPIO. El PWM del husillo va por Konnect 59/60, no por el PWM hardware de JP6.

Confirmar siempre contra el esquema eléctrico del armario. El código documenta el uso lógico, no el cableado físico.

---

## Resumen de libres

| Grupo | Libres | Notas |
|---|---|---|
| Konnect salidas 48–63 | **51, 52** | El resto está asignado |
| Konnect entradas 1024–1055 | **1041, 1043, 1044, 1045, 1046, 1047** | Banco 2, entradas 17 y 19–23 |
| KFLOP JP4 | **20, 21, 22, 24, 25** | 16–19 y 23 son índices |
| KFLOP JP7 | **45** | 44 es LED del MPG |
| KFLOP JP5 | **40, 41** | Encoder 6 / paso 6 sin uso |
| Virtuales 1056–2047 | Casi todos | **1100** reservado si `SOLUBLE_SEPARADO=1`; hoy está en 0. **1120** y **1121** en uso |
| LEDs de placa 46, 47 | No usados por este C | Los puede usar el firmware KMotion |

Konnect tiene **2 salidas** y **6 entradas** libres. En KFLOP local hay **8 GPIO** libres si el cableado coincide con este mapa.

---

## 1. Konnect salidas (bits 48–63)

Salida Konnect `n` = bit `48+n`. Optoaisladas, 30 V / 250 mA.

| Bit | Out | Estado | Función en el código | Polaridad / uso |
|---|---|---|---|---|
| 48 | 0 | Usado | Banda / conveyor `BIT_CONVEYOR_ON` | 1 = marcha. Selector 1036 |
| 49 | 1 | Usado | Bomba soluble `BIT_SOLUBLE_ON` | 1 = bomba. M8/M9 o selector 1032 |
| 50 | 2 | Usado | Aceite `BIT_ACEITE_ON` | 1 = bomba. M100/M113 y M101/M114 |
| 51 | 3 | **Libre** | — | Sin `SetBit`/`ReadBit` en el proyecto |
| 52 | 4 | **Libre** | — | Sin `SetBit`/`ReadBit` en el proyecto |
| 53 | 5 | Usado / conflicto | Válvula soluble **y** `ATC_BIT_ON` | El código avisa: no reasignar. Init apaga 53 al bloquear |
| 54 | 6 | Usado | Tirante `DRAWBAR_BIT_ON` | 1 = soltar (pistón). 0 = sujetar (resorte) |
| 55 | 7 | Usado | Aire `BIT_AIR_ON` | M5 lo pone a 0. El cambiador lo restaura |
| 56 | 8 | Usado | Inhibición de motores | Solo se **lee**. Alto = inhibido. Nunca se escribe |
| 57 | 9 | Usado | Lámpara `BIT_LAMPARA` | Junto con 58, mando 1033 |
| 58 | 10 | Usado | Lámpara, segundo bit | `BIT_LAMPARA+1` |
| 59 | 11 | Usado | PWM husillo `HIGH_BIT` | Carga del filtro RC hacia 0–10 V |
| 60 | 12 | Usado | PWM husillo `LOW_BIT` | Descarga del filtro RC |
| 61 | 13 | Usado | LED ciclo `LED_RUNNING` | Parpadea en trabajo |
| 62 | 14 | Usado | RUN husillo `BIT_SPINDLE_RUN` | 1 = orden de marcha |
| 63 | 15 | Usado | Sentido `BIT_SPINDLE_FWD` | 1 = inversa (M4) |

El rearme exige 48, 49, 50, 53 y 63 en cero.

---

## 2. Konnect entradas (bits 1024–1055)

Entrada Konnect `n` = bit `1024+n`. Cuatro bancos de 8; cada banco comparte común.

| Bit | In | Banco | Estado | Función | Activo |
|---|---|---|---|---|---|
| 1024 | 0 | 0 | Usado | Límite / HOME X− | HOME X busca este bit |
| 1025 | 1 | 0 | Usado | Límite Y+ | |
| 1026 | 2 | 0 | Usado | Límite / HOME Z+ | HOME Z busca este bit |
| 1027 | 3 | 0 | Usado | Límite X+ | |
| 1028 | 4 | 0 | Usado | Límite / HOME Y− | HOME Y busca este bit |
| 1029 | 5 | 0 | Usado | Límite Z− | |
| 1030 | 6 | 0 | Usado | Palpador Z `BIT_Z_SENSOR` | Contacto = **0** |
| 1031 | 7 | 0 | Usado | Palpador XY `BIT_CENTER` | Contacto = **0** |
| 1032 | 8 | 1 | Usado | Selector soluble `RUN_SOLUBLE` | Alto = pedido manual |
| 1033 | 9 | 1 | Usado | Lámpara `LAMP_ON` | Alto = luces 57/58 |
| 1034 | 10 | 1 | Usado | Paro `ESTOP` | Alto = paro. Init bloquea |
| 1035 | 11 | 1 | Usado | Pulsador herramienta | Flanco para 54 |
| 1036 | 12 | 1 | Usado | Selector banda | Alto = salida 48 |
| 1037 | 13 | 1 | Usado | Cycle Start | Flanco |
| 1038 | 14 | 1 | Usado | Feed Hold | Flanco |
| 1039 | 15 | 1 | Usado | Fallo VFD `SPINDLE_FAIL` | Alto = alarma 15 |
| 1040 | 16 | 2 | Usado | HOME eje A `BIT_HOME_A` | Nivel 1 en `HomeA` |
| 1041 | 17 | 2 | **Libre** | — | Candidato a permiso M109 P0 |
| 1042 | 18 | 2 | Usado | HOME ATC `ATC_BIT_HOME` | |
| 1043 | 19 | 2 | **Libre** | — | |
| 1044 | 20 | 2 | **Libre** | — | |
| 1045 | 21 | 2 | **Libre** | — | |
| 1046 | 22 | 2 | **Libre** | — | |
| 1047 | 23 | 2 | **Libre** | — | |
| 1048 | 24 | 3 | Usado | MPG eje A `SELECTA` | Alto = seleccionado |
| 1049 | 25 | 3 | Usado | MPG eje Y `SELECTY` | |
| 1050 | 26 | 3 | Usado | MPG eje Z `SELECTZ` | |
| 1051 | 27 | 3 | Usado | Enable / paro MPG | **1 = libre**, 0 = paro local |
| 1052 | 28 | 3 | Usado | MPG factor 100 | |
| 1053 | 29 | 3 | Usado | MPG eje X `SELECTX` | |
| 1054 | 30 | 3 | Usado | MPG factor 1 | |
| 1055 | 31 | 3 | Usado | MPG factor 10 | |

`GEAR_PERMIT_BIT` está en **-1**. Un permiso físico de giro para M109 P0 podría ir en una entrada libre, por ejemplo 1041, sin tocar 54 ni 1039.

Las entradas libres 1041 y 1043–1047 están en el banco 2 (1040–1047): deben compartir el mismo común y la misma polaridad que 1040 y 1042.

---

## 3. KFLOP local (bits 0–47)

### JP7 — encoder 0–3, paso/dir 0–3, GPIO 44/45

| Bit | Pin | Estado | Función |
|---|---|---|---|
| 0 | 7 | Ocupado HW | Encoder 0 A — eje X |
| 1 | 8 | Ocupado HW | Encoder 0 B — eje X |
| 2 | 9 | Ocupado HW | Encoder 1 A — eje Y |
| 3 | 10 | Ocupado HW | Encoder 1 B — eje Y |
| 4 | 11 | Ocupado HW | Encoder 2 A — eje Z |
| 5 | 12 | Ocupado HW | Encoder 2 B — eje Z |
| 6 | 13 | Ocupado HW | Encoder 3 A — eje A |
| 7 | 14 | Ocupado HW | Encoder 3 B — eje A |
| 8 | 15 | Ocupado HW | Paso 0 — X (`OutputChan0=0`) |
| 9 | 16 | Ocupado HW | Dir 0 — X |
| 10 | 17 | Ocupado HW | Paso 1 — Y |
| 11 | 18 | Ocupado HW | Dir 1 — Y |
| 12 | 19 | Ocupado HW | Paso 2 — Z |
| 13 | 20 | Ocupado HW | Dir 2 — Z |
| 14 | 21 | Ocupado HW | Paso 3 — ATC (`ch4 OutputChan0=3`) |
| 15 | 22 | Ocupado HW | Dir 3 — ATC |
| 44 | 5 | Usado | LED / marca MPG `PIN_ON`. Init lo pone como salida |
| 45 | 6 | **Libre** | GPIO 3,3 V. El C no lo usa |

Los límites XYZ **no** están en JP7: el código los asigna a Konnect 1024–1029.

### JP4 — Aux0, índices y GPIO (Konnect no está aquí)

| Bit | Pin | Estado | Función |
|---|---|---|---|
| 16 | 5 | Usado | Índice X `INDX_X` |
| 17 | 6 | Usado | Índice Z `INDX_Z` |
| 18 | 7 | Usado | Índice Y `INDX_Y` |
| 19 | 10 | Usado | Índice A `INDX_A` |
| 20 | 11 | **Libre** | GPIO 3,3 V, pull-down 150 Ω |
| 21 | 12 | **Libre** | GPIO 3,3 V, pull-down 150 Ω |
| 22 | 13 | **Libre** | GPIO 3,3 V, pull-down 150 Ω |
| 23 | 14 | Usado | Índice husillo `SP_INDEX_BIT` |
| 24 | 15 | **Libre** | GPIO 3,3 V |
| 25 | 16 | **Libre** | GPIO 3,3 V |

### JP6 — bus Konnect (no usar como GPIO)

| Bits | Estado | Función |
|---|---|---|
| 26–35 | Ocupado HW | `InitAux` + `AddKonnect`: DB0–DB7, CLKIN, STARTIN |

El PWM hardware PWM0–PWM7 de estos pines no está disponible mientras Konnect esté en JP6.

### JP5 — encoder 4–7 / paso 4–7

| Bit | Pin | Estado | Función |
|---|---|---|---|
| 36 | 1 | Ocupado HW | Encoder 4 A — ATC (`ch4 InputChan0=4`) **y** mux de Paso 4 |
| 37 | 2 | Ocupado HW | Encoder 4 B — ATC **y** mux de Dir 4 |
| 38 | 3 | Ocupado HW | Encoder 5 A — MPG |
| 39 | 4 | Ocupado HW | Encoder 5 B — MPG |
| 40 | 5 | **Libre** | Encoder 6 / Paso 6. El canal 6 es virtual y no lee este pin |
| 41 | 6 | **Libre** | Encoder 6 B / Dir 6 |
| 42 | 7 | Ocupado HW | Encoder 7 A — husillo |
| 43 | 8 | Ocupado HW | Encoder 7 B — husillo |

**Conflicto de mux:** el eje A sale por `OutputChan0=4` (paso/dir 4 = bits 36/37) y el ATC lee el encoder 4 en esos mismos bits. En KFLOP no pueden ser encoder y paso a la vez. Hay que confirmar en el armario si A o el encoder del ATC están cableados así.

Canales 5 y 7 son solo lectura. `OutputChan0=13` no corresponde a un paso físico 0–7.

### LEDs de placa

| Bit | Estado | Función |
|---|---|---|
| 46 | No usado por este C | LED0 KFLOP |
| 47 | No usado por este C | LED1 KFLOP |

---

## 4. Virtuales extendidos (1056–2047)

| Rango | Estado | Uso |
|---|---|---|
| 1056–1071 | Libre en este montaje | Salidas de un 2.º Konnect, dirección 1 |
| 1088–1119 | Libre, salvo 1100 | Entradas de un 2.º Konnect |
| **1100** | Reservado en software | `SOLUBLE_PEDIDO_CNC`. Solo si `SOLUBLE_SEPARADO=1`. Hoy vale **0** y no se toca |
| **1120** | Usado | `A_BOTON`. Lo pone el botón 4º EJE; T2 lo valida y lo borra |
| **1121** | Usado | `A_CAMBIO`. T2 pide el cambio del cuarto eje; T1 lo ejecuta y lo borra |
| 1122–2047 | Libre | Más placas o bits virtuales de usuario |

Con una sola Konnect, 1100 no es un borne físico.

### Cuarto eje opcional

INIT deja el eje A apagado. El botón **4º EJE** lo enciende o lo apaga, solo en reposo. El bit 175 (`SCR_BIT_EJE4`) muestra el estado.

- **Apagado:** el canal 3 no se vigila y el sistema de coordenadas usa el canal 6 (`A_VIRTUAL`), sin entrada ni salida. El DRO de A muestra 0.
- **Encendido:** el canal 3 se pone a cero, se habilita y vuelve a ser obligatorio durante un trabajo. Hay que hacer HOME A.
- **Programa que mueve A con el eje apagado:** T2 para el trabajo cuando ve moverse el canal 6. La parada llega después de empezar ese movimiento, no antes.

Conectar o desconectar el cuarto eje solo con la máquina y su driver sin tensión.

---

## 5. Lista compacta de libres utilizables

**Konnect salidas:** 51, 52

**Konnect entradas:** 1041, 1043, 1044, 1045, 1046, 1047

**KFLOP GPIO:** 20, 21, 22, 24, 25 (JP4, 3,3 V), 45 (JP7, 3,3 V), 40, 41 (JP5, 5 V tolerante)

Antes de cablear 40/41 o 36/37, conviene cerrar el mux A / encoder ATC.

---

## 6. Definiciones en el código

| Símbolo | Bit | Archivo |
|---|---|---|
| `BIT_HOME_X` | 1024 | `MySpindleDefs.h` |
| `BIT_HOME_Y` | 1028 | `MySpindleDefs.h` |
| `BIT_HOME_Z` | 1026 | `MySpindleDefs.h` |
| `INDX_X` | 16 | `MySpindleDefs.h` |
| `INDX_Y` | 18 | `MySpindleDefs.h` |
| `INDX_Z` | 17 | `MySpindleDefs.h` |
| `INDX_A` | 19 | `MySpindleDefs.h` |
| `SP_INDEX_BIT` | 23 | `MySpindleDefs.h` |
| `RUN_SOLUBLE` | 1032 | `MySpindleDefs.h` |
| `LAMP_ON` | 1033 | `MySpindleDefs.h` |
| `ESTOP` | 1034 | `MySpindleDefs.h` |
| `TOOL_CHANGE_BTN` | 1035 | `MySpindleDefs.h` |
| `RUN_CONVEYOR` | 1036 | `MySpindleDefs.h` |
| `CYCLESTARTBIT` | 1037 | `MySpindleDefs.h` |
| `FEEDHOLDBIT` | 1038 | `MySpindleDefs.h` |
| `SPINDLE_FAIL` | 1039 | `MySpindleDefs.h` |
| `BIT_HOME_A` | 1040 | `MySpindleDefs.h` |
| `ATC_BIT_HOME` | 1042 | `MySpindleDefs.h` |
| `BIT_Z_SENSOR` | 1030 | `MySpindleDefs.h` |
| `BIT_CENTER` | 1031 | `MySpindleDefs.h` |
| `BIT_CONVEYOR_ON` | 48 | `MySpindleDefs.h` |
| `BIT_SOLUBLE_ON` | 49 | `MySpindleDefs.h` |
| `BIT_ACEITE_ON` | 50 | `MySpindleDefs.h` |
| `BIT_VALVULA_SOLUBLE_ON` | 53 | `MySpindleDefs.h` |
| `ATC_BIT_ON` | 53 | `MySpindleDefs.h` |
| `DRAWBAR_BIT_ON` | 54 | `MySpindleDefs.h` |
| `BIT_AIR_ON` | 55 | `MySpindleDefs.h` |
| `BIT_LAMPARA` | 57 | `MySpindleDefs.h` |
| `HIGH_BIT` | 59 | `MySpindleDefs.h` |
| `LOW_BIT` | 60 | `MySpindleDefs.h` |
| `LED_RUNNING` | 61 | `MySpindleDefs.h` |
| `BIT_SPINDLE_RUN` / `SPINDLECW_BIT` | 62 | `MySpindleDefs.h` |
| `BIT_SPINDLE_FWD` / `SPINDLECCW_BIT` | 63 | `MySpindleDefs.h` |
| `ENABLE_MPG` | 1051 | `MPGServiceSmoothHardwareEnc.c` |
| `SELECTA` | 1048 | `MPGServiceSmoothHardwareEnc.c` |
| `SELECTY` | 1049 | `MPGServiceSmoothHardwareEnc.c` |
| `SELECTZ` | 1050 | `MPGServiceSmoothHardwareEnc.c` |
| `SELECTX` | 1053 | `MPGServiceSmoothHardwareEnc.c` |
| `FACTOR100` | 1052 | `MPGServiceSmoothHardwareEnc.c` |
| `FACTOR1` | 1054 | `MPGServiceSmoothHardwareEnc.c` |
| `FACTOR10` | 1055 | `MPGServiceSmoothHardwareEnc.c` |
| `PIN_ON` | 44 | `MPGServiceSmoothHardwareEnc.c` |
| Inhibición motores | 56 | `InitAll.c` (`INH56`) |
| `SOLUBLE_PEDIDO_CNC` | 1100 | `InitAll.c` (inactivo) |
| `SCR_BIT_EJE4` | 175 | `MySpindleDefs.h` |
| `A_BOTON` | 1120 | `MySpindleDefs.h` |
| `A_CAMBIO` | 1121 | `MySpindleDefs.h` |
| `GEAR_PERMIT_BIT` | −1 | `HQGear.h` (sin pin) |

Límites de canal en `InitAll.c`:

| Eje | Negativo | Positivo |
|---|---|---|
| X | 1024 | 1027 |
| Y | 1028 | 1025 |
| Z | 1029 | 1026 |
