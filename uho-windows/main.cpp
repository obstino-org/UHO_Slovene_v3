// UHO Windows v3.0
// Copyright (c) obstino-org. All rights reserved.
// Licensed under the MIT License.

#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX

#pragma comment(lib, "msimg32.lib")
#pragma comment(lib, "gdiplus.lib")

#include <windows.h>
#include <windowsx.h>
#include <Richedit.h>
#include <iostream>
#include <sstream>
#include <string>
#include <codecvt>
#include <thread>
#include <map>
#include <regex>
#include <queue>
#include <mutex>

#include "nemo_realfeed.h"
#include "nemo_punct_capit.h"

#include "resource.h"

#define SX GetSystemMetrics(SM_CXSCREEN)
#define SY GetSystemMetrics(SM_CYSCREEN)

#define OVERLAY_WIDTH	1000
#define OVERLAY_HEIGHT	80
#define LINE_HEIGHT	(OVERLAY_HEIGHT/2)

#define MAIN_WINDOW_WIDTH 290
#define MAIN_WINDOW_HEIGHT 250
#define TOP_OFFSET 20	// first button y offset

#define IDC_RADIO_QUALITY1	100
#define IDC_RADIO_QUALITY2	101
#define IDC_RADIO_QUALITY3	102
#define IDC_RADIO_QUALITY4	103
#define IDC_GROUPBOX1		104

#define IDC_RADIO_SOURCE_MIC	200
#define IDC_RADIO_SOURCE_AUDIO	201
#define IDC_GROUPBOX2			202

#define IDC_BUTTON_STARTSTOP	300

#define IDC_CHECKBOX_SHOWCAPTIONS	400

#define ID_EDIT_COPY 500

HWND hWndOverlay = NULL;
HWND hWndPrintout = NULL;
int editFontSize = 40;

HBRUSH hbrBack = CreateSolidBrush(RGB(255, 255, 255));
HBRUSH hbrBlack = CreateSolidBrush(RGB(0, 0, 0));

HFONT font = CreateFont(
	LINE_HEIGHT, 0,
	0, 0, FW_NORMAL,
	false, false, false,
	DEFAULT_CHARSET,
	OUT_DEFAULT_PRECIS,
	CLIP_DEFAULT_PRECIS,
	CLEARTYPE_QUALITY,
	DEFAULT_PITCH | FF_SWISS,
	L"Arial");

HFONT hFontGui = CreateFont(
	0,
	0,
	0,
	0,
	FW_NORMAL,
	FALSE,
	FALSE,
	FALSE,
	ANSI_CHARSET,
	OUT_DEFAULT_PRECIS,
	CLIP_DEFAULT_PRECIS,
	DEFAULT_QUALITY,
	DEFAULT_PITCH,
	L"Segoe UI");

shared_ptr<NeMoRealFeed> g_NeMoRealFeed;
shared_ptr<NeMoPC> g_NeMoPunctCapit;

mutex textLock;
wstring fullText = L"Tukaj bodo prikazani samodejni podnapisi.";	// L"";
wstring truncFullText = fullText; //L"";
int fullTextCutIndex = 0;

auto lastUpdateTime = std::chrono::system_clock::now().time_since_epoch();
wstring incFullText;

void fullTextUpdater(std::stop_token stop_token) {
	int newLen = 0;
	int prevLen = 0;
	float prevLettersPerSec = 5.0f;
	float endIndex = 0.0f;
	
	int minLettersPerSecond = 5;	// config
	int maxLettersPerSecond = 100;	// config
	float normalSecondsPerUpdate = g_NeMoRealFeed->getTimeASR(); //0.6f;	// config
	float minSecondsPerLetter = 1.0f / (float)maxLettersPerSecond;
	float maxSecondsPerLetter = 1.0f / (float)minLettersPerSecond;

	while (!stop_token.stop_requested()) {
		textLock.lock();
		newLen = fullText.length();
		textLock.unlock();

		if (newLen < prevLen) {
			prevLen = newLen;
			endIndex = std::clamp(endIndex, 0.0f, (float)newLen);
		}
		
		float lettersPerSec;
		if (newLen == prevLen) {
			lettersPerSec = prevLettersPerSec; //maxLettersPerSecond;
		}
		else {
			normalSecondsPerUpdate = g_NeMoRealFeed->getTimeASR();
			float secondsPerLetter = normalSecondsPerUpdate / (float)(newLen - prevLen);
			//secondsPerLetter = Math.min(maxSecondsPerLetter, secondsPerLetter);	// in [sec]
			secondsPerLetter = std::clamp(secondsPerLetter, minSecondsPerLetter, maxSecondsPerLetter);	// in [sec]
			lettersPerSec = 1.0f / secondsPerLetter;
			wprintf(L"lettersPerSec = %.3f\n", lettersPerSec);
			prevLettersPerSec = lettersPerSec;
		}
		
		auto t0 = chrono::high_resolution_clock::now();
		std::this_thread::sleep_for(std::chrono::milliseconds(30));
		auto t1 = chrono::high_resolution_clock::now();

		float timeElapsedSeconds = 0.001f * (float)chrono::duration_cast<chrono::milliseconds>(t1 - t0).count();
		float letterIncrement = timeElapsedSeconds * lettersPerSec;

		endIndex += letterIncrement;
		if (endIndex >= (float)prevLen) {
			prevLen = newLen;
		}
		
		endIndex = std::clamp(endIndex, 0.0f, (float)newLen);

		textLock.lock();
		int tmp = (int)endIndex;
		incFullText = fullText.substr(0, tmp);
		textLock.unlock();
	}
}

void updateFullText(wstring newFullText) {
	textLock.lock();
	wstring prevFullText = fullText;
	fullText = newFullText;
	wprintf(L"\n\n\nfullText = %s\n\n\n", fullText.c_str());
	lastUpdateTime = std::chrono::system_clock::now().time_since_epoch();
	textLock.unlock();
}

void newTextCallback(wstring newFullText)
{
	if (newFullText.length() == 0) {
		textLock.lock();
		fullText = truncFullText = L"";
		fullTextCutIndex = 0;
		textLock.unlock();
		return;
	}

	textLock.lock();
	PC_WordToks wtPrevFullText(blk + fullText);
	textLock.unlock();

	//newFullText = correctWstringMapping(newFullText);
	PC_WordToks wtNewFullText(blk + newFullText);
	
	wcout << endl;
	auto t0 = std::chrono::high_resolution_clock::now();
	newFullText = g_NeMoPunctCapit->punctuateAndCapitalize(wtPrevFullText, wtNewFullText).toString();
	auto t1 = std::chrono::high_resolution_clock::now();
	wprintf(L"punctuateAndCapitalize time = %lld [ms]\n", chrono::duration_cast<chrono::milliseconds>(t1 - t0).count());

	// newFullText contains updated text
	wstring prevFullText = fullText;
	int prevFullTextLen = prevFullText.length();
	int newFullTextLen = newFullText.length();
	//int msDelay = 0;

	updateFullText(newFullText);
	/*
	if (newFullTextLen <= prevFullTextLen) {
		updateFullText(newFullText);
		return;
	}

	int maxTotalDelayMs = std::min(500, (int)(1000.0 * g_NeMoRealFeed->captureStepSeconds));
	int delayMs = maxTotalDelayMs / (newFullTextLen - prevFullTextLen);
	for (int len = prevFullTextLen; len <= newFullTextLen; len++) {
		wstring incrementalFullText = newFullText.substr(0, len);
		updateFullText(incrementalFullText);
		std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
	}*/

	/*textLock.lock();
	fullText = newFullText;
	lastUpdateTime = std::chrono::system_clock::now().time_since_epoch();
	textLock.unlock();*/
}

bool g_bStarted = false;

enum MainWndMsgs {
	SwitchSoundSource,
	StartStop,
	StopSelf,
};

mutex mainQueueLock;
queue<MainWndMsgs> mainQueue;

void stopNeMo(HWND hWnd) {
	g_NeMoRealFeed->NeMoStopFeed();
	// wait for it to stop (TODO do some kindof timeout)
	while (g_NeMoRealFeed->NeMoIsRunning())
		std::this_thread::sleep_for(std::chrono::milliseconds(100));

	SetWindowText(GetDlgItem(hWnd, IDC_BUTTON_STARTSTOP), L"START");
	g_bStarted = false;
}

void startNeMo(HWND hWnd) {
	if (g_NeMoRealFeed->NeMoIsRunning())
		return;

	bool micOrSpeakers;
	if (IsDlgButtonChecked(hWnd, IDC_RADIO_SOURCE_AUDIO) == BST_CHECKED)
		micOrSpeakers = false;
	else if (IsDlgButtonChecked(hWnd, IDC_RADIO_SOURCE_MIC) == BST_CHECKED)
		micOrSpeakers = true;
	else
		micOrSpeakers = false;

	wcout << (micOrSpeakers ? L"mic" : L"stream") << endl;

	g_NeMoRealFeed->NeMoBeginFeed(newTextCallback, micOrSpeakers);
	g_bStarted = true;
	// wait for it to start (TODO do some kindof timeout)
	while (!g_NeMoRealFeed->NeMoIsRunning())
		std::this_thread::sleep_for(std::chrono::milliseconds(100));

	SetWindowText(GetDlgItem(hWnd, IDC_BUTTON_STARTSTOP), L"STOP");
}

void mainWndLooper(HWND hWnd) {

	while (true) {
		// get element from queue if there's any
		mainQueueLock.lock();
		if (!mainQueue.size()) {
			mainQueueLock.unlock();
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
			continue;
		}
		MainWndMsgs msg = mainQueue.front();
		mainQueue.pop();
		mainQueueLock.unlock();

		switch (msg) {
		case StartStop:
			if (g_bStarted == true)
				stopNeMo(hWnd);
			else
				startNeMo(hWnd);

			break;
		case SwitchSoundSource:
			if (g_bStarted == false) {
				wcout << L"g_bStarted = false (SwitchSoundSource)" << endl;
				break;
			}
			
			stopNeMo(hWnd);
			startNeMo(hWnd);
			break;
		case StopSelf:
			wcout << L"inside stopself\n";
			// cleanup NeMo
			if (g_bStarted)
				stopNeMo(hWnd);
			return;
		}
	}
}

thread mainWndLooperThread;
bool g_showCaptions = true;

LRESULT CALLBACK mainWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	static HWND wndShowCaptions;

	switch (uMsg) {
	case WM_CREATE: {
		// Create sound source buttons

		HWND wndVirZvoka = CreateWindowEx(0,
			L"BUTTON",
			L"Vir zvoka",
			WS_VISIBLE | WS_CHILD | BS_GROUPBOX,
			5, TOP_OFFSET, 250, 95,
			hWnd,
			(HMENU)IDC_GROUPBOX2,
			NULL,
			NULL);

		HWND wndZvocniki = CreateWindowEx(
			0,
			L"BUTTON",
			L"Zvočniki",
			BS_AUTORADIOBUTTON | WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP,
			10, TOP_OFFSET + 25, 220, 25,
			hWnd,
			(HMENU)IDC_RADIO_SOURCE_AUDIO,
			NULL,
			NULL);


		HWND wndMikrofon = CreateWindowEx(
			0,
			L"BUTTON",
			L"Mikrofon",
			BS_AUTORADIOBUTTON | WS_CHILD | WS_VISIBLE | WS_TABSTOP,
			10, TOP_OFFSET + 55, 220, 25,
			hWnd,
			(HMENU)IDC_RADIO_SOURCE_MIC,
			NULL,
			NULL);

		SendMessage(GetDlgItem(hWnd, IDC_RADIO_SOURCE_AUDIO), BM_SETCHECK, BST_CHECKED, 0);

		// Create checkbox (to show captions or not)
		wndShowCaptions = CreateWindowEx(
			0,
			L"BUTTON",
			L"Podnapisi v spodnji vrstici",
			BS_CHECKBOX | WS_CHILD | WS_VISIBLE | BST_CHECKED | BS_MULTILINE,
			10, TOP_OFFSET + 100, 250, 25,
			hWnd,
			(HMENU)IDC_CHECKBOX_SHOWCAPTIONS,
			NULL,
			NULL);

		SendMessage(wndShowCaptions, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);

		// Create Start/Stop button

		HWND wndStart = CreateWindowEx(0,
			L"BUTTON",
			L"START",
			WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
			80, TOP_OFFSET + 140,
			100, 25,
			hWnd,
			(HMENU)IDC_BUTTON_STARTSTOP,
			NULL,
			NULL);

		SendMessage(wndVirZvoka, WM_SETFONT, (WPARAM)hFontGui, (LPARAM)TRUE);
		SendMessage(wndZvocniki, WM_SETFONT, (WPARAM)hFontGui, (LPARAM)TRUE);
		SendMessage(wndMikrofon, WM_SETFONT, (WPARAM)hFontGui, (LPARAM)TRUE);
		SendMessage(wndStart, WM_SETFONT, (WPARAM)hFontGui, (LPARAM)TRUE);
		SendMessage(wndShowCaptions, WM_SETFONT, (WPARAM)hFontGui, (LPARAM)TRUE);

		mainWndLooperThread = thread(mainWndLooper, hWnd);
	} break;

	case WM_COMMAND:
		switch (LOWORD(wParam)) {
		case IDC_BUTTON_STARTSTOP:
			mainQueueLock.lock();
			mainQueue.push(StartStop);
			mainQueueLock.unlock();
			break;

		case IDC_RADIO_SOURCE_AUDIO:
		case IDC_RADIO_SOURCE_MIC:
			mainQueueLock.lock();
			mainQueue.push(SwitchSoundSource);
			mainQueueLock.unlock();
			break;

		case IDC_CHECKBOX_SHOWCAPTIONS:
			g_showCaptions = (IsDlgButtonChecked(hWnd, IDC_CHECKBOX_SHOWCAPTIONS) == BST_CHECKED);
			break;
		}
		break;

	case WM_DESTROY:
		/*
		// TODO stop looper thread
		if (g_NeMoRealFeed->NeMoIsRunning()) {
			g_NeMoRealFeed->NeMoStopFeed();
			while (g_NeMoRealFeed->NeMoIsRunning())
				std::this_thread::sleep_for(std::chrono::milliseconds(100));
		}*/
		wcout << L"sending StopSelf\n";
		mainQueueLock.lock();
		mainQueue.push(StopSelf);
		mainQueueLock.unlock();
		
		PostQuitMessage(0);
		break;
	}

	return DefWindowProc(hWnd, uMsg, wParam, lParam);
}

enum ZBID
{
	ZBID_DEFAULT = 0,
	ZBID_DESKTOP = 1,
	ZBID_UIACCESS = 2,
	ZBID_IMMERSIVE_IHM = 3,
	ZBID_IMMERSIVE_NOTIFICATION = 4,
	ZBID_IMMERSIVE_APPCHROME = 5,
	ZBID_IMMERSIVE_MOGO = 6,
	ZBID_IMMERSIVE_EDGY = 7,
	ZBID_IMMERSIVE_INACTIVEMOBODY = 8,
	ZBID_IMMERSIVE_INACTIVEDOCK = 9,
	ZBID_IMMERSIVE_ACTIVEMOBODY = 10,
	ZBID_IMMERSIVE_ACTIVEDOCK = 11,
	ZBID_IMMERSIVE_BACKGROUND = 12,
	ZBID_IMMERSIVE_SEARCH = 13,
	ZBID_GENUINE_WINDOWS = 14,
	ZBID_IMMERSIVE_RESTRICTED = 15,
	ZBID_SYSTEM_TOOLS = 16,

	//Windows 10+
	ZBID_LOCK = 17,
	ZBID_ABOVELOCK_UX = 18
};

void DebugWString(const std::wstring& ws) {
	for (wchar_t c : ws) {
		std::wcout << L"Character: " << c << L" Code: 0x"
			<< std::hex << std::setw(4) << std::setfill(L'0')
			<< static_cast<int>(c) << std::endl;
	}
}

LRESULT CALLBACK wndOverlayProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	static HBRUSH rectBrush;
	static COLORREF captionsBackground = RGB(127, 127, 127);

	switch (uMsg) {
	case WM_DESTROY:
		DeleteObject(rectBrush);
		PostQuitMessage(0);
		break;

	case WM_CREATE:
		rectBrush = CreateSolidBrush(captionsBackground);
		SetTimer(hWnd, 0, 10, 0);	// set a 10ms timer (doesn't even have to be too accurate)
		break;

	case WM_TIMER: {
		textLock.lock();
		
		auto time2 = std::chrono::system_clock::now().time_since_epoch();
		bool dontShowCaptions = std::chrono::duration_cast<chrono::seconds>(time2 - lastUpdateTime).count() >= 10 || !g_showCaptions;
		if (dontShowCaptions) {
			fullTextCutIndex = (int)incFullText.length();
			truncFullText = L"";
		}

		/*
		if (fullText.length() && fullTextCutIndex <= fullText.length()) {
			if (fullTextCutIndex == fullText.length())
				truncFullText = L"";
		}*/
		textLock.unlock();

		HDC hdc, hdcMem;
		HBITMAP hbm;
		int idc;
		POINT p;
		RECT r;

		hdc = GetDC(hWnd);
		hdcMem = CreateCompatibleDC(hdc);
		hbm = CreateCompatibleBitmap(hdc, OVERLAY_WIDTH, OVERLAY_HEIGHT);

		idc = SaveDC(hdcMem);
		SelectObject(hdcMem, hbm);

		// <draw>
		GetClientRect(hWnd, &r);
		FillRect(hdcMem, &r, hbrBlack);

		GetCursorPos(&p);
		
		int wndX = (SX - OVERLAY_WIDTH) / 2;
		int wndY = (SY - 2 * OVERLAY_HEIGHT);
		SetWindowPos(
			hWnd,
			HWND_TOPMOST, //HWND_TOP,
			wndX,
			wndY,
			OVERLAY_WIDTH,
			OVERLAY_HEIGHT,
			SWP_NOACTIVATE | SWP_SHOWWINDOW
		);

		// <draw>
		idc = SaveDC(hdc);
		SetBkColor(hdcMem, captionsBackground);
		SetTextColor(hdcMem, RGB(255, 255, 255));
		
		RECT rect;
		rect.top = 0;
		rect.left = 0;
		rect.right = OVERLAY_WIDTH;
		rect.bottom = OVERLAY_HEIGHT;

		if(!dontShowCaptions)
			FillRect(hdcMem, &rect, rectBrush);

		SelectObject(hdcMem, font);
		
		textLock.lock();
		wstring tmpFullText = truncFullText;

		//wcout << L"DEBUGGING IT:\n";
		//DebugWString(fullText);
		//wcout << L"________________\n";

		while (true) {
			RECT probeRect = { 0 };
			probeRect.right = OVERLAY_WIDTH;

			auto t0 = std::chrono::high_resolution_clock::now();
			DrawText(hdcMem, tmpFullText.c_str(), -1, &probeRect, DT_LEFT | DT_WORDBREAK | DT_CALCRECT);
			auto t1 = std::chrono::high_resolution_clock::now();
			//wprintf(L"DrawText time = %lld [ms]\n", chrono::duration_cast<chrono::milliseconds>(t1 - t0).count());
			
			//wcout << "ProbeRect(bottom-top)=" << probeRect.bottom - probeRect.top << "; OVERLAY_HEIGHT=" << OVERLAY_HEIGHT << endl;
			
			if (probeRect.bottom - probeRect.top <= OVERLAY_HEIGHT)
				break;

			int lastNonAlphaCharPos = 0;

			for (int i = 0; i < tmpFullText.length(); i++) {
				memset(&probeRect, 0, sizeof(RECT));
				probeRect.right = OVERLAY_WIDTH;

				wstring subStr = wstring(tmpFullText.begin(), tmpFullText.begin() + i);
				DrawText(hdcMem, subStr.c_str(), -1, &probeRect, DT_LEFT | DT_WORDBREAK | DT_CALCRECT);
				if (probeRect.bottom - probeRect.top > LINE_HEIGHT)
					break;

				if (!iswalpha(tmpFullText[i]) && tmpFullText[i] != L'*') {
					lastNonAlphaCharPos = i;
					if (tmpFullText.length() > lastNonAlphaCharPos)
						lastNonAlphaCharPos++;
				}
			}

			fullTextCutIndex += lastNonAlphaCharPos;
			tmpFullText = wstring(tmpFullText.begin() + lastNonAlphaCharPos, tmpFullText.end());
		}
		
		if (fullTextCutIndex <= incFullText.size()) {
			truncFullText = wstring(incFullText.begin() + fullTextCutIndex, incFullText.end());
		}

		tmpFullText = truncFullText;
		std::erase(tmpFullText, L'*');

		textLock.unlock();

		DrawText(hdcMem, tmpFullText.c_str(), -1, &r, DT_LEFT | DT_WORDBREAK);

		RestoreDC(hdc, idc);
		// </draw>

		BitBlt(hdc, 0, 0, SX, SY, hdcMem, 0, 0, SRCCOPY);

		RestoreDC(hdcMem, idc);
		DeleteObject(hbm);
		DeleteDC(hdcMem);
		ReleaseDC(hWnd, hdc);
	} break;

	default:
		return DefWindowProc(hWnd, uMsg, wParam, lParam);
	}

	return 0;
}

void overlayThread()
{
	//HWND wndOverlay;
	WNDCLASSW wc = { 0 };
	MSG msg;
	WCHAR lpClass[] = L"UHO_Overlay";
	WCHAR lpWndName[] = L"UHO Overlay";
	
	wc.style = 0;
	wc.lpfnWndProc = wndOverlayProc;
	wc.cbClsExtra = 0;
	wc.cbWndExtra = 0;
	wc.hInstance = GetModuleHandle(NULL);
	wc.hIcon = NULL;
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);
	wc.hbrBackground = hbrBack;
	wc.lpszMenuName = NULL;
	wc.lpszClassName = lpClass;

	RegisterClassW(&wc);

	HWND(WINAPI * CreateWindowInBand)(
		DWORD dwExStyle,
		LPCWSTR lpClassName,
		LPCWSTR lpWindowName,
		DWORD dwStyle,
		int x,
		int y,
		int nWidth,
		int nHeight,
		HWND hWndParent,
		HMENU hMenu,
		HINSTANCE hInstance,
		LPVOID lpParam,
		DWORD dwBand);

	*(FARPROC*)&CreateWindowInBand = GetProcAddress(
		GetModuleHandle(L"user32.dll"), "CreateWindowInBand");

	if (CreateWindowInBand && (hWndOverlay = CreateWindowInBand(
		/*WS_EX_CLIENTEDGE | */WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
		lpClass,
		lpWndName,
		WS_VISIBLE | WS_POPUP,
		0, 0,
		OVERLAY_WIDTH, OVERLAY_HEIGHT,
		NULL,
		NULL,
		GetModuleHandle(NULL),
		NULL,
		ZBID_UIACCESS
	))) {
		//MessageBox(0, L"success", L"", 0);
	}
	else {
		hWndOverlay = CreateWindowExW(
			/*WS_EX_CLIENTEDGE | */WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
			lpClass,
			lpWndName,
			WS_VISIBLE | WS_POPUP,
			0, 0,
			OVERLAY_WIDTH, OVERLAY_HEIGHT,
			NULL,
			NULL,
			GetModuleHandle(NULL),
			NULL
		);
	}

	BYTE opacity = 230; // 0 opacity means completely transparent, 255 means not transparent at all
	SetLayeredWindowAttributes(hWndOverlay, RGB(0, 0, 0), opacity, LWA_COLORKEY | LWA_ALPHA);

	while (GetMessage(&msg, NULL, 0, 0)) {
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}

	wprintf(L"[overlay] got to this point\n");

	hWndOverlay = NULL;
	return;
}

void resetEdit(HWND hWnd, HWND hEdit) {
	int padding = 30;
	
	RECT r;
	GetClientRect(hWnd, &r);

	int newX, newY, newWidth, newHeight;
	newX = newY = padding;
	newWidth = r.right - 2 * padding;
	newHeight = r.bottom - 2 * padding;

	MoveWindow(hEdit, newX, newY, newWidth, newHeight, TRUE);
}

void resetStatic(HWND hWnd, HWND hStatic) {
	int padding = 30;

	RECT r;
	GetClientRect(hWnd, &r);

	int newX, newY, newWidth, newHeight;
	newX = padding;
	newY = 0;
	newWidth = r.right - 2 * padding;
	newHeight = 30;

	MoveWindow(hStatic, newX, newY, newWidth, newHeight, TRUE);
}

void setEditFontSize(HWND hEdit, int size) {
	static HFONT editFont = NULL;
	HFONT newFont;

	newFont = CreateFont(
		size, 0,
		0, 0, FW_NORMAL,
		false, false, false,
		DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS,
		CLIP_DEFAULT_PRECIS,
		CLEARTYPE_QUALITY,
		DEFAULT_PITCH | FF_SWISS,
		L"Arial");
	SendMessage(hEdit, WM_SETFONT, (WPARAM)newFont, (LPARAM)TRUE);

	if (editFont != NULL)
		DeleteObject(editFont);
	editFont = newFont;
}

LRESULT CALLBACK hWndPrintoutProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	int timerPeriodMs = 50;
	static HWND hEdit;
	static HWND hStatic;

	switch (uMsg) {
	case WM_DESTROY:
		wprintf(L"[hWndPrintoutProc] got WM_DESTROY\n");
		PostQuitMessage(0);
		break;

	case WM_CREATE: {
		// Disable [X] button
		HMENU hMenu = GetSystemMenu(hWnd, FALSE);
		if (hMenu)
			EnableMenuItem(hMenu, SC_CLOSE, MF_BYCOMMAND | MF_GRAYED);

		/*
		hEdit = CreateWindow(
			L"EDIT", L"",
			WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_LEFT | ES_MULTILINE | ES_READONLY,
			0, 0, 0, 0,
			hWnd,
			NULL, NULL, NULL
		);
		*/
		hEdit = CreateWindow(
			MSFTEDIT_CLASS, L"Tukaj bo izpisano besedilo govora.",
			WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_LEFT | ES_MULTILINE | ES_READONLY | WS_BORDER | WS_TABSTOP,
			0, 0, 0, 0,
			hWnd,
			NULL, NULL, NULL
		);

		setEditFontSize(hEdit, editFontSize);
		resetEdit(hWnd, hEdit);

		hStatic = CreateWindow(
			L"STATIC", L"Besedilo je izbrano - izpis začasno zaustavljen",
			WS_CHILD,
			0, 0, 0, 0,
			hWnd,
			NULL, NULL, NULL
		);
		SendMessage(hStatic, WM_SETFONT, (WPARAM)hFontGui, (LPARAM)TRUE);
		resetStatic(hWnd, hStatic);

		SetTimer(hWnd, 0, timerPeriodMs, 0);
	} break;

	case WM_COMMAND:
		if (LOWORD(wParam) == ID_EDIT_COPY)
			SendMessage(hEdit, WM_COPY, 0, 0);
		break;

	case WM_CTLCOLORSTATIC: {
		HDC hdc = (HDC)wParam;
		SetTextColor(hdc, RGB(255, 0, 0));
		SetBkMode(hdc, TRANSPARENT);
		return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
	} break;

	case WM_SIZE:
		resetEdit(hWnd, hEdit);
		resetStatic(hWnd, hStatic);
		break;

	case WM_CONTEXTMENU: {
		HMENU hMenu = CreatePopupMenu();
		AppendMenu(hMenu, MF_STRING, ID_EDIT_COPY, TEXT("Kopiraj"));
		TrackPopupMenu(hMenu, TPM_RIGHTBUTTON, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 0, hWnd, NULL);
	} break;

	case WM_TIMER: {
		static bool updateOnDeselect = false;
		static bool smoothScroll = false;
		static wstring prevFullTextMod = L"";
		static POINT maxScrollPos = { 0 };

		// Smooth scroll to the bottom if necessary
		if (smoothScroll == true) {
			double linesPerSec = 4.0;
			double pixPerSec = editFontSize * linesPerSec;
			int pixPerIt = (int)(pixPerSec * (double)timerPeriodMs/1000.0);

			POINT tmpScrollPos = { 0 };
			SendMessage(hEdit, EM_GETSCROLLPOS, 0, (LPARAM)&tmpScrollPos);
			tmpScrollPos.y += pixPerIt;
			if(tmpScrollPos.y < maxScrollPos.y)
				SendMessage(hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&tmpScrollPos);
			else {
				SendMessage(hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&maxScrollPos);
				smoothScroll = false;
			}
		}

		// Make a copy of full text
		wstring fullTextMod;
		textLock.lock();
		fullTextMod = incFullText;
		textLock.unlock();

		// Change * symbol to newline
		//wprintf(L"11111111111>fullTextMod = %s\n", fullTextMod.c_str());
		fullTextMod = std::regex_replace(fullTextMod, std::wregex(L"\\*"), L"\r\n\r\n");
		//wprintf(L"22222222222>fullTextMod = %s\n", fullTextMod.c_str());

		// Get selection info
		DWORD dwSelFrom, dwSelTo;
		SendMessage(hEdit, EM_GETSEL, (WPARAM)&dwSelFrom, (LPARAM)&dwSelTo);
		bool isTextSelected = dwSelFrom != dwSelTo;

		// don't update if previous text is same (unless just now text was deselected)
		if (fullTextMod == prevFullTextMod) {
			if(isTextSelected)
				ShowWindow(hStatic, SW_SHOW);
			else
				ShowWindow(hStatic, SW_HIDE);
			
			if (!updateOnDeselect)
				break;
			else
				updateOnDeselect = false;
		}

		prevFullTextMod = fullTextMod;

		// if currently text is being selected, don't update
		if (isTextSelected) {
			updateOnDeselect = true;
			ShowWindow(hStatic, SW_SHOW);
			break;
		}
		ShowWindow(hStatic, SW_HIDE);

		// Procede
		POINT scrollPos = { 0 };
		SendMessage(hEdit, EM_GETSCROLLPOS, 0, (LPARAM)&scrollPos);

		// Disable redraw and get current text selection
		SendMessage(hEdit, WM_SETREDRAW, FALSE, 0);
		//SendMessage(hEdit, EM_GETSEL, (WPARAM)&dwSelFrom, (LPARAM)&dwSelTo);

		// Update EDIT
		//SetWindowText(hEdit, fullTextMod.c_str());
		SetWindowText(hEdit, fullTextMod.c_str());
		
		// Obtain maximum scroll
		SendMessage(hEdit, WM_VSCROLL, SB_BOTTOM, 0);
		//POINT maxScrollPos = { 0 };
		SendMessage(hEdit, EM_GETSCROLLPOS, 0, (LPARAM)&maxScrollPos);
		//wprintf(L"Current position: %i of %i\n", scrollPos.y, maxScrollPos.y);
		int numLinesBehind = (maxScrollPos.y - scrollPos.y) / editFontSize;
		if (maxScrollPos.y > 0 && numLinesBehind <= 3)
			smoothScroll = true;

		// Restore selection
		SendMessage(hEdit, EM_SETSEL, (WPARAM)dwSelFrom, (LPARAM)dwSelTo);

		// Scroll to saved position
		SendMessage(hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&scrollPos);

		// Redraw EDIT and restore selection (TODO: check if from/to values are in valid range)
		SendMessage(hEdit, WM_SETREDRAW, TRUE, 0);

		InvalidateRect(hEdit, NULL, TRUE);
		UpdateWindow(hEdit);
	} break;

	default:
		return DefWindowProc(hWnd, uMsg, wParam, lParam);
	}

	return 0;
}

void printoutThread()
{
	//HWND hWndPrintout;
	WNDCLASSEXW wc = { 0 };
	MSG msg;
	WCHAR lpClass[] = L"UHO_Printout";
	WCHAR lpWndName[] = L"UHO - izpis govora";

	int sx, sy;
	int initialWidth;
	int initialHeight;
	int initialX, initialY;

	//DEVMODE devMode;
	//EnumDisplaySettings(NULL, ENUM_CURRENT_SETTINGS, &devMode);
	sx = GetSystemMetrics(SM_CXSCREEN);//devMode.dmPelsWidth;
	sy = GetSystemMetrics(SM_CYSCREEN);//devMode.dmPelsHeight;

	initialWidth = (sx / 2);
	initialHeight = (sy / 2);
	initialX = (sx - initialWidth) / 2;
	initialY = (sy - initialHeight) / 2;

	wc.style = 0;
	wc.lpfnWndProc = hWndPrintoutProc;
	wc.cbClsExtra = 0;
	wc.cbWndExtra = 0;
	wc.hInstance = GetModuleHandle(NULL);
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);
	wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
	wc.lpszMenuName = NULL;
	wc.lpszClassName = lpClass;
	wc.hIcon = LoadIcon(GetModuleHandle(0), MAKEINTRESOURCE(IDI_ICON1));
	wc.hIconSm = LoadIcon(GetModuleHandle(0), MAKEINTRESOURCE(IDI_ICON1));
	wc.cbSize = sizeof(WNDCLASSEX);

	RegisterClassExW(&wc);

	hWndPrintout = CreateWindowExW(
		WS_EX_OVERLAPPEDWINDOW,
		lpClass,
		lpWndName,
		WS_VISIBLE | WS_OVERLAPPEDWINDOW,
		initialX, initialY,
		initialWidth, initialHeight,
		NULL,
		NULL,
		GetModuleHandle(NULL),
		NULL
	);

	while (GetMessage(&msg, NULL, 0, 0)) {
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}

	wprintf(L"[printout] got to this point\n");

	hWndPrintout = NULL;

	return;
}

int WINAPI _WinMain(HINSTANCE hInst, HINSTANCE hPrevInst, LPSTR pStr, int nCmd)
{
	_setmode(_fileno(stdout), _O_U16TEXT);	// needed for std::towlower etc.
	// Set console output to UTF-8
	SetConsoleOutputCP(CP_UTF8);
	// For wcout, also set the input code page
	SetConsoleCP(CP_UTF8);

	LoadLibrary(TEXT("Msftedit.dll"));

	g_NeMoRealFeed = make_shared<NeMoRealFeed>();

	thread thrOverlay = thread(overlayThread);
	thread thrPrintout = thread(printoutThread);
	jthread thrTextUpdater = jthread(fullTextUpdater);

	//Sleep(1000);	// wait so that main window will be displayed on top (i.e. not behind printout window)
	std::this_thread::sleep_for(std::chrono::milliseconds(1000));

	g_NeMoPunctCapit = make_shared<NeMoPC>();

	WNDCLASSEX wc = { 0 };

	wc.cbSize = sizeof(WNDCLASSEX);
	wc.lpfnWndProc = mainWndProc;
	wc.lpszClassName = L"UHO_Windows";
	wc.hInstance = hInst;
	wc.hCursor = LoadCursor(hInst, IDC_ARROW);
	wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);//(HBRUSH)GetStockObject(LTGRAY_BRUSH);
	wc.hIcon = LoadIcon(hInst, MAKEINTRESOURCE(IDI_ICON1));
	wc.hIconSm = LoadIcon(hInst, MAKEINTRESOURCE(IDI_ICON1));

	RegisterClassEx(&wc);

	HWND hWnd;

	int defXPos, defYPos;
	defXPos = (SX - MAIN_WINDOW_WIDTH) / 2;
	defYPos = (SY - MAIN_WINDOW_HEIGHT) / 2;

	hWnd = CreateWindowEx(WS_EX_OVERLAPPEDWINDOW,
		wc.lpszClassName,
		L"UHO v3.0",
		WS_SYSMENU | WS_VISIBLE | WS_MINIMIZEBOX,
		defXPos, defYPos,
		MAIN_WINDOW_WIDTH,
		MAIN_WINDOW_HEIGHT,
		NULL, NULL, hInst, NULL);

	MSG msg;

	while (GetMessage(&msg, NULL, 0, 0)) {
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}
	wcout << L"Outside GetMessage in WinMain" << endl;
	if(mainWndLooperThread.joinable())
		mainWndLooperThread.join();

	if(hWndOverlay)
		SendMessage(hWndOverlay, WM_DESTROY, 0, 0);
	if(hWndPrintout)
		SendMessage(hWndPrintout, WM_DESTROY, 0, 0);

	thrTextUpdater.request_stop();
	if(thrOverlay.joinable())
		thrOverlay.join();
	if(thrPrintout.joinable())
		thrPrintout.join();

	return EXIT_SUCCESS;
}

void test();

int main() {
	// test(); return 0;
	return _WinMain(GetModuleHandle(NULL), 0, GetCommandLineA(), SW_SHOW);
}

void test() {
	_setmode(_fileno(stdout), _O_U16TEXT);
	// Set console output to UTF-8
	SetConsoleOutputCP(CP_UTF8);
	// For wcout, also set the input code page
	SetConsoleCP(CP_UTF8);

	g_NeMoPunctCapit = make_shared<NeMoPC>();

	wstring s1 = L"Dober dan, moje ime je Blaž. Trenutno preizkušan variatno aplikacije z ločili!";
	wstring s2 = L"dober dan moje ime je blaž trenutno preizkušam variatno aplikacije z ločili in me zanima";

	PC_WordToks wt1(s1);
	PC_WordToks wt2(s2);

	PC_WordToks wtOut = g_NeMoPunctCapit->punctuateAndCapitalize(wt1, wt2);
	wcout << wtOut.toString() << endl;
}
