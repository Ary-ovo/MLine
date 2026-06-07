#include "CameraController.h"

#include "Resource.h"

#include <algorithm>
#include <utility>

namespace {

constexpr unsigned kUserFrameBufferCount = 4;
constexpr unsigned kDefaultFrameHeight = 500;

}  // namespace

CameraController::~CameraController() { Disconnect(); }

std::vector<CameraInfo> CameraController::Enumerate() {
  std::vector<CameraInfo> cameras;
  last_error_.clear();

  const int count = lsgvGetCamerasCount();
  if (count <= 0) {
    last_error_ = ReadSdkLastError();
    return cameras;
  }

  for (int index = 0; index < count; ++index) {
    const lsgv::GvCameraDescription* description =
        lsgvGetCameraDescription(index);
    if (description == nullptr) {
      continue;
    }

    std::wstring name = ToWide(description->vendor);
    if (!name.empty()) {
      name += L" ";
    }
    name += ToWide(description->model);

    const std::wstring serial = ToWide(description->serial_number);
    if (!serial.empty()) {
      name += L"  SN:";
      name += serial;
    }
    if (name.empty()) {
      name = L"Camera " + std::to_wstring(index + 1);
    }

    cameras.push_back({index, name});
    lsgvReleaseCameraDescription(description);
  }

  return cameras;
}

bool CameraController::Connect(int index, HWND notify_window) {
  Disconnect();

  notify_window_ = notify_window;
  camera_ = lsgvGetCameraInstance(index);
  if (camera_ == nullptr) {
    last_error_ = ReadSdkLastError();
    if (last_error_.empty()) {
      last_error_ = L"无法创建设备实例。";
    }
    return false;
  }

  camera_->RegisterEventHandler(lsgv::EVENT_FRAME_READY, OnFrameReady, this);
  camera_->RegisterEventHandler(lsgv::EVENT_CAPTURE_FINISHED,
                                OnCaptureFinished, this);

  return true;
}

void CameraController::Disconnect() {
  if (camera_ != nullptr) {
    if (is_capturing_) {
      camera_->StopCapture(true);
    }
    camera_->UnregisterEventHandler(lsgv::EVENT_FRAME_READY);
    camera_->UnregisterEventHandler(lsgv::EVENT_CAPTURE_FINISHED);
    camera_->UnregisterUserFrameBuffers();
    lsgvReleaseCameraInstance(camera_);
  }

  camera_ = nullptr;
  notify_window_ = nullptr;
  frame_buffers_.clear();
  frame_buffer_ptrs_.clear();
  frame_memory_ = {};
  frame_width_ = 0;
  frame_height_ = 0;
  pixel_format_ = lsgv::PIX_FORMAT_RGB24;
  last_buffer_index_ = 0;
  has_sdk_frame_ = false;
  is_capturing_ = false;
}

bool CameraController::StartCapture() {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }
  if (is_capturing_) {
    return true;
  }
  if (!PrepareCaptureBuffers()) {
    return false;
  }
  if (!camera_->StartCapture()) {
    last_error_ = ReadSdkLastError();
    return false;
  }

  is_capturing_ = true;
  return true;
}

bool CameraController::StopCapture(bool fetch_remaining) {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }
  if (!is_capturing_) {
    return true;
  }
  if (!camera_->StopCapture(fetch_remaining)) {
    last_error_ = ReadSdkLastError();
    return false;
  }

  is_capturing_ = false;
  return true;
}

bool CameraController::CaptureOneFrame() {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }
  if (is_capturing_) {
    last_error_ = L"当前正在连续采集，请先停止后再捕获单帧。";
    return false;
  }
  if (!PrepareCaptureBuffers()) {
    return false;
  }
  if (!camera_->StartCapture(1)) {
    last_error_ = ReadSdkLastError();
    return false;
  }

  is_capturing_ = true;
  return true;
}

bool CameraController::IsConnected() const { return camera_ != nullptr; }

bool CameraController::IsCapturing() const { return is_capturing_; }

bool CameraController::LoadConfigurationFile(const std::wstring& path) {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }
  if (!camera_->LoadConfigurationFile(ToAnsiPath(path).c_str())) {
    last_error_ = ReadSdkLastError();
    return false;
  }
  return true;
}

bool CameraController::SaveConfigurationFile(const std::wstring& path) {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }
  if (!camera_->SaveConfigurationFile(ToAnsiPath(path).c_str())) {
    last_error_ = ReadSdkLastError();
    return false;
  }
  return true;
}

bool CameraController::SaveLastImage(const std::wstring& path) {
  ImageSnapshot snapshot;
  {
    std::lock_guard<std::mutex> lock(image_mutex_);
    if (last_image_.dib_data.empty()) {
      last_error_ = L"当前没有可保存的图像。";
      return false;
    }
    snapshot = last_image_;
  }

  return SaveSnapshotAsBmp(snapshot, path);
}

bool CameraController::LoadBitmapForView(const std::wstring& path) {
  HBITMAP bitmap = reinterpret_cast<HBITMAP>(LoadImageW(
      nullptr, path.c_str(), IMAGE_BITMAP, 0, 0,
      LR_LOADFROMFILE | LR_CREATEDIBSECTION));
  if (bitmap == nullptr) {
    last_error_ = L"只能加载 Windows BMP 图片，或文件无法打开。";
    return false;
  }

  BITMAP bitmap_data = {};
  if (GetObjectW(bitmap, sizeof(bitmap_data), &bitmap_data) == 0 ||
      bitmap_data.bmWidth <= 0 || bitmap_data.bmHeight <= 0) {
    DeleteObject(bitmap);
    last_error_ = L"图片格式无效。";
    return false;
  }

  ImageSnapshot snapshot;
  snapshot.width = bitmap_data.bmWidth;
  snapshot.height = bitmap_data.bmHeight;
  snapshot.stride = (snapshot.width * 3 + 3) & ~0x03;
  snapshot.dib_data.resize(static_cast<size_t>(snapshot.stride) *
                           snapshot.height);
  ZeroMemory(&snapshot.bitmap_info, sizeof(snapshot.bitmap_info));
  snapshot.bitmap_info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  snapshot.bitmap_info.bmiHeader.biWidth = snapshot.width;
  snapshot.bitmap_info.bmiHeader.biHeight = -snapshot.height;
  snapshot.bitmap_info.bmiHeader.biPlanes = 1;
  snapshot.bitmap_info.bmiHeader.biBitCount = 24;
  snapshot.bitmap_info.bmiHeader.biCompression = BI_RGB;

  HDC dc = GetDC(nullptr);
  const int lines = GetDIBits(dc, bitmap, 0, snapshot.height,
                              snapshot.dib_data.data(),
                              &snapshot.bitmap_info, DIB_RGB_COLORS);
  ReleaseDC(nullptr, dc);
  DeleteObject(bitmap);

  if (lines == 0) {
    last_error_ = L"无法读取图片像素数据。";
    return false;
  }

  {
    std::lock_guard<std::mutex> lock(image_mutex_);
    last_image_ = std::move(snapshot);
  }
  has_sdk_frame_ = false;
  return true;
}

bool CameraController::DrawLastImage(HDC dc, const RECT& bounds) {
  ImageSnapshot snapshot;
  {
    std::lock_guard<std::mutex> lock(image_mutex_);
    if (last_image_.dib_data.empty()) {
      return false;
    }
    snapshot = last_image_;
  }

  const int view_width = bounds.right - bounds.left;
  const int view_height = bounds.bottom - bounds.top;
  if (view_width <= 0 || view_height <= 0) {
    return true;
  }

  const double scale_x = static_cast<double>(view_width) / snapshot.width;
  const double scale_y = static_cast<double>(view_height) / snapshot.height;
  const double scale = (std::min)(scale_x, scale_y);
  const int target_width =
      (std::max)(1, static_cast<int>(snapshot.width * scale));
  const int target_height =
      (std::max)(1, static_cast<int>(snapshot.height * scale));
  const int target_x = bounds.left + (view_width - target_width) / 2;
  const int target_y = bounds.top + (view_height - target_height) / 2;

  SetStretchBltMode(dc, HALFTONE);
  StretchDIBits(dc, target_x, target_y, target_width, target_height, 0, 0,
                snapshot.width, snapshot.height, snapshot.dib_data.data(),
                &snapshot.bitmap_info, DIB_RGB_COLORS, SRCCOPY);
  return true;
}

bool CameraController::HasImage() const {
  std::lock_guard<std::mutex> lock(image_mutex_);
  return !last_image_.dib_data.empty();
}

bool CameraController::EnableBrightnessCorrection(bool enable) {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }

  lsgv::IBrightnessCorrection* correction =
      camera_->GetBrightnessCorrectionObject();
  if (correction == nullptr) {
    last_error_ = L"无法获取图像校正对象。";
    return false;
  }

  if (enable) {
    correction->Enable();
  } else {
    correction->Disable();
  }
  return true;
}

bool CameraController::IsBrightnessCorrectionEnabled() const {
  if (camera_ == nullptr) {
    return false;
  }
  lsgv::IBrightnessCorrection* correction =
      camera_->GetBrightnessCorrectionObject();
  return correction != nullptr && correction->IsEnabled();
}

bool CameraController::LoadBrightnessCorrection(const std::wstring& path) {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }
  lsgv::IBrightnessCorrection* correction =
      camera_->GetBrightnessCorrectionObject();
  if (correction == nullptr || !correction->Load(ToAnsiPath(path).c_str())) {
    last_error_ = ReadSdkLastError();
    return false;
  }
  return true;
}

bool CameraController::StoreBrightnessCorrection(const std::wstring& path) {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }
  lsgv::IBrightnessCorrection* correction =
      camera_->GetBrightnessCorrectionObject();
  if (correction == nullptr || !correction->Store(ToAnsiPath(path).c_str())) {
    last_error_ = ReadSdkLastError();
    return false;
  }
  return true;
}

bool CameraController::MakeDarkCorrection() {
  lsgv::FrameBuffer frame_buffer = {};
  if (!BuildFrameBuffer(&frame_buffer)) {
    return false;
  }
  lsgv::IBrightnessCorrection* correction =
      camera_->GetBrightnessCorrectionObject();
  if (correction == nullptr) {
    last_error_ = L"无法获取图像校正对象。";
    return false;
  }
  correction->Disable();
  if (!correction->MakeDarkCorrection(&frame_buffer)) {
    last_error_ = ReadSdkLastError();
    return false;
  }
  return true;
}

bool CameraController::MakeBrightCorrection() {
  lsgv::FrameBuffer frame_buffer = {};
  if (!BuildFrameBuffer(&frame_buffer)) {
    return false;
  }
  lsgv::IBrightnessCorrection* correction =
      camera_->GetBrightnessCorrectionObject();
  if (correction == nullptr) {
    last_error_ = L"无法获取图像校正对象。";
    return false;
  }
  correction->Disable();
  if (!correction->MakeBrightCorrection(&frame_buffer)) {
    last_error_ = ReadSdkLastError();
    return false;
  }
  return true;
}

bool CameraController::MakeHalftoneCorrection() {
  lsgv::FrameBuffer frame_buffer = {};
  if (!BuildFrameBuffer(&frame_buffer)) {
    return false;
  }
  lsgv::IBrightnessCorrection* correction =
      camera_->GetBrightnessCorrectionObject();
  if (correction == nullptr) {
    last_error_ = L"无法获取图像校正对象。";
    return false;
  }
  if (!correction->MakeHalftoneCorrection(&frame_buffer)) {
    last_error_ = ReadSdkLastError();
    return false;
  }
  return true;
}

bool CameraController::ClearBrightnessCorrection() {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }
  lsgv::IBrightnessCorrection* correction =
      camera_->GetBrightnessCorrectionObject();
  if (correction == nullptr) {
    last_error_ = L"无法获取图像校正对象。";
    return false;
  }
  correction->ClearData();
  return true;
}

bool CameraController::LoadOverlapConfiguration(const std::wstring& path) {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }
  lsgv::IOverlapsCorrection* overlap =
      camera_->GetOverlapsCorrectionObject();
  if (overlap == nullptr || !overlap->Load(ToAnsiPath(path).c_str())) {
    last_error_ = ReadSdkLastError();
    return false;
  }
  return true;
}

bool CameraController::StoreOverlapConfiguration(const std::wstring& path) {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }
  lsgv::IOverlapsCorrection* overlap =
      camera_->GetOverlapsCorrectionObject();
  if (overlap == nullptr || !overlap->Store(ToAnsiPath(path).c_str())) {
    last_error_ = ReadSdkLastError();
    return false;
  }
  return true;
}

bool CameraController::SetVerticalDpiFromSensor() {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }

  unsigned dpi = 0;
  if (!camera_->GetPropertyValue(lsgv::CP_SENSOR_DPI, &dpi) || dpi == 0) {
    last_error_ = ReadSdkLastError();
    return false;
  }

  lsgv::IOverlapsCorrection* overlap =
      camera_->GetOverlapsCorrectionObject();
  if (overlap == nullptr || !overlap->SetVerticalDPI(dpi)) {
    last_error_ = ReadSdkLastError();
    return false;
  }
  return true;
}

bool CameraController::ClearOverlapData() {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }
  lsgv::IOverlapsCorrection* overlap =
      camera_->GetOverlapsCorrectionObject();
  if (overlap == nullptr || !overlap->ClearData()) {
    last_error_ = ReadSdkLastError();
    return false;
  }
  return true;
}

std::wstring CameraController::DescribeTransferSettings() const {
  if (camera_ == nullptr) {
    return L"请先连接设备。";
  }

  unsigned width = 0;
  unsigned height = 0;
  unsigned pixel_format = 0;
  unsigned line_frequency = 0;
  unsigned sensor_dpi = 0;
  camera_->GetPropertyValue(lsgv::CP_FRAME_WIDTH, &width);
  camera_->GetPropertyValue(lsgv::CP_FRAME_HEIGHT, &height);
  camera_->GetPropertyValue(lsgv::CP_PIXEL_FORMAT, &pixel_format);
  camera_->GetPropertyValue(lsgv::CP_CAPTURE_FREQUENCY, &line_frequency);
  camera_->GetPropertyValue(lsgv::CP_SENSOR_DPI, &sensor_dpi);

  std::wstring text = L"当前传输/图像参数：\n\n";
  text += L"帧宽度: " + std::to_wstring(width) + L"\n";
  text += L"帧高度: " + std::to_wstring(height) + L"\n";
  text += L"像素格式: ";
  text += pixel_format == lsgv::PIX_FORMAT_MONO8 ? L"MONO8" : L"RGB24";
  text += L"\n采集频率: " + std::to_wstring(line_frequency) + L" Hz\n";
  text += L"传感器 DPI: " + std::to_wstring(sensor_dpi) + L"\n";
  text += L"实时行频: " +
          std::to_wstring(camera_->GetRealtimeLineFrequency()) + L" 行/秒";
  return text;
}

std::wstring CameraController::LastError() const {
  if (last_error_.empty()) {
    return L"操作失败。";
  }
  return last_error_;
}

void __stdcall CameraController::OnFrameReady(unsigned buffer_index,
                                              unsigned flags,
                                              void* user_data) {
  auto* controller = static_cast<CameraController*>(user_data);
  if (controller != nullptr) {
    controller->HandleFrameReady(buffer_index, flags);
  }
}

void __stdcall CameraController::OnCaptureFinished(unsigned success,
                                                   unsigned,
                                                   void* user_data) {
  auto* controller = static_cast<CameraController*>(user_data);
  if (controller == nullptr) {
    return;
  }

  controller->is_capturing_ = false;
  if (!success) {
    controller->last_error_ = controller->ReadSdkLastError();
  }
  if (controller->notify_window_ != nullptr) {
    PostMessageW(controller->notify_window_, WM_APP_CAPTURE_FINISHED, success,
                 0);
  }
}

void CameraController::HandleFrameReady(unsigned buffer_index, unsigned flags) {
  if (!CopyBufferToSnapshot(buffer_index)) {
    return;
  }

  last_buffer_index_ = buffer_index;
  has_sdk_frame_ = true;
  if (notify_window_ != nullptr) {
    PostMessageW(notify_window_, WM_APP_FRAME_READY, buffer_index, flags);
  }
}

bool CameraController::PrepareCaptureBuffers() {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }

  camera_->SetPropertyValue(lsgv::CP_FRAME_HEIGHT, kDefaultFrameHeight);
  camera_->SetPropertyValue(lsgv::CP_LINE_TRIGGER_MODE, lsgv::FREERUN);
  camera_->GetFrameMemoryInfo(&frame_memory_);
  camera_->GetPropertyValue(lsgv::CP_FRAME_WIDTH, &frame_width_);
  camera_->GetPropertyValue(lsgv::CP_FRAME_HEIGHT, &frame_height_);
  camera_->GetPropertyValue(lsgv::CP_PIXEL_FORMAT, &pixel_format_);

  if (frame_memory_.buffer_size == 0 || frame_width_ == 0 ||
      frame_height_ == 0) {
    last_error_ = L"相机返回的帧缓存信息无效。";
    return false;
  }

  frame_buffers_.assign(kUserFrameBufferCount, {});
  frame_buffer_ptrs_.assign(kUserFrameBufferCount, nullptr);
  for (unsigned i = 0; i < kUserFrameBufferCount; ++i) {
    frame_buffers_[i].resize(frame_memory_.buffer_size);
    frame_buffer_ptrs_[i] = frame_buffers_[i].data();
  }

  if (!camera_->RegisterUserFrameBuffers(frame_memory_.buffer_size,
                                         frame_buffer_ptrs_.data(),
                                         kUserFrameBufferCount)) {
    last_error_ = ReadSdkLastError();
    return false;
  }

  return true;
}

bool CameraController::BuildFrameBuffer(
    lsgv::FrameBuffer* frame_buffer) const {
  if (camera_ == nullptr) {
    last_error_ = L"请先连接设备。";
    return false;
  }
  if (!has_sdk_frame_ || last_buffer_index_ >= frame_buffers_.size()) {
    last_error_ = L"请先采集或捕获一帧图像。";
    return false;
  }
  if (is_capturing_) {
    last_error_ = L"请先停止采集，再执行校正或重叠操作。";
    return false;
  }

  frame_buffer->memory = frame_memory_;
  frame_buffer->data =
      const_cast<std::uint8_t*>(frame_buffers_[last_buffer_index_].data());
  frame_buffer->image_width = frame_width_;
  frame_buffer->image_height = frame_height_;
  frame_buffer->pixel_format = pixel_format_;
  return true;
}

bool CameraController::CopyBufferToSnapshot(unsigned buffer_index) {
  if (buffer_index >= frame_buffers_.size()) {
    return false;
  }

  ImageSnapshot snapshot;
  snapshot.width = static_cast<int>(frame_width_);
  snapshot.height = static_cast<int>(frame_height_);
  snapshot.stride = (snapshot.width * 3 + 3) & ~0x03;
  snapshot.dib_data.assign(static_cast<size_t>(snapshot.stride) *
                               snapshot.height,
                           0);
  ZeroMemory(&snapshot.bitmap_info, sizeof(snapshot.bitmap_info));
  snapshot.bitmap_info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  snapshot.bitmap_info.bmiHeader.biWidth = snapshot.width;
  snapshot.bitmap_info.bmiHeader.biHeight = -snapshot.height;
  snapshot.bitmap_info.bmiHeader.biPlanes = 1;
  snapshot.bitmap_info.bmiHeader.biBitCount = 24;
  snapshot.bitmap_info.bmiHeader.biCompression = BI_RGB;
  snapshot.bitmap_info.bmiHeader.biSizeImage =
      static_cast<DWORD>(snapshot.dib_data.size());

  const std::uint8_t* source = frame_buffers_[buffer_index].data();
  for (unsigned y = 0; y < frame_height_; ++y) {
    const std::uint8_t* source_line =
        source + static_cast<size_t>(frame_memory_.bytes_per_line) * y;
    std::uint8_t* target_line =
        snapshot.dib_data.data() + static_cast<size_t>(snapshot.stride) * y;

    if (frame_memory_.bytes_per_pixel == 1) {
      for (unsigned x = 0; x < frame_width_; ++x) {
        target_line[x * 3] = source_line[x];
        target_line[x * 3 + 1] = source_line[x];
        target_line[x * 3 + 2] = source_line[x];
      }
    } else {
      const unsigned bytes_to_copy = (std::min)(
          frame_memory_.bytes_per_line, static_cast<unsigned>(frame_width_ * 3));
      std::copy(source_line, source_line + bytes_to_copy, target_line);
    }
  }

  {
    std::lock_guard<std::mutex> lock(image_mutex_);
    last_image_ = std::move(snapshot);
  }
  return true;
}

bool CameraController::SaveSnapshotAsBmp(const ImageSnapshot& snapshot,
                                         const std::wstring& path) {
  HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    last_error_ = L"无法创建图像文件。";
    return false;
  }

  BITMAPFILEHEADER file_header = {};
  BITMAPINFOHEADER info_header = snapshot.bitmap_info.bmiHeader;
  info_header.biSizeImage = static_cast<DWORD>(snapshot.dib_data.size());
  file_header.bfType = 0x4D42;
  file_header.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
  file_header.bfSize = file_header.bfOffBits + info_header.biSizeImage;

  DWORD written = 0;
  const bool ok =
      WriteFile(file, &file_header, sizeof(file_header), &written, nullptr) &&
      WriteFile(file, &info_header, sizeof(info_header), &written, nullptr) &&
      WriteFile(file, snapshot.dib_data.data(),
                static_cast<DWORD>(snapshot.dib_data.size()), &written,
                nullptr);
  CloseHandle(file);

  if (!ok) {
    last_error_ = L"写入图像文件失败。";
    return false;
  }
  return true;
}

std::wstring CameraController::ReadSdkLastError() const {
  char error_buffer[lsgv::ERROR_BUFFER_SIZE] = {};
  lsgvGetLastError(error_buffer);
  return ToWide(error_buffer);
}

std::wstring CameraController::ToWide(const char* text) {
  if (text == nullptr || text[0] == '\0') {
    return L"";
  }

  int required = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
  UINT code_page = CP_UTF8;
  if (required <= 1) {
    code_page = CP_ACP;
    required = MultiByteToWideChar(code_page, 0, text, -1, nullptr, 0);
  }
  if (required <= 1) {
    return L"";
  }

  std::wstring value(static_cast<size_t>(required - 1), L'\0');
  MultiByteToWideChar(code_page, 0, text, -1, value.data(), required);
  return value;
}

std::string CameraController::ToAnsiPath(const std::wstring& path) {
  const int required = WideCharToMultiByte(CP_ACP, 0, path.c_str(), -1, nullptr,
                                           0, nullptr, nullptr);
  if (required <= 1) {
    return {};
  }

  std::string value(static_cast<size_t>(required - 1), '\0');
  WideCharToMultiByte(CP_ACP, 0, path.c_str(), -1, value.data(), required,
                      nullptr, nullptr);
  return value;
}
