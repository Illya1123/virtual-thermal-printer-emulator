# Virtual Bill: máy in bill ảo qua LAN

Phần mềm C/Win32, một file `virtual-bill.exe`. Nó nghe cổng TCP 9100 như máy in bill 80mm thật và hiện bill lên cửa sổ dọc.

## Dùng

1. Mở `virtual-bill.exe`. Địa chỉ IP và cổng hiện ở thanh trên cùng.
2. Cho phép qua tường lửa nếu máy khác trong LAN cần in tới (PowerShell quyền Admin):

   ```powershell
   New-NetFirewallRule -DisplayName "Virtual Bill 9100" -Direction Inbound -Protocol TCP -LocalPort 9100 -RemoteAddress LocalSubnet -Action Allow -Profile Any
   ```

3. Gắn vào driver: *Printer properties → Ports → Add Port → Standard TCP/IP Port → New Port*.
   - IP: `127.0.0.1` nếu in từ chính máy này, hoặc IP trên thanh tiêu đề nếu in từ máy khác.
   - Nếu Windows hỏi loại thiết bị: chọn *Generic Network Card*.
   - Trong *Configure Port*: Protocol **Raw**, Port **9100**, bỏ chọn *SNMP Status Enabled*.

Cuộn bằng con lăn, kéo chuột hoặc phím mũi tên. Kéo rộng cửa sổ để phóng to bill.
Mỗi lệnh cắt giấy hoặc lần đóng kết nối kết thúc một bill. Giữ 100 bill mới nhất, không lưu ra đĩa.

## Phát triển

`build.bat` tạo exe, `build.bat test` chạy tự kiểm tra trên cổng 9199. Cần MinGW-w64 gcc.
`build\print-test.exe job.prn <thư mục>` đổi một file in thành ảnh `.bmp`.

Quy ước theo dự án `windows-pro`: một translation unit, include tính từ `src/`, hàm `PascalCase`, biến toàn cục `g_camelCase`.

| File trong `src/` | Việc |
|---|---|
| `core/main.c` | khởi động |
| `core/modules.h` | ghép module theo thứ tự phụ thuộc |
| `core/ui.c` | cửa sổ, cuộn, hiệu ứng giấy chạy |
| `network/server.c` | nghe cổng, mỗi kết nối một luồng |
| `network/stream.c` | đọc/ghi byte |
| `printer/escpos.c` | bảng lệnh ESC/POS: **thêm lệnh mới ở đây** |
| `printer/line.c` | chữ, canh lề, xuống dòng, cắt giấy |
| `printer/image.c` | ảnh raster, ESC *, GS ( L |
| `printer/barcode.c` | mã vạch, QR |
| `printer/paper.c` | danh sách bill và khóa dùng chung với giao diện |
| `tests/print_test.c` | tự kiểm tra |
| `third_party/qrcodegen/` | mã hoá QR (Nayuki, MIT) |
