Unicode true
!include LogicLib.nsh
!include nsDialogs.nsh
!include MUI2.nsh

; Name of the installer
Name "UHO Windows v3.1.0"

; Output installer file
OutFile "UHO_Install.exe"

; Default install directory (no admin rights needed)
InstallDir "$LOCALAPPDATA\UHO"

; We do NOT request admin rights
RequestExecutionLevel user

; Run after install
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_FUNCTION "LaunchApp"

!define MUI_FINISHPAGE_RUN_TEXT "Zaženi UHO po namestitvi"
!define MUI_WELCOMEPAGE_TEXT "Dobrodošli v namestitvenem programu aplikacije UHO v3.1.0$\r$\nPo namestitvi bo aplikacija na voljo v meniju Start in na namizju."

Function LaunchApp
	;Exec '"$INSTDIR\UHO_Windows.exe"'
	ExecShell "" "$INSTDIR\UHO_Windows.exe" "" SW_SHOWNORMAL	; should display in foreground
	Sleep 1000
FunctionEnd

; Pages
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH	; option to run after install

!insertmacro MUI_LANGUAGE "Slovenian"

;!define MUI_HEADERIMAGE
;!define MUI_HEADERIMAGE_BITMAP "${NSISDIR}\Contrib\Graphics\Header\orange.bmp"
;!define MUI_WELCOMEFINISHPAGE_BITMAP "${NSISDIR}\Contrib\Graphics\Wizard\orange.bmp"

Section "Install"
	; Create install directory
	SetOutPath "$INSTDIR"

	; Copy main executable and DLLs
	File "UHO_Windows.exe"
	File "sloberta_vocab.txt"
	File "tokens.txt"
	File "v2.onnx"
	File "melfilters.bin"
	File "marblenet2.onnx"
	File "nlp_tc_pc.int8.onnx"
	File "sf21.int8.shrink.onnx"
	File "libopenblas.dll"
	File "onnxruntime.dll"
	File "portaudio.dll"
	File "msvcp140.dll"
	File "msvcp140_1.dll"
	File "msvcp140_2.dll"
	File "vcomp140.dll"
	File "vcruntime140.dll"
	File "vcruntime140_1.dll"

	; Create Start Menu folder and shortcut
	CreateDirectory "$SMPROGRAMS\UHO"
	CreateShortCut "$SMPROGRAMS\UHO\UHO.lnk" "$INSTDIR\UHO_Windows.exe"
	
	; Create Desktop shortcut
	CreateShortCut "$DESKTOP\UHO.lnk" "$INSTDIR\UHO_Windows.exe"
	
	WriteUninstaller "$INSTDIR\uninstall.exe"
	
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "DisplayIcon" "$INSTDIR\UHO_Windows.exe,0"
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "DisplayName" "UHO"
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "InstallLocation" '"$INSTDIR"'
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "NoModify" 1
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "NoRepair" 1
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "Publisher" "Obstino - Društvo za razvoj podporne tehnologije"
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "QuietUninstallString" '"$INSTDIR\uninstall.exe"'
	WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO" "UninstallString" '"$INSTDIR\uninstall.exe"'
SectionEnd

Section "Uninstall"
;	Delete "$INSTDIR\UHO_Windows.exe"
;	Delete "$INSTDIR\sloberta_vocab.txt"
;	Delete "$INSTDIR\tokens.txt"
;	Delete "$INSTDIR\v2.onnx"
;	Delete "$INSTDIR\melfilters.bin"
;	Delete "$INSTDIR\marblenet2.onnx"
;	Delete "$INSTDIR\nlp_tc_pc.int8.onnx"
;	Delete "$INSTDIR\sf21.int8.shrink.onnx"
;	Delete "$INSTDIR\libopenblas.dll"
;	Delete "$INSTDIR\onnxruntime.dll"
;	Delete "$INSTDIR\portaudio.dll"
;	Delete "$INSTDIR\msvcp140.dll"
;	Delete "$INSTDIR\msvcp140_1.dll"
;	Delete "$INSTDIR\msvcp140_2.dll"
;	Delete "$INSTDIR\vcomp140.dll"
;	Delete "$INSTDIR\vcruntime140.dll"
;	Delete "$INSTDIR\vcruntime140_1.dll"
;	Delete "$INSTDIR\uninstall.exe"
	RMDir /r "$INSTDIR"
	
	Delete "$SMPROGRAMS\UHO\UHO.lnk"
    RMDir "$SMPROGRAMS\UHO"
    Delete "$DESKTOP\UHO.lnk"
	
	DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\UHO"
SectionEnd
