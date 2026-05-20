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

    atomic<float> timeASR = 0.1f;   // value modified with setTimeASR and obtained with getTimeASR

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

    void setTimeASR(float elapsedSeconds) {
        timeASR = elapsedSeconds;
    }

    float getTimeASR() {
        return timeASR;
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
        float maxDiff = 0.3f; //0.3f;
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
            // MODIFIED ON 12.3.2026 (DTW timestamp differences as a metric! Because first timestamp isn't always correct, leading to larger errors when computing DTW's directly)
            float dtwDist = DTW(tmpFull.timestamps, tmpLast.timestamps); //deltaDTW(tmpFull.timestamps, tmpLast.timestamps);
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

        // TEST CODE START  (12.3.2026)
        /*vector<int> newLineIndexes;
        for (int i = 0; i < (int)fullTextOut.words.size(); i++) {
            wstring word = fullTextOut.words[i];
            if (word.length() && word.back() == L'*')
                newLineIndexes.push_back(i);
        }*/
        vector<float> newLineTimes; // probably word's *end*time would be better
        for (int i = 0; i < (int)fullTextOut.words.size(); i++) {
            wstring word = fullTextOut.words[i];
            if (word.length() && word.back() == L'*')
                newLineTimes.push_back(fullTextOut.timestamps[i]);
        }
        // TEST CODE END

        // erase last "optimalShift" entries
        fullTextOut.timestamps.erase(fullTextOut.timestamps.end() - optimalShift, fullTextOut.timestamps.end());
        fullTextOut.words.erase(fullTextOut.words.end() - optimalShift, fullTextOut.words.end());

        // insert "lastText" to end of "fullTextOut"
        fullTextOut.timestamps.insert(fullTextOut.timestamps.end(), lastText.timestamps.begin(), lastText.timestamps.end());
        fullTextOut.words.insert(fullTextOut.words.end(), lastText.words.begin(), lastText.words.end());

        for (float time : newLineTimes) {
            int closestTimeIndex = 0;
            float closestDiff = std::numeric_limits<float>::max();
            for (int idx = 0; idx < fullTextOut.timestamps.size(); idx++) {
                float diff = abs(fullTextOut.timestamps[idx] - time);
                if (diff < closestDiff) {
                    closestDiff = diff;
                    closestTimeIndex = idx;
                }
            }

            if (closestDiff <= 0.1f) {
                wstring& word = fullTextOut.words[closestTimeIndex];
                if (word.length() && word.back() != L'*')
                    word.push_back(L'*');
            }
        }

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

	void inferenceLoopASR(void (*fTextCallback)(wstring addedTextUTF8), bool micOrStream) {
        //SileroVAD vad(L"silero_vad_16k_op15_NEW.onnx");
        NeMoVAD nemoVad(L"marblenet2.onnx", 5.0f);
        NeMoSortformer sortformer = NeMoSortformer(L"sf21.int8.shrink.onnx", 4.96f); // 9.92f);

        NeMoInference model(L"v2.onnx");
        AudioStream stream(micOrStream);
        vector<float> fullAudio = vector<float>((int)(16000.0f * captureWindowSeconds), 0.0f);
        NeMoInference::WordLevelOutput wlFullText;
        vector<float> spkChgTimestamps;

        float lastSilenceTime = 0.0f;
        bool prevSilence = false;

        fTextCallback(L"");

        auto timer0 = chrono::high_resolution_clock::now();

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


            int vadChunkSize = (int)(16000.0f * 0.020f);
            vector<bool> vadOut = nemoVad.forward(audioChunk, true);

            int numKeep = (int)ceil((float)audioChunk.size() / (float)vadChunkSize);
            if (numKeep < vadOut.size()) // if for some reason audio chunk (about 0.6s) is longer than vad buffer (5s)
                vadOut.erase(vadOut.begin(), vadOut.end() - numKeep);

            int numPrevCopy = 0;
            static vector<bool> vadOutPrev;    // previous vad out (non-dilated)
            static vector<bool> vadOutPrevDilated;    // previous vad out (dilated)
            vector<bool> vadOutDilated;
            vadOutDilated.insert(vadOutDilated.end(), vadOutPrev.begin(), vadOutPrev.end());
            vadOutDilated.insert(vadOutDilated.end(), vadOut.begin(), vadOut.end());
            vadOutDilated = dilate(vadOutDilated, 30);
            for (int i = (int)vadOutPrevDilated.size() - 1; i >= 0; i--) {
                if (vadOutPrevDilated[i] == 1)
                    break;
                if (vadOutDilated[i] == 0)
                    break;
                numPrevCopy++;
            }
            vadOutPrevDilated = vector<bool>(vadOutDilated.begin(), vadOutDilated.begin() + vadOutPrev.size());
            vadOutDilated.erase(vadOutDilated.begin(), vadOutDilated.begin() + vadOutPrev.size());
            vadOutPrev = vadOut;
            vadOut = vadOutDilated;
            wprintf(L"vad_out=%i", (int)vadOut[0]);

            vector<float> prevFullAudio = fullAudio;
            vector<float> newAudio;

            static vector<float> prevAudioChunk((int)(captureStepSeconds * 16000.0f));
            {
                // numPrevCopy = std::min(numPrevCopy, 6);
                wprintf(L"numPrevCopy=%i", numPrevCopy);
                int from = std::max((int)prevAudioChunk.size() - numPrevCopy * vadChunkSize, 0);
                int to = (int)prevAudioChunk.size();
                newAudio.insert(newAudio.end(), prevAudioChunk.begin() + from, prevAudioChunk.begin() + to);
            }

            for (int i = 0; i < vadOut.size(); i++) {
                // vadOut[i] = true;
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

                // append newline character if lastSilenceTime >= enduringSilenceCount (2 seconds)
                lastSilenceTime += timeDiff;
                if (lastSilenceTime >= enduringSilenceCount) {
                    if (!wlFullText.words.empty()) {
                        wstring& lastWord = wlFullText.words.back();
                        if (lastWord.back() != L'*') {
                            wprintf(L"adding newline!\n");
                            lastWord.push_back(L'*');
                        }
                    }
                }
                // (end of append code)

                if (prevSilence == false) {
                    wprintf(L"decoding last word, though no new speech in this chunk\n");
                    //wprintf(L"decoding last word, though no new speech in this chunk\n");
                    prevSilence = true;
                }
                else {
                    wprintf(L"continuing, no new speech in this chunk\n");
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
            wprintf(L"model.forward took %lld ms\n", chrono::duration_cast<chrono::milliseconds>(t1 - t0).count());

            NeMoInference::WordLevelOutput wlOut = model.convertTokensToWords(modelOut);
            NeMoInference::WordLevelOutput wlMod;

            for (int i = 0; i < wlOut.timestamps.size(); i++) {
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

            // If last word is cut in-between speech (last silence time is low), remove it
            bool removeLast = false;
            if (removeUnfinishedWord && modelOut.lastSilenceTime < (0.1f + audioPaddingTime) && !wlMod.words.empty() && prevSilence == false) {
                wprintf(L"Removing last word. lastSilenceTime = %.2f\n", modelOut.lastSilenceTime);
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
            detectSpeakerChange(sortformer, fullAudioPadded, newAudio, spkChgTimestamps, wlFullText);
            // #################################################################

            auto timer1 = chrono::high_resolution_clock::now();
            float holdupTime = 0.0f;   // assures smoother letter-by-letter printout experience during continuous speech
            float elapsedSeconds = holdupTime + 0.001f * (float)chrono::duration_cast<chrono::milliseconds>(timer1 - timer0).count();
            setTimeASR(elapsedSeconds);
            timer0 = chrono::high_resolution_clock::now();

            fTextCallback(wlFullText.toString(removeLast));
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
            time = normFullAudioSeconds - audioPaddingTime - audioChunkSeconds + time;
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
