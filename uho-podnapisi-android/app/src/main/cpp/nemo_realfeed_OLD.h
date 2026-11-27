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
#include "nemo_sortformer.h"
#include "vad.h"
#include "nemo_vad.h"
#include "stream.h"
#include "levenshtein.h"
#include "fvad.h"   // https://github.com/dpirch/libfvad/tree/master
#include "dtw.h"

class NeMoRealFeed {
public:
    float captureStepSeconds = 0.6f;//0.0f; //0.75f;    // every captureStepSeconds, obtain new audio
    float captureWindowSeconds = 5.0f; //6.0f; // speech recognition audio buffer size
    //float enduringSilenceCount = 2.0f;  // in PrintoutActivity, this many seconds need to be silent to print empty line
    float overlapTextWindow = 0.5f;//1.5f; // 2.0f // longest segment length that will be aligned (larger value corrects more text from past)

    float audioPaddingTime = 0.5f;   // how much audio will be padded on left and right

    bool removeUnfinishedWord = true;   // don't guess last word
    //float compressFactor = 1.0f;    // Experimental! better to set to 1.0 (but always between 1.0 and 2.0)

    bool useVad = true;

	atomic<bool> stopLooperThread{ false };
    atomic<bool> resetAudioText { false };

	thread looperThread;

    NeMoInference model;
    //SileroVAD vad;
    NeMoVAD nemoVad;

    NeMoSortformer sortformer;

    bool isInferenceReady() { return true; }    // TEST ONLY
    void NeMoPauseResume(bool test) { return ; }    // TEST ONLY
    //NeMoRealFeed(AAssetManager *manager): model(manager, "v2.onnx"), vad(manager) {
    NeMoRealFeed(AAssetManager *manager): model(manager, "v2.onnx", "tokens.txt", false, true, true), nemoVad(manager, "marblenet2.onnx", 5.0f), sortformer(manager, "sf21.int8.shrink.onnx", 4.96f) { //9.92f) {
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

    vector<bool> dilate(vector<bool> v, int numDilate) {
        vector<bool> vOut = v;
        for (int i = 0; i < v.size(); i++)
        {
            int from = std::max(i - numDilate, 0);
            int to = std::min(i + numDilate, (int)v.size() - 1);
            if (v[i] == true) {
                for (int j = from; j <= to; j++)
                    vOut[j] = true;
            }
        }

        return vOut;
    }

    NeMoInference::WordLevelOutput align(NeMoInference::WordLevelOutput fullText, NeMoInference::WordLevelOutput lastText)
    {
        NeMoInference::WordLevelOutput fullTextOut = fullText;
        NeMoInference::WordLevelOutput modLastText = lastText;

        if (lastText.timestamps.size() && fullText.timestamps.size() &&
            lastText.timestamps.back() < fullText.timestamps.back()) {
            wcout << L"NOT ALIGNING: lastText is shorter than fullText!" << endl;
            wcout << L"Last text timestamps: " << lastText.toStringTimestamps() << endl;
            wcout << L"Full text timestamps: " << fullText.toStringTimestamps() << endl;
            return fullText;
        }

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

            // Add at least 1.0f to levDist to give it less weight
            // because otherwise levDist=0 could remove effect of dtwDist.
            // That was found to lead to errors in optimalShift being set to 0
            // and resulting word repeats might happen.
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
        //wprintf(L"optimalShift = %i, optimalDTW = %.2f\n", optimalShift, optimalDTW);

        // erase last "optimalShift" entries
        fullTextOut.timestamps.erase(fullTextOut.timestamps.end() - optimalShift, fullTextOut.timestamps.end());
        fullTextOut.words.erase(fullTextOut.words.end() - optimalShift, fullTextOut.words.end());

        // insert "lastText" to end of "fullTextOut"
        fullTextOut.timestamps.insert(fullTextOut.timestamps.end(), lastText.timestamps.begin(), lastText.timestamps.end());
        fullTextOut.words.insert(fullTextOut.words.end(), lastText.words.begin(), lastText.words.end());

        return fullTextOut;
    }

    bool isAudioAllSilence(vector<float>& audioChunk) {
        bool silent = true;

        for(int i = 0; i < audioChunk.size(); i++) {
            if(audioChunk[i] != 0.0f) {
                silent = false;
                break;
            }
        }

        return silent;
    }

	void inferenceLoopASR(void (*fTextCallback)(wstring addedTextUTF8), shared_ptr<MainStream> stream) {
        int initialFullAudioLength = (int)(16000.0f * captureWindowSeconds);
        vector<float> fullAudio = vector<float>(initialFullAudioLength, 0.0f);
        NeMoInference::WordLevelOutput wlFullText;
        vector<float> spkChgTimestamps;

        float lastSilenceTime = 0.0f;
        bool prevSilence = false;

        fTextCallback(L"");

        auto timer0 = chrono::high_resolution_clock::now();

        while (stopLooperThread == false) {
            if(resetAudioText) {
                fullAudio = vector<float>(initialFullAudioLength, 0.0f);
                wlFullText = NeMoInference::WordLevelOutput();
                stream->setText(L"");
                resetAudioText = false;
            }

            vector<float> audioChunk = stream->getNextAudioChunk(captureStepSeconds);
            if (!audioChunk.size()) {
                //wprintf(L"[inferenceLoopASR] zero size, continuing\n");
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            if(isAudioAllSilence(audioChunk)) { // don't run model inference if all we have is silent audio
                __android_log_print(ANDROID_LOG_INFO, "UHO2", "[inferenceLoopASR] audio is silent, sleeping");
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                timer0 = chrono::high_resolution_clock::now(); // since it was silence, we reset "audio start"-count, i.e. timer0
                continue;
            }

            int vadChunkSize = (int)(16000.0f * 0.020f);
            vector<bool> vadOut = nemoVad.forward(audioChunk, true);

            int numKeep = (int)ceil((float)audioChunk.size() / (float)vadChunkSize);
            if(numKeep < vadOut.size()) // if for some reason audio chunk (about 0.6s) is longer than vad buffer (5s)
                vadOut.erase(vadOut.begin(), vadOut.end() - numKeep);

            int numPrevCopy = 0;
            static vector<bool> vadOutPrev;    // previous vad out (non-dilated)
            static vector<bool> vadOutPrevDilated;    // previous vad out (dilated)
            vector<bool> vadOutDilated;
            vadOutDilated.insert(vadOutDilated.end(), vadOutPrev.begin(), vadOutPrev.end());
            vadOutDilated.insert(vadOutDilated.end(), vadOut.begin(), vadOut.end());
            vadOutDilated = dilate(vadOutDilated, 30);
            for(int i = (int)vadOutPrevDilated.size() - 1; i >= 0; i--) {
                if(vadOutPrevDilated[i] == 1)
                    break;
                if(vadOutDilated[i] == 0)
                    break;
                numPrevCopy++;
            }
            vadOutPrevDilated = vector<bool>(vadOutDilated.begin(), vadOutDilated.begin() + vadOutPrev.size());
            vadOutDilated.erase(vadOutDilated.begin(), vadOutDilated.begin() + vadOutPrev.size());
            vadOutPrev = vadOut;
            vadOut = vadOutDilated;
            //vadOut = dilate(vadOut, /*3*/ 30);
            __android_log_print(ANDROID_LOG_INFO, "UHO2", "vad_out=%i", (int)vadOut[0]);

            vector<float> prevFullAudio = fullAudio;
            vector<float> newAudio;

            static vector<float> prevAudioChunk((int)(captureStepSeconds * 16000.0f));
            {
                // numPrevCopy = std::min(numPrevCopy, 6);
                __android_log_print(ANDROID_LOG_INFO, "UHO2", "numPrevCopy=%i", numPrevCopy);
                int from = std::max((int)prevAudioChunk.size() - numPrevCopy*vadChunkSize, 0);
                int to = (int)prevAudioChunk.size();
                newAudio.insert(newAudio.end(), prevAudioChunk.begin() + from, prevAudioChunk.begin() + to);
            }

            for (int i = 0; i < vadOut.size(); i++) {
                if (vadOut[i] == false)
                    continue;

                int from = i * vadChunkSize;
                int to = std::min((int)audioChunk.size(), from + vadChunkSize);

                newAudio.insert(newAudio.end(), audioChunk.begin() + from, audioChunk.begin() + to);
            }
            prevAudioChunk = audioChunk;
            fullAudio.insert(fullAudio.end(), newAudio.begin(), newAudio.end());

            int fullAudioNewSamples = (int)(fullAudio.size() - prevFullAudio.size());
            if (fullAudioNewSamples == 0) {
                float timeDiff = (float)audioChunk.size() / 16000.0f;

                // append newline character if lastSilenceTime >= 3 seconds
                lastSilenceTime += timeDiff;
                /*if (lastSilenceTime >= 3.0f) {
                    if (!wlFullText.words.empty()) {
                        wstring& lastWord = wlFullText.words.back();
                        if (lastWord.back() != L'*') {
                            wcout << L"adding newline!";
                            lastWord.push_back(L'*');
                        }
                    }
                }*/
                // (end of append code)

                if (prevSilence == false) {
                    __android_log_print(ANDROID_LOG_INFO, "UHO2", "decoding last word, though no new speech in this chunk");
                    //wprintf(L"decoding last word, though no new speech in this chunk\n");
                    prevSilence = true;
                }
                else {
                    __android_log_print(ANDROID_LOG_INFO, "UHO2", "continuing, no new speech in this chunk");
                    fTextCallback(wlFullText.toString(false)); // print, but now include last word (false param)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    timer0 = chrono::high_resolution_clock::now(); // since it was silence, we reset "audio start"-count, i.e. timer0
                    continue;
                }
            }
            else {
                lastSilenceTime = 0.0f;
                prevSilence = false;
            }
            float fullAudioNewTime = (float)fullAudioNewSamples / 16000.0f;

            // erase from beginning of fullAudio, to keep it captureWindowSeconds
            int diff = (int)fullAudio.size() - (int)(captureWindowSeconds * 16000.0f);
            float timeDiff = (float)diff / 16000.0f;
            if (diff > 0)
                fullAudio.erase(fullAudio.begin(), fullAudio.begin() + diff);

            // time shift previous timestamps
            if (timeDiff > 0.0f) {
                for (float& ts : wlFullText.timestamps)
                    ts = ts - timeDiff;

                for (float& ts : spkChgTimestamps)
                    ts = ts - timeDiff;
            }

            // ASR inference
            vector<float> fullAudioPadded = fullAudio;
            fullAudioPadded.insert(fullAudioPadded.begin(), 8000, 0.0f);
            fullAudioPadded.insert(fullAudioPadded.end(), 8000, 0.0f);

            auto t0 = chrono::high_resolution_clock::now();
            NeMoInference::NeMoOut modelOut = model.forward(fullAudioPadded);
            auto t1 = chrono::high_resolution_clock::now();
            __android_log_print(ANDROID_LOG_INFO, "UHO2", "model.forward took %lld ms", chrono::duration_cast<chrono::milliseconds>(t1-t0).count());

            NeMoInference::WordLevelOutput wlOut = model.convertTokensToWords(modelOut);
            NeMoInference::WordLevelOutput wlMod;

            for (int i = 0; i < wlOut.timestamps.size(); i++) {
                //wlOut.timestamps[i] -= audioPaddingTime;

                //if (wlOut.timestamps[i] < 0.5f)
                //    continue;

                wlMod.timestamps.push_back(wlOut.timestamps[i]);
                wlMod.words.push_back(wlOut.words[i]);
            }

            // delete all words "overlapTextWindow" seconds before old text's last timestamp
            float lastFullTextTimestamp = 0.0f;
            if (wlFullText.timestamps.size())
                lastFullTextTimestamp = wlFullText.timestamps[wlFullText.timestamps.size() - 1];

            int wlModNumDelete = 0;
            int numPastWords = 0;

            int maxPastWordsToKeep = 3;

            for (int i = 0; i < wlMod.words.size(); i++) {
                if (wlMod.timestamps[i] < (lastFullTextTimestamp - overlapTextWindow))
                    wlModNumDelete = i;

                if (wlMod.timestamps[i] < lastFullTextTimestamp)
                    numPastWords = i;
            }
            wlModNumDelete = std::max(wlModNumDelete, std::max(numPastWords - maxPastWordsToKeep, 0));

            if (wlModNumDelete > 0) {
                wlMod.words.erase(wlMod.words.begin(), wlMod.words.begin() + wlModNumDelete);
                wlMod.timestamps.erase(wlMod.timestamps.begin(), wlMod.timestamps.begin() + wlModNumDelete);
            }

            //wcout << "\nMod: " << wlMod.toString() << endl;

            // If last word is cut in-between speech (last silence time is low), remove it
            bool removeLast = false;
            if (removeUnfinishedWord && modelOut.lastSilenceTime < (0.1f + audioPaddingTime) && !wlMod.words.empty() && prevSilence == false) {
                __android_log_print(ANDROID_LOG_INFO, "UHO2", "Removing last word. lastSilenceTime = %.2f", modelOut.lastSilenceTime);
                removeLast = true;
            }

            wprintf(L"ALIGNING:\n");
            for (int i = 0; i < wlFullText.words.size(); i++)
                wprintf(L"\twlFullText[%i] @t=%.3f: %s\n", i, wlFullText.timestamps[i], wlFullText.words[i].c_str());
            wprintf(L"WITH:\n");
            for (int i = 0; i < wlMod.words.size(); i++)
                wprintf(L"\twlMod[%i] @t=%.3f: %s\n", i, wlMod.timestamps[i], wlMod.words[i].c_str());

            wlFullText = align(wlFullText, wlMod);

            wprintf(L"RESULT:\n");
            for (int i = 0; i < wlFullText.words.size(); i++)
                wprintf(L"\twlFullText_RES[%i] @t=%.3f: %s\n", i, wlFullText.timestamps[i], wlFullText.words[i].c_str());
            wprintf(L"\n");

            // ##################  SPEAKER CHANGE DETECTION ####################
            detectSpeakerChange(fullAudioPadded, newAudio, spkChgTimestamps, wlFullText);
            // #################################################################

            auto timer1 = chrono::high_resolution_clock::now();
            float holdupTime = 0.0f;   // assures smoother letter-by-letter printout experience during continuous speech
            float elapsedSeconds = holdupTime + 0.001f * (float)chrono::duration_cast<chrono::milliseconds>(timer1 - timer0).count();
            stream->setTimeASR(elapsedSeconds);
            timer0 = chrono::high_resolution_clock::now();
            fTextCallback(wlFullText.toString(removeLast));
        }

        fTextCallback(L"");

		// wprintf(L"Out of loop!\n");
		looperThread.detach();
		// wprintf(L"Detached looperThread\n");
        // fvad_free(fvad);
	}

    void detectSpeakerChange(vector<float> &normFullAudio, vector<float> &audioChunk, vector<float> &spkChgTimestamps, NeMoInference::WordLevelOutput& wlFullText) {
        float normFullAudioSeconds = (float)normFullAudio.size() / 16000.0f;
        float audioChunkSeconds = (float)audioChunk.size() / 16000.0f;

        // find current timestamps (output relative to beginning of audioChunk)
        vector<float> spkChgOut = sortformer.forward2(audioChunk);
        // time shift and append current timestamps, so that they can be aligned with timestamps of words
        for (float& time : spkChgOut) {
            time = normFullAudioSeconds - audioPaddingTime - audioChunkSeconds + time;
            //time = normFullAudioSeconds - 2.0f*audioPaddingTime - audioChunkSeconds + time;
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
