// Copyright (c) obstino-org. All rights reserved.
// Licensed under the MIT License.

#pragma once
//#define NOMINMAX
//#include <windows.h>
#include <iostream>
#include <iomanip>
#include <fstream>
#include <chrono>
#include <string>
#include <map>
#include <regex>
#include <locale>
#include <codecvt>
#include <algorithm>
#include "onnxruntime/onnxruntime_cxx_api.h"
using namespace std;

//class NeMoPC_Tokenizer;

class PC_WordToks {
public:
    vector<wstring> punctStr = { L"", L"!", L",", L".", L"?" };
    std::locale myLocale = std::locale("");    // Slovenian locale

    vector<wstring> words;
    vector<int> puncts;
    vector<bool> capits;
    vector<bool> newlines;

    PC_WordToks() {}

    PC_WordToks(wstring pcString) {
        wstringstream ss(pcString);
        wstring intermediate;

        // tokenize (space)
        while (getline(ss, intermediate, L' '))
        {            
            int punct = 0;
            bool capit = false;
            bool newline = false;

            wchar_t lastChar = intermediate[intermediate.size() - 1];
            if (iswpunct(lastChar)) {
                wstring strLastChar = L"";
                strLastChar += lastChar;
                auto it = std::find(punctStr.begin(), punctStr.end(), strLastChar);
                if (it != punctStr.end())
                    punct = it - punctStr.begin();
            }

            wchar_t firstChar = intermediate[0];

            if (firstChar == L'*') {
                newline = true;
                capit = true;
                if (puncts.size())
                    puncts[puncts.size() - 1] = 3;  // (we add a dot to previous word)
                intermediate = intermediate.substr(1);
                if (intermediate.size())
                    firstChar = intermediate[0];
            }

            if (std::isupper(firstChar, myLocale))
                capit = true;

            if (punct != 0)
                intermediate.pop_back();
            if (capit)
                intermediate[0] = std::tolower(intermediate[0], myLocale);

            addWord(intermediate, punct, capit, newline);
        }
    }

    void addWord(wstring word, int punct, bool capit, bool newline) {
        words.push_back(word);
        puncts.push_back(punct);
        capits.push_back(capit);
        newlines.push_back(newline);
    }

    wstring toString(int startWordIdx=0) {
        wstring out;

        for (int i = startWordIdx; i < words.size(); i++) {
            wstring word = words[i];
            if (word.empty())
                continue;
            if (capits[i] == true) {
                word[0] = std::toupper(word[0], myLocale);
            }
            if (newlines[i] == true)
                out += L'*';

            out += word;
            out += punctStr[puncts[i]] + L" ";
        }

        return out;
    }
};

class NeMoPC_Tokenizer {
public:
    map<wstring, int> str2tok;
    vector<wstring> tok2str;
    wchar_t spaceToken = L'▁';
    std::locale myLocale = std::locale("");

    NeMoPC_Tokenizer(AAssetManager *manager, string path="sloberta_vocab.txt") {
        std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;

        vector<uint8_t> vocabVect = readAsset(manager, (char*)path.c_str());

        string strVocab;
        for (uint8_t c : vocabVect)
            strVocab += (char)c;

        stringstream f(strVocab);
        //if (!f.is_open())
        //    return;

        while (!f.eof()) {
            string s;
            int n;
            f >> s >> n;

            wstring ws = converter.from_bytes(s);
            if (ws.empty())
                break;

            if (ws[0] == spaceToken)
                ws[0] = L' ';
            
            tok2str.push_back(ws);
            str2tok[ws] = n;
        }

        //f.close();
    }

    vector<uint8_t> readAsset(AAssetManager *manager, char *assetFileName) {
        __android_log_print(ANDROID_LOG_INFO, "UHO1", "Opening asset with name %s", assetFileName);
        AAsset *asset = AAssetManager_open(manager, assetFileName, AASSET_MODE_BUFFER);
        if(asset == nullptr) {
            __android_log_print(ANDROID_LOG_INFO, "UHO1", "asset is NULL");
            return {};
        }
        else
            __android_log_print(ANDROID_LOG_INFO, "UHO1", "asset is OK");

        uint8_t *buffer = (uint8_t*)AAsset_getBuffer(asset);
        long len = AAsset_getLength(asset);
        vector<uint8_t> v(buffer, buffer + len);
        AAsset_close(asset);
        return v;
    }

    vector<int64_t> toTokens(wstring str) {
        vector <int64_t> out;

        out.push_back(str2tok[L"<s>"]);

        while (str.size() > 0) {
            int j = (int)str.size();
            while (j > 0) {
                wstring tmp = str.substr(0, j);
                int id;
                if (str2tok.count(tmp)) {
                    id = str2tok[tmp];
                    out.push_back(id);
                    //wprintf(L"%i (j=%i)\n", id, j);
                    break;
                }
                else {
                    j--;
                }
            }
            str = str.substr(j);
        }

        out.push_back(str2tok[L"</s>"]);

        return out;
    }
};

class NeMoPC {
public:
    Ort::Env env;
    Ort::SessionOptions options;
    unique_ptr<Ort::Session> model;

    NeMoPC_Tokenizer tok;
    std::locale myLocale = std::locale("");    // Slovenian locale

	NeMoPC(AAssetManager *manager): tok(manager) {
        env = Ort::Env(
            OrtLoggingLevel::ORT_LOGGING_LEVEL_VERBOSE,//OrtLoggingLevel::ORT_LOGGING_LEVEL_WARNING,
            "nemo_pc_inference");
        options.SetGraphOptimizationLevel(ORT_ENABLE_ALL);

        vector<uint8_t> modelData = readAsset(manager, (char*)"nlp_tc_pc.int8.onnx");
        model = make_unique<Ort::Session>(Ort::Session(env, modelData.data(), modelData.size(), options));
	}

    vector<uint8_t> readAsset(AAssetManager *manager, char *assetFileName) {
        __android_log_print(ANDROID_LOG_INFO, "UHO1", "Opening asset with name %s", assetFileName);
        AAsset *asset = AAssetManager_open(manager, assetFileName, AASSET_MODE_BUFFER);
        if(asset == nullptr) {
            __android_log_print(ANDROID_LOG_INFO, "UHO1", "asset is NULL");
            return {};
        }
        else
            __android_log_print(ANDROID_LOG_INFO, "UHO1", "asset is OK");

        uint8_t *buffer = (uint8_t*)AAsset_getBuffer(asset);
        long len = AAsset_getLength(asset);
        vector<uint8_t> v(buffer, buffer + len);
        AAsset_close(asset);
        return v;
    }

    int64_t dot(vector<int64_t> v) {
        int64_t out = 1;
        for (int64_t value : v)
            out *= value;
        return out;
    }

    PC_WordToks forward(wstring s) {
        Ort::MemoryInfo memoryInfo = Ort::MemoryInfo::CreateCpu(OrtAllocatorType::OrtArenaAllocator, OrtMemType::OrtMemTypeDefault);

        // Inputs
        vector<int64_t> tokens = tok.toTokens(s);
        vector<int64_t> tokensShape = { 1, (int64_t)tokens.size() };
        vector<int64_t> attnMask = vector<int64_t>(tokens.size(), 1);
        vector<int64_t> attnMaskShape = tokensShape;

        //for (int64_t t : tokens)
        //    wcout << t << " ";
        //wcout << endl;

        vector<const char*> inputNames = { "input_ids", "attention_mask" };
        vector<Ort::Value> inputTensors;
        inputTensors.push_back(Ort::Value::CreateTensor<int64_t>(memoryInfo, tokens.data(), tokens.size(), tokensShape.data(), tokensShape.size()));
        inputTensors.push_back(Ort::Value::CreateTensor<int64_t>(memoryInfo, attnMask.data(), attnMask.size(), attnMaskShape.data(), attnMaskShape.size()));

        // Outputs
        vector<int64_t> punctLogitsShape = { 1, (int64_t)tokens.size(), 5 };
        vector<float> punctLogits = vector<float>(dot(punctLogitsShape));

        vector<int64_t> capitLogitsShape = { 1, (int64_t)tokens.size(), 2 };
        vector<float> capitLogits = vector<float>(dot(capitLogitsShape));

        vector<const char*> outputNames = { "punct_logits", "capit_logits" };
        vector<Ort::Value> outputTensors;
        outputTensors.push_back(Ort::Value::CreateTensor<float>(memoryInfo, punctLogits.data(), punctLogits.size(), punctLogitsShape.data(), punctLogitsShape.size()));
        outputTensors.push_back(Ort::Value::CreateTensor<float>(memoryInfo, capitLogits.data(), capitLogits.size(), capitLogitsShape.data(), capitLogitsShape.size()));

        // Inference
        model->Run(Ort::RunOptions{ nullptr }, inputNames.data(), inputTensors.data(), inputTensors.size(), outputNames.data(), outputTensors.data(), outputTensors.size());
        
        // Process the output
        vector<wstring> punct = { L"", L"!", L",", L".", L"?" };

        vector<int> punctOut;
        for (int i = 0; i < punctLogitsShape[1]; i++) {
            float fMax = std::numeric_limits<float>::lowest();
            int jMax = 0;
            for (int j = 0; j < punctLogitsShape[2]; j++) {
                float logit = punctLogits[punctLogitsShape[2] * i + j];
                if (logit > fMax) {
                    fMax = logit;
                    jMax = j;
                }
            }
            punctOut.push_back(jMax);
            //wcout << punct[jMax] << " ";
        }

        vector<bool> capitOut;
        for (int i = 0; i < capitLogitsShape[1]; i++) {
            float logit0 = capitLogits[capitLogitsShape[2] * i];
            float logit1 = capitLogits[capitLogitsShape[2] * i + 1];
            
            bool capitalize = logit1 > logit0;
            capitOut.push_back(capitalize);
            //wcout << capitalize << " ";
        }

        // Prepare output string
        // (code assumes that tokens are never succeeded by a space character)
        bool prevCapit = false;
        int prevPunct = 0;
        wstring out = L"";
        
        for (int i = 1; i < tokens.size() - 1; i++) {
            wstring tokStr = tok.tok2str[tokens[i]];
            if (tokStr.size() == 0)
                continue;

            size_t spacePos = tokStr.find(L' ');
            if (spacePos == 0)
                out += punct[punctOut[i - 1]];

            if (spacePos == 0 && capitOut[i] == true && (tokStr.size() > 1)) // "_columbia" (should capitalize, preceded by space)
                tokStr[1] = std::toupper(tokStr[1], myLocale);

            if (spacePos == string::npos && !prevCapit && capitOut[i] == true) // "hello" (first word)
                tokStr[0] = std::toupper(tokStr[0], myLocale);

            prevCapit = capitOut[i];

            out += tokStr;

            if (i == (tokens.size() - 2))
                out += punct[punctOut[i]];
        }
        
        PC_WordToks wordToks = PC_WordToks(out);
        return wordToks;
    }

    PC_WordToks punctuateAndCapitalize(PC_WordToks& wtPrev, PC_WordToks& wtNew) {
        // wtPrev *is* punctuated & capitalized     (for example: "Hello, Slovenia is a beautiful ")
        // wtNew is not punctuated & capitalized    (for example: "hello slovenia is a beautiful country and")
        //   Function merges wtPrev with wtNew, so that overlapping text is kept as punctuated,
        // and new non-overlapping text ("country and") goes through P&C model and is appended.
        // numWordsMemory sets how much words before new non-overlapping text also goes in P&C model.
        int numWordsMemory = 20;    // smaller value means faster inference

        if (!wtNew.words.size())
            return PC_WordToks();

        if (!wtPrev.words.size())
            return this->forward(wtNew.toString());

        int overlapEndIndex = 0;
        for (int i = 0; i < std::min(wtPrev.words.size(), wtNew.words.size()); i++) {
            overlapEndIndex = i;

            if (wtPrev.words[i] != wtNew.words[i])
                break;
        }

        int cutIndex = std::max(overlapEndIndex - numWordsMemory, 0);	// wtNew words from this index onward will be used during inference
        int indexDiff = overlapEndIndex - cutIndex;

        PC_WordToks wtNewPC = this->forward(wtNew.toString(cutIndex));	// (numWordsMemory + new text), punctutated and capitalized

        //wprintf(L"overlapEndIndex = %i, cutIndex = %i, diff = %i\n", overlapEndIndex, cutIndex, indexDiff);

        // prepare output words
        PC_WordToks wtOut;
        for (int i = 0; i < overlapEndIndex; i++)
            wtOut.addWord(wtPrev.words[i], wtPrev.puncts[i], wtPrev.capits[i], wtPrev.newlines[i]);

        for (int i = indexDiff; i < wtNewPC.words.size(); i++)
            wtOut.addWord(wtNewPC.words[i], wtNewPC.puncts[i], wtNewPC.capits[i], wtNewPC.newlines[i]);

        return wtOut;
    }
};
