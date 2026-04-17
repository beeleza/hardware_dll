@echo off
echo Building for Windows 7 Compatibility
echo ====================================

REM Set Windows 7 target
set CXXFLAGS=-O2 -Wall -static-libgcc -static-libstdc++ -D_WIN32_WINNT=0x0601 -DNTDDI_VERSION=0x06010000

REM Clean old files
if exist *.o del *.o
if exist *.dll del *.dll
if exist *.exe del *.exe

REM Compile DLL
g++ -c -DSERIAL_PORT_EXPORTS serial_port.cpp -o serial_port.o %CXXFLAGS%
g++ -shared serial_port.o -o serial_port.dll -Wl,--out-implib,libserial_port.a -static -Wl,-Bstatic -lstdc++ -lgcc -lwinpthread -Wl,-Bdynamic

REM Compile test program
g++ -c test_serial.cpp -o test_serial.o %CXXFLAGS%
g++ test_serial.o -o test_serial.exe -L. -lserial_port -static

echo.
echo Build complete for Windows 7!
echo.
echo Files to distribute:
echo   - test_serial.exe
echo   - serial_port.dll
echo.
echo No additional redistributables needed!