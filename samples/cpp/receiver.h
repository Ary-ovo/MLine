#pragma once

#include "viewer.h"

class FramesReceiver
{
public:
	static void _stdcall evt_frame_ready(
		unsigned arg0, unsigned arg1, void* user_data);

	FramesReceiver() : _viewer(buffers, bfInfo) {}
	~FramesReceiver();
	bool allocate(size_t size, unsigned dataCount);
	void start();

	std::vector<uint8_t*> buffers;
	Viewer::BufferInfo bfInfo;

private:
	Viewer _viewer;
	struct {
		uint32_t image_count;
	} d;
};
