# Tích hợp Nhánh Tham chiếu & Báo cáo Module Signal Handler

* **Dự án:** Hệ điều hành — Đề tài 26106: POSIX-style Signals trên xv6-riscv
* **Người thực hiện:** Trần Việt Hưng
* **Phần phụ trách:** Signal Handler (`sigaction`, `sigframe`, `sigreturn`)

---

## 1. Thông báo gửi nhóm về nhánh `fix/test20-timeout-w8`

### 1.1. Vì sao cần sửa?
Nhánh `origin/fix/test20-timeout-w8` (commit `8518885`, tạo từ `main@ab62992`, không sửa code kernel) dùng để xử lý 2 lỗi khiến test tự động trên 1 CPU (`CPUS=1`) dễ bị quá giờ:
1. **Giảm số vòng của Test 20 (`user/killtest.c`):** Trước đây chạy 300 vòng trên `CPUS=1` mất tới ~900/1000 ticks, rất dễ bị fail ngẫu nhiên trên CI. Giảm xuống 100 vòng giúp `CPUS=1` chỉ mất **87 ticks** (và `CPUS=4` mất **8 ticks**), vẫn chạy đủ **75/75 PASS**.
2. **Tăng thời gian chờ của `killtest` (`test-xv6.py`):** Trên `CPUS=1`, toàn bộ `killtest` chạy mất gần 60 giây, sát mức giới hạn `60` giây cũ nên dễ báo lỗi oan. Tăng lên `180` giây để test chạy ổn định.

### 1.2. Kết quả đã chạy thử
| Kiểm tra | `CPUS=1` | `CPUS=4` |
|---|---|---|
| `make fmt` & build sạch | Đạt | Đạt |
| `./test-xv6.py signals` (`AU-01..AU-05`) | Đạt hết | Đạt hết |
| `killtest` Test 20 (`100` vòng) | 87 ticks (`75/75 PASS`) | 8 ticks (`75/75 PASS`) |
| `./test-xv6.py -q usertests` | Đạt hết | Đạt hết |

### 1.3. Quyền và Kiên cần làm gì?
Không gộp thẳng nhánh `fix/test20-timeout-w8` vào `main`. Mọi người lấy đúng phần file của mình để tạo PR riêng:
- **Quyền (`fix/killtest-t20-w8`):** Lấy `user/killtest.c`, `docs/test-plan.md`, `docs/signal-delivery.md`, `docs/signal-core-locking.md` từ `origin/fix/test20-timeout-w8`. Chạy lại `killtest` (`CPUS=1`, `CPUS=4`) và `usertests -q`, rồi mở PR gắn **Hưng review**.
- **Kiên (`fix/ci-timeout-w8`):** Lấy `test-xv6.py` từ `origin/fix/test20-timeout-w8`. Chạy lại `./test-xv6.py signals` (`CPUS=1`, `CPUS=4`), rồi mở PR gắn **Quyền review**.

---

## 2. Tóm tắt phần Signal Handler

### 2.1. Đăng ký hàm xử lý (`sigaction`) và gói lưu trạng thái (`sigframe`)
- **`sys_sigaction()` (`kernel/sysproc.c:118`):** Cho phép chương trình cài đặt hàm xử lý signal (`sa_handler`), danh sách signal muốn chặn tạm trong lúc hàm chạy (`sa_mask`), và địa chỉ hàm quay về (`sa_restorer`). Không cho sửa `SIGKILL` hay các signal không hỗ trợ (trả về `-1`).
- **`struct sigframe` (`kernel/proc.h`):** Lưu lại bản sao toàn bộ 32 thanh ghi CPU (`saved_tf`) và danh sách signal đang chặn (`saved_mask`) ngay trước khi nhảy vào handler.

### 2.2. Chuẩn bị nhảy vào handler (`sig_setup_frame`)
Trước khi kernel trả CPU về user mode (`kernel/trap.c:103`):
1. Lùi con trỏ ngăn xếp `sp` xuống để lấy chỗ lưu `sigframe` và căn chia hết cho 16 byte.
2. Ghi `sigframe` vào ngăn xếp của chương trình (user stack).
3. Đặt `a0 = sig` (truyền số hiệu signal cho handler), `ra = sa_restorer` (để handler chạy xong tự nhảy về gọi `sigreturn`), `epc = sa_handler` (địa chỉ bắt đầu của handler).
4. Tạm thời chặn thêm `sa_mask` và chính signal đang chạy để tránh bị ngắt chồng chéo sai cách.

### 2.3. Quay lại chương trình chính (`sys_sigreturn`)
Khi handler chạy xong và gọi `sigreturn()` (`kernel/sysproc.c:162`):
1. Kiểm tra `sp` có chia hết cho 16, nằm trong vùng nhớ hợp lệ `[0, p->sz)` và đọc được dữ liệu hay không. Nếu sai hoặc bị giả mạo → kết thúc tiến trình với `-1`, không làm treo hay sập kernel.
2. Chép lại 32 thanh ghi từ `saved_tf` (nhưng giữ nguyên các biến hệ thống `kernel_satp`, `kernel_sp`, `kernel_trap`, `kernel_hartid`) và khôi phục lại `saved_mask`.
3. Trong `kernel/syscall.c`, bỏ qua bước ghi giá trị trả về vào `a0` riêng cho `SYS_sigreturn` để không làm mất giá trị `a0` cũ của chương trình chính.

### 2.4. Chạy handler lồng nhau & xử lý lỗi
- **Lồng nhau (Nested):** Mỗi lần có signal mới chen vào handler cũ, kernel lại đặt thêm một `sigframe` lên trên ngăn xếp. Khi kết thúc, handler trong cùng thoát ra trước, trả lại đúng trạng thái cho handler bên ngoài (vào sau ra trước).
- **Tràn ngăn xếp & địa chỉ lỗi:** Ngăn xếp user chỉ có 1 trang (`USERSTACK = 1`, 4096 byte). Nếu hết chỗ đặt `sigframe`, hoặc nếu `sa_handler` / `sa_restorer` trỏ vào vùng nhớ lỗi, tiến trình sẽ bị dừng sạch với mã `-1`, kernel vẫn an toàn.

### 2.5. Kết quả kiểm thử (`user/regtest.c` — `REG-01..45`)
Cả 45 bài test (`HD-01..HD-21`) đều **PASS** trên `CPUS=1` và `CPUS=4`:
- **`REG-01..25`:** Đăng ký `sigaction`, giữ nguyên 32 thanh ghi (kể cả `a0`), căn lề stack 16 byte, chặn sửa `SIGKILL`.
- **`REG-26..36`:** Handler lồng nhau 2–3 tầng, `sa_mask`, không bị đệ quy vô tận cùng signal, tràn user stack.
- **`REG-37..41`:** `SIGALRM` lặp liên tục, lồng nhau 2 chiều giữa `SIGALRM` và `SIGUSR1`.
- **`REG-42..45`:** `sa_handler` hỏng, `sa_restorer` hỏng, gửi 1.000 signal liên tiếp không lệch `sp`, và gọi `sigreturn()` với khung giả mạo.
