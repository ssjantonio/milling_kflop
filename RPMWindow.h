/* Ventana nominal de la transmision. Compartida entre T3, T5 y T6.
 * Solo valida consignas de marcha. S0 se resuelve antes como paro.
 * No forzar 1.5 V al frenar, al corregir sobrevelocidad ni en reposo. */
#ifndef RPM_WINDOW_H
#define RPM_WINDOW_H
#define V_MIN_MARCHA 1.5
double MinS32(double base) { return base*V_MIN_MARCHA/VFD_REFERENCE_MAX; }
double MaxS32(double base) { return base>MAX_RPM ? MAX_RPM : base; }
int AcceptS32(double speed,double base)
{
    /* Comparacion positiva. No dividir por una base invalida ni
     * redondear consignas fuera de rango. Ambos extremos incluidos. */
    if(BASE_RPM_OK(base) && speed>0 && speed<=MAX_RPM &&
       speed<=base && speed*VFD_REFERENCE_MAX>=base*V_MIN_MARCHA) return 1;
    return 0;
}
#endif
