// Copyright (c) obstino-org. All rights reserved.
// Licensed under the MIT License.

#ifndef NEMO_REALFEED_H
#define NEMO_REALFEED_H

#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#include <stdio.h>
#include <iostream>
#include <thread>
#include <chrono>
#include <cstdint>
#include <random>
#include <set>
//#include <io.h>	// setmode UTF8
#include <fcntl.h>	// -||-
#include <android/log.h>
#include "logmel_nemo.h"
#include "nemo_inference.h"
#include "vad.h"
#include "nemo_vad.h"
#include "nemo_sortformer.h"
#include "stream.h"
#include "levenshtein.h"

class NeMoRealFeed {
public:
    float captureStepSeconds = 0.6f; //0.75f;    // every captureStepSeconds, obtain new audio
    float captureWindowSeconds = 5.0f; //6.0f; // speech recognition audio buffer size
    float enduringSilenceCount = 2.0f;  // in MainActivity, this many seconds need to be silent to print empty line
    float overlapTextWindow = 0.5f; // 2.0f // longest segment length that will be aligned (larger value corrects more text from past)

    float audioPaddingTime = 0.5f;   // how much audio will be padded on left and right

    bool removeUnfinishedWord = true;   // don't guess last word
    //float compressFactor = 1.0f;    // Experimental! better to set to 1.0

	atomic<bool> stopLooperThread{ false };
    atomic<bool> pauseLooperThread{ false };
	thread looperThread;

    NeMoInference model;
    //SileroVAD vad;
    NeMoVAD nemoVad;

    NeMoSortformer sortformer;

    //NeMoRealFeed(AAssetManager *manager): model(manager, "v2.onnx"), vad(manager, "silero_vad_16k_op15_NEW.onnx") {
    NeMoRealFeed(AAssetManager *manager): model(manager, "v2.onnx"), nemoVad(manager, "marblenet2.onnx", 5.0f), sortformer(manager, "sf21.int8.shrink.onnx", 9.92f) {
        /*
        __android_log_print(ANDROID_LOG_INFO, "UHO1", "reading wave asset");
        vector<float> audio = readWaveAsset(manager, "test2.wav");
        __android_log_print(ANDROID_LOG_INFO, "UHO1", "calling forward");
        auto t0 = chrono::high_resolution_clock::now();
        NeMoInference::NeMoOut out = model.forward(audio);
        auto t1 = chrono::high_resolution_clock::now();
        __android_log_print(ANDROID_LOG_INFO, "UHO2", "FIRST model.forward took %i ms", (int)chrono::duration_cast<chrono::milliseconds>(t1-t0).count());
        NeMoInference::WordLevelOutput wlOut = model.convertTokensToWords(out);
        string word;
        if(!wlOut.words.empty())
            word = string(wlOut.words[0].begin(), wlOut.words[0].end());
        __android_log_print(ANDROID_LOG_INFO, "UHO2", "Got %i words. First one is %s", (int)wlOut.words.size(), word.c_str());
        */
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

	bool NeMoBeginFeed(void (*f)(wstring fullText), shared_ptr<MainStream> stream) {
		if (looperThread.joinable())
			return false;	// signalize that thread is still running, and that whisperStopFeed should be called first

		stopLooperThread = false;
		looperThread = thread(&NeMoRealFeed::inferenceLoopASR, this, f, stream);
		return true;
	}

	void NeMoStopFeed() {
		stopLooperThread = true;
	}

    void NeMoPauseResume(bool pause) {
        pauseLooperThread = pause;
    }

    NeMoInference::WordLevelOutput align(NeMoInference::WordLevelOutput fullText, NeMoInference::WordLevelOutput lastText)
    {
        NeMoInference::WordLevelOutput fullTextOut = fullText;
        NeMoInference::WordLevelOutput modLastText = lastText;

        // erase lastText's timestamps that extend beyond fullText's last timestamp
        float maxDiff = 0.3;
        while (modLastText.timestamps.size() && fullText.timestamps.size()) {
            float tmpLastEndTimestamp = modLastText.timestamps[modLastText.timestamps.size() - 1];
            float fullTextEndTimestamp = fullText.timestamps[fullText.timestamps.size() - 1];
            if (tmpLastEndTimestamp - fullTextEndTimestamp > maxDiff) {
                modLastText.timestamps.pop_back();
                modLastText.words.pop_back();   // added on 5.10.2025
            }
            else
                break;
        }

        int shift = 0;
        int maxShift = fullText.timestamps.size(); //std::min(fullText.timestamps.size(), modLastText.timestamps.size());    // leave it this way for now

        int optimalShift = shift;
        float optimalDTW = std::numeric_limits<float>::max();

        while (shift <= maxShift) {
            NeMoInference::WordLevelOutput tmpFull = fullText;
            NeMoInference::WordLevelOutput tmpLast = modLastText; //lastText;

            // leave only last "shift" entries in tmpFull
            tmpFull.timestamps.erase(tmpFull.timestamps.begin(), tmpFull.timestamps.end() - shift);
            tmpFull.words.erase(tmpFull.words.begin(), tmpFull.words.end() - shift); // added on 5.10.2025
            // leave only first "shift" entries in tmpLast
            if (shift < tmpLast.timestamps.size()) {
                tmpLast.timestamps.erase(tmpLast.timestamps.begin() + shift, tmpLast.timestamps.end());
                tmpLast.words.erase(tmpLast.words.begin() + shift, tmpLast.words.end());    // added on 5.10.2025
            }

            // break if first timestamp is less than zero
            if (tmpFull.timestamps.size() && tmpFull.timestamps[0] < 0.0f)
                break;

            // COMMENTED ON 5.10.2025
            //float dtwDist = DTW(tmpFull.timestamps, tmpLast.timestamps);
            //if (dtwDist < optimalDTW) {
            //    optimalDTW = dtwDist;
            //    optimalShift = shift;
            //}

            // ADDED ON 5.10.2025 (DTW times Levenshtein distance as a metric)
            float dtwDist = DTW(tmpFull.timestamps, tmpLast.timestamps);
            float levDist = levenshteinDist(tmpFull.toString(), tmpLast.toString());
            //wcout << "tmpFull: " << tmpFull.toString() << endl;
            //wcout << "tmpLast: " << tmpLast.toString() << endl;
            //wcout << "levDist: " << levDist << endl << endl;
            __android_log_print(ANDROID_LOG_INFO, "UHO3", "tmpFull: %ls\ntmpLast: %ls\nlevDist: %.2f\tdtwDist: %.2f", tmpFull.toString().c_str(), tmpLast.toString().c_str(), levDist, dtwDist);

            float mulDist = (float)levDist * dtwDist; //dtwDist;    // dtwDist * (float)levDist
            if (mulDist < optimalDTW) {
                optimalDTW = mulDist;
                optimalShift = shift;
            }

            //wprintf(L"tmpFull timestamps: %s\ntmpLast timestamps: %s\n", tmpFull.toStringTimestamps().c_str(), tmpLast.toStringTimestamps().c_str());
            //wprintf(L"dtwDist: %.2f\n", dtwDist);
            //getchar();
            //wcout << "fullsize: " << tmpFull.timestamps.size() << "; lastsize: " << tmpLast.timestamps.size() << endl;
            shift++;
        }
        // wprintf(L"optimalShift = %i, optimalDTW = %.2f\n", optimalShift, optimalDTW);
        //__android_log_print(ANDROID_LOG_INFO, "UHO3", "optimalShift = %i, optimalDTW = %.2f\n", optimalShift, optimalDTW);

        // erase last "optimalShift" entries
        fullTextOut.timestamps.erase(fullTextOut.timestamps.end() - optimalShift, fullTextOut.timestamps.end());
        fullTextOut.words.erase(fullTextOut.words.end() - optimalShift, fullTextOut.words.end());

        // insert "lastText" to end of "fullTextOut"
        fullTextOut.timestamps.insert(fullTextOut.timestamps.end(), lastText.timestamps.begin(), lastText.timestamps.end());
        fullTextOut.words.insert(fullTextOut.words.end(), lastText.words.begin(), lastText.words.end());

        return fullTextOut;
    }

	void inferenceLoopASR(void (*fTextCallback)(wstring addedTextUTF8), shared_ptr<MainStream> stream) {
        vector<float> fullAudio = vector<float>((int)(16000.0f * captureWindowSeconds), 0.0f);
        NeMoInference::WordLevelOutput wlFullText;
        vector<float> spkChgTimestamps;

		while (stopLooperThread == false) {
            if(pauseLooperThread == true) {
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                continue;
            }

            auto timer0 = chrono::high_resolution_clock::now();
            vector<float> audioChunk = stream->getNextAudioChunk(captureStepSeconds);


            // Add VAD functionality, so that silence/noise doesn't produce text
            /*
            static vector<float> prevAudioChunk = vector<float>(audioChunk.size(), 0.0f);
            static bool vadPrevAllSilence = true;   // true if in prev. iter. there was all silence
            int vadSpeechBeginSample = 0;

            bool vadAllSilence = true;
            int vadSamples = vad.audioChunkSize;
            vector<float> normChunk = audioChunk;//PreemphasizeAndNormalize(audioChunk);
            do {
                vector<float> subChunk = vector<float>(normChunk.begin(), std::min(normChunk.end(), normChunk.begin() + vadSamples));
                subChunk.resize(vad.audioChunkSize);
                subChunk = PreemphasizeAndNormalize(subChunk);

                float vadThreshold = 0.5f; //0.5f;
                if (vad.forward(subChunk) > vadThreshold) {
                    vadAllSilence = false;
                    //break;    // <-- don't break, because we want to pass through all audio chunks for reliable voice detection
                }

                if(vadAllSilence == true)
                    vadSpeechBeginSample += subChunk.size();

                normChunk.erase(normChunk.begin(), std::min(normChunk.end(), normChunk.begin() + vadSamples));
            } while (normChunk.size());

            //__android_log_print(ANDROID_LOG_INFO, "UHO2", "VAD == %s", (vadAllSilence)?"Silence":"SOUND");

            if(!vadAllSilence && vadPrevAllSilence) {
                //__android_log_print(ANDROID_LOG_INFO, "UHO2", "INCLUDING? vadSpeechBeginSeconds=%.2f", (double)vadSpeechBeginSample/16000.0);
                int numSilenceSamplesIncluded = (int)(16000.0f * 0.2f);   // 0.2 seconds of silence is included (prepended)
                if(vadSpeechBeginSample < numSilenceSamplesIncluded) {
                    int numSamplesFromPrevIteration = numSilenceSamplesIncluded - vadSpeechBeginSample;
                    if(fullAudio.size() > numSamplesFromPrevIteration && prevAudioChunk.size() > numSamplesFromPrevIteration) {
                        __android_log_print(ANDROID_LOG_INFO, "UHO2", "INCLUDING %.2f SECONDS from prevAudioChunk", (double)numSamplesFromPrevIteration/16000.0);
                        // replace last "numSamplesFromPrevIteration" inside fullAudio with silence from previous audio chunk
                        fullAudio.erase(fullAudio.end() - numSamplesFromPrevIteration, fullAudio.end());
                        fullAudio.insert(fullAudio.end(), prevAudioChunk.end() - numSamplesFromPrevIteration, prevAudioChunk.end());
                    }
                }
            }

            prevAudioChunk = audioChunk;
            if (vadAllSilence == true) {
                for (int i = 0; i < audioChunk.size(); i++)
                    audioChunk[i] = 0.0f;
            }

            vadPrevAllSilence = vadAllSilence;
            */

            static vector<float> prevSilentChunks;
            float memoryPrevSilentChunks = 1.0f;    // in seconds (must be shorter than captureWindowSeconds)
            float minSilenceBeforeMuting = 2.0f;
            float currSilence = 0.0f;

            bool vadAllSilence = (nemoVad.streamHasSpeech(audioChunk) == false);
            static float silenceDuration = 0.0f;

            __android_log_print(ANDROID_LOG_INFO, "UHO2", "NeMoVAD: %s", (vadAllSilence)?"Silence":"SOUND");

            if (vadAllSilence) {
                // append current audio chunk to end of previous silent chunks and limit its duration to "memoryPrevSilentChunks"
                prevSilentChunks.insert(prevSilentChunks.end(), audioChunk.begin(), audioChunk.end());
                int numEraseFromStart = (int)prevSilentChunks.size() - (int)(16000.0f * memoryPrevSilentChunks);
                if (numEraseFromStart > 0)
                    prevSilentChunks.erase(prevSilentChunks.begin(), prevSilentChunks.begin() + numEraseFromStart);

                currSilence = (float)audioChunk.size() / 16000.0f;
                silenceDuration += currSilence;
            }

            if (!vadAllSilence && silenceDuration > 0.0f) {
                __android_log_print(ANDROID_LOG_INFO, "UHO2", "NeMoVAD: replacing last %.2f seconds",  (float)prevSilentChunks.size()/16000.0f);
                // Insert previous audio chunks in place of what were zeros
                fullAudio.erase(fullAudio.end() - (int)prevSilentChunks.size(), fullAudio.end());
                fullAudio.insert(fullAudio.end(), prevSilentChunks.begin(), prevSilentChunks.end());
                silenceDuration = 0.0f;
                prevSilentChunks.clear();
            }

            if (silenceDuration > currSilence && silenceDuration > minSilenceBeforeMuting) {
                __android_log_print(ANDROID_LOG_INFO, "UHO2", "NeMoVAD: all silence for last %.2f seconds; muting", silenceDuration);
                for (int i = 0; i < audioChunk.size(); i++)
                    audioChunk[i] = 0.0f;
            }
            // -------------------------------------------------------

            fullAudio.insert(fullAudio.end(), audioChunk.begin(), audioChunk.end());

            int diff = (int)fullAudio.size() - (int)(captureWindowSeconds * (float)16000);
            if (diff > 0) {
                fullAudio.erase(fullAudio.begin(), fullAudio.begin() + diff);
                fullAudio.insert(fullAudio.begin(), (int)(16000.0f * audioPaddingTime), 0.0f);
                diff -= (int)(16000.0 * audioPaddingTime);
            }

            // Shift timestamps of wlFullText by same amount of samples we erased from fullAudio (time=diff/sample_rate)
            if (diff > 0)
            {
                float dt = (float)diff / (float)16000.0;
                for (int i = 0; i < wlFullText.timestamps.size(); i++)
                    wlFullText.timestamps[i] -= dt;

                // time shift timestamps from previous iterations
                for (float& time : spkChgTimestamps)
                    time -= dt;
                //wcout << "MOD FULL timestamps:\n" << wlFullText.toStringTimestamps() << endl;
            }

            vector<float> normFullAudio = PreemphasizeAndNormalize(fullAudio);
            normFullAudio.insert(normFullAudio.end(), (int)(16000.0f * audioPaddingTime), 0.0f);

            auto t0 = chrono::high_resolution_clock::now();
            NeMoInference::NeMoOut modelOut = model.forward(normFullAudio);
            auto t1 = chrono::high_resolution_clock::now();
            __android_log_print(ANDROID_LOG_INFO, "UHO2", "model.forward took %lld ms", chrono::duration_cast<chrono::milliseconds>(t1-t0).count());

            NeMoInference::WordLevelOutput wlOut = model.convertTokensToWords(modelOut);
            NeMoInference::WordLevelOutput wlMod;

            // Remove first few tokens that begin at < 0.5 s
            for (int i = 0; i < wlOut.timestamps.size(); i++) {
                // shift timestamps by padding time
                wlOut.timestamps[i] -= audioPaddingTime;    // ADDED 19.10.2025

                if (wlOut.timestamps[i] < 0.5)
                    continue;

                wlMod.timestamps.push_back(wlOut.timestamps[i]);
                wlMod.words.push_back(wlOut.words[i]);
            }

            __android_log_print(ANDROID_LOG_INFO, "UHO2", "wlOut words size = %i\n", (int)wlOut.words.size());
            __android_log_print(ANDROID_LOG_INFO, "UHO2", "Orig: %ls\nPartial: %ls\n", wlOut.toString().c_str(), wlMod.toString().c_str());
            //wcout << "Orig:\n" << wlOut.toString() << "\nPartial:\n" << wlMod.toString() << endl;

            // Erase all newly recognized wlMod tokens that are more than 2 seconds before
            // previous full text's end token timestamp
            float lastFullTextTimestamp = 0.0f;
            if (wlFullText.timestamps.size())
                lastFullTextTimestamp = wlFullText.timestamps[wlFullText.timestamps.size() - 1];
            while (wlMod.words.size()) {
                if (wlMod.timestamps[0] < (lastFullTextTimestamp - overlapTextWindow)) {
                    wlMod.words.erase(wlMod.words.begin(), wlMod.words.begin() + 1);
                    wlMod.timestamps.erase(wlMod.timestamps.begin(), wlMod.timestamps.begin() + 1);
                }
                else break;
            }

            bool removeLast = false;
            // If last word is cut in-between speech (last silence time is low), remove it
            if(removeUnfinishedWord && modelOut.lastSilenceTime < (0.1f + audioPaddingTime) && !wlMod.words.empty()) {
                __android_log_print(ANDROID_LOG_INFO, "UHO2", "IT HAPPENED");
                removeLast = true;
                //wlMod.words.pop_back();
                //wlMod.timestamps.pop_back();
            }

            wlFullText = align(wlFullText, wlMod);
            __android_log_print(ANDROID_LOG_INFO, "UHO2", "FULL: %ls\n", wlFullText.toString().c_str());
            //wcout << "Full:\n" << wlFullText.toString() << endl;

            //if (modelOut.lastSilenceTime > (1.0f + captureStepSeconds)) {
            //    wcout << "CONTINUING, as lastSilenceTime is " << modelOut.lastSilenceTime << endl;
            //    continue;
            //}

            // ##################  SPEAKER CHANGE DETECTION ####################
            detectSpeakerChange(normFullAudio, audioChunk, spkChgTimestamps, wlFullText);
            // #################################################################
            if(removeLast && !wlFullText.words.empty()) {
                wlFullText.words.pop_back();
                wlFullText.timestamps.pop_back();
            }

            if (modelOut.lastSilenceTime > (2.0f + captureStepSeconds)) {
                continue;   // consider sleep 10ms?
            }

            auto timer1 = chrono::high_resolution_clock::now();
            float elapsedSeconds = 0.001f * (float)chrono::duration_cast<chrono::milliseconds>(timer1 - timer0).count();
            stream->setTimeASR(elapsedSeconds);

            fTextCallback(wlFullText.toString2(enduringSilenceCount));
		}

		// wprintf(L"Out of loop!\n");
		looperThread.detach();
		// wprintf(L"Detached looperThread\n");
	}

    void detectSpeakerChange(vector<float> &normFullAudio, vector<float> &audioChunk, vector<float> &spkChgTimestamps, NeMoInference::WordLevelOutput& wlFullText) {
        float normFullAudioSeconds = (float)normFullAudio.size() / 16000.0f;
        float audioChunkSeconds = (float)audioChunk.size() / 16000.0f;

        // find current timestamps (output relative to beginning of audioChunk)
        vector<float> spkChgOut = sortformer.forward2(audioChunk);
        // time shift and append current timestamps, so that they can be aligned with timestamps of words
        for (float& time : spkChgOut) {
            time = normFullAudioSeconds - 2.0f*audioPaddingTime - audioChunkSeconds + time;
            spkChgTimestamps.push_back(time);
        }

        // erase timestamps that aren't relevant anymore (negative times)
        int spkChgRemoveEndIndex = -1;
        for (int i = 0; i < spkChgTimestamps.size(); i++) {
            if (spkChgTimestamps[i] >= 0.0f) {
                spkChgRemoveEndIndex = i;
                break;
            }
        }

        if (spkChgRemoveEndIndex >= 0)
            spkChgTimestamps.erase(spkChgTimestamps.begin(), spkChgTimestamps.begin() + spkChgRemoveEndIndex);

        set<int> closestIndexes;
        for (int i = 0; i < spkChgTimestamps.size(); i++) {
            float spkChgTime = spkChgTimestamps[i];

            // find best alignment of current speaker change time (spkChgTime) with timestamps
            int closestIndex = -1;
            float closestDiff = std::numeric_limits<float>::max();
            for (int j = 0; j < wlFullText.timestamps.size(); j++) {
                float diff = abs(wlFullText.timestamps[j] - spkChgTime);
                if (diff < closestDiff) {
                    closestDiff = diff;
                    closestIndex = j;
                }
            }

            // append "em dash" symbol if speaker change was detected
            if (closestIndex >= 0 && closestIndexes.count(closestIndex) == 0) {
                closestIndexes.insert(closestIndex);

                wstring emDash = L"\u2014";
                if (wlFullText.words[closestIndex].size() && wlFullText.words[closestIndex][0] != emDash[0])
                    wlFullText.words[closestIndex] = emDash + wlFullText.words[closestIndex];
            }
        }
    }
};

#endif
