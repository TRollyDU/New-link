# New-link · Giao thức hai dây trên ESP32

Đồ án HUST thử nghiệm truyền dữ liệu qua hai GPIO. Một bo ESP32 chạy cả đầu phát và đầu thu trên hai lõi riêng. Dữ liệu đi qua hai dây nối ngoài, đầu thu kiểm tra từng khối rồi báo kết quả qua UART.

**Chỉ cần thư mục [src](src/) và ESP-IDF để chạy trên bo.** Bản ba mức đạt **4,596 Mbps** trong 66,344 giây với 9.305 khối đúng. Đây là kết quả nối vòng trên một bo, chưa đo giữa hai bo độc lập.

## 1. Nối dây

Chuẩn bị một bo ESP32 hai lõi dùng module ESP32-WROOM-32, chẳng hạn NodeMCU-32S, cáp USB truyền dữ liệu và hai dây jumper ngắn. Rút USB trước khi nối. Dùng số GPIO in trên bo.

| Dây | Đầu TX · lõi 0 | Đầu RX · lõi 1 |
| --- | --- | --- |
| DATA | GPIO18 | GPIO22 |
| CLK | GPIO19 | GPIO23 |

![Hai dây nối GPIO18 với GPIO22 và GPIO19 với GPIO23 trên cùng bo](docs/wiring.svg)

[Chỉnh sửa sơ đồ nối dây bằng draw.io](docs/wiring.drawio)

Hai đầu dùng chung mass trên bo. Cắm lại USB sau khi nối. Để trống các chân này cho bài đo.

## 2. Biên dịch, nạp và mở log

Dùng [ESP-IDF v5.3.6 cho ESP32](https://docs.espressif.com/projects/esp-idf/en/v5.3.6/esp32/get-started/index.html), phiên bản đã dùng để đo. Mở terminal đã kích hoạt ESP-IDF tại thư mục chứa README này. Nếu chỉ sao chép `src`, mở terminal tại thư mục cha của nó.

```sh
cd src
idf.py --version
idf.py set-target esp32
idf.py build
idf.py -p COM3 flash monitor
```

Thay `COM3` bằng cổng của bo, ví dụ `/dev/ttyUSB0` trên Linux. Chỉ cần đặt target khi khởi tạo dự án mới. [sdkconfig.defaults](src/sdkconfig.defaults) đặt CPU 240 MHz, FreeRTOS 500 Hz và bật watchdog. ESP-IDF tự tạo `sdkconfig` và `build/`.

Monitor dùng 115200 baud. Nhấn **EN** để chạy lại từ đầu, **Ctrl+]** để thoát. Mở lại bằng `idf.py -p COM3 monitor` nếu firmware đã được nạp.

## 3. Kiểm tra và đo tốc độ

Sau khi khởi động, firmware tự kiểm tra bốn tổ hợp mức GPIO, gửi 1.000 chuỗi `HUST`, rồi gửi các khối 9, 63, 255, 513, 1.025 và 2.048 byte. Một lần khởi động thành công có các dòng sau.

```text
Wiring Check PASSED: Physical 2-wire connection detected.
Phase 1 DONE: RX 1000/1000 HUST in 137.61 ms, 0.233 Mbps
Phase 2 DONE: OK_Blocks=6, Err=0
```

Sau đó firmware gửi liên tục các khối 4.096 byte. Ở L2 mỗi khối gồm bốn khung dữ liệu 1.024 byte. Tìm các dòng như sau, cách nhau khoảng hai giây.

```text
[CONNECTED | L2_TURBO max=1024B] Inst: 4.623 Mbps | Retx: 0.53% | OK_Blocks: 9593 | IntegrityErr: 0 | CRC_Err(H/P): 1/0 | Adapt(Up/Dn/Loss): 2/0/0 | RX_aborts: 0
```

| Trường | Ý nghĩa |
| --- | --- |
| `Inst` | Mbps của các khối RX đã kiểm tra đúng trong cửa sổ vừa qua. Cửa sổ bắt đầu lại sau khi nối lại. |
| `Retx` | Tỷ lệ lượt gửi DATA thất bại trên tổng lượt gửi DATA trong cửa sổ. |
| `OK_Blocks` | Tổng khối đúng, gồm cả sáu khối thử kích thước. |
| `IntegrityErr` | Tổng khối không qua kiểm tra nội dung. Mong đợi bằng 0. |
| `CRC_Err(H/P)` | Tổng lỗi header và lỗi CRC payload. Một khung lỗi có thể được gửi lại thành công. |
| `Adapt(Up/Dn/Loss)` | Số lần tăng mức, giảm mức và mất liên kết. |
| `RX_aborts` | Số lần bỏ đọc thân khung do hết hạn hoặc gặp chuyển tiếp không hợp lệ. |

**Đo trung bình trong ít nhất 60 giây** bằng cách ghi thời điểm và `OK_Blocks` ở hai dòng trong pha liên tục, cùng một lần khởi động. Dùng đồng hồ máy tính nếu muốn tính cả thời gian mất liên kết. Lấy hiệu hai bộ đếm để loại sáu khối thử ban đầu.

```text
Mbps = (OK_cuối − OK_đầu) × 4096 × 8 / (số_giây × 1 000 000)
     = (9593 − 288) × 4096 × 8 / ((68.922 − 2.578) × 1 000 000)
     ≈ 4.596
```

Ví dụ dùng thời điểm máy tính nhận log từ ESP32-D0WD-V3 rev. 3.1. Bộ đếm lỗi header đã ở mức 1 tại mốc đầu và giữ nguyên đến mốc cuối. Trong khoảng đo, TX duy trì TURBO. Không có lỗi CRC payload, khối sai hay mất liên kết.

Mỗi khối tính cả 8 byte thông tin kiểm thử. Để chỉ tính dữ liệu mẫu, thay 4096 bằng 4088. Tốc độ thay đổi theo bo và dây.

## 4. Đường đi của dữ liệu

![Từ khối dữ liệu qua phân mảnh, mã hóa, kiểm tra CRC và phản hồi ACK hoặc NACK](docs/frame.svg)

[Chỉnh sửa sơ đồ truyền khung bằng draw.io](docs/frame.drawio)

TX dò liên kết ở L0 và chọn mức cho từng khung theo phản hồi từ RX.

| Mức | Mã hóa thân khung | Dữ liệu mỗi khung mới | Điều kiện tăng mức |
| --- | --- | ---: | --- |
| L0 SAFE | DDR | 128 byte | 6 ACK liên tiếp, tính cả ACK dò liên kết |
| L1 NORMAL | DDR nhanh | 1.024 byte | 20 ACK liên tiếp |
| L2 TURBO | Ternary | 1.024 byte | Mức cao nhất |

Sau hai lỗi liên tiếp, TX giảm một mức nếu có thể. Mỗi lần hạ mức, TX cần nhận thêm ít nhất 64 ACK trước khi tăng lại. Các ACK này cũng được tính vào chuỗi ACK liên tiếp. Khi gửi lại khung đang dở, TX giữ nguyên SEQ và độ dài để RX nhận biết bản trùng.

**Tương thích** — Mã mức tốc độ trong header đã thay đổi. Hãy dùng cùng phiên bản firmware ở cả hai đầu.

- Ở **L2 Ternary**, mỗi bước đảo DATA, CLK hoặc cả hai. Hai bước mang ba bit. Cặp đảo cả hai dây hai lần liên tiếp được dành riêng. Chỉ payload và CRC32 dùng cách mã hóa này. Đồng bộ, header và ACK/NACK vẫn dùng DDR.
- RX kiểm tra header và CRC, loại khung trùng theo SEQ rồi ghép khối. Sau năm lần chờ ACK hết hạn liên tiếp, TX dò lại liên kết và phát lại khối đang dở.

Cách mã hóa ba chuyển tiếp lấy cảm hứng từ [MIPI I3C HDR-TSP, trang 23](https://www.mipi.org/hubfs/Webinars/MIPI-webinar-I3C-Developer-Guide.pdf#page=23). New-link dùng định dạng khung riêng và không tương thích trực tiếp với I3C. L2 ghi đồng thời hai chân qua `GPIO_OUT_REG`. Khi tích hợp, tránh để tác vụ khác ghi GPIO0–31 trong lúc phát thân khung vì có thể ghi đè trạng thái chân.

## 5. Cây thư mục

**Đọc code theo một lần gửi**. Bắt đầu ở [protocol_tx.c](src/implement/protocol_tx.c) với `proto_tx_send_buffer()`. Hàm này chia khối thành các khung. [frame.c](src/implement/frame.c) thêm header và CRC, phát khung rồi chờ ACK. Ở đầu kia, [protocol_rx.c](src/implement/protocol_rx.c) kiểm tra khung và báo dữ liệu mới cho ứng dụng qua callback.

Muốn biết vì sao tốc độ thay đổi, xem `adapt_on_ack()` và `adapt_on_error()` trong [adapt.c](src/implement/adapt.c). Để xem dạng tín hiệu, theo dõi [vòng phát DDR](src/implement/phy_tx.inc), [vòng thu DDR](src/implement/phy_rx.inc) và [Ternary](src/implement/ternary.c). Các vòng lặp có `#pragma GCC unroll` để trình biên dịch triển khai từng bước mà vẫn giữ mã nguồn ngắn.

```text
New-link/
├── README.md                 Hướng dẫn chạy và đo
├── LICENSE                   Giấy phép MIT
├── docs/
│   ├── wiring.drawio, wiring.svg   Sơ đồ nối dây và ảnh hiển thị
│   └── frame.drawio, frame.svg     Sơ đồ truyền khung và ảnh hiển thị
└── src/                      Gốc dự án ESP-IDF
    ├── .gitignore            Loại tệp sinh ra khi build
    ├── CMakeLists.txt        Đăng ký hai component bên dưới
    ├── sdkconfig.defaults    Cấu hình mặc định để tái tạo phép đo
    ├── implement/            Giao thức hai dây
    │   ├── CMakeLists.txt    Khai báo thư viện và phụ thuộc ESP-IDF
    │   ├── protocol.h        Kiểu dữ liệu, API và callback nhận
    │   ├── protocol_tx.c     Dò liên kết, chia khung, truyền lại
    │   ├── protocol_rx.c     Kiểm tra, loại trùng, phản hồi ACK/NACK
    │   ├── adapt.c/.h        Chọn mức L0–L2 và thời hạn chờ
    │   ├── frame.c/.h        Tạo khung, CRC và đọc phản hồi
    │   ├── phy.c/.h          Cấu hình GPIO và đổi chiều đường truyền
    │   ├── phy_tx.inc        Vòng phát được nhúng vào phy.c
    │   ├── phy_rx.inc        Vòng thu được nhúng vào phy.c
    │   ├── ternary.c/.h      Mã hóa và giải mã chuyển tiếp L2
    │   └── link_port.h       Chọn môi trường ESP32 hoặc mô phỏng
    └── test/                 Ứng dụng đo và kiểm thử
        ├── CMakeLists.txt    Chỉ đưa phần chạy trên bo vào firmware
        ├── main.c            app_main, hai tác vụ TX/RX và log
        ├── bench.h           Tham số và khai báo dùng chung
        ├── checks.c          Kiểm tra dây, HUST và kích thước
        ├── blocks.c/.h       Tạo dữ liệu mẫu, ghép và xác minh khối
        ├── README.md         Các tình huống lỗi và điều kiện đạt
        ├── run.py            Biên dịch và chạy kiểm thử trên máy tính
        └── host/
            ├── adaptation.c  Kiểm tra ngưỡng đổi mức và mất liên kết
            ├── cases.c       Các ca kiểm thử
            ├── channel.c/.h  Chèn lỗi, mất dây, lệch thời điểm
            ├── simulator.c   Mô phỏng hai đầu và phản hồi
            └── sim_port.h    Thay thế thanh ghi và hàm hệ thống
```

## 6. Thử lỗi và xử lý sự cố

- **Cổng bận** — đóng monitor khác đang giữ cổng rồi nạp lại.
- **`SWAPPED` hoặc `LINK_DOWN`** — kiểm tra từng cặp chân theo bảng ở mục 1. Sau khi nối đúng, firmware tự dò lại. Nhấn EN nếu cần xem lại kết quả kiểm tra dây.
- **Thường xuyên xuống L0/L1** — thử dây ngắn hơn, kiểm tra tiếp xúc rồi so sánh `Retx` và số lỗi trong cùng khoảng đo.
- **Kiểm thử trên máy tính** — từ `src`, chạy `python test/run.py` với Python 3 và GCC cho máy tính trong PATH. [32 ca kiểm thử](src/test/README.md) mô phỏng mất dây, lệch clock, mất cạnh, lỗi bit và mất ACK. Mô phỏng không đo được Mbps hay chất lượng tín hiệu điện.
