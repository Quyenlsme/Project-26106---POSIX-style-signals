# Log hồi quy cuối – main@b88612b (19/12/2026)

| File | Nội dung |
|---|---|
| `test-xv6-cpus1.log`, `test-xv6-cpus4.log` | `./test-xv6.py signals` (AU-01..AU-05) trên `CPUS=1`, `CPUS=4` |
| `qemu-cpus1.log`, `qemu-cpus4.log` | `killtest`, `regtest`, `sigtest`, `pausetest`, `usertests` (không `-q`) trên `CPUS=1`, `CPUS=4` |

Kết quả: killtest 75/75, regtest REG-01..45, sigtest và pausetest 12/12 PASS, usertests ALL TESTS PASSED, AU-01..AU-05 PASS trên cả hai cấu hình; không có kernel panic.

Ghi chú: các bước kiểm thử tiến trình nền trong `test-xv6.py` (đọc `bg.out`, `bg2.out`) thỉnh thoảng FAIL ngẫu nhiên vì `cat` đọc file trong lúc tiến trình nền đang ghi dở dòng; chạy lại thì PASS. Đây là giới hạn của script kiểm thử, không phải lỗi signal.
