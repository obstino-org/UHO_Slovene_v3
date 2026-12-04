Unicode true
!include LogicLib.nsh
!include nsDialogs.nsh
!include MUI2.nsh

; Name of the installer
Name "UHO Windows"

; Output installer file
OutFile "UHO_namestitev.exe"

; Default install directory (no admin rights needed)
InstallDir "$LOCALAPPDATA\UHO"

; We do NOT request admin rights
RequestExecutionLevel user

; Run after install
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_FUNCTION "LaunchApp"

!define MUI_FINISHPAGE_RUN_TEXT "Zaženi UHO po namestitvi"
!define MUI_WELCOMEPAGE_TEXT "Dobrodošli v namestitvenem programu aplikacije UHO$\r$\nPo namestitvi bo aplikacija na voljo v meniju Start in na namizju."

; Special approach because deleteAll needs to have "un." prefix if called from uninstaller
!macro deleteAll UN
Function ${UN}deleteAll
	RMDir /r "$INSTDIR"
	Delete "$SMPROGRAMS\UHO\UHO.lnk"
    RMDir "$SMPROGRAMS\UHO"
    Delete "$DESKTOP\UHO.lnk"
	
	DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO"
FunctionEnd
!macroend
!insertmacro deleteAll "" 
!insertmacro deleteAll "un."

Function LaunchApp
	;Exec '"$INSTDIR\UHO.exe"'
	ExecShell "" "$INSTDIR\UHO.exe" "" SW_SHOWNORMAL	; should display in foreground
	Sleep 1000
FunctionEnd

; Pages
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH	; option to run after install

!insertmacro MUI_LANGUAGE "English"

;!define MUI_HEADERIMAGE
;!define MUI_HEADERIMAGE_BITMAP "${NSISDIR}\Contrib\Graphics\Header\orange.bmp"
;!define MUI_WELCOMEFINISHPAGE_BITMAP "${NSISDIR}\Contrib\Graphics\Wizard\orange.bmp"

Section "Install"
	; Delete everything from before
	Call deleteAll

	; Create install directory
	SetOutPath "$INSTDIR"

	; Copy main executable, DLLs and other
	File "UHO.exe"
	File "melfilters.bin"
	File "melfilters128.bin"
	File "ten_vad.dll"
	File "portaudio.dll"
	File "onnxruntime.dll"	
	File "libopenblas.dll"
	File "libcurl.dll"
	File "marblenet2.onnx"
	File "PNCMODEL_punct_sl_quantized_weights.onnx"
	File "sf21.int8.shrink.onnx"
	File "ASRMODEL_sl.int8.onnx"
	File "PNCVOCAB_sl.txt"
	File "ASRVOCAB_sl.txt"
	File "donate_2_new.ico"
	File "recycle-bin-icon.ico"
	
	; Files from E:\Program Files\Microsoft Visual Studio\2022\Community\VC\Redist\MSVC\14.44.35112\x64
	File "concrt140.dll"
	File "msvcp140_1.dll"
	File "msvcp140_2.dll"
	File "msvcp140_atomic_wait.dll"
	File "msvcp140_codecvt_ids.dll"
	File "msvcp140.dll"
	File "vccorlib140.dll"
	File "vcruntime140_1.dll"
	File "vcruntime140_threads.dll"
	File "vcruntime140.dll"
	File "vcamp140.dll"
	File "vcomp140.dll"
	; Files from C:\Users\username\anaconda3\Library\bin (required for libcurl)
	File "libssh2.dll"
	File "zlib.dll"
	File "zstd.dll"
	File "brotlicommon.dll"
	File "brotlienc.dll"
	File "brotlidec.dll"
	File "libcrypto-3-x64.dll"
	
	; Create Start Menu folder and shortcut
	CreateDirectory "$SMPROGRAMS\UHO"
	CreateShortCut "$SMPROGRAMS\UHO\UHO.lnk" "$INSTDIR\UHO.exe"
	
	; Create Desktop shortcut
	CreateShortCut "$DESKTOP\UHO.lnk" "$INSTDIR\UHO.exe"
	
	WriteUninstaller "$INSTDIR\uninstall.exe"
	
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "DisplayIcon" "$INSTDIR\UHO.exe,0"
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "DisplayName" "UHO"
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "InstallLocation" '"$INSTDIR"'
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "NoModify" 1
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "NoRepair" 1
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "Publisher" "Obstino - Društvo za razvoj podporne tehnologije"
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "QuietUninstallString" '"$INSTDIR\uninstall.exe"'
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "UninstallString" '"$INSTDIR\uninstall.exe"'
SectionEnd

Section "Uninstall"
#	Delete "$INSTDIR\UHO.exe"
#	Delete "$INSTDIR\melfilters.bin"
#	Delete "$INSTDIR\melfilters128.bin"
#	Delete "$INSTDIR\msvcp140.dll"
#	Delete "$INSTDIR\vcomp140.dll"
#	Delete "$INSTDIR\ten_vad.dll"
#	Delete "$INSTDIR\portaudio.dll"
#	Delete "$INSTDIR\onnxruntime.dll"
#	Delete "$INSTDIR\vcruntime140_1.dll"
#	Delete "$INSTDIR\vcruntime140.dll"
#	Delete "$INSTDIR\msvcp140_1.dll"
#	Delete "$INSTDIR\libopenblas.dll"
#	Delete "$INSTDIR\msvcp140_2.dll"
#	Delete "$INSTDIR\installer.nsi"
#	Delete "$INSTDIR\marblenet2.onnx"
#	Delete "$INSTDIR\PNCMODEL_punct_sl_quantized_weights.onnx"
#	Delete "$INSTDIR\sf21.int8.shrink.onnx"
#	Delete "$INSTDIR\ASRMODEL_sl.int8.onnx"
#	Delete "$INSTDIR\PNCVOCAB_sl.txt"
#	Delete "$INSTDIR\ASRVOCAB_sl.txt"
#	
#	Delete "$INSTDIR\uninstall.exe"
#	RMDir "$INSTDIR"
	
	Call un.deleteAll
SectionEnd
