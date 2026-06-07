#include "viewer.h"


Viewer::Viewer(std::vector<uint8_t*>& bufs, BufferInfo& bf_info)
	: buffers(bufs)
	, bufferInfo(bf_info)
{
	m_evReady = CreateEvent(NULL, TRUE, FALSE, NULL);
	m_hThread = CreateThread(NULL, 0, gui_running_routine, this, CREATE_SUSPENDED, NULL);
	m_hWnd = NULL;
	m_iCount = 0;
	curPos = { 0, 0 };
}

Viewer::~Viewer()
{
	CloseHandle(m_hThread);
	CloseHandle(m_evReady);
}

void Viewer::receive_buffer(BufferResult *res)
{
	const uint8_t* buf_address = buffers[res->BufferIndex];
	const uint8_t* src = buf_address;
	uint8_t* dst = bmpData.get();

	// 完成内容拷贝
	if (bufferInfo.Channels == 1) {
		for (unsigned i = 0; i < bufferInfo.Height; ++i) {
			dst = bmpData.get() + bmpStep * i;
			src = buf_address + bufferInfo.Step * i;
			for (unsigned j = 0; j < bufferInfo.Width; ++j) {
				dst[0] = dst[1] = dst[2] = *src;
				++src;
				dst += 3;
			}
		}
	}
	else {
		unsigned copy_bytes = 3 * bufferInfo.Width;
		for (unsigned i = 0; i < bufferInfo.Height; ++i) {
			memcpy(dst, src, copy_bytes);
			src += bufferInfo.Step;
			dst += bmpStep;
		}
	}

	// 发出通知，由其他线程处理
	// 之后立即返回
	PostMessage(m_hWnd, WM_USER + 1, res->BufferIndex, res->BuuferRcvCounter);

	if (res->BufferLost || res->BufferSkip) {
		PostMessage(m_hWnd, WM_USER + 2, res->BufferIndex,
			MAKELONG((res->BufferLost ? 1 : 0), (res->BufferSkip ? 1 : 0)));
	}
}

void Viewer::run()
{
	memset(&bi, 0, sizeof(bi));
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biBitCount = 24;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biXPelsPerMeter = 96;
	bi.bmiHeader.biYPelsPerMeter = 96;
	bi.bmiHeader.biCompression = BI_RGB;
	bi.bmiHeader.biWidth = bufferInfo.Width;
	bi.bmiHeader.biHeight = -(LONG)bufferInfo.Height;

	bmpStep = (bufferInfo.Width * 3 + 3) & ~0x03;

	size_t bmp_size = (size_t)bmpStep * bufferInfo.Height;
	bmpData = std::make_unique<uint8_t[]>(bmp_size);

	ResumeThread(m_hThread);
	WaitForSingleObject(m_evReady, 1000);
	ResetEvent(m_evReady);
}

void Viewer::exit()
{
	PostMessage(m_hWnd, WM_QUIT, 0, 0);

	DWORD thread_id = GetThreadId(m_hThread);
	PostThreadMessage(thread_id, WM_QUIT, 0, 0);

	WaitForSingleObject(m_hThread, 2000);
}

DWORD WINAPI Viewer::gui_running_routine(LPVOID thdData)
{
	Viewer& view = *(Viewer*)thdData;

	HMODULE hInstance = GetModuleHandle(NULL);
    WNDCLASSA wc = { 0 };
	wc.hInstance = hInstance;
	wc.lpszClassName = "MainWnd";
	wc.style = CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc = gui_main_wndproc;
	wc.hbrBackground = (HBRUSH)(COLOR_APPWORKSPACE + 1);
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);

    RegisterClassA(&wc);
	view.m_hWnd = CreateWindowA(wc.lpszClassName, "Frames Viewer",
		WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_HSCROLL | WS_VSCROLL,
		50, 50, 640, 480,
		(HWND)0, (HMENU)0, hInstance, (LPARAM*)thdData);

	ShowWindow(view.m_hWnd, SW_SHOW);
	UpdateWindow(view.m_hWnd);

	SetEvent(view.m_evReady);

	MSG msg;
	while (GetMessage(&msg, NULL, 0, 0))
	{
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}

	return 0;
}

LRESULT __stdcall Viewer::gui_main_wndproc(
	HWND hwnd, unsigned nID, WPARAM wParam, LPARAM lParam)
{
	Viewer* v = NULL;
	if (nID == WM_CREATE) {
		CREATESTRUCT* pcs = (CREATESTRUCT*)lParam;
		v = (Viewer*)(pcs->lpCreateParams);
		SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)v);
	}
	else { v = (Viewer*)GetWindowLongPtr(hwnd, GWLP_USERDATA); }

	switch (nID)
	{
	case WM_USER + 1: 
	{
		v->m_iCount++;
		InvalidateRect(hwnd, NULL, FALSE);

		printf("get image %u, at buffer %u\n", (uint32_t)lParam, (uint32_t)wParam);

	} break;
	case WM_USER + 2:
	{
		printf("[Error] Image %u %s %s\n", (uint32_t)wParam,
			LOWORD(lParam) ? "[Lost]" : "",
			HIWORD(lParam) ? "[Skip]" : "");

	} break;
	case WM_SIZE: {
		int nPages[2] = { LOWORD(lParam), HIWORD(lParam) };
		int nBars[2] = { SB_HORZ, SB_VERT };
		for (int i = 0; i < 2; ++i) {
			SCROLLINFO si = { 0 };
			si.cbSize = sizeof(SCROLLINFO);
			si.fMask = SIF_PAGE | SIF_RANGE;
			si.nPage = nPages[i];
			si.nMin = 0;
			si.nMax = (i == 0 ? (int)v->bufferInfo.Width : (int)v->bufferInfo.Height);
			SetScrollInfo(hwnd, nBars[i], &si, TRUE);
		}
		v->curPos.x = GetScrollPos(hwnd, SB_HORZ);
		v->curPos.y = GetScrollPos(hwnd, SB_VERT);
		InvalidateRect(hwnd, NULL, FALSE);
	} break;
	case WM_VSCROLL:
	case WM_HSCROLL:
	{
		const WORD wType = LOWORD(wParam);
		const BOOL bHorz = (nID == WM_HSCROLL);
		const int nBar = bHorz ? SB_HORZ : SB_VERT;

		SCROLLINFO si;
		si.cbSize = sizeof(SCROLLINFO);
		si.fMask = SIF_ALL;
		GetScrollInfo(hwnd, nBar, &si);

		int delta = 0;
		int posNew = si.nPos;
		int posOld = (bHorz ? v->curPos.x : v->curPos.y);

		switch (wType)
		{
		case SB_LINEUP: {
			posNew = posOld - 10;
			if (posNew < si.nMin)
				posNew = si.nMin;
		} break;
		case SB_LINEDOWN: {
			posNew = posOld + 10;
			if (posNew + (int)si.nPage - 1 > si.nMax)
				posNew = si.nMax - (int)si.nPage + 1;
		} break;
		case SB_PAGEUP: {
			posNew = posOld - (int)si.nPage;
			if (posNew < si.nMin)
				posNew = si.nMin;
		} break;
		case SB_PAGEDOWN: {
			posNew = posOld + (int)si.nPage;
			if (posNew + (int)si.nPage - 1 > si.nMax)
				posNew = si.nMax - (int)si.nPage + 1;
		} break;
		case SB_TOP: {
			posNew = si.nMin;
		} break;
		case SB_BOTTOM: {
			posNew = si.nMax - (int)si.nPage;
		} break;
		case SB_ENDSCROLL: {
		} break;
		case SB_THUMBPOSITION: {
			WORD wPos = HIWORD(wParam);
			posNew = si.nTrackPos;
		} break;
		case SB_THUMBTRACK: {
			WORD wPos = HIWORD(wParam);
			posNew = si.nTrackPos;
		} break;
		default:
			break;
		}

		delta = posNew - posOld;
		if (delta) {
			if (bHorz) v->curPos.x = posNew;
			else v->curPos.y = posNew;

			SetScrollPos(hwnd, nBar, posNew, TRUE);

			InvalidateRect(hwnd, NULL, FALSE);
		}

	} break;
	case WM_PAINT:
	{
		RECT rc;
		GetClientRect(hwnd, &rc);

		PAINTSTRUCT ps;
		HDC hdc = BeginPaint(hwnd, &ps);

		StretchDIBits(hdc, 0, 0, rc.right, rc.bottom,
			v->curPos.x,
			(v->bufferInfo.Height - rc.bottom - v->curPos.y),
			rc.right, rc.bottom,
			v->bmpData.get(), &v->bi, DIB_RGB_COLORS, SRCCOPY);

		char number[24] = { 0 };
		sprintf_s(number, 24, "%u", v->m_iCount);
        TextOutA(hdc, 0, 0, number, (int)strlen(number));

		EndPaint(hwnd, &ps);
	}
	return 0;
	case WM_NCDESTROY:
		PostQuitMessage(0);
		return 0;
	default:
		break;
	}

	return DefWindowProc(hwnd, nID, wParam, lParam);
}
