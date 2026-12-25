#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifdef __APPLE__
#include <GLUT/glut.h>
#else
#include <GL/glut.h>
#endif
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>
#include <iterator>
#include <algorithm>

// Необязательно: если рядом лежит stb_image.h (https://github.com/nothings/stb),
// то в .mtl можно использовать текстуры PNG/JPG. Без него поддерживаются TGA и BMP.
#if defined(__has_include)
#  if __has_include("stb_image.h")
#    define STB_IMAGE_IMPLEMENTATION
#    include "stb_image.h"
#    define HAVE_STB 1
#  endif
#endif

static const float PI = 3.14159265358979f;
static inline float rad(float d) { return d * PI / 180.f; }
static inline float deg(float r) { return r * 180.f / PI; }
static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

// ------------------------------------------------------------------ состояние
static int   winW = 1280, winH = 720;
static bool  night = true, paused = false, showHelp = true, spotOn = true;
static bool  keys[256] = {false}, sp[256] = {false};
static float simTime = 0.f;
static bool  g_glow = false;     // режим построения списка «свечения окон»
static float g_cell = 100.f;     // максимальный размер ячейки разбиения граней
static GLUquadric* Q;
static GLuint texFacade, texFacadeGlow, texRoad, texGround, texMetal, texGrass, texAsphalt;
static GLuint listCity, listCityGlow, listTrack;

// корабль
static float shipX = 0.f, shipY = 62.f, shipZ = 70.f, shipYaw = -90.f;
static float speed = 0.f, vy = 0.f, roll = 0.f, pitch = 0.f;
// камера
static float camHeading = -90.f, camYawOff = 0.f, camPitch = 16.f, camDist = 16.f;
static bool  dragging = false;
static int   lastX = 0, lastY = 0;

// ------------------------------------------------------------------ ГСЧ
static unsigned g_rnd = 1234567u;
static float frand() { g_rnd = g_rnd * 1664525u + 1013904223u; return ((g_rnd >> 8) & 0xFFFF) / 65535.f; }
static float frange(float a, float b) { return a + (b - a) * frand(); }

// ------------------------------------------------------------------ текстуры
struct Img {
    int w, h; std::vector<unsigned char> d;
    Img(int W, int H) : w(W), h(H), d(W * H * 3, 0) {}
    void set(int x, int y, int r, int g, int b) {
        x = (x % w + w) % w; y = (y % h + h) % h;
        unsigned char* p = &d[(y * w + x) * 3];
        p[0] = (unsigned char)clampf((float)r, 0, 255);
        p[1] = (unsigned char)clampf((float)g, 0, 255);
        p[2] = (unsigned char)clampf((float)b, 0, 255);
    }
};

static GLuint upload(const Img& im) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gluBuild2DMipmaps(GL_TEXTURE_2D, 3, im.w, im.h, GL_RGB, GL_UNSIGNED_BYTE, im.d.data());
    return t;
}

// фасад здания 8x8 окон + отдельная текстура «свечения» горящих окон
static void makeFacade() {
    Img a(128, 128), g(128, 128);
    g_rnd = 42;
    for (int cy = 0; cy < 8; cy++)
        for (int cx = 0; cx < 8; cx++) {
            bool lit = frand() < 0.45f;
            float c = frand();
            int wr = 255, wg = 220, wb = 140;
            if (c < 0.3f) { wr = 150; wg = 230; wb = 255; }
            else if (c > 0.92f) { wr = 255; wg = 110; wb = 220; }
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    int px = cx * 16 + x, py = cy * 16 + y;
                    int n = (int)(frand() * 10);
                    bool win = x >= 3 && x < 13 && y >= 4 && y < 14;
                    if (win) {
                        if (lit) { a.set(px, py, wr * 9 / 10, wg * 9 / 10, wb * 9 / 10); g.set(px, py, wr, wg, wb); }
                        else { int sh = 40 + y * 3; a.set(px, py, 20 + n, 40 + sh / 2 + n, 70 + sh); g.set(px, py, 0, 0, 0); }
                    } else {
                        int base = (y == 0 || y == 15) ? 38 : 52;
                        a.set(px, py, base + n, base + 6 + n, base + 18 + n); g.set(px, py, 0, 0, 0);
                    }
                }
        }
    texFacade = upload(a); texFacadeGlow = upload(g);
}

static void makeRoad() {
    Img a(128, 128); g_rnd = 7;
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            int v = 52 + (int)(frand() * 14);
            int r = v, g = v, b = v + 6;
            if (x >= 61 && x <= 66 && (y % 64) < 36) { r = 235; g = 205; b = 60; }
            if ((x >= 4 && x <= 6) || (x >= 121 && x <= 123)) { r = 200; g = 230; b = 255; }
            a.set(x, y, r, g, b);
        }
    texRoad = upload(a);
}

static void makeAsphalt() {
    Img a(32, 32); g_rnd = 9;
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) { int v = 52 + (int)(frand() * 14); a.set(x, y, v, v, v + 6); }
    texAsphalt = upload(a);
}

static void makeGround() {
    Img a(64, 64); g_rnd = 11;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int v = 78 + (int)(frand() * 10);
        if (x % 32 < 2 || y % 32 < 2) v = 125;
        a.set(x, y, v, v + 3, v + 12);
    }
    texGround = upload(a);
}

static void makeMetal() {
    Img a(64, 64); g_rnd = 13;
    for (int y = 0; y < 64; y++) {
        int row = 150 + (int)(frand() * 22);
        for (int x = 0; x < 64; x++) {
            int v = row + (int)(frand() * 8);
            if (x % 32 == 0 || y % 32 == 0) v = 85;
            if ((x % 32 == 4 || x % 32 == 28) && (y % 32 == 4 || y % 32 == 28)) v = 60;
            a.set(x, y, v, v + 3, v + 10);
        }
    }
    texMetal = upload(a);
}

static void makeGrass() {
    Img a(64, 64); g_rnd = 17;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int n = (int)(frand() * 22);
        a.set(x, y, 35 + n / 2, 100 + n, 50 + n / 2);
    }
    texGrass = upload(a);
}

// ------------------------------------------------------------------ примитивы
static void tex(GLuint t) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, t); }
static void noTex() { glDisable(GL_TEXTURE_2D); }
static void mat(float r, float g, float b, float spec = 0.f, float shin = 20.f) {
    glColor3f(r, g, b);
    GLfloat s[4] = {spec, spec, spec, 1};
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, s);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shin);
}
static void emit(float r, float g, float b) { GLfloat e[4] = {r, g, b, 1}; glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, e); }

// плоская грань, разбитая на ячейки (для корректного попиксельно-подобного света)
static void patch(const float p[3], const float a[3], const float b[3], const float n[3], float tu, float tv) {
    float la = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    float lb = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    int nx = std::max(1, (int)ceilf(la / g_cell)), ny = std::max(1, (int)ceilf(lb / g_cell));
    glNormal3fv(n);
    glBegin(GL_QUADS);
    for (int i = 0; i < nx; i++)
        for (int j = 0; j < ny; j++) {
            float u0 = (float)i / nx, u1 = (float)(i + 1) / nx, v0 = (float)j / ny, v1 = (float)(j + 1) / ny;
            float uu[4] = {u0, u1, u1, u0}, vv[4] = {v0, v0, v1, v1};
            for (int k = 0; k < 4; k++) {
                glTexCoord2f(uu[k] * tu, vv[k] * tv);
                glVertex3f(p[0] + a[0] * uu[k] + b[0] * vv[k],
                           p[1] + a[1] * uu[k] + b[1] * vv[k],
                           p[2] + a[2] * uu[k] + b[2] * vv[k]);
            }
        }
    glEnd();
}

// параллелепипед с центром в начале координат; tu,tv — размер одного тайла текстуры в ед. мира
static void box(float w, float h, float d, float tu = 8, float tv = 8, bool sides = true, bool caps = true) {
    float x = w / 2, y = h / 2, z = d / 2;
    if (sides) {
        { float p[3] = {-x, -y, z},  a[3] = {2 * x, 0, 0},  b[3] = {0, 2 * y, 0}, n[3] = {0, 0, 1};  patch(p, a, b, n, w / tu, h / tv); }
        { float p[3] = {x, -y, -z},  a[3] = {-2 * x, 0, 0}, b[3] = {0, 2 * y, 0}, n[3] = {0, 0, -1}; patch(p, a, b, n, w / tu, h / tv); }
        { float p[3] = {x, -y, z},   a[3] = {0, 0, -2 * z}, b[3] = {0, 2 * y, 0}, n[3] = {1, 0, 0};  patch(p, a, b, n, d / tu, h / tv); }
        { float p[3] = {-x, -y, -z}, a[3] = {0, 0, 2 * z},  b[3] = {0, 2 * y, 0}, n[3] = {-1, 0, 0}; patch(p, a, b, n, d / tu, h / tv); }
    }
    if (caps) {
        { float p[3] = {-x, y, z},   a[3] = {2 * x, 0, 0},  b[3] = {0, 0, -2 * z}, n[3] = {0, 1, 0};  patch(p, a, b, n, w / tu, d / tv); }
        { float p[3] = {-x, -y, -z}, a[3] = {2 * x, 0, 0},  b[3] = {0, 0, 2 * z},  n[3] = {0, -1, 0}; patch(p, a, b, n, w / tu, d / tv); }
    }
}

static void sph(float rx, float ry, float rz, int sl = 24, int st = 16, float su = 1, float sv = 1) {
    glMatrixMode(GL_TEXTURE); glPushMatrix(); glScalef(su, sv, 1); glMatrixMode(GL_MODELVIEW);
    glPushMatrix(); glScalef(rx, ry, rz); gluSphere(Q, 1, sl, st); glPopMatrix();
    glMatrixMode(GL_TEXTURE); glPopMatrix(); glMatrixMode(GL_MODELVIEW);
}

// цилиндр вдоль оси Y (от 0 до h)
static void cylY(float r1, float r2, float h, float su = 1, float sv = 1, int sl = 24, bool capTop = false) {
    glMatrixMode(GL_TEXTURE); glPushMatrix(); glScalef(su, sv, 1); glMatrixMode(GL_MODELVIEW);
    glPushMatrix(); glRotatef(-90, 1, 0, 0);
    gluCylinder(Q, r1, r2, h, sl, 1);
    if (capTop) { glTranslatef(0, 0, h); gluDisk(Q, 0, r2, sl, 1); }
    glPopMatrix();
    glMatrixMode(GL_TEXTURE); glPopMatrix(); glMatrixMode(GL_MODELVIEW);
}

// ------------------------------------------------------------------ загрузка моделей .obj / .mtl
//  Поддержка: v, vt, vn, f (в т.ч. n-угольники, отрицательные индексы), mtllib, usemtl;
//  в .mtl: newmtl, Kd, map_Kd (TGA/BMP, а с stb_image.h ещё PNG/JPG).
//  Модель масштабируется до заданного размера и центрируется; "перёд" модели — ось +X.
//  Файлы ищутся в models/, рядом с exe, в ../models/ и ../../models/. Все модели обязательны.
struct ObjMat {
    std::string name, mapKd; float kd[3]; GLuint tex;
    ObjMat() : tex(0) { kd[0] = kd[1] = kd[2] = 0.8f; }
};
struct ObjGroup { int mat; std::vector<float> d; ObjGroup() : mat(-1) {} };   // d: x y z nx ny nz u v
struct ObjModel {
    bool ok, crisp; float rotY, mn[3], mx[3]; GLuint list; std::string dir;   // crisp: текстура-палитра без сглаживания
    std::vector<ObjMat> mats; std::vector<ObjGroup> groups;
    ObjModel() : ok(false), crisp(false), rotY(0), list(0) { for (int i = 0; i < 3; i++) { mn[i] = 1e30f; mx[i] = -1e30f; } }
};
static ObjModel mShip, mCar, mCar2, mDrone, mTree;

static std::string trimStr(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"); if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n"); return s.substr(a, b - a + 1);
}
static std::string dirOf(const std::string& p) { size_t i = p.find_last_of("/\\"); return i == std::string::npos ? "" : p.substr(0, i + 1); }

static bool readFile(const std::string& p, std::vector<unsigned char>& b) {
    std::ifstream f(p.c_str(), std::ios::binary); if (!f) return false;
    b.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !b.empty();
}

static bool decodeTGA(const std::vector<unsigned char>& b, Img& out) {
    if (b.size() < 18) return false;
    int idLen = b[0], cmap = b[1], type = b[2], w = b[12] | (b[13] << 8), h = b[14] | (b[15] << 8), bpp = b[16], desc = b[17];
    if (cmap != 0 || (type != 2 && type != 10) || (bpp != 24 && bpp != 32) || w <= 0 || h <= 0) return false;
    size_t bytes = bpp / 8, pos = 18 + idLen, total = (size_t)w * h * bytes, n = 0;
    std::vector<unsigned char> px(total);
    if (type == 2) {
        if (b.size() < pos + total) return false;
        memcpy(&px[0], &b[pos], total);
    } else {
        while (n < total) {
            if (pos >= b.size()) return false;
            int c = b[pos++], cnt = (c & 127) + 1;
            if (c & 128) {
                if (pos + bytes > b.size()) return false;
                for (int i = 0; i < cnt && n < total; i++) { memcpy(&px[n], &b[pos], bytes); n += bytes; }
                pos += bytes;
            } else {
                size_t len = (size_t)cnt * bytes; if (pos + len > b.size()) return false;
                size_t take = std::min(len, total - n); memcpy(&px[n], &b[pos], take); n += take; pos += len;
            }
        }
    }
    out = Img(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const unsigned char* p = &px[((size_t)y * w + x) * bytes];
            out.set(x, (desc & 0x20) ? (h - 1 - y) : y, p[2], p[1], p[0]);
        }
    return true;
}

static bool decodeBMP(const std::vector<unsigned char>& b, Img& out) {
    if (b.size() < 54 || b[0] != 'B' || b[1] != 'M') return false;
    #define RD32(o) ((int)(b[o] | (b[(o) + 1] << 8) | (b[(o) + 2] << 16) | ((unsigned)b[(o) + 3] << 24)))
    int off = RD32(10), w = RD32(18), h = RD32(22), bpp = b[28] | (b[29] << 8), comp = RD32(30);
    #undef RD32
    bool topDown = h < 0; if (topDown) h = -h;
    if (w <= 0 || h <= 0 || (bpp != 24 && bpp != 32) || (comp != 0 && !(comp == 3 && bpp == 32))) return false;
    size_t rowSize = (size_t)((w * bpp + 31) / 32) * 4, bytes = bpp / 8;
    if (b.size() < (size_t)off + rowSize * h) return false;
    out = Img(w, h);
    for (int r = 0; r < h; r++)
        for (int x = 0; x < w; x++) {
            const unsigned char* p = &b[(size_t)off + rowSize * r + (size_t)x * bytes];
            out.set(x, topDown ? (h - 1 - r) : r, p[2], p[1], p[0]);
        }
    return true;
}

static GLuint loadTexFile(std::string p, bool crisp = false) {
    for (size_t i = 0; i < p.size(); i++) if (p[i] == '\\') p[i] = '/';
    size_t dot = p.find_last_of('.');
    std::string ext = dot == std::string::npos ? "" : p.substr(dot);
    for (size_t i = 0; i < ext.size(); i++) ext[i] = (char)tolower((unsigned char)ext[i]);
    Img im(1, 1); bool ok = false;
    if (ext == ".tga" || ext == ".bmp") {
        std::vector<unsigned char> b;
        if (readFile(p, b)) ok = (ext == ".tga") ? decodeTGA(b, im) : decodeBMP(b, im);
    } else {
#ifdef HAVE_STB
        stbi_set_flip_vertically_on_load(1);
        int w, h, n; unsigned char* d = stbi_load(p.c_str(), &w, &h, &n, 3);
        if (d) { im = Img(w, h); memcpy(&im.d[0], d, (size_t)w * h * 3); stbi_image_free(d); ok = true; }
#endif
    }
    if (!ok) { printf("[obj] texture not loaded: %s (use TGA/BMP, or put stb_image.h next to main.cpp for PNG/JPG)\n", p.c_str()); return 0; }
    GLuint t = upload(im);
    if (crisp) {   // палитра цветов: без мипмапов и интерполяции, иначе цвета «плывут»
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    return t;
}

static void mtlParse(const std::string& path, std::vector<ObjMat>& mats) {
    std::ifstream f(path.c_str()); if (!f) return;
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream s(line); std::string k; s >> k;
        if (k == "newmtl") { ObjMat m; s >> m.name; mats.push_back(m); }
        else if (!mats.empty()) {
            ObjMat& m = mats.back();
            if (k == "Kd") s >> m.kd[0] >> m.kd[1] >> m.kd[2];
            else if (k == "map_Kd") { std::string tok; while (s >> tok) m.mapKd = tok; }   // последний токен — имя файла
        }
    }
}

static void faceTok(const std::string& t, int& a, int& b, int& c) {   // v, v/t, v/t/n, v//n
    a = b = c = 0;
    size_t p1 = t.find('/'); a = atoi(t.substr(0, p1).c_str());
    if (p1 == std::string::npos) return;
    size_t p2 = t.find('/', p1 + 1);
    if (p2 == std::string::npos) { b = atoi(t.substr(p1 + 1).c_str()); return; }
    if (p2 > p1 + 1) b = atoi(t.substr(p1 + 1, p2 - p1 - 1).c_str());
    c = atoi(t.substr(p2 + 1).c_str());
}
static int resolveIdx(int i, size_t n) {
    if (i > 0) return i <= (int)n ? i - 1 : -1;
    if (i < 0) return (int)n + i >= 0 ? (int)n + i : -1;
    return -1;
}

// разбор файла без OpenGL (текстуры загружаются позже, в objBuild)
static bool objParse(const std::string& path, ObjModel& M) {
    std::ifstream f(path.c_str()); if (!f) return false;
    std::vector<float> P, T, N; std::map<int, int> gi; int cur = -1;
    M.dir = dirOf(path);
    std::string line;
    while (std::getline(f, line)) {
        line = trimStr(line); if (line.empty() || line[0] == '#') continue;
        std::istringstream s(line); std::string k; s >> k;
        if (k == "v") { float x, y, z; if (s >> x >> y >> z) { P.push_back(x); P.push_back(y); P.push_back(z); } }
        else if (k == "vt") { float u = 0, v = 0; s >> u >> v; T.push_back(u); T.push_back(v); }
        else if (k == "vn") { float x = 0, y = 0, z = 0; s >> x >> y >> z; N.push_back(x); N.push_back(y); N.push_back(z); }
        else if (k == "mtllib") { std::string rest; std::getline(s, rest); mtlParse(M.dir + trimStr(rest), M.mats); }
        else if (k == "usemtl") { std::string nm; s >> nm; cur = -1; for (size_t i = 0; i < M.mats.size(); i++) if (M.mats[i].name == nm) cur = (int)i; }
        else if (k == "f") {
            int vi[64], ti[64], ni[64], n = 0; std::string tok;
            while (n < 64 && (s >> tok)) {
                int a, b, c; faceTok(tok, a, b, c);
                vi[n] = resolveIdx(a, P.size() / 3); ti[n] = resolveIdx(b, T.size() / 2); ni[n] = resolveIdx(c, N.size() / 3); n++;
            }
            bool bad = n < 3; for (int i = 0; i < n; i++) if (vi[i] < 0) bad = true;
            if (bad) continue;
            std::map<int, int>::iterator it = gi.find(cur); int g;
            if (it == gi.end()) { g = (int)M.groups.size(); gi[cur] = g; ObjGroup G; G.mat = cur; M.groups.push_back(G); }
            else g = it->second;
            for (int i = 1; i + 1 < n; i++) {
                int id[3] = {0, i, i + 1};
                const float* p0 = &P[vi[0] * 3]; const float* p1 = &P[vi[i] * 3]; const float* p2 = &P[vi[i + 1] * 3];
                float e1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]}, e2[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
                float fn[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
                float l = sqrtf(fn[0] * fn[0] + fn[1] * fn[1] + fn[2] * fn[2]);
                if (l > 1e-12f) { fn[0] /= l; fn[1] /= l; fn[2] /= l; } else { fn[0] = 0; fn[1] = 1; fn[2] = 0; }
                for (int c = 0; c < 3; c++) {
                    int q = id[c]; const float* p = &P[vi[q] * 3];
                    float nx = fn[0], ny = fn[1], nz = fn[2], u = 0, v = 0;
                    if (ni[q] >= 0) { nx = N[ni[q] * 3]; ny = N[ni[q] * 3 + 1]; nz = N[ni[q] * 3 + 2]; }
                    if (ti[q] >= 0) { u = T[ti[q] * 2]; v = T[ti[q] * 2 + 1]; }
                    float vert[8] = {p[0], p[1], p[2], nx, ny, nz, u, v};
                    M.groups[g].d.insert(M.groups[g].d.end(), vert, vert + 8);
                    for (int a = 0; a < 3; a++) { M.mn[a] = std::min(M.mn[a], p[a]); M.mx[a] = std::max(M.mx[a], p[a]); }
                }
            }
        }
    }
    return !M.groups.empty();
}

// создание display list: масштаб до size, центр по XZ, по Y — низ на нуле (anchorBottom) или центр
static void objBuild(ObjModel& M, float size, bool anchorBottom) {
    for (size_t i = 0; i < M.mats.size(); i++)
        if (!M.mats[i].mapKd.empty()) M.mats[i].tex = loadTexFile(M.dir + M.mats[i].mapKd, M.crisp);
    float ext = std::max(M.mx[0] - M.mn[0], std::max(M.mx[1] - M.mn[1], M.mx[2] - M.mn[2]));
    if (ext <= 0) ext = 1;
    float s = size / ext, cx = (M.mn[0] + M.mx[0]) / 2, cz = (M.mn[2] + M.mx[2]) / 2;
    float cy = anchorBottom ? M.mn[1] : (M.mn[1] + M.mx[1]) / 2;
    M.list = glGenLists(1);
    glNewList(M.list, GL_COMPILE);
    emit(0, 0, 0);
    glPushMatrix(); glScalef(s, s, s); glTranslatef(-cx, -cy, -cz);
    for (size_t gidx = 0; gidx < M.groups.size(); gidx++) {
        const ObjGroup& G = M.groups[gidx];
        const ObjMat* m = G.mat >= 0 ? &M.mats[G.mat] : 0;
        if (m && m->tex) { tex(m->tex); mat(1, 1, 1, 0.25f, 30); }
        else { noTex(); mat(m ? m->kd[0] : 0.8f, m ? m->kd[1] : 0.8f, m ? m->kd[2] : 0.8f, 0.25f, 30); }
        glBegin(GL_TRIANGLES);
        for (size_t i = 0; i + 7 < G.d.size(); i += 8) { glNormal3fv(&G.d[i + 3]); glTexCoord2f(G.d[i + 6], G.d[i + 7]); glVertex3fv(&G.d[i]); }
        glEnd();
    }
    glPopMatrix();
    glEndList();
    M.ok = true;
}

static bool loadModel(ObjModel& M, const char* file, float size, bool anchorBottom, float rotY, bool crisp = false) {
    static const char* pre[] = {"models/", "", "../models/", "../../models/"};
    for (int i = 0; i < 4; i++) {
        std::string p = std::string(pre[i]) + file; M = ObjModel();
        if (objParse(p, M)) {
            M.rotY = rotY; M.crisp = crisp; objBuild(M, size, anchorBottom);
            size_t tri = 0; for (size_t g = 0; g < M.groups.size(); g++) tri += M.groups[g].d.size() / 24;
            printf("[obj] loaded %s (%u triangles)\n", p.c_str(), (unsigned)tri);
            return true;
        }
    }
    M = ObjModel();
    printf("[obj] ERROR: %s not found (looked in models/, ./, ../models/, ../../models/)\n", file);
    return false;
}

static void drawModel(const ObjModel& M) {
    glPushMatrix(); if (M.rotY != 0) glRotatef(M.rotY, 0, 1, 0);
    glCallList(M.list); glPopMatrix();
}

// ------------------------------------------------------------------ город
struct Building { float x, z, hw, hd, h; int type; };
static std::vector<Building> B;

static void genCity() {
    g_rnd = 2026;
    for (int k = 0; k < 8; k++)
        for (int l = 0; l < 8; l++) {
            Building b; b.x = -140.f + 40 * k; b.z = -140.f + 40 * l;
            float r = frand();
            b.type = r < 0.30f ? 0 : r < 0.52f ? 1 : r < 0.74f ? 2 : r < 0.90f ? 3 : 4;
            float dist = sqrtf(b.x * b.x + b.z * b.z);
            float hmax = 98.f - dist * 0.12f;
            b.h = frange(30, hmax);
            b.hw = frange(7, 11); b.hd = frange(7, 11);
            if (b.type == 2) b.hd = b.hw;
            if (b.type == 3) { b.hw = frange(10, 12); b.hd = frange(6, 8); }
            if (b.type == 4) { b.h = 0; b.hw = b.hd = 0; }
            B.push_back(b);
        }
    Building s = {0, 0, 7.f, 7.f, 48.f, 5};
    B.push_back(s);
}

// ---- помощники для статической геометрии (в режиме glow рисуются только фасады)
static void facadeBox(float w, float h, float d, float y0) {
    glPushMatrix(); glTranslatef(0, y0 + h / 2, 0);
    if (g_glow) tex(texFacadeGlow); else { tex(texFacade); mat(0.9f, 0.93f, 1.0f, 0.5f, 40); }
    box(w, h, d, 24, 32, true, false);
    glPopMatrix();
}
static void facadeCyl(float r, float h, float y0) {
    glPushMatrix(); glTranslatef(0, y0, 0);
    if (g_glow) tex(texFacadeGlow); else { tex(texFacade); mat(0.9f, 0.93f, 1.0f, 0.5f, 40); }
    cylY(r, r, h, 8, h / 32.f, 32);
    glPopMatrix();
}
static void metalBox(float w, float h, float d, float y0, float r, float g, float b) {
    if (g_glow) return;
    tex(texMetal); mat(r, g, b, 0.6f, 50);
    glPushMatrix(); glTranslatef(0, y0 + h / 2, 0); box(w, h, d, 8, 8); glPopMatrix();
}
static void metalCyl(float r1, float r2, float h, float y0, float r, float g, float b, bool cap = false) {
    if (g_glow) return;
    tex(texMetal); mat(r, g, b, 0.6f, 50);
    glPushMatrix(); glTranslatef(0, y0, 0); cylY(r1, r2, h, 4, h / 8.f, 24, cap); glPopMatrix();
}

static void drawBuildingStatic(const Building& b) {
    glPushMatrix(); glTranslatef(b.x, 0, b.z);
    switch (b.type) {
    case 0:   // классическая башня
        facadeBox(b.hw * 2, b.h, b.hd * 2, 0);
        metalBox(b.hw * 2 + 0.8f, 0.8f, b.hd * 2 + 0.8f, b.h, 0.5f, 0.55f, 0.6f);
        metalCyl(0.25f, 0.12f, 8, b.h + 0.8f, 0.8f, 0.8f, 0.85f);
        break;
    case 1: { // ступенчатая башня
        float sc[3] = {1.0f, 0.72f, 0.45f}, hh[3] = {0.5f, 0.3f, 0.2f}, y = 0;
        for (int i = 0; i < 3; i++) {
            facadeBox(b.hw * 2 * sc[i], b.h * hh[i], b.hd * 2 * sc[i], y);
            y += b.h * hh[i];
            metalBox(b.hw * 2 * sc[i] + 0.8f, 0.8f, b.hd * 2 * sc[i] + 0.8f, y, 0.5f, 0.55f, 0.6f);
        }
        metalCyl(0.25f, 0.12f, 8, y + 0.8f, 0.8f, 0.8f, 0.85f);
        break; }
    case 2:   // цилиндрическая башня (вверху вращающееся кольцо — динамически)
        metalCyl(b.hw + 1.2f, b.hw + 1.2f, 3.5f, 0, 0.35f, 0.4f, 0.5f, true);
        facadeCyl(b.hw, b.h, 3.5f);
        metalCyl(b.hw + 0.5f, b.hw + 0.5f, 1.0f, b.h + 3.5f, 0.5f, 0.55f, 0.6f, true);
        break;
    case 3: { // башни-близнецы с переходом
        float tw = b.hw * 0.8f, td = b.hd * 2.f, off = b.hw * 0.55f;
        glPushMatrix(); glTranslatef(-off, 0, 0);
        facadeBox(tw, b.h, td, 0); metalBox(tw + 0.8f, 0.8f, td + 0.8f, b.h, 0.5f, 0.55f, 0.6f);
        metalCyl(0.25f, 0.12f, 8, b.h + 0.8f, 0.8f, 0.8f, 0.85f);
        glPopMatrix();
        glPushMatrix(); glTranslatef(off, 0, 0);
        facadeBox(tw, b.h * 0.8f, td, 0); metalBox(tw + 0.8f, 0.8f, td + 0.8f, b.h * 0.8f, 0.5f, 0.55f, 0.6f);
        glPopMatrix();
        if (!g_glow) {   // скайбридж
            metalBox(off * 2, 3.2f, 3.2f, b.h * 0.55f, 0.6f, 0.65f, 0.75f);
            noTex(); mat(0.2f, 0.8f, 1.0f); emit(0.1f, 0.5f, 0.7f);
            glPushMatrix(); glTranslatef(0, b.h * 0.55f + 1.6f, 0); box(off * 2, 0.25f, 3.4f, 4, 4); glPopMatrix();
            emit(0, 0, 0);
        }
        break; }
    case 4:   // парк-площадь
        if (!g_glow) {
            tex(texGrass); mat(0.9f, 1.0f, 0.9f, 0.05f, 5);
            glPushMatrix(); glTranslatef(0, 0.1f, 0); box(28, 0.2f, 28, 7, 7); glPopMatrix();
            // фонтан
            metalCyl(4, 4, 0.7f, 0.1f, 0.6f, 0.65f, 0.7f, true);
            noTex(); mat(0.2f, 0.5f, 1.0f, 1.0f, 80); emit(0.05f, 0.25f, 0.55f);
            glPushMatrix(); glTranslatef(0, 0.2f, 0); cylY(3.4f, 3.4f, 0.75f, 1, 1, 28, true); glPopMatrix();
            emit(0, 0, 0);
            // футуристичные «деревья»
            unsigned save = g_rnd; g_rnd = (unsigned)(b.x * 31 + b.z * 17 + 1000);
            for (int i = 0; i < 8; i++) {
                float ang = i * PI / 4 + 0.3f, rr = 9.f + frand() * 2.f;
                glPushMatrix(); glTranslatef(cosf(ang) * rr, 0, sinf(ang) * rr);
                glPushMatrix(); glTranslatef(0, 0.2f, 0); glRotatef(i * 47.f, 0, 1, 0); drawModel(mTree); glPopMatrix();
                glPopMatrix();
            }
            g_rnd = save;
        }
        break;
    case 5:   // центральный шпиль (статическая часть)
        if (!g_glow) {
            metalCyl(9, 9, 0.35f, 0, 0.45f, 0.5f, 0.6f, true);
            metalCyl(3.2f, 2.2f, 6, 0.35f, 0.6f, 0.65f, 0.75f);
            for (int i = 0; i < 4; i++) {
                glPushMatrix(); glRotatef(i * 90.f + 45.f, 0, 1, 0); glTranslatef(3.0f, 5.f, 0); glRotatef(-12, 0, 0, 1);
                tex(texMetal); mat(0.5f, 0.55f, 0.65f, 0.7f, 60); box(1.0f, 10, 2.6f, 6, 6);
                glPopMatrix();
            }
            tex(texMetal); mat(0.5f, 0.8f, 1.0f, 0.9f, 80); emit(0.0f, 0.12f, 0.18f);
            glPushMatrix(); glTranslatef(0, 6.3f, 0); cylY(1.5f, 0.5f, 40, 3, 5, 24, true); glPopMatrix();
            emit(0, 0, 0);
        }
        break;
    }
    glPopMatrix();
}

static void drawGroundAndRoads() {
    // плитка
    tex(texGround); mat(0.8f, 0.82f, 0.9f, 0.1f, 10);
    { float p[3] = {-200, 0, -200}, a[3] = {400, 0, 0}, b[3] = {0, 0, 400}, n[3] = {0, 1, 0};
      float sv = g_cell; g_cell = 5; patch(p, a, b, n, 400 / 12.f, 400 / 12.f); g_cell = sv; }
    // дороги
    tex(texRoad); mat(0.95f, 0.95f, 1.0f, 0.3f, 30);
    float sv = g_cell; g_cell = 5;
    for (int i = 0; i < 9; i++) {
        float L = -160.f + 40 * i;
        { float p[3] = {L - 5, 0.03f, -200}, a[3] = {10, 0, 0}, b[3] = {0, 0, 400}, n[3] = {0, 1, 0}; patch(p, a, b, n, 1, 25); }
        { float p[3] = {-200, 0.03f, L - 5}, a[3] = {0, 0, 10}, b[3] = {400, 0, 0}, n[3] = {0, 1, 0}; patch(p, a, b, n, 1, 25); }
    }
    // перекрёстки — чистый асфальт
    tex(texAsphalt); mat(0.95f, 0.95f, 1.0f, 0.3f, 30);
    for (int i = 0; i < 9; i++) for (int j = 0; j < 9; j++) {
        float X = -160.f + 40 * i, Z = -160.f + 40 * j;
        float p[3] = {X - 5, 0.06f, Z - 5}, a[3] = {10, 0, 0}, b[3] = {0, 0, 10}, n[3] = {0, 1, 0};
        patch(p, a, b, n, 3, 3);
    }
    g_cell = sv;
}

static void drawStaticCity() {
    glEnable(GL_TEXTURE_2D);
    if (!g_glow) drawGroundAndRoads();
    for (size_t i = 0; i < B.size(); i++) drawBuildingStatic(B[i]);
}

// ------------------------------------------------------------------ монорельс
static const float TA = 80.f, TR = 12.f;
static const float TS = 2 * (TA - TR), TARC = PI * TR / 2.f, TLEN = 4 * TS + 4 * TARC;
static const float TRACK_Y = 12.f;

static void trackAt(float s, float& x, float& z, float& hx, float& hz) {
    s = fmodf(s, TLEN); if (s < 0) s += TLEN;
    float c = TA - TR;
    for (int i = 0; i < 8; i++) {
        float len = (i % 2 == 0) ? TS : TARC;
        if (s <= len || i == 7) {
            float t = s / len, p;
            switch (i) {
            case 0: x = TA; z = -c + t * TS; hx = 0; hz = 1; return;
            case 1: p = t * PI / 2;           x = c + TR * cosf(p);  z = c + TR * sinf(p);  hx = -sinf(p); hz = cosf(p); return;
            case 2: x = c - t * TS; z = TA; hx = -1; hz = 0; return;
            case 3: p = PI / 2 + t * PI / 2;  x = -c + TR * cosf(p); z = c + TR * sinf(p);  hx = -sinf(p); hz = cosf(p); return;
            case 4: x = -TA; z = c - t * TS; hx = 0; hz = -1; return;
            case 5: p = PI + t * PI / 2;      x = -c + TR * cosf(p); z = -c + TR * sinf(p); hx = -sinf(p); hz = cosf(p); return;
            case 6: x = -c + t * TS; z = -TA; hx = 1; hz = 0; return;
            default:p = 1.5f * PI + t * PI / 2; x = c + TR * cosf(p); z = -c + TR * sinf(p); hx = -sinf(p); hz = cosf(p); return;
            }
        }
        s -= len;
    }
}

static void drawTrackStatic() {
    glEnable(GL_TEXTURE_2D);
    float x, z, hx, hz;
    for (float s = 0; s < TLEN; s += 4.f) {
        trackAt(s, x, z, hx, hz);
        glPushMatrix(); glTranslatef(x, TRACK_Y - 0.4f, z); glRotatef(-deg(atan2f(hz, hx)), 0, 1, 0);
        tex(texMetal); mat(0.6f, 0.65f, 0.75f, 0.6f, 50);
        box(4.4f, 0.8f, 3.0f, 6, 6);
        noTex(); mat(0.2f, 0.9f, 1.0f); emit(0.1f, 0.6f, 0.8f);
        glPushMatrix(); glTranslatef(0, 0.45f, 1.35f); box(4.4f, 0.1f, 0.2f); glPopMatrix();
        glPushMatrix(); glTranslatef(0, 0.45f, -1.35f); box(4.4f, 0.1f, 0.2f); glPopMatrix();
        emit(0, 0, 0);
        glPopMatrix();
    }
    for (float s = 0; s < TLEN; s += 24.f) {
        trackAt(s, x, z, hx, hz);
        if (fabsf(x) > 62 && fabsf(z) > 62) continue;
        glPushMatrix(); glTranslatef(x, 0, z);
        tex(texMetal); mat(0.55f, 0.6f, 0.7f, 0.6f, 50);
        cylY(0.75f, 0.6f, TRACK_Y - 0.8f, 2, 3, 16);
        glPopMatrix();
    }
}

static void drawTrainCar(bool head) {
    tex(texMetal); mat(0.92f, 0.94f, 1.0f, 0.8f, 60);
    glPushMatrix(); glTranslatef(0, 1.15f, 0); box(6.2f, 1.9f, 2.2f, 6, 6); glPopMatrix();
    noTex(); mat(0.08f, 0.1f, 0.16f, 0.3f, 20);
    glPushMatrix(); glTranslatef(0, 0.2f, 0); box(5.8f, 0.4f, 1.9f); glPopMatrix();
    mat(0.2f, 0.8f, 1.0f); emit(0.1f, 0.6f, 0.8f);
    glPushMatrix(); glTranslatef(0, 1.55f, 0); box(5.5f, 0.6f, 2.26f); glPopMatrix();
    emit(0, 0, 0);
    if (head) {
        tex(texMetal); mat(0.92f, 0.94f, 1.0f, 0.8f, 60);
        glPushMatrix(); glTranslatef(3.1f, 1.1f, 0); sph(1.3f, 0.95f, 1.1f, 20, 14, 3, 2); glPopMatrix();
        noTex(); mat(1, 1, 0.9f); emit(0.9f, 0.9f, 0.7f);
        glPushMatrix(); glTranslatef(4.1f, 0.9f, 0); sph(0.25f, 0.25f, 0.5f, 10, 8); glPopMatrix();
        emit(0, 0, 0);
    }
}
static void drawTrain() {
    for (int i = 0; i < 5; i++) {
        float x, z, hx, hz;
        trackAt(simTime * 18.f - i * 6.9f, x, z, hx, hz);
        glPushMatrix(); glTranslatef(x, TRACK_Y, z); glRotatef(-deg(atan2f(hz, hx)), 0, 1, 0);
        drawTrainCar(i == 0);
        glPopMatrix();
    }
}

// ------------------------------------------------------------------ летающий транспорт
struct Car { int axis; float line, pos, dir, speed, h; };
static std::vector<Car> cars;
static void genCars() {
    g_rnd = 99;
    for (int i = 0; i < 36; i++) {
        Car c; c.axis = frand() < 0.5f ? 0 : 1; c.line = -160.f + 40 * (int)(frand() * 8.99f);
        c.dir = frand() < 0.5f ? -1.f : 1.f; c.speed = frange(10, 26); c.pos = frange(-180, 180);
        c.h = frand() < 0.5f ? 3.f : 6.f;
        cars.push_back(c);
    }
}
static void drawHoverCar(const Car& c) {
    // модели из car.obj / car2.obj чередуются
    const ObjModel& m = ((&c - &cars[0]) & 1) ? mCar2 : mCar;
    glPushMatrix(); glTranslatef(0, 0.2f, 0); drawModel(m); glPopMatrix();
}
static void drawCars() {
    for (size_t i = 0; i < cars.size(); i++) {
        const Car& c = cars[i];
        float x, z, ang;
        if (c.axis == 0) { x = c.pos; z = c.line + c.dir * 1.8f; ang = c.dir > 0 ? 0.f : PI; }
        else             { x = c.line - c.dir * 1.8f; z = c.pos; ang = c.dir > 0 ? PI / 2 : -PI / 2; }
        glPushMatrix(); glTranslatef(x, c.h, z); glRotatef(-deg(ang), 0, 1, 0);
        drawHoverCar(c);
        glPopMatrix();
    }
}

// ------------------------------------------------------------------ динамические детали города
static void drawCityDynamic() {
    noTex();
    // вращающиеся кольца шпиля
    float tilt[3] = {25.f, -35.f, 70.f};
    for (int i = 0; i < 3; i++) {
        glPushMatrix(); glTranslatef(0, 16.f + i * 9.f, 0);
        glRotatef(simTime * (35 + 25 * i) * (i % 2 ? -1 : 1), 0, 1, 0);
        glRotatef(tilt[i] + 90.f, 1, 0, 0);
        mat(0.7f, 0.85f, 1, 0.9f, 80); emit(0.0f, 0.25f, 0.35f);
        glutSolidTorus(0.35, 5.5 + 1.5 * i, 14, 48);
        glPopMatrix();
    }
    // пульсирующий шар на вершине
    float pulse = 0.5f + 0.5f * sinf(simTime * 3.f);
    mat(1, 0.3f, 0.9f); emit(0.6f + 0.4f * pulse, 0.1f, 0.5f + 0.4f * pulse);
    glPushMatrix(); glTranslatef(0, 48.5f, 0); sph(1.6f + 0.3f * pulse, 1.6f + 0.3f * pulse, 1.6f + 0.3f * pulse, 20, 14); glPopMatrix();
    // сигнальные огни и кольца на башнях
    for (size_t i = 0; i < B.size(); i++) {
        const Building& b = B[i];
        if (b.type == 0 || b.type == 1 || b.type == 3) {
            float k = 0.5f + 0.5f * sinf(simTime * 3.f + (float)i);
            float ox = (b.type == 3) ? -b.hw * 0.55f : 0.f;
            mat(1, 0.1f, 0.1f); emit(0.2f + 0.8f * k, 0.0f, 0.0f);
            glPushMatrix(); glTranslatef(b.x + ox, b.h + 8.6f, b.z); sph(0.6f, 0.6f, 0.6f, 10, 8); glPopMatrix();
        } else if (b.type == 2) {
            mat(0.4f, 0.9f, 1.0f, 0.8f, 60); emit(0.0f, 0.5f, 0.7f);
            glPushMatrix(); glTranslatef(b.x, b.h + 5.5f, b.z);
            glRotatef(simTime * 50.f + (float)i * 20.f, 0, 1, 0); glRotatef(90, 1, 0, 0);
            glutSolidTorus(0.35, b.hw * 0.95, 10, 36);
            glPopMatrix();
        }
    }
    emit(0, 0, 0);
}

static void drawDrones() {
    for (int i = 0; i < 6; i++) {
        float th = simTime * 0.6f + i * PI / 3.f, r = 16.f + (i % 2) * 4.f, y = 14.f + i * 5.f;
        glPushMatrix(); glTranslatef(cosf(th) * r, y + sinf(simTime * 2 + i) * 0.6f, sinf(th) * r);
        glRotatef(-(deg(th) + 90.f), 0, 1, 0);
        drawModel(mDrone);
        glPopMatrix();
    }
}

// ------------------------------------------------------------------ КОРАБЛЬ (управляемый составной объект)
static void shipTransform() {
    glTranslatef(shipX, shipY, shipZ);
    glRotatef(-shipYaw, 0, 1, 0);
    glRotatef(roll, 1, 0, 0);
    glRotatef(pitch, 0, 0, 1);
}

static void drawShipOpaque() {
    glPushMatrix(); shipTransform();
    drawModel(mShip);   // модель из ship.obj
    glPopMatrix();
}

static void additiveOn() {
    GLfloat black[4] = {0, 0, 0, 1};
    glFogfv(GL_FOG_COLOR, black);
    glDisable(GL_LIGHTING); glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE); glDepthMask(GL_FALSE);
}
static void additiveOff(const GLfloat* sky) {
    glFogfv(GL_FOG_COLOR, sky);
    glDepthMask(GL_TRUE); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LIGHTING);
}

static void drawShipTransparent(const GLfloat* sky) {
    // пламя двигателей; для модели ship.obj (spaceCraft3, размер 9) сопла находятся здесь:
    const float fxp = -4.5f, fyp = 0.6f, fzp = 1.71f, fr = 0.5f;
    additiveOn();
    glPushMatrix(); shipTransform();
    for (int s = -1; s <= 1; s += 2) {
        float len = 1.0f + fabsf(speed) * 0.06f + 0.25f * sinf(simTime * 40.f + s);
        glPushMatrix(); glTranslatef(fxp, fyp, fzp * s); glRotatef(-90, 0, 1, 0);
        glColor4f(0.2f, 0.7f, 1.0f, 0.7f); gluCylinder(Q, fr, 0.0f, len, 14, 1);
        glColor4f(0.8f, 0.95f, 1.0f, 0.9f); gluCylinder(Q, fr * 0.47f, 0.0f, len * 0.6f, 12, 1);
        glPopMatrix();
    }
    glPopMatrix();
    additiveOff(sky);
}

static void drawShipShadow() {
    if (shipY > 130) return;
    float a = clampf(0.55f - shipY * 0.004f, 0.05f, 0.55f);
    float sc = 1.f + shipY * 0.02f;
    glDisable(GL_LIGHTING); noTex();
    glEnable(GL_BLEND); glDepthMask(GL_FALSE);
    glColor4f(0, 0, 0, a);
    glPushMatrix(); glTranslatef(shipX, 0.09f, shipZ); glRotatef(-shipYaw, 0, 1, 0); glRotatef(-90, 1, 0, 0);
    glScalef(3.6f * sc, 1.5f * sc, 1); gluDisk(Q, 0, 1, 24, 1);
    glPopMatrix();
    glDepthMask(GL_TRUE); glEnable(GL_LIGHTING);
}

// ------------------------------------------------------------------ звёзды, небо, HUD
static std::vector<float> stars;
static void genStars() {
    g_rnd = 5;
    for (int i = 0; i < 900; i++) {
        float z = frange(-1, 1), a = frange(0, 2 * PI), r = sqrtf(1 - z * z);
        if (z < -0.1f) { i--; continue; }
        stars.push_back(r * cosf(a) * 1500); stars.push_back(z * 1500); stars.push_back(r * sinf(a) * 1500);
    }
}

static void text(float x, float y, const char* s) {
    glRasterPos2f(x, y);
    while (*s) glutBitmapCharacter(GLUT_BITMAP_HELVETICA_12, *s++);
}
static void drawHUD() {
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity(); gluOrtho2D(0, winW, 0, winH);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    glDisable(GL_LIGHTING); glDisable(GL_DEPTH_TEST); glDisable(GL_TEXTURE_2D); glDisable(GL_FOG);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    float bh = showHelp ? 112.f : 30.f;
    glColor4f(0, 0, 0, 0.45f);
    glBegin(GL_QUADS); glVertex2f(8, 8); glVertex2f(470, 8); glVertex2f(470, 8 + bh); glVertex2f(8, 8 + bh); glEnd();
    glColor3f(0.6f, 1.0f, 1.0f);
    char buf[160];
    snprintf(buf, sizeof(buf), "Speed: %.0f   Altitude: %.0f   [%s]   H - help", fabsf(speed), shipY, night ? "NIGHT" : "DAY");
    text(16, 16, buf);
    if (showHelp) {
        text(16, 36, "W/S or Up/Down - thrust forward/back    A/D or Left/Right - turn");
        text(16, 52, "Q,R - up    E,F - down    SPACE - brake");
        text(16, 68, "Mouse drag - rotate camera, wheel - zoom    C - reset camera");
        text(16, 84, "N - day/night   L - ship spotlight   P - pause   ESC - exit");
        text(16, 100, "[ ] - rotate loaded ship model by 90 deg (if it faces sideways)");
    }
    glDisable(GL_BLEND); glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION); glPopMatrix(); glMatrixMode(GL_MODELVIEW); glPopMatrix();
}

// ------------------------------------------------------------------ отрисовка кадра
static void display() {
    GLfloat sky[4] = {0.50f, 0.70f, 0.95f, 1};
    if (night) { sky[0] = 0.015f; sky[1] = 0.02f; sky[2] = 0.06f; }
    glClearColor(sky[0], sky[1], sky[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // камера
    float a = rad(camHeading + 180.f + camYawOff), p = rad(camPitch);
    float ex = shipX + cosf(a) * cosf(p) * camDist;
    float ey = std::max(1.5f, shipY + sinf(p) * camDist);
    float ez = shipZ + sinf(a) * cosf(p) * camDist;
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    gluLookAt(ex, ey, ez, shipX, shipY + 1.2f, shipZ, 0, 1, 0);

    // --- свет
    GLfloat ld[4], amb[4], dif[4], spc[4];
    if (night) { GLfloat l[4] = {-0.4f, 0.7f, -0.5f, 0}, am[4] = {0.10f, 0.12f, 0.22f, 1}, d[4] = {0.25f, 0.32f, 0.55f, 1}, s[4] = {0.4f, 0.45f, 0.7f, 1};
        for (int i = 0; i < 4; i++) { ld[i] = l[i]; amb[i] = am[i]; dif[i] = d[i]; spc[i] = s[i]; } }
    else       { GLfloat l[4] = {0.5f, 0.8f, 0.3f, 0},   am[4] = {0.38f, 0.40f, 0.46f, 1}, d[4] = {1.0f, 0.95f, 0.85f, 1}, s[4] = {1, 1, 1, 1};
        for (int i = 0; i < 4; i++) { ld[i] = l[i]; amb[i] = am[i]; dif[i] = d[i]; spc[i] = s[i]; } }

    // --- небо (без освещения и тумана)
    glDisable(GL_LIGHTING); glDisable(GL_FOG); glDisable(GL_TEXTURE_2D); glDisable(GL_DEPTH_TEST);
    glPushMatrix(); glTranslatef(ex, ey, ez);
    if (night) {
        glPointSize(2.f); glColor3f(1, 1, 1);
        glBegin(GL_POINTS);
        for (size_t i = 0; i + 2 < stars.size(); i += 3) glVertex3f(stars[i], stars[i + 1], stars[i + 2]);
        glEnd();
        glColor3f(0.85f, 0.9f, 1.0f);
        glPushMatrix(); glTranslatef(ld[0] * 900, ld[1] * 900, ld[2] * 900); gluSphere(Q, 35, 20, 14); glPopMatrix();
    } else {
        glColor3f(1.0f, 0.95f, 0.7f);
        glPushMatrix(); glTranslatef(ld[0] * 900, ld[1] * 900, ld[2] * 900); gluSphere(Q, 55, 20, 14); glPopMatrix();
    }
    glPopMatrix();
    glEnable(GL_DEPTH_TEST); glEnable(GL_FOG); glEnable(GL_LIGHTING);

    glFogfv(GL_FOG_COLOR, sky); glFogf(GL_FOG_DENSITY, night ? 0.0042f : 0.0030f);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    GLfloat zero[4] = {0, 0, 0, 1};
    glLightfv(GL_LIGHT0, GL_POSITION, ld);
    glLightfv(GL_LIGHT0, GL_AMBIENT, zero); glLightfv(GL_LIGHT0, GL_DIFFUSE, dif); glLightfv(GL_LIGHT0, GL_SPECULAR, spc);

    // прожектор корабля
    float fx = cosf(rad(shipYaw)), fz = sinf(rad(shipYaw));
    GLfloat sp1[4] = {shipX + fx * 2.5f, shipY - 0.3f, shipZ + fz * 2.5f, 1};
    GLfloat sd[3] = {fx, -0.3f, fz};
    float si = night ? 1.4f : 0.5f;
    GLfloat sdif[4] = {1.0f * si, 0.97f * si, 0.82f * si, 1};
    glLightfv(GL_LIGHT1, GL_POSITION, sp1); glLightfv(GL_LIGHT1, GL_SPOT_DIRECTION, sd);
    glLightfv(GL_LIGHT1, GL_DIFFUSE, sdif); glLightfv(GL_LIGHT1, GL_SPECULAR, sdif); glLightfv(GL_LIGHT1, GL_AMBIENT, zero);
    if (spotOn) glEnable(GL_LIGHT1); else glDisable(GL_LIGHT1);

    // точечный свет шпиля
    GLfloat pp[4] = {0, 46, 0, 1};
    float pi2 = night ? 1.4f : 0.5f;
    GLfloat pdif[4] = {0.2f * pi2, 0.8f * pi2, 1.0f * pi2, 1};
    glLightfv(GL_LIGHT2, GL_POSITION, pp); glLightfv(GL_LIGHT2, GL_DIFFUSE, pdif);
    glLightfv(GL_LIGHT2, GL_SPECULAR, pdif); glLightfv(GL_LIGHT2, GL_AMBIENT, zero);

    // --- непрозрачная геометрия
    glCallList(listCity);
    glCallList(listTrack);
    drawCityDynamic();
    drawDrones();
    drawTrain();
    drawCars();
    drawShipOpaque();

    // --- свечение окон (аддитивно, с чёрным туманом)
    {
        GLfloat black[4] = {0, 0, 0, 1};
        glFogfv(GL_FOG_COLOR, black);
        glDisable(GL_LIGHTING); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
        glDepthMask(GL_FALSE); glDepthFunc(GL_LEQUAL);
        float k = night ? 1.0f : 0.35f; glColor3f(k, k, k);
        glCallList(listCityGlow);
        glDepthFunc(GL_LESS); glDepthMask(GL_TRUE);
        glFogfv(GL_FOG_COLOR, sky);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_LIGHTING);
    }

    // --- прозрачные объекты
    drawShipShadow();
    drawShipTransparent(sky);
    {   // луч шпиля
        additiveOn();
        glPushMatrix(); glTranslatef(0, 49, 0);
        glColor4f(0.2f, 0.9f, 1.0f, 0.35f); cylY(0.5f, 0.5f, 600, 1, 1, 16);
        glColor4f(0.8f, 1.0f, 1.0f, 0.25f); cylY(0.15f, 0.15f, 600, 1, 1, 12);
        glPopMatrix();
        additiveOff(sky);
    }
    glDisable(GL_BLEND);

    drawHUD();
    glutSwapBuffers();
}

// ------------------------------------------------------------------ логика
static bool hitBuilding(float x, float y, float z) {
    for (size_t i = 0; i < B.size(); i++) {
        const Building& b = B[i];
        if (b.h > 0 && y < b.h + 1.5f && fabsf(x - b.x) < b.hw + 3.f && fabsf(z - b.z) < b.hd + 3.f) return true;
    }
    return false;
}

static void update(float dt) {
    // управление кораблём
    float turn = 0, thr = 0, climb = 0;
    if (keys['a'] || sp[GLUT_KEY_LEFT])  turn -= 1;
    if (keys['d'] || sp[GLUT_KEY_RIGHT]) turn += 1;
    if (keys['w'] || sp[GLUT_KEY_UP])    thr += 1;
    if (keys['s'] || sp[GLUT_KEY_DOWN])  thr -= 1;
    if (keys['q'] || keys['r']) climb += 1;
    if (keys['e'] || keys['f']) climb -= 1;

    if (thr != 0) speed += thr * 28.f * dt; else speed *= expf(-0.5f * dt);
    if (keys[' ']) speed *= expf(-3.0f * dt);
    speed = clampf(speed, -15.f, 50.f);
    shipYaw += turn * 70.f * dt;
    vy += (climb * 20.f - vy) * (1.f - expf(-4.f * dt));
    float spf = clampf(fabsf(speed) / 20.f, 0.3f, 1.f);
    roll  += (turn * 28.f * spf - roll) * (1.f - expf(-5.f * dt));
    pitch += (clampf(vy * 0.8f, -16.f, 16.f) - pitch) * (1.f - expf(-5.f * dt));

    float fx = cosf(rad(shipYaw)), fz = sinf(rad(shipYaw));
    float nx = shipX + fx * speed * dt, nz = shipZ + fz * speed * dt, ny = shipY + vy * dt;
    ny = clampf(ny, 2.5f, 170.f);
    if (!hitBuilding(nx, shipY, shipZ)) shipX = nx; else speed *= 0.4f;
    if (!hitBuilding(shipX, shipY, nz)) shipZ = nz; else speed *= 0.4f;
    if (!hitBuilding(shipX, ny, shipZ)) shipY = ny; else vy = 0;
    shipX = clampf(shipX, -190, 190); shipZ = clampf(shipZ, -190, 190);

    // камера плавно следует за курсом
    camHeading += (shipYaw - camHeading) * (1.f - expf(-4.f * dt));
    if (!dragging) camYawOff *= expf(-1.5f * dt);

    // трафик
    for (size_t i = 0; i < cars.size(); i++) {
        Car& c = cars[i]; c.pos += c.dir * c.speed * dt;
        if (c.pos > 190) c.pos = -190;
        else if (c.pos < -190) c.pos = 190;
    }
}

static void idle() {
    static int last = 0;
    int now = glutGet(GLUT_ELAPSED_TIME);
    float dt = clampf((now - last) / 1000.f, 0.f, 0.05f);
    last = now;
    if (!paused) { simTime += dt; update(dt); }
    glutPostRedisplay();
}

// ------------------------------------------------------------------ ввод
static void keyDown(unsigned char k, int, int) {
    k = (unsigned char)tolower(k); keys[k] = true;
    if (k == 27) exit(0);
    if (k == 'n') night = !night;
    if (k == 'p') paused = !paused;
    if (k == 'h') showHelp = !showHelp;
    if (k == 'l') spotOn = !spotOn;
    if (k == 'c') { camYawOff = 0; camPitch = 16; camDist = 16; }
    if (k == '[') mShip.rotY -= 90.f;   // повернуть модель корабля, если она смотрит не вперёд
    if (k == ']') mShip.rotY += 90.f;
}
static void keyUp(unsigned char k, int, int) { keys[(unsigned char)tolower(k)] = false; }
static void specDown(int k, int, int) { if (k < 256) sp[k] = true; }
static void specUp(int k, int, int) { if (k < 256) sp[k] = false; }
static void mouse(int btn, int st, int x, int y) {
    if (btn == GLUT_LEFT_BUTTON) { dragging = (st == GLUT_DOWN); lastX = x; lastY = y; }
    else if (st == GLUT_DOWN && btn == 3) camDist = clampf(camDist - 1.5f, 7, 45);
    else if (st == GLUT_DOWN && btn == 4) camDist = clampf(camDist + 1.5f, 7, 45);
}
static void motion(int x, int y) {
    if (!dragging) return;
    camYawOff -= (x - lastX) * 0.35f;
    camPitch = clampf(camPitch + (y - lastY) * 0.3f, -10.f, 80.f);
    lastX = x; lastY = y;
}
static void reshape(int w, int h) {
    winW = w; winH = h > 0 ? h : 1;
    glViewport(0, 0, winW, winH);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    gluPerspective(60.0, (double)winW / winH, 0.5, 3000.0);
    glMatrixMode(GL_MODELVIEW);
}

// ------------------------------------------------------------------ инициализация
static void initGL() {
    Q = gluNewQuadric(); gluQuadricNormals(Q, GLU_SMOOTH); gluQuadricTexture(Q, GL_TRUE);
    glEnable(GL_DEPTH_TEST); glEnable(GL_NORMALIZE); glShadeModel(GL_SMOOTH);
    glEnable(GL_COLOR_MATERIAL); glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnable(GL_LIGHTING); glEnable(GL_LIGHT0); glEnable(GL_LIGHT1); glEnable(GL_LIGHT2);
    glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, GL_TRUE);
    // прожектор
    glLightf(GL_LIGHT1, GL_SPOT_CUTOFF, 40.f); glLightf(GL_LIGHT1, GL_SPOT_EXPONENT, 8.f);
    glLightf(GL_LIGHT1, GL_CONSTANT_ATTENUATION, 1.f); glLightf(GL_LIGHT1, GL_LINEAR_ATTENUATION, 0.012f); glLightf(GL_LIGHT1, GL_QUADRATIC_ATTENUATION, 0.0004f);
    // точечный свет шпиля
    glLightf(GL_LIGHT2, GL_CONSTANT_ATTENUATION, 1.f); glLightf(GL_LIGHT2, GL_LINEAR_ATTENUATION, 0.01f); glLightf(GL_LIGHT2, GL_QUADRATIC_ATTENUATION, 0.0003f);
    glEnable(GL_FOG); glFogi(GL_FOG_MODE, GL_EXP2);
    glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_NICEST);

    makeFacade(); makeRoad(); makeAsphalt(); makeGround(); makeMetal(); makeGrass();
    genCity(); genCars(); genStars();

    // модели загружаются из файлов .obj (обязательны)
    //          объект    файл        размер  низ на 0  поворот вокруг Y   палитра
    //  (поворот нужен, если нос модели смотрит не вдоль +X: у ship.obj нос в -Z => -90, у car*.obj нос в +Z => +90)
    bool ok = loadModel(mShip,  "ship.obj",  9.0f, false, -90.f);
    ok = loadModel(mCar,   "car.obj",   4.2f, true,   90.f, true) && ok;
    ok = loadModel(mCar2,  "car2.obj",  4.2f, true,   90.f, true) && ok;
    ok = loadModel(mDrone, "drone.obj", 3.2f, false,   0.f) && ok;
    ok = loadModel(mTree,  "tree.obj",  9.0f, true,    0.f) && ok;
    if (!ok) { printf("Не найдены файлы моделей: положите папку models/ рядом с программой (или в рабочую папку).\n"); exit(1); }

    g_cell = 8.f;
    listCity = glGenLists(1); glNewList(listCity, GL_COMPILE); g_glow = false; drawStaticCity(); glEndList();
    listCityGlow = glGenLists(1); glNewList(listCityGlow, GL_COMPILE); g_glow = true; drawStaticCity(); glEndList();
    g_glow = false;
    listTrack = glGenLists(1); glNewList(listTrack, GL_COMPILE); drawTrackStatic(); glEndList();
    g_cell = 100.f;
}

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH);
    glutInitWindowSize(winW, winH);
    glutCreateWindow("City of the Future - OpenGL");
    glutIgnoreKeyRepeat(1);
    initGL();
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutIdleFunc(idle);
    glutKeyboardFunc(keyDown); glutKeyboardUpFunc(keyUp);
    glutSpecialFunc(specDown); glutSpecialUpFunc(specUp);
    glutMouseFunc(mouse); glutMotionFunc(motion);
    glutMainLoop();
    return 0;
}
