# Kiểm thử L2 Ternary

Từ `src`, chạy `python test/run.py` với Python 3 và GCC trong PATH. Lệnh kiểm tra giới hạn dòng trong `src`, biên dịch bằng GCC vào thư mục tạm rồi chạy 32 ca. Các tệp C dùng chú thích một dòng để dễ đếm. Không cần bo hoặc ESP-IDF cho bước này.

## Trên máy tính

[simulator.c](host/simulator.c) ghi lại mức GPIO từ vòng phát thật. Vòng nhận thật đọc lại các mẫu này và trả ACK qua đường mô phỏng. Bộ mô phỏng thay thanh ghi, thời gian, khóa FreeRTOS và hàm CRC32 ROM. [channel.c](host/channel.c) thay đổi dạng tín hiệu trước khi đọc. [cases.c](host/cases.c) kiểm tra kết quả.

| Trường hợp | Điều kiện đạt |
|---|---|
| Tăng mức | L0 cần 6 ACK liên tiếp, L1 cần 20. Một lỗi ngắt chuỗi ACK. |
| Hạ mức | Hai lỗi liên tiếp làm giảm một mức. Chờ đủ 64 ACK trước khi tăng lại. |
| Mất liên kết | 5 timeout liên tiếp qua các mức đưa TX về L0 và xóa thời gian chờ tăng mức. |
| Mất dây giữa khối | Hạ về L0, không nhận khối dở, dò lại sau khi nối và lên L2 |
| Mất 5 ACK cuối khối | Sau khi nối lại, khối trùng chỉ được tính một lần |
| DATA trễ một mẫu trên bốn | L2 đọc lại đúng, L1 phục hồi bằng truyền lại |
| Chu kỳ dao động 3 và 5 mẫu | Dữ liệu đúng ở cả L1 và L2 |
| Dây bị kéo thấp, xung yếu, mất cạnh | Từ chối dữ liệu lỗi và truyền lại thành công |
| Bit sai, lỗi liên tiếp, header hoặc ACK hỏng | CRC hoặc timeout phát hiện lỗi, khối đúng từng byte |
| Hai lần liên tiếp đảo cả hai dây | L2 từ chối cặp chuyển tiếp dành riêng (3,3) |
| SEQ và ID quay vòng, độ dài sát biên | Không mất hay lặp khối, không đưa byte đệm vào payload |
| 128 khối bị chèn lỗi xen kẽ | Hạ và tăng mức, đủ 128 khối theo thứ tự |

Suy giảm tín hiệu được giả lập bằng xung không vượt ngưỡng và mức thấp kéo dài. Mô hình số không đo điện áp, độ dài dây, trễ thực, ngắt đa nhân hay Mbps.

## Trên bo

[main.c](main.c) chạy kiểm tra nối dây, HUST, dữ liệu nhị phân và truyền liên tục. Hai dây nối 18↔22 và 19↔23. L2 dùng [ternary.c](../implement/ternary.c) với 47 NOP, L1 dùng DDR. Không biên dịch thư mục `host` vào firmware.

Từ `src`, chạy `idf.py build` rồi `idf.py -p COM3 flash monitor`. Thay COM3 bằng cổng của bo. Xem [hướng dẫn đo](../../README.md) để tính tốc độ từ các khối 4.096 byte đã kiểm tra.
