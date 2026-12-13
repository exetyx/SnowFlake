# SnowFlake

Desktop snowfall for Windows 10 / 11  
Снегопад для рабочего стола Windows 10 / 11
<div align="center">
  <img src="./SnowFlake.svg" alt="SnowFlake Animation" width="600" />
</div>


---

## **English**

### **About**
SnowFlake draws falling snow on your desktop. Available as a portable single `.exe` or via a standard Windows installer.

### **Download**
Download `SnowFlakeSetup.exe` (installer) or `SnowFlake.exe` (portable) from the **Releases** tab on the right.

### **Features**
* Two modes: desktop only (above the wallpaper, below windows) or over open windows (click-through overlay)
* Snow drifts on top edges of windows and at the bottom of the screen: gradual build-up, collapse, melting
* Sweep drifts and flakes away with the mouse (sweep radius `0` turns this off)
* Wind, blizzard, sway, density, size, opacity, frame rate
* Live preview and a scrollable settings list
* Window crumble effect on exit
* Auto-pause in fullscreen apps
* Multiple monitors and per-monitor DPI support
* Interface language follows Windows; RU / EN can be set manually

### **Usage**
* **Tray icon:** left click opens settings, right click opens the menu (Settings, Pause / Resume, Clear drifts, Exit)
* **Hotkey `Ctrl + Alt + S`:** pause / resume
* The close button of the settings window hides it to the tray, the program keeps running
* **Settings file:** `%APPDATA%\SnowFlake\config.ini`

### **Requirements**
* Windows 10 or Windows 11

### **Building from source**
Written in C++20. Build with MinGW-w64 (`g++` and `windres`):

```bat
windres res/SnowFlake.rc -O coff -o res.o
g++ -std=c++20 -O2 -mwindows -finput-charset=UTF-8 -static -static-libgcc -static-libstdc++ -s -DNOMINMAX -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 src/*.cpp res.o -o SnowFlake.exe -lgdi32 -lmsimg32 -ldwmapi -lshell32 -ladvapi32 -luser32 -lwinmm -lole32 -lcomctl32
```

### **License**
MIT

---

## **Русский**

### **О программе**
SnowFlake рисует падающий снег на рабочем столе. Доступен как портативный единый `.exe` или через стандартный установщик Windows.

### **Скачать**
Скачать `SnowFlakeSetup.exe` (установщик) или `SnowFlake.exe` (портативная версия) можно во вкладке **Releases** справа.

### **Возможности**
* Два режима: только рабочий стол (поверх обоев, под окнами) или поверх открытых окон (прозрачный для кликов слой)
* Сугробы на верхних гранях окон и внизу экрана: плавное накопление, осыпание, таяние
* Сметание сугробов и снежинок курсором (радиус сметания `0` отключает эту функцию)
* Ветер, метель, покачивание, плотность, размер, яркость, частота кадров
* Живое превью и прокручиваемый список настроек
* Анимация рассыпания окна при выходе
* Автопауза в полноэкранных приложениях
* Несколько мониторов и поддержка DPI для каждого монитора
* Язык интерфейса берётся из Windows; RU / EN можно выбрать вручную

### **Использование**
* **Значок в трее:** ЛКМ открывает настройки, ПКМ открывает меню (Настройки, Пауза / Продолжить, Очистить сугробы, Выход)
* **Горячая клавиша `Ctrl + Alt + S`:** пауза / продолжить
* Крестик в окне настроек скрывает его в трей, программа продолжает работать
* **Файл настроек:** `%APPDATA%\SnowFlake\config.ini`

### **Требования**
* Windows 10 или Windows 11

### **Сборка из исходников**
Написан на C++20. Сборка через MinGW-w64 (`g++` и `windres`):

```bat
windres res/SnowFlake.rc -O coff -o res.o
g++ -std=c++20 -O2 -mwindows -finput-charset=UTF-8 -static -static-libgcc -static-libstdc++ -s -DNOMINMAX -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 src/*.cpp res.o -o SnowFlake.exe -lgdi32 -lmsimg32 -ldwmapi -lshell32 -ladvapi32 -luser32 -lwinmm -lole32 -lcomctl32
```

### **Лицензия**
MIT
