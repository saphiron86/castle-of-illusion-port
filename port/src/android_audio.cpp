#include "android_audio.h"

#include <SDL3/SDL.h>
#include <jni.h>

#include <algorithm>

int android_hdmi_channels()
{
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!env || !activity)
        return 0;
    int most = 0;
    if (env->PushLocalFrame(64) == 0) {
        jclass context = env->GetObjectClass(activity);
        jmethodID service = env->GetMethodID(context, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
        jobject manager = env->CallObjectMethod(activity, service, env->NewStringUTF("audio"));
        if (manager && !env->ExceptionCheck()) {
            jmethodID devices = env->GetMethodID(env->GetObjectClass(manager), "getDevices",
                                                 "(I)[Landroid/media/AudioDeviceInfo;");
            auto list = static_cast<jobjectArray>(env->CallObjectMethod(manager, devices, 2));    // GET_DEVICES_OUTPUTS
            for (jsize i = 0; list && !env->ExceptionCheck() && i < env->GetArrayLength(list); i++) {
                if (env->PushLocalFrame(16) != 0)
                    break;
                jobject device = env->GetObjectArrayElement(list, i);
                jclass info = env->GetObjectClass(device);
                const int type = env->CallIntMethod(device, env->GetMethodID(info, "getType", "()I"));
                if (type == 9 || type == 10 || type == 29) {        // HDMI, HDMI ARC, HDMI eARC
                    auto counts = static_cast<jintArray>(
                        env->CallObjectMethod(device, env->GetMethodID(info, "getChannelCounts", "()[I")));
                    if (counts && !env->ExceptionCheck()) {
                        jint* values = env->GetIntArrayElements(counts, nullptr);
                        for (jsize c = 0; values && c < env->GetArrayLength(counts); c++)
                            most = std::max(most, (int)values[c]);
                        if (values)
                            env->ReleaseIntArrayElements(counts, values, JNI_ABORT);
                    }
                }
                env->PopLocalFrame(nullptr);
            }
        }
        if (env->ExceptionCheck())
            env->ExceptionClear();
        env->PopLocalFrame(nullptr);
    }
    env->DeleteLocalRef(activity);
    return most >= 8 ? 8 : most >= 6 ? 6 : 0;
}
