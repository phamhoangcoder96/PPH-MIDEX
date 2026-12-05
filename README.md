# HOÀNG PRODUCER MIDI – plugin VST3 cho FL Studio

Plugin (VST3, Windows 64-bit) chuyển audio đơn âm (giọng hát, lead, bass, guitar…) thành MIDI ngay trong FL Studio.
Tên file plugin dùng ASCII (`HOANG PRODUCER MIDI.vst3`) cho an toàn; tiêu đề tiếng Việt hiển thị trong giao diện.

## Lấy file .vst3 (chọn 1 cách)

### Cách A – GitHub Actions (không cần cài gì)
1. Tạo repo GitHub, đẩy toàn bộ thư mục này lên (giữ nguyên `.github/workflows/build.yml`).
2. Vào tab **Actions** → chạy "Build VST3 (Windows)" (tự chạy khi push).
3. Khi xong, tải artifact `HOANG-PRODUCER-MIDI-vst3-win64` → giải nén ra thư mục `HOANG PRODUCER MIDI.vst3`.

### Cách B – Build trên máy Windows
Cần: Visual Studio 2022 (workload *Desktop development with C++*), CMake, Git (CMake tự tải JUCE 8.0.6).
```
build_windows.bat
```
Kết quả: `build\HoangProducerMidi_artefacts\Release\VST3\HOANG PRODUCER MIDI.vst3`

## Cài vào FL Studio
1. Chép cả thư mục `HOANG PRODUCER MIDI.vst3` vào `C:\Program Files\Common Files\VST3\`
   (hoặc chạy `install_to_vst3.bat` bằng quyền Administrator).
2. FL Studio: **Options → Manage plugins → Find installed plugins**.
3. Thêm plugin như một instrument: Channel rack → **+** → *HOANG PRODUCER MIDI*.

## Cách dùng
1. Kéo file audio vào cửa sổ plugin (hoặc BROWSE). Plugin dò nốt, BPM, key, vẽ piano roll + sóng âm.
2. Đưa MIDI vào FL theo 1 trong 2 cách:
   - **Kéo MIDI (khuyến nghị)**: giữ chuột vào **DRAG MIDI** rồi kéo vào *Piano roll*, *Channel rack* hoặc *Playlist* của FL. Nốt thành MIDI thật để bạn sửa trong FL.
   - **Phát trực tiếp (MIDI out)**: plugin phát nốt theo transport của FL (tự khớp tempo). Trong FL bấm biểu tượng bánh răng của plugin → mục **MIDI** → đặt **Output port** (ví dụ 1). Thêm synth khác (FLEX, Sytrus…), đặt **Input port** của synth cùng số đó. Bấm Play là synth nhận nốt. Tắt "Âm thanh nghe thử tích hợp" để khỏi nghe trùng tiếng.
3. Nút **LƯU VÀO THƯ MỤC SCORES CỦA FL** ghi `.mid` vào `Documents\Image-Line\FL Studio\Presets\Scores\HOANG PRODUCER MIDI` (xem trong Browser › Scores).
4. Project FL (.flp) lưu luôn nốt và cài đặt của plugin.

## Tính năng
- Dò cao độ YIN đa luồng, tự nhận BPM + key, đọc BPM/key từ tên file (`Am - 138 STAY.wav`)
- Nốt lưu theo beat nên tự khớp tempo dự án
- Piano roll sửa trực tiếp: chọn, kéo dời, kéo mép phải đổi độ dài, kéo vùng trống để chọn nhiều, double-click thêm/xoá, Undo/Redo, Legato, Humanize, Octave ±
- Hợp âm & bass tự động theo key (bấm cả ô / arpeggio), xuất MIDI nhiều track, gửi ra kênh MIDI 1/2/3
- Tô sáng thang âm của key, thước hợp âm, dải sóng âm
- Quantize 1/4–1/32, transpose, ép nốt về key, lọc noise
- Nút PLAY nghe thử bằng synth tích hợp khi FL đang dừng

## Phím tắt (khi click vào piano roll)
Delete xoá · Ctrl+Z/Y · Ctrl+A · ↑↓ dời nốt (Shift = 1 octave)
Lăn = cuộn dọc · Shift+lăn = cuộn ngang · Ctrl+lăn = zoom · chuột phải kéo = di chuyển

## Giới hạn
Dò đơn âm; bản mix/hợp âm nhiều nốt cần tách stem trước. Đổi cài đặt phân tích sẽ dựng lại nốt và bỏ chỉnh sửa tay.

## Kiểm thử DSP
`tests/test_analysis.cpp` kiểm tra thuật toán dò nốt bằng một giai điệu tổng hợp:
`g++ -std=c++17 -O2 -ISource/Dsp tests/test_analysis.cpp Source/Dsp/Analysis.cpp -pthread -o t && ./t`
