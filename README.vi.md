# ThermoGuard-328 — Hướng Dẫn Nhanh (Tiếng Việt)

> Bản tiếng Anh đầy đủ (chuẩn GitHub portfolio): **[README.md](README.md)**

## Giới thiệu
**ThermoGuard-328** là dự án môn *EE083IU Micro-processing Systems* thực hiện bởi **Lương Khúc Khoa Nguyên** & **Đậu Ngọc Đức**, xây dựng hệ thống điều khiển quạt làm mát thích ứng nhiệt độ hoàn toàn bằng **C bare-metal trên vi điều khiển ATmega328P (16 MHz)** (không dùng thư viện Arduino).

Repository tập trung vào:
- **Cuốn Simulation Manual (PDF)** trong `Group07_ATmega328P/Manual/`.
- **8 mạch hoàn chỉnh** (`B01` → `B05`, `A01` → `A03`) kèm mã nguồn, file `.hex` đã kiểm thử, mạch mô phỏng SimulIDE `.sim1`, ảnh kết quả và log `simavr`.
- **Ảnh & video mạch hàn thật** trong `media/` và `assets/hardware_prototype.jpg`.
- **Script Python demo** trong `demo/` để log UART CSV thời gian thực hoặc mô phỏng thuật toán điều khiển không cần mạch.
- **Tài liệu kỹ thuật & kịch bản quay demo** trong `docs/` (`HARDWARE.md`, `ARCHITECTURE.md`, `DEMO_GUIDE.md`).

## Kết quả kiểm thử
- **SimulIDE (kiểm thử thủ công):** `46/46 PASS`
- **simavr (kiểm thử tự động):** `77/77 PASS` (riêng `A03_ThermoGuard`: `28/28 PASS`)

## Cách chạy nhanh
1. **Nạp firmware lên mạch thật (Arduino UNO / ATmega328P):**
   ```bash
   avrdude -p m328p -c arduino -P COM3 -b 115200 -U flash:w:Group07_ATmega328P/Circuits/A03_ThermoGuard/Firmware/A03_ThermoGuard.hex:i
   ```
2. **Theo dõi Serial Monitor + lưu CSV (9600 8N1):**
   ```bash
   pip install pyserial
   python demo/serial_monitor_demo.py --port COM3 --baud 9600 --log thermo_log.csv
   ```
3. **Chạy demo mô phỏng offline (không cần cắm mạch):**
   ```bash
   python demo/demo_thermoguard_sim.py
   ```

## Thêm ảnh mạch hàn thật & video demo
1. Chép ảnh mạch hàn thật (vd: `soldered_top.jpg`, `soldered_bottom.jpg`) và video demo (`.mp4` < 50 MB hoặc upload YouTube/Drive) vào thư mục `media/`.
2. Cập nhật link trong mục **Hardware Prototype & Demo** của [`README.md`](README.md).
3. Commit và push lên GitHub:
   ```bash
   git add media/ README.md
   git commit -m "Add real soldered circuit photos and demo video"
   git push
   ```
