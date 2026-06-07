#include <iostream>
#include <stdlib.h>
#include <assert.h>

#include <lsn_gv_camera.h>

#include <vector>
#include <thread>
#include "receiver.h"

#include <Windows.h>


int main(void)
{
	system("pause");

	// 枚举相机
	int camNum = lsgvGetCamerasCount();
	if (camNum == 0) {
		printf("Camera NOT found!\n");
		system("pause"); 
		return 1;
	}

	// 获取相机信息
	for (int i = 0; i < camNum; ++i) {
		const lsgv::GvCameraDescription* camDesc;
		if (camDesc = lsgvGetCameraDescription(i)) 
		{
			printf("Camera(%d) description:\n", i);
			printf("  vendor:  %s\n", camDesc->vendor);
			printf("  model:   %s\n", camDesc->model);
			printf("  version: %s\n", camDesc->version);
			printf("  SN:      %s\n", camDesc->serial_number);
			printf("  MAC_ID:  %02X\n", camDesc->device.mac_index);
			printf("  nPorts:  %u\n", camDesc->device.port_count);
			printf("\n");
		}
	}

	// 获得相机实例
	char errBuf[lsgv::ERROR_BUFFER_SIZE] = { 0 };
	lsgv::IGvCamera* cam = lsgvGetCameraInstance(0);
	if (!cam) {
		lsgvGetLastError(errBuf);
		printf("Failed to create instance!\n");
		printf("Error: %s\n", errBuf);
		system("pause"); 
		return 1;
	}
	printf("Camera instance created!\n");

	// 获取并设定相机参数

	unsigned line_frequency(0), max_line_frequency(0);
	unsigned brightness_red(0), brightness_green(0), brightness_blue(0);

	cam->GetPropertyValue(lsgv::CP_CAPTURE_FREQUENCY, &line_frequency);
	cam->GetPropertyValue(lsgv::CP_LED_BRIGHTNESS_RED, &brightness_red);
	cam->GetPropertyValue(lsgv::CP_LED_BRIGHTNESS_GREEN, &brightness_green);
	cam->GetPropertyValue(lsgv::CP_LED_BRIGHTNESS_BLUE, &brightness_blue);
	cam->GetPropertyValue(lsgv::CP_SENSOR_MAX_LINE_FREQUENCY, &max_line_frequency);

	cam->SetPropertyValue(lsgv::CP_FRAME_HEIGHT, 500);
	printf("Height set to %u\n", 500);

	// 设置采集速度
	cam->SetPropertyValue(lsgv::CP_CAPTURE_FREQUENCY, 1600);
	cam->GetPropertyValue(lsgv::CP_CAPTURE_FREQUENCY, &line_frequency);
	printf("Line frequency set to %u\n", line_frequency);

	// 设置采集亮度(R/G/B灯光独立设置): 1 ~ 10000
	cam->SetPropertyValue(lsgv::CP_LED_BRIGHTNESS_RED, 8000);
	cam->SetPropertyValue(lsgv::CP_LED_BRIGHTNESS_GREEN, 8000);
	cam->SetPropertyValue(lsgv::CP_LED_BRIGHTNESS_BLUE, 8000);
	printf("Brightness Level set to %u\n", 8000);
	
	// 设置触发模式：相机自触发
	cam->SetPropertyValue(lsgv::CP_LINE_TRIGGER_MODE, lsgv::FREERUN);

	FramesReceiver frmRcvr;

	// 提前获取帧内存大小信息
	lsgv::FrameMemoryInfo imgMem = { 0 };
	cam->GetFrameMemoryInfo(&imgMem);

	printf("The buffer infos: size:%llu, line_size:%u, pixel-channels:%u\n", 
		(unsigned long long)imgMem.buffer_size,
		imgMem.bytes_per_line, imgMem.bytes_per_pixel);

	frmRcvr.bfInfo.SizeInBytes = imgMem.buffer_size;
	frmRcvr.bfInfo.Step = imgMem.bytes_per_line;
	frmRcvr.bfInfo.Channels = imgMem.bytes_per_pixel;


	cam->GetPropertyValue(lsgv::CP_FRAME_WIDTH, &frmRcvr.bfInfo.Width);
	cam->GetPropertyValue(lsgv::CP_FRAME_HEIGHT, &frmRcvr.bfInfo.Height);
	printf("Image size: %u x %u\n", frmRcvr.bfInfo.Width, frmRcvr.bfInfo.Height);

	assert(frmRcvr.bfInfo.Step * frmRcvr.bfInfo.Height == frmRcvr.bfInfo.SizeInBytes);

	// 分配并设定用户缓存
	bool b = frmRcvr.allocate(frmRcvr.bfInfo.SizeInBytes, 10);
	assert(("Failed to allocate memory!", b));

	// 确保使用用户缓存
	cam->RegisterUserFrameBuffers(frmRcvr.bfInfo.SizeInBytes,
		(void**)frmRcvr.buffers.data(),
		(unsigned)frmRcvr.buffers.size());

	// 注册帧回调函数
	cam->RegisterEventHandler(lsgv::EVENT_FRAME_READY, 
		frmRcvr.evt_frame_ready, &frmRcvr);

	frmRcvr.start();

	// 开始采集
	printf("Press ANY key to start acquisition, ");
	system("pause");

	if (cam->StartCapture())
	{
		printf("Press ANY key to STOP acquisition.\n");
		system("pause");

		if (!cam->StopCapture()) {
			errBuf[0] = 0;
			lsgvGetLastError(errBuf);
			printf("Failed to stop! Error: %s\n", errBuf);
		}
	}
	else
	{
		errBuf[0] = 0;
		lsgvGetLastError(errBuf);
		printf("Failed to start! Error: %s\n", errBuf);
	}

	printf("press ANY key to exit...\n");
	system("pause");

	delete cam;
	return 0;
}

