// user/killtest.c — Unit test module signal core (T1–T21, mã DL-01..DL-22)
// Dự án 26106 — POSIX-style signals trên xv6-riscv (Phạm Lê Quyền)
//   - T1–T6  : tham số kill(), SIGKILL, SIG_DFL, đánh thức cơ bản (DL-06..08, DL-10)
//   - T7–T12 : gộp signal, ưu tiên, SIG_IGN, 500 vòng wakeup, stress SMP, mask (DL-01..05, DL-09..10, DL-12..13)
//   - T13–T17: ZOMBIE, SIGKILL khi chặn hết, tự gửi, SUPPORTED_MASK, 7 SIG_DFL (DL-14..18)
//   - T18–T19: SIGALRM từ timer đánh thức read/wait/pause; stress alarm + kill đa CPU (DL-19..20)
//   - T20–T21: kill storm khi fork/exit; signal pending và SIG_IGN qua exec (DL-21..22)

#include "kernel/signal.h"
#include "kernel/stat.h"
#include "kernel/types.h"
#include "user/user.h"

static int passed = 0;
static int failed = 0;

static volatile int usr1_count = 0;
static volatile int usr2_count = 0;
static volatile int order[4];
static volatile int norder = 0;

static void
check(int cond, char *name)
{
  if (cond) {
    printf("  [PASS] %s\n", name);
    passed++;
  } else {
    printf("  [FAIL] %s\n", name);
    failed++;
  }
}

static void
spin(int n)
{
  volatile int i;
  for (i = 0; i < n; i++)
    ;
}

static void
on_usr1(int sig)
{
  usr1_count++;
}

static void
on_usr2(int sig)
{
  usr2_count++;
}

static void
on_record(int sig)
{
  if (norder < 4)
    order[norder++] = sig;
}

// Đăng ký handler (hoặc SIG_IGN / SIG_DFL) cho sig. Trả 0 nếu thành công.
static int
set_handler(int sig, void (*h)(int))
{
  struct sigaction act;
  memset(&act, 0, sizeof(act));
  act.sa_handler = h;
  act.sa_mask = 0;
  act.sa_flags = 0;
  act.sa_restorer = sigrestorer;
  return sigaction(sig, &act, 0);
}

static void
block_sig(int sig)
{
  unsigned int set = (1U << sig);
  sigprocmask(SIG_BLOCK, &set, 0);
}

static void
unblock_sig(int sig)
{
  unsigned int set = (1U << sig);
  sigprocmask(SIG_UNBLOCK, &set, 0);
}

// Test 1: số hiệu signal không hợp lệ
static void
test_invalid_sig(void)
{
  printf("Test 1: sig khong hop le\n");
  int me = getpid();
  check(kill(me, 0) == -1, "kill(self, 0) == -1");
  check(kill(me, -1) == -1, "kill(self, -1) == -1");
  check(kill(me, NSIG) == -1, "kill(self, NSIG) == -1");
  check(kill(me, 1000) == -1, "kill(self, 1000) == -1");
}

// Test 2: pid không hợp lệ / không tồn tại
static void
test_invalid_pid(void)
{
  printf("Test 2: pid khong hop le\n");
  check(kill(99999, SIGUSR1) == -1, "kill(99999, SIGUSR1) == -1");
  check(kill(0, SIGUSR1) == -1, "kill(0, SIGUSR1) == -1");
  check(kill(-5, SIGUSR1) == -1, "kill(-5, SIGUSR1) == -1");
}

// Test 3: SIGKILL kết thúc tiến trình con đang chạy vòng lặp
static void
test_sigkill_running(void)
{
  printf("Test 3: SIGKILL tien trinh dang chay\n");
  int pid = fork();
  if (pid < 0) {
    check(0, "fork");
    return;
  }
  if (pid == 0) {
    for (;;)
      spin(1000);
  }
  spin(1000000);
  check(kill(pid, SIGKILL) == 0, "kill(child, SIGKILL) == 0");
  int status = 0;
  int w = wait(&status);
  check(w == pid, "wait() tra ve dung pid con");
  check(status == -1, "exit status cua con == -1");
}

// Test 4: SIGKILL đánh thức và kết thúc tiến trình con đang ngủ (block trên
// read pipe)
static void
test_sigkill_sleeping(void)
{
  printf("Test 4: SIGKILL tien trinh dang ngu (block tren read)\n");
  int ready[2], block[2];
  if (pipe(ready) < 0 || pipe(block) < 0) {
    check(0, "pipe");
    return;
  }
  int pid = fork();
  if (pid < 0) {
    check(0, "fork");
    return;
  }
  if (pid == 0) {
    char c;
    close(ready[0]);
    close(block[1]);
    write(ready[1], "r", 1);
    read(block[0], &c, 1); // không ai ghi -> ngủ mãi nếu không bị đánh thức
    exit(0);
  }
  close(ready[1]);
  close(block[0]);
  char c;
  read(ready[0], &c, 1); // đợi con báo sẵn sàng
  spin(1000000);         // cho con kịp vào read() và ngủ
  check(kill(pid, SIGKILL) == 0, "kill(child dang ngu, SIGKILL) == 0");
  int status = 0;
  int w = wait(&status);
  check(w == pid, "wait() tra ve (con duoc danh thuc)");
  check(status == -1, "exit status cua con == -1");
  close(ready[0]);
  close(block[1]);
}

// Test 5: signal thường (SIGUSR1) với SIG_DFL -> hành động mặc định kết thúc
// tiến trình
static void
test_default_action(void)
{
  printf("Test 5: SIGUSR1 (SIG_DFL) ket thuc tien trinh con\n");
  int pid = fork();
  if (pid < 0) {
    check(0, "fork");
    return;
  }
  if (pid == 0) {
    for (;;)
      spin(1000);
  }
  spin(1000000);
  check(kill(pid, SIGUSR1) == 0, "kill(child, SIGUSR1) == 0");
  int status = 0;
  int w = wait(&status);
  check(w == pid, "wait() tra ve dung pid con");
  check(status == -1, "exit status cua con == -1 (default action)");
}

// Test 6: signal thường đánh thức tiến trình đang ngủ (kiểm tra wakeup trong
// sig_send)
static void
test_signal_wakes_sleeper(void)
{
  printf("Test 6: SIGTERM danh thuc va ket thuc tien trinh dang ngu\n");
  int ready[2], block[2];
  if (pipe(ready) < 0 || pipe(block) < 0) {
    check(0, "pipe");
    return;
  }
  int pid = fork();
  if (pid < 0) {
    check(0, "fork");
    return;
  }
  if (pid == 0) {
    char c;
    close(ready[0]);
    close(block[1]);
    write(ready[1], "r", 1);
    read(block[0], &c, 1);
    exit(0);
  }
  close(ready[1]);
  close(block[0]);
  char c;
  read(ready[0], &c, 1);
  spin(1000000);
  check(kill(pid, SIGTERM) == 0, "kill(child dang ngu, SIGTERM) == 0");
  int status = 0;
  int w = wait(&status);
  check(w == pid, "wait() tra ve (con duoc danh thuc)");
  check(status == -1, "exit status cua con == -1");
  close(ready[0]);
  close(block[1]);
}

// Test 8 (DL-05): thứ tự ưu tiên - signal có số hiệu nhỏ hơn được giao trước
static void
test_signal_priority(void)
{
  printf("Test 8 (DL-05): signal so hieu nho duoc giao truoc\n");
  norder = 0;
  set_handler(SIGUSR1, on_record);
  set_handler(SIGUSR2, on_record);
  unsigned int both = (1U << SIGUSR1) | (1U << SIGUSR2);
  unsigned int none = 0;
  sigprocmask(SIG_BLOCK, &both, 0);
  kill(getpid(), SIGUSR2);            // gửi 12 trước
  kill(getpid(), SIGUSR1);            // rồi 10
  sigprocmask(SIG_SETMASK, &none, 0); // mở chặn cả hai cùng lúc
  check(norder == 2, "ca hai handler deu chay");
  check(order[0] == SIGUSR1, "SIGUSR1 (10) duoc giao truoc SIGUSR2 (12)");
  set_handler(SIGUSR1, SIG_DFL);
  set_handler(SIGUSR2, SIG_DFL);
}

// Test 7 (DL-04): gộp signal lặp lại khi đang bị chặn -> handler chạy đúng 1
// lần
static void
test_signal_coalescing(void)
{
  printf("Test 7 (DL-04): gop signal lap lai khi dang bi chan\n");
  usr1_count = 0;
  check(set_handler(SIGUSR1, on_usr1) == 0, "sigaction(SIGUSR1, handler) == 0");
  block_sig(SIGUSR1);
  int ok = 1;
  for (int i = 0; i < 5; i++)
    if (kill(getpid(), SIGUSR1) != 0)
      ok = 0;
  check(ok, "gui 5 lan SIGUSR1 cho chinh minh deu tra 0");
  check(usr1_count == 0, "handler chua chay khi dang bi chan");
  unblock_sig(SIGUSR1);
  check(usr1_count == 1, "mo chan -> handler chay dung 1 lan");

  // Biến thể: 5 lần từ một tiến trình khác
  usr1_count = 0;
  block_sig(SIGUSR1);
  int parent = getpid();
  int pid = fork();
  if (pid == 0) {
    for (int i = 0; i < 5; i++)
      kill(parent, SIGUSR1);
    exit(0);
  }
  wait(0);
  check(usr1_count == 0, "5 SIGUSR1 tu tien trinh khac: handler chua chay");
  unblock_sig(SIGUSR1);
  check(usr1_count == 1, "mo chan -> handler chay dung 1 lan");
  set_handler(SIGUSR1, SIG_DFL);
}

// Test 10 (DL-10): signal có handler ngắt read() đang chờ; read trả -1,
// handler chạy, tiến trình tiếp tục sống (không bị kết thúc)
static void
test_interrupt_with_handler(void)
{
  printf("Test 10 (DL-10): signal co handler ngat read() dang cho\n");
  int ready[2], block[2];
  if (pipe(ready) < 0 || pipe(block) < 0) {
    check(0, "pipe");
    return;
  }
  int pid = fork();
  if (pid == 0) {
    char c;
    close(ready[0]);
    close(block[1]);
    usr1_count = 0;
    set_handler(SIGUSR1, on_usr1);
    write(ready[1], "r", 1);
    int r = 0;
    if (usr1_count == 0)
      r = read(block[0], &c, 1); // ngủ tới khi bị signal ngắt
    else
      r = -1;
    exit((r == -1 && usr1_count == 1) ? 5 : 1);
  }
  close(ready[1]);
  close(block[0]);
  char c;
  read(ready[0], &c, 1);
  spin(1000000);
  check(kill(pid, SIGUSR1) == 0, "kill(child dang ngu, SIGUSR1) == 0");
  int status = 0;
  wait(&status);
  check(status == 5, "read() tra -1, handler chay 1 lan, con song va exit(5)");
  close(ready[0]);
  close(block[1]);
}

// Test 10b (DL-10): lặp 500 vòng "con vừa vào read() thì cha gửi signal".
// Nếu signal rơi vào khe giữa lúc kiểm tra và lúc ngủ mà bị mất, con chỉ
// thức dậy nhờ alarm dự phòng -> đếm là 1 lần mất wakeup.
#define NLOOP 500
static volatile int alrm_count = 0;

static void
on_alrm(int sig)
{
  alrm_count++;
}

static void
test_no_lost_wakeup(void)
{
  int ready[2], block[2];
  if (pipe(ready) < 0 || pipe(block) < 0) {
    check(0, "pipe");
    return;
  }
  int pid = fork();
  if (pid == 0) {
    char c;
    close(ready[0]);
    close(block[1]);
    usr1_count = 0;
    alrm_count = 0;
    set_handler(SIGUSR1, on_usr1);
    set_handler(SIGALRM, on_alrm);
    int lost = 0;
    for (int i = 0; i < NLOOP; i++) {
      int before = usr1_count;
      alarm(3);
      write(ready[1], "r", 1);
      if (usr1_count == before)
        read(block[0], &c, 1);
      alarm(0);
      while (usr1_count == before)
        ;
      if (alrm_count) {
        lost++;
        alrm_count = 0;
      }
    }
    exit(lost > 100 ? 100 : lost);
  }
  close(ready[1]);
  close(block[0]);
  char c;
  for (int i = 0; i < NLOOP; i++) {
    read(ready[0], &c, 1);
    kill(pid, SIGUSR1);
  }
  int status = -1;
  wait(&status);
  check(status == 0, "500 vong gui signal luc con vua vao read(): 0 lan mat "
                     "wakeup");
  close(ready[0]);
  close(block[1]);
}

// Test 9 + 12: signal bị SIG_IGN / bị chặn KHÔNG được ngắt read() đang chờ
static void
test_no_interrupt(int sig, int use_block, int code, char *name)
{
  int ready[2], data[2];
  if (pipe(ready) < 0 || pipe(data) < 0) {
    check(0, "pipe");
    return;
  }
  int pid = fork();
  if (pid == 0) {
    char c;
    close(ready[0]);
    close(data[1]);
    if (use_block)
      block_sig(sig);
    else
      set_handler(sig, SIG_IGN);
    write(ready[1], "r", 1);
    int r = read(data[0], &c, 1);
    exit((r == 1 && c == 'x') ? code : 1);
  }
  close(ready[1]);
  close(data[0]);
  char c;
  read(ready[0], &c, 1);
  spin(1000000);
  kill(pid, sig);
  spin(1000000);
  write(data[1], "x", 1); // con phải vẫn đang chờ và nhận được dữ liệu
  int status = 0;
  wait(&status);
  check(status == code, name);
  close(ready[0]);
  close(data[1]);
}

// Test 11: stress đa CPU - nhiều tiến trình đồng thời kill() một nạn nhân
#define NSENDER 4
#define NSEND   200
static void
test_multicpu_stress(void)
{
  printf("Test 11: stress da CPU (%d tien trinh x %d signal)\n", NSENDER,
         NSEND);

  // 11a: nạn nhân chặn SIGUSR1/SIGUSR2, các sender bắn đồng thời,
  // mở chặn -> mỗi signal chạy handler đúng 1 lần (không mất bit, có gộp)
  int done[2], res[2];
  if (pipe(done) < 0 || pipe(res) < 0) {
    check(0, "pipe");
    return;
  }
  int victim = fork();
  if (victim == 0) {
    char c;
    close(done[1]);
    close(res[0]);
    usr1_count = usr2_count = 0;
    set_handler(SIGUSR1, on_usr1);
    set_handler(SIGUSR2, on_usr2);
    block_sig(SIGUSR1);
    block_sig(SIGUSR2);
    write(res[1], "r", 1);
    while (read(done[0], &c, 1) != 1)
      ;
    int before = usr1_count + usr2_count;
    unblock_sig(SIGUSR1);
    unblock_sig(SIGUSR2);
    char out[3] = {before, usr1_count, usr2_count};
    write(res[1], out, 3);
    exit(0);
  }
  close(done[0]);
  close(res[1]);
  char c;
  read(res[0], &c, 1);

  int okall = 1;
  for (int s = 0; s < NSENDER; s++) {
    if (fork() == 0) {
      for (int i = 0; i < NSEND; i++)
        if (kill(victim, (i & 1) ? SIGUSR2 : SIGUSR1) != 0)
          exit(1);
      exit(0);
    }
  }
  for (int s = 0; s < NSENDER; s++) {
    int st = 0;
    wait(&st);
    if (st != 0)
      okall = 0;
  }
  check(okall, "moi lenh kill() dong thoi deu tra 0");
  write(done[1], "d", 1);
  char out[3] = {9, 9, 9};
  read(res[0], out, 3);
  int st = 0;
  wait(&st);
  check(st == 0, "nan nhan song sot va thoat binh thuong");
  check(out[0] == 0, "khi con chan: handler chua chay lan nao");
  check(out[1] == 1 && out[2] == 1,
        "mo chan: SIGUSR1 va SIGUSR2 moi loai chay dung 1 lan");
  close(done[1]);
  close(res[0]);

  // 11b: nhiều tiến trình đồng thời gửi SIGKILL cho cùng một nhóm nạn nhân
  int victims[4];
  for (int v = 0; v < 4; v++) {
    victims[v] = fork();
    if (victims[v] == 0) {
      for (;;)
        spin(1000);
    }
  }
  for (int s = 0; s < NSENDER; s++) {
    if (fork() == 0) {
      for (int v = 0; v < 4; v++)
        kill(victims[v], SIGKILL);
      exit(0);
    }
  }
  int nkilled = 0, nsender = 0;
  for (int i = 0; i < 4 + NSENDER; i++) {
    int st2 = 0;
    int w = wait(&st2);
    int isvictim = 0;
    for (int v = 0; v < 4; v++)
      if (w == victims[v])
        isvictim = 1;
    if (isvictim && st2 == -1)
      nkilled++;
    else if (!isvictim && st2 == 0)
      nsender++;
  }
  check(nkilled == 4 && nsender == NSENDER,
        "SIGKILL dong thoi: 4 nan nhan chet (-1), sender thoat binh thuong");
}

// Test 13 (DL-14): gửi signal tới tiến trình ZOMBIE (đã exit, cha chưa wait)
static void
test_zombie(void)
{
  printf("Test 13 (DL-14): gui signal toi tien trinh ZOMBIE\n");
  int pid = fork();
  if (pid == 0)
    exit(7); // con thoát ngay -> thành ZOMBIE
  pause(5);  // cha ngủ 5 tick, CHƯA wait, để con kịp exit
  check(kill(pid, SIGUSR1) == -1, "kill(zombie, SIGUSR1) == -1");
  int status = 0;
  int w = wait(&status);
  check(w == pid && status == 7, "wait() van nhan dung exit status 7");
}

// Test 14 (DL-15): SIGKILL vẫn kết thúc tiến trình đã chặn hết signal và đang
// ngủ trong pause()
static void
test_sigkill_blocked_all(void)
{
  printf("Test 14 (DL-15): SIGKILL khi da chan het signal va dang pause\n");
  int ready[2];
  if (pipe(ready) < 0) {
    check(0, "pipe");
    return;
  }
  int pid = fork();
  if (pid == 0) {
    close(ready[0]);
    unsigned int all = 0xFFFFFFFF;
    sigprocmask(SIG_SETMASK, &all, 0); // xin chặn TẤT CẢ signal
    unsigned int cur = 0;
    sigprocmask(SIG_BLOCK, 0, &cur);    // đọc lại mask thực tế
    write(ready[1], &cur, sizeof(cur)); // báo mask cho cha
    pause(0x7fffffff);                  // ngủ "vô hạn"
    exit(0);                            // không bao giờ tới đây
  }
  close(ready[1]);
  unsigned int cur = 0;
  read(ready[0], &cur, sizeof(cur));
  check((cur & (1U << SIGKILL)) == 0,
        "SIGKILL khong nam trong mask (kernel khong cho chan)");
  check((cur & (1U << SIGUSR1)) != 0, "cac signal khac da bi chan");
  pause(2); // cho con kịp vào pause()
  check(kill(pid, SIGKILL) == 0, "kill(child, SIGKILL) == 0");
  int status = 0;
  int w = wait(&status);
  check(w == pid && status == -1, "con ket thuc voi status -1, khong treo");
  close(ready[0]);
}

// Test 15 (DL-16): tự gửi signal có handler -> handler đã chạy xong ngay khi
// kill() trả về (signal được giao ở lần trở về user mode của chính syscall đó)
static void
test_self_send_handler(void)
{
  printf("Test 15 (DL-16): tu gui signal co handler\n");
  usr1_count = 0;
  check(set_handler(SIGUSR1, on_usr1) == 0, "sigaction(SIGUSR1, handler) == 0");
  int r = kill(getpid(), SIGUSR1);
  int seen = usr1_count; // đọc NGAY sau khi kill() trả về
  check(r == 0, "kill(self, SIGUSR1) == 0");
  check(seen == 1, "handler da chay xong ngay khi kill() tra ve");
  set_handler(SIGUSR1, SIG_DFL);
}
static void
test_unsupported_signal(void)
{
  printf("Test 16 (DL-17): signal khong duoc ho tro\n");
  check(kill(getpid(), 5) == -1, "kill(self, 5) == -1");
  check(kill(getpid(), 31) == -1, "kill(self, 31) == -1");

  // Signal co ho tro nhung dang SIG_IGN van phai tra 0.
  check(set_handler(SIGUSR2, SIG_IGN) == 0, "sigaction(SIGUSR2, SIG_IGN) == 0");
  check(kill(getpid(), SIGUSR2) == 0, "kill(self, SIGUSR2 bi IGN) == 0");
  set_handler(SIGUSR2, SIG_DFL);

  // Con dang ngu trong read(): signal khong ho tro khong duoc danh thuc no.
  int fd[2];
  pipe(fd);
  int pid = fork();
  if (pid == 0) {
    close(fd[1]);
    char c;
    int n = read(fd[0], &c, 1); // chi tra ve khi cha ghi
    exit(n == 1 ? 3 : 4);
  }
  close(fd[0]);
  pause(5);
  check(kill(pid, 5) == -1, "kill(con dang ngu, 5) == -1");
  pause(5);
  write(fd[1], "x", 1);
  close(fd[1]);
  int status = 0;
  wait(&status);
  check(status == 3,
        "con khong bi danh thuc nham, read() nhan du lieu binh thuong");
}

static void
test_default_actions(void)
{
  printf("Test 17 (DL-18): hanh vi mac dinh (SIG_DFL) cua 7 signal\n");
  int sigs[7] = {SIGHUP, SIGINT, SIGQUIT, SIGUSR1, SIGUSR2, SIGALRM, SIGTERM};
  char *names[7] = {
    "SIGHUP mac dinh: con ket thuc voi -1",
    "SIGINT mac dinh: con ket thuc voi -1",
    "SIGQUIT mac dinh: con ket thuc voi -1",
    "SIGUSR1 mac dinh: con ket thuc voi -1",
    "SIGUSR2 mac dinh: con ket thuc voi -1",
    "SIGALRM mac dinh: con ket thuc voi -1",
    "SIGTERM mac dinh: con ket thuc voi -1",
  };

  for (int i = 0; i < 7; i++) {
    int fd[2];
    pipe(fd);
    int pid = fork();
    if (pid == 0) {
      // Dua ve trang thai sach: SIG_DFL, khong chan signal nao.
      set_handler(sigs[i], SIG_DFL);
      unsigned int zero = 0;
      sigprocmask(SIG_SETMASK, &zero, 0);
      close(fd[1]);
      char c;
      read(fd[0], &c, 1); // ngu cho toi khi bi signal
      exit(0);            // chi toi day neu signal KHONG giet con
    }
    close(fd[0]);
    pause(2);
    int r = kill(pid, sigs[i]);
    close(
      fd[1]); // neu con chua chet, read() tra 0 va con exit(0) -> test FAIL, khong treo
    int status = 0;
    wait(&status);
    check(r == 0 && status == -1, names[i]);
  }
}

// ---------------------------------------------------------------------------
// Test 18 (DL-19): SIGALRM sinh ra tu timer interrupt (CPU 0, sig_alarm_check)
// danh thuc tien trinh dang ngu trong read() / wait() / pause().
// Moi ca chay trong mot tien trinh con rieng, con tra ket qua qua exit status:
// 10 = dung ky vong. Cha ghi 1 byte vao pipe sau 30 tick de con khong bi treo
// neu alarm KHONG danh thuc no (khi do con nhan duoc du lieu -> sai ky vong).
// ---------------------------------------------------------------------------
#define AL_READ_HANDLER  0
#define AL_WAIT_HANDLER  1
#define AL_PAUSE_HANDLER 2
#define AL_READ_IGN      3
#define AL_READ_BLOCKED  4
#define AL_READ_DFL      5

static int
alarm_case_child(int mode, int rfd)
{
  unsigned int zero = 0, alrm = 1U << SIGALRM;
  sigprocmask(SIG_SETMASK, &zero, 0);
  alrm_count = 0;
  char c;

  if (mode == AL_READ_IGN)
    set_handler(SIGALRM, SIG_IGN);
  else if (mode == AL_READ_DFL)
    set_handler(SIGALRM, SIG_DFL);
  else
    set_handler(SIGALRM, on_alrm);

  if (mode == AL_READ_HANDLER) {
    alarm(5);
    int r = read(rfd, &c, 1);
    return (r == -1 && alrm_count == 1) ? 10 : 1;
  }
  if (mode == AL_WAIT_HANDLER) {
    int gc = fork();
    if (gc == 0) {
      pause(200);
      exit(0);
    }
    alarm(5);
    int r = wait(0);
    int seen = alrm_count;
    kill(gc, SIGKILL);
    wait(0);
    return (r == -1 && seen == 1) ? 10 : 1;
  }
  if (mode == AL_PAUSE_HANDLER) {
    alarm(5);
    int t0 = uptime();
    int r = pause(100);
    int dt = uptime() - t0;
    return (r == -1 && alrm_count == 1 && dt < 100) ? 10 : 1;
  }
  if (mode == AL_READ_IGN) {
    alarm(5);
    int r = read(rfd, &c, 1);
    return (r == 1) ? 10 : 1;
  }
  if (mode == AL_READ_BLOCKED) {
    sigprocmask(SIG_BLOCK, &alrm, 0);
    alarm(5);
    int r = read(rfd, &c, 1);
    int before = alrm_count;
    sigprocmask(SIG_UNBLOCK, &alrm, 0); // handler phai chay ngay tai day
    return (r == 1 && before == 0 && alrm_count == 1) ? 10 : 1;
  }
  // AL_READ_DFL: SIGALRM phai ket thuc con truoc khi read() tra ve.
  alarm(5);
  read(rfd, &c, 1);
  return 1;
}

static int
run_alarm_case(int mode)
{
  int fd[2];
  pipe(fd);
  int pid = fork();
  if (pid == 0) {
    close(fd[1]);
    exit(alarm_case_child(mode, fd[0]));
  }
  close(fd[0]);
  pause(30);
  write(fd[1], "x", 1);
  close(fd[1]);
  int status = 0;
  wait(&status);
  return status;
}

static void
test_alarm_wakeup(void)
{
  printf("Test 18 (DL-19): SIGALRM tu timer danh thuc tien trinh dang ngu\n");
  check(run_alarm_case(AL_READ_HANDLER) == 10,
        "read() dang cho + handler: read tra -1, handler chay 1 lan");
  check(run_alarm_case(AL_WAIT_HANDLER) == 10,
        "wait() dang cho + handler: wait tra -1, handler chay 1 lan");
  check(run_alarm_case(AL_PAUSE_HANDLER) == 10,
        "pause(100) + handler: pause tra -1 truoc 100 tick");
  check(run_alarm_case(AL_READ_IGN) == 10,
        "SIG_IGN: read() khong bi ngat, nhan du lieu binh thuong");
  check(run_alarm_case(AL_READ_BLOCKED) == 10,
        "bi chan: read() khong bi ngat; mo chan -> handler chay");
  check(run_alarm_case(AL_READ_DFL) == -1,
        "SIG_DFL: SIGALRM ket thuc con voi status -1");
}

// ---------------------------------------------------------------------------
// Test 19 (DL-20): stress alarm + kill dong thoi tren nhieu CPU.
// 4 tien trinh "worker" moi tien trinh tu re-arm alarm(1) trong handler cho du
// 50 lan SIGALRM; dong thoi 2 tien trinh "killer" lien tuc gui SIGUSR1 vao ca 4.
// Signal tu timer (CPU 0) va tu kill() (CPU khac) cung danh vao pending_signals
// duoi p->lock. PASS khi: moi worker dem du 50 SIGALRM (khong mat alarm nao),
// nhan SIGUSR1 it nhat 1 lan, va xong truoc gioi han 500 tick (khong treo).
// ---------------------------------------------------------------------------
#define ST_WORKERS 4
#define ST_KILLERS 2
#define ST_ALARMS  50
#define ST_LIMIT   500

static volatile int st_alrm = 0;
static volatile int st_usr1 = 0;

static void
st_on_alrm(int sig)
{
  st_alrm++;
  if (st_alrm < ST_ALARMS)
    alarm(1); // re-arm ngay trong handler
}

static void
st_on_usr1(int sig)
{
  st_usr1++;
}

static int
stress_worker(void)
{
  unsigned int zero = 0;
  sigprocmask(SIG_SETMASK, &zero, 0);
  st_alrm = 0;
  st_usr1 = 0;
  set_handler(SIGUSR1, st_on_usr1);
  set_handler(SIGALRM, st_on_alrm);

  int t0 = uptime();
  alarm(1);
  // pause() bi ngat boi SIGALRM hoac SIGUSR1 deu tra -1; vong lap kiem tra lai.
  while (st_alrm < ST_ALARMS && uptime() - t0 < ST_LIMIT)
    pause(5);

  if (st_alrm != ST_ALARMS)
    return 1; // mat alarm hoac qua gioi han thoi gian
  if (st_usr1 < 1)
    return 2; // khong nhan duoc SIGUSR1 nao
  return 10;
}

static void
test_alarm_kill_stress(void)
{
  printf(
    "Test 19 (DL-20): stress alarm + kill dong thoi (4 worker, 2 killer)\n");
  int workers[ST_WORKERS], killers[ST_KILLERS];

  for (int i = 0; i < ST_WORKERS; i++) {
    workers[i] = fork();
    if (workers[i] == 0)
      exit(stress_worker());
  }
  for (int i = 0; i < ST_KILLERS; i++) {
    killers[i] = fork();
    if (killers[i] == 0) {
      for (;;) {
        for (int j = 0; j < 20; j++)
          for (int w = 0; w < ST_WORKERS; w++)
            kill(workers[w], SIGUSR1);
        pause(1);
      }
    }
  }

  // Killer khong bao gio tu thoat, nen ST_WORKERS lan wait() dau tien la worker.
  int ok = 0, lost = 0, no_usr1 = 0;
  for (int i = 0; i < ST_WORKERS; i++) {
    int status = 0;
    wait(&status);
    if (status == 10)
      ok++;
    else if (status == 2)
      no_usr1++;
    else
      lost++;
  }
  for (int i = 0; i < ST_KILLERS; i++)
    kill(killers[i], SIGKILL);
  for (int i = 0; i < ST_KILLERS; i++)
    wait(0);

  check(lost == 0, "moi worker dem du 50 SIGALRM trong gioi han thoi gian");
  check(no_usr1 == 0, "moi worker nhan duoc SIGUSR1 tu killer");
  check(ok == ST_WORKERS, "ca 4 worker ket thuc dung, khong treo");
}

// ---------------------------------------------------------------------------
// Test 20 (DL-21): kill don dap khi tien trinh dich fork/exit lien tuc.
// Tien trinh dich bo qua SIGUSR2 va lap 100 lan: fork -> con exit(i & 7) ->
// wait va kiem tra status. 3 tien trinh "killer" lien tuc gui SIGUSR2 vao
// dai 400 pid bat dau tu pid dich, nen kill() trung tien trinh o moi trang
// thai: dang tao, dang chay, ZOMBIE, da giai phong. Ma thoat cua tien trinh
// dich: 5 = dung; 9 = mot wait() nhan sai status; 8 = qua gioi han thoi gian.
// ---------------------------------------------------------------------------
#define KS_ROUNDS  100
#define KS_KILLERS 3
#define KS_RANGE   400
#define KS_LIMIT   1000

static int
kill_storm_target(void)
{
  int t0 = uptime();

  for (int i = 0; i < KS_ROUNDS; i++) {
    if (uptime() - t0 > KS_LIMIT) {
      int dt = uptime() - t0;
      printf("Test 20: %d rounds, elapsed %d ticks (TIMEOUT)\n", KS_ROUNDS, dt);
      return 8;
    }

    int c = fork();
    if (c < 0)
      return 9;

    if (c == 0)
      exit(i & 7);

    int status = -1;
    if (wait(&status) != c || status != (i & 7))
      return 9;
  }

  int dt = uptime() - t0;
  printf("Test 20: %d rounds, elapsed %d ticks\n", KS_ROUNDS, dt);

  return 5;
}

static void
test_kill_storm_fork_exit(void)
{
  printf("Test 20 (DL-21): kill don dap khi tien trinh dich fork/exit lien "
         "tuc\n");
  // Dich, cac con cua dich va killer deu ke thua SIG_IGN cho SIGUSR2.
  set_handler(SIGUSR2, SIG_IGN);
  int target = fork();
  if (target == 0)
    exit(kill_storm_target());

  int killers[KS_KILLERS];
  for (int k = 0; k < KS_KILLERS; k++) {
    killers[k] = fork();
    if (killers[k] == 0) {
      for (;;) {
        for (int pid = target; pid < target + KS_RANGE; pid++)
          kill(pid, SIGUSR2);
        pause(1); // nhường CPU trên CPUS=1 để không làm đói tiến trình đích
      }
    }
  }

  int status = 0;
  int w = wait(&status); // killer khong tu thoat nen day la tien trinh dich
  for (int k = 0; k < KS_KILLERS; k++)
    kill(killers[k], SIGKILL);
  for (int k = 0; k < KS_KILLERS; k++)
    wait(0);
  set_handler(SIGUSR2, SIG_DFL);

  check(w == target && status != 9,
        "moi wait() cua tien trinh dich nhan dung exit status");
  check(status != 8,
        "khong treo: 100 vong fork/exit xong trong gioi han thoi gian");
  check(status == 5,
        "tien trinh dich hoan tat va thoat binh thuong (status 5)");
}

// ---------------------------------------------------------------------------
// Test 21 (DL-22): signal qua exec (quyet dinh D6). Qua exec: mask va pending
// duoc giu, handler bi dat lai ve SIG_DFL, SIG_IGN duoc giu.
// killtest tu exec lai chinh no o che do phu "killtest exec-helper <ca> <fd>".
// ---------------------------------------------------------------------------
static void
exec_helper(int argc, char *argv[])
{
  int mode = atoi(argv[2]);
  if (mode == 1) {
    // Ca 1: SIGUSR1 bi chan va dang pending tu truoc exec.
    int fd = atoi(argv[3]);
    unsigned int cur = 0;
    sigprocmask(SIG_BLOCK, 0, &cur);
    write(fd, (cur & (1U << SIGUSR1)) ? "M" : "X", 1);
    unsigned int usr1 = 1U << SIGUSR1;
    sigprocmask(SIG_UNBLOCK, &usr1, 0); // pending + SIG_DFL -> ket thuc tai day
    exit(4);                            // chi toi day neu pending bi mat
  }
  // Ca 2: SIGUSR2 la SIG_IGN tu truoc exec.
  kill(getpid(), SIGUSR2);
  exit(0);
}

static void
test_signal_across_exec(void)
{
  printf(
    "Test 21 (DL-22): signal qua exec (mask, pending, handler, SIG_IGN)\n");

  // Ca 1: chan SIGUSR1, dang ky handler, tu gui de SIGUSR1 pending, roi exec.
  int fd[2];
  pipe(fd);
  int pid = fork();
  if (pid == 0) {
    close(fd[0]);
    unsigned int usr1 = 1U << SIGUSR1;
    sigprocmask(SIG_BLOCK, &usr1, 0);
    set_handler(SIGUSR1, on_usr1);
    kill(getpid(), SIGUSR1);
    // So fd viet thanh 2 chu so ("05"), atoi() doc lai duoc.
    char fdstr[3] = {'0' + fd[1] / 10, '0' + fd[1] % 10, 0};
    char *args[] = {"killtest", "exec-helper", "1", fdstr, 0};
    exec("/killtest", args);
    exit(1);
  }
  close(fd[1]);
  char c = 0;
  int n = read(fd[0], &c, 1);
  close(fd[0]);
  int status = 0;
  wait(&status);
  check(n == 1 && c == 'M', "mask duoc giu qua exec (SIGUSR1 van bi chan)");
  check(status == -1,
        "pending giu qua exec, handler ve SIG_DFL: mo chan -> ket thuc -1");

  // Ca 2: SIGUSR2 = SIG_IGN truoc exec, chuong trinh moi tu gui SIGUSR2.
  pid = fork();
  if (pid == 0) {
    set_handler(SIGUSR2, SIG_IGN);
    char *args[] = {"killtest", "exec-helper", "2", 0};
    exec("/killtest", args);
    exit(1);
  }
  status = -1;
  wait(&status);
  check(status == 0, "SIG_IGN duoc giu qua exec: tu gui SIGUSR2 van song");
}

int
main(int argc, char *argv[])
{
  if (argc >= 3 && strcmp(argv[1], "exec-helper") == 0)
    exec_helper(argc, argv); // che do phu cua Test 21, khong tro ve
  printf("\n=== KILLTEST - signal core ===\n");

  test_invalid_sig();
  test_invalid_pid();
  test_sigkill_running();
  test_sigkill_sleeping();
  test_default_action();
  test_signal_wakes_sleeper();
  test_signal_coalescing();
  test_signal_priority();
  printf("Test 9 (DL-09): SIG_IGN khong ket thuc tien trinh\n");
  set_handler(SIGUSR1, SIG_IGN);
  kill(getpid(), SIGUSR1);
  check(1, "kill(self, SIGUSR1) khi SIG_IGN: tien trinh van chay tiep");
  set_handler(SIGUSR1, SIG_DFL);
  test_no_interrupt(SIGUSR1, 0, 3, "SIG_IGN: read() van cho va nhan du lieu");
  test_interrupt_with_handler();
  test_no_lost_wakeup();
  test_multicpu_stress();
  printf("Test 12 (DL-12): signal bi chan khong ngat read() dang cho\n");
  test_no_interrupt(SIGUSR2, 1, 4, "bi chan: read() van cho va nhan du lieu");
  test_zombie();
  test_sigkill_blocked_all();
  test_self_send_handler();
  test_unsupported_signal();
  test_default_actions();
  test_alarm_wakeup();
  test_alarm_kill_stress();
  test_kill_storm_fork_exit();
  test_signal_across_exec();

  printf("=== Ket qua: %d PASS, %d FAIL ===\n", passed, failed);
  if (failed == 0)
    printf("killtest: ALL PASSED\n");
  exit(failed == 0 ? 0 : 1);
}
