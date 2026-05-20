// Copyright (c) obstino-org. All rights reserved.
// Licensed under the MIT License

#pragma once

#include "onnxruntime_cxx_api.h"
#include "logmel_nemo.h"
#include <chrono>

class NeMoVAD {
public:
	int sampleRate = 16000;
	Ort::Env env;
	Ort::SessionOptions options;
	Ort::MemoryInfo memoryInfo = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
	unique_ptr<Ort::Session> model;

	LogMelNeMo computeFeatures;

	vector<float> rawAudioBuffer;
	int bufferSize;

	NeMoVAD(wstring modelPath, float bufferSizeSeconds=5.0f) {
		try {
			options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
			env = Ort::Env(OrtLoggingLevel::ORT_LOGGING_LEVEL_ERROR, "nemo_vad_inference");
			model = make_unique<Ort::Session>(env, modelPath.c_str(), options);
		}
		catch (const Ort::Exception& e) {
			std::cerr << "Error creating session: " << e.what() << std::endl;
		}

		bufferSize = (int)((float)sampleRate * bufferSizeSeconds);
		rawAudioBuffer = vector<float>(bufferSize, 0.0f);
	}

	vector<float> stdNormalize(vector<float>& audio) {
		vector<float> out;

		int num = audio.size();
		if (!num)
			return out;

		float mean = 0.0f;
		float std = 0.0f;

		for (int i = 0; i < num; i++)
			mean += audio[i];
		mean /= (float)num;

		for (int i = 0; i < num; i++)
			std += pow(audio[i] - mean, 2.0f);
		std /= (float)num;
		std = sqrt(std);

		for (int i = 0; i < num; i++) {
			float val = (audio[i] - mean) / (std + 1.0e-5f);
			out.push_back(val);
		}

		return out;
	}

	vector<float> maxNormalize(vector<float> &audio) {
		vector<float> out;
		
		if (!audio.size())
			return out;

		float maxValue = abs(audio[0]);
		for (int i = 0; i < audio.size(); i++) {
			if (abs(audio[i]) > maxValue)
				maxValue = abs(audio[i]);
		}

		for (int i = 0; i < audio.size(); i++)
			out.push_back(audio[i] / maxValue);
		
		return out;
	}

	bool streamHasSpeech(vector <float> chunk) {
		vector<bool> vadOut = forward(chunk, true);
		//wcout << "vadOutSize = " << vadOut.size() << endl;

		// vadOut contains VAD outputs for each 20ms segment
		float chunkSeconds = (float)chunk.size() / (float)sampleRate;
		bool hasSpeech = false;
		int numLastSegmentsToCheck = (int)(chunkSeconds / 0.020f);
		// clamp the value
		numLastSegmentsToCheck = std::min((int)vadOut.size(), numLastSegmentsToCheck);
		for (int i = (int)vadOut.size() - 1; i >= (int)vadOut.size() - numLastSegmentsToCheck; i--)
		{
			if (vadOut[i] == true) {
				hasSpeech = true;
				break;
			}
		}

		return hasSpeech;
	}

	vector<bool> forward(vector<float> chunk, bool streaming=true) {
		// return 1.0;	// <-- for testing only
		vector<float> normAudio;

		if (!streaming) {
			normAudio = maxNormalize(chunk);
			//normAudio = chunk;
		}
		else {
			// (TODO: test situation where chunk.size() > bufferSize)
			rawAudioBuffer.insert(rawAudioBuffer.end(), chunk.begin(), chunk.end());
			rawAudioBuffer.erase(rawAudioBuffer.begin(), rawAudioBuffer.begin() + chunk.size());
			
			// "Pre-Processing Not Needed" according to https://huggingface.co/nvidia/Frame_VAD_Multilingual_MarbleNet_v2.0
			//normAudio = rawAudioBuffer;
			//normAudio = stdNormalize(rawAudioBuffer);
			normAudio = maxNormalize(rawAudioBuffer);
		}

		vector<float> mel = computeFeatures.computeLogMel(normAudio, false, true);
		int n_mel = mel.size() / 80;
		
		//Ort::MemoryInfo memoryInfo = Ort::MemoryInfo::CreateCpu(OrtAllocatorType::OrtArenaAllocator, OrtMemType::OrtMemTypeDefault);

		std::vector<int64_t> inputAudioDims = { 1, 80, (int64_t)n_mel };
		std::vector<int64_t> inputLengthDims = { 1 };
		vector<int64_t> inputLength = { (int64_t)n_mel };
		const char* inputNames[] = { "audio_signal" };

		std::vector<Ort::Value> inputTensors;
		inputTensors.push_back(Ort::Value::CreateTensor<float>(memoryInfo, mel.data(), mel.size(), inputAudioDims.data(), inputAudioDims.size()));
		
		const char* outputNames[] = { "outputs" };

		//auto t0 = chrono::high_resolution_clock::now();
		auto outputTensors = model->Run(Ort::RunOptions{ nullptr }, inputNames, inputTensors.data(), inputTensors.size(), outputNames, 1);
		//auto t1 = chrono::high_resolution_clock::now();
		//wcout << (double)chrono::duration_cast<chrono::milliseconds>(t1 - t0).count() / 1000.0 << endl;

		float* logits = outputTensors.front().GetTensorMutableData<float>();
		Ort::TensorTypeAndShapeInfo outTypeShapeInfo = outputTensors.front().GetTensorTypeAndShapeInfo();
		vector<int64_t> outShape = outTypeShapeInfo.GetShape();

		// Example output is "Out shape : 1; 1000; 2;" (1000 is number of 20ms segments; 2 are for Voice/Silence class)
		//wcout << "Out shape: ";
		//for (int i = 0; i < outShape.size(); i++)
		//	wcout << outShape[i] << "; ";
		//wcout << endl;

		vector<bool> vadOut;
		int numOutputs = (int)outShape[1];
		for (int i = 0; i < numOutputs; i++) {
			bool tmpOut = (logits[i * 2 + 0] < logits[i * 2 + 1]);
			vadOut.push_back(tmpOut);
		}

		return vadOut;
	}
};