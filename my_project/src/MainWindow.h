#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "CameraController.h"

#include <Windows.h>

#include <string>
#include <vector>

class MainWindow {
 public:
  bool Create(HINSTANCE instance, int show_command);

 private:
  static LRESULT CALLBACK WindowProc(HWND hwnd,
                                     UINT message,
                                     WPARAM w_param,
                                     LPARAM l_param);
  static LRESULT CALLBACK ToolbarProc(HWND hwnd,
                                      UINT message,
                                      WPARAM w_param,
                                      LPARAM l_param);
  static LRESULT CALLBACK ImageViewProc(HWND hwnd,
                                        UINT message,
                                        WPARAM w_param,
                                        LPARAM l_param);

  LRESULT HandleMessage(UINT message, WPARAM w_param, LPARAM l_param);
  LRESULT HandleImageViewMessage(HWND hwnd,
                                 UINT message,
                                 WPARAM w_param,
                                 LPARAM l_param);

  void CreateMenuBar();
  void CreateChildren();
  void LayoutChildren();
  void RefreshDevices();
  void UpdateCommandState();
  void HandleCommand(int command_id);

  void OpenConfigurationFile();
  void SaveConfigurationFile();
  void SaveImageFile();
  void ToggleAutoSave();
  void ConnectDevice();
  void DisconnectDevice();
  void StartCapture();
  void StopCapture();
  void CaptureOneFrame();
  void ShowTransferSettings();
  void ToggleBrightnessCorrection();
  void LoadBrightnessCorrection();
  void StoreBrightnessCorrection();
  void MakeDarkCorrection();
  void MakeBrightCorrection();
  void MakeHalftoneCorrection();
  void ClearBrightnessCorrection();
  void LoadOverlapConfiguration();
  void StoreOverlapConfiguration();
  void SetVerticalDpi();
  void ClearOverlapData();
  void OpenPictureFile();
  void SaveAutoImage();

  std::wstring SelectOpenFile(const wchar_t* title, const wchar_t* filter);
  std::wstring SelectSaveFile(const wchar_t* title,
                              const wchar_t* filter,
                              const wchar_t* default_extension);
  void ShowInfo(const std::wstring& message, const wchar_t* title);
  void ShowError(const std::wstring& message);
  void ShowLastCameraError();
  void ShowUnsupported(const wchar_t* feature);
  std::wstring AutoSavePath() const;

  HWND hwnd_ = nullptr;
  HWND toolbar_ = nullptr;
  HWND camera_combo_ = nullptr;
  HWND auto_save_check_box_ = nullptr;
  HWND image_view_ = nullptr;
  HINSTANCE instance_ = nullptr;
  HFONT ui_font_ = nullptr;

  HMENU menu_bar_ = nullptr;
  HMENU file_menu_ = nullptr;
  HMENU device_menu_ = nullptr;
  HMENU image_menu_ = nullptr;
  HMENU overlap_menu_ = nullptr;
  HMENU other_menu_ = nullptr;

  CameraController camera_controller_;
  std::vector<CameraInfo> cameras_;
  bool auto_save_enabled_ = false;
  DWORD last_auto_save_tick_ = 0;
};
