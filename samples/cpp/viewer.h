#pragma once

#include <Windows.h>
#include <vector>
#include <memory>
#include <inttypes.h>



class Viewer
{
public:
	struct BufferInfo {
		size_t		SizeInBytes;
		uint32_t	Step;
		uint32_t	Width;
		uint32_t	Height;
		uint32_t	Channels;
	};
	struct BufferResult {
		uint32_t	BufferIndex;
		uint32_t	BuuferRcvCounter;
		bool		BufferLost;
		bool		BufferSkip;
	};
public:
	Viewer(std::vector<uint8_t*>& bufs, BufferInfo& bf_info);
	~Viewer();
	void receive_buffer(BufferResult* res);
	void run();
	void exit();
	static DWORD WINAPI gui_running_routine(LPVOID thdData);
	static LRESULT __stdcall gui_main_wndproc(HWND hwnd, unsigned nID, WPARAM wParam, LPARAM lParam);

private:
	std::vector<uint8_t*>& buffers;
	BufferInfo& bufferInfo;
	HANDLE m_evReady;
	HANDLE m_hThread;
	HWND m_hWnd;

	uint32_t m_iCount;
	POINT curPos;
	BITMAPINFO	bi;
	std::unique_ptr<uint8_t[]> bmpData;
	unsigned bmpStep;
};
