/* Prueba de LUMEN en el anfitrion (Linux o macOS) sin arrancar ZunzunOS: el mismo lumen.c, con las ventanas en
   memoria y la red del anfitrion hacia tools/lumen/fake_proveedores.py. Comprueba los ajustes (tambien los de
   versiones anteriores), los proveedores (OpenRouter, Lyceum, NVIDIA, Qwen Cloud, DeepSeek y otro servidor), el
   salto automatico entre modelos gratis y los atajos de DeepSeek y Qwen, y saca capturas de la interfaz.
   Uso (lo hace tools/lumen/prueba.sh): prueba PUERTO CARPETA_DE_TRABAJO CARPETA_DE_CAPTURAS */
#include "z.h"
#define main lumen_main
#include "../../user/apps/lumen.c"
#undef main
int printf(const char *, ...); int atoi(const char *); int system(const char *);
ztheme TH = {0x0F766E, 0x3B4252, 0x111827, 0xFFFFFF, 0xC8CDD6, 0xC0392B, 0x0B3B3C, 0x134E4A, 0x1F2937, 0x111827, 0x0F766E, 0xCCFBF1, 0xF3F4F6, 0xE5E7EB, 0xC4C9D2, 0x1F2937, 0x6B7280, 0xFFFFFF, 1, 1, 0, 0, 1, 1, 1, 0};
zevent z_last_down; int z_joy_raw;
static int SCW = 1366, SCH = 768;
zwin *zw_new(const char *t, int x, int y, int w, int h, u32 f) { zwin *z = calloc(1, sizeof *z); z->w = w; z->h = h; z->px = calloc((long)w * h, 4); zw_noclip(z); (void)t; (void)x; (void)y; (void)f; return z; }
void zw_close(zwin *w) { free(w->px); free(w); }
void zw_present(zwin *w) { (void)w; }
void zw_resized(zwin *w, int nw, int nh) { free(w->px); w->w = nw; w->h = nh; w->px = calloc((long)nw * nh, 4); zw_noclip(w); }
void zw_screen(zwin *w, int x, int y, int *sx, int *sy) { (void)w; *sx = x; *sy = y; }
int z_event(zevent *e, long ms) { (void)e; (void)ms; return 0; }
void z_sysinfo(zsys *s) { memset(s, 0, sizeof *s); s->scr_w = SCW; s->scr_h = SCH; }
int z_cfg_get(const char *k, int d) { (void)k; return d; } void z_cfg_set(const char *k, int v) { (void)k; (void)v; } void z_cfg_gets(const char *k, char *o, int c) { (void)k; (void)c; o[0] = 0; } void z_cfg_sets(const char *k, const char *v) { (void)k; (void)v; }
int ui_confirm(const char *t, const char *m) { (void)t; (void)m; return 1; } int ui_prompt(const char *t, const char *m, char *b, int c) { (void)t; (void)m; (void)b; (void)c; return 0; }
/* menus: la prueba dice que opcion elegir y guarda lo que se ofrecio */
static int MPICK = -1; static char MITEMS[16][160]; static int MN;
int ui_menu(int x, int y, const char **it, int n) { (void)x; (void)y; MN = n; for (int i = 0; i < n && i < 16; i++) strncpy0(MITEMS[i], tr(it[i]), 160); int r = MPICK; MPICK = -1; return r; }
void z_clip_set(const char *b, int n) { (void)b; (void)n; } int z_clip_get(char *b, int n) { (void)n; b[0] = 0; return 0; }
void z_sleep(int ms) { (void)ms; } int z_spawn(const char *p, const char *a) { (void)p; (void)a; return -38; } int z_kill(int p) { (void)p; return 0; } int z_procs(zproc *o, int n) { (void)o; (void)n; return 0; }
const char *trl(const char *s) { return tr(s); }
int zp_print_text(const char *t, const char *s, const char *b, int f) { (void)t; (void)s; (void)b; (void)f; return 0; }
void z_docdir(char *o) { snprintf(o, 120, "%s", base); }
/* la red: https://SERVIDOR/RUTA va a http://127.0.0.1:PUERTO/SERVIDOR/RUTA */
int z_http_ex_real(const char *method, const char *url, const char *body, long bl, const char *ctype, const zhttp_opt *o, char **out, long *len, zhttp_info *inf);
static int PORT; static int NREQ;
int z_http_ex(const char *method, const char *url, const char *body, long bl, const char *ctype, const zhttp_opt *o, char **out, long *len, zhttp_info *inf) {
    char u[1200]; if (!strncmp(url, "https://", 8)) snprintf(u, sizeof u, "http://127.0.0.1:%d/%s", PORT, url + 8); else snprintf(u, sizeof u, "%s", url); NREQ++;
    return z_http_ex_real(method, u, body, bl, ctype, o, out, len, inf); }
static const char *OUT, *DIR_;
static int fails, oks;
#define CHECK(c, ...) do { if (c) oks++; else { fails++; printf("FALLO (linea %d): ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static void shot(const char *n) { draw(); u8 *o; long l; if (z_png_encode(W->px, W->w, W->h, &o, &l)) return; char p[600]; snprintf(p, 600, "%s/%s.png", OUT, n); z_writefile(p, o, l); free(o); printf("captura %s\n", p); }
static msg_t *last_ai(void) { conv_t *c = CC(); for (int i = c ? c->n - 1 : -1; i >= 0; i--) if (c->m[i]->role == 1) return c->m[i]; return 0; }
static msg_t *last_msg(void) { conv_t *c = CC(); return c && c->n ? c->m[c->n - 1] : 0; }
/* manda un mensaje como si se escribiera y se pulsara Intro; devuelve cuantas peticiones hizo */
static int say(const char *t) { int n0 = NREQ; te_set(&CT, t, strlen(t)); send_text(); return NREQ - n0; }
static void fresh_chat(void) { cur = -1; conv_new(); }
static void reset_dir(void) { char c[300]; snprintf(c, 300, "rm -rf '%s' && mkdir -p '%s'", base, base); system(c); }
static void write_cfg(const char *t) { char p[96]; path_of(p, 96, "LUMEN.TXT"); z_writefile(p, t, strlen(t)); }
static int cfg_has(const char *s) { char p[96]; path_of(p, 96, "LUMEN.TXT"); char *t = z_readfile(p, 0); int r = t && strstr(t, s); free(t); return r; }
int main(int argc, char **argv) {
    if (argc < 4) return 2; PORT = atoi(argv[1]); DIR_ = argv[2]; OUT = argv[3]; snprintf(base, sizeof base, "%s/Z", DIR_);
    zsys s; z_sysinfo(&s); W = zw_new("LUMEN", 0, 0, 1000, 680, 0); te_init(&CT);

    /* ---- 1. ajustes: primera vez, formato antiguo, formato de la version anterior y vuelta a leer ---- */
    reset_dir(); cfg_load(); md_load();
    CHECK(C.prov == 0 && !strcmp(C.model, DEF_MODEL) && C.autoj == 1 && !strcmp(C.api, DEF_API), "valores por defecto: prov %d modelo %s", C.prov, C.model);
    CHECK(!strcmp(C.m2[3], "deepseek-ai/deepseek-v4.1-flash") && !strcmp(C.m2[4], "qwen4-max") && !strcmp(C.m2[5], "deepseek-flash"), "modelos por defecto de los proveedores nuevos");
    write_cfg("clave=sk-or-v1-viejo\nmodelo=deepseek/deepseek-r1:free\nservidor=https://openrouter.ai/api/v1\ntemperatura=5\nsistema=Hola\\nque tal\n"); cfg_load();
    CHECK(C.prov == 0 && !strcmp(C.key, "sk-or-v1-viejo") && !strcmp(C.model, "deepseek/deepseek-r1:free") && C.temp == 5 && !strcmp(C.sys, "Hola\nque tal"), "formato antiguo (sin proveedor)");
    write_cfg("proveedor=1\nclave=sk-or-v1-viejo\nclave_lyceum=lk_abc\nclave_otro=\nmodelo=openrouter/free\nmodelo_lyceum=lyceum/simple\nmodelo_otro=\nservidor=http://192.168.1.20:11434/v1\ntemperatura=7\nmax_tokens=0\nen_vivo=1\nlateral=1\nsistema=\n"); cfg_load();
    CHECK(C.prov == 1 && !strcmp(C.key, "lk_abc") && !strcmp(C.model, "lyceum/simple") && !strcmp(C.api, LYC_API) && !strcmp(C.custom, "http://192.168.1.20:11434/v1"), "formato de la version anterior: prov %d clave %s api %s custom %s", C.prov, C.key, C.api, C.custom);
    CHECK(!cfg_save() && cfg_has("clave_nvidia=\n") && cfg_has("modelo_qwen=qwen4-max") && cfg_has("salto=1") && cfg_has("servidor=http://192.168.1.20:11434/v1"), "guardar en el formato nuevo");
    set_prov(2); CHECK(C.prov == 2 && !strcmp(C.api, "http://192.168.1.20:11434/v1"), "el servidor propio no se pierde al cambiar de proveedor: %s", C.api);
    set_prov(3); strcpy(C.key, "nvapi-prueba"); cfg_save(); set_prov(0); cfg_load();
    CHECK(C.prov == 0 && !strcmp(C.key, "sk-or-v1-viejo") && !strcmp(C.k2[3], "nvapi-prueba") && !strcmp(C.k2[1], "lk_abc"), "cada proveedor guarda su clave");
    write_cfg("proveedor=9\nclave=x\n"); cfg_load(); CHECK(C.prov == 0, "proveedor fuera de rango");
    write_cfg("proveedor=3\nclave=sk-or-v1-prueba\nclave_nvidia=nvapi-prueba\nsalto=0\n"); cfg_load();
    CHECK(C.prov == 3 && !strcmp(C.api, PV[3].api) && !strcmp(C.key, "nvapi-prueba") && !strcmp(C.model, "deepseek-ai/deepseek-v4.1-flash") && !C.autoj, "proveedor NVIDIA desde el archivo");

    /* ---- 2. claves y listas de modelos ---- */
    reset_dir(); cfg_load(); C.autoj = 1; strcpy(C.key, "sk-or-v1-prueba"); check_key(); CHECK(kst == 2, "clave de OpenRouter valida (kst %d: %s)", kst, kdet);
    fetch_models(); int nf = 0; for (int i = 0; i < nmd; i++) nf += MD[i].fr;
    CHECK(nmd == 8 && nf == 6 && md_find("deepseek/deepseek-v4.1-flash:free"), "lista de OpenRouter: %d modelos, %d gratis", nmd, nf);
    CHECK(!strcmp(MD[0].id, "deepseek/deepseek-v4.1-flash:free") && !strcmp(MD[2].id, "qwen/qwen3.8-27b:free"), "orden: DeepSeek y Qwen primero (%s, %s)", MD[0].id, MD[2].id);
    set_prov(3); strcpy(C.key, "nvapi-malo"); check_key(); CHECK(kst == 3, "clave de NVIDIA mala: no valida (kst %d: %s)", kst, kdet);
    strcpy(C.key, "nvapi-prueba"); int r0 = NREQ; check_key(); CHECK(kst == 2 && NREQ - r0 == 1, "clave de NVIDIA: solo la peticion de 1 token, sin /key (kst %d, %d peticiones)", kst, NREQ - r0);
    fetch_models(); nf = 0; for (int i = 0; i < nmd; i++) nf += MD[i].fr;
    CHECK(nmd == 4 && nf == 4 && !md_find("nvidia/nv-embedqa-e5-v5") && !md_find("meta/llama-guard-4-12b"), "lista de NVIDIA sin modelos que no son de chat: %d (%d gratis)", nmd, nf);
    CHECK(!strcmp(MD[0].id, "deepseek-ai/deepseek-v4.1-flash"), "NVIDIA: DeepSeek V4.1 Flash primero (%s)", MD[0].id);
    { char pr[80]; fmt_price(&MD[0], pr, 80); CHECK(!strcmp(pr, "Gratis"), "NVIDIA: precio %s", pr); }
    set_prov(5); strcpy(C.key, "sk-mal"); check_key(); CHECK(kst == 3 && strstr(kdet, "empiezan por sk-") == 0, "DeepSeek: clave mala con forma correcta (%s)", kdet);
    strcpy(C.key, "sk-ds-prueba"); check_key(); fetch_models(); CHECK(kst == 2 && nmd == 2 && !MD[0].fr, "DeepSeek: clave y lista (%d)", nmd);
    { char pr[80]; fmt_price(&MD[0], pr, 80); CHECK(!strcmp(pr, "de pago"), "DeepSeek: precio %s", pr); }
    set_prov(4); strcpy(C.key, "abc-prueba"); check_key(); CHECK(kst == 3 && strstr(kdet, "Qwen Cloud empiezan por sk-"), "Qwen Cloud: aviso de la forma de la clave (%s)", kdet);
    strcpy(C.key, "sk-qwen-prueba"); check_key(); fetch_models(); CHECK(kst == 2 && nmd == 3 && md_find("qwen4-max") && !md_find("text-embedding-v4"), "Qwen Cloud: clave y lista (%d)", nmd);
    set_prov(1); strcpy(C.key, "lk_prueba"); cfg_save(); set_prov(0); md_load(); CHECK(nmd == 8, "la lista de OpenRouter sigue guardada al volver (%d)", nmd);

    /* ---- 3. chat y salto automatico ---- */
    strcpy(C.model, "deepseek/deepseek-v4.1-flash:free"); cfg_save(); fresh_chat();
    int n = say("hola"); msg_t *m = last_ai();
    CHECK(n == 1 && m && strstr(m->t.p, "deepseek/deepseek-v4.1-flash:free") && !m->note[0] && m->r.n, "respuesta normal (%d peticiones, '%s', razonamiento %ld)", n, m ? m->t.p : "", m ? m->r.n : 0L);
    n = say("[satura:deepseek] hola"); m = last_ai();
    CHECK(n == 3 && m && !strcmp(m->model, "qwen/qwen3.8-27b:free") && strstr(m->t.p, "qwen3.8-27b") && strstr(m->note, "en vez de DeepSeek V4.1 Flash (HTTP 429)"), "DeepSeek saturado: salta a Qwen (%d peticiones, %s, nota '%s')", n, m ? m->model : "-", m ? m->note : "");
    CHECK(C.prov == 0 && !strcmp(C.model, "deepseek/deepseek-v4.1-flash:free") && !strcmp(C.key, "sk-or-v1-prueba") && !strcmp(C.api, DEF_API), "tras el salto se vuelve al modelo elegido (%d %s)", C.prov, C.model);
    n = say("[satura-todo:openrouter.ai] hola"); m = last_ai();
    CHECK(n == 5 && m && !strcmp(m->model, "deepseek-ai/deepseek-v4.1-flash") && strstr(m->note, "NVIDIA") && strstr(m->t.p, "integrate.api.nvidia.com"), "OpenRouter saturado: salta a NVIDIA con la otra clave (%d peticiones, %s, nota '%s')", n, m ? m->model : "-", m ? m->note : "");
    CHECK(C.prov == 0 && !strcmp(C.key, "sk-or-v1-prueba"), "y vuelve a OpenRouter");
    n = say("[satura:deepseek][satura:qwen] hola"); m = last_ai();
    CHECK(n == 4 && m && !strcmp(m->model, "deepseek/deepseek-v4.1-flash") && last_msg()->role == 1 && strstr(m->note, "Free Models Router") == 0, "DeepSeek y Qwen saturados: responde openrouter/free (%d, %s, '%s')", n, m ? m->model : "-", m ? m->note : "");
    char k3[256]; strcpy(k3, C.k2[3]); C.k2[3][0] = 0;
    n = say("[satura-todo:openrouter.ai] hola"); CHECK(n == 4 && last_msg()->role == 2 && strstr(msg, "Ningún modelo gratis respondió (4 probados)"), "sin clave de NVIDIA no sale de OpenRouter (%d, %s)", n, msg); strcpy(C.k2[3], k3);
    C.autoj = 0; n = say("[satura:deepseek] hola"); CHECK(n == 1 && last_msg()->role == 2 && strstr(last_msg()->t.p, "HTTP 429"), "sin salto automatico: un solo intento (%d)", n); C.autoj = 1;
    n = say("[sse429:deepseek-v4.1] hola"); m = last_ai(); CHECK(n == 2 && m && !strcmp(m->model, "deepseek/deepseek-r1-0528-qwen3-8b:free") && last_msg()->role == 1, "error 429 dentro del flujo: salta a otro DeepSeek (%d, %s)", n, m ? m->model : "-");
    n = say("[vacio:deepseek-v4.1] hola"); m = last_ai(); CHECK(n == 2 && m && strstr(m->note, "sin respuesta"), "respuesta vacia: salta (%d, '%s')", n, m ? m->note : "");
    n = say("[corta:deepseek-v4.1] hola"); CHECK(n == 1 && last_msg()->role == 2 && CC()->m[CC()->n - 2]->role == 1 && CC()->m[CC()->n - 2]->t.n, "corte a media respuesta: se queda lo recibido y no salta (%d)", n);
    n = say("[404:deepseek-v4.1] hola"); m = last_ai(); CHECK(n == 2 && m && strstr(m->note, "HTTP 404"), "modelo que ya no existe (404): salta (%d)", n);
    C.stream = 0; n = say("[satura:deepseek-v4.1] hola"); m = last_ai(); CHECK(n == 2 && m && !strcmp(m->model, "deepseek/deepseek-r1-0528-qwen3-8b:free") && last_msg()->role == 1, "sin respuesta en vivo tambien salta (%d)", n); C.stream = 1;
    strcpy(C.model, "openrouter/free"); n = say("hola"); m = last_ai(); CHECK(n == 1 && m && !strcmp(m->model, "deepseek/deepseek-v4.1-flash"), "openrouter/free muestra el modelo que contesto (%s)", m ? m->model : "-");
    n = say("[satura:deepseek][satura:openrouter/free] hola"); m = last_ai(); CHECK(n == 3 && m && strstr(m->model, "qwen"), "openrouter/free saturado: prueba DeepSeek o Qwen gratis (%d, %s)", n, m ? m->model : "-");
    strcpy(C.model, "deepseek/deepseek-v4.1-flash:free");
    /* proveedores de pago o privados: nunca saltan */
    set_prov(1); fresh_chat(); n = say("[satura:lyceum] hola"); CHECK(n == 1 && last_msg()->role == 2, "Lyceum no salta a modelos gratis (%d)", n);
    set_prov(5); fresh_chat(); n = say("[satura:deepseek] hola"); CHECK(n == 1 && last_msg()->role == 2, "DeepSeek de pago no salta (%d)", n);
    n = say("hola"); m = last_ai(); CHECK(n == 1 && m && strstr(m->t.p, "api.deepseek.com") && !strcmp(m->r.p, "Pienso un momento."), "DeepSeek oficial: respuesta y razonamiento (reasoning_content)");
    set_prov(4); fresh_chat(); n = say("hola"); m = last_ai(); CHECK(n == 1 && m && !strcmp(m->model, "qwen4-max") && strstr(m->t.p, "dashscope-intl"), "Qwen Cloud: Qwen4 Max");
    set_prov(3); fresh_chat(); n = say("[satura:deepseek-ai/deepseek-v4.1] hola"); m = last_ai(); CHECK(n == 2 && m && !strcmp(m->model, "deepseek-ai/deepseek-v4-pro-0813"), "NVIDIA saturado: otro DeepSeek de NVIDIA (%s)", m ? m->model : "-");
    /* que ninguna clave haya ido a otro proveedor */
    { char p[600]; snprintf(p, 600, "%s/srv/peticiones.jsonl", DIR_); char *t = z_readfile(p, 0); int bad = 0, nl = 0;
      static const char *H[][2] = {{"\"host\": \"openrouter.ai\"", "sk-or-v1-"}, {"\"host\": \"integrate.api.nvidia.com\"", "nvapi-"}, {"\"host\": \"api.deepseek.com\"", "Bearer sk-"}, {"\"host\": \"dashscope-intl.aliyuncs.com\"", "Bearer sk-"}, {"\"host\": \"api.lyceum.technology\"", "lk_"}};
      for (char *l = t; l && *l; ) { char *e = strchr(l, '\n'); if (e) *e = 0; nl++; for (int k = 0; k < 5; k++) if (strstr(l, H[k][0]) && !strstr(l, H[k][1]) && !strstr(l, "abc-prueba")) { bad++; printf("  clave cruzada: %.200s\n", l); } l = e ? e + 1 : 0; }
      CHECK(t && nl > 30 && !bad, "cada proveedor recibe solo su clave (%d peticiones)", nl); free(t); }
    /* la nota del salto se guarda y se lee con el chat */
    set_prov(0); fresh_chat(); say("[satura:deepseek-v4.1] hola"); m = last_ai(); char nt[100]; strcpy(nt, m ? m->note : ""); conv_t *cv = conv_load(CC()->file);
    CHECK(cv && cv->n == 2 && !strcmp(cv->m[1]->note, nt) && nt[0] && !strcmp(cv->m[1]->model, m->model), "la nota del salto se guarda ('%s')", nt); if (cv) conv_free(cv);

    /* ---- 4. atajos y menu de proveedores ---- */
    mode = 2; draw(); MPICK = 3; act(B_QUICK);
    CHECK(MN == NQP && C.prov == 3 && !strcmp(C.model, "deepseek-ai/deepseek-v4.1-flash") && mode == 0 && strstr(MITEMS[0], "DeepSeek V4.1 Flash") && strstr(MITEMS[0], "gratis"), "atajo: DeepSeek V4.1 Flash en NVIDIA (prov %d, %s, menu '%s')", C.prov, C.model, MITEMS[0]);
    C.k2[4][0] = 0; mode = 2; draw(); MPICK = 6; act(B_QUICK); CHECK(C.prov == 4 && !strcmp(C.model, "qwen4-max") && mode == 1 && strstr(msg, "Añade la API key de Qwen Cloud"), "atajo sin clave: abre Ajustes (%s)", msg);
    CHECK(strstr(MITEMS[6], "(falta la clave)") != 0, "el menu avisa de la clave que falta ('%s')", MITEMS[6]);
    mode = 1; open_settings(); draw();
    { int ok = 0; for (int k = 0; k < nhz; k++) if (HZ[k].id == B_PROVMENU && ui_in(300, 68, HZ[k].x, HZ[k].y, HZ[k].w, HZ[k].h) && HZ[k].y + HZ[k].h + 2 == 84 && HZ[k].x <= 300 && HZ[k].x + 200 > 300) ok = 1;
      CHECK(ok, "el boton Proveedor esta donde lo pulsa tools/lumen_test.py (300,68; menu desde y=84)"); }
    MPICK = 0; act(B_PROVMENU); CHECK(C.prov == 0 && MN == NPV && strstr(MITEMS[3], "NVIDIA") && strstr(MITEMS[4], "\xE2\x88\x9A"), "menu de proveedores ('%s')", MITEMS[4]);
    mode = 2; strcpy(md_q, ""); act(B_FDS); CHECK(!strcmp(md_q, "deepseek"), "boton DeepSeek filtra"); act(B_FDS); CHECK(!md_q[0], "y se quita"); act(B_FQW); CHECK(!strcmp(md_q, "qwen"), "boton Qwen");
    mode = 1; act(B_JUMP0); CHECK(!C.autoj && cfg_has("salto=0"), "desactivar el salto"); act(B_JUMP1); CHECK(C.autoj && cfg_has("salto=1"), "activar el salto");

    /* ---- 5. capturas ---- */
    set_prov(0); strcpy(C.model, "deepseek/deepseek-v4.1-flash:free"); fresh_chat(); say("Escribe un poema corto sobre el colibrí"); say("[satura:deepseek] ¿Y en dos líneas?"); say("[satura-todo:openrouter.ai] ¿Y en una?");
    mode = 0; shot("1-chat-salto");
    mode = 2; md_q[0] = 0; md_tab = 0; shot("2-modelos-openrouter"); strcpy(md_q, "qwen"); md_tab = 1; shot("3-modelos-qwen"); md_q[0] = 0;
    open_settings(); shot("4-ajustes-openrouter"); set_prov(3); open_settings(); shot("5-ajustes-nvidia"); set_prov(4); open_settings(); shot("6-ajustes-qwen"); set_prov(5); open_settings(); shot("7-ajustes-deepseek");
    set_prov(3); mode = 2; md_load(); md_tab = 0; shot("8-modelos-nvidia");
    TH.lang = 1; dirty_all(); set_prov(0); mode = 0; shot("9-en-chat"); open_settings(); shot("10-en-ajustes"); TH.lang = 0; dirty_all();
    zw_resized(W, 480, 300); mode = 0; shot("11-pantalla-pequena-chat"); mode = 2; shot("12-pantalla-pequena-modelos");
    printf("lumen (anfitrion): %d comprobaciones bien, %d fallos\n", oks, fails); return fails ? 1 : 0; }
