// Menu Omi Was v1.4 (GTA SA 2.10 arm64)
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <dlfcn.h>
#include <pthread.h>
#include <unistd.h>
#include <SLES/OpenSLES.h>

MYMOD(com.grove.menuprueba, OmiWasMenu, 1.4, OmiWas)

struct CRect { float left, top, right, bottom; };
struct CRGBA { uint8_t r, g, b, a; };
struct RsGlobalInicio { const char* nombre; int ancho; int alto; };
struct RwImagen { int flags, ancho, alto, prof, stride; uint8_t* pixeles; void* paleta; };
struct Sprite { void* textura; int x, y, w, h; };

static RsGlobalInicio* pantalla;
static void (*Dibujar)(void* sprite, const CRect&, const CRGBA&);
static RwImagen* (*CrearImagen)(int, int, int);
static RwImagen* (*ReservarPixeles)(RwImagen*);
static int (*FormatoRaster)(RwImagen*, int, int*, int*, int*, int*);
static void* (*CrearRaster)(int, int, int, int);
static void* (*CopiarARaster)(void*, RwImagen*);
static void* (*CrearTextura)(void*);
static int (*BorrarImagen)(RwImagen*);
static void (*OnResume)(void*);
static void (*OnStartGame)(void*);
static void (*OnSettings)(void*);
static void (*OnExit)(void*);
static void (*Sonido)(void*, int, float, float);
static void* motorAudio;
static uintptr_t vtablaMenu;

// 0 fondo, 1 titulo, 2 recorte, 3 Resume, 4 Start, 5 Options, 6 Quit, 7 flecha, 8 firma
static Sprite s[15]; // 9 fondo de ajustes, 10-14 iconos
static int estado = 0; // 0 sin cargar, 1 listo, -1 fallo

static const int FILAS[4] = { 390, 497, 598, 702 };
static volatile int elegida = 0, tocando = -1, dedo = -1, pendiente = -1;
static volatile bool arrastrando = false, sonar = false;
static volatile int inicioY = 0, ultimoY = 0;
static volatile long ultimoDibujo = 0;
static volatile long ultimoMenu = 0; // cualquier pantalla del menu (para la musica)
static float posicion = 0; // posicion animada de la seleccion
static long antes = 0;

static long Milis()
{
    timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

// ---- Musica del menu (OpenSL ES, incluido en Android) ----
static SLPlayItf reproductor = nullptr;

static bool CrearMusica()
{
    const char* rutas[] = {
        "/storage/emulated/0/Android_unprotected/data/com.rockstargames.gtasa/files/menu_musica.m4a",
        "/storage/emulated/0/Android/data/com.rockstargames.gtasa/files/menu_musica.m4a" };
    const char* ruta = access(rutas[0], R_OK) == 0 ? rutas[0] : rutas[1];
    if(access(ruta, R_OK) != 0) { logger->Error("No encuentro files/menu_musica.m4a"); return false; }
    static char uri[256];
    snprintf(uri, sizeof(uri), "file://%s", ruta);

    void* lib = dlopen("libOpenSLES.so", RTLD_NOW);
    if(!lib) return false;
    typedef SLresult (*Crear)(SLObjectItf*, SLuint32, const SLEngineOption*, SLuint32, const SLInterfaceID*, const SLboolean*);
    Crear crear = (Crear)dlsym(lib, "slCreateEngine");
    SLInterfaceID* idMotor = (SLInterfaceID*)dlsym(lib, "SL_IID_ENGINE");
    SLInterfaceID* idPlay = (SLInterfaceID*)dlsym(lib, "SL_IID_PLAY");
    SLInterfaceID* idSeek = (SLInterfaceID*)dlsym(lib, "SL_IID_SEEK");
    if(!crear || !idMotor || !idPlay || !idSeek) return false;

    SLObjectItf motor, mezcla, jugador;
    SLEngineItf m;
    if(crear(&motor, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return false;
    if((*motor)->Realize(motor, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return false;
    (*motor)->GetInterface(motor, *idMotor, &m);
    if((*m)->CreateOutputMix(m, &mezcla, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return false;
    (*mezcla)->Realize(mezcla, SL_BOOLEAN_FALSE);

    SLDataLocator_URI origen = { SL_DATALOCATOR_URI, (SLchar*)uri };
    SLDataFormat_MIME formato = { SL_DATAFORMAT_MIME, nullptr, SL_CONTAINERTYPE_UNSPECIFIED };
    SLDataSource fuente = { &origen, &formato };
    SLDataLocator_OutputMix salida = { SL_DATALOCATOR_OUTPUTMIX, mezcla };
    SLDataSink destino = { &salida, nullptr };
    const SLInterfaceID ids[] = { *idSeek };
    const SLboolean req[] = { SL_BOOLEAN_TRUE };
    if((*m)->CreateAudioPlayer(m, &jugador, &fuente, &destino, 1, ids, req) != SL_RESULT_SUCCESS) return false;
    if((*jugador)->Realize(jugador, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return false;
    SLSeekItf bucle;
    (*jugador)->GetInterface(jugador, *idSeek, &bucle);
    (*bucle)->SetLoop(bucle, SL_BOOLEAN_TRUE, 0, SL_TIME_UNKNOWN);
    (*jugador)->GetInterface(jugador, *idPlay, &reproductor);
    return true;
}

// Suena mientras el menu se dibuja y se pausa al salir
static void* Vigilante(void*)
{
    bool sonando = false, listo = false, fallo = false;
    for(;;)
    {
        usleep(150000);
        bool enMenu = ultimoMenu != 0 && Milis() - ultimoMenu < 500;
        if(enMenu && !listo && !fallo) { listo = CrearMusica(); fallo = !listo; }
        if(!listo || enMenu == sonando) continue;
        sonando = enMenu;
        (*reproductor)->SetPlayState(reproductor, sonando ? SL_PLAYSTATE_PLAYING : SL_PLAYSTATE_PAUSED);
    }
    return nullptr;
}

static bool Cargar()
{
    const char* rutas[] = {
        "/storage/emulated/0/Android_unprotected/data/com.rockstargames.gtasa/files/westside.dat",
        "/storage/emulated/0/Android/data/com.rockstargames.gtasa/files/westside.dat" };
    FILE* f = fopen(rutas[0], "rb");
    if(!f) f = fopen(rutas[1], "rb");
    if(!f) { logger->Error("No encuentro files/westside.dat"); return false; }

    int n = 0;
    if(fread(&n, 4, 1, f) != 1 || n != 15) { fclose(f); return false; }
    for(int i = 0; i < n; ++i)
    {
        int c[6]; // x, y, w, h, anchoTextura, altoTextura
        if(fread(c, 4, 6, f) != 6) { fclose(f); return false; }
        RwImagen* im = CrearImagen(c[4], c[5], 32);
        if(!im || !ReservarPixeles(im)) { fclose(f); return false; }
        for(int fila = 0; fila < c[5]; ++fila)
            if(fread(im->pixeles + (c[5] - 1 - fila) * im->stride, 4, c[4], f) != (size_t)c[4]) { fclose(f); return false; }
        int w, h, d, formato;
        FormatoRaster(im, 4, &w, &h, &d, &formato);
        void* raster = CrearRaster(w, h, d, formato);
        if(!raster) { fclose(f); return false; }
        CopiarARaster(raster, im);
        BorrarImagen(im);
        s[i] = { CrearTextura(raster), c[0], c[1], c[2], c[3] };
    }
    fclose(f);
    return true;
}

// Coordenadas del dibujo (alto 1080) a la pantalla
static void Poner(int i, float dy, uint8_t gris, float dx = 0)
{
    float e = pantalla->alto / 1080.0f;
    CRect r = { (s[i].x + dx) * e, (s[i].y + dy) * e, (s[i].x + s[i].w + dx) * e, (s[i].y + s[i].h + dy) * e };
    if(i == 0 || i == 9) r = { 0, 0, (float)pantalla->ancho, (float)pantalla->alto };
    CRGBA color = { gris, gris, gris, 255 };
    Dibujar(&s[i].textura, r, color);
}

static float Interpolar(float p)
{
    int a = (int)p; if(a > 2) a = 2;
    return FILAS[a] + (FILAS[a + 1] - FILAS[a]) * (p - a);
}

static void DibujarMenu()
{
    long ahora = Milis();
    float dt = (ahora - antes) / 1000.0f;
    antes = ahora;
    float paso = dt * 14.0f; if(paso > 1.0f || paso < 0.0f) paso = 1.0f;
    posicion += (elegida - posicion) * paso; // movimiento suave

    float mover = Interpolar(posicion) - FILAS[0];
    Poner(0, 0, 255);
    Poner(1, 0, 255);
    Poner(2, mover, 255);
    for(int i = 0; i < 4; ++i)
    {
        float lejos = posicion - i; if(lejos < 0) lejos = -lejos;
        if(lejos > 1) lejos = 1;
        Poner(3 + i, 0, (uint8_t)(255 * lejos)); // negro sobre el recorte
    }
    Poner(7, mover, 255);
    Poner(8, 0, 255);
}

// ---- Ajustes: iconos grandes en carrusel horizontal ----
static uintptr_t vtablaAjustes;
static void (*Opcion[5])(void*);
static void (*Volver)(void*);
static volatile int icono = 0, accionAjuste = -1, dedoAjuste = -1;
static volatile int inicioX = 0, inicioYA = 0;
static volatile float arrastre = 0; // en iconos
static volatile bool movido = false;
static volatile long ultimoAjustes = 0;
static float giro = 0;
static const float SEPARA = 800.0f;

static void DibujarAjustes()
{
    static long previo = 0;
    long ahora = Milis();
    float dt = (ahora - previo) / 1000.0f; previo = ahora;
    float paso = dt * 12.0f; if(paso > 1.0f || paso < 0.0f) paso = 1.0f;
    float meta = icono + arrastre;
    giro += (meta - giro) * paso; // movimiento suave

    float centro = pantalla->ancho / (pantalla->alto / 1080.0f) / 2.0f;
    Poner(9, 0, 255);
    for(int i = 0; i < 5; ++i)
    {
        float lejos = i - giro; if(lejos < 0) lejos = -lejos;
        if(lejos > 2.2f) continue;
        float gris = 255 - (lejos > 1 ? 1 : lejos) * 150;
        Poner(10 + i, 0, (uint8_t)gris, centro - 960 + (i - giro) * SEPARA);
    }
    Poner(7, -300, 255, -490); // flecha para volver
}

static void ToqueAjustes(int tipo, int id, int x, int y)
{
    float e = pantalla->alto / 1080.0f;
    if(tipo == 2)
    {
        dedoAjuste = id; inicioX = x; inicioYA = y; movido = false; arrastre = 0;
        return;
    }
    if(id != dedoAjuste) return;
    float d = (inicioX - x) / (e * SEPARA);
    if(d > 0.05f || d < -0.05f) movido = true;
    if(tipo == 3) { arrastre = d; return; }
    if(tipo != 1) return;

    dedoAjuste = -1;
    int nuevo = icono;
    if(movido)
    {
        if(d > 0.15f) nuevo += 1 + (int)(d - 0.15f);
        else if(d < -0.15f) nuevo -= 1 + (int)(-d - 0.15f);
    }
    else
    {
        float dx = x / e - pantalla->ancho / e / 2.0f;
        if(x / e < 260 && y / e < 220) accionAjuste = 5; // volver
        else if(dx > 360) ++nuevo;
        else if(dx < -360) --nuevo;
        else accionAjuste = icono;
    }
    if(nuevo < 0) nuevo = 0;
    if(nuevo > 4) nuevo = 4;
    arrastre = 0;
    if(nuevo != icono) { icono = nuevo; sonar = true; }
}

static int OpcionEn(int tx, int ty)
{
    float e = pantalla->alto / 1080.0f;
    float x = tx / e, y = ty / e;
    if(x > 700) return -1;
    for(int i = 0; i < 4; ++i)
        if(y > FILAS[i] - 52 && y <= FILAS[i] + 52) return i;
    return -1;
}

static void Elegir(int i)
{
    if(i < 0 || i > 3 || i == elegida) return;
    elegida = i;
    sonar = true;
}

DECL_HOOKv(FlowRender, void* self, int flags)
{
    FlowRender(self, flags);
    uintptr_t clase = *(uintptr_t*)self;
    if(clase != vtablaMenu + 16 && clase != vtablaAjustes + 16) return;
    if(estado == 0) estado = Cargar() ? 1 : -1;
    if(estado != 1) return; // si falla, queda el menu original
    if(clase == vtablaAjustes + 16)
    {
        ultimoAjustes = ultimoMenu = Milis();
        ultimoDibujo = 0;
        DibujarAjustes();
        return;
    }
    ultimoDibujo = ultimoMenu = Milis();
    ultimoAjustes = 0;
    DibujarMenu();
}

// ---- Otras pantallas del menu (ajustes, partidas...) ----
static int nivel = 0;

// Pone nuestro fondo y mantiene la musica si venimos del menu
static void AntesDeOtraPantalla()
{
    if(nivel++ > 0) return;
    if(estado == 1 && ultimoMenu != 0 && Milis() - ultimoMenu < 500)
    {
        ultimoMenu = Milis();
        Poner(9, 0, 255);
        ultimoDibujo = ultimoAjustes = 0; // los toques vuelven al juego
    }
}

DECL_HOOKv(PantallaBase, void* self, int flags)
{
    AntesDeOtraPantalla();
    PantallaBase(self, flags);
    --nivel;
}
DECL_HOOKv(PantallaSeleccion, void* self, int flags)
{
    AntesDeOtraPantalla();
    PantallaSeleccion(self, flags);
    --nivel;
}
DECL_HOOKv(PantallaAudio, void* self, int flags)
{
    AntesDeOtraPantalla();
    PantallaAudio(self, flags);
    --nivel;
}
DECL_HOOKv(PantallaGuardados, void* self, int flags)
{
    AntesDeOtraPantalla();
    PantallaGuardados(self, flags);
    --nivel;
}
DECL_HOOKv(PantallaEstadisticas, void* self, int flags)
{
    AntesDeOtraPantalla();
    PantallaEstadisticas(self, flags);
    --nivel;
}
DECL_HOOKv(PantallaMensajes, void* self, int flags)
{
    AntesDeOtraPantalla();
    PantallaMensajes(self, flags);
    --nivel;
}
DECL_HOOKv(PantallaSiNo, void* self, int flags)
{
    AntesDeOtraPantalla();
    PantallaSiNo(self, flags);
    --nivel;
}

// Acciones de ajustes, en el hilo del juego
DECL_HOOKv(FlujoUpdate, void* self, float dt)
{
    FlujoUpdate(self, dt);
    if(*(uintptr_t*)self != vtablaAjustes + 16) return;
    if(sonar) { sonar = false; Sonido(motorAudio, 4, 0.0f, 1.0f); }
    int a = accionAjuste;
    if(a < 0) return;
    accionAjuste = -1;
    Sonido(motorAudio, a == 5 ? 2 : 1, 0.0f, 1.0f);
    if(a == 5) Volver(self);
    else Opcion[a](self);
}

DECL_HOOKv(MenuUpdate, void* self, float dt)
{
    MenuUpdate(self, dt);
    if(sonar) { sonar = false; Sonido(motorAudio, 4, 0.0f, 1.0f); }
    int accion = pendiente;
    if(accion < 0) return;
    pendiente = -1;
    Sonido(motorAudio, 1, 0.0f, 1.0f);
    switch(accion)
    {
        case 0: OnResume(self); break;
        case 1: OnStartGame(self); break;
        case 2: OnSettings(self); break;
        case 3: OnExit(self); break;
    }
}

// tipo: 1 = soltar, 2 = tocar, 3 = mover
DECL_HOOKv(Toque, int tipo, int id, int x, int y)
{
    if((tipo == 2 && Milis() - ultimoAjustes < 200) || (tipo != 2 && id == dedoAjuste))
    {
        ToqueAjustes(tipo, id, x, y);
        return;
    }
    if(tipo == 2 && Milis() - ultimoDibujo < 200)
    {
        dedo = id; arrastrando = false; inicioY = ultimoY = y;
        tocando = OpcionEn(x, y);
        if(tocando >= 0) Elegir(tocando);
        return;
    }
    if(id == dedo)
    {
        int paso = pantalla->alto / 10;
        if(tipo == 3)
        {
            if(y - inicioY > paso / 2 || inicioY - y > paso / 2) arrastrando = true;
            while(y - ultimoY >= paso) { Elegir(elegida + 1); ultimoY = ultimoY + paso; }
            while(ultimoY - y >= paso) { Elegir(elegida - 1); ultimoY = ultimoY - paso; }
        }
        else if(tipo == 1)
        {
            if(!arrastrando && tocando >= 0 && OpcionEn(x, y) == tocando) pendiente = tocando;
            dedo = -1; tocando = -1;
        }
        return;
    }
    Toque(tipo, id, x, y);
}

#define BUSCAR(var, nombre) var = (decltype(+(var)))aml->GetSym(juego, nombre); \
    if(!var) { logger->Error("Falta " nombre); return; }

extern "C" void OnModLoad()
{
    logger->SetTag("OmiWasMenu");
    void* juego = aml->GetLibHandle("libGTASA.so");
    if(!juego) return;

    BUSCAR(pantalla, "RsGlobal")
    BUSCAR(Dibujar, "_ZN9CSprite2d4DrawERK5CRectRK5CRGBA")
    BUSCAR(CrearImagen, "_Z13RwImageCreateiii")
    BUSCAR(ReservarPixeles, "_Z21RwImageAllocatePixelsP7RwImage")
    BUSCAR(FormatoRaster, "_Z23RwImageFindRasterFormatP7RwImageiPiS1_S1_S1_")
    BUSCAR(CrearRaster, "_Z14RwRasterCreateiiii")
    BUSCAR(CopiarARaster, "_Z20RwRasterSetFromImageP8RwRasterP7RwImage")
    BUSCAR(CrearTextura, "_Z15RwTextureCreateP8RwRaster")
    BUSCAR(BorrarImagen, "_Z14RwImageDestroyP7RwImage")
    BUSCAR(OnResume, "_ZN14MainMenuScreen8OnResumeEv")
    BUSCAR(OnStartGame, "_ZN14MainMenuScreen11OnStartGameEv")
    BUSCAR(OnSettings, "_ZN14MainMenuScreen10OnSettingsEv")
    BUSCAR(OnExit, "_ZN14MainMenuScreen6OnExitEv")
    BUSCAR(Sonido, "_ZN12CAudioEngine24ReportFrontendAudioEventEiff")
    BUSCAR(motorAudio, "AudioEngine")
    BUSCAR(vtablaMenu, "_ZTV14MainMenuScreen")

    BUSCAR(vtablaAjustes, "_ZTV14SettingsScreen")
    BUSCAR(Opcion[0], "_ZN14SettingsScreen16OnAdjustControlsEv")
    BUSCAR(Opcion[1], "_ZN14SettingsScreen13OnGameOptionsEv")
    BUSCAR(Opcion[2], "_ZN14SettingsScreen16OnDisplayOptionsEv")
    BUSCAR(Opcion[3], "_ZN14SettingsScreen14OnSoundOptionsEv")
    BUSCAR(Opcion[4], "_ZN14SettingsScreen17OnLanguageOptionsEv")
    BUSCAR(Volver, "_ZN14SettingsScreen6OnBackEv")

    uintptr_t flujo = aml->GetSym(juego, "_ZN10FlowScreen6UpdateEf");
    uintptr_t render = aml->GetSym(juego, "_ZN10FlowScreen6RenderEi");
    uintptr_t update = aml->GetSym(juego, "_ZN14MainMenuScreen6UpdateEf");
    uintptr_t toque = aml->GetSym(juego, "_Z14AND_TouchEventiiii");
    if(!render || !update || !toque || !flujo) return;
    HOOK(FlujoUpdate, flujo);
    HOOK(FlowRender, render);
    HOOK(MenuUpdate, update);
    HOOK(Toque, toque);
    { uintptr_t f = aml->GetSym(juego, "_ZN10MenuScreen6RenderEi"); if(f) { HOOK(PantallaBase, f); } }
    { uintptr_t f = aml->GetSym(juego, "_ZN12SelectScreen6RenderEi"); if(f) { HOOK(PantallaSeleccion, f); } }
    { uintptr_t f = aml->GetSym(juego, "_ZN11AudioScreen6RenderEi"); if(f) { HOOK(PantallaAudio, f); } }
    { uintptr_t f = aml->GetSym(juego, "_ZN16SaveSelectScreen6RenderEi"); if(f) { HOOK(PantallaGuardados, f); } }
    { uintptr_t f = aml->GetSym(juego, "_ZN11StatsScreen6RenderEi"); if(f) { HOOK(PantallaEstadisticas, f); } }
    { uintptr_t f = aml->GetSym(juego, "_ZN11BriefScreen6RenderEi"); if(f) { HOOK(PantallaMensajes, f); } }
    { uintptr_t f = aml->GetSym(juego, "_ZN11YesNoScreen6RenderEi"); if(f) { HOOK(PantallaSiNo, f); } }
    pthread_t hilo;
    pthread_create(&hilo, nullptr, Vigilante, nullptr);
    logger->Info("Menu Omi Was 1.4 cargado");
}
