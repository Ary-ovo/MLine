#include "receiver.h"


void _stdcall FramesReceiver::evt_frame_ready(
	unsigned arg0, unsigned arg1, void* user_data)
{
	FramesReceiver* pthis = reinterpret_cast<FramesReceiver*>(user_data);
	if (!pthis) return;

	auto& d = pthis->d;

	// 判断 arg1 参数 bit:0 以确定图像是否完整
	bool has_lost_in_this_frame = (arg1 & 0x01);

	// 判断 arg1 参数 bit:1 以确定图像与上一帧图像之间是否有丢失
	bool has_skip_from_last_frame = (arg1 & 0x02);

	if (arg0 < (unsigned)pthis->buffers.size())
	{
		Viewer::BufferResult res = { 0 };
		res.BufferIndex = arg0;
		res.BuuferRcvCounter = d.image_count;
		res.BufferLost = has_lost_in_this_frame;
		res.BufferSkip = has_skip_from_last_frame;

		pthis->_viewer.receive_buffer(&res);
	}

	++d.image_count;
}

FramesReceiver::~FramesReceiver()
{
	_viewer.exit();
	for (uint8_t* ptr : buffers)
		::free(ptr);
}

bool FramesReceiver::allocate(size_t size, unsigned dataCount)
{
	if (!buffers.empty()) {
		for (uint8_t* ptr : buffers)
			::free(ptr);
		buffers.clear();
	}

	buffers.resize(dataCount, 0);

	for (uint8_t*& ptr : buffers) {
		ptr = (uint8_t*)::malloc(size);
		if (!ptr)
			return false;
	}

	return true;
}

void FramesReceiver::start()
{
	_viewer.run();
}
