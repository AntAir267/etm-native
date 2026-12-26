/* Enter the Matrix: Recompiled - the launcher and first-run setup (the AppImage's program; from Hard Truck 2's).

   The download holds no part of the game: this launcher, the translator and the installer on a Python of their own,
   a C compiler (Zig), and the runtime built ahead of time (lib/: libruntime.a, SDL3, DXVK; include/: the headers the
   translated code includes). The first time it runs it asks for the player's own copy (a folder or a .zip),
   copies the game's files into the user folder (game/, tools/install.py), translates the program to C (build/gen),
   compiles that and links it with the runtime (bin/etm). After that it starts the game at once, until a new download
   (another VERSION) builds it again.

   Bundle: <launcher's folder>/../lib/enter-the-matrix-recompiled (or ETM_BUNDLE). User folder: the game's own,
   ~/.local/share/etm-native (ETM_USER for another). Every step is in the user folder's setup.log.

   Without a window: --setup-from <folder or .zip> [--allow-missing] [--no-launch]. --setup shows the setup again;
   --find prints the copy it would offer. Other arguments go to the game. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#define NAME "enter-the-matrix-recompiled"
#define TITLE "Enter the Matrix: Recompiled"
#define TARGET "x86_64-linux-gnu.2.31"
#define PATHN 2048

static char bundle[PATHN], user[PATHN];
static char version[128], release[32];

/* ------------------------------------------------------------------ the shared state */
static SDL_Mutex *lock;
static char status[256], detail[1024];
static double progress = -1;            /* 0..1, or < 0 for "working" */
static volatile int task_done = 1, task_ok = 1, can_go_on, stopping;
static int headless;

static void log_line(const char *a, const char *b)
{
    char log[PATHN];
    SDL_snprintf(log, sizeof log, "%s/setup.log", user);
    SDL_IOStream *f = SDL_IOFromFile(log, "ab");
    if (!f)
        return;
    SDL_IOprintf(f, "%s%s%s\n", a, b && *b ? ": " : "", b ? b : "");
    SDL_CloseIO(f);
}

static void say(const char *st, const char *de)
{
    SDL_LockMutex(lock);
    if (st)
        SDL_strlcpy(status, st, sizeof status);
    if (de)
        SDL_strlcpy(detail, de, sizeof detail);
    SDL_UnlockMutex(lock);
    if (st) {
        log_line(st, de);
        if (headless)
            SDL_Log("%s%s%s", st, de && *de ? ": " : "", de ? de : "");
    }
}

static void set_progress(double p)
{
    SDL_LockMutex(lock);
    progress = p;
    SDL_UnlockMutex(lock);
}

/* ------------------------------------------------------------------ files */
static void path(char *out, size_t n, const char *a, const char *b)
{
    SDL_snprintf(out, n, "%s/%s", a, b);
}

static int exists(const char *p)
{
    SDL_PathInfo i;
    return SDL_GetPathInfo(p, &i);
}

static int is_dir(const char *p)
{
    SDL_PathInfo i;
    return SDL_GetPathInfo(p, &i) && i.type == SDL_PATHTYPE_DIRECTORY;
}

static char *read_text(const char *p)
{
    size_t n;
    return SDL_LoadFile(p, &n);
}

static void make_dirs(const char *p)
{
    char t[PATHN];
    SDL_strlcpy(t, p, sizeof t);
    for (char *c = t + 1; *c; c++)
        if (*c == '/') {
            *c = 0;
            SDL_CreateDirectory(t);
            *c = '/';
        }
    SDL_CreateDirectory(t);
}

static SDL_EnumerationResult remove_entry(void *ud, const char *dir, const char *name);

/* a link (on Windows also a junction): SDL's own calls go through one */
static int is_link(const char *p)
{
#ifdef _WIN32
    WCHAR w[PATHN];
    if (!MultiByteToWideChar(CP_UTF8, 0, p, -1, w, PATHN))
        return 1;                                       /* (can't tell: leave what is behind it alone) */
    DWORD a = GetFileAttributesW(w);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    struct stat s;
    return !lstat(p, &s) && S_ISLNK(s.st_mode);
#endif
}

/* a folder and all in it; a link goes itself, never what it leads to */
static void remove_tree(const char *p)
{
    if (!is_link(p))
        SDL_EnumerateDirectory(p, remove_entry, NULL);
    SDL_RemovePath(p);
}

static SDL_EnumerationResult remove_entry(void *ud, const char *dir, const char *name)
{
    (void)ud;
    char p[PATHN];
    SDL_snprintf(p, sizeof p, "%s%s", dir, name);       /* (dir ends in a separator) */
    if (!is_link(p) && is_dir(p))
        remove_tree(p);
    else
        SDL_RemovePath(p);
    return SDL_ENUM_CONTINUE;
}

/* a new file takes an old one's place whole: a stopped setup leaves the old one */
static int copy_file(const char *from, const char *to)
{
    char t[PATHN];
    SDL_snprintf(t, sizeof t, "%s.new", to);
    return SDL_CopyFile(from, t) && SDL_RenamePath(t, to);
}

typedef struct { const char *want; int found; } FindName;

static SDL_EnumerationResult find_cb(void *ud, const char *dir, const char *name)
{
    (void)dir;
    FindName *f = ud;
    if (SDL_strcasecmp(name, f->want))
        return SDL_ENUM_CONTINUE;
    f->found = 1;
    return SDL_ENUM_SUCCESS;
}

/* a folder with the game in it */
static int has_game(const char *dir)
{
    FindName f = {"Matrix.exe", 0};
    SDL_EnumerateDirectory(dir, find_cb, &f);
    return f.found;
}

static int ends_with(const char *s, const char *end)
{
    size_t n = SDL_strlen(s), k = SDL_strlen(end);
    return n > k && !SDL_strcasecmp(s + n - k, end);
}

/* ------------------------------------------------------------------ running the tools */
static char last_output[2048];          /* the last tool's last lines, for an error message */

static SDL_Process *spawn(const char *const *argv)
{
    SDL_PropertiesID pr = SDL_CreateProperties();
    SDL_SetPointerProperty(pr, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)argv);
    SDL_SetNumberProperty(pr, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(pr, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    SDL_Process *p = SDL_CreateProcessWithProperties(pr);
    SDL_DestroyProperties(pr);
    return p;
}

/* Runs argv and waits; its output goes to setup.log, its last lines to last_output. A line "@ 0.42 text" is
   progress for the window instead. Returns its exit code (-1: not started, or the setup was closed). */
static int run(const char *const *argv)
{
    char cmd[4096] = "$";
    for (int i = 0; argv[i]; i++) {
        SDL_strlcat(cmd, " ", sizeof cmd);
        SDL_strlcat(cmd, argv[i], sizeof cmd);
    }
    log_line(cmd, NULL);
    last_output[0] = 0;
    SDL_Process *p = spawn(argv);
    if (!p) {
        SDL_snprintf(last_output, sizeof last_output, "cannot start %s: %s", argv[0], SDL_GetError());
        return -1;
    }
    SDL_IOStream *io = SDL_GetProcessOutput(p);
    char line[2048];
    size_t n = 0;
    int code = -1, ended = 0;
    for (;;) {
        char c;
        size_t got = SDL_ReadIO(io, &c, 1);
        if (got == 0) {
            if (SDL_GetIOStatus(io) == SDL_IO_STATUS_NOT_READY && !ended) {
                if (stopping) {
                    SDL_KillProcess(p, true);       /* (SIGTERM is blocked in what a thread starts) */
                    SDL_WaitProcess(p, true, &code);
                    SDL_DestroyProcess(p);
                    return -1;
                }
                ended = SDL_WaitProcess(p, false, &code);       /* (one more look for its last words) */
                SDL_Delay(10);
                continue;
            }
            c = '\n';
            if (!n)
                break;
        }
        if (c != '\n' && n < sizeof line - 1) {
            line[n++] = c;
            continue;
        }
        line[n] = 0;
        n = 0;
        if (line[0] == '@' && line[1] == ' ') {
            char *text;
            double d = SDL_strtod(line + 2, &text);
            set_progress(d);
            say(NULL, *text == ' ' ? text + 1 : text);
        } else if (line[0]) {
            log_line(line, NULL);
            size_t have = SDL_strlen(last_output), add = SDL_strlen(line) + 1;
            if (have + add >= sizeof last_output) {             /* (the last lines are the ones that say why) */
                size_t drop = SDL_min(have, have + add + 1 - sizeof last_output);
                SDL_memmove(last_output, last_output + drop, have - drop + 1);
            }
            if (last_output[0])
                SDL_strlcat(last_output, "\n", sizeof last_output);
            SDL_strlcat(last_output, line, sizeof last_output);
        }
    }
    if (!ended)
        SDL_WaitProcess(p, true, &code);
    SDL_DestroyProcess(p);
    if (code)
        SDL_Log("%s: exit %d", argv[0], code);
    return code;
}

/* the bundle's Python running one of its tools */
static int run_tool(const char *tool, const char *const *args)
{
    char py[PATHN], t[PATHN];
    path(py, sizeof py, bundle, "python/bin/python3.14");
    SDL_snprintf(t, sizeof t, "%s/tools/%s", bundle, tool);
    const char *argv[16] = {py, "-E", "-s", "-B", "-u", t};
    int k = 6;
    for (int i = 0; args[i] && k < 15; i++)
        argv[k++] = args[i];
    argv[k] = NULL;
    return run(argv);
}

/* ------------------------------------------------------------------ the steps */
static char source[PATHN];              /* what the player chose: a folder or a .zip ("": the files are there) */
static int allow_missing;

static int game_installed(void)
{
    char g[PATHN];
    path(g, sizeof g, user, "game");
    return has_game(g);
}

static int install(void)
{
    char g[PATHN];
    path(g, sizeof g, user, "game");
    say("Copying the game's files", "from your own copy: it is only read, nothing in it is run");
    set_progress(-1);
    const char *args[] = {source, "--to", g, allow_missing ? "--allow-missing" : NULL, NULL};
    int code = run_tool("install.py", args);
    if (!code)
        return 1;
    can_go_on = code == 3;
    say(code == 2 ? "This is another release of the game" : code == 3 ? "This copy isn't complete" :
        "Could not copy the game's files", last_output);
    return 0;
}

#define MAXPARTS 200
static char parts[MAXPARTS][32], objects[MAXPARTS][PATHN];
static int nparts;

/* every part of the translated game compiled, several at once */
static int compile(const char *zig, const char *gen, const char *obj, const char *inc)
{
    int jobs = SDL_GetNumLogicalCPUCores();
    jobs = SDL_min(jobs > 2 ? jobs - 1 : 1, SDL_GetSystemRAM() / 900);  /* (each compiler takes up to 700 MB) */
    if (SDL_getenv("ETM_JOBS"))         /* (fewer, to keep the computer free for other things) */
        jobs = SDL_atoi(SDL_getenv("ETM_JOBS"));
    jobs = SDL_clamp(jobs, 1, 32);
    SDL_Process *procs[32] = {0};
    int which[32], next = 0, done = 0, failed = 0;
    char m[128];
    SDL_snprintf(m, sizeof m, "compiling the translated program, %d parts at a time (once, a few minutes)", jobs);
    say("Building the game", m);
    while (done < nparts && !failed && !stopping) {
        for (int j = 0; j < jobs && next < nparts; j++) {
            if (procs[j])
                continue;
            char src[PATHN];
            path(src, sizeof src, gen, parts[next]);
            SDL_snprintf(objects[next], sizeof objects[0], "%s/%.*s.o", obj, (int)SDL_strlen(parts[next]) - 2, parts[next]);
            const char *argv[] = {zig, "cc", "-target", TARGET, "-std=gnu11", "-O2", "-g0", "-w", "-DCPU_FAST_MEM",
                                  "-fno-strict-aliasing", "-frounding-math", "-fno-omit-frame-pointer", "-fno-slp-vectorize",
                                  "-fPIE", "-I", inc, "-I", gen, "-c", src, "-o", objects[next], NULL};
            procs[j] = spawn(argv);
            if (!procs[j]) {
                SDL_snprintf(last_output, sizeof last_output, "cannot start the compiler: %s", SDL_GetError());
                failed = 1;
                break;
            }
            which[j] = next++;
        }
        for (int j = 0; j < jobs; j++) {
            int code;
            if (!procs[j] || !SDL_WaitProcess(procs[j], false, &code))
                continue;
            if (code != 0) {
                char *out = SDL_ReadProcess(procs[j], NULL, NULL);
                SDL_snprintf(last_output, sizeof last_output, "%s: %s", parts[which[j]], out && *out ? out : "the compiler stopped");
                SDL_free(out);
                failed = 1;
            }
            SDL_DestroyProcess(procs[j]);
            procs[j] = NULL;
            done++;
            set_progress((double)done / (nparts + 2));
            SDL_snprintf(m, sizeof m, "compiled %d of %d parts", done, nparts);
            say(NULL, m);
        }
        SDL_Delay(30);
    }
    for (int j = 0; j < jobs; j++)
        if (procs[j]) {
            SDL_KillProcess(procs[j], true);
            SDL_WaitProcess(procs[j], true, NULL);
            SDL_DestroyProcess(procs[j]);
        }
    if (failed)
        say("Compiling failed", last_output);
    return !failed && !stopping;
}

/* the program to C, then compiled and linked with the runtime */
static int build_game(void)
{
    char zig[PATHN], build[PATHN], gen[PATHN], obj[PATHN], bin[PATHN], libs[PATHN], cache[PATHN], inc[PATHN], g[PATHN],
         a[PATHN], b[PATHN], out[PATHN];
    path(zig, sizeof zig, bundle, "zig/zig");
    path(inc, sizeof inc, bundle, "include");
    path(g, sizeof g, user, "game");
    path(build, sizeof build, user, "setup-build");
    path(gen, sizeof gen, user, "setup-build/gen");
    path(obj, sizeof obj, user, "setup-build/obj");
    path(cache, sizeof cache, user, "setup-build/zig-cache");
    path(bin, sizeof bin, user, "bin");
    path(libs, sizeof libs, user, "bin/lib");
    remove_tree(build);                 /* (what a stopped run left) */
    make_dirs(gen);
    make_dirs(obj);
    make_dirs(cache);                   /* (before the compilers start: they race to make it otherwise) */
    make_dirs(libs);
    SDL_Environment *env = SDL_GetEnvironment();
    SDL_SetEnvironmentVariable(env, "ZIG_GLOBAL_CACHE_DIR", cache, true);
    SDL_SetEnvironmentVariable(env, "ZIG_LOCAL_CACHE_DIR", cache, true);
    SDL_SetEnvironmentVariable(env, "SPIRV_VAL", "0", true);    /* (checked before the release; a player's own may be old) */

    say("Translating the game", "Matrix.exe and its movie player to C, on this computer (one to three minutes)");
    set_progress(-1);
    path(a, sizeof a, bundle, "builds/etm12.py");
    if (run_tool("recomp.py", (const char *[]){g, a, gen, NULL}) != 0) {
        say("Translating failed", last_output);
        return 0;
    }
    path(a, sizeof a, bundle, "FUNCS_SHA256");
    if (run_tool("genhash.py", (const char *[]){gen, a, NULL}) != 0) {
        say("The translation doesn't match this download", "please report it, with setup.log from the user folder");
        return 0;
    }
    path(a, sizeof a, user, "shaders");
    path(b, sizeof b, gen, "spirv_gen.c");
    if (run_tool("d3d2spv.py", (const char *[]){"table", g, "none", a, b, NULL}) != 0) {
        say("Translating the shaders failed", last_output);
        return 0;
    }

    nparts = 0;
    for (int i = 0; i < MAXPARTS - 3; i++) {
        SDL_snprintf(parts[nparts], sizeof parts[0], "code_%03d.c", i);
        path(a, sizeof a, gen, parts[nparts]);
        if (!exists(a))
            break;
        nparts++;
    }
    SDL_strlcpy(parts[nparts++], "table.c", sizeof parts[0]);
    SDL_strlcpy(parts[nparts++], "stubs.c", sizeof parts[0]);
    SDL_strlcpy(parts[nparts++], "spirv_gen.c", sizeof parts[0]);
    if (!compile(zig, gen, obj, inc))
        return 0;

    say("Building the game", "putting the program together");
    char rt[PATHN], sdl[PATHN], stubs[PATHN];
    path(out, sizeof out, bin, "etm.new");
    path(rt, sizeof rt, bundle, "lib/libruntime.a");
    path(sdl, sizeof sdl, bundle, "lib/libSDL3.so.0");
    path(stubs, sizeof stubs, bundle, "lib/stubs");
    static const char *link[MAXPARTS + 40];
    int k = 0;
    static const char *const first[] = {"cc", "-target", TARGET, "-fPIE", "-pie", "-rdynamic", "-Wl,-S", "-o"};
    link[k++] = zig;
    for (size_t i = 0; i < SDL_arraysize(first); i++)
        link[k++] = first[i];
    link[k++] = out;
    for (int i = 0; i < nparts; i++)
        link[k++] = objects[i];
    link[k++] = "-Wl,--whole-archive", link[k++] = rt, link[k++] = "-Wl,--no-whole-archive";
    link[k++] = sdl, link[k++] = "-Wl,-rpath,$ORIGIN/lib", link[k++] = "-L", link[k++] = stubs, link[k++] = "-lz";
    link[k++] = "-lm", link[k++] = "-ldl", link[k++] = "-pthread", link[k++] = "-Wl,--allow-shlib-undefined";
    link[k] = NULL;
    if (run(link) != 0) {
        say("Putting the program together failed", last_output);
        return 0;
    }
    /* the libraries it loads, beside it (the download may be moved or deleted) */
    static const char *const own[] = {"libSDL3.so.0", "libdxvk_d3d9.so.0"};
    for (size_t i = 0; i < SDL_arraysize(own); i++) {
        SDL_snprintf(a, sizeof a, "%s/lib/%s", bundle, own[i]);
        path(b, sizeof b, libs, own[i]);
        if (!copy_file(a, b)) {
            say("A library could not be copied", SDL_GetError());
            return 0;
        }
    }
    path(a, sizeof a, bin, "etm");
    path(b, sizeof b, bin, "VERSION");
    SDL_RemovePath(b);
    if (!SDL_RenamePath(out, a) || !SDL_SaveFile(b, version, SDL_strlen(version))) {
        say("The program could not be put in place", SDL_GetError());
        return 0;
    }
    remove_tree(build);                 /* (the C and the objects: not needed now) */
    set_progress(1);
    say("Ready to play", "The game is built. Its settings are in its own menus, under Options.");
    return 1;
}

static int SDLCALL setup_task(void *unused)
{
    (void)unused;
    int ok = 1;
    if (source[0])
        ok = install();
    if (ok)
        ok = build_game();
    task_ok = ok;
    task_done = 1;
    return 0;
}

static int built(void)
{
    char p[PATHN];
    path(p, sizeof p, user, "bin/VERSION");
    char *s = exists(p) ? read_text(p) : NULL;
    int ok = s && !SDL_strcmp(s, version);
    SDL_free(s);
    path(p, sizeof p, user, "bin/etm");
    return ok && exists(p) && game_installed();
}

/* The applications menu's entry: the built game itself, so it holds when the download is moved. */
static int add_to_menu(void)
{
    char dir[PATHN], p[PATHN], png[PATHN], text[3 * PATHN];
    const char *data = SDL_getenv("XDG_DATA_HOME");
    if (data && data[0] == '/')
        SDL_snprintf(dir, sizeof dir, "%s/applications", data);
    else
        SDL_snprintf(dir, sizeof dir, "%s/.local/share/applications", SDL_getenv("HOME"));
    make_dirs(dir);
    SDL_snprintf(p, sizeof p, "%s/../../../" NAME ".png", bundle);
    path(png, sizeof png, user, "bin/icon.png");
    copy_file(p, png);
    SDL_snprintf(p, sizeof p, "%s/" NAME ".desktop", dir);
    SDL_snprintf(text, sizeof text, "[Desktop Entry]\nType=Application\nName=" TITLE "\n"
                 "Comment=Enter the Matrix, rebuilt from your own copy\nExec=\"%s/bin/etm\"\nIcon=%s\nCategories=Game;\n"
                 "StartupWMClass=etm-native\nTerminal=false\n", user, png);
    return SDL_SaveFile(p, text, SDL_strlen(text));
}

/* the last line of the game's log that says why it stopped */
static int why_stopped(char *out, size_t n)
{
    char p[PATHN];
    path(p, sizeof p, user, "last-run.log");
    char *t = exists(p) ? read_text(p) : NULL, *save = NULL;
    out[0] = 0;
    for (char *l = t ? SDL_strtok_r(t, "\n", &save) : NULL; l; l = SDL_strtok_r(NULL, "\n", &save)) {
        char *f = SDL_strstr(l, "FATAL: ");
        if (f)
            SDL_strlcpy(out, f + 7, n);
    }
    SDL_free(t);
    return out[0] != 0;
}

/* Plays, and stays until the game ends (Steam and an AppImage both wait for this program). Returns the game's exit
   code; status and detail say what went wrong. */
static int play(int argc, char **argv)
{
    char bin[PATHN], log[PATHN], game[PATHN];
    path(bin, sizeof bin, user, "bin/etm");
    path(log, sizeof log, user, "last-run.log");
    path(game, sizeof game, user, "game");
    const char *args[64] = {bin, "--window", "--user", user, "--game", game, "--logfile", log};
    int k = 8;
    for (int i = 1; i < argc && k < 63; i++)
        if (SDL_strcmp(argv[i], "--setup"))
            args[k++] = argv[i];
    args[k] = NULL;
    SDL_RemovePath(log);                /* (what an earlier run said is not this one's) */
    SDL_Process *p = SDL_CreateProcess(args, false);
    int code = -1;
    if (!p) {
        say("The game could not be started", SDL_GetError());
        return -1;
    }
    SDL_WaitProcess(p, true, &code);
    SDL_DestroyProcess(p);
    char why[600], m[1000];
    if (code && (why_stopped(why, sizeof why) || code < 0)) {
        SDL_snprintf(m, sizeof m, "%s\n\nA report helps: please add last-run.log from %s", why[0] ? why : "It crashed.", user);
        say("The game stopped with an error", m);
    } else
        code = code > 0 && k == 8 ? 0 : code;       /* (the game's own exit code, without an error) */
    return code;
}

/* ------------------------------------------------------------------ finding a copy */
typedef struct { char *out; size_t n; int found; } FindCopy;

static SDL_EnumerationResult find_copy_cb(void *ud, const char *dir, const char *name)
{
    FindCopy *f = ud;
    char p[PATHN];
    if (!SDL_strcasestr(name, "matrix"))
        return SDL_ENUM_CONTINUE;
    SDL_snprintf(p, sizeof p, "%s%s", dir, name);
    if (!(ends_with(name, ".zip") && !is_dir(p)) && !has_game(p))
        return SDL_ENUM_CONTINUE;
    SDL_strlcpy(f->out, p, f->n);
    f->found = 1;
    return SDL_ENUM_SUCCESS;
}

static int detect(char *out, size_t n)
{
    static const char *const places[] = {"Downloads", "Downloads/Games", "Games", "Desktop", "Documents", "",
        ".wine/drive_c/Program Files (x86)/Atari", ".wine/drive_c/Program Files/Atari", ".wine/drive_c/Games"};
    const char *home = SDL_getenv("HOME");
    FindCopy f = {out, n, 0};
    for (size_t i = 0; home && i < SDL_arraysize(places) && !f.found; i++) {
        char d[PATHN];
        path(d, sizeof d, home, places[i]);
        if (is_dir(d))
            SDL_EnumerateDirectory(d, find_copy_cb, &f);
    }
    return f.found;
}

/* ------------------------------------------------------------------ drawing (SDL's own 8x8 font) */
static SDL_Window *win;
static SDL_Renderer *ren;
static float unit = 1;                  /* pixels per layout unit (the layout is 600 high) */

#define BACK 0x040a06
#define ROW 0x0c1c10
#define ROW_ON 0x14381c
#define ACCENT 0x48e070
#define BRIGHT 0xe8f4ea
#define DIM 0x8ea894
#define RED 0xff7a60

static void rect(float x, float y, float w, float h, Uint32 c)
{
    SDL_SetRenderDrawColor(ren, (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, 255);
    SDL_FRect r = {x * unit, y * unit, w * unit, h * unit};
    SDL_RenderFillRect(ren, &r);
}

static float scale(float size)
{
    return SDL_max(size * unit / 8.0f, 1.0f);
}

/* text at (x, y), size = the letters' height, cut to width; returns how wide it is */
static float text(float x, float y, float width, const char *s, float size, Uint32 c)
{
    float k = scale(size);
    size_t room = (size_t)SDL_max(width * unit / (8.0f * k), 1.0f), n = SDL_strlen(s);
    char t[512];
    SDL_strlcpy(t, s, SDL_min(room + 1, sizeof t));
    SDL_SetRenderScale(ren, k, k);
    SDL_SetRenderDrawColor(ren, (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, 255);
    SDL_RenderDebugText(ren, x * unit / k, y * unit / k, t);
    SDL_SetRenderScale(ren, 1, 1);
    return (float)SDL_min(n, room) * 8.0f * k / unit;
}

/* the same over several lines (at most max); returns how high it is */
static float text_wrapped(float x, float y, float width, const char *s, float size, Uint32 c, int max)
{
    int per = SDL_clamp((int)(width * unit / (8.0f * scale(size))), 8, 500);
    float y0 = y, line = scale(size) * 8.0f / unit * 1.45f;
    while (*s && max-- > 0) {
        int n = 0, cut = 0;
        while (s[n] && s[n] != '\n' && n < per) {
            if (s[n] == ' ')
                cut = n;
            n++;
        }
        if (s[n] && s[n] != '\n' && s[n] != ' ' && cut)
            n = cut;
        char t[512];
        SDL_strlcpy(t, s, (size_t)n + 1);
        text(x, y, width, t, size, c);
        y += line;
        s += n;
        if (*s == ' ' || *s == '\n')
            s++;
    }
    return y - y0;
}

/* ------------------------------------------------------------------ the pages: each a list of rows to choose from */
enum { P_WELCOME, P_BROWSE, P_WORK, P_DONE, P_ERROR, P_STOPPED };
enum { A_NONE, A_FOUND, A_BROWSE, A_PLAY, A_MENU, A_QUIT, A_BACK, A_GO_ON, A_REBUILD, A_OPEN };
#define MAXROWS 600
typedef struct { int act; char label[300]; char where[PATHN]; } Row;
static Row *rows;
static int nrows, sel, top, page = P_WELCOME, in_menu;
static SDL_FRect list_area;             /* where the rows are drawn, for the mouse */
static float row_h = 58;
static char found[PATHN], here[PATHN];  /* here: the folder shown ("": the places to start from) */

static void row(int act, const char *label, const char *where)
{
    if (nrows == MAXROWS)
        return;
    Row *r = &rows[nrows++];
    r->act = act;
    SDL_strlcpy(r->label, label, sizeof r->label);
    SDL_strlcpy(r->where, where ? where : "", sizeof r->where);
}

static SDL_EnumerationResult browse_cb(void *ud, const char *dir, const char *name)
{
    int want_dirs = *(int *)ud;
    char p[PATHN], l[300];
    if (name[0] == '.')
        return SDL_ENUM_CONTINUE;
    SDL_snprintf(p, sizeof p, "%s%s", dir, name);
    int d = is_dir(p);
    if (d != want_dirs || (!d && !ends_with(name, ".zip")))
        return SDL_ENUM_CONTINUE;
    SDL_snprintf(l, sizeof l, d ? "%s/" : "%s", name);
    row(A_OPEN, l, p);
    return SDL_ENUM_CONTINUE;
}

static int SDLCALL by_label(const void *a, const void *b)
{
    return SDL_strcasecmp(((const Row *)a)->label, ((const Row *)b)->label);
}

static void list(const char *dir)
{
    for (int d = 1; d >= 0; d--) {
        int first = nrows;
        SDL_EnumerateDirectory(dir, browse_cb, &d);
        SDL_qsort(rows + first, (size_t)(nrows - first), sizeof *rows, by_label);
    }
}

static void browse(const char *dir)
{
    page = P_BROWSE;
    SDL_strlcpy(here, dir, sizeof here);
    nrows = sel = top = 0;
    if (here[0]) {
        row(A_BACK, "..", NULL);
        list(here);
        sel = nrows > 1;
        return;
    }
    static const char *const places[] = {"Downloads", "Desktop", "Games", "Documents"};
    const char *home = SDL_getenv("HOME"), *me = SDL_getenv("USER");
    char p[PATHN];
    for (size_t i = 0; home && i < SDL_arraysize(places); i++) {
        path(p, sizeof p, home, places[i]);
        if (is_dir(p))
            row(A_OPEN, places[i], p);
    }
    if (home)
        row(A_OPEN, "Home folder", home);
    static const char *const media[] = {"/run/media", "/media", "/mnt"};       /* memory cards and other drives */
    for (size_t i = 0; i < SDL_arraysize(media); i++) {
        path(p, sizeof p, media[i], me ? me : "");
        list(me && is_dir(p) ? p : media[i]);
    }
    row(A_OPEN, "All files", "/");
    row(A_BACK, "Back", NULL);
}

static void show(int p)
{
    page = p;
    nrows = sel = top = 0;
    switch (p) {
    case P_WELCOME:
        if (found[0])
            row(A_FOUND, "Use the copy found here", NULL);
        row(A_BROWSE, "Choose where your copy is", NULL);
        row(A_QUIT, "Quit", NULL);
        break;
    case P_DONE:
        row(A_PLAY, "Play", NULL);
        row(A_MENU, in_menu ? "Added to the applications menu" : "Add it to the applications menu", NULL);
        row(A_QUIT, "Quit", NULL);
        break;
    case P_ERROR:
        if (can_go_on)
            row(A_GO_ON, "Go on without those files", NULL);
        row(A_BACK, "Back", NULL);
        row(A_QUIT, "Quit", NULL);
        break;
    case P_STOPPED:
        row(A_PLAY, "Play again", NULL);
        row(A_REBUILD, "Build the game again", NULL);
        row(A_QUIT, "Quit", NULL);
        break;
    }
}

static void begin(const char *from, int missing_ok)
{
    SDL_strlcpy(source, from, sizeof source);
    allow_missing = missing_ok;
    can_go_on = 0;
    show(P_WORK);
    say("Starting", "");
    task_done = 0;
    task_ok = 1;
    SDL_DetachThread(SDL_CreateThread(setup_task, "setup", NULL));
}

static void back(void)
{
    if (page == P_BROWSE && here[0]) {
        const char *home = SDL_getenv("HOME");
        char *s = SDL_strrchr(here, '/');
        if (!s || s == here || (home && !SDL_strcmp(here, home)))
            browse("");
        else {
            char up[PATHN], was[PATHN];
            SDL_strlcpy(was, here, sizeof was);
            *s = 0;
            SDL_strlcpy(up, here, sizeof up);
            browse(up);
            for (int i = 0; i < nrows; i++)     /* (on the folder it came from) */
                if (!SDL_strcmp(rows[i].where, was))
                    sel = i;
        }
    } else if (page == P_BROWSE || page == P_ERROR)
        show(P_WELCOME);
}

static void draw(void)
{
    int ww, wh;
    SDL_GetCurrentRenderOutputSize(ren, &ww, &wh);
    unit = (float)wh / 600.0f;
    float W = (float)ww / unit, x = 48, w = W - 96, y = 100;
    SDL_SetRenderDrawColor(ren, BACK >> 16, (BACK >> 8) & 255, BACK & 255, 255);
    SDL_RenderClear(ren);
    rect(0, 0, W, 5, ACCENT);
    float tw = text(x, 36, w, TITLE, 24, ACCENT);
    text(x + tw + 16, 45, SDL_max(w - tw - 16, 1), release, 14, DIM);
    char st[256], de[1024];
    SDL_LockMutex(lock);
    SDL_strlcpy(st, status, sizeof st);
    SDL_strlcpy(de, detail, sizeof de);
    double pr = progress;
    SDL_UnlockMutex(lock);
    row_h = page == P_BROWSE ? 38 : 58;
    int fit = nrows;
    if (page == P_WELCOME) {
        y += text_wrapped(x, y, w, "Enter the Matrix, rebuilt for today's computers from your own copy of the PC game: "
                          "version 1.2, as in the 2004 repack, in a folder or a .zip. This checks your copy, then builds the game "
                          "from it on this computer. That happens once.", 16, BRIGHT, 8) + 14;
        if (found[0]) {
            char m[PATHN + 16];
            SDL_snprintf(m, sizeof m, "Found: %s", found);
            text_wrapped(x, y, w, m, 14, ACCENT, 3);
        }
    } else if (page == P_BROWSE) {
        const char *t = here[0] ? here : "Where is your copy? Choose its folder, or its .zip";
        size_t room = (size_t)(w * unit / (8.0f * scale(16))), n = SDL_strlen(t);
        text(x, y, w, n > room ? t + (n - room) : t, 16, BRIGHT);       /* (a long path: its end) */
        fit = (int)((600 - y - 60) / row_h);
    } else {
        text(x, y, w, page == P_WORK && stopping ? "Stopping" : st, 22, page == P_ERROR || page == P_STOPPED ? RED : BRIGHT);
        text_wrapped(x, y + 42, w, de, 14, DIM, page == P_WORK ? 6 : 10);
        if (page == P_WORK) {
            rect(x, 300, w, 14, ROW);
            float t = (float)(SDL_GetTicks() % 1800) / 1800.0f;
            if (pr >= 0)
                rect(x, 300, w * (float)SDL_min(pr, 1.0), 14, ACCENT);
            else
                rect(x + (w - 120) * t, 300, 120, 14, ACCENT);
            text(x, 330, w, "You can leave this running. Closing the window stops it.", 12, DIM);
        }
    }
    sel = SDL_clamp(sel, 0, SDL_max(nrows - 1, 0));
    top = SDL_clamp(top, sel - fit + 1, sel);
    top = SDL_clamp(top, 0, SDL_max(nrows - fit, 0));
    int n = SDL_min(nrows - top, fit);
    y = page == P_BROWSE ? y + 34 : 600 - row_h * (float)n - 22;
    list_area = (SDL_FRect){x, y, w, row_h * (float)n};
    for (int i = 0; i < n; i++, y += row_h) {
        int on = top + i == sel;
        float h = row_h - 6;
        rect(x, y, w, h, on ? ROW_ON : ROW);
        if (on)
            rect(x, y, 5, h, ACCENT);
        text(x + 22, y + (h - 16) / 2, w - 40, rows[top + i].label, 16, on ? ACCENT : BRIGHT);
    }
    if (page == P_BROWSE && nrows > fit)
        rect(x + w + 8, list_area.y + list_area.h * (float)top / (float)nrows, 4, list_area.h * (float)fit / (float)nrows, DIM);
    SDL_RenderPresent(ren);
}

/* ------------------------------------------------------------------ main */
static void find_folders(void)
{
    const char *b = SDL_getenv("ETM_BUNDLE"), *u = SDL_getenv("ETM_USER");
    if (b)
        SDL_strlcpy(bundle, b, sizeof bundle);
    else
        SDL_snprintf(bundle, sizeof bundle, "%s../lib/" NAME, SDL_GetBasePath());
    if (u)
        SDL_strlcpy(user, u, sizeof user);
    else
        SDL_snprintf(user, sizeof user, "%s/.local/share/etm-native", SDL_getenv("HOME") ? SDL_getenv("HOME") : ".");
    make_dirs(user);
    char p[PATHN];
    path(p, sizeof p, bundle, "VERSION");
    char *v = read_text(p);
    SDL_strlcpy(version, v ? v : "unknown", sizeof version);
    SDL_free(v);
    version[strcspn(version, "\r\n")] = 0;
    const char *r = SDL_strrchr(version, '|');
    if (r)
        SDL_strlcpy(release, r + 1, sizeof release);
}

static int open_window(void)
{
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        SDL_Log("SDL: %s", SDL_GetError());
        return 0;
    }
    win = SDL_CreateWindow(TITLE, 1000, 600, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    ren = win ? SDL_CreateRenderer(win, NULL) : NULL;
    if (!ren) {
        SDL_Log("SDL: %s", SDL_GetError());
        return 0;
    }
    SDL_SetRenderVSync(ren, 1);
    return 1;
}

static void close_window(void)
{
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
}

/* ETM_LAUNCHER_TEST="up;down;a;b;shot:FILE;wait;close;quit": the window driven for a test, a step every ten frames,
   as controller buttons ("wait": until the setup has ended). Returns 1 to quit. */
static int test_step(void)
{
    static const char *at;
    static int frames;
    if (!at)                            /* (a copy: SDL_Quit takes SDL's with it) */
        at = SDL_strdup(SDL_getenv("ETM_LAUNCHER_TEST") ? SDL_getenv("ETM_LAUNCHER_TEST") : "");
    if (!at || !*at || ++frames % 10)
        return 0;
    char step[PATHN];
    size_t n = strcspn(at, ";");
    SDL_strlcpy(step, at, SDL_min(n + 1, sizeof step));
    if (!SDL_strcmp(step, "wait") && page == P_WORK)
        return 0;
    at += n + (at[n] == ';');
    static const struct { const char *n; int b; } keys[] = {{"up", SDL_GAMEPAD_BUTTON_DPAD_UP},
        {"down", SDL_GAMEPAD_BUTTON_DPAD_DOWN}, {"a", SDL_GAMEPAD_BUTTON_SOUTH}, {"b", SDL_GAMEPAD_BUTTON_EAST}};
    for (size_t i = 0; i < SDL_arraysize(keys); i++)
        if (!SDL_strcmp(step, keys[i].n)) {
            SDL_Event e = {0};
            e.gbutton.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            e.gbutton.button = (Uint8)keys[i].b;
            SDL_PushEvent(&e);
        }
    if (!SDL_strncmp(step, "shot:", 5)) {
        SDL_Surface *s = SDL_RenderReadPixels(ren, NULL);
        if (s)
            SDL_SaveBMP(s, step + 5);
        SDL_DestroySurface(s);
    }
    if (!SDL_strcmp(step, "close")) {
        SDL_Event e = {.type = SDL_EVENT_QUIT};
        SDL_PushEvent(&e);
    }
    return !SDL_strcmp(step, "quit");
}

/* the window until the player quits (0) or plays (1) */
static int window(void)
{
    for (;;) {
        SDL_Event e;
        int act = 0, move = 0;
        while (SDL_PollEvent(&e)) {
            SDL_ConvertEventToRenderCoordinates(ren, &e);
            switch (e.type) {
            case SDL_EVENT_QUIT:
                if (page != P_WORK)
                    return 0;
                stopping = 1;
                break;
            case SDL_EVENT_GAMEPAD_ADDED: SDL_OpenGamepad(e.gdevice.which); break;
            case SDL_EVENT_KEY_DOWN:
                if (e.key.key == SDLK_UP) move--;
                else if (e.key.key == SDLK_DOWN) move++;
                else if (e.key.key == SDLK_PAGEUP) move -= 10;
                else if (e.key.key == SDLK_PAGEDOWN) move += 10;
                else if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER || e.key.key == SDLK_SPACE) act = !e.key.repeat;
                else if (e.key.key == SDLK_ESCAPE || e.key.key == SDLK_BACKSPACE) back();
                break;
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                if (e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP) move--;
                else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN) move++;
                else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) move -= 10;
                else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) move += 10;
                else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH || e.gbutton.button == SDL_GAMEPAD_BUTTON_START) act = 1;
                else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) back();
                break;
            case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
                    static int held;
                    int d = e.gaxis.value < -20000 ? -1 : e.gaxis.value > 20000 ? 1 : 0;
                    if (d && !held)
                        move += d;
                    held = d;
                }
                break;
            case SDL_EVENT_MOUSE_WHEEL: move -= (int)e.wheel.y; break;
            case SDL_EVENT_MOUSE_MOTION:
            case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                int press = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                SDL_FPoint m = {(press ? e.button.x : e.motion.x) / unit, (press ? e.button.y : e.motion.y) / unit};
                if (nrows && SDL_PointInRectFloat(&m, &list_area)) {
                    sel = SDL_min(top + (int)((m.y - list_area.y) / row_h), nrows - 1);
                    act |= press && e.button.button == SDL_BUTTON_LEFT;
                }
                break;
            }
            case SDL_EVENT_DROP_FILE:           /* (a folder or .zip dropped on the window) */
                if (page != P_WORK && e.drop.data)
                    begin(e.drop.data, 0);
                break;
            }
        }
        if (move)
            sel = SDL_clamp(sel + move, 0, SDL_max(nrows - 1, 0));
        if (act && nrows) {
            Row r = rows[sel];
            switch (r.act) {
            case A_FOUND: begin(found, 0); break;
            case A_BROWSE: browse(""); break;
            case A_OPEN:
                if (!is_dir(r.where) || has_game(r.where))
                    begin(r.where, 0);
                else
                    browse(r.where);
                break;
            case A_GO_ON: {
                char again[PATHN];
                SDL_strlcpy(again, source, sizeof again);
                begin(again, 1);
                break;
            }
            case A_REBUILD: begin("", 0); break;
            case A_BACK: back(); break;
            case A_MENU:
                if (!in_menu) {
                    in_menu = add_to_menu();
                    if (!in_menu)
                        say("The menu entry could not be made", SDL_GetError());
                    show(P_DONE);
                    sel = 1;
                }
                break;
            case A_PLAY: return 1;
            case A_QUIT: return 0;
            }
        }
        if (page == P_WORK && task_done) {
            if (stopping)
                return 0;
            show(task_ok ? P_DONE : P_ERROR);
        }
        draw();
        if (test_step())
            return 0;
    }
}

int main(int argc, char **argv)
{
    int force = 0, no_launch = 0;
    const char *from = NULL;
    lock = SDL_CreateMutex();
    rows = SDL_calloc(MAXROWS, sizeof *rows);
    find_folders();
    for (int i = 1; i < argc; i++) {
        if (!SDL_strcmp(argv[i], "--setup"))
            force = 1;
        else if (!SDL_strcmp(argv[i], "--setup-from") && i + 1 < argc)
            from = argv[++i];
        else if (!SDL_strcmp(argv[i], "--allow-missing"))
            allow_missing = 1;
        else if (!SDL_strcmp(argv[i], "--no-launch"))
            no_launch = 1;
        else if (!SDL_strcmp(argv[i], "--find")) {
            if (!detect(found, sizeof found))
                return 1;
            puts(found);
            return 0;
        }
    }
    if (from) {                         /* in the terminal */
        headless = 1;
        SDL_strlcpy(source, from, sizeof source);
        setup_task(NULL);
        if (!task_ok)
            return 1;
        return no_launch ? 0 : play(1, argv);
    }
    if (!force && built()) {
        int code = play(argc, argv);
        if (!code || argc > 1)
            return code;
        show(P_STOPPED);
    } else if (!force && game_installed())
        begin("", 0);                   /* (a new download, the files are there: it builds at once) */
    else {
        detect(found, sizeof found);
        show(P_WELCOME);
    }
    while (open_window()) {
        int again = window();
        close_window();
        if (!again || !play(1, argv))
            return 0;
        show(P_STOPPED);
    }
    return 1;
}
