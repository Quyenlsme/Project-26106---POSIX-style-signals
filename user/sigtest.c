// user/sigtest.c — Bộ kiểm thử hạ tầng Signal cho xv6-riscv
// Kiểm tra tính đúng đắn của các syscall: sigprocmask, alarm, sigaction, kill

#include "kernel/types.h"
#include "kernel/signal.h"
#include "user/user.h"

// Forward declarations
void test_sigprocmask(void);
void test_alarm(void);
void test_sigaction(void);
void test_kill(void);
void test_mask_pending_delivery(void);

// Đặt main() ở đầu file để main() nằm tại địa chỉ 0x0 trong ELF (chuẩn xv6 user program)
int
main(int argc, char *argv[])
{
  if (argc == 2 && strcmp(argv[1], "exec_alarm_check") == 0) {
    if (alarm(0) != 0)
      exit(1);
    pause(8);
    exit(0);
  }

  printf("\n========================================\n");
  printf("  SIGNAL SYSTEM INTEGRATION TEST\n");
  printf("========================================\n\n");

  test_sigprocmask();
  test_alarm();
  test_sigaction();
  test_kill();
  test_mask_pending_delivery();

  printf("========================================\n");
  printf("  ALL TESTS PASSED SUCCESSFULLY!\n");
  printf("========================================\n\n");

  exit(0);
}

int handler_called = 0;
static volatile int alrm_fired = 0;
static volatile int alrm_tick = 0;

void
custom_handler(int sig)
{
  handler_called++;
  printf("  -> [Handler] Received signal %d (count=%d)\n", sig, handler_called);
}

// Ghi nhận thời điểm handler SIGALRM thực thi để đo độ chính xác tick.
static void
alarm_accuracy_handler(int sig)
{
  alrm_tick = uptime();
  alrm_fired = 1;
}

void
test_sigprocmask(void)
{
  printf("=== 1. Test sigprocmask ===\n");

  unsigned int oldmask = 0;
  int ret;

  // Test 1.1: Chặn SIGUSR1 qua SIG_BLOCK
  unsigned int block_set = (1U << SIGUSR1);
  ret = sigprocmask(SIG_BLOCK, &block_set, &oldmask);
  if (ret < 0) {
    printf("  [FAIL] SIG_BLOCK failed\n");
    exit(1);
  }
  printf("  [PASS] SIG_BLOCK SIGUSR1 (ret=%d, oldmask=0x%x)\n", ret, oldmask);

  // Test 1.2: Đọc mask hiện tại (set = NULL)
  unsigned int cur_mask = 0;
  ret = sigprocmask(SIG_BLOCK, 0, &cur_mask);
  if (ret < 0 || (cur_mask & (1U << SIGUSR1)) == 0) {
    printf(
      "  [FAIL] Reading mask failed or SIGUSR1 not blocked (cur_mask=0x%x)\n",
      cur_mask);
    exit(1);
  }
  printf("  [PASS] Query current mask with set=NULL (mask=0x%x)\n", cur_mask);

  // Test 1.3: Cố tình chặn SIGKILL (phải bị sig_sanitize loại bỏ)
  unsigned int kill_set = (1U << SIGKILL);
  ret = sigprocmask(SIG_BLOCK, &kill_set, 0);
  sigprocmask(SIG_BLOCK, 0, &cur_mask);
  if (cur_mask & (1U << SIGKILL)) {
    printf("  [FAIL] SIGKILL was blocked! Invariant violated!\n");
    exit(1);
  }
  printf("  [PASS] Invariant: SIGKILL cannot be blocked (mask=0x%x)\n",
         cur_mask);

  // Test 1.4: Bỏ chặn SIGUSR1 qua SIG_UNBLOCK
  ret = sigprocmask(SIG_UNBLOCK, &block_set, &oldmask);
  sigprocmask(SIG_BLOCK, 0, &cur_mask);
  if (ret < 0 || (cur_mask & (1U << SIGUSR1)) != 0) {
    printf("  [FAIL] SIG_UNBLOCK failed\n");
    exit(1);
  }
  printf("  [PASS] SIG_UNBLOCK SIGUSR1 (ret=%d, cur_mask=0x%x)\n", ret,
         cur_mask);

  // Test 1.5: Tham số how không hợp lệ
  ret = sigprocmask(99, &block_set, 0);
  if (ret != -1) {
    printf("  [FAIL] Invalid how=99 expected -1, got %d\n", ret);
    exit(1);
  }
  printf("  [PASS] Invalid how=99 rejected with -1\n");

  unsigned int before_bad = 0;
  char *heap_end = sbrk(0);
  unsigned int *edge_set = (unsigned int *)(heap_end - 2);
  sigprocmask(SIG_BLOCK, 0, &before_bad);
  if (sigprocmask(SIG_BLOCK, (unsigned int *)0xdeadbeef, 0) != -1 ||
      sigprocmask(SIG_BLOCK, (unsigned int *)0x7fff0000, 0) != -1 ||
      sigprocmask(SIG_BLOCK, edge_set, 0) != -1) {
    printf("  [FAIL] MK-07b: invalid set pointer accepted\n");
    exit(1);
  }
  if (sigprocmask(SIG_BLOCK, &block_set, (unsigned int *)0xdeadbeef) != -1 ||
      sigprocmask(SIG_BLOCK, &block_set, (unsigned int *)0x7fff0000) != -1 ||
      sigprocmask(SIG_BLOCK, &block_set, edge_set) != -1) {
    printf("  [FAIL] MK-07b: invalid oldset pointer accepted\n");
    exit(1);
  }
  sigprocmask(SIG_BLOCK, 0, &cur_mask);
  if (cur_mask != before_bad) {
    printf("  [FAIL] MK-07b: mask mutated after failed copyout\n");
    exit(1);
  }
  printf("  [PASS] MK-07/MK-07b: invalid & page-boundary pointers rejected\n");

  printf("  => sigprocmask tests: ALL PASSED\n\n");
}

void
test_alarm(void)
{
  printf("=== 2. Test alarm ===\n");

  int ret;

  // Test 2.1: Đặt alarm lần đầu
  ret = alarm(10);
  if (ret != 0) {
    printf("  [FAIL] First alarm(10) expected 0, got %d\n", ret);
    exit(1);
  }
  printf("  [PASS] First alarm(10) returned 0\n");

  // Test 2.2: Thay thế deadline cũ, nhận lại số tick còn lại
  ret = alarm(25);
  if (ret <= 0) {
    printf("  [FAIL] Replacing alarm expected remaining > 0, got %d\n", ret);
    exit(1);
  }
  printf("  [PASS] Replaced alarm(25), remaining ticks returned: %d\n", ret);

  // Test 2.3: Hủy alarm bằng alarm(0)
  ret = alarm(0);
  if (ret <= 0) {
    printf("  [FAIL] alarm(0) expected remaining > 0, got %d\n", ret);
    exit(1);
  }
  printf("  [PASS] Canceled alarm(0), remaining ticks returned: %d\n", ret);

  // Test 2.4: Kiểm tra sau khi hủy, alarm(5) trả về 0
  ret = alarm(5);
  if (ret != 0) {
    printf("  [FAIL] alarm(5) after cancel expected 0, got %d\n", ret);
    exit(1);
  }
  alarm(0); // Dọn dẹp
  printf("  [PASS] Verified clean state after cancel\n");

  // Test 2.5: Tham số âm không hợp lệ
  ret = alarm(-5);
  if (ret != -1) {
    printf("  [FAIL] alarm(-5) expected -1, got %d\n", ret);
    exit(1);
  }
  printf("  [PASS] Negative ticks rejected with -1\n");

  // Test 2.6: AL-07 - Fork không thừa kế alarm
  alarm(100);
  int fpid = fork();
  if (fpid < 0) {
    printf("  [FAIL] fork failed in alarm test\n");
    exit(1);
  }
  if (fpid == 0) {
    // Tiến trình con: kiểm tra alarm(0) có trả về 0 không
    // Nếu con không thừa kế (alarm_deadline == 0), alarm(0) phải trả về 0
    int child_rem = alarm(0);
    if (child_rem != 0) {
      exit(1);
    }
    exit(0);
  }
  alarm(0); // Cha dọn dẹp timer
  int status = 0;
  wait(&status);
  if (status != 0) {
    printf("  [FAIL] AL-07: child process inherited alarm deadline!\n");
    exit(1);
  }
  printf("  [PASS] AL-07: child does not inherit alarm deadline after fork\n");

  // Đo độ chính xác độ trễ alarm(n) theo ticks ở cả chạy bận và pause.
  struct sigaction alrm_act, old_alrm_act;
  memset(&alrm_act, 0, sizeof(alrm_act));
  alrm_act.sa_handler = alarm_accuracy_handler;
  alrm_act.sa_restorer = sigrestorer;
  if (sigaction(SIGALRM, &alrm_act, &old_alrm_act) < 0) {
    printf("  [FAIL] AL-08: sigaction(SIGALRM) failed\n");
    exit(1);
  }
  int delays[4] = {1, 5, 10, 50};
  for (int i = 0; i < 4; i++) {
    int n = delays[i];

    alrm_fired = 0;
    int t0 = uptime();
    alarm(n);
    while (!alrm_fired)
      ;
    int dt = alrm_tick - t0;
    if (dt < n || dt > n + 3) {
      printf("  [FAIL] AL-08 busy n=%d expected [%d,%d], got %d\n", n, n, n + 3,
             dt);
      exit(1);
    }

    alrm_fired = 0;
    t0 = uptime();
    alarm(n);
    if (!alrm_fired) {
      int pr = pause(n + 20);
      if (pr != -1) {
        printf("  [FAIL] AL-08 pause n=%d expected -1, got %d\n", n, pr);
        exit(1);
      }
    }
    if (!alrm_fired) {
      printf("  [FAIL] AL-08 pause n=%d handler not called\n", n);
      exit(1);
    }
    dt = alrm_tick - t0;
    if (dt < n || dt > n + 3) {
      printf("  [FAIL] AL-08 pause n=%d expected [%d,%d], got %d\n", n, n,
             n + 3, dt);
      exit(1);
    }
  }
  sigaction(SIGALRM, &old_alrm_act, 0);
  printf(
    "  [PASS] AL-08: alarm tick accuracy verified for n=1,5,10,50 (busy & pause)\n");

  // Kiểm tra exec() hủy alarm đang chờ theo quyết định D6.
  int epid = fork();
  if (epid < 0) {
    printf("  [FAIL] AL-09: fork failed\n");
    exit(1);
  }
  if (epid == 0) {
    alarm(3);
    char *eargv[] = {"sigtest", "exec_alarm_check", 0};
    exec("sigtest", eargv);
    exit(1);
  }
  status = 0;
  wait(&status);
  if (status != 0) {
    printf("  [FAIL] AL-09: alarm was not cancelled after exec\n");
    exit(1);
  }
  printf("  [PASS] AL-09: exec cancels pending alarm\n");

  // Kiểm tra tham số âm không hợp lệ cho alarm() và setfg().
  if (alarm(-1) != -1 || setfg(-2) != -1) {
    printf("  [FAIL] MK-07b: alarm(-1) or setfg(-2) expected -1\n");
    exit(1);
  }
  printf("  [PASS] MK-07b: alarm(-1) and setfg(-2) rejected with -1\n");

  printf("  => alarm tests: ALL PASSED\n\n");
}

void
test_sigaction(void)
{
  printf("=== 3. Test sigaction ===\n");

  int ret;
  struct sigaction act, oldact;

  // Test 3.1: Đăng ký SIG_IGN cho SIGUSR1
  memset(&act, 0, sizeof(act));
  act.sa_handler = SIG_IGN;
  act.sa_flags = 0;
  act.sa_restorer = 0;

  ret = sigaction(SIGUSR1, &act, &oldact);
  if (ret < 0) {
    printf("  [FAIL] sigaction(SIGUSR1, SIG_IGN) failed\n");
    exit(1);
  }
  printf("  [PASS] sigaction(SIGUSR1, SIG_IGN) succeeded\n");

  // Test 3.2: Không thể can thiệp SIGKILL
  ret = sigaction(SIGKILL, &act, 0);
  if (ret != -1) {
    printf("  [FAIL] sigaction(SIGKILL) expected -1, got %d\n", ret);
    exit(1);
  }
  printf("  [PASS] Invariant: SIGKILL cannot be modified\n");

  // Test 3.3: Số hiệu signal không hợp lệ
  ret = sigaction(0, &act, 0);
  if (ret != -1) {
    printf("  [FAIL] sigaction(0) expected -1, got %d\n", ret);
    exit(1);
  }
  ret = sigaction(NSIG, &act, 0);
  if (ret != -1) {
    printf("  [FAIL] sigaction(NSIG) expected -1, got %d\n", ret);
    exit(1);
  }
  printf("  [PASS] Invalid signal numbers rejected\n");

  // Test 3.4: Đăng ký user handler có sa_restorer
  memset(&act, 0, sizeof(act));
  act.sa_handler = custom_handler;
  act.sa_mask = 0;
  act.sa_flags = 0;
  act.sa_restorer = sigrestorer;

  ret = sigaction(SIGUSR1, &act, &oldact);
  if (ret < 0) {
    printf("  [FAIL] sigaction with custom_handler failed\n");
    exit(1);
  }
  if (oldact.sa_handler != SIG_IGN) {
    printf("  [FAIL] oldact was not SIG_IGN\n");
    exit(1);
  }
  printf("  [PASS] Registered custom_handler and retrieved oldact correctly\n");

  // MK-07b: kiểm tra con trỏ chưa map, vắt biên trang và trùng act == oldact.
  char *top = sbrk(0);
  struct sigaction *edge_act = (struct sigaction *)(top - 4);
  struct sigaction sentinel;
  memset(&sentinel, 0, sizeof(sentinel));
  sentinel.sa_flags = 0x5a;
  if (sigaction(SIGUSR1, (struct sigaction *)0x7fff0000, &sentinel) != -1 ||
      sigaction(SIGUSR1, edge_act, &sentinel) != -1 ||
      sentinel.sa_flags != 0x5a) {
    printf("  [FAIL] MK-07b: invalid act pointer or mutated oldact\n");
    exit(1);
  }
  if (sigaction(SIGUSR1, 0, (struct sigaction *)0x7fff0000) != -1 ||
      sigaction(SIGUSR1, 0, edge_act) != -1) {
    printf("  [FAIL] MK-07b: invalid oldact pointer accepted\n");
    exit(1);
  }
  // Gọi sigaction(SIGUSR1, &alias, &alias): đổi sang SIG_IGN rồi đổi lại handler.
  struct sigaction alias, verify;
  memset(&alias, 0, sizeof(alias));
  alias.sa_handler = SIG_IGN;
  if (sigaction(SIGUSR1, &alias, &alias) != 0 ||
      alias.sa_handler != custom_handler) {
    printf("  [FAIL] MK-07b: sigaction aliasing (&alias, &alias) failed\n");
    exit(1);
  }
  if (sigaction(SIGUSR1, 0, &verify) != 0 || verify.sa_handler != SIG_IGN) {
    printf("  [FAIL] MK-07b: sigaction aliasing did not install new action\n");
    exit(1);
  }
  sigaction(SIGUSR1, &act, 0);
  printf("  [PASS] MK-07b: sigaction pointer bounds and aliasing verified\n");

  printf("  => sigaction tests: ALL PASSED\n\n");
}

void
test_kill(void)
{
  printf("=== 4. Test kill ===\n");

  int ret;

  // Test 4.1: Signal không hợp lệ
  ret = kill(getpid(), 0);
  if (ret != -1) {
    printf("  [FAIL] kill(self, 0) expected -1, got %d\n", ret);
    exit(1);
  }
  ret = kill(getpid(), NSIG);
  if (ret != -1) {
    printf("  [FAIL] kill(self, NSIG) expected -1, got %d\n", ret);
    exit(1);
  }
  printf("  [PASS] Invalid signal numbers rejected\n");

  // Test 4.2: PID không tồn tại
  ret = kill(99999, SIGUSR1);
  if (ret != -1) {
    printf("  [FAIL] kill(non-existent pid) expected -1, got %d\n", ret);
    exit(1);
  }
  printf("  [PASS] Non-existent PID rejected\n");

  printf("  => kill tests: ALL PASSED\n\n");
}

void
test_mask_pending_delivery(void)
{
  printf("=== 5. Test Mask -> Pending -> Unmask Delivery ===\n");

  handler_called = 0;

  // 1. Đăng ký handler cho SIGUSR1
  struct sigaction act;
  memset(&act, 0, sizeof(act));
  act.sa_handler = custom_handler;
  act.sa_mask = 0;
  act.sa_flags = 0;
  act.sa_restorer = sigrestorer;
  int ret = sigaction(SIGUSR1, &act, 0);
  if (ret < 0) {
    printf("  [FAIL] sigaction failed\n");
    exit(1);
  }

  // 2. Chặn SIGUSR1
  unsigned int mask = (1U << SIGUSR1);
  sigprocmask(SIG_BLOCK, &mask, 0);

  // 3. Gửi SIGUSR1 cho chính mình
  printf("  -> Sending SIGUSR1 to self while BLOCKED...\n");
  kill(getpid(), SIGUSR1);

  // Handler KHÔNG được phép chạy vì đang bị mask
  if (handler_called != 0) {
    printf("  [FAIL] Handler executed while signal was blocked!\n");
    exit(1);
  }
  printf("  [PASS] Signal remained pending, handler not called yet\n");

  // 4. Bỏ chặn SIGUSR1 -> Kernel phải delivery ngay khi syscall sigprocmask hoàn tất
  printf("  -> Unblocking SIGUSR1...\n");
  sigprocmask(SIG_UNBLOCK, &mask, 0);

  // Handler PHẢI được gọi đúng 1 lần
  if (handler_called != 1) {
    printf("  [FAIL] Handler not executed after unblock! (count=%d)\n",
           handler_called);
    exit(1);
  }
  printf("  [PASS] Pending signal delivered immediately upon unblock!\n");

  printf("  => Mask & Delivery integration: ALL PASSED\n\n");
}
