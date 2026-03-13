// Copyright (c) obstino-org. All rights reserved.
// Licensed under the MIT License.

#include <jni.h>
#include <string>

#include <map>
#include <numeric>
#include <algorithm>
#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <thread>
#include <locale>
#include <codecvt>
#include <regex>
#include <deque>
#include <mutex>
#include <math.h>
#include <android/log.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>

//#include <corecrt_math_defines.h>
#include "onnxruntime/onnxruntime_cxx_api.h"
#include "onnxruntime/nnapi_provider_factory.h"
//#include "onnxruntime/core/providers/nnapi/nnapi_provider_factory.h"
#include "gzip/compress.hpp"
#include "nemo_inference.h"
#include "nemo_realfeed.h"
#include "nemo_punct_capit.h"
#include "stream.h"

using namespace std;

shared_ptr<NeMoRealFeed> nrf = nullptr;
shared_ptr<NeMoPC> npc = nullptr;
shared_ptr<MainStream> stream = nullptr;

void newTextCallback(wstring textUTF8) {
    /*static std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;

    string stringTextUTF8;
    for(wchar_t c: textUTF8)
        stringTextUTF8 += (char)c;
    textUTF8 = converter.from_bytes(stringTextUTF8);*/

    wstring prevText = stream->getText();
    PC_WordToks wtPrevFullText(prevText);
    PC_WordToks wtNewFullText(textUTF8);

    auto t0 = chrono::high_resolution_clock::now();
    wstring newFullText = npc->punctuateAndCapitalize(wtPrevFullText, wtNewFullText).toString();
    auto t1 = chrono::high_resolution_clock::now();
    __android_log_print(ANDROID_LOG_INFO, "UHO2", "P&C inference time = %lli ms", chrono::duration_cast<chrono::milliseconds>(t1-t0).count());

    stream->setText(newFullText);
    //stream->setText(textUTF8);
}

extern "C" JNIEXPORT jstring /*JNICALL*/ Java_com_obstino_uho_1izpis_MainViewModel_nativeGetNewText(
        JNIEnv* env,
        jobject mainService) {
    //return env->NewStringUTF(stream->getNewText().c_str());

    //string outText = stream->getNewText();
    //wstring outTextCorrected = Whisper::utf8TextToWstring(outText);
    //std::wstring_convert<std::codecvt_utf8<wchar_t>, wchar_t> converter;
    //return env->NewStringUTF(converter.to_bytes(outTextCorrected.c_str()).c_str());

    wstring outText = stream->getText();

    std::wstring_convert<std::codecvt_utf8<wchar_t>, wchar_t> converter;
    return env->NewStringUTF(converter.to_bytes(outText.c_str()).c_str());
}

extern "C" JNIEXPORT jfloat /*JNICALL*/ Java_com_obstino_uho_1izpis_MainViewModel_nativeGetTimeASR(
        JNIEnv* env,
        jobject mainService) {
    return stream->getTimeASR();
}

// interface between Java code that records audio and C++ code that will use that audio
extern "C" JNIEXPORT void JNICALL
Java_com_obstino_uho_1izpis_MainViewModel_nativeAddNewAudio(
        JNIEnv* env,
        jobject mainService,
        jfloatArray audioArray) {
    jsize audioSize = env->GetArrayLength(audioArray);
    jfloat *audio = env->GetFloatArrayElements(audioArray, nullptr);

    vector<float> audioVect = vector<float>(audio, audio + audioSize);
    stream->addNewAudio(audioVect);

    env->ReleaseFloatArrayElements(audioArray, audio, 0);
}

extern "C" JNIEXPORT void JNICALL
Java_com_obstino_uho_1izpis_MainViewModel_nativeStartASR(
        JNIEnv* env,
        jobject mainService,
        jobject assetManager)
{
    AAssetManager *manager = AAssetManager_fromJava(env, assetManager);
    if(nrf != nullptr)  // don't start if NeMoRealFeed object already exists
        return;

    __android_log_print(ANDROID_LOG_INFO, "UHO2", "Creating new MainStream object");
    stream = make_shared<MainStream>();
    __android_log_print(ANDROID_LOG_INFO, "UHO2", "Creating new NeMoRealFeed object");
    nrf = make_shared<NeMoRealFeed>(manager);
    __android_log_print(ANDROID_LOG_INFO, "UHO2", "Creating new NeMoPC object");
    npc = make_shared<NeMoPC>(manager);

    // set frame step (bridge code)
    //__android_log_print(ANDROID_LOG_INFO, "UHO2", "stepSetting = %.2f", stepSetting);
    //wrf->config.frameStepSeconds = stepSetting;

    __android_log_print(ANDROID_LOG_INFO, "UHO2", "Calling NeMoBeginFeed");
    nrf->NeMoBeginFeed(newTextCallback, stream);
    __android_log_print(ANDROID_LOG_INFO, "UHO2", "Called OK.");
}

extern "C" JNIEXPORT void JNICALL
Java_com_obstino_uho_1izpis_MainViewModel_nativePauseResumeASR(
        JNIEnv* env,
        jobject mainService,
        jboolean pause) {
    if (nrf == nullptr)
        return;

    nrf->NeMoPauseResume(pause);
    __android_log_print(ANDROID_LOG_INFO, "UHO2", "Calling NeMoPauseResume");
}

extern "C" JNIEXPORT void JNICALL
Java_com_obstino_uho_1izpis_MainViewModel_nativeStopASR(
        JNIEnv* env,
        jobject mainService) {
    if(nrf == nullptr)
        return;

    nrf->NeMoStopFeed();

    while(nrf->looperThread.joinable()) {   // TODO: check if it's sufficient to check joinable
        this_thread::sleep_for(chrono::milliseconds (100));
    }

    nrf = nullptr;
}
