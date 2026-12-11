# Kế hoạch Kiểm thử Tổng thể: POSIX-style Signals trên xv6-riscv

* **Đề tài môn học:** Hệ điều hành — Đề tài 26106 (Processes, ★★)
* **Repository:** [Project-26106---POSIX-style-signals](https://github.com/Quyenlsme/Project-26106---POSIX-style-signals)
* **Thành viên:** Phạm Lê Quyền, Trần Việt Hưng, Nguyễn Trung Kiên
* **Mục tiêu:** Cung cấp ma trận kiểm thử toàn diện, quy trình thiết lập môi trường, và kịch bản nghiệm thu 3 yêu cầu demo cốt lõi của đề tài.

---

## 1. Môi trường và Quy tắc Kiểm thử

### 1.1. Cấu hình Môi trường
- **Môi trường mô phỏng:** QEMU emulator version 7.2+ trên kiến trúc `riscv64`.
- **Toolchain biên dịch:** `riscv64-unknown-elf-gcc` (hoặc `riscv64-linux-gnu-gcc`).
- **Cấu hình CPU:**
  - Cấu hình đơn lõi: `make qemu CPUS=1` (kiểm tra tính đúng đắn logic).
  - Cấu hình đa lõi: `make qemu CPUS=4` (kiểm tra tương tranh, đồng bộ hóa khóa và timer độc lập).

### 1.2. Tiêu chuẩn Báo cáo Kết quả (Strict PASS/FAIL)
Theo quy định tại `AGENTS.md`, một ca kiểm thử chỉ được đánh dấu là **PASS** khi:
1. Đã được chạy thực tế trên QEMU (không công nhận nếu chỉ mới biên dịch thành công).
2. Có nhật ký đầu ra (log thực tế) khớp 100% với kết quả mong đợi.
3. Không gây ra lỗi rò rỉ bộ nhớ, treo hệ thống hoặc kernel panic.
4. Định dạng báo cáo bắt buộc: **Mã Test $\to$ Thiết lập (Setup) $\to$ Hành động (Action) $\to$ Kỳ vọng (Expected) $\to$ Thực tế (Actual) $\to$ Kết luận (PASS/FAIL)**.

---

## 2. Ma trận Kiểm thử Chi tiết theo Module

### 2.1. Module Delivery & Sending — Phạm Lê Quyền (`DL-01` đến `DL-22`)

| Mã Test | Tình huống kiểm thử | Thiết lập & Hành động | Kết quả mong đợi | Trạng thái |
|---|---|---|---|---|
| **DL-01** | Gửi signal hợp lệ có handler | Đăng ký handler `SIGUSR1`, gọi `kill(pid, SIGUSR1)` | Handler thực thi thành công, tiến trình tiếp tục chạy | PASS — `killtest` T10 |
| **DL-02** | Signal bị blocked | Chặn `SIGUSR1`, gửi `SIGUSR1` | Handler chưa chạy; bit tồn tại trong `pending_signals` | PASS — `killtest` T7 |
| **DL-03** | Delivery sau khi unblock | Tiếp nối DL-02, gọi `sigprocmask(SIG_UNBLOCK)` | Handler kích hoạt ngay sau khi unblock | PASS — `killtest` T7 |
| **DL-04** | Gộp signal lặp lại | Chặn `SIGUSR1`, gửi 5 lần liên tiếp (từ chính mình và từ tiến trình khác), mở chặn | Handler chỉ chạy đúng 1 lần duy nhất | PASS — `killtest` T7 |
| **DL-05** | Thứ tự ưu tiên tín hiệu | Chặn cả hai, gửi `SIGUSR2` (12) rồi `SIGUSR1` (10), mở chặn cùng lúc | `SIGUSR1` (số hiệu nhỏ hơn) được delivery trước | PASS — `killtest` T8 |
| **DL-06** | Gửi tới PID không tồn tại | Gọi `kill(99999, SIGUSR1)`, `kill(0, …)`, `kill(-5, …)` | Syscall trả về `-1`, không ảnh hưởng kernel | PASS — `killtest` T2 |
| **DL-07** | Số hiệu signal không hợp lệ | Gọi `kill(pid, 0)`, `kill(pid, -1)`, `kill(pid, 32)`, `kill(pid, 1000)` | Syscall trả về `-1` | PASS — `killtest` T1 |
| **DL-08** | Hành vi mặc định `SIG_DFL` | Không đặt handler, gửi `SIGUSR1` / `SIGTERM` | Tiến trình kết thúc ngay lập tức với exit code -1 | PASS — `killtest` T5, T6 |
| **DL-09** | Bỏ qua tín hiệu `SIG_IGN` | Đặt `SIG_IGN` cho `SIGUSR1`, gửi cho chính mình và gửi khi đang chờ `read()` | Tín hiệu bị tiêu thụ, tiến trình không bị ngắt, `read()` vẫn nhận dữ liệu | PASS — `killtest` T9 |
| **DL-10** | Đánh thức tiến trình SLEEPING | Con chờ trên `read()` pipe, cha gửi `SIGKILL` / `SIGTERM` / `SIGUSR1` (có handler); lặp 500 vòng gửi đúng lúc con vừa vào `read()` | Con được đánh thức; `SIG_DFL` → thoát `-1`; có handler → `read()` trả `-1`, handler chạy, con chạy tiếp; 0 lần mất wakeup | PASS — `killtest` T4, T6, T10 |
| **DL-11** | Bắt ngắt Ctrl+C | Chương trình chạy lặp vô tận, nhấn Ctrl+C (tại prompt, có handler, `SIG_DFL`, tiến trình nền `&`) | `SIGINT` kích hoạt đúng tiến trình tiền cảnh; shell và tiến trình nền không bị kết thúc nhầm | PASS — `ctrlc_demo` & `./test-xv6.py signals` (`CPUS=1`, `CPUS=4`) |
| **DL-11b** | Ctrl+C cho pipeline (`pgid`) | Chạy `ctrlc_demo dfl \| cat`, `ctrlc_demo \| cat`, và `ctrlc_demo dfl > bg2.out & ; ctrlc_demo`, rồi nhấn Ctrl+C | Cả hai đầu pipe nhận `SIGINT`, không còn tiến trình mồ côi in `Running...`; tiến trình nền `&` không bị ảnh hưởng | PASS — `./test-xv6.py signals` (`CPUS=1`, `CPUS=4`) |
| **DL-12** | Signal bị chặn không ngắt syscall | Chặn `SIGUSR2`, tiến trình đang chờ `read()`, gửi `SIGUSR2` rồi ghi dữ liệu vào pipe | `read()` không bị ngắt, vẫn nhận đúng dữ liệu | PASS — `killtest` T12 |
| **DL-13** | Stress gửi signal đồng thời đa CPU | `CPUS=4`: 4 tiến trình × 200 `kill()` đồng thời vào 1 nạn nhân đang chặn; 4 tiến trình cùng `SIGKILL` 4 nạn nhân | Không mất bit pending (mỗi loại chạy handler đúng 1 lần), không panic / deadlock | PASS — `killtest` T11 |
| **DL-14** | Gửi signal tới tiến trình ZOMBIE | Con `exit(7)` ngay, cha chưa `wait`, gửi `kill(pid, SIGUSR1)` | `kill()` trả `-1`; `wait()` vẫn nhận đúng status `7` | PASS — `killtest` T13 |
| **DL-15** | SIGKILL khi đã chặn hết và đang `pause` | Con `sigprocmask(SIG_SETMASK, 0xFFFFFFFF)` rồi `pause(0x7fffffff)`; cha gửi `SIGKILL` | Mask thực tế không chứa `SIGKILL`; con kết thúc với status `-1`, không treo | PASS — `killtest` T14 |
| **DL-16** | Tự gửi signal có handler | Đăng ký handler `SIGUSR1`, gọi `kill(getpid(), SIGUSR1)` | Handler đã chạy xong ngay khi `kill()` trả về | PASS — `killtest` T15 |
| **DL-17** | Từ chối signal không được hỗ trợ | Gọi `kill(self, 5)`, `kill(self, 31)`; `kill(self, SIGUSR2)` khi `SIGUSR2` là `SIG_IGN`; con đang chờ `read()`, cha gửi `kill(pid, 5)` rồi ghi dữ liệu | Signal ngoài `SUPPORTED_MASK` trả `-1`, không bật bit pending, không đánh thức con; signal hỗ trợ (kể cả `SIG_IGN`) vẫn trả `0` | PASS — `killtest` T16 |
| **DL-18** | Hành vi mặc định của 7 signal | Với từng `SIGHUP`, `SIGINT`, `SIGQUIT`, `SIGUSR1`, `SIGUSR2`, `SIGALRM`, `SIGTERM`: con đặt `SIG_DFL`, bỏ chặn mọi signal, chờ `read()`; cha gửi signal | Cả 7 signal đều kết thúc con với status `-1` (đúng D5) | PASS — `killtest` T17 |
| **DL-19** | `SIGALRM` từ timer đánh thức tiến trình đang ngủ | Con đặt `alarm(5)` rồi ngủ trong `read()`, `wait()`, `pause(100)` với handler / `SIG_IGN` / đang chặn / `SIG_DFL` | Có handler → syscall trả `-1`, handler chạy 1 lần; `SIG_IGN`/chặn → `read()` không bị ngắt; `SIG_DFL` → con kết thúc `-1` | PASS — `killtest` T18 (`CPUS=1`, `CPUS=4`) |
| **DL-20** | Stress `alarm` + `kill` đồng thời đa CPU | 4 worker tự re-arm `alarm(1)` đủ 50 lần + 2 killer gửi `SIGUSR1` liên tục vào cả 4 worker | Mỗi worker đếm đủ 50 `SIGALRM`, nhận `SIGUSR1` ≥ 1 lần, không mất wakeup, không treo/panic | PASS — `killtest` T19 (`CPUS=1`, `CPUS=4`) |
| **DL-21** | `kill` dồn dập khi tiến trình đích `fork`/`exit` liên tục | Tiến trình đích bỏ qua `SIGUSR2`, lặp 300 lần `fork` → con `exit(i & 7)` → `wait` kiểm status; 3 killer liên tục `kill(pid, SIGUSR2)` vào dải 400 pid kể từ pid đích | Mọi `wait()` nhận đúng exit status; 300 vòng xong trong 1000 tick; tiến trình đích thoát bình thường; không panic | PASS — `killtest` T20 (`CPUS=1`, `CPUS=4`) |
| **DL-22** | Signal qua `exec` (D6) | Ca 1: chặn `SIGUSR1`, đăng ký handler, tự gửi `SIGUSR1` (pending) rồi `exec("killtest exec-helper")`. Ca 2: `SIGUSR2 = SIG_IGN` rồi `exec`, chương trình mới tự gửi `SIGUSR2` | Ca 1: mask vẫn chặn `SIGUSR1` sau `exec`; mở chặn → handler đã về `SIG_DFL` → kết thúc `-1`. Ca 2: `SIG_IGN` được giữ → vẫn sống, thoát `0` | PASS — `killtest` T21 (`CPUS=1`, `CPUS=4`) |

---

### 2.2. Module Handler & Context — Trần Việt Hưng (`HD-01` đến `HD-21`)

| Mã Test | Tình huống kiểm thử | Thiết lập & Hành động | Kết quả mong đợi | Trạng thái |
|---|---|---|---|---|
| **HD-01** | Đăng ký Handler hợp lệ | Gọi `sigaction` cài đặt handler cho `SIGUSR1`, đọc `oldact` | Đăng ký thành công, `oldact` nhận lại cấu hình cũ | PASS — `regtest` REG-01, REG-15, REG-22; `sigtest` T3.4 |
| **HD-02** | Từ chối can thiệp `SIGKILL` | Gọi `sigaction(SIGKILL, &act, 0)` | Trả về `-1`, handler của `SIGKILL` bất biến | PASS — `regtest` REG-11, REG-12; `sigtest` T3.2 |
| **HD-03** | Bảo toàn 100% thanh ghi CPU | Nạp magic values vào `s0-s11`, `t0-t6`, `a1-a7`, nhận signal | Sau khi handler và `sigreturn` xong, tất cả thanh ghi giữ nguyên giá trị | PASS — `regtest` REG-02 (s1-s11), REG-33 (t0-t6, a1-a7) |
| **HD-04** | Bảo toàn thanh ghi `a0` | Chương trình chính đang giữ giá trị `a0 = 0x12345678` | Sau `sigreturn()`, `a0` không bị mã return của syscall ghi đè | PASS — `regtest` REG-29 |
| **HD-05** | Khôi phục Program Counter | Đang thực hiện vòng lặp tính toán thì bị ngắt | Handler kết thúc, vòng lặp chạy tiếp đúng vị trí bị dừng | PASS — `regtest` REG-02, REG-29, REG-33 |
| **HD-06** | Khôi phục Signal Mask | Trước handler mask = M1; trong handler mask = M2 | Sau `sigreturn()`, mask được khôi phục chính xác về M1 | PASS — `regtest` REG-05 |
| **HD-07** | Nested Handlers 2 tầng | Handler `SIGUSR1` nhận tiếp `SIGUSR2` | Handler 2 chạy và unwind trước, sau đó Handler 1 hoàn tất | PASS — `regtest` REG-06 |
| **HD-08** | Chống đệ quy lặp cùng signal | Trong handler `SIGUSR1`, gửi lại chính `SIGUSR1` | Signal mới bị pending do tự động mask, không lồng đệ quy tràn stack | PASS — `regtest` REG-30 |
| **HD-09** | Xử lý Bad Stack Frame và kiểm tra biên Signal Frame | Gọi `sigreturn()` với con trỏ stack không căn lề, địa chỉ căn lề nằm ngoài `p->sz` hoặc frame vượt quá `p->sz` | Kernel gọi `kexit(-1)` diệt tiến trình an toàn, không panic | PASS — `regtest` REG-31, REG-45 |
| **HD-10** | Căn lề Stack 16-byte | Đọc giá trị thanh ghi `sp` ngay đầu hàm handler | `sp % 16 == 0` tuyệt đối theo RISC-V ABI | PASS — `regtest` REG-32 |
| **HD-11** | Nested Handlers 3 tầng | Handler `SIGUSR1` gửi tiếp `SIGUSR2`; Handler `SIGUSR2` gửi tiếp `SIGALRM` | Ba handler được thực thi đúng thứ tự lồng nhau; unwind theo LIFO; signal mask được khôi phục chính xác | PASS — `regtest` REG-34 |
| **HD-12** | User Stack không đủ chỗ chứa Signal Frame | Cố tình đặt `sp` tại vị trí không đủ không gian để kernel ghi `sigframe` | Tiến trình con kết thúc với trạng thái `-1`; kernel không panic | PASS — `regtest` REG-35 |
| **HD-13** | Burst / Multiple Pending Signals | Chặn `SIGUSR1`, `SIGUSR2`, `SIGALRM`, gửi theo thứ tự ngược rồi bỏ chặn | Cả ba signal được xử lý đúng một lần theo thứ tự số hiệu tăng dần; các thanh ghi `s1-s11` được bảo toàn | PASS — `regtest` REG-36 |
| **HD-14** | Sa_mask trì hoãn signal khác | Đăng ký handler `SIGUSR1` với `sa_mask` chứa `SIGUSR2`; gửi `SIGUSR2` trong khi handler `SIGUSR1` đang thực thi | `SIGUSR2` bị trì hoãn cho đến khi handler `SIGUSR1` kết thúc; sau đó handler `SIGUSR2` được thực thi | PASS — `regtest` REG-37 (`CPUS=1`, `CPUS=4`) |
| **HD-15** | Kiểm tra mask trong handler và khôi phục mask ban đầu | Thiết lập signal mask ban đầu, đăng ký handler và kiểm tra mask trong quá trình handler thực thi | Mask trong handler đúng theo cấu hình `sa_mask` và signal tự động bị chặn; sau `sigreturn`, mask ban đầu được khôi phục chính xác | PASS — `regtest` REG-38 (`CPUS=1`, `CPUS=4`) |
| **HD-16** | Re-arm SIGALRM và bảo toàn trạng thái CPU | Đăng ký handler `SIGALRM`, đặt alarm ban đầu; handler tự gọi lại `alarm()` cho đến đủ 5 lần; thực hiện tính toán và kiểm tra `s1-s11` | Handler được gọi đủ 5 lần; kết quả tính toán chính xác; các thanh ghi `s1-s11` được bảo toàn sau các lần xử lý signal | PASS — `regtest` REG-39 (`CPUS=1`, `CPUS=4`) |
| **HD-17** | Alarm overrun khi SIGALRM handler đang chạy | Handler gọi `alarm(1)` rồi chạy bận khoảng 3 ticks; lặp 10 lần | SIGALRM hết hạn trong handler được giữ pending do tự block; handler kế tiếp chỉ chạy sau `sigreturn()`, không đệ quy; độ sâu tối đa 1 và `sp` main không đổi | PASS — `regtest` REG-40 (`CPUS=1`, `CPUS=4`) |
| **HD-18** | SIGALRM lặp xen kẽ SIGUSR1 | SIGALRM re-arm 20 lần; tiến trình con gửi SIGUSR1 liên tục; kiểm tra nested hai chiều | Đủ 20 SIGALRM; nested hai chiều unwind LIFO; `s1-s11`, signal mask và `sp` main được bảo toàn | PASS — `regtest` REG-41 (`CPUS=1`, `CPUS=4`) |
| **HD-19** | Handler trỏ đến địa chỉ không được ánh xạ | Đăng ký `sa_handler` tại địa chỉ user không được ánh xạ và gửi `SIGUSR1` | Tiến trình kết thúc với status `-1`; kernel không panic | PASS — `regtest` REG-42 (`CPUS=1`, `CPUS=4`) |
| **HD-20** | Restorer trỏ đến địa chỉ không được ánh xạ | Handler hợp lệ ghi dấu xác nhận; `sa_restorer` trỏ đến địa chỉ user không được ánh xạ | Handler chạy, sau đó tiến trình kết thúc với status `-1`; kernel không panic | PASS — `regtest` REG-43 (`CPUS=1`, `CPUS=4`) |
| **HD-21** | Stress 1.000 signal liên tiếp và bảo toàn Context | Handler tự gửi lại `SIGUSR1` khi signal hiện tại đang bị block; kiểm tra đủ 1.000 lượt, độ sâu handler, stack pointer, mask và `s1-s11` | Đủ 1.000 lượt; không nested cùng signal; stack, mask và các thanh ghi được bảo toàn | PASS — `regtest` REG-44 (`CPUS=1`, `CPUS=4`) |

---

### 2.3. Module Masking, Alarm & Pause — Nguyễn Trung Kiên (`MK-01` đến `AL-09`, `PA-01` đến `PA-06`)

| Mã Test | Tình huống kiểm thử | Thiết lập & Hành động | Kết quả mong đợi | Trạng thái |
|---|---|---|---|---|
| **MK-01** | Chặn tín hiệu bằng `SIG_BLOCK` | Đăng ký handler `SIGUSR1`, gọi `sigprocmask(SIG_BLOCK)` | `SIGUSR1` bị chặn, gửi signal không kích hoạt handler | PASS — `sigtest` T1.1; `regtest` REG-04 |
| **MK-02** | Bỏ chặn bằng `SIG_UNBLOCK` | Tiếp nối MK-01, gửi signal, sau đó unblock | Handler được gọi thực thi ngay sau khi unblock | PASS — `sigtest` T1.4, T5; `regtest` REG-04 |
| **MK-03** | Thiết lập toàn bộ bằng `SIG_SETMASK`| Gọi `SETMASK` với tập bit mới | `blocked_signals` đổi chính xác theo mask mới | PASS — `regtest` REG-05, REG-20 |
| **MK-04** | Đọc mask cũ qua `oldset` | Gọi `sigprocmask` với `oldset` hợp lệ | Nhận đúng giá trị mask của trạng thái trước đó | PASS — `sigtest` T1.1, T1.2; `regtest` REG-04, REG-10 |
| **MK-05** | Ngăn chặn việc chặn `SIGKILL` | Cố tình truyền bit `SIGKILL` vào `set` | Bit `SIGKILL` bị `sig_sanitize` loại bỏ, không thể chặn | PASS — `sigtest` T1.3; `regtest` REG-09, REG-20 |
| **MK-06** | Tham số `how` không hợp lệ | Truyền `how = 99` | Syscall trả về `-1`, mask không bị biến đổi | PASS — `sigtest` T1.5; `regtest` REG-18 |
| **MK-07** | Con trỏ `set`/`oldset` rác | Truyền địa chỉ ngoài không gian tiến trình (`0xdeadbeef`) vào `set` và `oldset` | Syscall trả về `-1`, mask không bị biến đổi | PASS — `sigtest` T1.6 (`CPUS=1`, `CPUS=4`) |
| **MK-07b** | Biên con trỏ chưa map, vắt trang & aliasing `sigaction` | Truyền `0x7fff0000`, con trỏ vắt ngang biên `sbrk(0)` cho `sigprocmask`/`sigaction`; `alarm(-1)`; `sigaction(SIGUSR1, &a, &a)` | Mọi con trỏ lỗi và `alarm(-1)` trả `-1` không làm bẩn `oldact`/mask; `sigaction(&a, &a)` đổi action và trả `oldact` đúng | PASS — `sigtest` (`CPUS=1`, `CPUS=4`) |
| **AL-01** | Hẹn giờ cơ bản `alarm(n)` | Đặt handler `SIGALRM`, gọi `alarm(5)` | Handler được gọi sau khoảng 5 ticks | PASS — `sigtest` T2.1; `pausetest` PA-02; `alarm_demo` |
| **AL-02** | Hủy hẹn giờ qua `alarm(0)` | Gọi `alarm(50)`, sau đó gọi `alarm(0)` | Hủy thành công, không có `SIGALRM` nào kích hoạt | PASS — `sigtest` T2.3, T2.4; `alarm_demo` |
| **AL-03** | Ghi đè hẹn giờ cũ | Gọi `alarm(50)`, sau đó gọi `alarm(10)` | Trả về số tick còn lại của lần trước (~50), deadline mới = 10 | PASS — `sigtest` T2.2 |
| **AL-04** | Demo Periodic Timer (re-arm) | Trong handler `SIGALRM`, gọi lại `alarm(5)` | Handler được gọi đều đặn theo chu kỳ ~5 ticks | PASS — `alarm_demo` (5 chu kỳ 10 ticks) |
| **AL-05** | Kết hợp `alarm` và `sigprocmask` | Block `SIGALRM`, gọi `alarm(3)`, chờ 5 ticks | Alarm hết hạn, `SIGALRM` giữ pending; unblock thì handler chạy | PASS — `pausetest` PA-03 |
| **AL-06** | Độc lập đa CPU với Alarm | Chạy test alarm trên `CPUS=1` và `CPUS=4` | Tốc độ trôi deadline không bị phụ thuộc số lượng CPU | PASS — `sigtest`, `pausetest`, `alarm_demo` trên CPUS=1 và CPUS=4 |
| **AL-07** | Fork không thừa kế Alarm | Cha gọi `alarm(50)`, gọi `fork()` | Tiến trình con có `alarm_deadline == 0`, không bị kích hoạt nhầm | PASS — `sigtest` T2.6 |
| **AL-08** | Độ chính xác tick của `alarm(n)` | Đo `dt = uptime() - t0` với `n` ∈ `{1, 5, 10, 50}` ở cả chạy bận và `pause()` | Độ trễ `dt` nằm trong `[n, n+3]` ticks, không nổ sớm | PASS — `sigtest` T2.7 (`CPUS=1`, `CPUS=4`) |
| **AL-09** | Exec hủy Alarm đang chờ (khác POSIX theo D6) | Con đặt `alarm(3)` rồi `exec("sigtest", ...)` | Sau `exec()`, `alarm(0) == 0` và tiến trình không bị `SIGALRM` kết thúc | PASS — `sigtest` T2.8 (`CPUS=1`, `CPUS=4`) |
| **PA-01** | Gọi `pause(0)` | Gọi `pause(0)` | Trả về `0` ngay lập tức | PASS — `pausetest` PA-01 |
| **PA-02** | `SIGALRM` ngắt `pause` dài | Đặt handler, `alarm(5)`, gọi `pause(1000)` | Trả về `-1`, handler chạy 1 lần, thức dậy sớm | PASS — `pausetest` PA-02 |
| **PA-03** | `SIGALRM` bị block khi `pause` | Chặn `SIGALRM`, `alarm(3)`, gọi `pause(10)` | Trả về `0`, ngủ đủ 10 ticks; unblock xong handler chạy | PASS — `pausetest` PA-03 |
| **PA-04** | `SIG_IGN` không ngắt `pause` | Đặt `SIGUSR1 = SIG_IGN`, con gửi `SIGUSR1` lúc cha `pause(15)` | `pause` không bị ngắt, trả về `0` | PASS — `pausetest` PA-04 |
| **PA-05** | Tiến trình khác gửi signal ngắt `pause` | Đặt handler `SIGUSR1`, con gửi `SIGUSR1` lúc cha `pause(1000)` | Trả về `-1`, handler chạy 1 lần | PASS — `pausetest` PA-05 |
| **PA-06** | Mô phỏng chờ vô hạn | Đặt `alarm(5)`, gọi `pause(0x7fffffff)` | Thức dậy bởi `SIGALRM`, trả về `-1` | PASS — `pausetest` PA-06 |

---

### 2.4. Nhóm Tích hợp Chéo & Hồi quy Baseline (Integration & Regression)

| Mã Test | Tình huống kiểm thử | Thiết lập & Hành động | Kết quả mong đợi | Trạng thái |
|---|---|---|---|---|
| **IN-01** | Chu trình đầy đủ | `sigaction` + `sigprocmask` + `alarm` + `sigreturn` | Tất cả hoạt động trơn tru trong một tiến trình | PASS — `sigtest` T5; `regtest` REG-01..45 |
| **IN-02** | Alarm kích hoạt khi lồng | Đang chạy Handler `SIGUSR1`, timer `SIGALRM` hết hạn | Lồng tầng handler thứ 2 an toàn, unwind đúng thứ tự | PASS — `regtest` REG-34, REG-39, REG-41; `pausetest` PA-06 |
| **IN-03** | Fork thừa kế Action & Mask | Cha cài đặt handler và mask, sau đó `fork()` | Con nhận tín hiệu và thực thi đúng handler của cha | PASS — `regtest` REG-25, REG-26, REG-27 |
| **IN-04** | Exec reset Handler về DFL | Đăng ký handler, gọi `exec("ls", ...)` | Binary mới nhận signal sẽ xử lý theo `SIG_DFL` | PASS — `regtest` REG-28 |
| **RG-01** | Toàn bộ Usertests xv6 | Chạy lệnh `usertests` trên terminal QEMU | Toàn bộ các bài test gốc của xv6 đạt `ALL TESTS PASSED` | PASS — `usertests` đầy đủ đạt `ALL TESTS PASSED` trên cả `CPUS=1` và `CPUS=4` |
| **RG-02** | Stress Shell & Pipe | Chạy vòng lặp tạo tiến trình con và pipe liên tục | Hệ thống không cạn kiệt tài nguyên proc/stack | PASS — `killtest` T10 (500 vòng), T11, T19 & T20 (stress đa CPU) |

---

### 2.5. Nhóm Tự động hóa Kiểm thử & CI — Nguyễn Trung Kiên (`AU-01` đến `AU-05`)

| Mã Test | Tình huống kiểm thử | Thiết lập & Hành động | Kết quả mong đợi | Trạng thái |
|---|---|---|---|---|
| **AU-01** | Tự động hóa Unit tests | Script python chạy lần lượt `sigtest`, `pausetest`, `killtest`, `regtest` | Bắt kết quả ALL PASSED/0 FAIL, không panic/treo | PASS — `./test-xv6.py signals` (`CPUS=1`, `CPUS=4`) |
| **AU-02** | Tự động hóa 2 Demo | Script chạy `alarm_demo` và `mask_demo` | Bắt đúng output `5 alarms` và `after unblock: count=1` | PASS — `./test-xv6.py signals` (`CPUS=1`, `CPUS=4`) |
| **AU-03** | Tự động hóa DL-11 (Ctrl-C) | Script inject byte `0x03` qua stdin QEMU vào: shell prompt, `ctrlc_demo` (handler), `ctrlc_demo dfl`, và tiến trình chạy nền (`&`) | Shell sống, handler bắt đúng, DFL kết thúc tiến trình, tiến trình nền không bị kết thúc nhầm | PASS — `./test-xv6.py signals` (`CPUS=1`, `CPUS=4`) |
| **AU-04** | Chặn PASS giả & phát hiện `FAIL`/`panic:` | `QEMU.monitor_since()` chỉ quét output mới và dừng ngay khi gặp `[FAIL]`, `REG-XX FAIL`, `N FAIL` (`N >= 1`) hoặc `panic:` | Một ca `FAIL` cố ý làm `./test-xv6.py signals` trả về mã lỗi khác 0 ngay lập tức | PASS — `./test-xv6.py signals` (`CPUS=1`, `CPUS=4`) |
| **AU-05** | Tự động hóa Ctrl-C pipeline (`DL-11b`) & CI đa CPU | Inject `0x03` vào `ctrlc_demo dfl \| cat`, `ctrlc_demo \| cat`, và `bg & ; fg`; chạy trên CI ở cả `CPUS=1` và `CPUS=4` | Không còn tiến trình mồ côi sau pipeline; handler in `Caught Ctrl+C`; nền `&` trong danh sách vẫn sống | PASS — `./test-xv6.py signals` (`CPUS=1`, `CPUS=4`) |

---

## 3. Kịch bản Thực hiện 3 Yêu cầu Demo Cốt lõi

### Demo 1: Bắt phím `Ctrl+C` ngắt tiến trình lặp vô tận
- **Chương trình user:** `user/ctrlc_demo.c`
- **Kịch bản:**
  - Chế độ có handler (`$ ctrlc_demo`): tiến trình in `Running...` mỗi 10 ticks. Người dùng nhấn `Ctrl+C`:
    - Bàn phím gửi ngắt $\to$ Kernel in `^C` và định tuyến `SIGINT` tới tiến trình tiền cảnh.
    - Handler in `[DEMO 1] Caught Ctrl+C (SIGINT)! Cleaning up and exiting...` và tiến trình thoát sạch (`exit(0)`), quay lại dấu nhắc `$ `.
  - Chế độ mặc định (`$ ctrlc_demo dfl`): giữ `SIG_DFL`; nhấn `Ctrl+C` làm tiến trình bị kết thúc ngay, quay lại dấu nhắc `$ `.
  - Tại dấu nhắc shell (`fg_pgid == 0`): nhấn `Ctrl+C` in `^C`, xóa ký tự gõ dở, in lại `$ ` và **không** làm thoát shell.
  - Tiến trình chạy nền (`$ ctrlc_demo dfl > bg.out &`): nhấn `Ctrl+C` không gửi `SIGINT` nhầm vào tiến trình nền, tiến trình nền vẫn tiếp tục chạy.
  - Pipeline (`$ ctrlc_demo dfl | cat` và `$ ctrlc_demo | cat`): nhấn `Ctrl+C` gửi `SIGINT` tới toàn bộ nhóm tiến trình tiền cảnh (`pgid`), không để lại tiến trình con mồ côi chạy ngầm.

### Demo 2: Timer `alarm()` chạy tuần hoàn (Periodic Timer)
- **Chương trình user:** `user/alarm_demo.c`
- **Kịch bản:** Tiến trình gọi `alarm(10)` (`PERIOD = 10` ticks, `ROUNDS = 5`) và chờ trong vòng lặp `pause(PERIOD * 3)`:
  - Khi hết hạn, handler `on_alarm` của `SIGALRM` được kích hoạt, in `[DEMO 2] SIGALRM #<fired> at uptime=<t>`.
  - Bên trong handler, nếu `fired < ROUNDS` thì gọi lại `alarm(10)` (re-arm).
  - Chương trình lặp đủ 5 lần rồi kết thúc, in `[DEMO 2] done: 5 alarms, pause interrupted <n> times, elapsed=<dt> ticks`.

### Demo 3: Tín hiệu bị Chặn được Delivery ngay sau khi Unblock
- **Chương trình user:** `user/mask_demo.c`
- **Kịch bản:**
  - Tiến trình cha gọi `sigprocmask(SIG_BLOCK, &set, 0)` chặn `SIGUSR1` và in `[DEMO 3] SIGUSR1 blocked`.
  - Tiến trình con gửi `kill(me, SIGUSR1)` 3 lần cho cha rồi thoát.
  - Cha kiểm tra handler **chưa chạy** (`handler count=0 (expect 0)`), thực hiện `pause(10)` trong lúc signal đang pending (`still count=0`).
  - Cha gọi `sigprocmask(SIG_UNBLOCK, &set, 0)`: ngay khi trả về user mode, handler kích hoạt 1 lần (3 lần gửi được gộp bit) và in `[DEMO 3] handler: caught SIGUSR1 (count=1)`, sau đó in `[DEMO 3] after unblock: count=1 (expect 1, 3 sends coalesced)`.

