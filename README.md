# zygisk-unity-mod-menu
实现在模拟器上hook注入显示菜单

项目是基于Perfare/Zygisk-Il2CppDumper https://github.com/Perfare/Zygisk-Il2CppDumper

使用的模板是 zygisk-mod-menu：https://github.com/fedes1to/Zygisk-ImGui-Menu

通过Perfare佬的思路，在模拟器上使用x86_64的so加载arm64的so，达到注入的效果

但是此时加载的arm64的so无法hook input，导致无法触摸按钮

采取的解决方法是在x86_64的so中去hook eglSwapBuffers和input

通过读写"/data/data/" + std::string(GamePackageName) + "/files/sharedata.bin"，实现菜单的数据传递


# 本地调试环境

本项目的 Debug 构建使用 JDK 17、Android SDK Platform 32、NDK 25.2.9519653 和 CMake 3.22.1，与 GitHub Actions 保持一致。Windows 环境需要先安装 Android Studio 或 Android SDK Command-line Tools，并确保 `java` 可执行文件在 PATH 中。

首次配置并构建 Debug 模块：

```powershell
.\scripts\build-debug.ps1
```

如果 SDK 不在默认目录，可以显式指定：

```powershell
.\scripts\build-debug.ps1 -AndroidSdkRoot 'C:\Android\Sdk'
```

如果 JDK 17 不在 PATH 中，可以指定 Android Studio 自带或独立安装的 JDK 17：

```powershell
.\scripts\build-debug.ps1 -JavaHome 'C:\Program Files\Android\Android Studio\jbr'
```

脚本会安装所需 SDK 组件、生成本机专用的 `local.properties`，然后执行 `zipDebug`。输出文件位于 `out\*-debug.zip`。需要清理 Gradle 和 native 缓存时使用 `-Clean`；已有 SDK 组件且不需要重复初始化时使用 `-SkipSetup`。

# 如何使用
该项目的案例是FGO

首先修改GamePackageName 为你的包名

Hook一个在游戏中经常调用的函数，例如例子中的Updata

在其中调用readSharedDataFromFile(path.c_str(),&readdata);就可以了

没有去测试真机，真机也不用这么复杂，直接使用上面的模板就行了

