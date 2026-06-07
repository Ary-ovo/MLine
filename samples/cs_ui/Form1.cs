using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Data;
using System.Drawing;
using System.Linq;
using System.Text;
using System.Windows.Forms;
using System.Runtime.InteropServices;
using Lsgv;



namespace FormsApp1
{
    public partial class Form1 : Form
    {
        [DllImport("kernel32.dll", EntryPoint = "CopyMemory", CharSet = CharSet.Ansi, SetLastError = false)]
        static private extern void CopyMemory(IntPtr dst, IntPtr src, int size);

        private GvCamera device; // 设备对象
        private bool isGrabbing = false; // 正在采集状态标记

        // 设备参数
        private FrameMemoryInfo imgMemInfo;
        private uint width = 0;
        private uint height = 0;

        // 本地图像数据缓存
        private System.Drawing.Imaging.PixelFormat imgFormat;
        private Bitmap bmpGray;
        private List<IntPtr> imgDatas; // 5 bitmap's buffers

        // UI状态
        private ulong frameCount = 0;
        private ulong brokenCount = 0;

        // 事件处理
        private GvEventHandler onImageReady; // 应用程序线程（异步处理图像线程）
        private GvEventHandler lsnlib_callbackImageReady; // 库图像回调（SDK内线程）

        public Form1()
        {
            InitializeComponent();

            imgDatas = new List<IntPtr>();

            bmpGray = new Bitmap(2, 2, System.Drawing.Imaging.PixelFormat.Format8bppIndexed);
            System.Drawing.Imaging.ColorPalette grayPalette = bmpGray.Palette;
            Color[] entries = grayPalette.Entries;
            for (int i = 0; i < 256; ++i)
            {
                Color b = new Color();
                b = Color.FromArgb((byte)i, (byte)i, (byte)i);
                entries[i] = b;
            }
            bmpGray.Palette = grayPalette;

            bool res = initializeDevice();

            string title = this.Text;
            title += res ? " - 相机已加载" : " - 未加载";
            this.Text = title;

            if (!res) {
                if (device != null)
                    device.StopCapture();
            }
        }

        ~Form1()
        {
            if (device != null && device.IsWorking())
                device.StopCapture();

            for (int i = 0; i < imgDatas.Count; ++i)
            {
                if (imgDatas[i] != (IntPtr)0)
                {
                    Marshal.FreeHGlobal(imgDatas[i]);
                    imgDatas[i] = (IntPtr)0;
                }
            }
        }

        private bool initializeDevice()
        {
            // 枚举Ares Gev相机，并获得基本信息
            int iCamCount = GvCamera.GetCamerasCount();
            const int specificCamMacID = 0xC0;
            int theCamIndex = -1;

            if (iCamCount != 0) {
                // 找到硬件ID为C0的相机
                for (int i = 0; i < iCamCount; ++i) {
                    GvCameraDescription info = GvCamera.GetCameraDescription(i);
                    if (info != null && 
                        info.mac_index == specificCamMacID) 
                    {
                        theCamIndex = i;
                        break;
                    }
                }
            }
            
            if (theCamIndex == -1) {
                MessageBox.Show("Device NOT detected!");
                return false;
            }

            // 打开（连接）设备
            device = GvCamera.GetCameraInstance(theCamIndex);
            if (device == null) {
                MessageBox.Show("Device can NOT opened!");
                return false;
            }

            // 开始初始化相机
            bool b = true;

            // 加载配置（校准）文件
            //b = b && device.calibration_object().load(filePathName);

            // 使能校准
            //device.calibration_object().enable();

            // 获取图像宽度度
            b = b && device.GetPropertyValue(GvCameraProperties.CP_FRAME_WIDTH, ref width);

            // 自定义图像高度为1000行（仅方便显示）
            b = b && device.SetPropertyValue(GvCameraProperties.CP_FRAME_HEIGHT, 1000);

            // 获取图像高度，为1000
            b = b && device.GetPropertyValue(GvCameraProperties.CP_FRAME_HEIGHT, ref height);

            // 获取图像格式信息（应该在改变图像高度后重新获取），图像数据（帧）的字节数
            imgMemInfo = device.GetFrameMemoryInfo();

#if true
            if (b)
            {
                // 设定为自触发
                device.SetPropertyValue(GvCameraProperties.CP_LINE_TRIGGER_MODE, (uint)LineTriggerMode.FREERUN);
            }
#else
            if (b)
            {
                // 设定为编码器触发
                device.SetPropertyValue(GvCameraProperties.CP_LINE_TRIGGER_MODE, (uint)LineTriggerMode.ENCODER);

                // 设定脉冲模式
                device.SetPropertyValue(GvCameraProperties.CP_CAPTURE_SIGNAL_MODE, (uint)SignalMode.SIG_MODE_PULSE);

                // 设定上升/下降沿
                device.SetPropertyValue(GvCameraProperties.CP_CAPTURE_SIGNAL_POLARITY, (uint)SignalPolarity.SIG_POLARITY_NEGATIVE);
            }
#endif

            if (b) {
                if (imgMemInfo.bytes_per_pixel == 1) 
                    imgFormat = System.Drawing.Imaging.PixelFormat.Format8bppIndexed;
                else if (imgMemInfo.bytes_per_pixel == 3) 
                    imgFormat = System.Drawing.Imaging.PixelFormat.Format24bppRgb;
                else
                    b = false;
            }

            if (b) {
                // 分配用户缓存，行大小4字节对齐
                for (int i=0; i<5; ++i)
                {
                    IntPtr ptr = Marshal.AllocHGlobal((int)imgMemInfo.buffer_size);
                    imgDatas.Add(ptr);
                }

                // 设置使用用户缓存（每行首尾不连续，应逐行复制到内存）
                IntPtr[] addrs = imgDatas.ToArray();
                device.RegisterUserFrameBuffers(addrs, imgMemInfo.buffer_size);
            }
            else
            {
                return false;
            }

            // 实例化图像回调函数
            lsnlib_callbackImageReady = new GvEventHandler(
                delegate (uint arg0, uint arg1)
                {
                    if (arg0 >= 5)
                        return;

                    // 将设备原始 RGB 像素的 RB 通道翻转
                    if (imgMemInfo.bytes_per_pixel == 3) 
                    {
                        int index = Convert.ToInt32(arg0);
                        IntPtr ptr = imgDatas[index];

                        unsafe
                        {
                            byte* pData = (byte*)ptr.ToPointer();
                            for (int i = 0; i < height; ++i)
                            {
                                byte* p = pData;
                                for (int j = 0; j < width; ++j, p += 3)
                                {
                                    byte val = p[0];
                                    p[0] = p[2];
                                    p[2] = val;
                                }
                                pData += imgMemInfo.bytes_per_line;
                            }
                        }
                    }

                    // 将事件转发至 onImageReady 函数，使操作异步执行
                    BeginInvoke(onImageReady, arg0, arg1);
                });

            // 注册图像回调函数
            device.RegisterEventHandler(GvEventType.EVENT_FRAME_READY,
                lsnlib_callbackImageReady);

            // 图像实际处理函数
            onImageReady = new GvEventHandler(delegate (uint arg0, uint arg1)
            {

                #region 需要中间停一下，清除多余缓存的情况
#if false
                // 立即结束由脉冲信号产生的图像采集动作
                device.stop_acquistion();

                if (!isGrabbing)
                    return;

                // 立即开始下一次采集
                device.start_acquistion(1);
#endif
                #endregion

                // 接下来处理图像 ...

                int index = Convert.ToInt32(arg0);
                Bitmap bitmap = new Bitmap((int)width, (int)height, (int)imgMemInfo.bytes_per_line,
                    imgFormat, imgDatas[index]);
                if (imgFormat == System.Drawing.Imaging.PixelFormat.Format8bppIndexed)
                    bitmap.Palette = bmpGray.Palette;

                lblIndex.Text = index.ToString();

                ++frameCount;
                lblFrameCount.Text = frameCount.ToString();

                if (frameCount <= 20)
                {
                    string filepath = @"D:\image_";
                    filepath += frameCount.ToString() + ".bmp";

                    // 如果需要，保存图片到磁盘
                    // bitmap.Save(filepath);
                }

                if (arg1 != 0)
                {
                    ++brokenCount;
                    lblBrokenCount.Text = brokenCount.ToString();
                }

                switch (index)
                {
                    case 0:
                        radioButton1.Checked = true;
                        pictureBox1.Image = bitmap;
                        break;
                    case 1:
                        radioButton2.Checked = true;
                        pictureBox2.Image = bitmap;
                        break;
                    case 2:
                        radioButton3.Checked = true;
                        pictureBox3.Image = bitmap;
                        break;
                    case 3:
                        radioButton4.Checked = true;
                        pictureBox4.Image = bitmap;
                        break;
                    case 4:
                        radioButton5.Checked = true;
                        pictureBox5.Image = bitmap;
                        break;
                }

            });


            return true;
        }

        private void btnStart_Click(object sender, EventArgs e)
        {
            if (device != null)
            {
                if (isGrabbing)
                    return;

                lblIndex.Text = "0";
                lblFrameCount.Text = "0";
                lblBrokenCount.Text = "0";

                frameCount = 0;
                brokenCount = 0;

#if true
                // 开始采集，参数=0(连续采集，不限数量)
                if (device.StartCapture(0))
                    isGrabbing = true;
#else
                // 开始采集，参数=1(只采集一张图像)
                if (device.start_acquistion(1))
                    isGrabbing = true;
#endif
            }
        }

        private void btnStop_Click(object sender, EventArgs e)
        {
            if (device != null)
            {
                device.StopCapture();
                isGrabbing = false;
            }
        }

        private void btnLoadBrightnessCorrection_Click(object sender, EventArgs e)
        {
            if (device != null && !device.IsWorking())
            {
                OpenFileDialog dlg = new OpenFileDialog();

                dlg.Filter = "CIS Brightness Correction File|*.calib";
                dlg.Title = "Open The File";

                DialogResult res = dlg.ShowDialog();

                if (res == DialogResult.OK)
                {
                    BrightnessCorrection brtCorrect = device.GetBrightnessCorrectionObject();
                    string filepath = dlg.FileName;

                    brtCorrect.ClearData();
                    if (brtCorrect.Load(filepath))
                        MessageBox.Show("Load brightness correction file DONE.", "Message", MessageBoxButtons.OK);
                    else
                    {
                        string errText = GvCamera.GetLastError();
                        MessageBox.Show("Failed to Load File! Error:\n" + errText,
                            "Error", MessageBoxButtons.OK);
                    }
                }
            }
        }

        private void chkEnableBrightnessCorrection_CheckedChanged(object sender, EventArgs e)
        {
            if (device != null && !device.IsWorking())
            {
                if (chkEnableBrightnessCorrection.Checked)
                {
                    device.GetBrightnessCorrectionObject().Enable();
                }
                else
                {
                    device.GetBrightnessCorrectionObject().Disable();
                }
            }
        }
    }
}
