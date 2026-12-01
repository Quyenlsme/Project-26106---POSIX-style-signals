# Đặc tả Thiết kế Kỹ thuật: Signal Masking & Timer Alarm

* **Thành viên phụ trách:** Nguyễn Trung Kiên  
* **Đề tài:** POSIX-style signals trên xv6-riscv (Mã đề tài: 26106)  
* **Vai trò module:** Quản lý mặt nạ tín hiệu (`sigprocmask`), cơ chế hẹn giờ tín hiệu bất đồng bộ (`alarm`), tích hợp quét timer interrupt trong kernel, và chuẩn hóa bảo vệ hệ thống (`sig_sanitize`).

---

## 1. Bản chất Kỹ thuật: Masking và Sự khác biệt giữa Blocked và Pending

Trong mô hình tín hiệu POSIX, hai khái niệm **Blocked (Bị chặn)** và **Pending (Đang chờ)** có ý nghĩa hoàn toàn khác nhau về mặt kiến trúc:

| Khái niệm | Ý nghĩa kiến trúc | Nơi lưu trữ | Bản chất điều khiển |
|---|---|---|---|
| **`pending_signals`** | **Sự kiện thực tế:** Tín hiệu đã được gửi tới tiến trình nhưng chưa được xử lý. | Bitmask 32-bit trong `struct proc` (bảo vệ bởi `p->lock`). | Do bên ngoài hoặc phần cứng kích hoạt (bất đồng bộ). |
| **`blocked_signals`** | **Chính sách của tiến trình:** Danh sách các tín hiệu mà tiến trình tạm thời chưa muốn tiếp nhận tại thời điểm hiện tại. | Bitmask 32-bit trong `struct proc` (dữ liệu private của tiến trình). | Do chính bản thân tiến trình chủ động thiết lập qua `sigprocmask()`. |

### Nguyên tắc Vàng của Signal Masking:
> **Tín hiệu bị chặn (Blocked) KHÔNG bị biến mất, mà vẫn được ghi nhận vào `pending_signals`.**

Khi một tín hiệu đang nằm trong `blocked_signals` được gửi tới:
1. Kernel vẫn bật bit tương ứng trong `p->pending_signals`.
2. Nhưng khi tiến trình đi qua `prepare_return()`, kernel lọc theo công thức:
   $$\text{ready} = \text{pending\_signals} \ \& \ \text{SUPPORTED\_MASK} \ \& \ \sim\text{blocked\_signals}$$
   Vì tín hiệu đang bị block, bit đó không xuất hiện trong `ready`, do đó handler **tạm thời chưa được kích hoạt**.
3. Khi tiến trình gọi `sigprocmask(SIG_UNBLOCK)` để gỡ bỏ mặt nạ, ngay ở lần trở về user mode tiếp theo, bit pending sẽ lọt vào tập `ready` và handler được kích hoạt tức thì.

---

## 2. Chuẩn hóa Mặt nạ Tín hiệu: Hàm `sig_sanitize()`

Chuẩn POSIX quy định một số tín hiệu tối cao (đặc biệt là `SIGKILL`) **tuyệt đối không bao giờ được phép chặn hoặc bỏ qua**, nhằm đảm bảo hệ điều hành luôn có khả năng chấm dứt một tiến trình bị treo hoặc độc hại.

Hàm trợ giúp dùng chung trong kernel:
```c
sigset_t sig_sanitize(sigset_t mask) {
    // 1. Chỉ giữ lại các tín hiệu nằm trong tập kernel hỗ trợ
    // 2. Gỡ bỏ bắt buộc bit của các tín hiệu không thể chặn (SIGKILL)
    return (mask & SUPPORTED_MASK) & ~UNBLOCKABLE_MASK;
}
```
Mọi thao tác thay đổi `blocked_signals` từ user-space đều phải đi qua `sig_sanitize()` trước khi được lưu vào `struct proc`.

---

## 3. Thiết kế System Call `sigprocmask()`

### 3.1. Chữ ký và Hằng số Điều khiển
- Giao diện user: `int sigprocmask(int how, const sigset_t *set, sigset_t *oldset);`
- Ba thao tác tiêu chuẩn:
  - `SIG_BLOCK` (0): Bổ sung thêm các tín hiệu vào danh sách chặn: $\text{blocked} \gets \text{blocked} \mid \text{set}$.
  - `SIG_UNBLOCK` (1): Gỡ bỏ các tín hiệu khỏi danh sách chặn: $\text{blocked} \gets \text{blocked} \ \& \ \sim\text{set}$.
  - `SIG_SETMASK` (2): Ghi đè toàn bộ danh sách chặn bằng mặt nạ mới: $\text{blocked} \gets \text{set}$.

### 3.2. Thuật toán Xử lý trong Kernel (`sys_sigprocmask`)
Để đảm bảo tính toàn vẹn (Atomicity) và an toàn bộ nhớ:
```text
sys_sigprocmask():
    p = myproc()
    Đọc tham số how, set_addr, oldset_addr.

    1. Kiểm tra tham số và nạp set từ user (nếu set_addr != 0):
       - Nếu how không thuộc {SIG_BLOCK, SIG_UNBLOCK, SIG_SETMASK}: trả về -1.
       - Sao chép dữ liệu từ user vào in_set qua copyin(); nếu lỗi trả về -1.

    2. Lưu mặt nạ cũ ra user (nếu oldset_addr != 0):
       - Đọc old_mask = p->blocked_signals;
       - Sao chép ra user qua copyout(p->pagetable, p->sz, oldset_addr, &old_mask, ...);
       - Nếu copyout thất bại: trả về -1 NGAY LẬP TỨC (không thay đổi mask).

    3. Cập nhật mặt nạ mới (nếu set_addr != 0):
       - Chuẩn hóa: sanitized_set = sig_sanitize(in_set);
       - Cập nhật vào trường private p->blocked_signals:
           + Nếu how == SIG_BLOCK:   p->blocked_signals = sig_sanitize(p->blocked_signals | sanitized_set);
           + Nếu how == SIG_UNBLOCK: p->blocked_signals = sig_sanitize(p->blocked_signals & ~sanitized_set);
           + Nếu how == SIG_SETMASK: p->blocked_signals = sanitized_set;

    4. Trả về 0 (thành công).
```

**Tính an toàn của `sigprocmask`:**
Hàm này **tuyệt đối không gọi trực tiếp handler**. Khi `sigprocmask` trả về, luồng thực thi đi qua `prepare_return()`. Tại đây, module Delivery sẽ tự động phát hiện các pending signals vừa được giải phóng và kích hoạt handler một cách tự nhiên.

---

## 4. Thiết kế Bộ Hẹn giờ: System Call `alarm()`

### 4.1. Kiến trúc Timer: Tại sao chọn `ticks` Toàn cục thay vì Đếm lùi?
Trong xv6, ngắt timer (`clockintr`) xảy ra định kỳ khoảng 10 lần mỗi giây (khoảng 100ms/tick).
- **Vấn đề khi cho tiến trình tự đếm lùi trong `usertrap()`:** Mỗi CPU core đều nhận timer interrupt độc lập. Nếu một tiến trình tự giảm biến đếm mỗi khi nhận timer interrupt, tốc độ đếm lùi sẽ phụ thuộc vào số lượng CPU của máy và thời gian tiến trình được lập lịch chạy, dẫn đến việc đếm giờ bị sai lệch nghiêm trọng giữa các môi trường chạy (`CPUS=1` so với `CPUS=4`).
- **Giải pháp thiết kế:** Sử dụng biến toàn cục `ticks` của xv6 và lưu trữ **hạn chót tuyệt đối (Absolute Deadline)**:
  $$\text{alarm\_deadline} = \text{ticks} + n$$
  - Giá trị này hoàn toàn độc lập với việc tiến trình đang chạy hay đang ngủ.
  - Kernel không cần cập nhật biến đếm lùi cho từng tiến trình ở mỗi tick, tiết kiệm tối đa chi phí CPU.

### 4.2. Xử lý Hết hạn trong Timer Interrupt (`sig_alarm_check`)
Mỗi khi ngắt đồng hồ phần cứng xảy ra trên CPU 0, hàm `clockintr()` trong `kernel/trap.c` tăng biến toàn cục `ticks`, sau đó gọi `sig_alarm_check(ticks)`:

```c
void sig_alarm_check(uint64 now) {
    struct proc *p;
    for (p = proc; p < &proc[NPROC]; p++) {
        acquire(&p->lock);
        if (p->state != UNUSED && p->state != ZOMBIE && p->alarm_deadline != 0) {
            if ((long)(now - p->alarm_deadline) >= 0) {
                p->alarm_deadline = 0; // One-shot: tự động hủy deadline
                sig_send(p, SIGALRM);
            }
        }
        release(&p->lock);
    }
}
```

### 4.3. Quy tắc Thứ tự Khóa Tuyệt đối (Lock Ordering Invariant)
Trong kernel xv6, quy tắc thứ tự khóa giữa timer và tiến trình là:
$$\text{tickslock} \longrightarrow p\text{->lock}$$
Trong hàm `sys_alarm()`, để đọc biến `ticks` và gán `alarm_deadline`, kernel **tuyệt đối không lồng hai khóa này vào nhau**:
```c
// Bước 1: Đọc ticks dưới tickslock rồi nhả ngay
acquire(&tickslock);
uint64 now = ticks;
release(&tickslock);

// Bước 2: Thao tác trên proc dưới p->lock
acquire(&p->lock);
// tính remaining và gán deadline...
release(&p->lock);
```
Thiết kế này triệt tiêu hoàn toàn nguy cơ xảy ra khóa chết (Deadlock) giữa các CPU.

### 4.4. Cơ chế One-shot và Kỹ thuật Hẹn giờ Tuần hoàn (Periodic Re-arming)
Chuẩn POSIX quy định `alarm()` là cơ chế kích hoạt một lần duy nhất (**One-shot**).
- Khi hết hạn, `alarm_deadline` tự động trở về `0`.
- **Nếu muốn tạo đồng hồ chạy tuần hoàn (Periodic Timer):** Người lập trình chỉ cần gọi lại `alarm(n)` ngay bên trong thân của hàm handler xử lý `SIGALRM` (kỹ thuật Re-arming).
- Nếu gọi `alarm(0)`: Hủy bỏ bộ hẹn giờ hiện tại, không có tín hiệu nào được phát ra.

---

## 5. Vòng đời Tiến trình đối với Masking và Alarm

| Thao tác Vòng đời | Xử lý `blocked_signals` | Xử lý `alarm_deadline` | Nguyên lý Thiết kế |
|---|---|---|---|
| **`allocproc()`** | Khởi tạo `= 0` | Khởi tạo `= 0` | Tiến trình mới tạo không bị chặn tín hiệu nào và không có timer. |
| **`kfork()`** | **Thừa kế** từ cha | **Không thừa kế** (`= 0`) | Tiến trình con nhận cùng chính sách bảo vệ tín hiệu của cha; nhưng timer hẹn giờ là riêng biệt cho từng tiến trình. |
| **`kexec()`** | **Giữ nguyên** | **Hủy bỏ** (`= 0`, giữ `p->lock`) | Binary mới kế thừa môi trường chặn tín hiệu của tiến trình cũ; timer cũ bị hủy dưới `p->lock` (khác POSIX có chủ đích theo D6 để tránh timer cũ bắn nhầm vào image mới). |
| **`freeproc()`** | Xóa sạch `= 0` | Xóa sạch `= 0` | Giải phóng tài nguyên an toàn khi tiến trình kết thúc. |

---

## 6. Sơ đồ Luồng Hoạt động Tổng thể của Alarm & Mask

```mermaid
sequenceDiagram
    autonumber
    participant App as Chương trình User
    participant Sys as System Call (sys_alarm / sys_sigprocmask)
    participant Clock as clockintr (CPU 0)
    participant Proc as struct proc
    participant Trap as prepare_return()
    participant Handler as SIGALRM Handler

    App->>Sys: sigprocmask(SIG_BLOCK, SIGALRM)
    Sys->>Proc: blocked_signals |= (1 << SIGALRM)
    
    App->>Sys: alarm(5)
    Sys->>Proc: alarm_deadline = ticks + 5
    
    Note over Clock, Proc: Đồng hồ hệ thống trôi dần từng tick...
    Clock->>Proc: now >= alarm_deadline ?
    Clock->>Proc: alarm_deadline = 0, pending_signals |= (1 << SIGALRM)
    Note over Proc: Tín hiệu bị chặn: nằm chờ trong pending, chưa thể delivery!
    
    App->>Sys: sigprocmask(SIG_UNBLOCK, SIGALRM)
    Sys->>Proc: blocked_signals &= ~(1 << SIGALRM)
    
    Note over Sys, Trap: Syscall kết thúc, tiến trình đi qua prepare_return()
    Trap->>Proc: ready = pending & ~blocked (SIGALRM xuất hiện!)
    Trap->>Handler: Kích hoạt User Handler cho SIGALRM
    opt Tự Re-arm tuần hoàn
        Handler->>Sys: alarm(5) (Cài đặt chu kỳ hẹn giờ tiếp theo)
    end
    Handler->>Trap: sigreturn() quay về luồng chính
```

---

## 7. Ma trận Kiểm thử Module Masking & Alarm

### Bảng Kiểm thử Mặt nạ & Biên Tham số (`MK-01` đến `MK-07b`)
| Mã Test | Tình huống kiểm thử | Hành động & Dữ liệu đầu vào | Kết quả mong đợi |
|---|---|---|---|
| **MK-01** | Chặn tín hiệu bằng `SIG_BLOCK` | Đăng ký handler `SIGUSR1`, gọi `sigprocmask(SIG_BLOCK, &set, 0)` | `SIGUSR1` bị chặn, gửi signal không kích hoạt handler |
| **MK-02** | Bỏ chặn tín hiệu bằng `SIG_UNBLOCK` | Tiếp nối MK-01, gửi signal, sau đó unblock | Handler được gọi thực thi ngay sau khi `sigprocmask` trả về |
| **MK-03** | Thiết lập toàn bộ mask bằng `SIG_SETMASK` | Gọi `SETMASK` với tập bit mới | `blocked_signals` đổi chính xác theo mask mới |
| **MK-04** | Đọc mask cũ qua tham số `oldset` | Gọi `sigprocmask` với `oldset` hợp lệ | Nhận đúng giá trị mask của trạng thái trước đó |
| **MK-05** | Ngăn chặn việc chặn `SIGKILL` | Cố tình truyền bit `SIGKILL` vào `set` | Bit `SIGKILL` bị `sig_sanitize` loại bỏ, không thể chặn |
| **MK-06** | Tham số `how` không hợp lệ | Truyền `how = 99` | Syscall trả về `-1`, mask không bị biến đổi |
| **MK-07** | Con trỏ `set` hoặc `oldset` rác | Truyền địa chỉ ngoài `MAXVA` (`0xdeadbeef`) | Syscall phát hiện lỗi copy và trả về `-1`, không sửa mask |
| **MK-07b** | Biên con trỏ chưa map, vắt trang & aliasing `sigaction` | Truyền `0x7fff0000`, con trỏ vắt biên `sbrk(0)`, `alarm(-1)`, `setfg(-2)`, và `sigaction(SIGUSR1, &a, &a)` | Mọi tham số lỗi trả `-1` không làm bẩn `oldact`/mask; `sigaction(&a, &a)` hoạt động đúng |

### Bảng Kiểm thử Hẹn giờ Alarm (`AL-01` đến `AL-09`)
| Mã Test | Tình huống kiểm thử | Hành động & Dữ liệu đầu vào | Kết quả mong đợi |
|---|---|---|---|
| **AL-01** | Hẹn giờ cơ bản `alarm(n)` | Đặt handler `SIGALRM`, gọi `alarm(5)` | Handler được gọi sau khoảng 5 ticks |
| **AL-02** | Hủy hẹn giờ qua `alarm(0)` | Gọi `alarm(50)`, sau đó gọi `alarm(0)` | Hủy thành công, không có `SIGALRM` nào kích hoạt |
| **AL-03** | Ghi đè hẹn giờ cũ | Gọi `alarm(50)`, sau đó gọi `alarm(10)` | Trả về số tick còn lại của lần trước (~50), deadline mới theo 10 |
| **AL-04** | Demo Periodic Timer (tự re-arm) | Trong handler `SIGALRM`, gọi lại `alarm(5)` | Handler được gọi đều đặn theo chu kỳ ~5 ticks |
| **AL-05** | Kết hợp `alarm` và `sigprocmask` | Block `SIGALRM`, gọi `alarm(3)`, chờ 5 ticks | Alarm hết hạn, `SIGALRM` giữ pending; khi unblock thì handler chạy |
| **AL-06** | Độc lập đa CPU với Alarm | Chạy test alarm trên `CPUS=1` và `CPUS=4` | Tốc độ trôi deadline không bị phụ thuộc số lượng CPU |
| **AL-07** | Fork không thừa kế Alarm | Cha gọi `alarm(50)`, gọi `fork()` | Tiến trình con có `alarm_deadline == 0`, không bị kích hoạt nhầm |
| **AL-08** | Độ chính xác tick của `alarm(n)` | Đo `uptime()` với `n` ∈ `{1, 5, 10, 50}` ở cả chạy bận và `pause()` | Độ trễ `dt` nằm trong `[n, n+3]` ticks, không bao giờ nổ sớm |
| **AL-09** | Exec hủy Alarm đang chờ (khác POSIX theo D6) | Con đặt `alarm(3)` rồi gọi `exec()` | Sau `exec()`, `alarm(0) == 0` và tiến trình không bị `SIGALRM` kết thúc |

---

## 8. Đặc tả Semantics `pause(n)` tương tác với Signals

### 8.1. Hiện trạng Syscall `pause(int n)` trong xv6-riscv
Trong baseline xv6-riscv hiện hành, syscall đưa tiến trình vào trạng thái ngủ theo thời gian được định nghĩa là `int pause(int n)` (số hiệu `SYS_pause 13`), thay thế cho hàm `sleep(n)` cũ của xv6.
- **Vòng lặp chờ:**
  ```c
  while (ticks - ticks0 < n) {
    if (sig_interrupted(myproc())) {
      release(&tickslock);
      return -1;
    }
    if (sleep_prepare_intr(&ticks))
      continue;
    release(&tickslock);
    sleep();
    acquire(&tickslock);
  }
  ```
- **Hành vi khi có Signal:**
  1. Khi nhận tín hiệu có thể phân phối (deliverable: không bị mask trong `blocked_signals` và không đặt `SIG_IGN`), `sig_interrupted()` trả về 1.
  2. `sys_pause()` ngắt vòng lặp ngay lập tức và trả về `-1`.
  3. Giá trị `-1` được nạp vào `p->trapframe->a0`.
  4. Trước khi trở lại user mode, kernel đi qua `prepare_return() -> sig_deliver() -> sig_setup_frame()` để thiết lập frame và thực thi handler.
  5. Khi handler kết thúc bằng `sigreturn()`, giá trị `a0 = -1` được khôi phục nguyên vẹn, người dùng nhận giá trị trả về `-1` biểu thị syscall đã bị ngắt bởi tín hiệu.
- **Hành vi khi Signal bị Block hoặc Ignore:**
  - Nếu signal gửi đến đang nằm trong `blocked_signals`, `sig_interrupted()` trả về 0. `pause` tiếp tục ngủ đủ `n` ticks và trả về 0.
  - Sau khi `pause` kết thúc, nếu user unblock signal đó thì handler mới được kích hoạt.
- **Hỗ trợ mô phỏng POSIX `pause(void)`:**
  - Để chờ vô hạn cho tới khi có tín hiệu đánh thức (chuẩn POSIX `pause()`), chương trình user có thể gọi `pause(0x7fffffff)`. Khi có signal đến, tiến trình thức dậy ngay và trả về `-1`.

### 8.2. Ma trận Kiểm thử `pause()` (`PA-01` đến `PA-06`)
| Mã Test | Tình huống kiểm thử | Thiết lập & Hành động | Kết quả mong đợi |
|---|---|---|---|
| **PA-01** | Gọi `pause(0)` | Gọi `pause(0)` | Trả về `0` ngay lập tức |
| **PA-02** | `SIGALRM` ngắt `pause` dài | Đăng ký handler, đặt `alarm(5)`, gọi `pause(1000)` | Trả về `-1`, handler chạy 1 lần, thức dậy sau < 100 ticks |
| **PA-03** | `SIGALRM` bị block | Chặn `SIGALRM`, `alarm(3)`, gọi `pause(10)` | Trả về `0`, ngủ đủ 10 ticks, unblock xong handler mới chạy |
| **PA-04** | Tín hiệu bị bỏ qua `SIG_IGN` | Đặt `SIGUSR1 = SIG_IGN`, tiến trình con gửi `SIGUSR1` trong lúc cha `pause(15)` | `pause` không bị ngắt, trả về `0` |
| **PA-05** | Tiến trình khác gửi signal ngắt `pause` | Đặt handler `SIGUSR1`, con gửi `SIGUSR1` trong lúc cha `pause(1000)` | `pause` bị ngắt, trả về `-1`, handler chạy 1 lần |
| **PA-06** | Mô phỏng chờ vô hạn | Đặt `alarm(5)`, gọi `pause(0x7fffffff)` | Thức dậy bởi `SIGALRM`, trả về `-1` |

---

## 9. Kiến trúc và Hiện thực Định tuyến Bắt phím `Ctrl-C` $\to$ `SIGINT` (Tuần 4–7)

### 9.1. Luồng Nhận Ký tự từ Bàn phím trên xv6
```
Bàn phím -> UART Phần cứng -> Ngắt UART -> plic_claim() -> uartintr() -> consoleintr(int c)
```
Trong `kernel/console.c`, hàm `consoleintr(c)` tiếp nhận từng ký tự:
- Đã hỗ trợ: `Ctrl-P` (`procdump`), `Ctrl-U` (xóa dòng), `Ctrl-H` / Delete (xóa ký tự), `Ctrl-D` (EOF).
- **Đã bổ sung (`case C('C')`):** Khi nhận `0x03`, kernel in `^C\n`, xóa phần ký tự chưa nhấn Enter (`cons.e = cons.w`), không đẩy `0x03` vào `cons.buf`; nếu `fg_pgid > 0` thì gọi `kkill_pgid(fg_pgid, SIGINT)`, còn nếu `fg_pgid == 0` thì in lại dấu nhắc `$ `.

### 9.2. Phân tích Các Phương án Xác định Foreground Process
| Phương án | Cơ chế hoạt động | Ưu điểm | Nhược điểm | Đánh giá |
|---|---|---|---|---|
| **PA-1 (Tuần 4–6)** | Thêm biến toàn cục `fg_pid` (dưới `cons.lock`) + syscall `setfg(pid)`. | Đơn giản, can thiệp tối thiểu. | Chỉ ngắt được 1 tiến trình con trực tiếp; pipeline `a \| b` để lại tiến trình con mồ côi. | Nền tảng Tuần 4–6 |
| **PA-2 tối giản (Đã áp dụng Tuần 7)** | Thêm `int pgid` vào `struct proc` (kế thừa qua `kfork`), nâng `fg_pid` thành `fg_pgid` và mở rộng `setfg(-1)` tách nhóm cho tiến trình nền `&`; `consoleintr` gọi `kkill_pgid(fg_pgid, SIGINT)`. | Hỗ trợ ngắt trọn pipeline `a \| b \| ...`, không mở thêm syscall mới, giữ nguyên khóa `cons.lock -> p->lock`. | Cần đồng bộ thêm `sh.c` (`PIPE` chờ bằng `SIG_IGN`, `BACK` gọi `setfg(-1)`). | **Đã triển khai ở Tuần 7 (`DL-11b`)** |
| **PA-3** | Quét toàn bộ bảng `proc[]`, gửi `SIGINT` cho mọi tiến trình `pid > 2`. | Không cần sửa `sh.c`. | Giết nhầm cả tiến trình daemon/background (`&`). | Không dùng |

### 9.3. Hiện thực Nhóm Tiến trình Nhẹ (`pgid` — `DL-11b`)
1. **Trong `kernel/proc.h`, `kernel/proc.c`, `kernel/defs.h`:**
   - Thêm trường `int pgid` (bảo vệ bởi `p->lock`), khởi tạo `0` trong `allocproc`/`freeproc` và kế thừa `np->pgid = parent_pgid` trong `kfork()`.
   - Bổ sung `proc_setpgid(pid, pgid)`, `proc_detach_pgid(p)` và `kkill_pgid(pgid, sig)` gửi tín hiệu tới mọi tiến trình đang sống có `p->pgid == pgid`.
2. **Trong `kernel/console.c` và `kernel/sysproc.c` (`SYS_setfg = 27`):**
   - `static int fg_pgid = 0;` (bảo vệ bởi `cons.lock`). `console_setfg(pid)` cập nhật `fg_pgid = pid` và nếu `pid > 0` gọi `proc_setpgid(pid, pid)` dưới chiều khóa `cons.lock -> p->lock`.
   - `sys_setfg(-1)` gọi `proc_detach_pgid(myproc())` đặt `p->pgid = 0` mà không đổi `fg_pgid` (dùng cho tiến trình chạy nền `&`).
   - `consoleintr()` khi nhận `0x03`: nếu `fg_pgid > 0` gọi `kkill_pgid(fg_pgid, SIGINT)`, ngược lại in lại `$ `.
3. **Trong `user/sh.c` và `user/ctrlc_demo.c`:**
   - `main()` kiểm tra `is_background(cmd)`: chỉ gọi `setfg()` cho lệnh tiền cảnh (cả ở con `setfg(getpid())` và cha `setfg(pid)` để đóng khe race).
   - Nhánh `case BACK:` gọi `setfg(-1)` ở tiến trình con để tách hẳn `pgid = 0` kể cả trong chuỗi `cmd1 & ; cmd2`.
   - Nhánh `case PIPE:` đặt `SIGINT = SIG_IGN` cho tiến trình trung gian **sau khi đã `fork1()` hai nhánh con** và trước `wait(0); wait(0);` để đợi cả hai đầu pipe thoát sạch rồi mới in dấu nhắc `$ `.
   - `ctrlc_demo.c` in thông báo `Caught Ctrl+C` trong `on_sigint()` ra `stderr` (`fprintf(2, ...)`) để không bị mất khi `stdout` nối vào pipe đã đóng đầu đọc.
4. **Quy tắc An toàn và Locking Invariant:**
   - `kkill_pgid()` chỉ thao tác trên spinlock (`p->lock`), không gọi `sleep()` hay yield CPU, hoàn toàn an toàn trong ngữ cảnh ngắt UART.
   - Handler của user **tuyệt đối không chạy trong interrupt context**; chỉ được giao ở `prepare_return() -> sig_deliver()`.
   - Thứ tự khóa duy nhất: **`cons.lock -> p->lock`** ở cả `consoleintr()`, `console_setfg()` và `consoleread()`.
5. **Trạng thái kiểm thử (`DL-11`, `DL-11b`, `AU-03`, `AU-05`):** **PASS** trên cả `CPUS=1` và `CPUS=4` cho đủ 6 tình huống (tại dấu nhắc shell, `ctrlc_demo` có handler, `ctrlc_demo dfl`, nền `&`, pipeline `ctrlc_demo dfl | cat`, pipeline `ctrlc_demo | cat`, và `bg & ; fg`), đã tích hợp tự động trong `./test-xv6.py signals` và GitHub Actions CI (`CPUS=1` & `CPUS=4`).
