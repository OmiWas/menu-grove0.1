// Plugin de prueba: fondo, vineta y marcos en el menu (v0.2) (GTA SA 2.10 arm64)
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <stdint.h>

MYMOD(com.grove.menuprueba, GroveMenuPrueba, 0.2, Grove)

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

DECL_HOOKv(FlowRender, void* self, int flags)
{
    FlowRender(self, flags); // primero el menu original

    DibujarFondo();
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

    HOOK(FlowRender, render);
    logger->Info("Menu Grove 0.2 cargado");
}
