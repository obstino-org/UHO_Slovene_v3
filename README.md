# UHO Slovene v3 application
## Live captions for deaf and hard of hearing

This **free** and **open-source** application is available for **Android** and **Windows** systems.

It was developed under *Obstino - Assistive Technology Development Association*.

**Learn more and get the app**: [www.obstino.org/uho](www.obstino.org/uho)

*Click to watch* the Android app in action:  
<a href="https://www.youtube.com/watch?v=J8FkkQMNSdc&list=PLNBBAqfM9L9f5DrWbN-Oz_rKt9RkROAe0">
  <img src="https://www.github.com/obstino-org/UHO_Slovene_v3/demo.png" width="80%" alt="Watch UHO Android in action">
</a>

### How this repository is organized:

- "/uho-izpis-android" directory contains "UHO - izpis govora za gluhe" Android app source code
- "/uho-podnapisi-android" directory contains "UHO - podnapisi za gluhe" Android app source code
- "/uho-windows" directory contains Windows UHO app source code

### Notes about assets:

Assets (quantized AI models and other important dependencies) used in both Windows and Android versions of UHO were obtained through a multi-step process, which is detailed in **prepare_assets.ipynb** notebook.

### Important notes on UHO for Android:

The Android Studio used was *"Android Studio Otter 2 Feature Drop | 2025.2.2"*

Compiling and running the app requires a special approach, because the app uses "AI packs" to store speech recognition and related AI models/assets. AI packs are in use because otherwise an app's size would be too big to put on Google Play store.

You have 2 options on **how to compile and run the app**:
1. *(easy: for testing outside Play Store)* Get the assets (look under Releases in this repository) and copy them to *"uho-\*-android\app\src\main\assets"* and delete *"uho-\*-android\my_ai_pack"* folder. This method will allow you to directly Run the app from Android studio. However if you create signed bundle this way, it won't be appropriate for Play Store because of too large of a size (in such a case use method 2)
2. *(multi-step: make a version ready for Play Store)* Get the assets (look under Releases in this repository) and copy them to *"uho-\*-android\my_ai_pack\src\main\assets"*. In such a case, delete *"uho-\*-android\app\src\main\assets"* folder. Then refer to *"COMPILE_ADB_UHO.txt"* file on how to compile and run the app.

### Important notes on UHO for Windows:

Environment used was *"Microsoft Visual Studio Enterprise 2019, Version 16.11.26"*

lib files are included in *"uho-windows/lib"*

dll files are included in *"uho-windows/dependencies"*, which include VC++ Redistributable dependencies (alternative is that you install VC++ Redistributable). **All of these dlls should be put into same folder as UHO executable**.

Important note: We must use PortAudio with WASAPI loopback enabled (otherwise can't record speaker output audio)

Assets under Releases in this repository should be included in same folder as the compiled UHO Windows executable.

### Other notebooks in this repo:

- *prepare_assets.ipynb*: (see "Notes about assets" above)
- *punct_infer.ipynb*: contains ONNX inference code for NeMo Punctuation & Capitalization model
- *nemo_vad.ipynb*: contains NeMo frame_vad_multilingual_marblenet_v2.0 ONNX export and inference
- *nemo_asr.ipynb*: contains NeMo ASR (Conformer) ONNX inference and assets preparations

### Note about older 'UHO legacy' versions:

**This repository holds the latest and best performing UHO Slovene version** (*hosted on Play Store*) based on NeMo Conformer models.

*Older* versions of UHO are based on Whisper models and are *less accurate and not recommended* -- however, they are still available [here](www.github.com/obstino-org/uho).

Related paper for older UHO version:

B. Kovačič, J. Brest, B. Bošković: Sistem za podnaslavljanje slovenskega govora za gluhe in naglušne (available on <https://ev.fe.uni-lj.si/5-2025/Kovacic.pdf>)

Related master's thesis for older UHO version:

B. Kovačič, J. Brest, B. Bošković: Razpoznava slovenskega govora v aplikaciji za osebe z okvaro sluha (available on <https://dk.um.si/IzpisGradiva.php?lang=slv&id=93585>)