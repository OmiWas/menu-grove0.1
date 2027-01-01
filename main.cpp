// Menu Omi Was v1.18 (GTA SA 2.10 arm64)
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <unistd.h>
#include <SLES/OpenSLES.h>
#include <GLES2/gl2.h>

MYMOD(com.grove.menuprueba, OmiWasMenu, 1.18, OmiWas)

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
static void (*DrawRect)(const CRect&, const CRGBA&);
static void (*OnStartGame)(void*);
static void (*OnSettings)(void*);
static void (*OnExit)(void*);
static void (*Sonido)(void*, int, float, float);
static void* motorAudio;
static uintptr_t vtablaMenu;

// 0 fondo, 1 titulo, 2 recorte, 3 Resume, 4 Start, 5 Options, 6 Quit, 7 flecha, 8 firma
static Sprite s[122]; // 118 marco, 119 palomita, 120 tache, 121 barra // 29 marco, 30 recorte Si/No, 31+ letras // 27 mapa, 28 velo
static volatile bool enPartida = false;
static volatile int mapa = 0; // 0 no, 1 acercando, 2 mapa real
static long mapaInicio = 0, transInicio = 0;
// el segundo toque que abre el mapa lo hace el plugin
static void (*EventoToque)(int, int, int, int) = nullptr;
static volatile int toqueX = 0, toqueY = 0, toqueId = 0, cuadrosMapa = 0;
static uintptr_t dirToque = 0;
static volatile long ultimaLista = 0; // sin filtro aqui, para poder leer
static bool toquePuesto = false;
static void PonerToque(); // nuestro tacto va primero que el del Cheat Menu
static int pantallaAntes = -1; // 16-26: menu de partidas // 9 fondo de ajustes, 10-15 iconos (15 = back)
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
static volatile int intro = 0; // 0 pendiente, 1 en curso, 2 terminada
static long introInicio = 0;
static SLVolumeItf volumen = nullptr;
static volatile long salida = 0; // momento en que se toco Resume

// 1 = normal, 0 = silencio: 2 s quieto y 2 s desvaneciendo
static float Nivel()
{
    if(salida == 0) return 1.0f;
    float v = 1.0f - (Milis() - salida - 2000) / 2000.0f;
    return v > 1.0f ? 1.0f : (v < 0.0f ? 0.0f : v);
}

static bool CrearAudio(const char* archivo, bool repetir, SLPlayItf* play, SLVolumeItf* vol)
{
    static char uri[3][256]; static int usados = 0;
    char ruta[220];
    snprintf(ruta, sizeof(ruta), "/storage/emulated/0/Android_unprotected/data/com.rockstargames.gtasa/files/%s", archivo);
    if(access(ruta, R_OK) != 0)
        snprintf(ruta, sizeof(ruta), "/storage/emulated/0/Android/data/com.rockstargames.gtasa/files/%s", archivo);
    if(access(ruta, R_OK) != 0 || usados > 2) return false;
    char* dir = uri[usados++];
    snprintf(dir, 256, "file://%s", ruta);

    void* lib = dlopen("libOpenSLES.so", RTLD_NOW);
    if(!lib) return false;
    typedef SLresult (*Crear)(SLObjectItf*, SLuint32, const SLEngineOption*, SLuint32, const SLInterfaceID*, const SLboolean*);
    Crear crear = (Crear)dlsym(lib, "slCreateEngine");
    SLInterfaceID* idMotor = (SLInterfaceID*)dlsym(lib, "SL_IID_ENGINE");
    SLInterfaceID* idPlay = (SLInterfaceID*)dlsym(lib, "SL_IID_PLAY");
    SLInterfaceID* idSeek = (SLInterfaceID*)dlsym(lib, "SL_IID_SEEK");
    SLInterfaceID* idVol = (SLInterfaceID*)dlsym(lib, "SL_IID_VOLUME");
    if(!idVol) return false;
    if(!crear || !idMotor || !idPlay || !idSeek) return false;

    SLObjectItf motor, mezcla, jugador;
    SLEngineItf m;
    if(crear(&motor, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return false;
    if((*motor)->Realize(motor, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return false;
    (*motor)->GetInterface(motor, *idMotor, &m);
    if((*m)->CreateOutputMix(m, &mezcla, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return false;
    (*mezcla)->Realize(mezcla, SL_BOOLEAN_FALSE);

    SLDataLocator_URI origen = { SL_DATALOCATOR_URI, (SLchar*)dir };
    SLDataFormat_MIME formato = { SL_DATAFORMAT_MIME, nullptr, SL_CONTAINERTYPE_UNSPECIFIED };
    SLDataSource fuente = { &origen, &formato };
    SLDataLocator_OutputMix salida = { SL_DATALOCATOR_OUTPUTMIX, mezcla };
    SLDataSink destino = { &salida, nullptr };
    const SLInterfaceID ids[] = { *idSeek, *idVol };
    const SLboolean req[] = { SL_BOOLEAN_TRUE, SL_BOOLEAN_TRUE };
    if((*m)->CreateAudioPlayer(m, &jugador, &fuente, &destino, 2, ids, req) != SL_RESULT_SUCCESS) return false;
    if((*jugador)->Realize(jugador, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return false;
    SLSeekItf bucle;
    (*jugador)->GetInterface(jugador, *idSeek, &bucle);
    (*bucle)->SetLoop(bucle, repetir ? SL_BOOLEAN_TRUE : SL_BOOLEAN_FALSE, 0, SL_TIME_UNKNOWN);
    (*jugador)->GetInterface(jugador, *idPlay, play);
    (*jugador)->GetInterface(jugador, *idVol, vol);
    return true;
}

// Suena mientras el menu se dibuja y se pausa al salir
static void* Vigilante(void*)
{
    bool introSuena = false, fallo[2] = { false, false };
    SLPlayItf play[2] = { nullptr, nullptr };
    SLVolumeItf vol[2] = { nullptr, nullptr };
    SLPlayItf playIntro = nullptr; SLVolumeItf volIntro = nullptr;
    for(;;)
    {
        usleep(60000);
        if(intro == 1 && !introSuena)
        {
            introSuena = true;
            if(CrearAudio("intro_audio.m4a", false, &playIntro, &volIntro)) (*playIntro)->SetPlayState(playIntro, SL_PLAYSTATE_PLAYING);
        }
        if(intro == 2 && playIntro) { (*playIntro)->SetPlayState(playIntro, SL_PLAYSTATE_PAUSED); playIntro = nullptr; }
        bool enMenu = intro != 1 && ultimoMenu != 0 && Milis() - ultimoMenu < 500;
        int cual = enMenu ? (enPartida ? 1 : 0) : -1;
        if(cual >= 0 && !play[cual] && !fallo[cual])
            fallo[cual] = !CrearAudio(cual ? "pausa_musica.m4a" : "menu_musica.m4a", true, &play[cual], &vol[cual]);
        float nivel = Nivel() * 0.4f;
        for(int i = 0; i < 2; ++i)
        {
            if(!play[i]) continue;
            (*vol[i])->SetVolumeLevel(vol[i], nivel > 0.001f ? (SLmillibel)(2000.0f * log10f(nivel)) : SL_MILLIBEL_MIN);
            (*play[i])->SetPlayState(play[i], i == cual ? SL_PLAYSTATE_PLAYING : SL_PLAYSTATE_PAUSED);
        }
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
    if(fread(&n, 4, 1, f) != 1 || n != 122) { fclose(f); return false; }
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
    if(i == 0 || i == 9 || i == 118) r = { 0, 0, (float)pantalla->ancho, (float)pantalla->alto };
    CRGBA color = { gris, gris, gris, 255 };
    Dibujar(&s[i].textura, r, color);
}

static float Interpolar(float p)
{
    int a = (int)p; if(a > 2) a = 2;
    return FILAS[a] + (FILAS[a + 1] - FILAS[a]) * (p - a);
}

static const float ZOOM = 7000.0f;
static bool PosicionCJ(float* u, float* v);
static void DibujarMapa(float u, float v, float tam, float cx, float cy);

static void DibujarMenu()
{
    long ahora = Milis();
    float dt = (ahora - antes) / 1000.0f;
    antes = ahora;
    float paso = dt * 14.0f; if(paso > 1.0f || paso < 0.0f) paso = 1.0f;
    posicion += (elegida - posicion) * paso; // movimiento suave

    float mover = Interpolar(posicion) - FILAS[0];
    Poner(0, 0, 255);
    float u, v;
    if(enPartida && PosicionCJ(&u, &v))
    {
        DibujarMapa(u, v, ZOOM, 1850, 540);
        Poner(28, 0, 255);
    }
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
    for(int i = 0; i < 6; ++i)
    {
        float lejos = i - giro; if(lejos < 0) lejos = -lejos;
        if(lejos > 2.2f) continue;
        float gris = 255 - (lejos > 1 ? 1 : lejos) * 150;
        Poner(10 + i, 0, (uint8_t)gris, centro - 960 + (i - giro) * SEPARA);
    }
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
        if(dx > 360) ++nuevo;
        else if(dx < -360) --nuevo;
        else accionAjuste = icono;
    }
    if(nuevo < 0) nuevo = 0;
    if(nuevo > 5) nuevo = 5;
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

// ---- Filtro de cinta sobre TODA la pantalla ----
#define GL(f) static decltype(&f) p_##f = nullptr;
#define LISTA GL(glGetIntegerv) GL(glIsEnabled) GL(glEnable) GL(glDisable) GL(glCreateShader) GL(glShaderSource) \
    GL(glCompileShader) GL(glGetShaderiv) GL(glCreateProgram) GL(glAttachShader) GL(glBindAttribLocation) GL(glLinkProgram) \
    GL(glGetProgramiv) GL(glUseProgram) GL(glGetUniformLocation) GL(glUniform1f) GL(glUniform1i) GL(glGenTextures) \
    GL(glTexImage2D) GL(glPixelStorei) GL(glBindTexture) GL(glTexParameteri) GL(glActiveTexture) GL(glCopyTexImage2D) GL(glBindBuffer) GL(glBindFramebuffer) \
    GL(glVertexAttribPointer) GL(glEnableVertexAttribArray) GL(glDisableVertexAttribArray) GL(glGetVertexAttribiv) \
    GL(glGetVertexAttribPointerv) GL(glDrawArrays) GL(glViewport) GL(glColorMask) GL(glGetBooleanv)
LISTA
#undef GL
static void (*p_glBindVertexArray)(GLuint) = nullptr;

static bool CargarGL()
{
    void* lib = dlopen("libGLESv2.so", RTLD_NOW);
    if(!lib) return false;
    bool ok = true;
#define GL(f) p_##f = (decltype(&f))dlsym(lib, #f); if(!p_##f) ok = false;
    LISTA
#undef GL
    p_glBindVertexArray = (void (*)(GLuint))dlsym(lib, "glBindVertexArray");
    return ok;
}

static const char* VS =
    "attribute vec2 p; varying vec2 uv;"
    "void main(){ uv = p * 0.5 + 0.5; gl_Position = vec4(p, 0.0, 1.0); }";
static const char* FS =
    "precision mediump float; varying vec2 uv; uniform sampler2D tex; uniform float t; uniform float modo; uniform float ancho;"
    "float azar(vec2 c){ return fract(sin(dot(c, vec2(12.9898, 78.233))) * 43758.5453); }"
    "void main(){"
    " if(modo > 0.5){"
    "  vec2 k = vec2((uv.x - 0.5) * ancho + 0.5, 1.0 - uv.y);"
    "  gl_FragColor = (k.x < 0.0 || k.x > 1.0) ? vec4(0.0,0.0,0.0,1.0) : texture2D(tex, k); return; }"
    " vec2 c = uv; float fila = floor(c.y * 240.0); float q = floor(t * 18.0);"
    " c.x += (azar(vec2(fila, q)) - 0.5) * 0.0022;"             // temblor de cinta
    " float golpe = step(mod(t, 7.0), 0.22);"                    // interferencia cada 7 s
    " float tira = azar(vec2(floor(c.y * 45.0), q));"
    " c.x += golpe * (tira - 0.5) * 0.12;"
    " float d = 0.0035 + golpe * 0.008;"                          // colores separados
    " vec3 m = vec3(texture2D(tex, c + vec2(d, 0.0)).r, texture2D(tex, c).g, texture2D(tex, c - vec2(d, 0.0)).b);"
    " float gris = dot(m, vec3(0.3, 0.59, 0.11));"
    " vec3 col = mix(m, vec3(gris), 0.85);"
    " col = col * 0.93 + 0.035;"
    " col *= 0.92 + 0.08 * step(1.0, mod(gl_FragCoord.y, 4.0));"  // lineas
    " col += (azar(uv * 731.0 + q) - 0.5) * 0.10;"               // grano
    " col += golpe * step(0.72, tira) * azar(vec2(floor(uv.x * 260.0), fila)) * 0.45;"
    " vec2 v = uv - 0.5; col *= 1.0 - dot(v, v) * 0.55;"          // vineta suave
    " gl_FragColor = vec4(col, 1.0); }";

static GLuint Compilar(GLenum tipo, const char* codigo)
{
    GLuint sh = p_glCreateShader(tipo);
    p_glShaderSource(sh, 1, &codigo, nullptr);
    p_glCompileShader(sh);
    GLint ok = 0; p_glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    return ok ? sh : 0;
}

static void Filtro()
{
    static int listo = 0;
    static GLuint prog = 0, textura = 0;
    static GLint uTex, uT, uModo, uAncho;
    static FILE* video = nullptr;
    static int cab[4];
    static uint8_t* cuadroVideo = nullptr;
    int leer = -1;
    if(listo < 0) return;
    if(listo == 0)
    {
        listo = -1;
        if(!CargarGL()) return;
        GLuint v = Compilar(GL_VERTEX_SHADER, VS), f = Compilar(GL_FRAGMENT_SHADER, FS);
        if(!v || !f) { logger->Error("No compila el filtro"); return; }
        prog = p_glCreateProgram();
        p_glAttachShader(prog, v); p_glAttachShader(prog, f);
        p_glBindAttribLocation(prog, 0, "p");
        p_glLinkProgram(prog);
        GLint ok = 0; p_glGetProgramiv(prog, GL_LINK_STATUS, &ok);
        if(!ok) return;
        uTex = p_glGetUniformLocation(prog, "tex");
        uT = p_glGetUniformLocation(prog, "t");
        uModo = p_glGetUniformLocation(prog, "modo");
        uAncho = p_glGetUniformLocation(prog, "ancho");
        p_glGenTextures(1, &textura);
        listo = 1;
    }

    if(intro == 1)
    {
        if(!video)
        {
            video = fopen("/storage/emulated/0/Android_unprotected/data/com.rockstargames.gtasa/files/intro.dat", "rb");
            if(!video) video = fopen("/storage/emulated/0/Android/data/com.rockstargames.gtasa/files/intro.dat", "rb");
            if(!video || fread(cab, 4, 4, video) != 4) { intro = 2; return; }
            cuadroVideo = (uint8_t*)malloc(cab[0] * cab[1] * 2);
            introInicio = Milis();
        }
        leer = (int)((Milis() - introInicio) * cab[2] / 1000);
        if(leer >= cab[3] || fseek(video, 16 + (long)leer * cab[0] * cab[1] * 2, SEEK_SET) != 0 ||
           fread(cuadroVideo, 2, cab[0] * cab[1], video) != (size_t)(cab[0] * cab[1]))
        { intro = 2; fclose(video); video = nullptr; free(cuadroVideo); return; }
    }

    // guardar el estado del juego
    GLint progAntes, activa, texAntes, bufAntes, fbo, vista[4], vao = 0;
    GLboolean mascara[4];
    p_glGetIntegerv(GL_CURRENT_PROGRAM, &progAntes);
    p_glGetIntegerv(GL_ACTIVE_TEXTURE, &activa);
    p_glActiveTexture(GL_TEXTURE0);
    p_glGetIntegerv(GL_TEXTURE_BINDING_2D, &texAntes);
    if(p_glBindVertexArray) { p_glGetIntegerv(0x85B5, &vao); p_glBindVertexArray(0); }
    p_glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bufAntes);
    p_glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    p_glGetIntegerv(GL_VIEWPORT, vista);
    p_glGetBooleanv(GL_COLOR_WRITEMASK, mascara);
    GLint aOn, aTam, aTipo, aNorm, aPaso, aBuf; void* aPtr = nullptr;
    p_glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &aOn);
    p_glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_SIZE, &aTam);
    p_glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_TYPE, &aTipo);
    p_glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &aNorm);
    p_glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &aPaso);
    p_glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &aBuf);
    p_glGetVertexAttribPointerv(0, GL_VERTEX_ATTRIB_ARRAY_POINTER, &aPtr);
    const GLenum ajustes[] = { GL_BLEND, GL_DEPTH_TEST, GL_CULL_FACE, GL_SCISSOR_TEST, GL_STENCIL_TEST };
    GLboolean estaba[5];
    for(int i = 0; i < 5; ++i) { estaba[i] = p_glIsEnabled(ajustes[i]); p_glDisable(ajustes[i]); }

    // copiar la pantalla ya dibujada y pintarla con el filtro
    int W = pantalla->ancho, H = pantalla->alto;
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    p_glViewport(0, 0, W, H);
    p_glColorMask(1, 1, 1, 1);
    p_glBindTexture(GL_TEXTURE_2D, textura);
    if(leer >= 0)
    {
        p_glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
        p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, cab[0], cab[1], 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, cuadroVideo);
        p_glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    }
    else p_glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, W, H, 0);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    static const float cuadro[] = { -1,-1, 1,-1, -1,1, 1,1 };
    p_glUseProgram(prog);
    p_glUniform1i(uTex, 0);
    p_glUniform1f(uModo, leer >= 0 ? 1.0f : 0.0f);
    p_glUniform1f(uAncho, ((float)W / H) / (16.0f / 9.0f));
    p_glUniform1f(uT, salida != 0 ? 1.0f : (Milis() % 70000) / 1000.0f);
    p_glBindBuffer(GL_ARRAY_BUFFER, 0);
    p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, cuadro);
    p_glEnableVertexAttribArray(0);
    p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    // devolver todo como estaba
    p_glBindBuffer(GL_ARRAY_BUFFER, aBuf);
    p_glVertexAttribPointer(0, aTam, aTipo, aNorm, aPaso, aPtr);
    if(!aOn) p_glDisableVertexAttribArray(0);
    p_glBindBuffer(GL_ARRAY_BUFFER, bufAntes);
    if(p_glBindVertexArray) p_glBindVertexArray(vao);
    p_glBindTexture(GL_TEXTURE_2D, texAntes);
    p_glActiveTexture(activa);
    p_glUseProgram(progAntes);
    p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    p_glViewport(vista[0], vista[1], vista[2], vista[3]);
    p_glColorMask(mascara[0], mascara[1], mascara[2], mascara[3]);
    for(int i = 0; i < 5; ++i) if(estaba[i]) p_glEnable(ajustes[i]);
}

// Se llama justo antes de mostrar cada cuadro
static unsigned int (*Mostrar)(void*, void*);
static unsigned int HookOf_Mostrar(void* display, void* superficie)
{
    if(intro == 1 || (mapa != 2 && Milis() - ultimaLista > 250 && ultimoMenu != 0 && Milis() - ultimoMenu < 250)) Filtro();
    return Mostrar(display, superficie);
}

// ---- Partidas: nueva, cargar y borrar ----
static uintptr_t vtablaPartidas, nombres;
static int* ranuras; // 0 = ocupada
static int (*CargarRanura)(int);
static void (*BorrarRanura)(int);
static void (*ActualizarRanuras)(bool);
static bool (*Jugando)(bool);
static void (*NuevaPartida)(void*);
static void (*CargarPartida)(void*);
static void (*Regresar)(void*);
static void (*Imprimir)(float, float, uint16_t*);
static void (*Escala)(float);
static void (*ColorLetra)(CRGBA);
static void (*Estilo)(uint8_t);
static void (*Alinear)(uint8_t);
static void (*Margen)(float);
static void (*VaciarLetras)();

enum { NADA, NUEVA, CARGAR, BORRAR, SALIR };
static volatile int modo = 0;      // 0 menu, 1 cargar, 2 borrar, 3 confirmar
static volatile int boton = 0, fila = -1, orden = NADA;
static volatile long ultimoPartidas = 0, aviso = 0;
static float cursor = 0;
static const int BOTON_Y[3] = { 133, 268, 465 };

static int FilaY(int ranura) { return ranura == 8 ? 260 : 345 + ranura * 66; }

static void PonerEn(int i, float x, float y, float tam, uint8_t gris)
{
    float e = pantalla->alto / 1080.0f;
    CRect r = { x * e, y * e, (x + s[i].w * tam) * e, (y + s[i].h * tam) * e };
    CRGBA color = { gris, gris, gris, 255 };
    Dibujar(&s[i].textura, r, color);
}

static void Sombra(uint8_t alfa)
{
    CRect todo = { 0, 0, (float)pantalla->ancho, (float)pantalla->alto };
    CRGBA negro = { 0, 0, 0, alfa };
    DrawRect(todo, negro);
}

// ---- Letra dibujada a mano ----
static const uint16_t LETRAS[] = { 71, 74, 72, 67, 70, 73, 66, 68, 65, 69, 209, 75, 79, 80, 76, 82, 78, 83, 81, 77, 84, 85, 90, 86, 87, 89, 50, 49, 48, 88, 52, 51, 53, 57, 54, 56, 55, 100, 102, 104, 105, 106, 98, 103, 99, 101, 97, 108, 107, 241, 112, 115, 111, 113, 110, 109, 114, 233, 237, 225, 116, 117, 118, 119, 120, 122, 121, 33, 243, 250, 63, 191, 161, 58, 59, 46, 44, 39, 34, 36, 41, 40, 37, 38, 47, 43, 45 };
static const int NUM_LETRAS = sizeof(LETRAS) / sizeof(uint16_t);

// El juego guarda los acentos con sus propios codigos
static uint16_t Normalizar(uint16_t c)
{
    switch(c)
    {
        case 0x80: case 0x81: case 0xC1: return 'A'; case 0x86: case 0x87: case 0xC9: return 'E';
        case 0x8A: case 0x8B: case 0xCD: return 'I'; case 0x8E: case 0x8F: case 0xD3: return 'O';
        case 0x92: case 0x93: case 0xDA: return 'U';
        case 0x98: return 0xE1; case 0x9E: return 0xE9; case 0xA2: return 0xED;
        case 0xA6: return 0xF3; case 0xAA: return 0xFA; case 0xAD: return 0xD1;
        case 0xAE: return 0xF1; case 0xAF: return 0xBF; case 0xB0: return 0xA1;
    }
    return c;
}

static int Indice(uint16_t c)
{
    c = Normalizar(c);
    for(int i = 0; i < NUM_LETRAS; ++i) if(LETRAS[i] == c) return i;
    return -1;
}

static float Ancho(const uint16_t* t, float tam)
{
    float w = 0;
    for(; *t; ++t)
    {
        int i = Indice(*t);
        w += i < 0 ? 34 * tam : (s[31 + i].x + 6) * tam;
    }
    return w;
}

// x, y en coordenadas del dibujo; y es la linea base
static void Texto(const uint16_t* t, float x, float y, float tam, uint8_t r, uint8_t g, uint8_t b)
{
    float e = pantalla->alto / 1080.0f;
    CRGBA color = { r, g, b, 255 };
    for(; *t; ++t)
    {
        int i = Indice(*t);
        if(i < 0) { x += 34 * tam; continue; }
        Sprite& l = s[31 + i];
        float arriba = y + l.y * tam;
        CRect caja = { x * e, arriba * e, (x + l.w * tam) * e, (arriba + l.h * tam) * e };
        Dibujar(&l.textura, caja, color);
        x += (l.x + 6) * tam;
    }
}

static void Centrado(const uint16_t* t, float x, float y, float tam, uint8_t r, uint8_t g, uint8_t b)
{
    Texto(t, x - Ancho(t, tam) / 2, y, tam, r, g, b);
}

#define T(x) ((const uint16_t*)u##x)
static volatile int sino = -1;        // lo que se toco: 0 si, 1 no
static volatile long sinoTiempo = 0;
static float cursorSino = 1;

static void DibujarPartidas()
{
    static long previo = 0;
    long ahora = Milis();
    float dt = (ahora - previo) / 1000.0f; previo = ahora;
    float paso = dt * 14.0f; if(paso > 1.0f || paso < 0.0f) paso = 1.0f;
    cursor += (boton - cursor) * paso;
    int a = cursor < 1 ? 0 : 1;
    float y = BOTON_Y[a] + (BOTON_Y[a + 1] - BOTON_Y[a]) * (cursor - a);
    float e = pantalla->alto / 1080.0f;

    Poner(16, 0, 255);
    if(modo != 0) Sombra(110);
    Poner(17, y - BOTON_Y[0], 255);
    for(int i = 0; i < 3; ++i)
    {
        float lejos = cursor - i; if(lejos < 0) lejos = -lejos;
        if(lejos > 1) lejos = 1;
        Poner(18 + i, 0, (uint8_t)(255 * lejos));
    }
    Poner(21, -130, 255, 30); // back mas arriba
    Poner(22, y - BOTON_Y[0], 255);
    // en partida, New Game pide un segundo toque
    if(aviso != 0 && ahora - aviso < 3000 && (ahora / 250) % 2) Poner(17, 0, 255);

    if(modo == 1 || modo == 2)
    {
        Poner(23, 0, 255);
        Texto(T("Auto Save:"), 975, 200, 0.45f, 255, 255, 255);
        for(int i = 0; i < 9; ++i)
        {
            float base = FilaY(i) + 14;
            if(ranuras[i] != 0) { Texto(T("Empty Slot"), 975, base, 0.4f, 165, 115, 95); continue; }
            uint16_t texto[64];
            const uint16_t* origen = (const uint16_t*)(nombres + i * 0x208);
            int n = 0; while(n < 63 && origen[n]) { texto[n] = origen[n]; ++n; }
            texto[n] = 0;
            float tam = 0.44f, ancho = Ancho(texto, tam);
            if(ancho > 780) tam *= 780 / ancho;
            if(i == fila) Texto(texto, 975, base, tam, 120, 220, 80);
            else Texto(texto, 975, base, tam, 255, 255, 255);
        }
    }
    if(modo == 3)
    {
        Sombra(150);
        float centro = pantalla->ancho / e / 2.0f;
        float dx = centro - 960;
        Poner(29, 0, 255, dx);
        Centrado(T("Are you sure you're"), centro, 420, 0.42f, 255, 255, 255);
        Centrado(T("going to delete it?"), centro, 495, 0.42f, 255, 255, 255);
        cursorSino += ((sino == 0 ? 0 : 1) - cursorSino) * paso; // el recorte se desliza
        Poner(30, 0, 255, dx + 420 * cursorSino);
        uint8_t gs = (uint8_t)(255 * cursorSino), gn = (uint8_t)(255 * (1 - cursorSino));
        // sobre el recorte el texto va en rojo (Yes) o negro (No)
        Centrado(T("Yes"), 750 + dx, 665, 0.5f, 215 + (uint8_t)(40 * cursorSino), gs < 40 ? 25 : gs, gs < 40 ? 25 : gs);
        Centrado(T("No"), 1170 + dx, 665, 0.5f, gn, gn, gn);
    }
}

static void ToquePartidas(int tipo, int x, int y)
{
    if(tipo != 1) return;
    float e = pantalla->alto / 1080.0f;
    float dx = x / e, dy = y / e;
    if(modo == 3)
    {
        float c = dx - (pantalla->ancho / e / 2.0f - 960);
        if(dy > 580 && dy < 720 && sino < 0)
        {
            if(c > 630 && c < 880) { sino = 0; sinoTiempo = Milis(); sonar = true; }
            else if(c > 1050 && c < 1300) { sino = 1; sinoTiempo = Milis(); sonar = true; }
        }
        return;
    }
    if(dx < 340 && dy > 800 && dy < 980)
    {
        if(modo != 0) { modo = 0; fila = -1; sonar = true; }
        else orden = SALIR;
        return;
    }
    if(dx < 580)
        for(int i = 0; i < 3; ++i)
            if(dy > BOTON_Y[i] - 65 && dy < BOTON_Y[i] + 65)
            {
                boton = i; fila = -1; sonar = true;
                if(i == 0) { modo = 0; orden = NUEVA; }
                else modo = i;
                return;
            }
    if((modo == 1 || modo == 2) && dx > 920 && dx < 1780)
        for(int i = 0; i < 9; ++i)
            if(dy > FilaY(i) - 33 && dy <= FilaY(i) + 33 && ranuras[i] == 0)
            {
                if(modo == 2) { fila = i; modo = 3; sino = -1; cursorSino = 1; }
                else if(fila == i) orden = CARGAR;
                else fila = i;
                sonar = true;
                return;
            }
}

// Se llama desde el hilo del juego
static void AccionPartidas(void* self)
{
    if(sonar) { sonar = false; Sonido(motorAudio, 4, 0.0f, 1.0f); }
    if(sino >= 0 && Milis() - sinoTiempo > 280) // espera a que llegue el recorte
    {
        if(sino == 0) orden = BORRAR;
        else { modo = 2; fila = -1; }
        sino = -1;
    }
    int o = orden;
    if(o == NADA) return;
    orden = NADA;
    Sonido(motorAudio, o == SALIR ? 2 : 1, 0.0f, 1.0f);
    if(o == SALIR) { Regresar(self); return; }
    if(o == NUEVA)
    {
        if(Jugando(false) && (aviso == 0 || Milis() - aviso > 3000)) { aviso = Milis(); return; }
        aviso = 0;
        NuevaPartida(nullptr);
        return;
    }
    if(fila < 0 || fila > 8 || ranuras[fila] != 0) return;
    if(o == CARGAR)
    {
        // el metodo del juego solo lee el numero de ranura en +0x10
        uint32_t falso[8] = { 0 };
        falso[4] = fila;
        CargarPartida(falso);
        return;
    }
    BorrarRanura(fila);
    ActualizarRanuras(false);
    fila = -1;
    modo = 2;
}

// ---- Mapa ----
struct Punto3 { float x, y, z; };
static Punto3 (*Coordenadas)(int);
static void* (*Jugador)(int);
static bool PosicionCJ(float* u, float* v)
{
    if(!Jugador(-1)) return false;
    Punto3 p = Coordenadas(-1);
    *u = (p.x + 3000.0f) / 6000.0f; *v = (3000.0f - p.y) / 6000.0f;
    if(*u < 0) *u = 0; if(*u > 1) *u = 1;
    if(*v < 0) *v = 0; if(*v > 1) *v = 1;
    return true;
}

static void DibujarMapa(float u, float v, float tam, float cx, float cy)
{
    PonerEn(27, cx - u * tam, cy - v * tam, tam / 2048.0f, 255);
    float e = pantalla->alto / 1080.0f, px = cx * e, py = cy * e, r = 11 * e;
    CRect borde = { px - r - 4 * e, py - r - 4 * e, px + r + 4 * e, py + r + 4 * e };
    CRect punto = { px - r, py - r, px + r, py + r };
    CRGBA negro = { 0, 0, 0, 255 }, verde = { 90, 220, 70, 255 };
    DrawRect(borde, negro);
    DrawRect(punto, verde);
}

static void Acercar()
{
    float u, v;
    if(!PosicionCJ(&u, &v)) { mapa = 2; return; }
    float t = (Milis() - mapaInicio) / 700.0f;
    if(t >= 1.0f) { mapa = 2; transInicio = Milis(); t = 1.0f; }
    float k = t * t * (3.0f - 2.0f * t);
    float centro = pantalla->ancho / (pantalla->alto / 1080.0f) / 2.0f;
    float tam = ZOOM + (1080.0f - ZOOM) * k;
    float cx = 1850.0f + (centro + (u - 0.5f) * 1080.0f - 1850.0f) * k;
    float cy = 540.0f + (v - 0.5f) * 1080.0f * k;
    Sombra(255);
    DibujarMapa(u, v, tam, cx, cy);
}

// Fundido corto al cambiar de menu
static void Transicion(int tipo)
{
    if(tipo != pantallaAntes) { pantallaAntes = tipo; transInicio = Milis(); }
    long t = Milis() - transInicio;
    if(t < 320) Sombra((uint8_t)(255 * (320 - t) / 320));
}

DECL_HOOKv(FlowRender, void* self, int flags)
{
    static long ultimoCuadro = 0;
    if(!toquePuesto) { toquePuesto = true; PonerToque(); }
    bool menuPrincipal = *(uintptr_t*)self == vtablaMenu + 16;
    if(Milis() - ultimoCuadro > 500) { mapa = 0; pantallaAntes = -1; }
    ultimoCuadro = Milis();
    if(mapa == 2 && menuPrincipal && estado == 1)
    {
        // se deja ver el mapa del propio juego, sin botones encima
        ultimoMenu = Milis(); ultimoDibujo = ultimoAjustes = ultimoPartidas = 0;
        ++cuadrosMapa;
        if(cuadrosMapa == 3) EventoToque(2, toqueId, toqueX, toqueY);
        if(cuadrosMapa == 6) EventoToque(1, toqueId, toqueX, toqueY);
        // tapa el menu vacio mientras el juego abre el mapa
        if(cuadrosMapa < 14) { Sombra(255); return; }
        Poner(21, -130, 255, 30); // back mas arriba
        Transicion(3);
        return;
    }
    FlowRender(self, flags);
    uintptr_t clase = *(uintptr_t*)self;
    if(clase != vtablaMenu + 16 && clase != vtablaAjustes + 16 && clase != vtablaPartidas + 16) return;
    if(estado == 0) estado = Cargar() ? 1 : -1;
    if(estado != 1) return; // si falla, queda el menu original
    if(clase == vtablaPartidas + 16)
    {
        if(Milis() - ultimoPartidas > 500) { modo = 0; boton = 0; fila = -1; orden = NADA; aviso = 0; cursor = 0; }
        ultimoPartidas = ultimoMenu = Milis();
        ultimoDibujo = ultimoAjustes = 0;
        DibujarPartidas();
        Transicion(2);
        return;
    }
    ultimoPartidas = 0;
    if(clase == vtablaAjustes + 16)
    {
        ultimoAjustes = ultimoMenu = Milis();
        ultimoDibujo = 0;
        DibujarAjustes();
        Transicion(1);
        return;
    }
    if(intro == 0) intro = 1; // la primera vez que sale el menu
    ultimoDibujo = ultimoMenu = Milis();
    ultimoAjustes = 0;
    enPartida = Jugando(false);
    DibujarMenu();
    Transicion(0);
    if(mapa == 1) Acercar();
    if(salida != 0)
    {
        CRect todo = { 0, 0, (float)pantalla->ancho, (float)pantalla->alto };
        CRGBA negro = { 0, 0, 0, (uint8_t)(255 * (1.0f - Nivel())) };
        DrawRect(todo, negro);
    }
}

// ---- Listas de ajustes con letra, barra y marco propios ----
static bool enLista = false;
static float antesBarra[16], ahoraBarra[16]; // renglones que tienen barra
static int cuantas = 0;
static uintptr_t vtablaAudio = 0, vtablaIdioma = 0;

static bool EsOriginal(void* self)
{
    uintptr_t clase = *(uintptr_t*)self;
    return clase == vtablaAudio + 16 || clase == vtablaIdioma + 16;
}

static bool EsPalabra(const uint16_t* t, const char* p)
{
    for(; *p; ++p, ++t) if((*t | 32) != (*p | 32)) return false;
    return *t == 0;
}

static void Figura(int i, float x, float y, float w, float h)
{
    CRect caja = { x, y, x + w, y + h };
    CRGBA blanco = { 255, 255, 255, 255 };
    Dibujar(&s[i].textura, caja, blanco);
}

// El juego usa una pantalla virtual de 480 de alto, con 640 centrados a lo ancho
static float EscalaVirtual() { return pantalla->alto / 480.0f; }
static float XReal(float x) { float S = EscalaVirtual(); return (x + (pantalla->ancho / S - 640.0f) / 2) * S; }

// La lista original va de 1062 a 1905 (en 2460 de ancho); se reparte de 330 a 2050
static const float REPARTO = (2050.0f - 330.0f) / (1905.0f - 1062.0f);
static float Ancha(float x) { float u = pantalla->ancho / 2460.0f; return 330 * u + (x - 1062 * u) * REPARTO; }
static float Original(float x) { float u = pantalla->ancho / 2460.0f; return 1062 * u + (x - 330 * u) / REPARTO; }
static float YReal(float y) { return y * EscalaVirtual(); }

// En el texto, a es la esquina y b es el TAMANO de la caja
DECL_HOOK(float, TextoJuego, void* self, uint16_t* texto, int alinear, int estilo, CRGBA* color, bool a1,
          float ax, float ay, float bx, float by, bool a2, int* lineas)
{
    if(!enLista || estado != 1 || !texto || ay > 430)
        return TextoJuego(self, texto, alinear, estilo, color, a1, ax, ay, bx, by, a2, lineas);
    float e = pantalla->alto / 1080.0f, S = EscalaVirtual();
    float izquierda = Ancha(XReal(ax)), derecha = Ancha(XReal(ax + bx)), medio = YReal(ay + by / 2);
    if(EsPalabra(texto, "on") || EsPalabra(texto, "off"))
    {
        float t = 20 * S;
        Figura(EsPalabra(texto, "on") ? 119 : 120, derecha - t, medio - t / 2, t, t);
        return 0;
    }
    uint8_t r = color ? color->r : 255, g = color ? color->g : 255, b = color ? color->b : 255;
    float tam = by > 30 ? 0.65f : 0.36f; // titulo o renglon
    float ancho = Ancho(texto, tam), hueco = bx * S * REPARTO / e;
    if(estilo == 1) // numero de una barra: se pone a su derecha
    {
        tam = 0.3f;
        Texto(texto, derecha / e + 30, medio / e + 50 * tam, tam, 255, 255, 255); // blanco para que se lea
        return 0;
    }
    if(alinear == 2) hueco = 700; // los valores pueden crecer hacia la izquierda
    else if(by <= 30)
    {
        bool conBarra = false;
        for(int i = 0; i < 16; ++i) if(ay > antesBarra[i] - 12 && ay < antesBarra[i] + 12) conBarra = true;
        hueco = conBarra ? 900 : 1300;
    }
    if(ancho > hueco) { tam *= hueco / ancho; ancho = hueco; }
    float x = izquierda / e;
    if(alinear == 2) x = derecha / e - ancho;
    Texto(texto, x, medio / e + 50 * tam, tam, r, g, b);
    return 0;
}

// En la barra, a y b son las dos esquinas
DECL_HOOK(float, BarraJuego, void* self, float ax, float ay, float bx, float by, float valor, bool a1, uint8_t a2, bool a3)
{
    if(!enLista || estado != 1) return BarraJuego(self, ax, ay, bx, by, valor, a1, a2, a3);
    if(cuantas < 16) ahoraBarra[cuantas++] = ay;
    float x1 = Ancha(XReal(ax)), x2 = Ancha(XReal(bx)), alto = YReal(by) - YReal(ay), medio = (YReal(ay) + YReal(by)) / 2;
    float v = valor < 0 ? 0 : (valor > 1 ? 1 : valor);
    CRGBA verde = { 74, 190, 70, 255 };
    for(int i = 0; i < 40 && i < v * 40; ++i)
    {
        float media = alto * (0.08f + 0.36f * i / 40.0f);
        CRect trozo = { x1 + (x2 - x1) * i / 40, medio - media, x1 + (x2 - x1) * (i + 1) / 40, medio + media };
        DrawRect(trozo, verde);
    }
    Figura(121, x1, medio - alto * 0.65f, x2 - x1, alto * 1.3f);
    CRGBA blanco = { 255, 255, 255, 255 };
    float px = x1 + (x2 - x1) * v; // marca donde esta el valor
    CRect marca = { px - alto * 0.12f, medio - alto * 0.6f, px + alto * 0.12f, medio + alto * 0.6f };
    DrawRect(marca, blanco);
    return 0;
}

DECL_HOOK(float, Personaje, void* self, void* tex, CRGBA* color, float x1, float y1, float x2, float y2,
          float x3, float y3, float x4, float y4)
{
    if(enLista && estado == 1) return 0; // el dibujo en tiras estorbaria a la lista
    return Personaje(self, tex, color, x1, y1, x2, y2, x3, y3, x4, y4);
}

static float AnchaVirtual(float x)
{
    float S = EscalaVirtual();
    return Ancha(XReal(x)) / S - (pantalla->ancho / S - 640.0f) / 2;
}

DECL_HOOK(float, Icono, void* self, void* tex, CRGBA* color, float ax, float ay, float bx, float by, bool a1)
{
    if(enLista && estado == 1 && ay < 430 && bx > ax && bx - ax < 120)
    {
        ax = AnchaVirtual(ax);
        bx = AnchaVirtual(bx);
    }
    return Icono(self, tex, color, ax, ay, bx, by, a1);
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
        ultimoDibujo = ultimoAjustes = ultimoPartidas = 0; // los toques vuelven al juego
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
    ultimaLista = Milis(); // sin filtro
    for(int i = 0; i < 16; ++i) { antesBarra[i] = ahoraBarra[i]; ahoraBarra[i] = -100; }
    cuantas = 0;
    AntesDeOtraPantalla();
    enLista = true;
    PantallaSeleccion(self, flags);
    enLista = false;
    if(estado == 1)
    {
        // un poco mas alto que la pantalla, para no pisar el titulo ni la ultima opcion
        CRect marco = { 0, -0.06f * pantalla->alto, (float)pantalla->ancho, 1.04f * pantalla->alto };
        CRGBA blanco = { 255, 255, 255, 255 };
        Dibujar(&s[118].textura, marco, blanco);
    }
    --nivel;
}
DECL_HOOKv(PantallaAudio, void* self, int flags)
{
    ultimaLista = ultimoMenu = Milis();
    PantallaAudio(self, flags);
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
    if(*(uintptr_t*)self == vtablaPartidas + 16) { AccionPartidas(self); return; }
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
    if(mapa == 2) return; // el carrusel oculto no recibe toques
    MenuUpdate(self, dt);
    if(salida != 0)
    {
        pendiente = -1;
        if(Milis() - salida >= 4100) { OnResume(self); salida = 0; ultimoMenu = 0; }
        return;
    }
    if(sonar) { sonar = false; Sonido(motorAudio, 4, 0.0f, 1.0f); }
    int accion = pendiente;
    if(accion < 0) return;
    pendiente = -1;
    Sonido(motorAudio, 1, 0.0f, 1.0f);
    switch(accion)
    {
        case 0: if(Jugando(false)) OnResume(self); else salida = Milis(); break; // primero se desvanece
        case 1: OnStartGame(self); break;
        case 2: OnSettings(self); break;
        case 3: OnExit(self); break;
    }
}

// tipo: 1 = soltar, 2 = tocar, 3 = mover
DECL_HOOKv(Toque, int tipo, int id, int x, int y)
{
    if(estado == 1 && ultimaLista != 0 && Milis() - ultimaLista < 200 && y < pantalla->alto * 0.88f)
    {
        Toque(tipo, id, (int)Original((float)x), y);
        return;
    }
    if(intro == 1) { if(tipo == 1 && Milis() - introInicio > 800) intro = 2; return; } // tocar la salta
    if(mapa == 1) return;
    if(mapa == 2 && Milis() - ultimoMenu < 200)
    {
        float e = pantalla->alto / 1080.0f;
        if(x / e < 340 && y / e > 800 && y / e < 980)
        {
            if(tipo == 1) { mapa = 0; sonar = true; }
            return;
        }
        Toque(tipo, id, x, y);
        return;
    }
    if(Milis() - ultimoPartidas < 200) { ToquePartidas(tipo, x, y); return; }
    if((tipo == 2 && Milis() - ultimoAjustes < 200) || (tipo != 2 && id == dedoAjuste))
    {
        ToqueAjustes(tipo, id, x, y);
        return;
    }
    if(tipo == 1 && enPartida && Milis() - ultimoDibujo < 200 && x / (pantalla->alto / 1080.0f) > 1400)
    {
        mapa = 1; mapaInicio = Milis(); sonar = true;
        toqueX = x; toqueY = y; toqueId = id; cuadrosMapa = 0;
        dedo = -1; tocando = -1;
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

static void PonerToque()
{
    if(dirToque) { HOOK(Toque, dirToque); }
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
    BUSCAR(DrawRect, "_ZN9CSprite2d8DrawRectERK5CRectRK5CRGBA")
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

    BUSCAR(vtablaPartidas, "_ZTV15StartGameScreen")
    BUSCAR(nombres, "_ZN19CGenericGameStorage15ms_SlotFileNameE")
    BUSCAR(ranuras, "_ZN19CGenericGameStorage8ms_SlotsE")
    BUSCAR(CargarRanura, "_Z13Menu_LoadSloti")
    BUSCAR(BorrarRanura, "_Z15Menu_DeleteSloti")
    BUSCAR(ActualizarRanuras, "_Z18Menu_PopulateSavesb")
    BUSCAR(Jugando, "_Z18Menu_IsPlayingGameb")
    BUSCAR(NuevaPartida, "_ZN15StartGameScreen14OnNewGameCheckEv")
    BUSCAR(CargarPartida, "_ZN10LoadScreen19LoadScreenSelection4LoadEv")
    BUSCAR(Regresar, "_ZN10FlowScreen6OnBackEv")
    BUSCAR(Imprimir, "_ZN5CFont11PrintStringEffPt")
    BUSCAR(Escala, "_ZN5CFont8SetScaleEf")
    BUSCAR(ColorLetra, "_ZN5CFont8SetColorE5CRGBA")
    BUSCAR(Estilo, "_ZN5CFont12SetFontStyleEh")
    BUSCAR(Alinear, "_ZN5CFont14SetOrientationEh")
    BUSCAR(Margen, "_ZN5CFont8SetWrapxEf")
    BUSCAR(VaciarLetras, "_ZN5CFont16RenderFontBufferEv")
    BUSCAR(EventoToque, "_Z14AND_TouchEventiiii")
    BUSCAR(Coordenadas, "_Z15FindPlayerCoorsi")
    BUSCAR(Jugador, "_Z13FindPlayerPedi")
    uintptr_t flujo = aml->GetSym(juego, "_ZN10FlowScreen6UpdateEf");
    uintptr_t render = aml->GetSym(juego, "_ZN10FlowScreen6RenderEi");
    uintptr_t update = aml->GetSym(juego, "_ZN14MainMenuScreen6UpdateEf");
    uintptr_t toque = aml->GetSym(juego, "_Z14AND_TouchEventiiii");
    if(!render || !update || !toque || !flujo) return;
    HOOK(FlujoUpdate, flujo);
    HOOK(FlowRender, render);
    HOOK(MenuUpdate, update);
    dirToque = toque; // se engancha al salir el menu, despues de los demas mods
    void* egl = dlopen("libEGL.so", RTLD_NOW);
    void* mostrar = egl ? dlsym(egl, "eglSwapBuffers") : nullptr;
    if(mostrar) aml->Hook(mostrar, (void*)HookOf_Mostrar, (void**)&Mostrar);
    { uintptr_t f = aml->GetSym(juego, "_ZN10MenuScreen6RenderEi"); if(f) { HOOK(PantallaBase, f); } }
    { uintptr_t f = aml->GetSym(juego, "_ZN12SelectScreen6RenderEi"); if(f) { HOOK(PantallaSeleccion, f); } }
    { uintptr_t f = aml->GetSym(juego, "_ZN11AudioScreen6RenderEi"); if(f) { HOOK(PantallaAudio, f); } }
    { uintptr_t f = aml->GetSym(juego, "_ZN16SaveSelectScreen6RenderEi"); if(f) { HOOK(PantallaGuardados, f); } }
    { uintptr_t f = aml->GetSym(juego, "_ZN11StatsScreen6RenderEi"); if(f) { HOOK(PantallaEstadisticas, f); } }
    { uintptr_t f = aml->GetSym(juego, "_ZN11BriefScreen6RenderEi"); if(f) { HOOK(PantallaMensajes, f); } }
    { uintptr_t f = aml->GetSym(juego, "_ZN11YesNoScreen6RenderEi"); if(f) { HOOK(PantallaSiNo, f); } }
    uintptr_t tx = aml->GetSym(juego, "_ZN10MenuScreen14DrawTextDirectEPt9TextAligni5CRGBAb9CVector2DS3_bPi");
    uintptr_t br = aml->GetSym(juego, "_ZN10MenuScreen10DrawSliderE9CVector2DS0_fbhb");
    if(tx) { HOOK(TextoJuego, tx); }
    if(br) { HOOK(BarraJuego, br); }
    vtablaAudio = aml->GetSym(juego, "_ZTV11AudioScreen");
    vtablaIdioma = aml->GetSym(juego, "_ZTV14LanguageScreen");
    uintptr_t tiras = aml->GetSym(juego, "_ZN10MenuScreen10DrawSpriteEP9RwTexture5CRGBA9CVector2DS3_S3_S3_");
    uintptr_t icono1 = aml->GetSym(juego, "_ZN10MenuScreen10DrawSpriteEP9RwTexture5CRGBA9CVector2DS3_b");
    if(tiras) { HOOK(Personaje, tiras); }
    if(icono1) { HOOK(Icono, icono1); }
    pthread_t hilo;
    pthread_create(&hilo, nullptr, Vigilante, nullptr);
    logger->Info("Menu Omi Was 1.18 cargado");
}
