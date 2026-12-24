// Plugin de prueba: fondo, vineta y marcos en el menu (v0.6) (GTA SA 2.10 arm64)
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <stdint.h>
#include <time.h>

MYMOD(com.grove.menuprueba, GroveMenuPrueba, 0.6, Grove)

struct CRect { float left, top, right, bottom; };
struct CRGBA { uint8_t r, g, b, a; };

struct RsGlobalInicio { const char* nombre; int ancho; int alto; };

static void (*DrawRect)(const CRect&, const CRGBA&) = nullptr;
static RsGlobalInicio* pantalla = nullptr;

static void Caja(float x1, float y1, float x2, float y2, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    CRect c = { x1, y1, x2, y2 };
    CRGBA color = { r, g, b, a };
    DrawRect(c, color);
}

// Esquina de pixeles estilo PS1. dx y dy indican hacia donde crece
static void Esquina(float x, float y, float dx, float dy, float p)
{
    for(int k = 0; k < 9; ++k)
    {
        if(k == 5 || k == 7) continue; // huecos
        float ax = x + k * p * dx, ay = y + k * p * dy;
        Caja(ax, y, ax + p, y + p, 74, 190, 70, 255);
        Caja(x, ay, x + p, ay + p, 74, 190, 70, 255);
    }
}

static void DibujarFondo()
{
    float W = (float)pantalla->ancho, H = (float)pantalla->alto;
    float fin = H * 0.70f; // abajo quedan visibles los botones originales
    float p = H / 135.0f;

    Caja(0, 0, W, fin, 8, 22, 11, 255);

    // vineta: franjas que se acumulan hacia los bordes
    for(int i = 1; i <= 14; ++i)
    {
        float gx = W * 0.016f * i, gy = fin * 0.022f * i;
        Caja(0, 0, gx, fin, 0, 0, 0, 22);
        Caja(W - gx, 0, W, fin, 0, 0, 0, 22);
        Caja(0, 0, W, gy, 0, 0, 0, 20);
        Caja(0, fin - gy, W, fin, 0, 0, 0, 20);
    }

    // lineas de VHS
    for(float y = 0; y < fin; y += p)
        Caja(0, y, W, y + p * 0.35f, 0, 0, 0, 60);

    float m = p * 3;
    Esquina(m, m, 1, 1, p);
    Esquina(W - m - p, m, -1, 1, p);
    Esquina(m, fin - m - p, 1, -1, p);
    Esquina(W - m - p, fin - m - p, -1, -1, p);

    // punto rojo de grabacion, parpadea
    static int cuadro = 0;
    if((++cuadro / 30) % 2 == 0)
        Caja(W - p * 20, p * 10, W - p * 16, p * 14, 215, 40, 40, 255);
}

// Textos en letra gotica, convertidos a rectangulos {x, y, ancho, alto}
struct Pix { uint8_t x, y, w, h; };
static const Pix T0[] = { // Pausa
{3,7,6,1},{12,7,4,1},{6,8,5,1},{13,8,3,1},{2,8,1,2},{1,10,3,1},{14,9,3,2},{44,10,1,1},{2,11,3,1},{7,9,3,3},{22,11,6,1},{30,11,3,1},{43,11,5,1},{52,11,6,1},{3,12,2,1},{14,11,1,2},{25,12,3,1},{45,12,2,1},{55,12,3,1},{3,13,1,1},{13,13,3,1},{21,12,2,2},{41,12,3,2},{51,12,2,2},{2,14,1,1},{8,12,2,3},{41,14,7,1},{7,15,3,1},{14,14,3,2},{42,15,1,1},{5,16,5,1},{15,16,2,1},{20,14,3,3},{26,13,2,4},{31,12,2,5},{36,11,2,6},{50,14,3,3},{56,13,2,4},{4,17,9,1},{15,17,1,1},{20,17,4,1},{25,17,4,1},{30,17,4,1},{35,17,4,1},{41,17,4,1},{46,15,2,3},{50,17,4,1},{55,17,4,1},{8,18,7,1},{21,18,3,1},{26,18,2,1},{31,18,4,1},{36,18,3,1},{40,18,1,1},{42,18,5,1},{51,18,3,1},{56,18,2,1},{8,19,2,1},{44,19,1,1},{7,20,3,2},{7,22,2,1},
};
static const Pix T1[] = { // Partidas
{3,7,6,1},{12,7,4,1},{6,8,5,1},{13,8,3,1},{41,8,2,1},{47,7,2,2},{52,8,5,1},{2,8,1,2},{55,9,4,1},{1,10,3,1},{14,9,3,2},{56,10,4,1},{76,10,1,1},{2,11,3,1},{7,9,3,3},{22,11,6,1},{30,11,3,1},{34,11,2,1},{40,9,3,3},{46,11,3,1},{54,11,1,1},{64,11,6,1},{75,11,5,1},{3,12,2,1},{14,11,1,2},{25,12,3,1},{31,12,5,1},{39,12,5,1},{67,12,3,1},{77,12,2,1},{3,13,1,1},{13,13,3,1},{21,12,2,2},{63,12,2,2},{73,12,3,2},{2,14,1,1},{8,12,2,3},{40,13,2,2},{53,12,2,3},{73,14,7,1},{7,15,3,1},{14,14,3,2},{74,15,1,1},{5,16,5,1},{15,16,2,1},{20,14,3,3},{26,13,2,4},{31,13,2,4},{40,15,3,2},{47,12,2,5},{52,15,3,2},{58,11,2,6},{62,14,3,3},{68,13,2,4},{4,17,9,1},{15,17,1,1},{20,17,4,1},{25,17,4,1},{31,17,5,1},{40,17,5,1},{47,17,3,1},{53,17,6,1},{62,17,4,1},{67,17,4,1},{73,17,4,1},{78,15,2,3},{8,18,7,1},{21,18,3,1},{26,18,2,1},{32,18,3,1},{41,18,3,1},{47,18,2,1},{54,18,3,1},{63,18,3,1},{68,18,2,1},{72,18,1,1},{74,18,5,1},{8,19,2,1},{76,19,1,1},{7,20,3,2},{7,22,2,1},
};
static const Pix T2[] = { // Misiones
{4,7,5,1},{12,7,2,1},{17,7,4,1},{2,8,1,1},{6,8,11,1},{19,8,3,1},{25,7,2,2},{41,7,2,2},{7,9,3,1},{13,9,3,1},{19,9,4,1},{2,9,2,2},{20,10,1,1},{33,10,1,1},{51,10,1,1},{80,10,1,1},{2,11,3,1},{19,11,2,1},{24,11,3,1},{32,11,5,1},{40,11,3,1},{49,11,5,1},{61,11,4,1},{70,11,3,1},{79,11,5,1},{3,12,2,1},{34,12,2,1},{51,12,3,1},{57,11,3,2},{62,12,3,1},{72,12,2,1},{81,12,2,1},{3,13,1,1},{18,12,2,2},{30,12,3,2},{69,12,2,2},{72,13,1,1},{77,12,3,2},{8,10,2,5},{14,10,2,5},{30,14,7,1},{68,14,4,1},{77,14,7,1},{8,15,1,1},{14,15,1,1},{31,15,1,1},{78,15,1,1},{7,16,2,1},{13,16,2,1},{18,14,3,3},{25,12,2,5},{41,12,2,5},{47,12,2,5},{58,13,2,4},{63,13,2,4},{68,15,3,2},{3,17,3,1},{7,17,1,1},{10,17,4,1},{18,17,5,1},{25,17,3,1},{30,17,4,1},{35,15,2,3},{41,17,3,1},{47,17,4,1},{52,13,2,5},{58,17,3,1},{69,17,3,1},{73,17,1,1},{77,17,4,1},{82,15,2,3},{2,18,4,1},{9,18,4,1},{19,18,3,1},{25,18,2,1},{29,18,1,1},{31,18,5,1},{41,18,2,1},{48,18,4,1},{58,18,2,1},{63,17,3,2},{70,18,3,1},{76,18,1,1},{78,18,5,1},{33,19,1,1},{49,19,1,1},{80,19,1,1},
};
static const Pix T3[] = { // Guardar
{9,7,1,1},{11,7,2,1},{6,8,3,1},{11,8,4,1},{48,8,5,1},{4,9,1,1},{12,9,2,1},{51,9,4,1},{7,9,2,2},{11,10,2,1},{52,10,4,1},{3,10,2,2},{7,11,8,1},{19,11,3,1},{31,11,6,1},{40,11,3,1},{44,11,2,1},{50,11,1,1},{61,11,6,1},{70,11,3,1},{74,11,2,1},{7,12,3,1},{12,12,4,1},{34,12,3,1},{41,12,5,1},{64,12,3,1},{71,12,5,1},{7,13,2,1},{13,13,3,1},{30,12,2,2},{60,12,2,2},{2,12,3,3},{7,14,1,1},{49,12,2,3},{3,15,3,1},{14,14,2,2},{3,16,4,1},{13,16,2,1},{20,12,2,5},{25,11,2,6},{29,14,3,3},{35,13,2,4},{41,13,2,4},{48,15,3,2},{54,11,2,6},{59,14,3,3},{65,13,2,4},{71,13,2,4},{4,17,4,1},{13,17,1,1},{19,17,4,1},{24,17,4,1},{29,17,4,1},{34,17,4,1},{41,17,5,1},{49,17,6,1},{59,17,4,1},{64,17,4,1},{71,17,5,1},{5,18,7,1},{20,18,4,1},{25,18,3,1},{30,18,3,1},{35,18,2,1},{42,18,3,1},{50,18,3,1},{60,18,3,1},{65,18,2,1},{72,18,3,1},{8,19,2,1},
};
static const Pix T4[] = { // Estadísticas
{57,2,1,1},{56,3,1,2},{55,5,1,1},{9,7,3,1},{6,8,3,1},{10,8,4,1},{28,8,2,1},{43,8,5,1},{55,7,2,2},{71,8,2,1},{77,7,2,2},{4,9,2,1},{7,9,2,1},{11,9,2,1},{46,9,4,1},{19,10,1,1},{47,10,4,1},{63,10,1,1},{105,10,1,1},{3,10,2,2},{7,10,3,2},{11,11,2,1},{18,11,5,1},{27,9,3,3},{35,11,6,1},{45,11,1,1},{54,11,3,1},{62,11,5,1},{70,9,3,3},{76,11,3,1},{84,11,4,1},{93,11,6,1},{104,11,5,1},{7,12,6,1},{20,12,2,1},{26,12,5,1},{38,12,3,1},{64,12,2,1},{69,12,5,1},{86,12,2,1},{96,12,3,1},{106,12,2,1},{7,13,2,1},{16,12,3,2},{34,12,2,2},{60,12,3,2},{92,12,2,2},{102,12,3,2},{2,12,3,3},{6,14,1,1},{16,14,7,1},{27,13,2,2},{44,12,2,3},{60,14,7,1},{70,13,2,2},{102,14,7,1},{3,15,3,1},{17,15,1,1},{61,15,1,1},{103,15,1,1},{3,16,4,1},{27,15,3,2},{33,14,3,3},{39,13,2,4},{43,15,3,2},{49,11,2,6},{55,12,2,5},{70,15,3,2},{77,12,2,5},{83,12,2,5},{91,14,3,3},{97,13,2,4},{4,17,4,1},{13,17,1,1},{16,17,4,1},{21,15,2,3},{27,17,5,1},{33,17,4,1},{38,17,4,1},{44,17,6,1},{55,17,3,1},{60,17,4,1},{65,15,2,3},{70,17,5,1},{77,17,3,1},{83,17,5,1},{91,17,4,1},{96,17,4,1},{102,17,4,1},{107,15,2,3},{5,18,7,1},{15,18,1,1},{17,18,5,1},{28,18,3,1},{34,18,3,1},{39,18,2,1},{45,18,3,1},{55,18,2,1},{59,18,1,1},{61,18,5,1},{71,18,3,1},{77,18,2,1},{84,18,3,1},{92,18,3,1},{97,18,2,1},{101,18,1,1},{103,18,5,1},{8,19,2,1},{19,19,1,1},{63,19,1,1},{105,19,1,1},
};
static const Pix T5[] = { // Ajustes
{4,7,6,1},{13,7,1,1},{7,8,3,1},{12,8,2,1},{18,7,2,2},{45,8,2,1},{2,8,2,3},{8,9,6,2},{18,10,1,1},{37,10,1,1},{62,10,1,1},{2,11,3,1},{17,11,3,1},{23,11,3,1},{36,11,5,1},{44,9,3,3},{52,11,3,1},{61,11,5,1},{3,12,2,1},{8,11,2,2},{38,12,2,1},{43,12,5,1},{54,12,2,1},{63,12,2,1},{3,13,1,1},{8,13,1,1},{34,12,3,2},{51,12,2,2},{54,13,1,1},{59,12,3,2},{7,14,1,1},{34,14,7,1},{44,13,2,2},{50,14,4,1},{59,14,7,1},{6,15,1,1},{35,15,1,1},{60,15,1,1},{4,16,3,1},{11,11,3,6},{24,12,2,5},{29,11,2,6},{44,15,3,2},{50,15,3,2},{3,17,7,1},{12,17,4,1},{23,17,4,1},{28,17,4,1},{34,17,4,1},{39,15,2,3},{44,17,5,1},{51,17,3,1},{55,17,1,1},{59,17,4,1},{64,15,2,3},{6,18,3,1},{12,18,3,1},{24,18,4,1},{29,18,3,1},{33,18,1,1},{35,18,5,1},{45,18,3,1},{52,18,3,1},{58,18,1,1},{60,18,5,1},{18,12,2,8},{37,19,1,1},{62,19,1,1},{18,20,1,1},{17,21,1,1},
};
static const Pix T6[] = { // Salir
{7,7,5,1},{33,7,1,1},{5,8,1,1},{9,8,8,1},{38,7,2,2},{4,9,1,1},{11,9,4,1},{7,10,1,1},{3,10,2,2},{6,11,2,1},{22,11,6,1},{37,11,3,1},{42,11,3,1},{46,11,2,1},{6,12,11,1},{25,12,3,1},{43,12,5,1},{2,12,3,2},{6,13,5,1},{14,13,3,1},{21,12,2,2},{3,14,2,1},{15,14,2,1},{3,15,3,1},{16,15,1,1},{3,16,4,1},{15,16,1,1},{20,14,3,3},{26,13,2,4},{31,8,2,9},{38,12,2,5},{43,13,2,4},{4,17,4,1},{14,17,1,1},{20,17,4,1},{25,17,4,1},{31,17,3,1},{38,17,3,1},{43,17,5,1},{5,18,9,1},{21,18,3,1},{26,18,2,1},{31,18,2,1},{38,18,2,1},{44,18,3,1},{8,19,3,1},
};

static void Texto(const Pix* t, int n, float x, float y, float c, uint8_t r, uint8_t g, uint8_t b)
{
    if(r > 100) // separacion de color tipo VHS
        for(int i = 0; i < n; ++i)
        {
            float ax = x + t[i].x * c, ay = y + t[i].y * c;
            float bx = ax + t[i].w * c, by = ay + t[i].h * c, d = c * 0.6f;
            Caja(ax - d, ay, bx - d, by, 255, 30, 80, 90);
            Caja(ax + d, ay, bx + d, by, 30, 200, 255, 90);
        }
    for(int i = 0; i < n; ++i)
    {
        float ax = x + t[i].x * c, ay = y + t[i].y * c;
        Caja(ax, ay, ax + t[i].w * c, ay + t[i].h * c, r, g, b, 255);
    }
}
#define TEXTO(t, x, y, c, r, g, b) Texto(t, sizeof(t) / sizeof(Pix), x, y, c, r, g, b)

static int tiempo = 0;

static volatile int elegida = 0;       // opcion resaltada
static volatile int tocando = -1;      // opcion donde empezo el toque
static volatile int dedo = -1;         // dedo que estamos siguiendo
static volatile int pendiente = -1;    // accion por ejecutar en el hilo del juego
static volatile long ultimoDibujo = 0; // para saber si el menu esta en pantalla

static volatile bool arrastrando = false;
static volatile int ultimoY = 0, inicioY = 0;
static volatile bool sonar = false;    // sonido pendiente de reproducir

static void* motorAudio = nullptr;
static void (*Sonido)(void*, int, float, float) = nullptr;
static void (*OnStartGame)(void*) = nullptr;
static void (*OnBriefs)(void*) = nullptr;
static void (*OnStats)(void*) = nullptr;
static void (*OnResume)(void*) = nullptr;
static void (*OnSettings)(void*) = nullptr;
static void (*OnExit)(void*) = nullptr;
static uintptr_t vtablaMenu = 0;

static long Milis()
{
    timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

static unsigned Azar(unsigned n)
{
    n = (n ^ 61u) ^ (n >> 16); n *= 9u; n ^= n >> 4; n *= 0x27d4eb2du;
    return n ^ (n >> 15);
}

// Barra con degradado, dientes de sierra, brillo y pulso
static void Barra(float x1, float y1, float x2, float y2)
{
    const int N = 24;
    float h = (y2 - y1) / N, diente = (y2 - y1) * 0.22f;
    int fase = tiempo % 60;
    int pulso = fase < 30 ? fase : 60 - fase; // 0..30
    for(int i = 0; i < N; ++i)
    {
        float k = (i % 8) / 7.0f;      // 3 dientes
        float ya = y1 + i * h, yb = ya + h;
        float fin = x2 + k * diente, ini = x1 - k * diente * 0.5f;
        float luz = 1.0f - (float)i / N; // arriba claro, abajo oscuro
        Caja(ini + h * 3, ya + h * 3, fin + h * 3, yb + h * 3, 0, 0, 0, 120); // sombra
        Caja(ini, ya, fin, yb,
             (uint8_t)(30 + 60 * luz), (uint8_t)(120 + 90 * luz + pulso), (uint8_t)(35 + 50 * luz), 255);
    }
    Caja(x1, y1, x2, y1 + h, 190, 255, 180, 255); // filo superior

    // destello que recorre la barra
    float bx = x1 + (tiempo % 110) / 110.0f * (x2 - x1) * 1.5f;
    for(int i = 0; i < N; ++i)
    {
        float ax = bx - i * h * 0.6f, ancho = h * 5;
        if(ax > x1 && ax + ancho < x2) Caja(ax, y1 + i * h, ax + ancho, y1 + (i + 1) * h, 220, 255, 210, 70);
    }
}

// Efecto VHS animado sobre todo el menu
static void VHS()
{
    float W = (float)pantalla->ancho, H = (float)pantalla->alto;
    float fin = H * 0.70f, p = H / 270.0f;

    // grano
    for(int i = 0; i < 260; ++i)
    {
        unsigned a = Azar(i * 7919u + (tiempo / 2) * 104729u), b = Azar(a);
        float x = (float)(a % (unsigned)W), y = (float)(b % (unsigned)fin);
        uint8_t v = (b & 1) ? 190 : 0;
        Caja(x, y, x + p * 1.5f, y + p, v, v, v, 70);
    }

    // banda de seguimiento que baja
    float by = (tiempo % 240) / 240.0f * (fin - p * 14);
    Caja(0, by, W, by + p * 14, 200, 255, 210, 16);
    Caja(0, by + p * 5, W, by + p * 6, 255, 255, 255, 30);

    // cortes de imagen ocasionales
    if(tiempo % 90 < 7)
        for(int i = 0; i < 5; ++i)
        {
            unsigned a = Azar(tiempo * 31u + i);
            float y = (float)(a % (unsigned)(fin - p * 3));
            float x = (float)(Azar(a) % (unsigned)(W * 0.6f));
            Caja(x, y, x + W * 0.4f, y + p, 210, 255, 220, 70);
            Caja(x + p * 8, y + p, x + W * 0.3f, y + p * 2, 255, 40, 90, 55);
        }
}

static void DibujarOpciones()
{
    float H = (float)pantalla->alto;
    float x = H * 0.14f, c = H / 340.0f, paso = H * 0.076f;

    TEXTO(T0, x, H * 0.015f, H / 180.0f, 232, 240, 232);

    float y = H * 0.205f, p = H / 135.0f;
    float yb = y + paso * elegida;
    Barra(x - p * 2, yb + c * 3, x + c * 124, yb + c * 27);
    const Pix* textos[6] = { T1, T2, T3, T4, T5, T6 };
    int largos[6];
    largos[0] = sizeof(T1) / sizeof(Pix); largos[1] = sizeof(T2) / sizeof(Pix);
    largos[2] = sizeof(T3) / sizeof(Pix); largos[3] = sizeof(T4) / sizeof(Pix);
    largos[4] = sizeof(T5) / sizeof(Pix); largos[5] = sizeof(T6) / sizeof(Pix);
    for(int i = 0; i < 6; ++i)
    {
        float ty = y + paso * i;
        if(i == elegida)
        {
            Texto(textos[i], largos[i], x + c, ty + c, c, 3, 8, 3); // sombra
            Texto(textos[i], largos[i], x, ty, c, 255, 255, 255);
        }
        else Texto(textos[i], largos[i], x, ty, c, 210, 225, 210);
    }
}

// Que opcion hay bajo el dedo (-1 si ninguna)
static int OpcionEn(int tx, int ty)
{
    float H = (float)pantalla->alto;
    float x = H * 0.14f, c = H / 340.0f, paso = H * 0.076f, y = H * 0.205f;
    if(tx < x - H * 0.03f || tx > x + c * 140) return -1;
    float rel = ty - (y + c * 3);
    if(rel < 0) return -1;
    int i = (int)(rel / paso);
    return i < 6 ? i : -1;
}

static bool EsMenuPrincipal(void* self)
{
    return *(uintptr_t*)self == vtablaMenu + 16;
}

DECL_HOOKv(FlowRender, void* self, int flags)
{
    FlowRender(self, flags); // primero el menu original
    if(!EsMenuPrincipal(self)) return;

    ultimoDibujo = Milis();
    DibujarFondo();
    ++tiempo;
    DibujarOpciones();
    VHS();
}

// Las acciones se ejecutan aqui, en el hilo del juego
DECL_HOOKv(MenuUpdate, void* self, float dt)
{
    MenuUpdate(self, dt);

    if(sonar) { sonar = false; Sonido(motorAudio, 4, 0.0f, 1.0f); } // 4 = resaltar

    int accion = pendiente;
    if(accion < 0) return;
    pendiente = -1;
    Sonido(motorAudio, 1, 0.0f, 1.0f); // 1 = seleccionar

    switch(accion)
    {
        case 0: OnResume(self); break;
        case 1: OnStartGame(self); break;
        case 2: OnBriefs(self); break;
        case 3: OnStats(self); break;
        case 4: OnSettings(self); break;
        case 5: OnExit(self); break;
    }
}

static void Elegir(int i)
{
    if(i < 0 || i > 5 || i == elegida) return;
    elegida = i;
    sonar = true;
}

// tipo: 1 = soltar, 2 = tocar, 3 = mover
DECL_HOOKv(Toque, int tipo, int id, int x, int y)
{
    if(tipo == 2 && Milis() - ultimoDibujo < 200 && y < pantalla->alto * 0.70f)
    {
        dedo = id;
        arrastrando = false;
        inicioY = ultimoY = y;
        tocando = OpcionEn(x, y);
        if(tocando >= 0) Elegir(tocando);
        return; // la zona tapada ya no llega al menu original
    }
    if(id == dedo)
    {
        int paso = (int)(pantalla->alto * 0.076f);
        if(tipo == 3)
        {
            if(y - inicioY > paso / 2 || inicioY - y > paso / 2) arrastrando = true;
            // deslizar: un boton por cada tramo recorrido
            while(y - ultimoY >= paso) { Elegir(elegida + 1); ultimoY = ultimoY + paso; }
            while(ultimoY - y >= paso) { Elegir(elegida - 1); ultimoY = ultimoY - paso; }
        }
        else if(tipo == 1)
        {
            // solo un toque corto activa el boton; deslizar no
            if(!arrastrando && tocando >= 0 && OpcionEn(x, y) == tocando) pendiente = tocando;
            dedo = -1;
            tocando = -1;
        }
        return;
    }
    Toque(tipo, id, x, y);
}

extern "C" void OnModLoad()
{
    logger->SetTag("GroveMenu");

    void* juego = aml->GetLibHandle("libGTASA.so");
    if(!juego) { logger->Error("No se encontro libGTASA.so"); return; }

    DrawRect = (void (*)(const CRect&, const CRGBA&))aml->GetSym(juego, "_ZN9CSprite2d8DrawRectERK5CRectRK5CRGBA");
    pantalla = (RsGlobalInicio*)aml->GetSym(juego, "RsGlobal");
    uintptr_t render = aml->GetSym(juego, "_ZN10FlowScreen6RenderEi");
    if(!DrawRect || !render || !pantalla) { logger->Error("Faltan funciones"); return; }

    motorAudio = (void*)aml->GetSym(juego, "AudioEngine");
    Sonido = (void (*)(void*, int, float, float))aml->GetSym(juego, "_ZN12CAudioEngine24ReportFrontendAudioEventEiff");
    OnStartGame = (void (*)(void*))aml->GetSym(juego, "_ZN14MainMenuScreen11OnStartGameEv");
    OnBriefs = (void (*)(void*))aml->GetSym(juego, "_ZN10FlowScreen8OnBriefsEv");
    OnStats = (void (*)(void*))aml->GetSym(juego, "_ZN10FlowScreen7OnStatsEv");
    if(!motorAudio || !Sonido || !OnStartGame || !OnBriefs || !OnStats)
    { logger->Error("Faltan funciones nuevas"); return; }
    OnResume = (void (*)(void*))aml->GetSym(juego, "_ZN14MainMenuScreen8OnResumeEv");
    OnSettings = (void (*)(void*))aml->GetSym(juego, "_ZN14MainMenuScreen10OnSettingsEv");
    OnExit = (void (*)(void*))aml->GetSym(juego, "_ZN14MainMenuScreen6OnExitEv");
    vtablaMenu = aml->GetSym(juego, "_ZTV14MainMenuScreen");
    uintptr_t update = aml->GetSym(juego, "_ZN14MainMenuScreen6UpdateEf");
    uintptr_t toque = aml->GetSym(juego, "_Z14AND_TouchEventiiii");
    if(!OnResume || !OnSettings || !OnExit || !vtablaMenu || !update || !toque)
    { logger->Error("Faltan funciones del tacto"); return; }

    HOOK(FlowRender, render);
    HOOK(MenuUpdate, update);
    HOOK(Toque, toque);
    logger->Info("Menu Grove 0.6 cargado");
}
