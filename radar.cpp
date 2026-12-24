// Radar mobil untuk FR Legends (arm64)
#include <dlfcn.h>
#include <jni.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

struct V3 { float x, y, z; };
struct Car { void* ptr; V3 pos, dir; double seen; bool pemain; };
static Car cars[32];
static pthread_mutex_t kunci = PTHREAD_MUTEX_INITIALIZER;
static double online = 0;  // waktu terakhir room online berjalan
static int status = 0;  // 0 menunggu, 1 terpasang, -1 gagal

#define API(ret, name, ...) static ret (*name)(__VA_ARGS__);
API(void*, il2cpp_domain_get)
API(void*, il2cpp_thread_attach, void*)
API(void**, il2cpp_domain_get_assemblies, void*, size_t*)
API(void*, il2cpp_assembly_get_image, void*)
API(void*, il2cpp_class_from_name, void*, const char*, const char*)
API(void*, il2cpp_class_get_method_from_name, void*, const char*, int)
API(void*, il2cpp_class_get_field_from_name, void*, const char*)
API(size_t, il2cpp_field_get_offset, void*)
API(void*, il2cpp_runtime_invoke, void*, void*, void**, void**)
API(void*, il2cpp_object_unbox, void*)

static void (*asli)(void*, void*);
static void *mTransform, *mPosition, *mForward;
static size_t fHero, fGhost;

static double now() {
    timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void* call(void* method, void* obj) {
    void* err = nullptr;
    void* r = il2cpp_runtime_invoke(method, obj, nullptr, &err);
    return err ? nullptr : r;
}

static Car* slot(void* p, double t) {
    Car* kosong = nullptr;
    for (Car& c : cars) {
        if (c.ptr == p && t - c.seen < 0.5) return &c;
        if (!kosong && t - c.seen >= 0.5) kosong = &c;
    }
    if (kosong) { *kosong = Car(); kosong->ptr = p; }
    return kosong;
}

static void update(void* self, void* method) {
    asli(self, method);
    void* tr = call(mTransform, self);
    if (!tr) return;
    void* boxed = call(mPosition, tr);
    if (!boxed) return;
    V3 pos = *(V3*)il2cpp_object_unbox(boxed);
    char* obj = (char*)self;

    void* hadap = call(mForward, tr);
    if (!hadap) return;
    V3 maju = *(V3*)il2cpp_object_unbox(hadap);
    float pjg = sqrtf(maju.x * maju.x + maju.z * maju.z);
    if (pjg < 0.1f) return;

    pthread_mutex_lock(&kunci);
    double t = now();
    Car* c = slot(self, t);
    if (c) {
        c->dir = {maju.x / pjg, 0, maju.z / pjg};  // arah hadap mobil
        c->pos = pos;
        c->seen = t;
        c->pemain = *(void**)(obj + fHero) && !*(bool*)(obj + fGhost);
    }
    pthread_mutex_unlock(&kunci);
}

// Dipanggil hanya saat room online (FreeRunOnline / BattleRaceOnline)
static void (*asliFree)(void*, void*);
static void (*asliBattle)(void*, void*);
static void freeRun(void* self, void* m) { online = now(); asliFree(self, m); }
static void battle(void* self, void* m) { online = now(); asliBattle(self, m); }

static bool kait(void* kelas, void* baru, void (**lama)(void*, void*)) {
    if (!kelas) return false;
    void* up = il2cpp_class_get_method_from_name(kelas, "Update", 0);
    if (!up) return false;
    *lama = (void (*)(void*, void*))*(void**)up;
    *(void**)up = baru;
    return true;
}

static void* cariKelas(const char* ns, const char* nama) {
    size_t n = 0;
    void** a = il2cpp_domain_get_assemblies(il2cpp_domain_get(), &n);
    for (size_t i = 0; i < n; i++) {
        void* k = il2cpp_class_from_name(il2cpp_assembly_get_image(a[i]), ns, nama);
        if (k) return k;
    }
    return nullptr;
}

// ===== Speedometer: dibaca dari UIDial (speedometer bawaan game) =====
static void (*asliDial)(void*, void*);
static void *mText, *mGoTr, *mParent, *mChildOf, *mScale;
static size_t oCar, oGear, oKph, oNeedle, oTurbo, oBan, oEngine, oRpm, oRpmMax, oBoost, oPunya, oNeedle2;
static float dial[5];          // kmh, gigi, rpm 0..1, turbo, ban 0..1
static void* mFill;
static size_t oHp;
static double dialAktif = 0;

static void* isi(void* obj, size_t off) { return obj ? *(void**)((char*)obj + off) : nullptr; }

static void sembunyi(void* tr) {
    if (!tr) return;
    V3 nol = {0, 0, 0};
    void* arg[1] = {&nol};
    void* err = nullptr;
    il2cpp_runtime_invoke(mScale, tr, arg, &err);
}

static void* teks(void* komponen) {
    return komponen ? call(mText, komponen) : nullptr;
}

// String il2cpp: panjang setelah header objek, lalu karakter UTF-16
static int panjang(void* s) { return s ? *(int*)((char*)s + 2 * sizeof(void*)) : 0; }
static const uint16_t* huruf(void* s) { return (const uint16_t*)((char*)s + 2 * sizeof(void*) + 4); }

static void updateDial(void* self, void* method) {
    asliDial(self, method);
    void* engine = isi(isi(self, oCar), oEngine);
    void* kph = isi(self, oKph);
    void* gigi = isi(self, oGear);
    if (!engine || !kph || !gigi) return;

    float v = 0;
    void* s = teks(kph);
    for (int i = 0; i < panjang(s); i++)
        if (huruf(s)[i] >= '0' && huruf(s)[i] <= '9') v = v * 10 + (huruf(s)[i] - '0');
    void* g = teks(gigi);
    float kode = panjang(g) ? huruf(g)[0] : 'N';

    float rpm = *(float*)((char*)engine + oRpm);
    float maks = *(float*)((char*)engine + oRpmMax);

    pthread_mutex_lock(&kunci);
    dial[0] = v;
    dial[1] = kode;
    dial[2] = maks > 0 ? rpm / maks : 0;
    dial[3] = *(bool*)((char*)self + oPunya) ? *(float*)((char*)engine + oBoost) : -1;  // -1 = tanpa turbo
    void* hp = isi(self, oHp);
    void* isiBan = hp ? call(mFill, hp) : nullptr;
    dial[4] = isiBan ? *(float*)il2cpp_object_unbox(isiBan) : -1;
    dialAktif = now();
    pthread_mutex_unlock(&kunci);

    // Sembunyikan speedometer dan meter ban bawaan
    void* jarum = isi(self, oNeedle);
    void* trJarum = jarum ? call(mGoTr, jarum) : nullptr;
    void* induk = trJarum ? call(mParent, trJarum) : nullptr;
    void* ban = isi(self, oBan);
    void* trBan = ban ? call(mTransform, ban) : nullptr;
    if (induk && trBan) {
        void* arg[1] = {induk};
        void* err = nullptr;
        void* r = il2cpp_runtime_invoke(mChildOf, trBan, arg, &err);
        if (!err && r && !*(bool*)il2cpp_object_unbox(r)) sembunyi(induk);
    }
    sembunyi(trJarum);
    void* jarum2 = isi(self, oNeedle2);
    if (jarum2) sembunyi(call(mGoTr, jarum2));
    sembunyi(call(mTransform, kph));
    sembunyi(call(mTransform, gigi));
    sembunyi(isi(self, oTurbo));
    sembunyi(trBan);
    if (hp) sembunyi(call(mTransform, hp));
}

static bool posisi(void* kelas, const char* nama, size_t* off) {
    void* f = kelas ? il2cpp_class_get_field_from_name(kelas, nama) : nullptr;
    if (f) *off = il2cpp_field_get_offset(f);
    return f != nullptr;
}

static void pasangDial(void* car, void* comp, void* trans) {
    void* ui = cariKelas("", "UIDial");
    void* mesin = cariKelas("", "EngineV2");
    void* go = cariKelas("UnityEngine", "GameObject");
    void* txt = cariKelas("UnityEngine.UI", "Text");
    if (!ui || !mesin || !go || !txt) return;
    mText = il2cpp_class_get_method_from_name(txt, "get_text", 0);
    mGoTr = il2cpp_class_get_method_from_name(go, "get_transform", 0);
    mParent = il2cpp_class_get_method_from_name(trans, "get_parent", 0);
    mChildOf = il2cpp_class_get_method_from_name(trans, "IsChildOf", 1);
    mScale = il2cpp_class_get_method_from_name(trans, "set_localScale", 1);
    void* gambar = cariKelas("UnityEngine.UI", "Image");
    if (!gambar) return;
    mFill = il2cpp_class_get_method_from_name(gambar, "get_fillAmount", 0);
    if (!mFill || !mText || !mGoTr || !mParent || !mChildOf || !mScale) return;
    if (posisi(ui, "car", &oCar) && posisi(ui, "gearNumberText", &oGear) &&
        posisi(ui, "kphText", &oKph) && posisi(ui, "rpmNeedle", &oNeedle) && posisi(ui, "rpmNeedle2", &oNeedle2) &&
        posisi(ui, "turboPane", &oTurbo) && posisi(ui, "tireBG", &oBan) && posisi(ui, "tireHp", &oHp) && posisi(ui, "hasTurbo", &oPunya) &&
        posisi(car, "<engine>k__BackingField", &oEngine) && posisi(mesin, "rpm", &oRpm) &&
        posisi(mesin, "<rpmMax>k__BackingField", &oRpmMax) &&
        posisi(mesin, "<turbo>k__BackingField", &oBoost))
        kait(ui, (void*)updateDial, &asliDial);
}

static void* mulai(void*) {
    void* lib;
    while (!(lib = dlopen("libil2cpp.so", RTLD_NOLOAD | RTLD_NOW))) sleep(1);
#define AMBIL(name) *(void**)&name = dlsym(lib, #name); if (!name) { status = -1; return nullptr; }
    AMBIL(il2cpp_domain_get) AMBIL(il2cpp_thread_attach)
    AMBIL(il2cpp_domain_get_assemblies) AMBIL(il2cpp_assembly_get_image)
    AMBIL(il2cpp_class_from_name) AMBIL(il2cpp_class_get_method_from_name)
    AMBIL(il2cpp_class_get_field_from_name) AMBIL(il2cpp_field_get_offset)
    AMBIL(il2cpp_runtime_invoke) AMBIL(il2cpp_object_unbox)
    sleep(8);  // tunggu il2cpp selesai inisialisasi
    il2cpp_thread_attach(il2cpp_domain_get());

    void* car = cariKelas("", "DriftCarV4");
    void* comp = cariKelas("UnityEngine", "Component");
    void* trans = cariKelas("UnityEngine", "Transform");
    if (!car || !comp || !trans) { status = -1; return nullptr; }

    mTransform = il2cpp_class_get_method_from_name(comp, "get_transform", 0);
    mPosition = il2cpp_class_get_method_from_name(trans, "get_position", 0);
    mForward = il2cpp_class_get_method_from_name(trans, "get_forward", 0);
    bool a = kait(cariKelas("", "FreeRunOnline"), (void*)freeRun, &asliFree);
    bool d = kait(cariKelas("", "BattleRaceOnline"), (void*)battle, &asliBattle);
    void* up = il2cpp_class_get_method_from_name(car, "Update", 0);
    void* b = il2cpp_class_get_field_from_name(car, "hero_movement");
    void* c = il2cpp_class_get_field_from_name(car, "<isGhost>k__BackingField");
    if (!mTransform || !mPosition || !mForward || !a || !d || !up || !b || !c) { status = -1; return nullptr; }
    fHero = il2cpp_field_get_offset(b);
    fGhost = il2cpp_field_get_offset(c);
    asli = (void (*)(void*, void*))*(void**)up;
    *(void**)up = (void*)update;
    pasangDial(car, comp, trans);
    status = 1;
    return nullptr;
}

// Isi: [status, jumlahMobil, adaPemain, jumlahTitik, kanan1, depan1, ...]
extern "C" JNIEXPORT void JNICALL
Java_radar_Radar_ambil(JNIEnv* env, jclass, jfloatArray keluar) {
    float d[100] = {0};
    d[0] = status;
    pthread_mutex_lock(&kunci);
    double t = now();
    Car* saya = nullptr;
    for (Car& c : cars) {
        if (!c.ptr || t - c.seen > 0.3) continue;
        d[1]++;
        if (c.pemain && !saya) saya = &c;
    }
    if (saya && t - online < 0.5) {
        d[2] = 1;
        int n = 0;
        for (Car& o : cars) {
            if (&o == saya || !o.ptr || t - o.seen > 0.3) continue;
            float dx = o.pos.x - saya->pos.x, dz = o.pos.z - saya->pos.z;
            d[4 + n * 3] = dx * saya->dir.z - dz * saya->dir.x;  // kanan
            d[5 + n * 3] = dx * saya->dir.x + dz * saya->dir.z;  // depan
            d[6 + n * 3] = atan2f(o.dir.x * saya->dir.z - o.dir.z * saya->dir.x,
                                  o.dir.x * saya->dir.x + o.dir.z * saya->dir.z) * 57.2958f;
            n++;
        }
        d[3] = n;
    }
    pthread_mutex_unlock(&kunci);
    env->SetFloatArrayRegion(keluar, 0, 100, d);
}

// Isi: [tampil, kmh, gigi, rpm, turbo]
extern "C" JNIEXPORT void JNICALL
Java_radar_Radar_speedo(JNIEnv* env, jclass, jfloatArray keluar) {
    float d[6] = {0};
    pthread_mutex_lock(&kunci);
    if (now() - dialAktif < 0.3) {
        d[0] = 1;
        for (int i = 0; i < 5; i++) d[i + 1] = dial[i];
    }
    pthread_mutex_unlock(&kunci);
    env->SetFloatArrayRegion(keluar, 0, 6, d);
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM*, void*) {
    pthread_t t;
    pthread_create(&t, nullptr, mulai, nullptr);
    pthread_detach(t);
    return JNI_VERSION_1_6;
}
