# Kiểm thử L9 Ternary

Từ `src`, chạy `python test/run.py` với Python 3 và GCC trong PATH. Lệnh kiểm tra giới hạn dòng trong `src`, biên dịch bằng GCC vào thư mục tạm rồi chạy 29 ca. Các tệp C dùng chú thích một dòng để dễ đếm. Không cần bo hoặc ESP-IDF cho bước này.

## Trên máy tính

[simulator.c](host/simulator.c) ghi lại mức GPIO từ vòng phát thật. Vòng nhận thật đọc lại các mẫu này và trả ACK qua đường mô phỏng. Bộ mô phỏng thay thanh ghi, thời gian, khóa FreeRTOS và hàm CRC32 ROM. [channel.c](host/channel.c) thay đổi dạng tín hiệu trước khi đọc. [cases.c](host/cases.c) kiểm tra kết quả.

| Trường hợp | Điều kiện đạt |
|---|---|
| Mất dây giữa khối | Hạ về L0, không nhận khối dở, dò lại sau khi nối và lên L9 |
| Mất 5 ACK cuối khối | Sau khi nối lại, khối trùng chỉ được tính một lần |
| DATA trễ một mẫu trên bốn | L9 đọc lại đúng, L8 phục hồi bằng truyền lại |
| Chu kỳ dao động 3 và 5 mẫu | Dữ liệu đúng ở cả L8 và L9 |
| Dây bị kéo thấp, xung yếu, mất cạnh | Từ chối dữ liệu lỗi và truyền lại thành công |
| Bit sai, lỗi liên tiếp, header hoặc ACK hỏng | CRC hoặc timeout phát hiện lỗi, khối đúng từng byte |
| Hai lần liên tiếp đảo cả hai dây | L9 từ chối cặp chuyển tiếp dành riêng (3,3) |
| SEQ và ID quay vòng, độ dài sát biên | Không mất hay lặp khối, không đưa byte đệm vào payload |
| 128 khối bị chèn lỗi xen kẽ | Hạ và tăng mức, đủ 128 khối theo thứ tự |

Suy giảm tín hiệu được giả lập bằng xung không vượt ngưỡng và mức thấp kéo dài. Mô hình số không đo điện áp, độ dài dây, trễ thực, ngắt đa nhân hay Mbps.

## Trên bo

[main.c](main.c) chạy kiểm tra nối dây, HUST, dữ liệu nhị phân và truyền liên tục. Hai dây nối 18↔22 và 19↔23. L9 dùng [ternary.c](../implement/ternary.c) với 47 NOP, L8 dùng DDR. Không biên dịch thư mục `host` vào firmware.

Từ `src`, chạy `idf.py build` rồi `idf.py -p COM3 flash monitor`. Thay COM3 bằng cổng của bo. Xem [hướng dẫn đo](../../README.md) để tính tốc độ từ các khối 4.096 byte đã kiểm tra.
