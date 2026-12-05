@echo off
rem Build HOANG PRODUCER MIDI (VST3) tren Windows. Can: Visual Studio 2022 (workload "Desktop development with C++") va CMake.
cmake -B build -G "Visual Studio 17 2022" -A x64 || goto :err
cmake --build build --config Release --target HoangProducerMidi_VST3 --parallel || goto :err
echo.
echo Xong! File plugin nam o:
echo   build\HoangProducerMidi_artefacts\Release\VST3\HOANG PRODUCER MIDI.vst3
echo Chay install_to_vst3.bat (Run as administrator) de cai vao thu muc VST3.
goto :eof
:err
echo Build that bai.
exit /b 1
