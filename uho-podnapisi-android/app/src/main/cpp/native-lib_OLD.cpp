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
#include "gzip/compress.hpp"
#include "nemo_inference.h"
#include "nemo_realfeed.h"
#include "nemo_punct_capit2.h"
#include "nemo_sortformer.h"
#include "stream.h"

#define STEP_SETTING_SPEED 0
#define STEP_SETTING_ACCURACY 1
double stepSpeed = 1.0;
double stepAccuracy = 2.0;

using namespace std;

shared_ptr<NeMoRealFeed> nrf = nullptr;
shared_ptr<NeMoPC> npc = nullptr;
shared_ptr<MainStream> stream = nullptr;

void newTextCallback(wstring textUTF8) {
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

extern "C" JNIEXPORT jstring JNICALL
Java_com_obstino_uho_1podnapisi_MainService_nativeGetNewText(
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

extern "C" JNIEXPORT void JNICALL
Java_com_obstino_uho_1podnapisi_MainService_nativeResetText(
        JNIEnv* env,
        jobject mainService) {
    if(nrf == nullptr)
        return;

    nrf->resetAudioText = true;
}

extern "C" JNIEXPORT jfloat /*JNICALL*/ Java_com_obstino_uho_1podnapisi_MainService_nativeGetTimeASR(
        JNIEnv* env,
        jobject mainService) {
    return stream->getTimeASR();
}

// interface between Java code that records audio and C++ code that will use that audio
extern "C" JNIEXPORT void JNICALL
Java_com_obstino_uho_1podnapisi_MainService_nativeAddNewAudio(
        JNIEnv* env,
        jobject mainService,
        jfloatArray audioArray) {
    jsize audioSize = env->GetArrayLength(audioArray);
    jfloat *audio = env->GetFloatArrayElements(audioArray, nullptr);

    vector<float> audioVect = vector<float>(audio, audio + audioSize);
    stream->addNewAudio(audioVect);

    env->ReleaseFloatArrayElements(audioArray, audio, 0);
}

vector<float> readWaveAsset(AAssetManager *manager, char *assetFileName);

extern "C" JNIEXPORT void JNICALL
Java_com_obstino_uho_1podnapisi_MainService_nativeStartASR(
        JNIEnv* env,
        jobject mainService,
        jobject assetManager)
{
    AAssetManager *manager = AAssetManager_fromJava(env, assetManager);
    if(nrf != nullptr)
        return;

    __android_log_print(ANDROID_LOG_INFO, "UHO2", "Creating new MainStream object");
    stream = make_shared<MainStream>();
    stream->setText(L"Podnapisi bodo prikazani tukaj.");

    __android_log_print(ANDROID_LOG_INFO, "UHO2", "Creating new NeMoRealFeed object");
    nrf = make_shared<NeMoRealFeed>(manager);
    __android_log_print(ANDROID_LOG_INFO, "UHO2", "Creating new NeMoPC object");
    npc = make_shared<NeMoPC>(manager, "nlp_tc_pc.int8.onnx", "sloberta_vocab.txt", TokenizerType::RoBERTa, {L"", L"!", L",", L".", L"?"}, true, true);

    // set frame step (bridge code)
    //__android_log_print(ANDROID_LOG_INFO, "UHO2", "stepSetting = %.2f", stepSetting);
    //wrf->config.frameStepSeconds = stepSetting;

    __android_log_print(ANDROID_LOG_INFO, "UHO2", "Calling NeMoBeginFeed");
    nrf->NeMoBeginFeed(newTextCallback, stream);
    __android_log_print(ANDROID_LOG_INFO, "UHO2", "Called OK.");
}

extern "C" JNIEXPORT void JNICALL
Java_com_obstino_uho_1podnapisi_MainService_nativeStopASR(
        JNIEnv* env,
        jobject mainService,
        jobject assetManager) {
    nrf->NeMoStopFeed();

    while(nrf->looperThread.joinable()) {   // TODO: check if it's sufficient to check joinable
        this_thread::sleep_for(chrono::milliseconds (100));
    }

    nrf = nullptr;
}

vector<float> readWaveAsset(AAssetManager *manager, char *assetFileName) {
    AAsset *asset = AAssetManager_open(manager, assetFileName, AASSET_MODE_BUFFER);
    uint8_t *buffer = (uint8_t*)AAsset_getBuffer(asset);
    long len = AAsset_getLength(asset);

    // skip 44 bytes (headers and everything), assume we have 16kHz mono WAV file
    short *v = (short*)((unsigned long)buffer + 44);
    unsigned long vSize = (len - 44)/2;

    // convert to floating point
    vector<float> ret;
    for(int i = 0; i < vSize; i++)
        ret.push_back((float)v[i] / 32768.0f);

    return ret;
}
