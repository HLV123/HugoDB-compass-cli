## Môi Trường 

### Cài đặt trên Windows

**MinGW :**

```powershell
# Cài MSYS2
winget install msys2.msys2

# Trong MSYS2 terminal:
pacman -S mingw-w64-x86_64-gcc
pacman -S mingw-w64-x86_64-gdb
pacman -S make

# Thêm vào PATH:
# C:\msys64\mingw64\bin
```


### Test môi trường đã cài trên window

```powershell
gcc --version | Select-Object -First 1
gcc.exe (x86_64-win32-seh-rev1, Built by MinGW-Builds project) 15.2.0
```

```powershell
mingw32-make --version
GNU Make 4.4.1
Built for x86_64-w64-mingw32
Copyright (C) 1988-2023 Free Software Foundation, Inc.
License GPLv3+: GNU GPL version 3 or later <https://gnu.org/licenses/gpl.html>
This is free software: you are free to change and redistribute it.
There is NO WARRANTY, to the extent permitted by law.
```

```powershell
chcp
Active code page: 437
```
