#include <jni.h>
#include <dlfcn.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/mman.h>
#include <cstdint>

typedef void* (*il2cpp_domain_get_t)();
typedef void* (*il2cpp_domain_assembly_open_t)(void* domain, const char* name);
typedef void* (*il2cpp_assembly_get_image_t)(void* assembly);
typedef void* (*il2cpp_class_from_name_t)(void* image, const char* namespaze, const char* name);
typedef void* (*il2cpp_class_get_method_from_name_t)(void* klass, const char* name, int argsCount);
typedef void* (*il2cpp_runtime_invoke_t)(void* method, void* obj, void** params, void** exc);
typedef void* (*il2cpp_thread_attach_t)(void* domain);

struct MethodInfo {
    void* methodPointer;
};

// Снимаем защиту памяти и заменяем начало функции на RET (отключаем метод)
void PatchRet(void* addr) {
    if (!addr) return;
    uintptr_t pageStart = (uintptr_t)addr & ~(getpagesize() - 1);
    mprotect((void*)pageStart, getpagesize() * 2, PROT_READ | PROT_WRITE | PROT_EXEC);
    uint32_t* ptr = (uint32_t*)addr;
    ptr[0] = 0xD65F03C0; // ARM64 RET
    __builtin___clear_cache((char*)ptr, (char*)ptr + 4);
}

void* ModThread(void*) {
    void* handle = nullptr;
    while (!handle) {
        handle = dlopen("libil2cpp.so", RTLD_NOLOAD);
        sleep(1);
    }
    sleep(5);

    auto il2cpp_domain_get = (il2cpp_domain_get_t)dlsym(handle, "il2cpp_domain_get");
    auto il2cpp_domain_assembly_open = (il2cpp_domain_assembly_open_t)dlsym(handle, "il2cpp_domain_assembly_open");
    auto il2cpp_assembly_get_image = (il2cpp_assembly_get_image_t)dlsym(handle, "il2cpp_assembly_get_image");
    auto il2cpp_class_from_name = (il2cpp_class_from_name_t)dlsym(handle, "il2cpp_class_from_name");
    auto il2cpp_class_get_method_from_name = (il2cpp_class_get_method_from_name_t)dlsym(handle, "il2cpp_class_get_method_from_name");
    auto il2cpp_thread_attach = (il2cpp_thread_attach_t)dlsym(handle, "il2cpp_thread_attach");
    auto il2cpp_runtime_invoke = (il2cpp_runtime_invoke_t)dlsym(handle, "il2cpp_runtime_invoke");

    if (!il2cpp_domain_get || !il2cpp_class_from_name) return nullptr;

    void* domain = il2cpp_domain_get();
    il2cpp_thread_attach(domain);

    void* csharpAsm = il2cpp_domain_assembly_open(domain, "Assembly-CSharp");
    void* coreAsm = il2cpp_domain_assembly_open(domain, "UnityEngine.CoreModule");
    if (!csharpAsm || !coreAsm) return nullptr;

    void* csharpImg = il2cpp_assembly_get_image(csharpAsm);
    void* coreImg = il2cpp_assembly_get_image(coreAsm);

    // 1. Бесконечный бег (отключаем уменьшение стамины)
    void* staminaClass = il2cpp_class_from_name(csharpImg, "", "SprintStaminaUI");
    if (staminaClass) {
        void* drain1 = il2cpp_class_get_method_from_name(staminaClass, "DecreaseStamina", 1);
        void* drain0 = il2cpp_class_get_method_from_name(staminaClass, "DecreaseStamina", 0);
        if (drain1) PatchRet(((MethodInfo*)drain1)->methodPointer);
        if (drain0) PatchRet(((MethodInfo*)drain0)->methodPointer);
    }

    // 2. Ускорение (Time.set_timeScale)
    void* timeClass = il2cpp_class_from_name(coreImg, "UnityEngine", "Time");
    void* setTimeScale = il2cpp_class_get_method_from_name(timeClass, "set_timeScale", 1);

    // 3. Поиск активных объектов на сцене (Object.FindObjectOfType)
    void* objectClass = il2cpp_class_from_name(coreImg, "UnityEngine", "Object");
    void* potionMgrClass = il2cpp_class_from_name(csharpImg, "", "PotionEffectManager");
    void* potionClass = il2cpp_class_from_name(csharpImg, "", "PotionEffect");

    void* startEffect = potionClass ? il2cpp_class_get_method_from_name(potionClass, "StartEffect", 0) : nullptr;
    void* stopEffect = potionClass ? il2cpp_class_get_method_from_name(potionClass, "StopEffect", 0) : nullptr;

    // Не даём зельям рентгена и невидимости заканчиваться по таймеру
    if (stopEffect) {
        PatchRet(((MethodInfo*)stopEffect)->methodPointer);
    }

    // Поддерживаем ускорение в игре (не трогая паузу, когда timeScale == 0)
    while (true) {
        sleep(3);
        if (setTimeScale && il2cpp_runtime_invoke) {
            float speed = 1.35f;
            void* args[1] = { &speed };
            il2cpp_runtime_invoke(setTimeScale, nullptr, args, nullptr);
        }
    }
    return nullptr;
}

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    pthread_t ptid;
    pthread_create(&ptid, nullptr, ModThread, nullptr);
    return JNI_VERSION_1_6;
}
