# my_project

这是一个原生 Win32 C++ 界面框架，界面布局按 `MLines CIS Viewer` 的样式搭建：

- 顶部菜单：文件操作、设备控制、图像校正、重叠纠正、其他
- 顶部工具栏：设备选择、刷新、连接、采集、拍摄、保存图像、自动存图、图片视图
- 中央灰色区域：后续接入相机采图数据显示的位置

项目已经引用上级目录里的 SDK：

- 头文件：`..\include`
- x64 库：`..\lib\x64\lsn_gv_camera.lib`
- Win32 库：`..\lib\x86\lsn_gv_camera.lib`

编译后会自动把对应平台的 `lsn_gv_camera.dll` 复制到输出目录。

## 编译

在项目根目录运行：

```powershell
& 'D:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe' .\my_project\my_project.sln /p:Configuration=Release /p:Platform=x64 /m
```

输出：

```text
my_project\build\x64\Release\my_project.exe
```
