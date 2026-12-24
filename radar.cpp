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

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM*, void*) {
    pthread_t t;
    pthread_create(&t, nullptr, mulai, nullptr);
    pthread_detach(t);
    return JNI_VERSION_1_6;
}
