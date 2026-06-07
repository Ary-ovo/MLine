#include "MainWindow.h"

#include "Resource.h"

#include <CommCtrl.h>
#include <commdlg.h>

#include <algorithm>
#include <cwchar>

namespace {

constexpr int kToolbarHeight = 36;
constexpr int kToolbarTopPadding = 5;
constexpr int kToolbarControlHeight = 24;
constexpr COLORREF kToolbarBackground = RGB(240, 240, 240);
constexpr COLORREF kImageBackground = RGB(166, 166, 166);
constexpr COLORREF kLineDark = RGB(72, 72, 72);

void SetWindowFont(HWND hwnd, HFONT font) {
  SendMessage(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}

HWND MakeButton(HWND parent,
                int id,
                const wchar_t* text,
                int x,
                int y,
                int width,
                HFONT font) {
  HWND button = CreateWindowExW(
      0, WC_BUTTONW, text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, x, y, width,
      kToolbarControlHeight, parent,
      reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
      GetModuleHandleW(nullptr), nullptr);
  SetWindowFont(button, font);
  return button;
}

HWND MakeCheckBox(HWND parent,
                  int id,
                  const wchar_t* text,
                  int x,
                  int y,
                  int width,
                  HFONT font) {
  HWND checkbox = CreateWindowExW(
      0, WC_BUTTONW, text, WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, x, y + 2,
      width, kToolbarControlHeight, parent,
      reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
      GetModuleHandleW(nullptr), nullptr);
  SetWindowFont(checkbox, font);
  return checkbox;
}

void DrawSeparator(HDC dc, int x, int top, int bottom) {
  HPEN light_pen = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
  HPEN shadow_pen = CreatePen(PS_SOLID, 1, RGB(180, 180, 180));
  HGDIOBJ old_pen = SelectObject(dc, shadow_pen);
  MoveToEx(dc, x, top, nullptr);
  LineTo(dc, x, bottom);
  SelectObject(dc, light_pen);
  MoveToEx(dc, x + 1, top, nullptr);
  LineTo(dc, x + 1, bottom);
  SelectObject(dc, old_pen);
  DeleteObject(light_pen);
  DeleteObject(shadow_pen);
}

void EnableMenuItemById(HMENU menu, int command_id, bool enabled) {
  EnableMenuItem(menu, command_id,
                 MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED));
}

void CheckMenuItemById(HMENU menu, int command_id, bool checked) {
  CheckMenuItem(menu, command_id,
                MF_BYCOMMAND | (checked ? MF_CHECKED : MF_UNCHECKED));
}

std::wstring GetExecutableDirectory() {
  wchar_t path[MAX_PATH] = {};
  GetModuleFileNameW(nullptr, path, MAX_PATH);
  wchar_t* last_slash = std::wcsrchr(path, L'\\');
  if (last_slash != nullptr) {
    *last_slash = L'\0';
  }
  return path;
}

}  // namespace

bool MainWindow::Create(HINSTANCE instance, int show_command) {
  instance_ = instance;

  WNDCLASSEXW window_class = {};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = MainWindow::WindowProc;
  window_class.hInstance = instance_;
  window_class.hCursor = LoadCursor(nullptr, IDC_ARROW);
  window_class.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
  window_class.hIconSm = LoadIcon(nullptr, IDI_APPLICATION);
  window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
  window_class.lpszClassName = L"MLinesCisViewerWindow";
  if (!RegisterClassExW(&window_class)) {
    return false;
  }

  WNDCLASSEXW toolbar_class = {};
  toolbar_class.cbSize = sizeof(toolbar_class);
  toolbar_class.lpfnWndProc = MainWindow::ToolbarProc;
  toolbar_class.hInstance = instance_;
  toolbar_class.hCursor = LoadCursor(nullptr, IDC_ARROW);
  toolbar_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
  toolbar_class.lpszClassName = L"MLinesToolbarHost";
  RegisterClassExW(&toolbar_class);

  WNDCLASSEXW image_class = {};
  image_class.cbSize = sizeof(image_class);
  image_class.lpfnWndProc = MainWindow::ImageViewProc;
  image_class.hInstance = instance_;
  image_class.hCursor = LoadCursor(nullptr, IDC_CROSS);
  image_class.hbrBackground = nullptr;
  image_class.lpszClassName = L"MLinesImageView";
  RegisterClassExW(&image_class);

  hwnd_ = CreateWindowExW(0, window_class.lpszClassName, L"MLines CIS Viewer",
                          WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                          1280, 760, nullptr, nullptr, instance_, this);

  if (hwnd_ == nullptr) {
    return false;
  }

  ShowWindow(hwnd_, show_command);
  UpdateWindow(hwnd_);
  return true;
}

LRESULT CALLBACK MainWindow::WindowProc(HWND hwnd,
                                        UINT message,
                                        WPARAM w_param,
                                        LPARAM l_param) {
  MainWindow* self = nullptr;

  if (message == WM_NCCREATE) {
    auto* create_struct = reinterpret_cast<CREATESTRUCTW*>(l_param);
    self = static_cast<MainWindow*>(create_struct->lpCreateParams);
    self->hwnd_ = hwnd;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<MainWindow*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }

  if (self != nullptr) {
    return self->HandleMessage(message, w_param, l_param);
  }

  return DefWindowProcW(hwnd, message, w_param, l_param);
}

LRESULT CALLBACK MainWindow::ToolbarProc(HWND hwnd,
                                         UINT message,
                                         WPARAM w_param,
                                         LPARAM l_param) {
  switch (message) {
    case WM_ERASEBKGND:
      return 1;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
      HDC dc = reinterpret_cast<HDC>(w_param);
      SetBkMode(dc, TRANSPARENT);
      return reinterpret_cast<LRESULT>(GetStockObject(HOLLOW_BRUSH));
    }
    case WM_PAINT: {
      PAINTSTRUCT paint = {};
      HDC dc = BeginPaint(hwnd, &paint);
      RECT rect = {};
      GetClientRect(hwnd, &rect);

      HBRUSH brush = CreateSolidBrush(kToolbarBackground);
      FillRect(dc, &rect, brush);
      DeleteObject(brush);

      HPEN top_pen = CreatePen(PS_SOLID, 1, RGB(250, 250, 250));
      HPEN bottom_pen = CreatePen(PS_SOLID, 1, RGB(150, 150, 150));
      HGDIOBJ old_pen = SelectObject(dc, top_pen);
      MoveToEx(dc, 0, 0, nullptr);
      LineTo(dc, rect.right, 0);
      SelectObject(dc, bottom_pen);
      MoveToEx(dc, 0, rect.bottom - 1, nullptr);
      LineTo(dc, rect.right, rect.bottom - 1);
      SelectObject(dc, old_pen);
      DeleteObject(top_pen);
      DeleteObject(bottom_pen);

      DrawSeparator(dc, 263, 5, rect.bottom - 6);
      DrawSeparator(dc, 363, 5, rect.bottom - 6);
      DrawSeparator(dc, 593, 5, rect.bottom - 6);
      DrawSeparator(dc, 850, 5, rect.bottom - 6);

      EndPaint(hwnd, &paint);
      return 0;
    }
    default:
      return DefWindowProcW(hwnd, message, w_param, l_param);
  }
}

LRESULT CALLBACK MainWindow::ImageViewProc(HWND hwnd,
                                           UINT message,
                                           WPARAM w_param,
                                           LPARAM l_param) {
  MainWindow* self = nullptr;
  if (message == WM_NCCREATE) {
    auto* create_struct = reinterpret_cast<CREATESTRUCTW*>(l_param);
    self = static_cast<MainWindow*>(create_struct->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<MainWindow*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }

  if (self != nullptr) {
    return self->HandleImageViewMessage(hwnd, message, w_param, l_param);
  }

  return DefWindowProcW(hwnd, message, w_param, l_param);
}

LRESULT MainWindow::HandleMessage(UINT message,
                                  WPARAM w_param,
                                  LPARAM l_param) {
  switch (message) {
    case WM_CREATE:
      ui_font_ = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
      CreateMenuBar();
      CreateChildren();
      RefreshDevices();
      UpdateCommandState();
      return 0;
    case WM_SIZE:
      LayoutChildren();
      return 0;
    case WM_COMMAND:
      HandleCommand(LOWORD(w_param));
      return 0;
    case WM_APP_FRAME_READY:
      InvalidateRect(image_view_, nullptr, FALSE);
      if (auto_save_enabled_) {
        SaveAutoImage();
      }
      return 0;
    case WM_APP_CAPTURE_FINISHED:
      UpdateCommandState();
      if (w_param == 0) {
        ShowLastCameraError();
      }
      return 0;
    case WM_DESTROY:
      camera_controller_.Disconnect();
      PostQuitMessage(0);
      return 0;
    default:
      return DefWindowProcW(hwnd_, message, w_param, l_param);
  }
}

LRESULT MainWindow::HandleImageViewMessage(HWND hwnd,
                                           UINT message,
                                           WPARAM w_param,
                                           LPARAM l_param) {
  switch (message) {
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT paint = {};
      HDC dc = BeginPaint(hwnd, &paint);
      RECT rect = {};
      GetClientRect(hwnd, &rect);

      HBRUSH background = CreateSolidBrush(kImageBackground);
      FillRect(dc, &rect, background);
      DeleteObject(background);

      camera_controller_.DrawLastImage(dc, rect);

      HPEN border_pen = CreatePen(PS_SOLID, 1, kLineDark);
      HGDIOBJ old_pen = SelectObject(dc, border_pen);
      Rectangle(dc, rect.left, rect.top, rect.right, rect.bottom);
      SelectObject(dc, old_pen);
      DeleteObject(border_pen);

      EndPaint(hwnd, &paint);
      return 0;
    }
    default:
      return DefWindowProcW(hwnd, message, w_param, l_param);
  }
}

void MainWindow::CreateMenuBar() {
  menu_bar_ = CreateMenu();
  file_menu_ = CreatePopupMenu();
  device_menu_ = CreatePopupMenu();
  image_menu_ = CreatePopupMenu();
  overlap_menu_ = CreatePopupMenu();
  other_menu_ = CreatePopupMenu();

  AppendMenuW(file_menu_, MF_STRING, ID_FILE_OPEN_CONFIG, L"打开配置文件");
  AppendMenuW(file_menu_, MF_STRING, ID_FILE_SAVE_CONFIG, L"保存配置文件");
  AppendMenuW(file_menu_, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(file_menu_, MF_STRING, ID_FILE_SAVE_IMAGE, L"保存图像");
  AppendMenuW(file_menu_, MF_STRING, ID_FILE_AUTO_SAVE, L"自动保存设定");
  AppendMenuW(file_menu_, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(file_menu_, MF_STRING, ID_FILE_EXIT, L"退出程序");

  AppendMenuW(device_menu_, MF_STRING, ID_DEVICE_TRANSFER_SETTINGS,
              L"传输设置");
  AppendMenuW(device_menu_, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(device_menu_, MF_STRING, ID_DEVICE_CONNECT, L"连接");
  AppendMenuW(device_menu_, MF_STRING, ID_DEVICE_DISCONNECT, L"断开");
  AppendMenuW(device_menu_, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(device_menu_, MF_STRING, ID_DEVICE_START_CAPTURE, L"采集");
  AppendMenuW(device_menu_, MF_STRING, ID_DEVICE_STOP_CAPTURE, L"停止");
  AppendMenuW(device_menu_, MF_STRING, ID_DEVICE_SNAPSHOT, L"捕获");

  AppendMenuW(image_menu_, MF_STRING, ID_IMAGE_APPLY_CORRECTION, L"应用校正");
  AppendMenuW(image_menu_, MF_STRING, ID_IMAGE_LOAD_CORRECTION,
              L"从校正文件加载");
  AppendMenuW(image_menu_, MF_STRING, ID_IMAGE_STORE_CORRECTION,
              L"存储为校正文件");
  AppendMenuW(image_menu_, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(image_menu_, MF_STRING, ID_IMAGE_DARK_CORRECTION, L"暗场校正");
  AppendMenuW(image_menu_, MF_STRING, ID_IMAGE_BRIGHT_CORRECTION, L"亮场校正");
  AppendMenuW(image_menu_, MF_STRING, ID_IMAGE_HALFTONE_CORRECTION,
              L"灰度均衡校正");
  AppendMenuW(image_menu_, MF_STRING, ID_IMAGE_CLEAR_CORRECTION,
              L"清除校正数据");

  AppendMenuW(overlap_menu_, MF_STRING, ID_OVERLAP_LOAD_CONFIG,
              L"加载重叠配置");
  AppendMenuW(overlap_menu_, MF_STRING, ID_OVERLAP_STORE_CONFIG,
              L"存储重叠配置");
  AppendMenuW(overlap_menu_, MF_STRING, ID_OVERLAP_EDIT, L"重叠编辑");
  AppendMenuW(overlap_menu_, MF_STRING, ID_OVERLAP_SET_VERTICAL_DPI,
              L"设定竖向DPI");
  AppendMenuW(overlap_menu_, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(overlap_menu_, MF_STRING, ID_OVERLAP_CLEAR_DATA,
              L"清除重叠数据");

  HMENU picture_menu = CreatePopupMenu();
  HMENU language_menu = CreatePopupMenu();
  AppendMenuW(picture_menu, MF_STRING, ID_OTHER_OPEN_PICTURE, L"打开 ...");
  AppendMenuW(picture_menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(picture_menu, MF_STRING, ID_OTHER_IMAGE_VIEW, L"图片视图");
  AppendMenuW(language_menu, MF_STRING, ID_OTHER_LANGUAGE_CHINESE, L"简体中文");
  AppendMenuW(language_menu, MF_STRING, ID_OTHER_LANGUAGE_ENGLISH, L"English");
  AppendMenuW(other_menu_, MF_POPUP, reinterpret_cast<UINT_PTR>(picture_menu),
              L"图片");
  AppendMenuW(other_menu_, MF_POPUP, reinterpret_cast<UINT_PTR>(language_menu),
              L"显示语言");

  AppendMenuW(menu_bar_, MF_POPUP, reinterpret_cast<UINT_PTR>(file_menu_),
              L"文件操作");
  AppendMenuW(menu_bar_, MF_POPUP, reinterpret_cast<UINT_PTR>(device_menu_),
              L"设备控制");
  AppendMenuW(menu_bar_, MF_POPUP, reinterpret_cast<UINT_PTR>(image_menu_),
              L"图像校正");
  AppendMenuW(menu_bar_, MF_POPUP, reinterpret_cast<UINT_PTR>(overlap_menu_),
              L"重叠纠正");
  AppendMenuW(menu_bar_, MF_POPUP, reinterpret_cast<UINT_PTR>(other_menu_),
              L"其他");

  SetMenu(hwnd_, menu_bar_);
}

void MainWindow::CreateChildren() {
  toolbar_ = CreateWindowExW(0, L"MLinesToolbarHost", nullptr,
                             WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0,
                             100, kToolbarHeight, hwnd_, nullptr, instance_,
                             nullptr);

  HWND label = CreateWindowExW(0, WC_STATICW, L"相机设备:",
                               WS_CHILD | WS_VISIBLE, 4,
                               kToolbarTopPadding + 4, 58, 18, toolbar_,
                               nullptr, instance_, nullptr);
  SetWindowFont(label, ui_font_);

  camera_combo_ = CreateWindowExW(
      0, WC_COMBOBOXW, nullptr,
      WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, 62,
      kToolbarTopPadding, 196, 200, toolbar_,
      reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_CAMERA_COMBO)),
      instance_, nullptr);
  SetWindowFont(camera_combo_, ui_font_);

  MakeButton(toolbar_, ID_DEVICE_REFRESH, L"刷新", 268, kToolbarTopPadding, 44,
             ui_font_);
  MakeButton(toolbar_, ID_TOOL_TILE_VIEW, L"叠", 316, kToolbarTopPadding, 32,
             ui_font_);
  MakeButton(toolbar_, ID_TOOL_GRID_VIEW, L"格", 352, kToolbarTopPadding, 32,
             ui_font_);
  MakeButton(toolbar_, ID_DEVICE_CONNECT, L"连接", 372, kToolbarTopPadding, 64,
             ui_font_);
  MakeButton(toolbar_, ID_DEVICE_START_CAPTURE, L"采集", 448,
             kToolbarTopPadding, 64, ui_font_);
  MakeButton(toolbar_, ID_DEVICE_SNAPSHOT, L"拍摄", 520, kToolbarTopPadding,
             64, ui_font_);
  MakeButton(toolbar_, ID_FILE_SAVE_IMAGE, L"保存图像", 602,
             kToolbarTopPadding, 88, ui_font_);

  HWND auto_save_label = CreateWindowExW(
      0, WC_STATICW, L"自动保存设定", WS_CHILD | WS_VISIBLE, 698,
      kToolbarTopPadding + 4, 88, 18, toolbar_, nullptr, instance_, nullptr);
  SetWindowFont(auto_save_label, ui_font_);

  auto_save_check_box_ =
      MakeCheckBox(toolbar_, ID_TOOL_AUTO_SAVE, L"自动存图", 782,
                   kToolbarTopPadding, 78, ui_font_);
  MakeButton(toolbar_, ID_OTHER_IMAGE_VIEW, L"图片视图", 862,
             kToolbarTopPadding, 84, ui_font_);

  image_view_ = CreateWindowExW(
      0, L"MLinesImageView", nullptr,
      WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, kToolbarHeight, 100, 100,
      hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_IMAGE_VIEW)),
      instance_, this);
}

void MainWindow::LayoutChildren() {
  RECT rect = {};
  GetClientRect(hwnd_, &rect);

  MoveWindow(toolbar_, 0, 0, rect.right - rect.left, kToolbarHeight, TRUE);
  MoveWindow(image_view_, 0, kToolbarHeight, rect.right - rect.left,
             rect.bottom - rect.top - kToolbarHeight, TRUE);
}

void MainWindow::RefreshDevices() {
  cameras_ = camera_controller_.Enumerate();
  SendMessageW(camera_combo_, CB_RESETCONTENT, 0, 0);

  if (cameras_.empty()) {
    SendMessageW(camera_combo_, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"⚠ 未检测到设备"));
    SendMessageW(camera_combo_, CB_SETCURSEL, 0, 0);
    UpdateCommandState();
    return;
  }

  for (const CameraInfo& camera : cameras_) {
    SendMessageW(camera_combo_, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(camera.display_name.c_str()));
  }
  SendMessageW(camera_combo_, CB_SETCURSEL, 0, 0);
  UpdateCommandState();
}

void MainWindow::UpdateCommandState() {
  const bool has_device = !cameras_.empty();
  const bool connected = camera_controller_.IsConnected();
  const bool capturing = camera_controller_.IsCapturing();
  const bool has_image = camera_controller_.HasImage();

  EnableMenuItemById(device_menu_, ID_DEVICE_CONNECT,
                     has_device && !connected);
  EnableMenuItemById(device_menu_, ID_DEVICE_DISCONNECT, connected);
  EnableMenuItemById(device_menu_, ID_DEVICE_START_CAPTURE,
                     connected && !capturing);
  EnableMenuItemById(device_menu_, ID_DEVICE_STOP_CAPTURE, connected && capturing);
  EnableMenuItemById(device_menu_, ID_DEVICE_SNAPSHOT, connected && !capturing);
  EnableMenuItemById(file_menu_, ID_FILE_OPEN_CONFIG, connected);
  EnableMenuItemById(file_menu_, ID_FILE_SAVE_CONFIG, connected);
  EnableMenuItemById(file_menu_, ID_FILE_SAVE_IMAGE, has_image);
  EnableMenuItemById(image_menu_, ID_IMAGE_APPLY_CORRECTION, connected);
  EnableMenuItemById(image_menu_, ID_IMAGE_LOAD_CORRECTION, connected);
  EnableMenuItemById(image_menu_, ID_IMAGE_STORE_CORRECTION, connected);
  EnableMenuItemById(image_menu_, ID_IMAGE_DARK_CORRECTION,
                     connected && has_image && !capturing);
  EnableMenuItemById(image_menu_, ID_IMAGE_BRIGHT_CORRECTION,
                     connected && has_image && !capturing);
  EnableMenuItemById(image_menu_, ID_IMAGE_HALFTONE_CORRECTION,
                     connected && has_image && !capturing);
  EnableMenuItemById(image_menu_, ID_IMAGE_CLEAR_CORRECTION, connected);
  EnableMenuItemById(overlap_menu_, ID_OVERLAP_LOAD_CONFIG, connected);
  EnableMenuItemById(overlap_menu_, ID_OVERLAP_STORE_CONFIG, connected);
  EnableMenuItemById(overlap_menu_, ID_OVERLAP_SET_VERTICAL_DPI, connected);
  EnableMenuItemById(overlap_menu_, ID_OVERLAP_CLEAR_DATA, connected);
  EnableMenuItemById(overlap_menu_, ID_OVERLAP_EDIT, false);

  CheckMenuItemById(file_menu_, ID_FILE_AUTO_SAVE, auto_save_enabled_);
  CheckMenuItemById(image_menu_, ID_IMAGE_APPLY_CORRECTION,
                    camera_controller_.IsBrightnessCorrectionEnabled());
  EnableWindow(GetDlgItem(toolbar_, ID_DEVICE_CONNECT),
               has_device && !connected);
  EnableWindow(GetDlgItem(toolbar_, ID_DEVICE_START_CAPTURE),
               connected && !capturing);
  EnableWindow(GetDlgItem(toolbar_, ID_DEVICE_SNAPSHOT),
               connected && !capturing);
  EnableWindow(GetDlgItem(toolbar_, ID_FILE_SAVE_IMAGE), has_image);
  EnableWindow(GetDlgItem(toolbar_, ID_TOOL_AUTO_SAVE), TRUE);
  SendMessageW(auto_save_check_box_, BM_SETCHECK,
               auto_save_enabled_ ? BST_CHECKED : BST_UNCHECKED, 0);
  DrawMenuBar(hwnd_);
}

void MainWindow::HandleCommand(int command_id) {
  switch (command_id) {
    case ID_FILE_OPEN_CONFIG:
      OpenConfigurationFile();
      break;
    case ID_FILE_SAVE_CONFIG:
      SaveConfigurationFile();
      break;
    case ID_FILE_SAVE_IMAGE:
      SaveImageFile();
      break;
    case ID_FILE_AUTO_SAVE:
    case ID_TOOL_AUTO_SAVE:
      ToggleAutoSave();
      break;
    case ID_FILE_EXIT:
      PostMessageW(hwnd_, WM_CLOSE, 0, 0);
      break;
    case ID_DEVICE_REFRESH:
      RefreshDevices();
      break;
    case ID_DEVICE_TRANSFER_SETTINGS:
      ShowTransferSettings();
      break;
    case ID_DEVICE_CONNECT:
      ConnectDevice();
      break;
    case ID_DEVICE_DISCONNECT:
      DisconnectDevice();
      break;
    case ID_DEVICE_START_CAPTURE:
      StartCapture();
      break;
    case ID_DEVICE_STOP_CAPTURE:
      StopCapture();
      break;
    case ID_DEVICE_SNAPSHOT:
      CaptureOneFrame();
      break;
    case ID_IMAGE_APPLY_CORRECTION:
      ToggleBrightnessCorrection();
      break;
    case ID_IMAGE_LOAD_CORRECTION:
      LoadBrightnessCorrection();
      break;
    case ID_IMAGE_STORE_CORRECTION:
      StoreBrightnessCorrection();
      break;
    case ID_IMAGE_DARK_CORRECTION:
      MakeDarkCorrection();
      break;
    case ID_IMAGE_BRIGHT_CORRECTION:
      MakeBrightCorrection();
      break;
    case ID_IMAGE_HALFTONE_CORRECTION:
      MakeHalftoneCorrection();
      break;
    case ID_IMAGE_CLEAR_CORRECTION:
      ClearBrightnessCorrection();
      break;
    case ID_OVERLAP_LOAD_CONFIG:
      LoadOverlapConfiguration();
      break;
    case ID_OVERLAP_STORE_CONFIG:
      StoreOverlapConfiguration();
      break;
    case ID_OVERLAP_EDIT:
      ShowUnsupported(L"重叠编辑");
      break;
    case ID_OVERLAP_SET_VERTICAL_DPI:
      SetVerticalDpi();
      break;
    case ID_OVERLAP_CLEAR_DATA:
      ClearOverlapData();
      break;
    case ID_OTHER_OPEN_PICTURE:
      OpenPictureFile();
      break;
    case ID_OTHER_IMAGE_VIEW:
      InvalidateRect(image_view_, nullptr, TRUE);
      break;
    case ID_OTHER_LANGUAGE_CHINESE:
    case ID_OTHER_LANGUAGE_ENGLISH:
      ShowUnsupported(L"显示语言");
      break;
    case ID_TOOL_TILE_VIEW:
    case ID_TOOL_GRID_VIEW:
      ShowUnsupported(L"视图布局");
      break;
    default:
      break;
  }
}

void MainWindow::OpenConfigurationFile() {
  const std::wstring path =
      SelectOpenFile(L"打开配置文件",
                     L"配置文件 (*.cfg;*.ini;*.txt)\0*.cfg;*.ini;*.txt\0"
                     L"所有文件 (*.*)\0*.*\0");
  if (path.empty()) {
    return;
  }
  if (!camera_controller_.LoadConfigurationFile(path)) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"配置文件已加载。", L"打开配置文件");
}

void MainWindow::SaveConfigurationFile() {
  const std::wstring path =
      SelectSaveFile(L"保存配置文件",
                     L"配置文件 (*.cfg)\0*.cfg\0所有文件 (*.*)\0*.*\0",
                     L"cfg");
  if (path.empty()) {
    return;
  }
  if (!camera_controller_.SaveConfigurationFile(path)) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"配置文件已保存。", L"保存配置文件");
}

void MainWindow::SaveImageFile() {
  const std::wstring path =
      SelectSaveFile(L"保存图像",
                     L"BMP 图像 (*.bmp)\0*.bmp\0所有文件 (*.*)\0*.*\0",
                     L"bmp");
  if (path.empty()) {
    return;
  }
  if (!camera_controller_.SaveLastImage(path)) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"图像已保存。", L"保存图像");
}

void MainWindow::ToggleAutoSave() {
  auto_save_enabled_ = !auto_save_enabled_;
  UpdateCommandState();
  ShowInfo(auto_save_enabled_ ? L"自动存图已开启。图像将保存到输出目录的 autosave 文件夹。"
                              : L"自动存图已关闭。",
           L"自动保存设定");
}

void MainWindow::ConnectDevice() {
  const LRESULT selected = SendMessageW(camera_combo_, CB_GETCURSEL, 0, 0);
  if (selected < 0 || selected >= static_cast<LRESULT>(cameras_.size())) {
    ShowError(L"未选择可连接的相机设备。");
    return;
  }

  if (!camera_controller_.Connect(cameras_[selected].index, hwnd_)) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"设备已连接。", L"连接");
  UpdateCommandState();
}

void MainWindow::DisconnectDevice() {
  camera_controller_.Disconnect();
  ShowInfo(L"设备已断开。", L"断开");
  UpdateCommandState();
}

void MainWindow::StartCapture() {
  if (!camera_controller_.StartCapture()) {
    ShowLastCameraError();
    return;
  }
  UpdateCommandState();
}

void MainWindow::StopCapture() {
  if (!camera_controller_.StopCapture()) {
    ShowLastCameraError();
    return;
  }
  UpdateCommandState();
}

void MainWindow::CaptureOneFrame() {
  if (!camera_controller_.CaptureOneFrame()) {
    ShowLastCameraError();
    return;
  }
  UpdateCommandState();
}

void MainWindow::ShowTransferSettings() {
  ShowInfo(camera_controller_.DescribeTransferSettings(), L"传输设置");
}

void MainWindow::ToggleBrightnessCorrection() {
  const bool next_state = !camera_controller_.IsBrightnessCorrectionEnabled();
  if (!camera_controller_.EnableBrightnessCorrection(next_state)) {
    ShowLastCameraError();
    return;
  }
  UpdateCommandState();
}

void MainWindow::LoadBrightnessCorrection() {
  const std::wstring path =
      SelectOpenFile(L"从校正文件加载",
                     L"校正文件 (*.corr;*.dat;*.cfg)\0*.corr;*.dat;*.cfg\0"
                     L"所有文件 (*.*)\0*.*\0");
  if (path.empty()) {
    return;
  }
  if (!camera_controller_.LoadBrightnessCorrection(path)) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"校正文件已加载。", L"图像校正");
}

void MainWindow::StoreBrightnessCorrection() {
  const std::wstring path =
      SelectSaveFile(L"存储为校正文件",
                     L"校正文件 (*.corr)\0*.corr\0所有文件 (*.*)\0*.*\0",
                     L"corr");
  if (path.empty()) {
    return;
  }
  if (!camera_controller_.StoreBrightnessCorrection(path)) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"校正文件已保存。", L"图像校正");
}

void MainWindow::MakeDarkCorrection() {
  if (!camera_controller_.MakeDarkCorrection()) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"暗场校正数据已生成。", L"暗场校正");
}

void MainWindow::MakeBrightCorrection() {
  if (!camera_controller_.MakeBrightCorrection()) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"亮场校正数据已生成。", L"亮场校正");
}

void MainWindow::MakeHalftoneCorrection() {
  if (!camera_controller_.MakeHalftoneCorrection()) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"灰度均衡校正数据已生成。", L"灰度均衡校正");
}

void MainWindow::ClearBrightnessCorrection() {
  if (!camera_controller_.ClearBrightnessCorrection()) {
    ShowLastCameraError();
    return;
  }
  UpdateCommandState();
  ShowInfo(L"校正数据已清除。", L"图像校正");
}

void MainWindow::LoadOverlapConfiguration() {
  const std::wstring path =
      SelectOpenFile(L"加载重叠配置",
                     L"重叠配置 (*.ovl;*.cfg;*.dat)\0*.ovl;*.cfg;*.dat\0"
                     L"所有文件 (*.*)\0*.*\0");
  if (path.empty()) {
    return;
  }
  if (!camera_controller_.LoadOverlapConfiguration(path)) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"重叠配置已加载。", L"重叠纠正");
}

void MainWindow::StoreOverlapConfiguration() {
  const std::wstring path =
      SelectSaveFile(L"存储重叠配置",
                     L"重叠配置 (*.ovl)\0*.ovl\0所有文件 (*.*)\0*.*\0",
                     L"ovl");
  if (path.empty()) {
    return;
  }
  if (!camera_controller_.StoreOverlapConfiguration(path)) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"重叠配置已保存。", L"重叠纠正");
}

void MainWindow::SetVerticalDpi() {
  if (!camera_controller_.SetVerticalDpiFromSensor()) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"已使用传感器 DPI 设置竖向 DPI。", L"设定竖向DPI");
}

void MainWindow::ClearOverlapData() {
  if (!camera_controller_.ClearOverlapData()) {
    ShowLastCameraError();
    return;
  }
  ShowInfo(L"重叠数据已清除。", L"重叠纠正");
}

void MainWindow::OpenPictureFile() {
  const std::wstring path =
      SelectOpenFile(L"打开图片",
                     L"BMP 图像 (*.bmp)\0*.bmp\0所有文件 (*.*)\0*.*\0");
  if (path.empty()) {
    return;
  }
  if (!camera_controller_.LoadBitmapForView(path)) {
    ShowLastCameraError();
    return;
  }
  InvalidateRect(image_view_, nullptr, TRUE);
  UpdateCommandState();
}

void MainWindow::SaveAutoImage() {
  const DWORD now = GetTickCount();
  if (now - last_auto_save_tick_ < 1000) {
    return;
  }
  last_auto_save_tick_ = now;

  const std::wstring path = AutoSavePath();
  if (!path.empty()) {
    camera_controller_.SaveLastImage(path);
  }
}

std::wstring MainWindow::SelectOpenFile(const wchar_t* title,
                                        const wchar_t* filter) {
  wchar_t path[MAX_PATH] = {};
  OPENFILENAMEW dialog = {};
  dialog.lStructSize = sizeof(dialog);
  dialog.hwndOwner = hwnd_;
  dialog.lpstrFilter = filter;
  dialog.lpstrFile = path;
  dialog.nMaxFile = MAX_PATH;
  dialog.lpstrTitle = title;
  dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
  return GetOpenFileNameW(&dialog) ? path : L"";
}

std::wstring MainWindow::SelectSaveFile(const wchar_t* title,
                                        const wchar_t* filter,
                                        const wchar_t* default_extension) {
  wchar_t path[MAX_PATH] = {};
  OPENFILENAMEW dialog = {};
  dialog.lStructSize = sizeof(dialog);
  dialog.hwndOwner = hwnd_;
  dialog.lpstrFilter = filter;
  dialog.lpstrFile = path;
  dialog.nMaxFile = MAX_PATH;
  dialog.lpstrTitle = title;
  dialog.lpstrDefExt = default_extension;
  dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
  return GetSaveFileNameW(&dialog) ? path : L"";
}

void MainWindow::ShowInfo(const std::wstring& message, const wchar_t* title) {
  MessageBoxW(hwnd_, message.c_str(), title, MB_OK | MB_ICONINFORMATION);
}

void MainWindow::ShowError(const std::wstring& message) {
  MessageBoxW(hwnd_, message.c_str(), L"MLines CIS Viewer",
              MB_OK | MB_ICONERROR);
}

void MainWindow::ShowLastCameraError() {
  ShowError(camera_controller_.LastError());
}

void MainWindow::ShowUnsupported(const wchar_t* feature) {
  std::wstring message = feature;
  message += L"需要额外编辑界面或算法配置，当前版本已保留菜单入口。";
  ShowInfo(message, L"功能入口");
}

std::wstring MainWindow::AutoSavePath() const {
  const std::wstring directory = GetExecutableDirectory() + L"\\autosave";
  CreateDirectoryW(directory.c_str(), nullptr);

  SYSTEMTIME time = {};
  GetLocalTime(&time);

  wchar_t filename[MAX_PATH] = {};
  swprintf_s(filename, L"%s\\frame_%04u%02u%02u_%02u%02u%02u_%03u.bmp",
             directory.c_str(), time.wYear, time.wMonth, time.wDay, time.wHour,
             time.wMinute, time.wSecond, time.wMilliseconds);
  return filename;
}
