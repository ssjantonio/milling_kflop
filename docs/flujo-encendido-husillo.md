# Flujo completo de encendido del husillo

Entrega **2.8.39**. El giro no lo ordena un único hilo.

| Actor | Archivo | Papel |
|---|---|---|
| PC / KMotionCNC | intérprete | Entrega S en `[113]` y lanza M3, M4, S o M5 |
| Macro M3 | `SpindleOnK.c` | `SpindleCommand(1)` |
| Macro M4 | `SpindleOnRevK.c` | `SpindleCommand(-1)` |
| Macro S | `SpindleJog.c` | `SpindleCommand(0)` |
| Macro M5 | `SpindleReset.c` en T7 | Quita RUN y aire |
| T3 | `DisplaySpindleRPMEncoder.c` | Mide RPM, PID y PWM |
| T1 | `InitAll.c` | Supervisa lector, tirante y alarmas |
| M109 | `SetSpindlerBaseSpeed.c` en T6 | Fija la base `[99]` |

M3 y M4 **no leen** `[113]`. Usan la S ya guardada en `[97]`. Un bloque `M3 S1000` solo funciona si KMotionCNC ejecuta antes la acción S, o si `[97]` ya contiene esa consigna.

---

## 1. Condiciones previas

Sin esto, M3/M4 se rechazan o T3 no aplica tensión.

1. T1, T2 y T3 residentes. `[180] = 21804`. T1 publica pulso en `[181]`.
2. Init no bloqueado: `[184] = 0`, ESTOP 1034 en bajo, inhibición 56 en bajo.
3. Canal 7 habilitado, encoder 7 configurado (`ENCODER7_CONFIG_OK`).
4. T3 vivo: `[192]` con firma `1640000000…1640999999` y avance al menos cada 0,5 s.
5. Base M109 válida: `[99]` entre **190 y 3000 RPM**. Sin base no hay valor por defecto.
6. S dentro de la ventana de la marcha: `0,15 × base ≤ S ≤ min(base, 3000)`.
7. Tirante en mando de sujeción: salida **54 = 0**. El software no mide la fuerza del resorte.
8. Variador sin fallo: entrada **1039 = 0**.
9. Cambio de herramienta en reposo: `[8] = 0`.
10. Sin HOME ni aviso: `[182] = 0`, `[186] = 0`.
11. Sin Halt ni alarma previa: `[195] = 0`, `[197] = 0`.
12. Sin macro auxiliar ni M109 ocupando `[194]`.

HOME XYZ **no** es requisito de `SpindleCommand`. El husillo puede girar con ejes habilitados aunque `[196]` sea 0. Cycle Start sí exige más condiciones de máquina, pero no forma parte de este encendido.

M109 P0 **no** enciende el husillo en esta entrega: `GEAR_PERMIT_BIT = -1`. La base se fija a mano, por ejemplo `M109 P1700`.

---

## 2. Cadena física

```
S y base  →  PID en T3  →  PWM 59/60  →  filtro RC  →  0–10 V al VFD
                                                      ↓
Encoder 7 (4096 cuentas/vuelta)  →  canal 7  →  [199] RPM  →  PID
Salida 62 = RUN     Salida 63 = sentido (0 M3, 1 M4)
```

Escala del variador: **0–10 V = 0–120 Hz**.  
Tensión nominal sin PID: `Vnom = S × 10 / base`.  
T3 no mide la tensión del borne. El diagnóstico `[170…179]` es interno.

Constantes: `KP=3`, `KI=0,5`, `KD=0,6`, periodo PID **15 ms**, PWM `R=120 Ω`, `C=0,001 F`, `PWM_VCC=12,15 V`.

---

## 3. Guardar S sin girar

`SpindleJog.c` → `SpindleCommand(0)`.

1. Lee S desde `[113]`.
2. Si S está fuera de `0…3000`, alarma **1**.
3. Si S = 0: quita RUN 62, pone `[97]=0` y `[98]=0`. Equivale a paro de consigna, no a M5 completo: M5 también quita aire 55.
4. Si la base `[99]` es inválida: borra `[97]` y alarma **16**.
5. Si S no cabe en la ventana de la marcha: alarma **24**.
6. Si M109 ocupa `[194]` (105 o 106): rechazo A2.
7. Si HOME o aviso ocupados: alarma **10**.
8. Si RUN 62 está apagado: **solo guarda** `[97]=S`. No pone RUN. Imprime `Vnom`. T3 sigue con PWM a 0 V.

Un S positivo con el husillo ya en marcha guarda la nueva consigna y entra en una espera nueva de 20 s, con tolerancia **5 % de S, mínimo 30 RPM**. El override de pantalla reenvía esa misma acción S.

---

## 4. Encendido M3 / M4, paso a paso

`SpindleCommand(1)` o `SpindleCommand(-1)`. La S sale de `[97]`.

### 4.1 Filtros que no ponen RUN

| Orden | Condición | Resultado |
|---|---|---|
| 1 | S fuera de 0…3000 | Alarma 1. Quita 62/63, `[97]=0` |
| 2 | Base `[99]` fuera de 190…3000 | Borra `[97]`. Alarma 16 |
| 3 | S fuera de la ventana de marcha | Alarma 24 |
| 4 | `[194]` = 105 o 106 | Rechazo A2, alarma 2 |
| 5 | HOME `[182]` o aviso `[186]` | Alarma 10 |
| 6 | Salida 54 ≠ 0 | Alarma 11 |
| 7 | Entrada 1039 | Alarma 15 |
| 8 | Halt `[195]` | Rechazo A2 |
| 9 | Alarma previa `[197]` | Rechazo A2 |

### 4.2 Permiso de INIT

`BeginTask()`:

1. Captura sesión `[191]` y pulso `[181]`.
2. Si ya está cancelado, bloqueado, en ESTOP, en pausa 1038 o `[180]` no es 21804, falla.
3. Espera a que T1 avance `[181]`, máximo 0,5 s.
4. Si T1 no late, falla. Rechazo A2 motivo 3: *Permiso INIT no confirmado*.

Después:

- `[194]` ocupado → A2 motivo 4  
- S ≤ 0 → A2 motivo 5  
- 1039 otra vez → A2 motivo 6  
- `[8] ≠ 0` → A2 motivo 7  

### 4.3 Primera muestra RPM, antes de RUN

`FreshRPM()` espera un `[192]` distinto, máximo 0,5 s.

Exige:

- 1039 = 0  
- `Cancelled()` falso  
- encoder 7 bien configurado  
- canal 7 habilitado  
- firma RPM válida  
- `[199]` no NaN/Inf y `|RPM| ≤ 100000`  

Si el husillo estaba apagado y falla el lector, **no pone RUN**. Rechazo A2 motivo 8.

Luego se vuelven a comprobar 54, base, ventana de S, HOME, auxiliar, Halt y aviso. Si algo cambió durante la espera: alarma **5**.

### 4.4 Sentido y RUN

M3 (`mode=1`):

- Si 63 ya indica inversa **y** (RUN activo o `|RPM| > 10`), alarma **4**. Hay que hacer M5 y esperar reposo.
- Pone **63 = 0**.
- Tolerancia de confirmación: **5 % de S, mínimo 30 RPM**.

M4 (`mode=-1`):

- Misma prohibición de invertir en marcha.
- Pone **63 = 1**.
- Tolerancia de confirmación: **5 % de S, mínimo 30 RPM**.

Tras ceder CPU se revalidan cancelación, Halt, `[197]`, HOME, aviso, `[194]`, `[8]`, canal 7, encoder y 1039. Si falla: alarma 5. Si 54 se soltó: alarma 11.

Solo entonces:

- **`SetBit(62)` RUN**
- `[98] = mode` (1 o −1)

La macro **no escribe** `[97]` en M3/M4. T3 lee la S que ya estaba guardada.

### 4.5 Confirmación de velocidad

Plazo único: **20 s**, reiniciado en cada M3, M4 o cambio de S.

En cada muestra nueva de T3:

1. Si RUN 62 se apagó: alarma **6**.
2. Si 54 se soltó: alarma **11**.
3. Si `|S − |RPM||` está dentro de tolerancia, suma 1; si no, reinicia el contador.
4. Con **3 muestras consecutivas** dentro de tolerancia, la macro termina en éxito. El husillo sigue girando. T3 mantiene el PID.

Si vence el plazo:

- 1039 → alarma 15  
- 54 suelta → alarma 11  
- RUN ya bajo → alarma 6  
- cancelación → alarma 14  
- si no: **alarma 7**. Quita RUN, pide Halt, imprime desplazamiento del encoder 7. T1 trata el 7 como alarma **operativa**: no tumba los ejes.

---

## 5. Qué hace T3 cuando ve RUN

Bucle residente, cada turno de KFLOP.

1. Cada 15 ms lee canal 7 y calcula  
   `RPM = 60 × Δcuentas / (4096 × Δt)`.  
   El signo indica sentido. Publica `[199]` y **después** avanza `[192]`.
2. Si el intervalo entre muestras llega a 0,5 s: pierde la ventana. Si RUN estaba activo, para con alarma 3.
3. Si 54 ≠ 0 y RUN = 1: quita 62/63, PWM 0, Halt, `[197]=11`.
4. Si RUN = 1 y (T1 no late, encoder mal, `[197]` o Halt): para. Código 23 o 21.
5. Si HOME/`[182]` y RUN: quita RUN. El HOME no admite giro.
6. Si RUN = 0: PWM 0 V, borra integral y derivada.
7. Si RUN = 1, condiciones de marcha:
   - 1039, ESTOP, bloqueo, INIT ausente, canal 7 apagado, base inválida o S fuera de 0…3000 → paro, alarma 15 u 8.
   - S fuera de la ventana de la marcha → alarma 24.
8. En muestra fresca calcula el PID:
   - `error = S − |RPM|`
   - `salida = S + 3×error + 0,6×Δerror + 0,5×integral`
   - satura a `0…min(base, 3000)`
   - `Vref = salida × 10 / base`, tope 10 V
9. PWM por área: 59 carga el RC, 60 lo descarga. Sin demanda, 0 V.

Mientras RUN siga alto y T1 vivo, T3 es el único que mueve 59/60 en marcha normal.

---

## 6. Qué hace T1 durante el giro

En cada barrido, si 62 = 1:

- Vigila que `[192]` avance.
- Si 54 se suelta, canal 7 se apaga, encoder mal, firma RPM inválida, 1039, o `[192]` quieto más de 0,5 s:
  - quita 62 y 63
  - `StopCoordinatedMotion`
  - `[197] = 11`, **15** o **9**

Esas tres son alarmas **protectoras**. T1 bloquea ejes, pide ESTOP al PC y deja `[180]=0`.

Si la alarma es operativa (1, 2, 4, 5, 6, 7, 10, 14, 16, 24):

- quita RUN y S
- pide Halt
- `[180]=0` mientras dure `paroOperativo`
- **no** deshabilita ejes

T1 no genera la tensión. Si T3 muere, T1 retira RUN al caducar el pulso RPM.

Para liberar la herramienta, T1 exige 0,5 s de reposo observado: |RPM| < 1, encoder 7 sin desviarse más de 20 cuentas, RUN = 0, canal 7 vivo. RUN apagado no basta.

---

## 7. Paro normal M5

`SpindleReset.c`, T7, Exec/Wait.

1. **Antes de cualquier consulta:** `ClearBit(62)` y `ClearBit(55)`.
2. T3 ve RUN bajo: PWM 0, integral a 0.
3. Si M109 P0 estaba en curso (`[182]=106`), M5 incrementa `[191]` y cancela la prueba.
4. M5 **no** espera al encoder y **no** borra `[97]`, `[99]`, 63 ni alarmas.
5. El aire 55 queda apagado.

Halt de programa (`SafeZ_SpindleOff.c`) incrementa `[191]`, puede subir Z a 0 si había RUN y HOME, y después quita 62. Halt no es ESTOP.

---

## 8. Diagrama

```mermaid
flowchart TD
    A[KMotionCNC: S y M3 o M4] --> B{Base 99 valida y S en ventana?}
    B -->|No| Z1[Alarma 16 o 24. Sin RUN]
    B -->|Si| C{54=0, 1039=0, INIT listo, lector vivo?}
    C -->|No| Z2[Rechazo. RUN no se pone]
    C -->|Si| D[BeginTask: espera pulso T1]
    D --> E[FreshRPM: muestra nueva en 0.5 s]
    E -->|Falla| Z2
    E -->|OK| F{M3 o M4}
    F -->|M3| G[63=0 tolerancia 5 por ciento de S]
    F -->|M4| H[63=1 tolerancia 5 por ciento de S]
    G --> I[SetBit 62 RUN]
    H --> I
    I --> J[T3: PID y PWM 59/60]
    J --> K{3 muestras en tolerancia antes de 20 s?}
    K -->|Si| L[Macro OK. T3 sigue regulando]
    K -->|No| M[Alarma 7. Quita RUN. Halt]
    L --> N[T1 vigila 192, 54 y 1039]
    N --> P{Cambio de S u override?}
    P -->|Si| Q[Guardar S. Espera nueva 20 s, 5 por ciento de S]
    Q --> K
    P -->|No| O[M5: quita 62 y 55. T3 PWM 0]
```

---

## 9. Variables y bits del encendido

| Recurso | Uso |
|---|---|
| `[97]` | S de marcha. M3/M4 la leen. S en reposo la escribe |
| `[98]` | Modo: 0 paro, 1 M3, −1 M4 |
| `[99]` | Base M109 a 10 V / 120 Hz |
| `[113]` | S que entrega KMotionCNC. Solo la usa `SpindleCommand(0)` |
| `[180]` | INIT listo = 21804 |
| `[181]` | Latido T1 |
| `[192]` | Pulso T3 |
| `[199]` | RPM firmadas |
| `[194]` | Reserva de macros / M109 |
| `[195]` | Halt |
| `[197]` | Alarma de husillo |
| 54 | Tirante. 0 = mando de sujeción |
| 55 | Aire. M5 lo apaga |
| 59 / 60 | PWM carga / descarga |
| 62 | RUN |
| 63 | Sentido |
| 1034 | ESTOP |
| 1039 | Fallo VFD |
| Canal 7 | Encoder husillo, solo lectura |

---

## 10. Alarmas que cortan el encendido o la marcha

| Código | Significado | ¿T1 bloquea ejes? |
|---|---|---|
| 1 | S fuera de 0…3000 | No |
| 2 | Orden rechazada A2 | No |
| 3 | Sin RPM nuevas en 0,5 s | Sí |
| 4 | Inversión sin reposo | No |
| 5 | Permiso perdido al poner RUN | No |
| 6 | RUN retirado durante la espera | No |
| 7 | No alcanzó S en 20 s | No |
| 8 | Condición de marcha inválida en T3 | Sí |
| 9 | T1 no ve servicio RPM | Sí |
| 10 | HOME o aviso ocupado | No |
| 11 | Tirante 54 suelto | Sí |
| 12 | Firma `[192]` incompatible | Sí |
| 14 | Cancelación | No |
| 15 | Fallo VFD 1039 | Sí |
| 16 | Base M109 inválida | No |
| 17 / 19 | Canal 7 apagado | Sí |
| 18 / 20 | `[199]` inválida | Sí |
| 21 | T3 no ve pulso INIT | Sí |
| 22 | RUN ya activo al cargar T3 | Sí |
| 23 | Configuración canal 7 | Sí |
| 24 | S fuera de la ventana de la marcha | No |

---

## 11. Secuencia de operador recomendada

1. INIT, confirmar habilitación, HOME si se va a mecanizar.
2. Elegir marcha en la caja.
3. `M109 P…` con la base de esa marcha. Comprobar en consola el rango de S.
4. `S…` con un valor dentro de esa ventana.
5. `M3` o `M4`. Esperar a que la macro confirme 3 muestras.
6. Mecanizar.
7. `M5` antes de soltar herramienta o cambiar marcha.
8. Tras cambiar marcha, otro `M109 P…`. Si la S anterior ya no cabe, M109 la borra.

Ejemplo con II-M, base 1700:

- S mínima: `1700 × 1,5 / 10 = 255 RPM`
- S máxima: `min(1700, 3000) = 1700 RPM`
- `S1000` → `Vnom = 1000 × 10 / 1700 ≈ 5,88 V` antes del PID
