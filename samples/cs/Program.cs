using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

using Lsgv;

namespace smap_cs
{
    class Program
    {
        static UInt64 frame_count = 0;
        static UInt64 incomplete_count = 0;
        static UInt64 line_lost_count = 0;

        static void Main(string[] args)
        {
            // 枚举相机
            int camNum = GvCamera.GetCamerasCount();
            if (camNum < 1) {
                Console.WriteLine("Device NOT detected.");
                Console.ReadKey();
                return;
            }

            Console.WriteLine("Camera count is {0}\n", camNum);

            // 获取相机信息
            for (int i = 0; i < camNum; ++i)
            {
                GvCameraDescription camDesc = GvCamera.GetCameraDescription(i);
                if (camDesc != null)
                {
                    Console.WriteLine("Camera {0}:", i);
                    Console.WriteLine(" - vendor: {0}", camDesc.vendor);
                    Console.WriteLine(" - model: {0}", camDesc.model);
                    Console.WriteLine(" - version: {0}", camDesc.version);
                    Console.WriteLine(" - serial_number: {0}", camDesc.serial_number);
                    Console.WriteLine(" - mac_index: {0:X}", camDesc.mac_index);
                    Console.WriteLine(" - port_count: {0}", camDesc.port_count);
                    Console.WriteLine("");
                }
            }

            // 获得相机实例
            GvCamera cam;
            try {
                cam = GvCamera.GetCameraInstance(0);
            }
            catch (System.Exception except) {
                Console.WriteLine("Failed: {0}", except.ToString());
                return;
            }

            Console.WriteLine("Camera instance created.");

            // 获取并设定相机参数
            uint line_frequency = 0;
            uint sensor_dpi = 0;
            uint sensor_width = 0;
            uint brightness_red = 0;
            uint brightness_green = 0;
            uint brightness_blue = 0;

            cam.GetPropertyValue(GvCameraProperties.CP_CAPTURE_FREQUENCY, ref line_frequency);
            Console.WriteLine("Camera frequency is {0}", line_frequency);
            cam.GetPropertyValue(GvCameraProperties.CP_SENSOR_DPI, ref sensor_dpi);
            Console.WriteLine("Camera sensor DPI is {0}", sensor_dpi);
            cam.GetPropertyValue(GvCameraProperties.CP_SENSOR_LENGTH, ref sensor_width);
            Console.WriteLine("Camera sensor width is {0}", sensor_width);
            cam.GetPropertyValue(GvCameraProperties.CP_LED_BRIGHTNESS_RED, ref brightness_red);
            cam.GetPropertyValue(GvCameraProperties.CP_LED_BRIGHTNESS_GREEN, ref brightness_green);
            cam.GetPropertyValue(GvCameraProperties.CP_LED_BRIGHTNESS_BLUE, ref brightness_blue);
            Console.WriteLine("Camera brightness is {0}(R), {1}(G), {2}(B)",
                brightness_red, brightness_green, brightness_blue);


            cam.SetPropertyValue(GvCameraProperties.CP_FRAME_HEIGHT, 200);
            cam.SetPropertyValue(GvCameraProperties.CP_CAPTURE_FREQUENCY, line_frequency);
            if (brightness_red == 0 || brightness_blue == 0 || brightness_green == 0) {
                cam.SetPropertyValue(GvCameraProperties.CP_LED_BRIGHTNESS_RED, 1200);
                cam.SetPropertyValue(GvCameraProperties.CP_LED_BRIGHTNESS_GREEN, 1200);
                cam.SetPropertyValue(GvCameraProperties.CP_LED_BRIGHTNESS_BLUE, 1200);
            }

            // 设置触发模式：相机自触发
            cam.SetPropertyValue(GvCameraProperties.CP_LINE_TRIGGER_MODE, (uint)Lsgv.LineTriggerMode.FREERUN);
            // 禁用启动/停止信号
            cam.SetPropertyValue(GvCameraProperties.CP_ENABLE_CAPTURE_SIGNAL, 0);

            Lsgv.FrameMemoryInfo memInfo = cam.GetFrameMemoryInfo();
            uint frame_width = 0;
            uint frame_height = 0;

            cam.GetPropertyValue(GvCameraProperties.CP_FRAME_WIDTH, ref frame_width);
            cam.GetPropertyValue(GvCameraProperties.CP_FRAME_HEIGHT, ref frame_height);

            Console.WriteLine("\n");
            Console.WriteLine("Image Geometry Size: {0} x {1}", frame_width, frame_height);
            Console.WriteLine("Image Buffer Size: {0}, Line Buffer Size: {1}", memInfo.buffer_size, memInfo.bytes_per_line);
            Console.WriteLine("\n");

            // 分配并设定用户缓存
            byte[][] bufferMem = {
                new byte[memInfo.buffer_size],
                new byte[memInfo.buffer_size],
                new byte[memInfo.buffer_size],
                new byte[memInfo.buffer_size],
                new byte[memInfo.buffer_size],
            };
            IntPtr[] addressArray = {
                System.Runtime.InteropServices.Marshal.UnsafeAddrOfPinnedArrayElement(bufferMem[0], 0),
                System.Runtime.InteropServices.Marshal.UnsafeAddrOfPinnedArrayElement(bufferMem[1], 0),
                System.Runtime.InteropServices.Marshal.UnsafeAddrOfPinnedArrayElement(bufferMem[2], 0),
                System.Runtime.InteropServices.Marshal.UnsafeAddrOfPinnedArrayElement(bufferMem[3], 0),
                System.Runtime.InteropServices.Marshal.UnsafeAddrOfPinnedArrayElement(bufferMem[4], 0),
            };


            // 确保使用用户缓存
            cam.RegisterUserFrameBuffers(addressArray, memInfo.buffer_size);

            // 注册图像完成事件
            cam.RegisterEventHandler(GvEventType.EVENT_FRAME_READY,
                new GvEventHandler(delegate (uint arg0, uint arg1)
                {
                    // Now, image data has been copied to the buffer user created
                    // The buffer index is arg0
                    // The buffer result is arg1

                    uint bufIndex = arg0;
                    uint bufResult = arg1;
                    ++frame_count;


                    if (bufIndex < 5)
                    {
                        double rate = cam.GetRealtimeLineFrequency();
                        Console.WriteLine("Frame {0} completed at buffer {1}, current rate: {2} FPS", 
                            frame_count, bufIndex, rate);

                        if ((bufResult & 0x01u) != 0) {
                            ++incomplete_count;
                            Console.WriteLine("[Attension] Frame {0} has line lost inside.", frame_count);
                        }
                        if ((bufResult & 0x01u) != 0) {
                            Console.WriteLine("[Attension] Frame {0} has line skip before.", frame_count);
                        }

                        // 异步完成其他操作，立即退出该函数
                        // TODO: 部署异步任务
                        // 
                    }

                }));

            // 注册丢行事件
            cam.RegisterEventHandler(GvEventType.EVENT_FRAME_LINES_LOST,
                new GvEventHandler(delegate (uint arg0, uint arg1) 
                {
                    uint ctLost = arg0;
                    line_lost_count += ctLost;

                }));

            Console.WriteLine("Press ANY key to start acquisition.");
            Console.WriteLine("And then, press ANY key again to STOP it.");
            Console.ReadKey();

            frame_count = 0;
            incomplete_count = 0;
            line_lost_count = 0;

            // 开始采集
            // 设定参数 0 为连续采集，其他值n为捕获n帧图像
            if (!cam.StartCapture(0)) {
                string err_msg = GvCamera.GetLastError();
                Console.WriteLine("Start failed: {0}", err_msg);

                GvCamera.ReleaseCameraInstance(cam);
                return;
            }

            Console.WriteLine("Press ANY key to STOP acquisition");
            Console.ReadKey();

            // 停止采集
            if (cam.StopCapture())
            {
                Console.WriteLine("Acquisition Stopped.");
                Console.WriteLine(" -- Frame totally count: {0}, incompleted number: {1}", frame_count, incomplete_count);
                Console.WriteLine(" -- Line totally LOST count: {0}", line_lost_count);
            }
            else
            {
                string err_msg = GvCamera.GetLastError();
                Console.WriteLine("Stop failed: {0}", err_msg);
            }

            Console.WriteLine("Press ANY key to exit ...");
            Console.ReadKey();

            GvCamera.ReleaseCameraInstance(cam);
        }
    }
}
