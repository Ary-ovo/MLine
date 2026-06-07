#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <lsn_gv_camera.h>

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

struct CameraInfo {
  int index = -1;
  std::wstring display_name;
};

class CameraController {
 public:
  CameraController() = default;
  ~CameraController();

  std::vector<CameraInfo> Enumerate();

  bool Connect(int index, HWND notify_window);
  void Disconnect();

  bool StartCapture();
  bool StopCapture(bool fetch_remaining = true);
  bool CaptureOneFrame();
  bool IsConnected() const;
  bool IsCapturing() const;

  bool LoadConfigurationFile(const std::wstring& path);
  bool SaveConfigurationFile(const std::wstring& path);

  bool SaveLastImage(const std::wstring& path);
  bool LoadBitmapForView(const std::wstring& path);
  bool DrawLastImage(HDC dc, const RECT& bounds);
  bool HasImage() const;

  bool EnableBrightnessCorrection(bool enable);
  bool IsBrightnessCorrectionEnabled() const;
  bool LoadBrightnessCorrection(const std::wstring& path);
  bool StoreBrightnessCorrection(const std::wstring& path);
  bool MakeDarkCorrection();
  bool MakeBrightCorrection();
  bool MakeHalftoneCorrection();
  bool ClearBrightnessCorrection();

  bool LoadOverlapConfiguration(const std::wstring& path);
  bool StoreOverlapConfiguration(const std::wstring& path);
  bool SetVerticalDpiFromSensor();
  bool ClearOverlapData();

  std::wstring DescribeTransferSettings() const;
  std::wstring LastError() const;

 private:
  struct ImageSnapshot {
    std::vector<std::uint8_t> dib_data;
    BITMAPINFO bitmap_info = {};
    int width = 0;
    int height = 0;
    int stride = 0;
  };

  static void __stdcall OnFrameReady(unsigned buffer_index,
                                     unsigned flags,
                                     void* user_data);
  static void __stdcall OnCaptureFinished(unsigned success,
                                          unsigned unused,
                                          void* user_data);

  void HandleFrameReady(unsigned buffer_index, unsigned flags);
  bool PrepareCaptureBuffers();
  bool BuildFrameBuffer(lsgv::FrameBuffer* frame_buffer) const;
  bool CopyBufferToSnapshot(unsigned buffer_index);
  bool SaveSnapshotAsBmp(const ImageSnapshot& snapshot,
                         const std::wstring& path);
  std::wstring ReadSdkLastError() const;

  static std::wstring ToWide(const char* text);
  static std::string ToAnsiPath(const std::wstring& path);

  HWND notify_window_ = nullptr;
  lsgv::IGvCamera* camera_ = nullptr;
  mutable std::wstring last_error_;

  lsgv::FrameMemoryInfo frame_memory_ = {};
  unsigned frame_width_ = 0;
  unsigned frame_height_ = 0;
  unsigned pixel_format_ = lsgv::PIX_FORMAT_RGB24;

  std::vector<std::vector<std::uint8_t>> frame_buffers_;
  std::vector<void*> frame_buffer_ptrs_;
  unsigned last_buffer_index_ = 0;
  bool has_sdk_frame_ = false;
  bool is_capturing_ = false;

  mutable std::mutex image_mutex_;
  ImageSnapshot last_image_;
};
