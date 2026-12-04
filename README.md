# UHO Slovene v3 application
## Live captions for deaf and hard of hearing

This **free** and **open-source** application is available for **Android** and **Windows** systems.

It was developed under *Obstino - Assistive Technology Development Association*.

**Learn more and get the app**: <https://www.obstino.org/uho>

*Click to watch* the Android app in action:  
<a href="https://www.youtube.com/watch?v=xRZzdZmGyvw&list=PLD5QkNSblBa0">
  <img src="demo.png" width="80%" alt="Watch UHO Android in action">
</a>

### How this repository is organized:

- "/uho-izpis-android" directory contains "UHO - izpis govora za gluhe" Android app source code
- "/uho-podnapisi-android" directory contains "UHO - podnapisi za gluhe" Android app source code
- "/uho-windows" directory contains UHO Windows app source code

<!--### Notes about assets:

Assets (quantized AI models and other important dependencies) used in both Windows and Android versions of UHO were obtained through a multi-step process, which is detailed in **prepare_assets.ipynb** notebook.-->

### Relevant scripts

- [Directory `/py_prepare_asr` on UHO_Global repository](https://github.com/obstino-org/UHO_Global/tree/7d331458b9b55ea3c3c2988fec0cbf37b5ba13db/py_prepare_asr)  contains a jupyter notebook that was used to prepare NVIDIA NeMo Automatic Speech Recognition (ASR) model and vocabularity for ONNX inference. It also contains a simple ASR ONNX inference script and a script to prepare log mel filters (melfilters.bin) for ASR inference in C++
  - Normally you don't need to prepare or use this script, because all models have already been made available under Releases on this repository
- [Directory `/py_prepare_punct` on UHO_Global repository](https://github.com/obstino-org/UHO_Global/tree/7d331458b9b55ea3c3c2988fec0cbf37b5ba13db/py_prepare_punct) contains a jupyter notebook that was used to prepare the NVIDIA NeMo Punctuation and Capitalization (PnC) model and vocabularity for ONNX inference. It also contains a simple PnC ONNX inference script
  - Normally you don't need to prepare or use this script, because all models have already been made available under Releases on this repository
- [Directory `/py_prepare_vad` on UHO_Global repository](https://github.com/obstino-org/UHO_Global/tree/7d331458b9b55ea3c3c2988fec0cbf37b5ba13db/py_prepare_vad) contains a jupyter notebook that fetches NVIDIA NeMo MarbletNet2 Voice Activity Detection (VAD) model, converts it to ONNX, and performs ONNX inference
- [Directory `/py_prepare_sortformer` on UHO_Global repository](https://github.com/obstino-org/UHO_Global/tree/7d331458b9b55ea3c3c2988fec0cbf37b5ba13db/py_sortformer) contains a jupyter notebook to quantize NVIDIA NeMo Sortformer speaker diarization model and perform sample inference. There is also a script to prepare mel filters file (melfilters128.bin) used in C++ inference code

### Important notes on UHO for Android:

The Android Studio used was *"Android Studio Quail 3 | 2026.1.3 Patch 1"*

Compiling and running the app requires a special approach, because the app uses "AI packs" to store speech recognition and related AI models/assets. AI packs are in use because otherwise an app's size would be too big to put on Google Play store.

You have 2 options on **how to compile and run the app**:
1. *(easy: for testing outside Play Store)* Get the assets (look under Releases [here](https://github.com/obstino-org/UHO_Slovene_v3/releases/tag/release-dependencies)) and copy files from *my_ai_pack\src\main\assets* to *"uho-\*-android\app\src\main\assets"* and delete *"uho-\*-android\my_ai_pack"* folder. This method will allow you to directly Run the app from Android studio. However if you create signed bundle this way, it won't be appropriate for Play Store because of too large of a size (in such a case use method 2)
2. *(**recommended** multi-step: make a version ready for Play Store)* Get the assets (look under Releases [here](https://github.com/obstino-org/UHO_Slovene_v3/releases/tag/release-dependencies)) and copy the 'my_ai_pack' folder to UHO app base folder. In such a case, delete *"uho-\*-android\app\src\main\assets"* folder. Then refer to *"COMPILE_ADB_UHO.txt"* file on how to compile and run the app.

### Important notes on UHO for Windows:

Development environment used was *"Microsoft Visual Studio Community 2022 (64-bit) - Version 17.14.40"* whereas libraries were previously compiled using VS 2019.

In order to compile, you may clone this repository and [download zip file](https://github.com/obstino-org/UHO_Slovene_v3/releases/tag/release-dependencies) that contains all the runtime dependencies.

Compile-time dependencies are already contained within the source code directories when you clone the repository, namely `/uho-windows/libs` which contain relevant .lib files.

ONNX runtime used is 1.19.2

PortAudio version used implements WASAPI loopback, and can be obtained on https://github.com/PortAudio/portaudio/tree/5d01510dc907c1791a4945c9bc4dd6d403c9a410.<br>
It was compiled using: `make .. -G "Visual Studio 16 2019" -A x64 -DPA_USE_WASAPI=ON -DPA_USE_WDMKS=ON -DPA_USE_WMME=ON -DPA_USE_DS=ON && cmake --build . --config Release`

For file download, curl 8.18.0 is used and compiled using `cmake .. -G "Visual Studio 16 2019" -A x64 -DCURL_USE_LIBPSL=OFF -DCURL_ENABLE_SSL=ON -DCURL_USE_SCHANNEL=ON && cmake --build . --config Release`

<!--
### Other notebooks in this repo:

- *prepare_assets.ipynb*: (see "Notes about assets" above)
- *punct_infer.ipynb*: contains ONNX inference code for NeMo Punctuation & Capitalization model
- *nemo_vad.ipynb*: contains NeMo frame_vad_multilingual_marblenet_v2.0 ONNX export and inference
- *nemo_asr.ipynb*: contains NeMo ASR (Conformer) ONNX inference and assets preparations
-->

### Assets in this repository
  - [click here](https://github.com/obstino-org/UHO_Slovene_v3/releases/tag/release-dependencies) to download file dependencies required to compile Windows or Android apps
  - [click here](https://github.com/obstino-org/UHO_Slovene_v3/releases/tag/release-binaries) to download Android APKs and Windows installer

### Note about older 'UHO legacy' versions:

**This repository holds the latest and best performing UHO Slovene version** (*hosted on Play Store*) based on NeMo Conformer models.

*Older* versions of UHO are based on Whisper models and are *less accurate and not recommended* -- however, they are still available [here](www.github.com/obstino-org/uho).

Related paper for older UHO version:

B. Kovačič, J. Brest, B. Bošković: Sistem za podnaslavljanje slovenskega govora za gluhe in naglušne (available on <https://ev.fe.uni-lj.si/5-2025/Kovacic.pdf>)

Related master's thesis for older UHO version:

B. Kovačič, J. Brest, B. Bošković: Razpoznava slovenskega govora v aplikaciji za osebe z okvaro sluha (available on <https://dk.um.si/IzpisGradiva.php?lang=slv&id=93585>)