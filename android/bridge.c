#include "player.h"
#include "core/memory.h"
#include "game/audio.h"
#include <android/bitmap.h>
#include <android/log.h>
#include <jni.h>
#include <string.h>

#define JNI_FN(name) Java_org_earthbound_us_NativeGame_##name
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "EarthBound", __VA_ARGS__)
static bool initialized, booted;
_Static_assert(EB_WIDTH==352 && EB_HEIGHT==224 && EB_SAMPLES==534,"Android frame layout");

/* Null means success. The error string is safe to show without exposing a path. */
JNIEXPORT jstring JNICALL JNI_FN(open)(JNIEnv *env,jclass cls,jstring folder) {
    (void)cls;
    if (!initialized) {
        const char *path=(*env)->GetStringUTFChars(env,folder,NULL);
        if (!path) return NULL;
        initialized=eb_set_folder(path);
        (*env)->ReleaseStringUTFChars(env,folder,path);
    }
    if (!initialized) return (*env)->NewStringUTF(env,eb_message(EB_CANNOT_WRITE));
    EbResult r=eb_cache();
    if (r==EB_OK) LOG("Verified local game cache");
    return r==EB_OK ? NULL : (*env)->NewStringUTF(env,r==EB_NO_CACHE ? "" : eb_message(r));
}

JNIEXPORT jstring JNICALL JNI_FN(importGame)(JNIEnv *env,jclass cls,jbyteArray bytes) {
    (void)cls;
    if (!initialized || booted) return (*env)->NewStringUTF(env,"Close the game and try again.");
    jsize len=(*env)->GetArrayLength(env,bytes);
    jbyte *buf=(*env)->GetByteArrayElements(env,bytes,NULL);
    if (!buf) return NULL;
    EbResult r=eb_import_memory((uint8_t *)buf,(size_t)len);
    (*env)->ReleaseByteArrayElements(env,bytes,buf,JNI_ABORT);
    if (r==EB_OK) LOG("US cartridge converted. %d resources verified",RESOURCE_COUNT);
    return r==EB_OK ? NULL : (*env)->NewStringUTF(env,eb_message(r));
}

JNIEXPORT jboolean JNICALL JNI_FN(boot)(JNIEnv *env,jclass cls) {
    (void)env; (void)cls;
    if (!booted) booted=eb_boot();
    return booted;
}

JNIEXPORT jint JNICALL JNI_FN(step)(JNIEnv *env,jclass cls,jint pad,jobject bitmap,jshortArray audio,jint speed) {
    (void)cls;
    if (!booted || (speed!=1 && speed!=3) || (*env)->GetArrayLength(env,audio)!=2*EB_SAMPLES)
        return -1;
    for (int i=0;i<speed;i++) eb_tick((uint16_t)pad);
    void *pixels=NULL;
    AndroidBitmapInfo info;
    if (AndroidBitmap_getInfo(env,bitmap,&info)!=ANDROID_BITMAP_RESULT_SUCCESS ||
        info.width!=EB_WIDTH || info.height!=EB_HEIGHT || info.format!=ANDROID_BITMAP_FORMAT_RGB_565 ||
        AndroidBitmap_lockPixels(env,bitmap,&pixels)!=ANDROID_BITMAP_RESULT_SUCCESS) return -1;
    if (info.stride==sizeof eb_pixels[0]) memcpy(pixels,eb_pixels,sizeof eb_pixels);
    else for (int y=0;y<EB_HEIGHT;y++)
        memcpy((uint8_t*)pixels+info.stride*y,eb_pixels[y],sizeof eb_pixels[y]);
    AndroidBitmap_unlockPixels(env,bitmap);
    (*env)->SetShortArrayRegion(env,audio,0,2*EB_SAMPLES,eb_pcm);
    return eb_save_failed() ? 1 : 0;
}

JNIEXPORT jboolean JNICALL JNI_FN(hasSnapshot)(JNIEnv *env,jclass cls,jboolean automatic) {
    (void)env; (void)cls;
    return eb_has_snapshot(automatic);
}

JNIEXPORT jboolean JNICALL JNI_FN(snapshot)(JNIEnv *env,jclass cls,jboolean restore,jboolean automatic) {
    (void)env; (void)cls;
    bool ok=eb_snapshot(restore,automatic);
    LOG("%s %s %s at tick %u",automatic?"Suspend":"Quick",restore?"load":"save",
        ok?"OK":"failed",core.play_timer);
    return ok;
}

JNIEXPORT jbyteArray JNICALL JNI_FN(exportSave)(JNIEnv *env,jclass cls,jboolean backup) {
    (void)cls;
    uint8_t sram[EB_SRAM_SIZE];
    if (!(backup ? eb_backup_sram(sram):eb_copy_sram(sram))) return NULL;
    jbyteArray bytes=(*env)->NewByteArray(env,sizeof sram);
    if (bytes) (*env)->SetByteArrayRegion(env,bytes,0,sizeof sram,(const jbyte *)sram);
    return bytes;
}

JNIEXPORT jboolean JNICALL JNI_FN(installSave)(JNIEnv *env,jclass cls,jbyteArray bytes) {
    (void)cls;
    uint8_t sram[EB_SRAM_SIZE];
    if ((*env)->GetArrayLength(env,bytes)!=sizeof sram) return false;
    (*env)->GetByteArrayRegion(env,bytes,0,sizeof sram,(jbyte *)sram);
    return eb_install_sram(sram,sizeof sram);
}

JNIEXPORT jboolean JNICALL JNI_FN(restart)(JNIEnv *env,jclass cls) {
    (void)env; (void)cls;
    return eb_restart();
}
