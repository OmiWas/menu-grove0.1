// Plugin de prueba: recuadro verde en el menu (GTA SA 2.10 arm64)
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <stdint.h>

MYMOD(com.grove.menuprueba, GroveMenuPrueba, 0.1, Grove)

struct CRect { float left, top, right, bottom; };
struct CRGBA { uint8_t r, g, b, a; };

static void (*DrawRect)(const CRect&, const CRGBA&) = nullptr;

DECL_HOOKv(FlowRender, void* self, int flags)
{
    FlowRender(self, flags); // primero el menu original

    CRect caja = { 40.0f, 40.0f, 340.0f, 140.0f };
    CRGBA verde = { 74, 190, 70, 255 };
    DrawRect(caja, verde);
}

extern "C" void OnModLoad()
{
    logger->SetTag("GroveMenu");

    void* juego = aml->GetLibHandle("libGTASA.so");
    if(!juego) { logger->Error("No se encontro libGTASA.so"); return; }

    DrawRect = (void (*)(const CRect&, const CRGBA&))aml->GetSym(juego, "_ZN9CSprite2d8DrawRectERK5CRectRK5CRGBA");
    uintptr_t render = aml->GetSym(juego, "_ZN10FlowScreen6RenderEi");
    if(!DrawRect || !render) { logger->Error("Faltan funciones"); return; }

    HOOK(FlowRender, render);
    logger->Info("Plugin de prueba cargado");
}
