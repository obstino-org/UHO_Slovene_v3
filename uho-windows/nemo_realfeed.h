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
#include <io.h>	// setmode UTF8
#include <fcntl.h>	// -||-
#include "logmel_nemo.h"
#include "nemo_inference.h"
#include "nemo_vad.h"
#include "vad.h"
#include "stream.h"
#include "dtw.h"
#include "levenshtein.h"
#include "nemo_sortformer.h"

bool WriteBufferIntoWav(string filePath, vector<float> in)	// assumes we have 16000 fs, 1 chan, 16 bit
{
    FILE* f;
    DWORD ChunkSize;
    DWORD Subchunk1Size;
    WORD AudioFormat;
    WORD NumChannels;
    DWORD SampleRate;
    DWORD ByteRate;
    WORD BlockAlign;
    WORD BitsPerSample;
    DWORD Subchunk2Size;

    int num = in.size();
    vector<short> sin;
    for (int i = 0; i < num; i++) {
        sin.push_back((short)(in[i] * 32767.0f));
    }

    fopen_s(&f, filePath.c_str(), "wb");
    if (!f)
        return false;

    ChunkSize = 36 + num * 2;
    fwrite("RIFF", 1, 4, f);
    fwrite(&ChunkSize, 4, 1, f);
    fwrite("WAVE", 1, 4, f);
    fwrite("fmt ", 1, 4, f);
    Subchunk1Size = 16;
    fwrite(&Subchunk1Size, 4, 1, f);
    AudioFormat = 1;
    fwrite(&AudioFormat, 2, 1, f);
    NumChannels = 1;
    fwrite(&NumChannels, 2, 1, f);
    SampleRate = 16000;
    fwrite(&SampleRate, 4, 1, f);
    ByteRate = SampleRate * 2;
    fwrite(&ByteRate, 4, 1, f);
    BlockAlign = 2;
    fwrite(&BlockAlign, 2, 1, f);
    BitsPerSample = 16;
    fwrite(&BitsPerSample, 2, 1, f);
    fwrite("data", 1, 4, f);
    Subchunk2Size = num * 2;
    fwrite(&Subchunk2Size, 4, 1, f);
    fwrite((void*)sin.data(), sizeof(short), num, f);
    fclose(f);

    return true;
}

class NeMoRealFeed {
public:
    double captureStepSeconds = 0.6; //1.0;    // 0.3 every captureStepSeconds, obtain new audio (warning too low value isn't always optimal)
    double captureWindowSeconds = 10.0; // speech recognition audio buffer size
    float enduringSilenceCount = 2.0f;  // this many seconds need to be silent to print empty new line
    float overlapTextWindow = 0.5f; //0.5f;//1.0f; //1.5f; (warning, too much overlapTextWindow 'memory' gives bad results)

    double audioPaddingTime = 0.5;

    bool removeUnfinishedWord = true;   // don't guess last word

	atomic<bool> stopLooperThread{ false };
	thread looperThread;

	NeMoRealFeed() { }

	bool NeMoBeginFeed(void (*f)(wstring fullText), bool micOrStream) {
		if (looperThread.joinable())
			return false;	// signalize that thread is still running, and that NeMoStopFeed should be called first

		stopLooperThread = false;
		looperThread = thread(&NeMoRealFeed::inferenceLoopASR, this, f, micOrStream);
		return true;
	}

	void NeMoStopFeed() {
		stopLooperThread = true;
	}

    bool NeMoIsRunning() {
        return looperThread.joinable();
    }

    NeMoInference::WordLevelOutput align(NeMoInference::WordLevelOutput fullText, NeMoInference::WordLevelOutput lastText)
    {
        NeMoInference::WordLevelOutput fullTextOut = fullText;
        NeMoInference::WordLevelOutput modLastText = lastText;

        // erase lastText's timestamps that extend beyond fullText's last timestamp
        float maxDiff = 0.3f;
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
            float mulDist = levDist * dtwDist; //dtwDist;    // dtwDist * (float)levDist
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

        for (int i = 0; i < audioChunk.size(); i++) {
            if (audioChunk[i] != 0.0f) {
                silent = false;
                break;
            }
        }

        return silent;
    }

	void inferenceLoopASR(void (*fTextCallback)(wstring addedTextUTF8), bool micOrStream) {
        //SileroVAD vad(L"silero_vad_16k_op15_NEW.onnx");
        NeMoVAD nemoVad(L"marblenet2.onnx", 5.0f);
        NeMoSortformer sortformer = NeMoSortformer(L"sf21.int8.shrink.onnx", 9.92f); // 4.96f);

        NeMoInference model(L"v2.onnx");
        AudioStream stream(micOrStream);
        vector<float> fullAudio = vector<float>((int)(16000.0f * captureWindowSeconds), 0.0f);
        NeMoInference::WordLevelOutput wlFullText;
        vector<float> spkChgTimestamps;

        fTextCallback(L"");

		while (stopLooperThread == false) {
            vector<float> audioChunk = stream.getNextAudioChunk(captureStepSeconds);
            if (!audioChunk.size()) {
                //wprintf(L"[inferenceLoopASR] zero size, continuing\n");
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            if (isAudioAllSilence(audioChunk)) { // don't run model inference if all we have is silent audio
                wprintf(L"[inferenceLoopASR] audio is silent, sleeping\n");
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                continue;
            }

            static vector<float> prevSilentChunks;
            float memoryPrevSilentChunks = 1.0f;    // in seconds (must be shorter than captureWindowSeconds)
            float minSilenceBeforeMuting = 2.0f;
            float currSilence = 0.0f;

            bool vadAllSilence = (nemoVad.streamHasSpeech(audioChunk) == false);
            static float silenceDuration = 0.0f;

            wprintf(L"NeMoVAD: %s\n", (vadAllSilence) ? L"Silence" : L"SOUND");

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
                //__android_log_print(ANDROID_LOG_INFO, "UHO2", "NeMoVAD: replacing last %.2f seconds", (float)prevSilentChunks.size() / 16000.0f);
                // Insert previous audio chunks in place of what were zeros
                fullAudio.erase(fullAudio.end() - (int)prevSilentChunks.size(), fullAudio.end());
                fullAudio.insert(fullAudio.end(), prevSilentChunks.begin(), prevSilentChunks.end());
                silenceDuration = 0.0f;
                prevSilentChunks.clear();
            }

            if (silenceDuration > currSilence && silenceDuration > minSilenceBeforeMuting) {
                //__android_log_print(ANDROID_LOG_INFO, "UHO2", "NeMoVAD: all silence for last %.2f seconds; muting", silenceDuration);
                for (int i = 0; i < audioChunk.size(); i++)
                    audioChunk[i] = 0.0f;
            }
            // -------------------------------------------------------

            fullAudio.insert(fullAudio.end(), audioChunk.begin(), audioChunk.end());

            int diff = (int)fullAudio.size() - (int)((double)captureWindowSeconds * (double)16000);
            if (diff > 0) {
                fullAudio.erase(fullAudio.begin(), fullAudio.begin() + diff);
                fullAudio.insert(fullAudio.begin(), (int)(16000.0 * audioPaddingTime), 0.0f);
                //fullAudio.insert(fullAudio.end(), (int)(16000.0 * 0.5), 0.0f);
                wcout << "Erasing" << endl;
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

            if (vadAllSilence == true) {
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                continue;
            }

            vector<float> normFullAudio = PreemphasizeAndNormalize(fullAudio);
            normFullAudio.insert(normFullAudio.end(), (int)(16000.0 * audioPaddingTime), 0.0f);

            // ######### TEST DEBUG CODE ############
            /*
            static int counter = 0;
            string path = "debug_"+ std::to_string(counter) + ".wav";
            WriteBufferIntoWav(path, normFullAudio);
            counter++;
            */
            // ######################################

            NeMoInference::NeMoOut modelOut = model.forward(normFullAudio);
            NeMoInference::WordLevelOutput wlOut = model.convertTokensToWords(modelOut);
            NeMoInference::WordLevelOutput wlMod;

            // DEBUG OUTPUT
            //wcout << L"wlOut timestamps:\n" << wlOut.toStringTimestamps() << endl;
            //for (int i = 0; i < modelOut.rawOutTokens.size(); i++) {
            //    wprintf(L"%i ", modelOut.rawOutTokens[i]);
            //}
            //wprintf(L"\n");

            // Remove first few tokens that begin at < 0.5 s
            for (int i = 0; i < wlOut.timestamps.size(); i++) {
                // shift timestamps by padding time
                wlOut.timestamps[i] -= audioPaddingTime;    // ADDED 19.10.2025

                if (wlOut.timestamps[i] < 0.5)
                    continue;

                //if (wlOut.probs[i] < 0.1f) {
                //    wprintf(L"Very low probability, skipping\n");
                //    continue;
                //}

                wlMod.timestamps.push_back(wlOut.timestamps[i]);
                wlMod.words.push_back(wlOut.words[i]);
                wlMod.probs.push_back(wlOut.probs[i]);
            }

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
                    wlMod.probs.erase(wlMod.probs.begin(), wlMod.probs.begin() + 1);
                }
                else break;
            }

            // COMMENTED ON 28.9.2025@16:25 !!!!
            /*int numOldTimestamps = 0;
            for (int i = 0; i < wlMod.words.size(); i++) {
                if (wlMod.timestamps[i] < lastFullTextTimestamp)
                    numOldTimestamps++;
            }
            int numToKeep = 5;
            if (numOldTimestamps > numToKeep) {
                wcout << "YES there are " << numOldTimestamps << " old timestamps" << endl;
                wlMod.words.erase(wlMod.words.begin(), wlMod.words.begin() + numOldTimestamps - numToKeep);
                wlMod.timestamps.erase(wlMod.timestamps.begin(), wlMod.timestamps.begin() + numOldTimestamps - numToKeep);
            }*/

            wcout << "\nMod: " << wlMod.toString() << endl;

            bool removeLast = false;
            // If last word is cut in-between speech (last silence time is low), remove it
            if (removeUnfinishedWord && modelOut.lastSilenceTime < (0.1f + audioPaddingTime) && !wlMod.words.empty()) {
                removeLast = true;
                //wlMod.words.pop_back();
                //wlMod.timestamps.pop_back();
                //wlMod.probs.pop_back();
            }

            //wcout << "ALIGNING " << "\nFull: " << wlFullText.toString() << "\nMod: " << wlMod.toString() << endl;
            wlFullText = align(wlFullText, wlMod);
            //wcout << "Full:\n" << wlFullText.toString() << endl;

            //if (modelOut.lastSilenceTime > (1.0f + captureStepSeconds)) {
            //    wcout << "CONTINUING, as lastSilenceTime is " << modelOut.lastSilenceTime << endl;
            //    continue;
            //}
            
            // ##################  SPEAKER CHANGE DETECTION ####################
            detectSpeakerChange(sortformer, normFullAudio, audioChunk, spkChgTimestamps, wlFullText);
            // #################################################################
            if (removeLast && !wlFullText.words.empty()) {
                wlFullText.words.pop_back();
                wlFullText.timestamps.pop_back();
            }

            if (modelOut.lastSilenceTime > (2.0 + captureStepSeconds))
                continue;

            //wcout << L"wlFullText timestamps:\n" << wlFullText.toStringTimestamps() << endl;
            fTextCallback(wlFullText.toString2(enduringSilenceCount));
		}

        fTextCallback(L"");
		wprintf(L"Out of loop!\n");
		looperThread.detach();
		wprintf(L"Detached looperThread\n");
	}

    void detectSpeakerChange(NeMoSortformer &sortformer, vector<float> &normFullAudio, vector<float> &audioChunk, vector<float> &spkChgTimestamps, NeMoInference::WordLevelOutput& wlFullText) {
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
