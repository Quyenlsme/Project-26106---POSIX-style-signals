# Project 26106 — POSIX-style Signals trên xv6-riscv

Triển khai cơ chế tín hiệu kiểu POSIX (*POSIX-style signals*, nhóm đề tài **Processes, ★★**) trên nhân hệ điều hành **MIT xv6-riscv**.

---

## 1. Thành viên & Phân công Module

| Thành viên | Module phụ trách | Thành phần cốt lõi |
|---|---|---|
| **Phạm Lê Quyền** | Signal Sending & Delivery | `kkill()`, `sig_send()`, `sig_deliver()`, bitmask `pending_signals`, hành vi mặc định (`SIG_DFL`/`SIG_IGN`/`SIGKILL`), đánh thức tiến trình ngủ (`sleep_prepare_intr`), vòng đời `fork`/`exec`/`exit`, phân tích thứ tự khóa; kiểm thử `killtest` (`T1–T21`, 75 kiểm tra) |
| **Trần Việt Hưng** | Signal Handler & Context | `sys_sigaction()`, `sig_setup_frame()`, `sys_sigreturn()`, `struct sigframe`, `sigrestorer` (`naked`), căn lề stack 16-byte, bảo toàn 32 thanh ghi (kể cả `a0`), nested handlers LIFO, `sa_mask`; kiểm thử `regtest` (`REG-01..45`) |
| **Nguyễn Trung Kiên** | Masking, Timer, Shell `Ctrl+C` & CI | `sys_sigprocmask()`, `sig_sanitize()`, `sys_alarm()`, `sig_alarm_check()`, tương tác `pause()`, định tuyến `Ctrl+C → SIGINT` qua nhóm tiến trình nhẹ `pgid` (`fg_pgid`, `kkill_pgid`, `setfg`, `sh.c`); kiểm thử `sigtest`, `pausetest`, 3 demo, `./test-xv6.py signals` và GitHub Actions CI |

---

## 2. Phạm vi Chức năng & Giao diện Hệ thống

### 2.1. Tập tín hiệu hỗ trợ (`kernel/signal.h`)

| Tín hiệu | Số hiệu | Hành vi mặc định | Ghi chú |
|---|---:|---|---|
| `SIGHUP` | `1` | Kết thúc tiến trình (`-1`) | Hỗ trợ bắt / chặn / `SIG_IGN` |
| `SIGINT` | `2` | Kết thúc tiến trình (`-1`) | Kích hoạt bởi `Ctrl+C` (`0x03`) tới nhóm tiền cảnh `fg_pgid` |
| `SIGQUIT` | `3` | Kết thúc tiến trình (`-1`) | Hỗ trợ bắt / chặn / `SIG_IGN` |
| `SIGKILL` | `9` | Kết thúc tiến trình (`-1`) | **Không thể bắt, chặn hoặc bỏ qua** (`UNBLOCKABLE_MASK`) |
| `SIGUSR1` | `10` | Kết thúc tiến trình (`-1`) | Tín hiệu người dùng |
| `SIGUSR2` | `12` | Kết thúc tiến trình (`-1`) | Tín hiệu người dùng |
| `SIGALRM` | `14` | Kết thúc tiến trình (`-1`) | Kích hoạt khi deadline của `alarm()` hết hạn trên CPU 0 |
| `SIGTERM` | `15` | Kết thúc tiến trình (`-1`) | Tín hiệu mặc định của lệnh `kill <pid>` |

Mọi số hiệu ngoài `SUPPORTED_MASK` đều bị `kkill()`, `kkill_pgid()` và `sys_sigaction()` từ chối với mã lỗi `-1`.

### 2.2. Danh mục System Call Signal

| System call | Số hiệu | Prototype User (`user/user.h`) | Chức năng chính |
|---|---:|---|---|
| `kill` | `6` | `int kill(int pid, int sig);` | Gửi tín hiệu `sig` tới tiến trình `pid` |
| `pause` | `13` | `int pause(int n);` | Ngủ `n` ticks; bị ngắt sớm bởi tín hiệu có handler sẽ trả về `-1` |
| `sigaction` | `23` | `int sigaction(int sig, const struct sigaction *act, struct sigaction *oldact);` | Đăng ký handler / `SIG_DFL` / `SIG_IGN`, đọc lại cấu hình cũ (hỗ trợ `act == oldact`) |
| `sigreturn` | `24` | `int sigreturn(void);` | Khôi phục toàn bộ 32 thanh ghi CPU và mặt nạ tín hiệu từ `struct sigframe` trên user stack |
| `sigprocmask` | `25` | `int sigprocmask(int how, const unsigned int *set, unsigned int *oldset);` | Thao tác mặt nạ tín hiệu (`SIG_BLOCK`, `SIG_UNBLOCK`, `SIG_SETMASK`) |
| `alarm` | `26` | `int alarm(int ticks);` | Hẹn giờ one-shot gửi `SIGALRM` sau `ticks` nhịp; `alarm(0)` hủy hẹn giờ |
| `setfg` | `27` | `int setfg(int pid);` | Đặt nhóm tiền cảnh `fg_pgid` nhận `Ctrl+C`; `setfg(-1)` tách tiến trình chạy nền (`pgid = 0`) |

### 2.3. Các bất biến kỹ thuật & điểm khác biệt thiết kế đã chốt (D1–D6)

- **Giao tín hiệu duy nhất khi trở về user mode:** Không chạy handler user trong ngữ cảnh kernel hoặc ngắt phần cứng (`clockintr`, `consoleintr`). Signal được kiểm tra và dựng `sigframe` duy nhất tại `prepare_return() → sig_deliver()`.
- **Thứ tự khóa phân cấp không deadlock:** Luôn tuân thủ một chiều `wait_lock → p->lock`, `tickslock → p->lock`, `cons.lock → p->lock`, `pi->lock → p->lock`; không bao giờ giữ lồng hai `proc->lock`.
- **Thứ tự ưu tiên giao tín hiệu:** Khi nhiều tín hiệu cùng ở trạng thái `pending & ~blocked`, kernel giao theo số hiệu tăng dần (quyết định của nhóm nhằm đảm bảo tính xác định).
- **Vòng đời `fork()` và `exec()` (D6):**
  - `fork()`: con kế thừa `pgid`, `blocked_signals` và `sig_actions[]`; reset `pending_signals = 0` và `alarm_deadline = 0`.
  - `exec()`: reset handler tùy biến về `SIG_DFL`, giữ `SIG_IGN`, `pgid`, `blocked_signals`, `pending_signals`; **hủy `alarm_deadline = 0` dưới `p->lock`** *(chủ đích khác POSIX để tránh hẹn giờ của chương trình cũ bắn nhầm `SIGALRM` vào tiến trình mới)*.
- **Phạm vi không triển khai phần Stretch (Quy tắc 12):** Nhóm không triển khai `SIGSEGV` kèm fault address và semantics `EINTR`/`SA_RESTART` đầy đủ. Syscall đang chờ (`read`, `wait`, `pause`) bị signal có handler ngắt trả về `-1` (không có `errno`); lỗi trang user giữ nguyên cơ chế gốc của xv6.

---

## 3. Yêu cầu Môi trường & Hướng dẫn Build / Chạy QEMU

### 3.1. Công cụ cần thiết (Ubuntu / Debian Linux)

```bash
sudo apt-get update
sudo apt-get install -y gcc-riscv64-linux-gnu qemu-system-riscv clang-format bc python3
```

*(Hoặc sử dụng toolchain `riscv64-unknown-elf-gcc`; `Makefile` tự động nhận diện tiền tố toolchain có sẵn trên máy.)*

### 3.2. Biên dịch, định dạng code và khởi động xv6

```bash
# Kiểm tra / định dạng code theo .clang-format của repo
make fmt

# Biên dịch sạch kernel và filesystem image
make clean && make kernel/kernel fs.img

# Khởi động xv6 trên cấu hình 1 nhân hoặc 4 nhân
make qemu CPUS=1
make qemu CPUS=4
```

> **Thoát QEMU:** nhấn `Ctrl+A` rồi nhấn `X`. Phím `Ctrl+C` trong cửa sổ QEMU được chuyển trực tiếp vào xv6 để kiểm thử `SIGINT`.

---

## 4. Hướng dẫn Chạy Kiểm thử

### 4.1. Kiểm thử tự động từ máy host (cũng là bước chạy trên GitHub Actions CI)

```bash
# Bộ kiểm thử signal đầy đủ (AU-01..AU-05: 4 unit test, 3 demo, Ctrl+C đơn/nền/pipeline)
CPUS=1 ./test-xv6.py signals
CPUS=4 ./test-xv6.py signals

# Kiểm thử hồi quy toàn bộ xv6 gốc (full usertests không -q, hoặc -q để chạy nhanh)
CPUS=1 ./test-xv6.py usertests
CPUS=4 ./test-xv6.py usertests

# Kiểm thử phục hồi crash hệ thống tệp (log & orphan inodes)
./test-xv6.py crash
```

### 4.2. Chạy trực tiếp từng bộ unit test trong shell xv6 (`$ `)

| Lệnh trong xv6 | Phạm vi kiểm thử | Kết quả kỳ vọng |
|---|---|---|
| `killtest` | 21 nhóm / 75 kiểm tra (`DL-01..DL-22`, trừ `DL-11`): tham số `kill()`, `SIGKILL`, `SIG_DFL`/`SIG_IGN`, 500 vòng wakeup không mất tín hiệu, stress SMP, `ZOMBIE`, `SUPPORTED_MASK`, đánh thức từ timer, kill storm `fork`/`exit`, giữ pending/`SIG_IGN` qua `exec` | `=== Ket qua: 75 PASS, 0 FAIL ===` và `killtest: ALL PASSED` |
| `regtest` | 45 ca (`REG-01..REG-45` / `HD-01..HD-21`): `sigaction`, bảo toàn 32 thanh ghi (`s1–s11`, `t0–t6`, `a0–a7`), căn lề 16-byte, nested 2–3 tầng LIFO, `sa_mask`, alarm overrun, nested hai chiều `SIGALRM`/`SIGUSR1`, tràn user stack, `sa_handler`/`sa_restorer`/`sigframe` hỏng, 1.000 signal liên tiếp không lệch `sp` | Toàn bộ `REG-01..45 PASS` và `===== TEST COMPLETED =====` |
| `sigtest` | `MK-01..MK-07b`, `AL-01..AL-09`: `sigprocmask`, bất biến `SIGKILL`, biên con trỏ chưa map (`0xdeadbeef`, `0x7fff0000`), vắt biên trang `sbrk(0)`, aliasing `sigaction(&a, &a)`, `alarm(-1)`, `setfg(-2)`, độ chính xác tick `alarm(n)` ($n \in \{1,5,10,50\}$), hủy alarm qua `exec` | `ALL TESTS PASSED SUCCESSFULLY!` |
| `pausetest` | 12 kiểm tra (`PA-01..PA-06`): `pause(0)`, `SIGALRM`/`SIGUSR1` ngắt `pause`, `SIGALRM` bị block, `SIG_IGN`, chờ vô hạn `pause(0x7fffffff)` | `pausetest: ALL PASSED` |
| `usertests` | Bộ kiểm thử hồi quy gốc của MIT xv6-riscv (`RG-01`) | `ALL TESTS PASSED` |

---

## 5. Kịch bản Chạy 3 Chương trình Demo Bắt buộc

Khởi động xv6 bằng `make qemu CPUS=4` (hoặc `CPUS=1`), sau đó chạy lần lượt tại dấu nhắc `$ `:

### Demo 1 — Phím `Ctrl+C` (`user/ctrlc_demo.c`)

1. **Tại dấu nhắc shell:** nhấn `Ctrl+C` → màn hình in `^C` và dấu nhắc `$ ` mới, shell không thoát.
2. **Chế độ có handler `SIGINT`:**
   ```text
   $ ctrlc_demo
   [DEMO 1] PID <pid> running (press Ctrl+C to trigger SIGINT handler)...
   Running...
   ^C
   [DEMO 1] Caught Ctrl+C (SIGINT)! Cleaning up and exiting...
   $
   ```
3. **Chế độ mặc định `SIG_DFL`:**
   ```text
   $ ctrlc_demo dfl
   [DEMO 1] PID <pid> running with SIG_DFL (press Ctrl+C to terminate)...
   Running...
   ^C
   $
   ```
4. **Pipeline & cô lập tiến trình nền:**
   - Chạy `$ ctrlc_demo dfl | cat` hoặc `$ ctrlc_demo | cat` rồi nhấn `Ctrl+C` → toàn bộ nhóm tiến trình tiền cảnh nhận `SIGINT`, thoát sạch về `$ `, không còn tiến trình con mồ côi in `Running...`.
   - Chạy `$ ctrlc_demo dfl > bg.out &` rồi nhấn `Ctrl+C` (hoặc chạy `$ ctrlc_demo dfl > bg2.out & ; ctrlc_demo` rồi nhấn `Ctrl+C`) → tiến trình chạy nền vẫn tiếp tục ghi vào file, không bị ngắt nhầm.

### Demo 2 — Bộ hẹn giờ `alarm()` định kỳ (`user/alarm_demo.c`)

```text
$ alarm_demo
[DEMO 2] start at uptime=<t0>, period=10 ticks, rounds=5
[DEMO 2] SIGALRM #1 at uptime=<t1>
[DEMO 2] SIGALRM #2 at uptime=<t2>
[DEMO 2] SIGALRM #3 at uptime=<t3>
[DEMO 2] SIGALRM #4 at uptime=<t4>
[DEMO 2] SIGALRM #5 at uptime=<t5>
[DEMO 2] done: 5 alarms, pause interrupted 5 times, elapsed=50 ticks
```

### Demo 3 — Chặn, gộp Pending và Delivery sau Unblock (`user/mask_demo.c`)

```text
$ mask_demo
[DEMO 3] SIGUSR1 blocked
[DEMO 3] child sent SIGUSR1 x3; handler count=0 (expect 0)
[DEMO 3] working while signal is pending...
[DEMO 3] still count=0, now unblocking SIGUSR1
[DEMO 3] handler: caught SIGUSR1 (count=1)
[DEMO 3] after unblock: count=1 (expect 1, 3 sends coalesced)
```

---

## 6. Cấu trúc Tài liệu Kỹ thuật (`docs/`)

Toàn bộ tài liệu thiết kế, phân tích khóa và kiểm thử cốt lõi nằm trong thư mục `docs/`:

- [`docs/signal-design.md`](docs/signal-design.md): Đặc tả tổng thể, API/ABI chung, cấu trúc dữ liệu, quyết định D1–D6 và 12 quy tắc hệ thống.
- [`docs/signal-delivery.md`](docs/signal-delivery.md): Thiết kế gửi, lưu trữ pending, lựa chọn và phân phối tín hiệu (`DL-01..DL-22`).
- [`docs/signal-core-locking.md`](docs/signal-core-locking.md): Phân tích thứ tự khóa không deadlock (`wait_lock`, `cons.lock`, `tickslock` → `p->lock`), đóng khe lost-wakeup và chi phí đường timer.
- [`docs/signal-handler.md`](docs/signal-handler.md): Kiến trúc `sigframe` trên user stack, khôi phục 32 thanh ghi, `sigrestorer` và nested handlers (`HD-01..HD-21`).
- [`docs/signal-mask-alarm.md`](docs/signal-mask-alarm.md): Thiết kế `sigprocmask`, `alarm`, `pause` và định tuyến `Ctrl+C → SIGINT` qua `pgid` (`MK-01..MK-07b`, `AL-01..AL-09`, `PA-01..PA-06`).
- [`docs/test-plan.md`](docs/test-plan.md): Ma trận kiểm thử tổng thể toàn dự án và kịch bản chi tiết 3 demo.
- [`docs/logs/`](docs/logs/): Log hồi quy cuối (`killtest`, `regtest`, `sigtest`, `pausetest`, `usertests`, `./test-xv6.py signals`) trên `CPUS=1` và `CPUS=4`.
