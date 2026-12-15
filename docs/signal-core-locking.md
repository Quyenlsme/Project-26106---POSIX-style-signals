# Phân tích Locking & Đồng bộ hóa đa lõi — Signal Core

* **Dự án:** 26106 — POSIX-style signals trên xv6-riscv
* **Module:** Signal Core (`kill`, `sig_send`, `sig_deliver`, `sig_interrupted`, `sleep_prepare_intr`)
* **Người viết:** Phạm Lê Quyền
* **Phạm vi code:** `kernel/proc.c`, `kernel/proc.h`, `kernel/trap.c`, `kernel/exec.c`, `kernel/console.c`, `kernel/pipe.c`, `kernel/sysproc.c`

---

## 1. Ai đọc / ghi trường nào

Mấu chốt của thiết kế: **chỉ `pending_signals`, `killed`, `chan`, `state`, `alarm_deadline` và `pgid` bị CPU khác chạm vào**. Các trường còn lại chỉ do chính tiến trình sở hữu đọc/ghi (trong syscall hoặc trên đường trở về user của chính nó).

| Trường trong `struct proc` | Ghi bởi | Đọc bởi | Bị CPU khác truy cập? | Bảo vệ |
|---|---|---|---|---|
| `pending_signals` | `sig_send()` (người gửi, CPU bất kỳ); `sig_deliver()` xóa bit (chủ) | `sig_deliver()`, `sig_deliverable_locked()` (chủ) | **Có** | `p->lock` ở mọi chỗ ✅ |
| `killed` | `kkill()`/`kkill_pgid()` khi `SIGKILL`, `setkilled()` | `killed()`, `sig_deliverable_locked()`, `sig_deliver()` | **Có** | `p->lock` ở mọi chỗ ✅ |
| `chan` | `sleep_prepare()`, `sleep_prepare_intr()` (chủ); `wakeup()`, `sig_send()`, `kkill()` xóa về 0 (CPU bất kỳ) | `sleep()`, `wakeup()` | **Có** | `p->lock` ✅ |
| `state` (SLEEPING → RUNNABLE) | `sig_send()`, `kkill()`, `wakeup()`, scheduler | scheduler, `sleep()` | **Có** | `p->lock` ✅ |
| `alarm_deadline` | `sys_alarm()`, `kexec()` (chủ); `sig_alarm_check()` (timer trên CPU 0) | `sys_alarm()`, `sig_alarm_check()` | **Có** | `p->lock` ở mọi chỗ ✅ |
| `pgid` | `proc_setpgid()`, `proc_detach_pgid()`, `kfork()`, `allocproc()`, `freeproc()` | `kkill_pgid()`, `kfork()` | **Có** | `p->lock` ở mọi chỗ ✅ |
| `blocked_signals` | `sys_sigprocmask()`, `sig_setup_frame()`, `sys_sigreturn()` (đều là chủ) | `sig_deliver()`, `sig_deliverable_locked()`, `kfork()` (đều là chủ) | Không | Không cần khóa — chỉ một luồng thực thi |
| `sig_actions[]` | `sys_sigaction()`, `kexec()` (chủ) | `sig_deliver()`, `sig_deliverable_locked()`, `kfork()` (chủ) | Không | Không cần khóa |

**Kết luận:** mọi trường bị chia sẻ giữa các CPU đều được đọc/ghi dưới `p->lock`. `blocked_signals` và `sig_actions[]` không có tranh chấp vì một tiến trình chỉ chạy trên một CPU tại một thời điểm và không có CPU nào khác truy cập vào chúng. Trong `kernel/proc.h`, nhóm trường private (`blocked_signals`, `sig_actions[]`) được tách rõ khỏi nhóm cần `p->lock` (`pending_signals`, `alarm_deadline`, `pgid`).

---

## 2. Tính nguyên tử khi gửi signal

```c
// kkill(): giữ p->lock suốt quá trình tìm + ghi
acquire(&p->lock);
if (p->pid == pid && p->state != UNUSED && p->state != ZOMBIE) {
    sig_send(p, sig);   // pending |= bit; p->chan = 0; SLEEPING -> RUNNABLE
    release(&p->lock);
```

* `pending_signals |= bit` là read-modify-write; nếu hai CPU cùng gửi mà không khóa có thể **mất bit**. Vì cả `sig_send()` lẫn chỗ xóa bit trong `sig_deliver()` đều nằm trong `p->lock`, không bit nào bị mất (kiểm chứng: Test 11 — 4 CPU × 200 `kill` đồng thời).
* Kiểm tra `pid`/`state` cùng vùng khóa với việc ghi bit ⇒ không có cửa sổ "pid vừa bị tái sử dụng / tiến trình vừa thành ZOMBIE".
* **Gộp signal (coalescing):** `pending_signals` là bitmask nên gửi N lần cùng một signal khi đang bị chặn chỉ để lại 1 bit ⇒ handler chạy đúng 1 lần (Test 7).

---

## 3. Thứ tự khóa (chống deadlock)

Mọi chỗ giữ hai khóa cùng lúc đều theo **cùng một chiều: khóa điều kiện → `p->lock`**. Không có chỗ nào lấy `p->lock` rồi mới lấy khóa khác.

| Đường code | Thứ tự |
|---|---|
| `piperead` → `sig_interrupted()`, `sleep_prepare_intr()` | `pi->lock` → `p->lock` |
| `consoleread` → `sig_interrupted()`, `sleep_prepare_intr()` | `cons.lock` → `p->lock` |
| `kwait` → `sig_interrupted()`, `sleep_prepare_intr()` | `wait_lock` → `p->lock` |
| `sys_pause` → `sig_interrupted()`, `sleep_prepare_intr()` | `tickslock` → `p->lock` |
| `sleep_prepare()` (gốc), `wakeup()` | khóa điều kiện → `p->lock` |
| `sleep()` | chỉ `p->lock` (khóa điều kiện đã được nhả trước đó) |
| `clockintr` → `sig_alarm_check` | `tickslock` được **nhả trước**, rồi mới lấy từng `p->lock` |
| `sys_alarm` | đọc `ticks` dưới `tickslock`, **nhả**, rồi lấy `p->lock` |
| `kkill` | chỉ giữ 1 `p->lock` tại một thời điểm |

`kfork()` cố ý **không** lấy `p->lock` của cha khi đang giữ `np->lock`; việc sao chép `blocked_signals`/`sig_actions` của cha an toàn vì đó là trường riêng của chính tiến trình đang gọi `fork` (§1).

---

## 4. Lost wakeup & các rủi ro còn lại

### 4.1. Chống lost wakeup trong vòng chờ

Bản xv6 này ngủ theo hai bước: `sleep_prepare(chan)` đặt `p->chan`, nhả khóa điều kiện, rồi `sleep()` chỉ ngủ nếu `p->chan != 0`. `wakeup()` báo sự kiện bằng cách xóa `p->chan = 0`. Vòng chờ có signal:

```
(1) sig_interrupted(p) == 0 ?     -- dưới khóa điều kiện
(2) sleep_prepare(chan)           -- p->chan = chan
    release(khóa điều kiện)
(3) sleep()                       -- ngủ nếu p->chan != 0
```

| Khe | Hiện tượng | Cơ chế xử lý |
|---|---|---|
| Signal đến giữa (2) và (3) | Tiến trình đang `RUNNING`, `p->chan` ≠ 0 ⇒ ngủ dù có signal | `sig_send()`/`kkill()` xóa `p->chan = 0` |
| Signal đến giữa (1) và (2) | `sig_send()` xóa `p->chan` nhưng (2) gán lại ⇒ ngủ dù có signal | `sleep_prepare_intr(chan)`: kiểm tra signal **và** đặt `p->chan` trong **cùng một lần giữ `p->lock`** |

Vì `sig_send()` cũng cần `p->lock`, nó chỉ có thể chạy **trước** bước nguyên tử (bị phát hiện ⇒ không đặt `chan`, vòng lặp trả `-1`) hoặc **sau** (xóa `chan` ⇒ `sleep()` không ngủ). Không còn khe mất đánh thức.

**Kiểm chứng bằng chèn trễ (fault injection)** giữa (1) và (2) trong `piperead`, 300 vòng trên `CPUS=4`:

| Cấu hình thử nghiệm (có chèn trễ) | Mất wakeup |
|---|---|
| Chỉ có `p->chan = 0` | 7 / 300 |
| Có `sleep_prepare_intr()` | 0 / 300 |

### 4.2. Các nguyên tắc đồng bộ hóa bổ sung
* **`sig_deliver()` kiểm tra `killed`:** Đọc qua `killed(p)` dưới `p->lock` (`kernel/trap.c`).
* **`kexec()` hủy `alarm_deadline`:** Đặt `p->alarm_deadline = 0` dưới `p->lock` (`kernel/exec.c`) để tránh data race với `sig_alarm_check()` trên CPU 0.
* **Phân nhóm trường trong `kernel/proc.h`:** Tách riêng nhóm private (`blocked_signals`, `sig_actions[]`) và nhóm bảo vệ bởi `p->lock` (`pending_signals`, `alarm_deadline`, `pgid`).

---

## 5. Bằng chứng kiểm thử

`user/killtest.c` — 21 nhóm / 75 kiểm tra (`DL-01` đến `DL-22`, trừ `DL-11` ở `ctrlc_demo`):

| Test | Nội dung | Mã |
|---|---|---|
| 1–2 | `kill` với sig / pid không hợp lệ trả `-1` | DL-07, DL-06 |
| 3–4 | `SIGKILL` kết thúc tiến trình đang chạy / đang ngủ | DL-10 |
| 5–6 | `SIG_DFL` kết thúc tiến trình; `SIGTERM` đánh thức tiến trình ngủ trên `read` | DL-08, DL-10 |
| 7 | Gửi 5 `SIGUSR1` khi bị chặn (từ chính mình và từ tiến trình khác) → mở chặn, handler chạy **đúng 1 lần** | DL-04 |
| 8 | Chặn cả hai, gửi `SIGUSR2` rồi `SIGUSR1`, mở chặn → `SIGUSR1` chạy trước | DL-05 |
| 9 | `SIG_IGN`: tiến trình không bị kết thúc, `read()` đang chờ không bị ngắt | DL-09 |
| 10 | Signal có handler ngắt `read()`: trả `-1`, handler chạy, tiến trình sống; 500 vòng gửi đúng lúc vào `read()` → **0 lần mất wakeup** | DL-10 |
| 11 | 4 tiến trình × 200 `kill` đồng thời → không mất bit; 4 tiến trình cùng `SIGKILL` 4 nạn nhân → không panic/deadlock | DL-13 |
| 12 | Signal đang bị chặn **không** ngắt `read()` | DL-12 |
| 13 | Gửi signal tới tiến trình `ZOMBIE` trả `-1`; `wait()` nhận đúng status | DL-14 |
| 14 | `SIGKILL` vẫn kết thúc tiến trình đã chặn hết signal và đang `pause()` | DL-15 |
| 15 | Tự gửi signal có handler: handler chạy xong ngay khi `kill()` trả về | DL-16 |
| 16 | Từ chối signal ngoài `SUPPORTED_MASK` (`5`, `31`), không đánh thức nhầm tiến trình đang ngủ | DL-17 |
| 17 | Hành vi mặc định (`SIG_DFL`) của cả 7 signal đều kết thúc tiến trình với status `-1` | DL-18 |
| 18 | `SIGALRM` sinh từ ngắt timer đánh thức đúng `read()`/`wait()`/`pause()` (có handler), không ngắt khi `SIG_IGN`/chặn, kết thúc `-1` khi `SIG_DFL` | DL-19 |
| 19 | Stress 4 worker re-arm `alarm(1)` × 50 vòng + 2 killer gửi `SIGUSR1` liên tục trên đa CPU: đủ 50 `SIGALRM`, không mất wakeup, không treo | DL-20 |
| 20 | 3 killer gửi `SIGUSR2` vào dải 400 pid trong khi tiến trình đích `fork`/`exit` 300 lần: `kill()` trúng tiến trình ở mọi trạng thái (đang tạo, đang chạy, `ZOMBIE`, đã giải phóng) mà không panic, mọi `wait()` đúng status | DL-21 |
| 21 | Signal qua `exec`: mask và pending giữ, handler về `SIG_DFL`, `SIG_IGN` giữ | DL-22 |

| Cấu hình | `killtest` | `sigtest` | `pausetest` | `regtest` | `usertests` |
|---|---|---|---|---|---|
| `CPUS=1` | 75/75 PASS | ALL PASSED | 12/12 PASS | REG-01..45 PASS | ALL TESTS PASSED |
| `CPUS=4` | 75/75 PASS | ALL PASSED | 12/12 PASS | REG-01..45 PASS | ALL TESTS PASSED |

---

## 6. Lock order cho Ctrl-C → SIGINT và nhóm tiến trình `pgid`

Đường đi khi người dùng nhấn Ctrl-C:

```
UART interrupt → devintr() → uartintr() → consoleintr(0x03)
    acquire(&cons.lock)
    in "^C", bỏ dòng đang gõ dở (cons.e = cons.w)
    if (fg_pgid > 0) kkill_pgid(fg_pgid, SIGINT)
        └─ với từng proc[0..NPROC-1]: acquire(&p->lock) … nếu p->pgid == fg_pgid gọi sig_send() … release(&p->lock)
    release(&cons.lock)
```

### 6.1. Mọi chỗ lấy `cons.lock`

| Hàm | Đang giữ khóa nào trước khi lấy `cons.lock` | Lấy thêm khóa nào khi đang giữ `cons.lock` |
|---|---|---|
| `consoleintr()` (ngắt UART) | không | `p->lock` (qua `kkill_pgid` → `sig_send`) |
| `consoleread()` (syscall `read`) | không | `p->lock` (qua `sig_interrupted`, `sleep_prepare_intr`) |
| `console_setfg()` (syscall `setfg`) | không | `p->lock` (qua `proc_setpgid` khi `pid > 0`) |

Ngoài ra `sys_setfg(-1)` (`proc_detach_pgid`) và `kfork()` chỉ lấy riêng `p->lock` (không lấy `cons.lock` và không bao giờ giữ đồng thời hai `proc->lock`). Không có đường code nào **đang giữ `p->lock` rồi mới lấy `cons.lock`**: `sig_send()`, `sleep()`, `sched()`, `procdump()` đều không đụng tới `cons.lock`. Vì vậy thứ tự khóa trong toàn hệ thống luôn là **`cons.lock → p->lock`**, cùng chiều với các khóa điều kiện khác ở §3 ⇒ **không thể xảy ra deadlock**.

### 6.2. Gọi `kkill_pgid()` từ ngữ cảnh ngắt có an toàn không

* `kkill_pgid()` và `sig_send()` **chỉ dùng spinlock** (`p->lock`) và **không gọi `sleep()`**: chỉ ghi bit pending, xóa `p->chan`, đổi `SLEEPING → RUNNABLE`. Đây đúng là các thao tác được phép làm trong trình xử lý ngắt.
* **Cùng một CPU:** `acquire()` gọi `push_off()` tắt ngắt trên CPU đó. Khi một CPU đang giữ `p->lock` (trong syscall `kill`, `setfg`, `sleep()`…), ngắt UART không thể chen vào **trên chính CPU đó** để gọi `consoleintr()` → không có chuyện CPU tự chờ khóa của chính mình.
* **Khác CPU:** CPU A đang chạy `consoleintr()` giữ `cons.lock` và chờ `p->lock` mà CPU B đang giữ. CPU B chỉ giữ `p->lock` trong các đoạn ngắn không bao giờ chờ `cons.lock` (§6.1) → B nhả khóa, A chạy tiếp.
* `consoleintr()` giữ `cons.lock` trong lúc `kkill_pgid()` duyệt bảng tiến trình (`NPROC` = 64 lần `acquire/release`). Thời gian giữ khóa ngắn, chấp nhận được — giống `procdump()` (Ctrl-P).

### 6.3. Tương tác với tiến trình foreground đang ngủ

* Tiến trình foreground (kể cả hai đầu pipe) đang chờ trong `consoleread()`, `piperead()`, `pause()`, `wait()`: `sig_send()` xóa `p->chan` và đánh thức; vòng chờ dùng `sleep_prepare_intr()` nên **không mất wakeup** (§4.1) → syscall trả `-1`, `sig_deliver()` giao `SIGINT` (chạy handler hoặc `SIG_DFL` kết thúc).
* `fg_pgid` trỏ tới nhóm tiến trình đã thoát (giữa lúc con `exit` và lúc shell gọi `setfg(0)`): `kkill_pgid()` bỏ qua `UNUSED`/`ZOMBIE` và trả `-1`, không ảnh hưởng gì.

### 6.4. Đồng bộ hóa tiền cảnh, tiến trình nền và pipeline

* **Đóng khe race trước `setfg(pid)`:** Tiến trình con gọi `setfg(getpid())` ngay sau `fork1()` song song với tiến trình cha gọi `setfg(pid)`; khi `fg_pgid == 0`, nhấn Ctrl-C in lại dấu nhắc `$ `.
* **Nhóm tiến trình nhẹ `pgid` (`DL-11b`):** `kfork()` kế thừa `pgid`; nhánh `BACK` trong `sh.c` gọi `setfg(-1)` đặt `pgid = 0` để cô lập tiến trình nền `&`; tiến trình trung gian `PIPE` đặt `SIGINT = SIG_IGN` trước `wait(0); wait(0);` để đợi cả hai đầu pipeline thoát sạch, không để lại tiến trình con mồ côi.

### 6.5. Bằng chứng kiểm thử (`./test-xv6.py signals`)

| Tình huống DL-11 / DL-11b | `CPUS=1` | `CPUS=4` |
|---|---|---|
| Ctrl-C tại dấu nhắc shell → in lại `$ `, shell vẫn sống, nhận lệnh tiếp | PASS | PASS |
| `ctrlc_demo` (có handler) → handler chạy, in thông báo, thoát, về dấu nhắc | PASS | PASS |
| `ctrlc_demo dfl` (`SIG_DFL`) → tiến trình kết thúc, về dấu nhắc | PASS | PASS |
| Tiến trình chạy nền (`ctrlc_demo dfl > bg.out &` và `bg & ; fg`) → không bị Ctrl-C kết thúc nhầm | PASS | PASS |
| Pipeline `ctrlc_demo dfl \| cat` + Ctrl-C → cả 2 đầu pipe kết thúc, không còn tiến trình mồ côi | PASS | PASS |
| Pipeline `ctrlc_demo \| cat` + Ctrl-C → handler chạy (`stderr`), thoát sạch, không còn mồ côi | PASS | PASS |

Cùng bản kiểm chứng: `killtest` 75/75 PASS, `regtest` REG-01..45 PASS, `usertests` đầy đủ ALL TESTS PASSED (`CPUS=1` và `CPUS=4`).

---

## 7. Lock order và chi phí đường Timer Alarm

Đường đi khi ngắt bộ định thời phần cứng xảy ra trên CPU 0 (`kernel/trap.c`):

```
Timer interrupt → devintr() → clockintr() [chỉ khi cpuid() == 0]
    acquire(&tickslock)
    ticks++
    wakeup(&ticks)            // lấy từng p->lock khi đang giữ tickslock
    release(&tickslock)
    sig_alarm_check(ticks)
        └─ với từng proc[0..NPROC-1]:
            acquire(&p->lock)
            nếu state != UNUSED/ZOMBIE và alarm_deadline != 0 và (long)(now - alarm_deadline) >= 0:
                p->alarm_deadline = 0
                sig_send(p, SIGALRM)
            release(&p->lock)
```

### 7.1. Mọi chỗ đụng tới `tickslock` và `alarm_deadline` (`p->lock`)

| Hàm / Ngữ cảnh | Thứ tự khóa thực tế | Ghi chú |
|---|---|---|
| `clockintr()` → `wakeup(&ticks)` | `tickslock → p->lock` | Đánh thức các tiến trình ngủ trên kênh `&ticks` |
| `clockintr()` → `sig_alarm_check()` | chỉ `p->lock` | Gọi **sau khi đã `release(&tickslock)`**; CPU 0 là nguồn duy nhất tăng `ticks` và đang tắt ngắt nên đọc `ticks` không có race ghi |
| `sys_pause()` (`kernel/sysproc.c`) | `tickslock → p->lock` | Giữ `tickslock` khi gọi `sig_interrupted()` và `sleep_prepare_intr(&ticks)` |
| `sys_alarm()` (`kernel/sysproc.c`) | `tickslock` rồi nhả; sau đó `p->lock` | Tách rời hai miền khóa, không bao giờ giữ đồng thời cả hai |
| `kexec()`, `kfork()`, `allocproc()`, `freeproc()` | chỉ `p->lock` | Đặt `p->alarm_deadline = 0` dưới `p->lock` (đúng quy tắc D6) |

Không tồn tại bất kỳ đường code nào **đang giữ `p->lock` mà quay lại lấy `tickslock`**. Do đó thứ tự khóa toàn cục **`tickslock → p->lock`** được bảo toàn nghiêm ngặt trên mọi CPU, không thể sinh chu trình deadlock giữa tiến trình gọi `pause()`/`alarm()`/`exec()` và ngắt timer trên CPU 0.

### 7.2. An toàn trong ngữ cảnh ngắt timer và đánh thức liên CPU

* `sig_alarm_check()` và `sig_send()` chỉ thao tác trên spinlock `p->lock` (không gọi `sleep()`, `yield()` hay cấp phát bộ nhớ), hoàn toàn hợp lệ trong ngữ cảnh ngắt timer.
* **Cùng CPU 0:** Khi một syscall trên CPU 0 đang giữ `p->lock`, `acquire()` đã gọi `push_off()` tắt ngắt cục bộ nên `clockintr()` không thể chen vào trên chính CPU 0 để tự khóa mình.
* **Khác CPU (`CPUS=4`):** Tiến trình ngủ trong `read()`, `wait()` hoặc `pause()` trên CPU 1..3 được `sig_alarm_check()` trên CPU 0 đặt bit `SIGALRM`, xóa `p->chan = 0` và chuyển `SLEEPING → RUNNABLE` dưới `p->lock`. Kết hợp với `sleep_prepare_intr()`, không có khe mất đánh thức (đã kiểm chứng bằng `killtest` Test 18 — `DL-19` và stress đa CPU Test 19 — `DL-20`).

### 7.3. Chi phí thực thi

* Chỉ **CPU 0** thực hiện `sig_alarm_check()` mỗi nhịp đồng hồ (khoảng 0,1 giây/tick trên QEMU xv6, 1000000 chu kỳ theo `clockintr`); các CPU còn lại chỉ lập lịch lại `stimecmp`.
* Mỗi tick, vòng quét duyệt cố định `NPROC = 64` phần tử (`O(NPROC)`), mỗi phần tử chỉ giữ `p->lock` trong vài lệnh kiểm tra số nguyên và gán bitmask rồi nhả ngay, không lồng khóa khác nên độ trễ giữ khóa không đáng kể.
