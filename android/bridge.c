#include "player.h"
#include "hd.h"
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

JNIEXPORT jstring JNICALL JNI_FN(smoothShader)(JNIEnv *env,jclass cls) {
    (void)cls;
    return (*env)->NewStringUTF(env,eb_smooth_shader);
}

JNIEXPORT jstring JNICALL JNI_FN(loadPack)(JNIEnv *env,jclass cls,jstring file,jboolean install) {
    (void)cls;
    const char *path=(*env)->GetStringUTFChars(env,file,NULL);
    if (!path) return NULL;
    HdResult result=eb_hd_load(path,install);
    (*env)->ReleaseStringUTFChars(env,file,path);
    if (result==HD_OK) {
        LOG("HD pack verified: %uX, %u tiles",eb_custom_scale,eb_hd_count);
        return NULL;
    }
    const char *reason=result==HD_IO ? "Couldn't save the pack. Check free space." :
        result==HD_MISSING ? "Pack not found." :
        result==HD_NO_MEMORY ? "Not enough memory for this pack." :
        "Invalid pack. Choose an EarthBound .ebhd file.";
    return (*env)->NewStringUTF(env,reason);
}

JNIEXPORT jint JNICALL JNI_FN(packScale)(JNIEnv *env,jclass cls) {
    (void)env;(void)cls;return eb_custom_scale;
}
JNIEXPORT jint JNICALL JNI_FN(packCount)(JNIEnv *env,jclass cls) {
    (void)env;(void)cls;return eb_hd_count;
}
JNIEXPORT jboolean JNICALL JNI_FN(graphics)(JNIEnv *env,jclass cls,jint mode) {
    (void)env;(void)cls;
    if (!eb_hd_select((EbGraphics)mode)) return false;
    if (mode==EB_POSTCARD) LOG("Graphics: Postcard 8X, %u tiles",eb_postcard_count);
    else LOG("Graphics: %s",mode==EB_CUSTOM?"Custom pack":mode==EB_SMOOTH?"Smooth 4X":"Original");
    return true;
}

JNIEXPORT jint JNICALL JNI_FN(step)(JNIEnv *env,jclass cls,jint pad,jobject bitmap,jshortArray audio,jint speed) {
    (void)cls;
    if (!booted || (speed!=1 && speed!=3) || (*env)->GetArrayLength(env,audio)!=2*EB_SAMPLES)
        return -1;
    if (speed==3) eb_fast_ticks((uint16_t)pad,(uint16_t)pad);
    void *pixels=NULL;
    AndroidBitmapInfo info;
    if (AndroidBitmap_getInfo(env,bitmap,&info)!=ANDROID_BITMAP_RESULT_SUCCESS) return -1;
    unsigned scale=eb_hd_active() ? eb_hd_scale :
        (eb_graphics==EB_SMOOTH && info.width==4*EB_WIDTH ? 4:1);
    size_t stride=EB_WIDTH*scale*sizeof(uint16_t);
    if (info.width!=EB_WIDTH*scale || info.height!=EB_HEIGHT*scale || info.stride<stride ||
        info.format!=ANDROID_BITMAP_FORMAT_RGB_565 ||
        AndroidBitmap_lockPixels(env,bitmap,&pixels)!=ANDROID_BITMAP_RESULT_SUCCESS) return -1;
    // A full 8x frame is over 9 MiB. Write it directly into the locked
    // bitmap when the stride matches, avoiding a second full-frame copy.
    if (eb_hd_active() && info.stride==stride) {
        uint16_t *saved=eb_hd_pixels;
        eb_hd_pixels=pixels;
        eb_tick((uint16_t)pad);
        eb_hd_pixels=saved;
    } else {
        eb_tick((uint16_t)pad);
        const uint16_t *src=eb_hd_active() ? eb_hd_pixels :
            scale==4 ? eb_smooth4x(&eb_pixels[0][0]):&eb_pixels[0][0];
        if (info.stride==stride) memcpy(pixels,src,stride*info.height);
        else for (unsigned y=0;y<info.height;y++)
            memcpy((uint8_t*)pixels+info.stride*y,(const uint8_t *)src+stride*y,stride);
    }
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
