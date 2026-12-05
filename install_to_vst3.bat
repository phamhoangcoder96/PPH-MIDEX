@echo off
rem Chep plugin vao thu muc VST3 chuan. Chuot phai -> Run as administrator.
set SRC=%~dp0build\HoangProducerMidi_artefacts\Release\VST3\HOANG PRODUCER MIDI.vst3
set DST=%CommonProgramFiles%\VST3\HOANG PRODUCER MIDI.vst3
if not exist "%SRC%" (
  echo Chua thay file build. Hay chay build_windows.bat truoc.
  exit /b 1
)
xcopy "%SRC%" "%DST%" /E /I /Y
echo Da cai vao: %DST%
echo Trong FL Studio: Options ^> Manage plugins ^> Find installed plugins.
