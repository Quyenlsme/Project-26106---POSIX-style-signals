
// user/regtest.c — Bộ kiểm thử Signal Handler & Khôi phục Context cho xv6-riscv (REG-01..REG-45)
// Đề tài 26106 — POSIX-style signals trên xv6-riscv
// Người viết: Trần Việt Hưng — Mở rộng kiểm thử Signal Handler đến REG-45 (HD-01..HD-21)

#include "kernel/types.h"
#include "kernel/signal.h"

#include "user/user.h"

// Bien va handler phuc vu REG-43 (HD-20).
static volatile int reg43_notify_fd = -1;

static void
reg43_restorer_probe(int sig)
{
  char marker = (sig == SIGUSR1) ? 'H' : 'X';

  if (reg43_notify_fd >= 0)
    (void)write(reg43_notify_fd, &marker, 1);
}

int handler_called = 0;
int fork_handler_called = 0;

void
fork_test_handler(int sig)
{
  if (sig == SIGUSR1)
    fork_handler_called++;
}

unsigned int handler_mask = 0;
// Bien va ham phuc vu REG-06
int nested_order[3];
int nested_count = 0;
int nested_error = 0;

void
nested_sigusr2_handler(int sig)
{
  if (sig == SIGUSR2) {
    nested_order[nested_count++] = 2;
  }
}

void
nested_sigusr1_handler(int sig)
{
  if (sig == SIGUSR1) {
    nested_order[nested_count++] = 1;

    // Gui SIGUSR2 ngay trong handler SIGUSR1
    if (kill(getpid(), SIGUSR2) < 0)
      nested_error = 1;

    // Danh dau handler SIGUSR2 da ket thuc va quay lai SIGUSR1
    nested_order[nested_count++] = 3;
  }
}

void
mask_handler(int sig)
{
  unsigned int current_mask = 0;

  if (sig == SIGUSR1) {
    handler_called++;
    sigprocmask(SIG_BLOCK, 0, &current_mask);
    handler_mask = current_mask;
  }
}

void
test_handler(int sig)
{
  if (sig == SIGUSR1 || sig == SIGUSR2)
    handler_called++;
}

// Biến và handler phục vụ REG-29 (HD-04: Bảo toàn a0)
static volatile int reg29_ran = 0;
void
reg29_handler(int sig)
{
  reg29_ran = 1;
}

// Biến và handler phục vụ REG-30 (HD-08: Chống đệ quy cùng signal)
static volatile int reg30_count = 0;
static volatile int reg30_nested = 0;
void
reg30_handler(int sig)
{
  reg30_count++;
  if (reg30_count == 1) {
    kill(getpid(), SIGUSR1);
    if (reg30_count != 1) {
      reg30_nested = 1;
    }
  }
}

// Biến và handler phục vụ REG-32 (HD-10: Căn lề stack 16-byte)
static volatile uint64 reg32_sp = 1;
void
reg32_handler(int sig)
{
  asm volatile("mv %0, sp" : "=r"(reg32_sp));
}

// Biến và handler phục vụ REG-33 (HD-03: Caller-saved registers t0-t6, a1-a7)
static volatile int reg33_ran = 0;
void
reg33_clobber_handler(int sig)
{
  reg33_ran = 1;
  asm volatile("li t0, 0xdead\n"
               "li t1, 0xdead\n"
               "li t2, 0xdead\n"
               "li t3, 0xdead\n"
               "li t4, 0xdead\n"
               "li t5, 0xdead\n"
               "li t6, 0xdead\n"
               "li a1, 0xdead\n"
               "li a2, 0xdead\n"
               "li a3, 0xdead\n"
               "li a4, 0xdead\n"
               "li a5, 0xdead\n"
               "li a6, 0xdead\n"
               "li a7, 0xdead\n" ::
                 : "t0", "t1", "t2", "t3", "t4", "t5", "t6", "a1", "a2", "a3",
                   "a4", "a5", "a6", "a7");
}

// Bien va handler phuc vu REG-34 (HD-11: Nested handlers 3 tang)
static volatile int reg34_log[6];
static volatile int reg34_count = 0;
static volatile int reg34_error = 0;

void
reg34_usr1_handler(int sig)
{
  if (sig != SIGUSR1) {
    reg34_error = 1;
    return;
  }

  if (reg34_count < 6)
    reg34_log[reg34_count++] = 1;
  else
    reg34_error = 1;

  if (kill(getpid(), SIGUSR2) < 0)
    reg34_error = 1;

  if (reg34_count < 6)
    reg34_log[reg34_count++] = 6;
  else
    reg34_error = 1;
}

void
reg34_usr2_handler(int sig)
{
  if (sig != SIGUSR2) {
    reg34_error = 1;
    return;
  }

  if (reg34_count < 6)
    reg34_log[reg34_count++] = 2;
  else
    reg34_error = 1;

  if (kill(getpid(), SIGALRM) < 0)
    reg34_error = 1;

  if (reg34_count < 6)
    reg34_log[reg34_count++] = 5;
  else
    reg34_error = 1;
}

void
reg34_alrm_handler(int sig)
{
  if (sig != SIGALRM) {
    reg34_error = 1;
    return;
  }

  if (reg34_count < 6)
    reg34_log[reg34_count++] = 3;
  else
    reg34_error = 1;

  if (reg34_count < 6)
    reg34_log[reg34_count++] = 4;
  else
    reg34_error = 1;
}

void
reg35_handler(int sig)
{
  // Handler khong can thuc hien gi.
}

// Bien va handler phuc vu REG-36 (HD-13)
static volatile int reg36_order[3];
static volatile int reg36_count = 0;
static volatile int reg36_error = 0;

void
reg36_usr1_handler(int sig)
{
  if (sig != SIGUSR1)
    reg36_error = 1;

  if (reg36_count < 3)
    reg36_order[reg36_count++] = SIGUSR1;
  else
    reg36_error = 1;
}

void
reg36_usr2_handler(int sig)
{
  if (sig != SIGUSR2)
    reg36_error = 1;

  if (reg36_count < 3)
    reg36_order[reg36_count++] = SIGUSR2;
  else
    reg36_error = 1;
}

void
reg36_alrm_handler(int sig)
{
  if (sig != SIGALRM)
    reg36_error = 1;

  if (reg36_count < 3)
    reg36_order[reg36_count++] = SIGALRM;
  else
    reg36_error = 1;
}

// Bien va handler phuc vu REG-37 (HD-14: sa_mask defer signal)
static volatile int reg37_order[4];
static volatile int reg37_count = 0;
static volatile int reg37_error = 0;

void
reg37_usr1_handler(int sig)
{
  if (sig != SIGUSR1)
    reg37_error = 1;

  // Ghi nhan SIGUSR1 handler bat dau.
  if (reg37_count < 4)
    reg37_order[reg37_count++] = 1;
  else
    reg37_error = 1;

  // Gui SIGUSR2 trong khi SIGUSR1 handler dang chay.
  if (kill(getpid(), SIGUSR2) < 0)
    reg37_error = 1;

  // Ghi nhan SIGUSR1 handler tiep tuc sau lenh kill.
  if (reg37_count < 4)
    reg37_order[reg37_count++] = 2;
  else
    reg37_error = 1;
}

void
reg37_usr2_handler(int sig)
{
  if (sig != SIGUSR2)
    reg37_error = 1;

  // SIGUSR2 chi duoc chay sau khi SIGUSR1 handler ket thuc.
  if (reg37_count < 4)
    reg37_order[reg37_count++] = 3;
  else
    reg37_error = 1;

  if (reg37_count < 4)
    reg37_order[reg37_count++] = 4;
  else
    reg37_error = 1;
}

// Bien va handler phuc vu REG-38 (HD-15)
static volatile unsigned int reg38_handler_mask = 0;
static volatile int reg38_handler_called = 0;
static volatile int reg38_error = 0;

void
reg38_usr1_handler(int sig)
{
  unsigned int current_mask = 0;

  if (sig != SIGUSR1)
    reg38_error = 1;

  reg38_handler_called++;

  if (sigprocmask(SIG_BLOCK, 0, &current_mask) < 0) {
    reg38_error = 1;
    return;
  }

  reg38_handler_mask = current_mask;
}

// Bien va handler phuc vu REG-39 (HD-16)
#define REG39_ROUNDS 5
#define REG39_PERIOD 10

static volatile int reg39_fired = 0;
static volatile int reg39_error = 0;

void
reg39_alrm_handler(int sig)
{
  if (sig != SIGALRM) {
    reg39_error = 1;
    return;
  }

  reg39_fired++;

  // Tu dang ky lai alarm cho den khi du 5 lan.
  if (reg39_fired < REG39_ROUNDS) {
    if (alarm(REG39_PERIOD) < 0)
      reg39_error = 1;
  }
}

// REG-40: HD-17 - Alarm overrun khi SIGALRM handler dang chay.
#define REG40_ROUNDS     10
#define REG40_BUSY_TICKS 3

static volatile int reg40_fired = 0;
static volatile int reg40_depth = 0;
static volatile int reg40_max_depth = 0;
static volatile int reg40_error = 0;
static volatile int reg40_handler_sp_set = 0;
static volatile uint64 reg40_handler_sp = 0;

static void
reg40_busy_ticks(int ticks)
{
  int start = uptime();
  while (uptime() - start < ticks) {
    // Moi lan uptime() tao mot diem tro ve user mode.
  }
}

void
reg40_alrm_handler(int sig)
{
  uint64 current_sp;
  unsigned int current_mask = 0;

  if (sig != SIGALRM)
    reg40_error = 1;

  reg40_depth++;
  if (reg40_depth > reg40_max_depth)
    reg40_max_depth = reg40_depth;
  if (reg40_depth > 1)
    reg40_error = 1;

  asm volatile("mv %0, sp" : "=r"(current_sp));
  if (!reg40_handler_sp_set) {
    reg40_handler_sp = current_sp;
    reg40_handler_sp_set = 1;
  } else if (reg40_handler_sp != current_sp) {
    reg40_error = 1;
  }

  if (sigprocmask(SIG_BLOCK, 0, &current_mask) < 0 ||
      !(current_mask & (1U << SIGALRM))) {
    // SIGALRM phai tu dong bi block trong handler cua chinh no.
    reg40_error = 1;
  }

  reg40_fired++;

  // Re-arm ngay dau handler. Alarm moi se het han trong luc handler
  // dang chay, nhung SIGALRM bi tu block nen chi duoc giu pending.
  if (reg40_fired < REG40_ROUNDS) {
    if (alarm(1) < 0)
      reg40_error = 1;
  }

  // Chu dong giu handler chay lau hon chu ky alarm.
  reg40_busy_ticks(REG40_BUSY_TICKS);

  reg40_depth--;
}

// REG-41: HD-18 - SIGALRM re-arm xen ke SIGUSR1 va nested LIFO.
#define REG41_ROUNDS        20
#define REG41_BUSY_TICKS    3
#define REG41_TIMEOUT_TICKS 300
#define REG41_CHILD_SENDS   1000

__asm__(".text\n"
        ".align 2\n"
        ".globl reg41_register_probe\n"
        ".type reg41_register_probe, @function\n"
        "reg41_register_probe:\n"

        // Tao stack frame 160 bytes, giu alignment 16 bytes.
        "addi sp, sp, -160\n"

        // Luu cac thanh ghi callee-saved ban dau.
        "sd s1, 0(sp)\n"
        "sd s2, 8(sp)\n"
        "sd s3, 16(sp)\n"
        "sd s4, 24(sp)\n"
        "sd s5, 32(sp)\n"
        "sd s6, 40(sp)\n"
        "sd s7, 48(sp)\n"
        "sd s8, 56(sp)\n"
        "sd s9, 64(sp)\n"
        "sd s10, 72(sp)\n"
        "sd s11, 80(sp)\n"
        "sd ra, 88(sp)\n"

        // Luu cac tham so dau vao.
        "sd a0, 96(sp)\n"
        "sd a1, 104(sp)\n"
        "sd a2, 112(sp)\n"
        "sd a3, 120(sp)\n"
        "sd a4, 128(sp)\n"
        "sw zero, 144(sp)\n"

        // Nap gia tri kiem thu vao s1-s11.
        "li s1, 0x401\n"
        "li s2, 0x402\n"
        "li s3, 0x403\n"
        "li s4, 0x404\n"
        "li s5, 0x405\n"
        "li s6, 0x406\n"
        "li s7, 0x407\n"
        "li s8, 0x408\n"
        "li s9, 0x409\n"
        "li s10, 0x40a\n"
        "li s11, 0x40b\n"

        // Mo mask: sigprocmask(SIG_SETMASK, runmask, 0).
        "li a0, 2\n"
        "ld a1, 96(sp)\n"
        "li a2, 0\n"
        "call sigprocmask\n"
        "bltz a0, .Lreg41_probe_fail\n"

        // Bat dau dem timeout.
        "call uptime\n"
        "sd a0, 136(sp)\n"

        // Cho du 20 SIGALRM hoac timeout 300 ticks.
        ".Lreg41_probe_loop:\n"
        "ld t0, 104(sp)\n"
        "lw t1, 0(t0)\n"
        "li t2, 20\n"
        "bge t1, t2, .Lreg41_probe_success\n"

        "call uptime\n"
        "ld t0, 136(sp)\n"
        "sub t1, a0, t0\n"
        "li t2, 300\n"
        "bge t1, t2, .Lreg41_probe_fail\n"
        "j .Lreg41_probe_loop\n"

        ".Lreg41_probe_success:\n"
        "li t0, 1\n"
        "sw t0, 144(sp)\n"
        "j .Lreg41_probe_block\n"

        ".Lreg41_probe_fail:\n"
        "sw zero, 144(sp)\n"

        // Block ca SIGUSR1 va SIGALRM, dong thoi doc mask cu.
        ".Lreg41_probe_block:\n"
        "li a0, 0\n"
        "ld a1, 112(sp)\n"
        "ld a2, 120(sp)\n"
        "call sigprocmask\n"
        "bgez a0, .Lreg41_probe_save\n"
        "sw zero, 144(sp)\n"

        // Ghi cac thanh ghi vua duoc kiem tra ra bo nho.
        ".Lreg41_probe_save:\n"
        "ld t0, 128(sp)\n"
        "sd s1, 0(t0)\n"
        "sd s2, 8(t0)\n"
        "sd s3, 16(t0)\n"
        "sd s4, 24(t0)\n"
        "sd s5, 32(t0)\n"
        "sd s6, 40(t0)\n"
        "sd s7, 48(t0)\n"
        "sd s8, 56(t0)\n"
        "sd s9, 64(t0)\n"
        "sd s10, 72(t0)\n"
        "sd s11, 80(t0)\n"

        // Tra ket qua trong a0.
        "lw a0, 144(sp)\n"

        // Khoi phuc thanh ghi cua ham goi.
        "ld ra, 88(sp)\n"
        "ld s1, 0(sp)\n"
        "ld s2, 8(sp)\n"
        "ld s3, 16(sp)\n"
        "ld s4, 24(sp)\n"
        "ld s5, 32(sp)\n"
        "ld s6, 40(sp)\n"
        "ld s7, 48(sp)\n"
        "ld s8, 56(sp)\n"
        "ld s9, 64(sp)\n"
        "ld s10, 72(sp)\n"
        "ld s11, 80(sp)\n"
        "addi sp, sp, 160\n"
        "ret\n"

        ".size reg41_register_probe, .-reg41_register_probe\n");

extern int reg41_register_probe(sigset_t *, volatile int *, sigset_t *,
                                sigset_t *, uint64 *);

static volatile int reg41_stage = 0;
static volatile int reg41_alarm_fired = 0;
static volatile int reg41_usr1_fired = 0;
static volatile int reg41_depth = 0;
static volatile int reg41_max_depth = 0;
static volatile int reg41_stack[4];
static volatile int reg41_error = 0;
static volatile int reg41_mask_error = 0;
static volatile int reg41_alarm_nested_in_usr1 = 0;
static volatile int reg41_usr1_nested_in_alarm = 0;

static void
reg41_busy_ticks(int ticks)
{
  int start = uptime();
  while (uptime() - start < ticks) {
    // Cho timer va tien trinh con co co hoi phat signal.
  }
}

static void
reg41_enter(int sig)
{
  int depth = reg41_depth;

  if (depth < 0 || depth >= 4) {
    reg41_error = 1;
    return;
  }

  reg41_stack[depth] = sig;
  reg41_depth = depth + 1;
  if (reg41_depth > reg41_max_depth)
    reg41_max_depth = reg41_depth;
}

static void
reg41_leave(int sig)
{
  int depth = reg41_depth;

  if (depth <= 0 || reg41_stack[depth - 1] != sig) {
    // Moi handler phai unwind dung thu tu Last In, First Out.
    reg41_error = 1;
    return;
  }

  reg41_depth = depth - 1;
}

void
reg41_usr1_handler(int sig)
{
  unsigned int current_mask = 0;
  unsigned int alarm_set = (1U << SIGALRM);
  int depth;

  if (sig != SIGUSR1)
    reg41_error = 1;

  reg41_enter(SIGUSR1);
  depth = reg41_depth;
  reg41_usr1_fired++;

  if (sigprocmask(SIG_BLOCK, 0, &current_mask) < 0 ||
      !(current_mask & (1U << SIGUSR1)) || !(current_mask & (1U << SIGALRM))) {
    // sa_mask cua SIGUSR1 phai block SIGALRM khi moi vao handler.
    reg41_mask_error = 1;
  }

  if (reg41_stage == 1 && depth == 1 && !reg41_alarm_nested_in_usr1) {
    // Pha 1: mo chan SIGALRM trong SIGUSR1 handler. Alarm da duoc
    // dat truoc do va se het han trong luc handler nay dang chay.
    if (sigprocmask(SIG_UNBLOCK, &alarm_set, 0) < 0)
      reg41_error = 1;

    reg41_busy_ticks(REG41_BUSY_TICKS);

    if (sigprocmask(SIG_BLOCK, &alarm_set, 0) < 0)
      reg41_error = 1;
  } else if (reg41_stage == 2 && depth == 2 && reg41_stack[0] == SIGALRM) {
    // Pha 2: SIGUSR1 dang duoc long ben trong SIGALRM handler.
    reg41_usr1_nested_in_alarm = 1;
  }

  reg41_leave(SIGUSR1);
}

void
reg41_alrm_handler(int sig)
{
  unsigned int current_mask = 0;
  unsigned int usr1_set = (1U << SIGUSR1);
  int depth;

  if (sig != SIGALRM)
    reg41_error = 1;

  reg41_enter(SIGALRM);
  depth = reg41_depth;
  reg41_alarm_fired++;

  if (sigprocmask(SIG_BLOCK, 0, &current_mask) < 0 ||
      !(current_mask & (1U << SIGALRM)) || !(current_mask & (1U << SIGUSR1))) {
    // sa_mask cua SIGALRM phai block SIGUSR1 khi moi vao handler.
    reg41_mask_error = 1;
  }

  if (reg41_stage == 1 && depth == 2 && reg41_stack[0] == SIGUSR1) {
    // Pha 1: SIGALRM duoc long ben trong SIGUSR1 handler.
    reg41_alarm_nested_in_usr1 = 1;
  }

  if (reg41_stage == 2) {
    // Re-arm 20 lan; khong tao alarm thu 21.
    if (reg41_alarm_fired < REG41_ROUNDS) {
      if (alarm(2) < 0)
        reg41_error = 1;
    }

    if (depth == 1) {
      // Pha 2: mo chan SIGUSR1 trong SIGALRM handler. Tien trinh
      // con lien tuc gui SIGUSR1, do do handler nay co the nested.
      if (sigprocmask(SIG_UNBLOCK, &usr1_set, 0) < 0)
        reg41_error = 1;

      reg41_busy_ticks(REG41_BUSY_TICKS);

      if (sigprocmask(SIG_BLOCK, &usr1_set, 0) < 0)
        reg41_error = 1;
    }
  }

  reg41_leave(SIGALRM);
}

// REG-44: HD-21 - Stress 1000 SIGUSR1 lien tiep va bao toan context.
#define REG44_ROUNDS        1000
#define REG44_TIMEOUT_TICKS 3000

static volatile int reg44_fired = 0;
static volatile int reg44_depth = 0;
static volatile int reg44_max_depth = 0;
static volatile int reg44_error = 0;
static volatile int reg44_mask_error = 0;
static volatile int reg44_handler_sp_set = 0;
static volatile uint64 reg44_handler_sp = 0;

static sigset_t reg44_runmask;
static sigset_t reg44_observed_mask;

static void
reg44_handler(int sig)
{
  uint64 current_sp;
  unsigned int current_mask = 0;

  if (sig != SIGUSR1)
    reg44_error = 1;

  reg44_depth++;

  if (reg44_depth > reg44_max_depth)
    reg44_max_depth = reg44_depth;

  if (reg44_depth > 1)
    reg44_error = 1;

  asm volatile("mv %0, sp" : "=r"(current_sp));

  if (!reg44_handler_sp_set) {
    reg44_handler_sp = current_sp;
    reg44_handler_sp_set = 1;
  } else if (reg44_handler_sp != current_sp) {
    reg44_error = 1;
  }

  // SIGUSR1 phai tu dong bi block trong handler cua chinh no.
  if (sigprocmask(SIG_BLOCK, 0, &current_mask) < 0 ||
      !(current_mask & (1U << SIGUSR1))) {
    reg44_mask_error = 1;
  }

  reg44_fired++;

  // Tu gui lai SIGUSR1. Signal nay se pending vi dang bi block.
  if (reg44_fired < REG44_ROUNDS) {
    if (kill(getpid(), SIGUSR1) < 0)
      reg44_error = 1;
  }

  reg44_depth--;
}

// Ham C duoc goi tu assembly probe.
int
reg44_run_chain(void)
{
  int start;

  // Mo chan SIGUSR1 va phat signal dau tien.
  if (sigprocmask(SIG_SETMASK, &reg44_runmask, 0) < 0)
    return -1;

  if (kill(getpid(), SIGUSR1) < 0)
    return -1;

  start = uptime();

  while (reg44_fired < REG44_ROUNDS) {
    if (uptime() - start >= REG44_TIMEOUT_TICKS)
      return -1;
  }

  // Sau khi handler cuoi cung ket thuc, chan SIGUSR1 lai.
  // Gia tri tra ve trong reg44_observed_mask la mask truoc khi block.
  if (sigprocmask(SIG_BLOCK, &(sigset_t){1U << SIGUSR1}, &reg44_observed_mask) <
      0)
    return -1;

  return 0;
}

// Assembly probe: giu s1-s11 trong suot chuoi 1000 signal.
__asm__(".text\n"
        ".align 2\n"
        ".globl reg44_register_probe\n"
        ".type reg44_register_probe, @function\n"
        "reg44_register_probe:\n"
        "addi sp, sp, -112\n"
        "sd s1, 0(sp)\n"
        "sd s2, 8(sp)\n"
        "sd s3, 16(sp)\n"
        "sd s4, 24(sp)\n"
        "sd s5, 32(sp)\n"
        "sd s6, 40(sp)\n"
        "sd s7, 48(sp)\n"
        "sd s8, 56(sp)\n"
        "sd s9, 64(sp)\n"
        "sd s10, 72(sp)\n"
        "sd s11, 80(sp)\n"
        "sd ra, 88(sp)\n"
        "sd a0, 96(sp)\n"

        // Nap gia tri kiem thu vao s1-s11.
        "li s1, 0x441\n"
        "li s2, 0x442\n"
        "li s3, 0x443\n"
        "li s4, 0x444\n"
        "li s5, 0x445\n"
        "li s6, 0x446\n"
        "li s7, 0x447\n"
        "li s8, 0x448\n"
        "li s9, 0x449\n"
        "li s10, 0x44a\n"
        "li s11, 0x44b\n"

        "call reg44_run_chain\n"

        // Luu ket qua cac thanh ghi.
        "ld t0, 96(sp)\n"
        "sd s1, 0(t0)\n"
        "sd s2, 8(t0)\n"
        "sd s3, 16(t0)\n"
        "sd s4, 24(t0)\n"
        "sd s5, 32(t0)\n"
        "sd s6, 40(t0)\n"
        "sd s7, 48(t0)\n"
        "sd s8, 56(t0)\n"
        "sd s9, 64(t0)\n"
        "sd s10, 72(t0)\n"
        "sd s11, 80(t0)\n"

        "ld ra, 88(sp)\n"
        "ld s1, 0(sp)\n"
        "ld s2, 8(sp)\n"
        "ld s3, 16(sp)\n"
        "ld s4, 24(sp)\n"
        "ld s5, 32(sp)\n"
        "ld s6, 40(sp)\n"
        "ld s7, 48(sp)\n"
        "ld s8, 56(sp)\n"
        "ld s9, 64(sp)\n"
        "ld s10, 72(sp)\n"
        "ld s11, 80(sp)\n"
        "addi sp, sp, 112\n"
        "ret\n"
        ".size reg44_register_probe, .-reg44_register_probe\n");

extern int reg44_register_probe(uint64 *);

int
main(int argc, char *argv[])
{
  struct sigaction act;
  // REG-28 child mode: verify signal state after exec
  if (argc == 2 && strcmp(argv[1], "exec-child") == 0) {
    struct sigaction usr1_action, usr2_action;
    sigset_t current_mask = 0;

    if (sigaction(SIGUSR1, 0, &usr1_action) < 0)
      exit(1);

    if (sigaction(SIGUSR2, 0, &usr2_action) < 0)
      exit(1);

    if (sigprocmask(SIG_BLOCK, 0, &current_mask) < 0)
      exit(1);

    if (usr1_action.sa_handler == SIG_DFL &&
        usr2_action.sa_handler == SIG_IGN && (current_mask & (1U << SIGUSR2))) {
      exit(0);
    }

    exit(1);
  }

  printf("\n===== SIGNAL REGISTER TEST =====\n");

  // REG-01: Kiem tra signal delivery
  handler_called = 0;

  act.sa_handler = test_handler;
  act.sa_mask = 0;
  act.sa_flags = 0;
  act.sa_restorer = sigrestorer;

  if (sigaction(SIGUSR1, &act, 0) < 0) {
    printf("REG-01 FAIL: sigaction\n");
    exit(1);
  }

  if (kill(getpid(), SIGUSR1) < 0) {
    printf("REG-01 FAIL: kill\n");
    exit(1);
  }

  if (handler_called == 1) {
    printf("REG-01 PASS: Signal handler was called\n");
  } else {
    printf("REG-01 FAIL: handler_called = %d\n", handler_called);
    exit(1);
  }

  // REG-02: Kiem tra bao toan thanh ghi s1-s11
  handler_called = 0;

  register uint64 r1 asm("s1") = 0x111;
  register uint64 r2 asm("s2") = 0x222;
  register uint64 r3 asm("s3") = 0x333;
  register uint64 r4 asm("s4") = 0x444;
  register uint64 r5 asm("s5") = 0x555;
  register uint64 r6 asm("s6") = 0x666;
  register uint64 r7 asm("s7") = 0x777;
  register uint64 r8 asm("s8") = 0x888;
  register uint64 r9 asm("s9") = 0x999;
  register uint64 r10 asm("s10") = 0xaaa;
  register uint64 r11 asm("s11") = 0xbbb;

  // Dua cac gia tri vao cac thanh ghi can kiem tra
  asm volatile(""
               :
               : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5), "r"(r6), "r"(r7),
                 "r"(r8), "r"(r9), "r"(r10), "r"(r11)
               : "memory");

  // Gui signal de kernel thuc hien signal delivery
  if (kill(getpid(), SIGUSR1) < 0) {
    printf("REG-02 FAIL: kill\n");
    exit(1);
  }

  // Doc lai gia tri cac thanh ghi sau khi handler ket thuc
  asm volatile(""
               : "=r"(r1), "=r"(r2), "=r"(r3), "=r"(r4), "=r"(r5), "=r"(r6),
                 "=r"(r7), "=r"(r8), "=r"(r9), "=r"(r10), "=r"(r11)
               :
               : "memory");

  if (handler_called != 1) {
    printf("REG-02 FAIL: handler_called = %d\n", handler_called);
    exit(1);
  }

  if (r1 != 0x111 || r2 != 0x222 || r3 != 0x333 || r4 != 0x444 || r5 != 0x555 ||
      r6 != 0x666 || r7 != 0x777 || r8 != 0x888 || r9 != 0x999 ||
      r10 != 0xaaa || r11 != 0xbbb) {
    printf("REG-02 FAIL: Register values were not preserved\n");
    printf("s1-s11: %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx\n", r1, r2, r3,
           r4, r5, r6, r7, r8, r9, r10, r11);
    exit(1);
  }

  printf("REG-02 PASS: s1-s11 preserved after signal\n");

  // REG-03: Kiem tra khoi phuc stack pointer sau sigreturn
  handler_called = 0;

  uint64 sp_before;
  uint64 sp_after;

  // Luu stack pointer truoc khi gui signal
  asm volatile("mv %0, sp" : "=r"(sp_before));

  if (kill(getpid(), SIGUSR1) < 0) {
    printf("REG-03 FAIL: kill\n");
    exit(1);
  }

  // Luu stack pointer sau khi signal handler ket thuc
  asm volatile("mv %0, sp" : "=r"(sp_after));

  if (handler_called != 1) {
    printf("REG-03 FAIL: handler was not called\n");
    exit(1);
  }

  if (sp_before != sp_after) {
    printf("REG-03 FAIL: stack pointer was not restored\n");
    printf("Before: %lx, After: %lx\n", sp_before, sp_after);
    exit(1);
  }

  printf("REG-03 PASS: stack pointer restored after sigreturn\n");

  // REG-04: Kiem tra signal bi block
  handler_called = 0;

  unsigned int mask = (1U << SIGUSR1);

  // Block SIGUSR1
  if (sigprocmask(SIG_BLOCK, &mask, 0) < 0) {
    printf("REG-04 FAIL: cannot block SIGUSR1\n");
    exit(1);
  }

  // Gui SIGUSR1 khi dang bi block
  if (kill(getpid(), SIGUSR1) < 0) {
    printf("REG-04 FAIL: kill\n");
    exit(1);
  }

  // Handler khong duoc chay khi signal dang bi block
  if (handler_called != 0) {
    printf("REG-04 FAIL: handler ran while signal was blocked\n");
    exit(1);
  }

  // Unblock SIGUSR1
  if (sigprocmask(SIG_UNBLOCK, &mask, 0) < 0) {
    printf("REG-04 FAIL: cannot unblock SIGUSR1\n");
    exit(1);
  }

  // Signal pending phai duoc xu ly sau khi unblock
  if (handler_called != 1) {
    printf("REG-04 FAIL: pending signal was not delivered\n");
    exit(1);
  }

  printf("REG-04 PASS: blocked signal delivered after unblock\n");

  // REG-05: Kiem tra khoi phuc signal mask sau handler
  handler_called = 0;
  handler_mask = 0;

  unsigned int initial_mask = (1U << SIGUSR2);
  unsigned int current_mask = 0;

  // Block SIGUSR2 truoc khi gui SIGUSR1
  if (sigprocmask(SIG_SETMASK, &initial_mask, 0) < 0) {
    printf("REG-05 FAIL: cannot set initial mask\n");
    exit(1);
  }

  // Dang ky handler moi
  act.sa_handler = mask_handler;
  act.sa_mask = 0;
  act.sa_flags = 0;
  act.sa_restorer = sigrestorer;

  if (sigaction(SIGUSR1, &act, 0) < 0) {
    printf("REG-05 FAIL: sigaction\n");
    exit(1);
  }

  // Gui SIGUSR1
  if (kill(getpid(), SIGUSR1) < 0) {
    printf("REG-05 FAIL: kill\n");
    exit(1);
  }

  if (handler_called != 1) {
    printf("REG-05 FAIL: handler was not called\n");
    exit(1);
  }

  // Kiem tra mask trong handler
  if (!(handler_mask & (1U << SIGUSR1)) || !(handler_mask & (1U << SIGUSR2))) {
    printf("REG-05 FAIL: handler mask is incorrect\n");
    printf("Handler mask: %x\n", handler_mask);
    exit(1);
  }

  // Doc mask sau khi handler ket thuc
  if (sigprocmask(SIG_BLOCK, 0, &current_mask) < 0) {
    printf("REG-05 FAIL: cannot read current mask\n");
    exit(1);
  }

  // SIGUSR2 phai van bi block, SIGUSR1 phai duoc unblock
  if (!(current_mask & (1U << SIGUSR2)) || (current_mask & (1U << SIGUSR1))) {
    printf("REG-05 FAIL: signal mask was not restored\n");
    printf("Current mask: %x\n", current_mask);
    exit(1);
  }

  printf("REG-05 PASS: signal mask restored after handler\n");

  // Don dep: unblock SIGUSR2
  unsigned int cleanup_mask = (1U << SIGUSR2);
  sigprocmask(SIG_UNBLOCK, &cleanup_mask, 0);

  // REG-06: Kiem tra nested signal handler
  nested_count = 0;
  nested_error = 0;

  struct sigaction act_usr1;
  struct sigaction act_usr2;

  act_usr1.sa_handler = nested_sigusr1_handler;
  act_usr1.sa_mask = 0;
  act_usr1.sa_flags = 0;
  act_usr1.sa_restorer = sigrestorer;

  act_usr2.sa_handler = nested_sigusr2_handler;
  act_usr2.sa_mask = 0;
  act_usr2.sa_flags = 0;
  act_usr2.sa_restorer = sigrestorer;

  if (sigaction(SIGUSR1, &act_usr1, 0) < 0 ||
      sigaction(SIGUSR2, &act_usr2, 0) < 0) {
    printf("REG-06 FAIL: sigaction\n");
    exit(1);
  }

  // Gui SIGUSR1 de bat dau chuoi nested signal
  if (kill(getpid(), SIGUSR1) < 0) {
    printf("REG-06 FAIL: kill SIGUSR1\n");
    exit(1);
  }

  if (nested_error) {
    printf("REG-06 FAIL: kill SIGUSR2 inside handler\n");
    exit(1);
  }

  if (nested_count != 3 || nested_order[0] != 1 || nested_order[1] != 2 ||
      nested_order[2] != 3) {
    printf("REG-06 FAIL: incorrect nested signal order\n");
    printf("Order: %d %d %d, count = %d\n", nested_order[0], nested_order[1],
           nested_order[2], nested_count);
    exit(1);
  }

  printf("REG-06 PASS: nested signal handler executed correctly\n");

  // REG-07: Kiem tra SIG_IGN
  handler_called = 0;

  act.sa_handler = SIG_IGN;
  act.sa_mask = 0;
  act.sa_flags = 0;
  act.sa_restorer = sigrestorer;

  if (sigaction(SIGUSR1, &act, 0) < 0) {
    printf("REG-07 FAIL: sigaction\n");
    exit(1);
  }

  // Gui SIGUSR1 khi signal duoc dat la SIG_IGN
  if (kill(getpid(), SIGUSR1) < 0) {
    printf("REG-07 FAIL: kill\n");
    exit(1);
  }

  // Handler cu khong duoc goi
  if (handler_called != 0) {
    printf("REG-07 FAIL: ignored signal still invoked handler\n");
    exit(1);
  }

  printf("REG-07 PASS: SIG_IGN ignored the signal\n");

  // REG-08: Kiem tra SIG_DFL
  int pid;
  int status = 0;

  pid = fork();

  if (pid < 0) {
    printf("REG-08 FAIL: fork\n");
    exit(1);
  }

  if (pid == 0) {
    struct sigaction default_act;

    default_act.sa_handler = SIG_DFL;
    default_act.sa_mask = 0;
    default_act.sa_flags = 0;
    default_act.sa_restorer = sigrestorer;

    if (sigaction(SIGUSR1, &default_act, 0) < 0)
      exit(2);

    // Gui signal co hanh vi mac dinh ket thuc tien trinh
    kill(getpid(), SIGUSR1);

    // Neu van chay den day thi SIG_DFL khong hoat dong dung
    exit(3);
  }

  if (wait(&status) != pid) {
    printf("REG-08 FAIL: wait\n");
    exit(1);
  }

  if (status == -1) {
    printf("REG-08 PASS: SIG_DFL terminated child process\n");
  } else {
    printf("REG-08 FAIL: child exit status = %d\n", status);
    exit(1);
  }

  // REG-09: Kiem tra khong the block SIGKILL
  unsigned int kill_mask = (1U << SIGKILL);
  unsigned int check_mask = 0;

  // Co gang block SIGKILL
  if (sigprocmask(SIG_BLOCK, &kill_mask, 0) < 0) {
    printf("REG-09 FAIL: sigprocmask\n");
    exit(1);
  }

  // Doc lai signal mask
  if (sigprocmask(SIG_BLOCK, 0, &check_mask) < 0) {
    printf("REG-09 FAIL: cannot read signal mask\n");
    exit(1);
  }

  // SIGKILL khong duoc xuat hien trong blocked mask
  if (check_mask & (1U << SIGKILL)) {
    printf("REG-09 FAIL: SIGKILL was blocked\n");
    printf("Current mask: %x\n", check_mask);
    exit(1);
  }

  printf("REG-09 PASS: SIGKILL cannot be blocked\n");

  // REG-10: Kiem tra sigprocmask voi NULL
  unsigned int mask_before = 0;
  unsigned int mask_after = 0;

  // Tao mask ban dau chi block SIGUSR2
  unsigned int test_mask = (1U << SIGUSR2);

  if (sigprocmask(SIG_SETMASK, &test_mask, 0) < 0) {
    printf("REG-10 FAIL: cannot set initial mask\n");
    exit(1);
  }

  // Chi doc mask, khong thay doi mask
  if (sigprocmask(SIG_BLOCK, 0, &mask_before) < 0) {
    printf("REG-10 FAIL: cannot read mask\n");
    exit(1);
  }

  // Goi syscall voi ca hai con tro NULL
  if (sigprocmask(SIG_BLOCK, 0, 0) < 0) {
    printf("REG-10 FAIL: NULL arguments\n");
    exit(1);
  }

  // Doc lai mask
  if (sigprocmask(SIG_BLOCK, 0, &mask_after) < 0) {
    printf("REG-10 FAIL: cannot read mask again\n");
    exit(1);
  }

  if (mask_before != test_mask || mask_after != mask_before) {
    printf("REG-10 FAIL: signal mask changed unexpectedly\n");
    printf("Before: %x, After: %x\n", mask_before, mask_after);
    exit(1);
  }

  printf("REG-10 PASS: sigprocmask handles NULL arguments\n");

  // Don dep
  sigprocmask(SIG_UNBLOCK, &test_mask, 0);

  // REG-11: Test sigaction filters unsupported signals in sa_mask
  {
    struct sigaction act, oldact, checkact;

    act.sa_handler = SIG_IGN;
    act.sa_mask = (1U << SIGUSR2) | (1U << 20) | (1U << SIGKILL);
    act.sa_flags = 0;
    act.sa_restorer = 0;

    if (sigaction(SIGUSR1, &act, &oldact) < 0) {
      printf("REG-11 FAIL: sigaction registration failed\n");
      exit(1);
    } else if (sigaction(SIGUSR1, 0, &checkact) < 0) {
      printf("REG-11 FAIL: cannot read back sigaction\n");
      exit(1);
    } else if ((checkact.sa_mask & (1U << SIGUSR2)) == 0 ||
               (checkact.sa_mask & (1U << 20)) != 0 ||
               (checkact.sa_mask & (1U << SIGKILL)) != 0) {
      printf("REG-11 FAIL: sa_mask was not sanitized correctly\n");
      exit(1);
    } else {
      printf("REG-11 PASS: sigaction filters unsupported signals\n");
    }

    sigaction(SIGUSR1, &oldact, 0);
  }

  // REG-12: Test sigaction rejects invalid and unsupported signals
  {
    int pass = 1;

    if (sigaction(0, 0, 0) != -1)
      pass = 0;

    if (sigaction(-1, 0, 0) != -1)
      pass = 0;

    if (sigaction(NSIG, 0, 0) != -1)
      pass = 0;

    if (sigaction(SIGKILL, 0, 0) != -1)
      pass = 0;

    if (sigaction(5, 0, 0) != -1)
      pass = 0;

    if (sigaction(31, 0, 0) != -1)
      pass = 0;

    if (pass) {
      printf("REG-12 PASS: sigaction rejects invalid signals\n");
    } else {
      printf("REG-12 FAIL: sigaction accepted an invalid signal\n");
      exit(1);
    }
  }

  // REG-13: Test sigaction rejects unsupported flags
  {
    struct sigaction act;

    act.sa_handler = SIG_IGN;
    act.sa_mask = 0;
    act.sa_flags = 1;
    act.sa_restorer = 0;

    if (sigaction(SIGUSR1, &act, 0) == -1) {
      printf("REG-13 PASS: sigaction rejects unsupported flags\n");
    } else {
      printf("REG-13 FAIL: sigaction accepted unsupported flags\n");
      exit(1);
    }
  }

  // REG-14: Test sigaction requires sa_restorer
  {
    struct sigaction act;

    act.sa_handler = test_handler;
    act.sa_mask = 0;
    act.sa_flags = 0;
    act.sa_restorer = 0;

    if (sigaction(SIGUSR1, &act, 0) == -1) {
      printf("REG-14 PASS: sigaction rejects handler without restorer\n");
    } else {
      printf("REG-14 FAIL: sigaction accepted handler without restorer\n");
      exit(1);
    }
  }

  // REG-15: Test sigaction returns old action
  {
    struct sigaction act1, act2, oldact;

    act1.sa_handler = SIG_IGN;
    act1.sa_mask = 0;
    act1.sa_flags = 0;
    act1.sa_restorer = 0;

    act2.sa_handler = SIG_DFL;
    act2.sa_mask = 0;
    act2.sa_flags = 0;
    act2.sa_restorer = 0;

    if (sigaction(SIGUSR1, &act1, 0) < 0) {
      printf("REG-15 FAIL: cannot install first action\n");
      exit(1);
    } else if (sigaction(SIGUSR1, &act2, &oldact) < 0) {
      printf("REG-15 FAIL: cannot replace action\n");
      exit(1);
    } else if (oldact.sa_handler != SIG_IGN) {
      printf("REG-15 FAIL: old action was not returned\n");
      exit(1);
    } else {
      printf("REG-15 PASS: sigaction returns old action\n");
    }

    sigaction(SIGUSR1, &act2, 0);
  }

  // REG-16: Test sigaction rejects invalid user address
  {
    if (sigaction(SIGUSR1, (struct sigaction *)-1, 0) == -1) {
      printf("REG-16 PASS: sigaction rejects invalid act address\n");
    } else {
      printf("REG-16 FAIL: sigaction accepted invalid act address\n");
      exit(1);
    }
  }

  // REG-17: Test sigaction rejects invalid oldact address
  {
    if (sigaction(SIGUSR1, 0, (struct sigaction *)-1) == -1) {
      printf("REG-17 PASS: sigaction rejects invalid oldact address\n");
    } else {
      printf("REG-17 FAIL: sigaction accepted invalid oldact address\n");
      exit(1);
    }
  }

  // REG-18: Test sigprocmask rejects invalid how
  {
    sigset_t set = (1U << SIGUSR2);

    if (sigprocmask(99, &set, 0) != -1) {
      printf("REG-18 FAIL: invalid how was accepted\n");
      exit(1);
    } else {
      printf("REG-18 PASS: sigprocmask rejects invalid how\n");
    }
  }

  // REG-19: Test invalid how when set is NULL
  {
    sigset_t before, after;

    sigprocmask(SIG_BLOCK, 0, &before);

    int result = sigprocmask(99, 0, &after);

    if (result == 0 && before == after) {
      printf("REG-19 PASS: NULL set does not change signal mask\n");
    } else {
      printf("REG-19 FAIL: unexpected result with NULL set\n");
      exit(1);
    }
  }
  // REG-20: SIGKILL cannot be blocked using SIG_SETMASK
  {
    sigset_t set, oldset, newset;

    set = (1U << SIGKILL) | (1U << SIGUSR1);

    int result = sigprocmask(SIG_SETMASK, &set, &oldset);

    if (result == 0 && sigprocmask(SIG_BLOCK, 0, &newset) == 0 &&
        !(newset & (1U << SIGKILL)) && (newset & (1U << SIGUSR1))) {
      printf("REG-20 PASS: SIGKILL cannot be blocked using SIG_SETMASK\n");
    } else {
      printf("REG-20 FAIL: SIG_SETMASK did not sanitize SIGKILL\n");
      exit(1);
    }

    sigprocmask(SIG_SETMASK, &oldset, 0);
  }

  // REG-21: Test SIG_UNBLOCK
  {
    sigset_t set, oldset, newset;

    set = (1U << SIGUSR1) | (1U << SIGUSR2);

    sigprocmask(SIG_BLOCK, &set, &oldset);

    sigset_t unblock_set = (1U << SIGUSR1);
    int result = sigprocmask(SIG_UNBLOCK, &unblock_set, 0);

    sigprocmask(SIG_BLOCK, 0, &newset);

    if (result == 0 && !(newset & (1U << SIGUSR1)) &&
        (newset & (1U << SIGUSR2))) {
      printf("REG-21 PASS: SIG_UNBLOCK only unblocks requested signal\n");
    } else {
      printf("REG-21 FAIL: SIG_UNBLOCK modified unexpected signals\n");
      exit(1);
    }

    sigprocmask(SIG_SETMASK, &oldset, 0);
  }

  // REG-22: Test sigaction with both act and oldact
  {
    struct sigaction orig_action, old_action, new_action, returned_action;

    sigaction(SIGUSR1, 0, &orig_action);

    new_action.sa_handler = SIG_IGN;
    new_action.sa_mask = 0;
    new_action.sa_flags = 0;
    new_action.sa_restorer = 0;

    sigaction(SIGUSR1, &new_action, 0);

    new_action.sa_handler = SIG_DFL;

    int result = sigaction(SIGUSR1, &new_action, &old_action);

    sigaction(SIGUSR1, 0, &returned_action);

    if (result == 0 && old_action.sa_handler == SIG_IGN &&
        returned_action.sa_handler == SIG_DFL) {
      printf("REG-22 PASS: sigaction updates action and returns old action\n");
    } else {
      printf("REG-22 FAIL: sigaction did not handle both pointers correctly\n");
      exit(1);
    }

    sigaction(SIGUSR1, &orig_action, 0);
  }

  // REG-23: SIG_IGN does not require sa_restorer
  {
    struct sigaction old_action, new_action, current_action;

    sigaction(SIGUSR1, 0, &old_action);

    new_action.sa_handler = SIG_IGN;
    new_action.sa_mask = 0;
    new_action.sa_flags = 0;
    new_action.sa_restorer = 0;

    int result = sigaction(SIGUSR1, &new_action, 0);

    sigaction(SIGUSR1, 0, &current_action);

    if (result == 0 && current_action.sa_handler == SIG_IGN &&
        current_action.sa_restorer == 0) {
      printf("REG-23 PASS: SIG_IGN does not require sa_restorer\n");
    } else {
      printf("REG-23 FAIL: SIG_IGN incorrectly requires sa_restorer\n");
      exit(1);
    }

    sigaction(SIGUSR1, &old_action, 0);
  }

  // REG-24: Verify multiple pending signals are delivered
  {
    sigset_t set, oldset, newset;
    struct sigaction old_usr1, old_usr2, action;

    int before = handler_called;

    sigaction(SIGUSR1, 0, &old_usr1);
    sigaction(SIGUSR2, 0, &old_usr2);

    action.sa_handler = test_handler;
    action.sa_mask = 0;
    action.sa_flags = 0;
    action.sa_restorer = sigrestorer;

    sigaction(SIGUSR1, &action, 0);
    sigaction(SIGUSR2, &action, 0);

    set = (1U << SIGUSR1) | (1U << SIGUSR2);

    sigprocmask(SIG_BLOCK, &set, &oldset);

    kill(getpid(), SIGUSR1);
    kill(getpid(), SIGUSR2);

    sigprocmask(SIG_BLOCK, 0, &newset);

    printf("Before unblock: handler_called=%d\n", handler_called);
    printf("Blocked mask before unblock: %d\n", (int)newset);

    sigprocmask(SIG_UNBLOCK, &set, 0);

    printf("After unblock: handler_called=%d\n", handler_called);

    getpid();
    printf("After getpid: handler_called=%d\n", handler_called);

    printf("Expected handler_called=%d\n", before + 2);

    if (handler_called == before + 2) {
      printf("REG-24 PASS: Multiple pending signals were delivered\n");
    } else {
      printf("REG-24 FAIL: Not all pending signals were delivered\n");
      exit(1);
    }

    sigaction(SIGUSR1, &old_usr1, 0);
    sigaction(SIGUSR2, &old_usr2, 0);
    sigprocmask(SIG_SETMASK, &oldset, 0);
  }

  // REG-25: Verify signal handler is inherited after fork
  {
    struct sigaction old_action, action;
    int status;
    int pid, waited;

    sigaction(SIGUSR1, 0, &old_action);

    action.sa_handler = fork_test_handler;
    action.sa_mask = 0;
    action.sa_flags = 0;
    action.sa_restorer = sigrestorer;

    fork_handler_called = 0;

    if (sigaction(SIGUSR1, &action, 0) < 0) {
      printf("REG-25 FAIL: sigaction\n");
      exit(1);
    }

    pid = fork();

    if (pid < 0) {
      printf("REG-25 FAIL: fork\n");
      sigaction(SIGUSR1, &old_action, 0);
      exit(1);
    }

    if (pid == 0) {
      fork_handler_called = 0;

      if (kill(getpid(), SIGUSR1) < 0)
        exit(1);

      if (fork_handler_called == 1)
        exit(0);

      exit(1);
    }

    waited = wait(&status);

    sigaction(SIGUSR1, &old_action, 0);

    if (waited == pid && status == 0) {
      printf("REG-25 PASS: Child inherited signal handler after fork\n");
    } else {
      printf("REG-25 FAIL: Child did not inherit signal handler\n");
      exit(1);
    }
  }

  // REG-26: Child signal action changes must not affect parent
  {
    struct sigaction old_action, action, current_action;
    int pid, waited, status;

    sigaction(SIGUSR1, 0, &old_action);

    action.sa_handler = fork_test_handler;
    action.sa_mask = 0;
    action.sa_flags = 0;
    action.sa_restorer = sigrestorer;

    if (sigaction(SIGUSR1, &action, 0) < 0) {
      printf("REG-26 FAIL: parent sigaction\n");
      exit(1);
    }

    pid = fork();

    if (pid < 0) {
      printf("REG-26 FAIL: fork\n");
      sigaction(SIGUSR1, &old_action, 0);
      exit(1);
    }

    if (pid == 0) {
      action.sa_handler = SIG_IGN;
      action.sa_mask = 0;
      action.sa_flags = 0;
      action.sa_restorer = 0;

      if (sigaction(SIGUSR1, &action, 0) < 0)
        exit(1);

      sigaction(SIGUSR1, 0, &current_action);

      if (current_action.sa_handler == SIG_IGN)
        exit(0);

      exit(1);
    }

    waited = wait(&status);

    sigaction(SIGUSR1, 0, &current_action);

    sigaction(SIGUSR1, &old_action, 0);

    if (waited == pid && status == 0 &&
        current_action.sa_handler == fork_test_handler) {
      printf("REG-26 PASS: Child signal action change did not affect parent\n");
    } else {
      printf("REG-26 FAIL: Parent signal action was modified\n");
      exit(1);
    }
  }

  // REG-27: Pending signals must not be inherited after fork
  {
    struct sigaction old_action, action;
    sigset_t set, oldset;
    int before = handler_called;
    int pid, waited, status;

    sigaction(SIGUSR1, 0, &old_action);

    action.sa_handler = test_handler;
    action.sa_mask = 0;
    action.sa_flags = 0;
    action.sa_restorer = sigrestorer;

    if (sigaction(SIGUSR1, &action, 0) < 0) {
      printf("REG-27 FAIL: sigaction\n");
      exit(1);
    }

    set = (1U << SIGUSR1);

    if (sigprocmask(SIG_BLOCK, &set, &oldset) < 0) {
      printf("REG-27 FAIL: block signal\n");
      sigaction(SIGUSR1, &old_action, 0);
      exit(1);
    }

    // Queue SIGUSR1 in parent while it is blocked.
    if (kill(getpid(), SIGUSR1) < 0) {
      printf("REG-27 FAIL: kill\n");
      sigprocmask(SIG_SETMASK, &oldset, 0);
      sigaction(SIGUSR1, &old_action, 0);
      exit(1);
    }

    pid = fork();

    if (pid < 0) {
      printf("REG-27 FAIL: fork\n");
      sigprocmask(SIG_SETMASK, &oldset, 0);
      sigaction(SIGUSR1, &old_action, 0);
      exit(1);
    }

    if (pid == 0) {
      // Child must not receive the parent's pending SIGUSR1.
      if (sigprocmask(SIG_UNBLOCK, &set, 0) < 0)
        exit(1);

      getpid();

      if (handler_called == before)
        exit(0);

      exit(1);
    }

    waited = wait(&status);

    // Parent must still have its own pending SIGUSR1.
    if (sigprocmask(SIG_UNBLOCK, &set, 0) < 0) {
      printf("REG-27 FAIL: parent unblock\n");
      sigaction(SIGUSR1, &old_action, 0);
      exit(1);
    }

    getpid();

    sigaction(SIGUSR1, &old_action, 0);
    sigprocmask(SIG_SETMASK, &oldset, 0);

    if (waited == pid && status == 0 && handler_called == before + 1) {
      printf("REG-27 PASS: Pending signal was not inherited after fork\n");
    } else {
      printf("REG-27 FAIL: Pending signal inheritance is incorrect\n");
      exit(1);
    }
  }

  // REG-28: Verify signal disposition and mask after exec
  {
    struct sigaction old_usr1, old_usr2, action;
    sigset_t set, oldset;
    int pid, waited, status;

    sigaction(SIGUSR1, 0, &old_usr1);
    sigaction(SIGUSR2, 0, &old_usr2);

    // Register a caught handler for SIGUSR1.
    action.sa_handler = fork_test_handler;
    action.sa_mask = 0;
    action.sa_flags = 0;
    action.sa_restorer = sigrestorer;

    if (sigaction(SIGUSR1, &action, 0) < 0) {
      printf("REG-28 FAIL: set SIGUSR1 handler\n");
      exit(1);
    }

    // Set SIGUSR2 to SIG_IGN.
    action.sa_handler = SIG_IGN;
    action.sa_mask = 0;
    action.sa_flags = 0;
    action.sa_restorer = 0;

    if (sigaction(SIGUSR2, &action, 0) < 0) {
      printf("REG-28 FAIL: set SIGUSR2 ignore\n");
      sigaction(SIGUSR1, &old_usr1, 0);
      exit(1);
    }

    // Block SIGUSR2 to check whether exec preserves the mask.
    set = (1U << SIGUSR2);

    if (sigprocmask(SIG_BLOCK, &set, &oldset) < 0) {
      printf("REG-28 FAIL: block SIGUSR2\n");
      sigaction(SIGUSR1, &old_usr1, 0);
      sigaction(SIGUSR2, &old_usr2, 0);
      exit(1);
    }

    pid = fork();

    if (pid < 0) {
      printf("REG-28 FAIL: fork\n");
      sigprocmask(SIG_SETMASK, &oldset, 0);
      sigaction(SIGUSR1, &old_usr1, 0);
      sigaction(SIGUSR2, &old_usr2, 0);
      exit(1);
    }

    if (pid == 0) {
      char *args[] = {"regtest", "exec-child", 0};

      exec("/regtest", args);

      // Reaching here means exec failed.
      exit(1);
    }

    waited = wait(&status);

    sigprocmask(SIG_SETMASK, &oldset, 0);
    sigaction(SIGUSR1, &old_usr1, 0);
    sigaction(SIGUSR2, &old_usr2, 0);

    if (waited == pid && status == 0) {
      printf(
        "REG-28 PASS: Signal actions and mask handled correctly after exec\n");
    } else {
      printf("REG-28 FAIL: Signal state after exec is incorrect\n");
      exit(1);
    }
  }

  // REG-29: HD-04 - Preserve a0 across sigreturn (not overwritten by return value)
  {
    struct sigaction act, oldact;
    memset(&act, 0, sizeof(act));
    act.sa_handler = reg29_handler;
    act.sa_restorer = sigrestorer;
    sigaction(SIGALRM, &act, &oldact);

    reg29_ran = 0;
    alarm(2); // Đặt hẹn giờ ~2 ticks

    uint64 a0_val = 0;
    uint64 magic_a0 = 0x12345678ULL;

    asm volatile("mv a0, %2\n"
                 "1:\n"
                 "lw t0, 0(%1)\n"
                 "beqz t0, 1b\n"
                 "sd a0, 0(%0)\n"
                 :
                 : "r"(&a0_val), "r"(&reg29_ran), "r"(magic_a0)
                 : "t0", "memory");

    alarm(0);
    sigaction(SIGALRM, &oldact, 0);

    if (reg29_ran == 1 && a0_val == magic_a0) {
      printf("REG-29 PASS: a0 preserved across sigreturn (HD-04)\n");
    } else {
      printf("REG-29 FAIL: a0 corrupted! expected 0x%lx, got 0x%lx (ran=%d)\n",
             magic_a0, a0_val, reg29_ran);
      exit(1);
    }
  }

  // REG-30: HD-08 - Prevent recursive handler re-entry for same signal
  {
    struct sigaction act, oldact;
    memset(&act, 0, sizeof(act));
    act.sa_handler = reg30_handler;
    act.sa_mask = 0;
    act.sa_flags = 0;
    act.sa_restorer = sigrestorer;
    sigaction(SIGUSR1, &act, &oldact);

    reg30_count = 0;
    reg30_nested = 0;

    if (kill(getpid(), SIGUSR1) < 0) {
      printf("REG-30 FAIL: kill\n");
      exit(1);
    }

    sigaction(SIGUSR1, &oldact, 0);

    if (reg30_nested == 0 && reg30_count == 2) {
      printf(
        "REG-30 PASS: Recursive re-entry prevented, pending delivered after sigreturn (HD-08)\n");
    } else {
      printf("REG-30 FAIL: count=%d, nested=%d\n", reg30_count, reg30_nested);
      exit(1);
    }
  }

  // REG-31: HD-09 - Bad stack frame handled safely by kernel without panic
  {
    int pid = fork();
    if (pid < 0) {
      printf("REG-31 FAIL: fork\n");
      exit(1);
    }

    if (pid == 0) {
      // Trong tiến trình con: Cố tình đặt sp không căn lề (sp = 1) rồi gọi sigreturn
      asm volatile("li sp, 1\n"
                   "li a7, 24\n" // 24 = SYS_sigreturn trong syscall.h
                   "ecall\n");
      // Nếu kernel không kill tiến trình con, tiến trình con thoát mã 0
      exit(0);
    }

    int status = 0;
    int waited = wait(&status);

    if (waited == pid && status != 0) {
      printf(
        "REG-31 PASS: Bad stack frame killed process safely without panic (HD-09)\n");
    } else {
      printf("REG-31 FAIL: child did not exit with error, status=%d\n", status);
      exit(1);
    }
  }

  // REG-32: HD-10 - Stack pointer 16-byte alignment in handler
  {
    struct sigaction act, oldact;
    memset(&act, 0, sizeof(act));
    act.sa_handler = reg32_handler;
    act.sa_restorer = sigrestorer;
    sigaction(SIGUSR1, &act, &oldact);

    reg32_sp = 1;

    if (kill(getpid(), SIGUSR1) < 0) {
      printf("REG-32 FAIL: kill\n");
      exit(1);
    }

    sigaction(SIGUSR1, &oldact, 0);

    if ((reg32_sp & 0xF) == 0) {
      printf(
        "REG-32 PASS: Stack pointer is 16-byte aligned (sp=0x%lx) (HD-10)\n",
        reg32_sp);
    } else {
      printf("REG-32 FAIL: Stack pointer unaligned: 0x%lx\n", reg32_sp);
      exit(1);
    }
  }

  // REG-33: HD-03 - Caller-saved registers (t0-t6, a1-a7) preserved across sigreturn
  {
    struct sigaction act, oldact;
    memset(&act, 0, sizeof(act));
    act.sa_handler = reg33_clobber_handler;
    act.sa_restorer = sigrestorer;
    sigaction(SIGALRM, &act, &oldact);

    reg33_ran = 0;
    alarm(2); // sau ~2 ticks SIGALRM sẽ tới

    uint64 out_regs[14];
    memset(out_regs, 0, sizeof(out_regs));

    asm volatile(
      // 1. Nạp magic values vào caller-saved t0-t6, a1-a7
      "li t0, 0x1000\n"
      "li t1, 0x1001\n"
      "li t2, 0x1002\n"
      "li t3, 0x1003\n"
      "li t4, 0x1004\n"
      "li t5, 0x1005\n"
      "li t6, 0x1006\n"
      "li a1, 0x2001\n"
      "li a2, 0x2002\n"
      "li a3, 0x2003\n"
      "li a4, 0x2004\n"
      "li a5, 0x2005\n"
      "li a6, 0x2006\n"
      "li a7, 0x2007\n"
      // 2. Chờ handler chạy xong qua biến reg33_ran (dùng s1 chứa địa chỉ, s2 làm biến đọc)
      "mv s1, %1\n"
      "1:\n"
      "lw s2, 0(s1)\n"
      "beqz s2, 1b\n"
      // 3. Handler đã chạy và sigreturn đã khôi phục -> lưu ra mảng bộ nhớ
      "sd t0, 0(%0)\n"
      "sd t1, 8(%0)\n"
      "sd t2, 16(%0)\n"
      "sd t3, 24(%0)\n"
      "sd t4, 32(%0)\n"
      "sd t5, 40(%0)\n"
      "sd t6, 48(%0)\n"
      "sd a1, 56(%0)\n"
      "sd a2, 64(%0)\n"
      "sd a3, 72(%0)\n"
      "sd a4, 80(%0)\n"
      "sd a5, 88(%0)\n"
      "sd a6, 96(%0)\n"
      "sd a7, 104(%0)\n"
      :
      : "r"(out_regs), "r"(&reg33_ran)
      : "s1", "s2", "memory");

    alarm(0);
    sigaction(SIGALRM, &oldact, 0);

    if (reg33_ran == 1 && out_regs[0] == 0x1000 && out_regs[1] == 0x1001 &&
        out_regs[2] == 0x1002 && out_regs[3] == 0x1003 &&
        out_regs[4] == 0x1004 && out_regs[5] == 0x1005 &&
        out_regs[6] == 0x1006 && out_regs[7] == 0x2001 &&
        out_regs[8] == 0x2002 && out_regs[9] == 0x2003 &&
        out_regs[10] == 0x2004 && out_regs[11] == 0x2005 &&
        out_regs[12] == 0x2006 && out_regs[13] == 0x2007) {
      printf(
        "REG-33 PASS: Caller-saved registers t0-t6, a1-a7 preserved across sigreturn (HD-03)\n");
    } else {
      printf("REG-33 FAIL: Caller-saved registers corrupted!\n");
      printf("  t0-t6: 0x%lx 0x%lx 0x%lx 0x%lx 0x%lx 0x%lx 0x%lx\n",
             out_regs[0], out_regs[1], out_regs[2], out_regs[3], out_regs[4],
             out_regs[5], out_regs[6]);
      printf("  a1-a7: 0x%lx 0x%lx 0x%lx 0x%lx 0x%lx 0x%lx 0x%lx\n",
             out_regs[7], out_regs[8], out_regs[9], out_regs[10], out_regs[11],
             out_regs[12], out_regs[13]);
      exit(1);
    }
  }

  // REG-34: HD-11 - Nested handlers 3 tang, unwind theo thu tu LIFO
  {
    struct sigaction act1, act2, act3;
    struct sigaction old1, old2, old3;
    sigset_t oldmask;
    sigset_t set;
    int expected[6] = {1, 2, 3, 4, 5, 6};
    int pass = 1;

    memset(&act1, 0, sizeof(act1));
    memset(&act2, 0, sizeof(act2));
    memset(&act3, 0, sizeof(act3));

    act1.sa_handler = reg34_usr1_handler;
    act2.sa_handler = reg34_usr2_handler;
    act3.sa_handler = reg34_alrm_handler;

    act1.sa_mask = 0;
    act2.sa_mask = 0;
    act3.sa_mask = 0;

    act1.sa_restorer = sigrestorer;
    act2.sa_restorer = sigrestorer;
    act3.sa_restorer = sigrestorer;

    if (sigprocmask(SIG_BLOCK, 0, &oldmask) < 0) {
      printf("REG-34 FAIL: cannot read original signal mask\n");
      exit(1);
    }

    if (sigaction(SIGUSR1, &act1, &old1) < 0 ||
        sigaction(SIGUSR2, &act2, &old2) < 0 ||
        sigaction(SIGALRM, &act3, &old3) < 0) {
      printf("REG-34 FAIL: cannot register handlers\n");
      exit(1);
    }

    reg34_count = 0;
    reg34_error = 0;
    memset((void *)reg34_log, 0, sizeof(reg34_log));

    set = (1U << SIGUSR1) | (1U << SIGUSR2) | (1U << SIGALRM);

    if (sigprocmask(SIG_UNBLOCK, &set, 0) < 0) {
      printf("REG-34 FAIL: cannot unblock signals\n");
      exit(1);
    }

    if (kill(getpid(), SIGUSR1) < 0) {
      printf("REG-34 FAIL: cannot send SIGUSR1\n");
      exit(1);
    }

    if (reg34_error || reg34_count != 6)
      pass = 0;

    for (int i = 0; i < 6; i++) {
      if (reg34_log[i] != expected[i])
        pass = 0;
    }

    sigset_t current_mask;
    if (sigprocmask(SIG_BLOCK, 0, &current_mask) < 0 ||
        current_mask != (oldmask & ~(set))) {
      pass = 0;
    }

    sigaction(SIGUSR1, &old1, 0);
    sigaction(SIGUSR2, &old2, 0);
    sigaction(SIGALRM, &old3, 0);
    sigprocmask(SIG_SETMASK, &oldmask, 0);

    if (pass) {
      printf(
        "REG-34 PASS: Three-level nested handlers unwind in LIFO order and restore signal mask (HD-11)\n");
    } else {
      printf("REG-34 FAIL: count=%d, error=%d, log=", reg34_count, reg34_error);
      for (int i = 0; i < reg34_count && i < 6; i++)
        printf("%d ", reg34_log[i]);
      printf("\n");
      exit(1);
    }
  }

  // REG-35: HD-12 - Signal frame khong du cho tren user stack
  {
    int pid = fork();

    if (pid < 0) {
      printf("REG-35 FAIL: fork\n");
      exit(1);
    }

    if (pid == 0) {
      struct sigaction act;
      memset(&act, 0, sizeof(act));
      act.sa_handler = reg35_handler;
      act.sa_restorer = sigrestorer;

      if (sigaction(SIGUSR1, &act, 0) < 0)
        exit(2);

      int self = getpid();

      // sbrk(0) tra ve p->sz.
      // Stack chiem mot trang ngay duoi p->sz.
      uint64 stackbase = (uint64)sbrk(0) - 4096;

      // Dat sp tai stackbase + 288.
      // sigframe co kich thuoc 296 byte, nen frame se lan
      // xuong guard page.
      uint64 test_sp = stackbase + 288;

      // Goi truc tiep syscall kill, khong tao them stack frame
      // sau khi da dieu chinh sp.
      asm volatile("mv sp, %0\n"
                   "mv a0, %1\n"
                   "li a1, 10\n"
                   "li a7, 6\n"
                   "ecall\n"
                   :
                   : "r"(test_sp), "r"(self)
                   : "a0", "a1", "a7", "memory");

      // Neu van tiep tuc duoc, kernel khong kill dung cach.
      exit(3);
    }

    int status = 0;
    int waited = wait(&status);

    if (waited == pid && status == -1) {
      printf(
        "REG-35 PASS: Insufficient user stack for signal frame terminates child with status -1 (HD-12)\n");
    } else {
      printf("REG-35 FAIL: waited=%d, status=%d\n", waited, status);
      exit(1);
    }
  }

  // REG-36: HD-13 - Burst/multiple pending signals
  {
    struct sigaction act1, act2, act3;
    struct sigaction old1, old2, old3;
    sigset_t set, oldmask;
    uint64 out_regs[11];

    int expected[3] = {SIGUSR1, SIGUSR2, SIGALRM};
    int pass = 1;

    // Tao tap hop ba tin hieu.
    set = (1U << SIGUSR1) | (1U << SIGUSR2) | (1U << SIGALRM);

    // Chan ca ba tin hieu va luu mask cu.
    if (sigprocmask(SIG_BLOCK, &set, &oldmask) < 0) {
      printf("REG-36 FAIL: cannot block signals\n");
      exit(1);
    }

    // Dang ky ba handler.
    memset(&act1, 0, sizeof(act1));
    memset(&act2, 0, sizeof(act2));
    memset(&act3, 0, sizeof(act3));

    act1.sa_handler = reg36_usr1_handler;
    act2.sa_handler = reg36_usr2_handler;
    act3.sa_handler = reg36_alrm_handler;

    // Khi mot handler chay, chan ca ba tin hieu.
    act1.sa_mask = set;
    act2.sa_mask = set;
    act3.sa_mask = set;

    act1.sa_restorer = sigrestorer;
    act2.sa_restorer = sigrestorer;
    act3.sa_restorer = sigrestorer;

    if (sigaction(SIGUSR1, &act1, &old1) < 0 ||
        sigaction(SIGUSR2, &act2, &old2) < 0 ||
        sigaction(SIGALRM, &act3, &old3) < 0) {
      printf("REG-36 FAIL: sigaction\n");
      exit(1);
    }

    // Reset bien theo doi.
    reg36_count = 0;
    reg36_error = 0;

    for (int i = 0; i < 3; i++)
      reg36_order[i] = 0;

    // Gui ba tin hieu trong khi chung dang bi chan.
    if (kill(getpid(), SIGALRM) < 0 || kill(getpid(), SIGUSR2) < 0 ||
        kill(getpid(), SIGUSR1) < 0) {
      printf("REG-36 FAIL: cannot send signals\n");
      exit(1);
    }

    // Cac tin hieu chua duoc xu ly vi dang bi chan.
    if (reg36_count != 0)
      pass = 0;

    // Dat gia tri ban dau cho cac thanh ghi s1-s11.
    // Sau do bo chan tin hieu bang syscall truc tiep.
    // Cac syscall getpid tiep theo tao them cac diem
    // quay ve user mode de xu ly cac tin hieu dang pending.
    asm volatile("li s1, 0x101\n"
                 "li s2, 0x102\n"
                 "li s3, 0x103\n"
                 "li s4, 0x104\n"
                 "li s5, 0x105\n"
                 "li s6, 0x106\n"
                 "li s7, 0x107\n"
                 "li s8, 0x108\n"
                 "li s9, 0x109\n"
                 "li s10, 0x10a\n"
                 "li s11, 0x10b\n"

                 // sigprocmask(SIG_UNBLOCK, &set, 0)
                 "li a0, 1\n"
                 "mv a1, %0\n"
                 "li a2, 0\n"
                 "li a7, 25\n"
                 "ecall\n"

                 // Tao cac lan quay ve user mode tiep theo.
                 "li a7, 11\n"
                 "ecall\n"
                 "li a7, 11\n"
                 "ecall\n"
                 "li a7, 11\n"
                 "ecall\n"

                 // Luu lai cac thanh ghi sau khi cac handler ket thuc.
                 "sd s1, 0(%1)\n"
                 "sd s2, 8(%1)\n"
                 "sd s3, 16(%1)\n"
                 "sd s4, 24(%1)\n"
                 "sd s5, 32(%1)\n"
                 "sd s6, 40(%1)\n"
                 "sd s7, 48(%1)\n"
                 "sd s8, 56(%1)\n"
                 "sd s9, 64(%1)\n"
                 "sd s10, 72(%1)\n"
                 "sd s11, 80(%1)\n"
                 :
                 : "r"(&set), "r"(out_regs)
                 : "a0", "a1", "a2", "a7", "s1", "s2", "s3", "s4", "s5", "s6",
                   "s7", "s8", "s9", "s10", "s11", "memory");

    // Kiem tra ca ba handler da duoc goi dung mot lan.
    if (reg36_count != 3 || reg36_error)
      pass = 0;

    // Kiem tra thu tu tang dan theo so hieu tin hieu.
    for (int i = 0; i < 3; i++) {
      if (reg36_order[i] != expected[i])
        pass = 0;
    }

    // Kiem tra cac thanh ghi s1-s11 duoc khoi phuc.
    for (int i = 0; i < 11; i++) {
      if (out_regs[i] != (uint64)(0x101 + i))
        pass = 0;
    }

    sigset_t current_mask;

    if (sigprocmask(SIG_BLOCK, 0, &current_mask) < 0 ||
        current_mask != (oldmask & ~set)) {
      pass = 0;
    }

    // Khoi phuc handler va signal mask ban dau.
    sigaction(SIGUSR1, &old1, 0);
    sigaction(SIGUSR2, &old2, 0);
    sigaction(SIGALRM, &old3, 0);
    sigprocmask(SIG_SETMASK, &oldmask, 0);

    if (pass) {
      printf(
        "REG-36 PASS: Burst signals delivered exactly once in increasing order and s1-s11 preserved (HD-13)\n");
    } else {
      printf("REG-36 FAIL: count=%d, error=%d, order=", reg36_count,
             reg36_error);

      for (int i = 0; i < reg36_count && i < 3; i++)
        printf("%d ", reg36_order[i]);

      printf("\n");
      for (int i = 0; i < 11; i++)
        printf("s%d expected=0x%x actual=0x%lx\n", i + 1, 0x101 + i,
               out_regs[i]);

      exit(1);
    }
  }

  // REG-37: HD-14 - sa_mask defers another signal
  {
    struct sigaction act1, act2;
    struct sigaction old1, old2;
    sigset_t set, oldmask, testmask;
    int expected[4] = {1, 2, 3, 4};
    int pass = 1;

    // Block SIGUSR1 va SIGUSR2, dong thoi luu mask cu.
    set = (1U << SIGUSR1) | (1U << SIGUSR2);

    if (sigprocmask(SIG_BLOCK, &set, &oldmask) < 0) {
      printf("REG-37 FAIL: cannot block signals\n");
      exit(1);
    }

    // Dang ky SIGUSR1 handler voi sa_mask chua SIGUSR2.
    memset(&act1, 0, sizeof(act1));
    memset(&act2, 0, sizeof(act2));

    act1.sa_handler = reg37_usr1_handler;
    act1.sa_mask = (1U << SIGUSR2);
    act1.sa_restorer = sigrestorer;

    act2.sa_handler = reg37_usr2_handler;
    act2.sa_mask = 0;
    act2.sa_restorer = sigrestorer;

    if (sigaction(SIGUSR1, &act1, &old1) < 0 ||
        sigaction(SIGUSR2, &act2, &old2) < 0) {
      printf("REG-37 FAIL: sigaction\n");
      exit(1);
    }

    // Reset bien theo doi.
    reg37_count = 0;
    reg37_error = 0;

    for (int i = 0; i < 4; i++)
      reg37_order[i] = 0;

    // Giu nguyen cac mask khac, chi unblock SIGUSR1 va SIGUSR2.
    testmask = oldmask & ~set;

    if (sigprocmask(SIG_SETMASK, &testmask, 0) < 0) {
      printf("REG-37 FAIL: cannot set test mask\n");
      exit(1);
    }

    // Gui SIGUSR1 de bat dau kiem tra.
    if (kill(getpid(), SIGUSR1) < 0) {
      printf("REG-37 FAIL: cannot send SIGUSR1\n");
      exit(1);
    }

    // Kiem tra thu tu thuc thi hai handler.
    if (reg37_count != 4 || reg37_error)
      pass = 0;

    for (int i = 0; i < 4; i++) {
      if (reg37_order[i] != expected[i])
        pass = 0;
    }

    // Khoi phuc handler va signal mask ban dau.
    sigaction(SIGUSR1, &old1, 0);
    sigaction(SIGUSR2, &old2, 0);
    sigprocmask(SIG_SETMASK, &oldmask, 0);

    if (pass) {
      printf(
        "REG-37 PASS: sa_mask deferred SIGUSR2 until SIGUSR1 handler returned (HD-14)\n");
    } else {
      printf("REG-37 FAIL: count=%d, error=%d, order=", reg37_count,
             reg37_error);

      for (int i = 0; i < reg37_count && i < 4; i++)
        printf("%d ", reg37_order[i]);

      printf("\n");
      exit(1);
    }
  }

  // REG-38: HD-15 - Kiem tra mask trong handler va khoi phuc mask ban dau
  {
    struct sigaction act, oldact;
    sigset_t set, oldmask;
    sigset_t initial_mask;
    sigset_t current_mask;

    unsigned int expected_handler_mask;
    int pass = 1;

    // Chan cac signal duoc su dung va luu mask ban dau.
    set = (1U << SIGUSR1) | (1U << SIGUSR2) | (1U << SIGALRM);

    if (sigprocmask(SIG_BLOCK, &set, &oldmask) < 0) {
      printf("REG-38 FAIL: cannot block signals\n");
      exit(1);
    }

    // Chon SIGALRM lam signal phai duoc giu block.
    initial_mask = (1U << SIGALRM);

    // Dang ky SIGUSR1 handler voi sa_mask chua SIGUSR2.
    act.sa_handler = reg38_usr1_handler;
    act.sa_mask = (1U << SIGUSR2);
    act.sa_flags = 0;
    act.sa_restorer = sigrestorer;

    if (sigaction(SIGUSR1, &act, &oldact) < 0) {
      printf("REG-38 FAIL: sigaction\n");
      exit(1);
    }

    reg38_handler_mask = 0;
    reg38_handler_called = 0;
    reg38_error = 0;

    // Dat mask ban dau: chi block SIGALRM.
    if (sigprocmask(SIG_SETMASK, &initial_mask, 0) < 0) {
      printf("REG-38 FAIL: cannot set initial mask\n");
      exit(1);
    }

    // Gui SIGUSR1 de kich hoat handler.
    if (kill(getpid(), SIGUSR1) < 0) {
      printf("REG-38 FAIL: kill\n");
      exit(1);
    }

    // Trong handler phai block SIGALRM, SIGUSR1 va SIGUSR2.
    expected_handler_mask = initial_mask | (1U << SIGUSR1) | (1U << SIGUSR2);

    if (reg38_handler_called != 1 || reg38_error)
      pass = 0;

    if (reg38_handler_mask != expected_handler_mask)
      pass = 0;

    // Doc mask sau khi handler ket thuc.
    if (sigprocmask(SIG_BLOCK, 0, &current_mask) < 0) {
      printf("REG-38 FAIL: cannot read current mask\n");
      exit(1);
    }

    // Mask phai duoc khoi phuc dung ve trang thai ban dau.
    if (current_mask != initial_mask)
      pass = 0;

    // Khoi phuc handler va mask truoc khi kiem thu.
    if (sigaction(SIGUSR1, &oldact, 0) < 0) {
      printf("REG-38 FAIL: cannot restore sigaction\n");
      exit(1);
    }

    if (sigprocmask(SIG_SETMASK, &oldmask, 0) < 0) {
      printf("REG-38 FAIL: cannot restore original mask\n");
      exit(1);
    }

    if (pass) {
      printf(
        "REG-38 PASS: handler mask correct and original mask restored (HD-15)\n");
    } else {
      printf("REG-38 FAIL: called=%d, error=%d\n", reg38_handler_called,
             reg38_error);
      printf("Handler mask: %x, expected: %x\n", reg38_handler_mask,
             expected_handler_mask);
      printf("Current mask: %x, expected: %x\n", current_mask, initial_mask);
      exit(1);
    }
  }

  // REG-39: HD-16 - Re-arm SIGALRM 5 lan,
  // kiem tra tinh toan va bao toan thanh ghi s1-s11
  {
    struct sigaction act, oldact;
    sigset_t set, oldmask, testmask;

    uint64 out_regs[13];
    uint64 expected_sum;
    int pass = 1;

    // Chi su dung SIGALRM trong bai kiem thu.
    set = (1U << SIGALRM);

    // Chan SIGALRM va luu mask ban dau.
    if (sigprocmask(SIG_BLOCK, &set, &oldmask) < 0) {
      printf("REG-39 FAIL: cannot block SIGALRM\n");
      exit(1);
    }

    // Dang ky handler.
    memset(&act, 0, sizeof(act));
    act.sa_handler = reg39_alrm_handler;
    act.sa_mask = 0;
    act.sa_flags = 0;
    act.sa_restorer = sigrestorer;

    if (sigaction(SIGALRM, &act, &oldact) < 0) {
      printf("REG-39 FAIL: sigaction\n");
      exit(1);
    }

    reg39_fired = 0;
    reg39_error = 0;

    // Giu cac mask khac, chi unblock SIGALRM.
    testmask = oldmask & ~set;

    if (sigprocmask(SIG_SETMASK, &testmask, 0) < 0) {
      printf("REG-39 FAIL: cannot unblock SIGALRM\n");
      exit(1);
    }

    // Dat alarm lan dau tien.
    if (alarm(REG39_PERIOD) < 0) {
      printf("REG-39 FAIL: cannot start alarm\n");
      exit(1);
    }

    // Vua tinh tong, vua goi getpid de tao cac diem
    // quay ve user mode trong qua trinh cho SIGALRM.
    //
    // s1-s11: cac gia tri can kiem tra bao toan.
    // t2: so lan lap.
    // t3: tong 1 + 2 + ... + t2.
    asm volatile("li s1, 0x101\n"
                 "li s2, 0x102\n"
                 "li s3, 0x103\n"
                 "li s4, 0x104\n"
                 "li s5, 0x105\n"
                 "li s6, 0x106\n"
                 "li s7, 0x107\n"
                 "li s8, 0x108\n"
                 "li s9, 0x109\n"
                 "li s10, 0x10a\n"
                 "li s11, 0x10b\n"

                 "li t2, 0\n"
                 "li t3, 0\n"

                 "1:\n"
                 "addi t2, t2, 1\n"
                 "add t3, t3, t2\n"

                 // Goi getpid (syscall number 11).
                 "li a7, 11\n"
                 "ecall\n"

                 // Kiem tra so lan SIGALRM da duoc xu ly.
                 "lw t0, 0(%0)\n"
                 "li t1, 5\n"
                 "blt t0, t1, 1b\n"

                 // Luu cac thanh ghi sau khi 5 handler ket thuc.
                 "sd s1, 0(%1)\n"
                 "sd s2, 8(%1)\n"
                 "sd s3, 16(%1)\n"
                 "sd s4, 24(%1)\n"
                 "sd s5, 32(%1)\n"
                 "sd s6, 40(%1)\n"
                 "sd s7, 48(%1)\n"
                 "sd s8, 56(%1)\n"
                 "sd s9, 64(%1)\n"
                 "sd s10, 72(%1)\n"
                 "sd s11, 80(%1)\n"

                 // Luu so lan lap va ket qua tinh tong.
                 "sd t2, 88(%1)\n"
                 "sd t3, 96(%1)\n"

                 :
                 : "r"(&reg39_fired), "r"(out_regs)
                 : "a0", "a7", "t0", "t1", "t2", "t3", "s1", "s2", "s3", "s4",
                   "s5", "s6", "s7", "s8", "s9", "s10", "s11", "memory");

    // Kiem tra handler duoc goi dung 5 lan.
    if (reg39_fired != REG39_ROUNDS || reg39_error)
      pass = 0;

    // Kiem tra bao toan cac thanh ghi s1-s11.
    for (int i = 0; i < 11; i++) {
      if (out_regs[i] != (uint64)(0x101 + i))
        pass = 0;
    }

    // Kiem tra tinh toan:
    // 1 + 2 + ... + n = n * (n + 1) / 2.
    expected_sum = out_regs[11] * (out_regs[11] + 1) / 2;

    if (out_regs[11] == 0 || out_regs[12] != expected_sum)
      pass = 0;

    // Huy alarm va khoi phuc trang thai ban dau.
    alarm(0);
    sigaction(SIGALRM, &oldact, 0);
    sigprocmask(SIG_SETMASK, &oldmask, 0);

    if (pass) {
      printf(
        "REG-39 PASS: SIGALRM re-armed 5 times, computation and s1-s11 preserved (HD-16)\n");
    } else {
      printf("REG-39 FAIL: fired=%d, error=%d\n", reg39_fired, reg39_error);

      for (int i = 0; i < 11; i++) {
        printf("s%d expected=0x%x actual=0x%lx\n", i + 1, 0x101 + i,
               out_regs[i]);
      }

      printf("iterations=%ld, sum=%ld, expected_sum=%ld\n", out_regs[11],
             out_regs[12], expected_sum);

      exit(1);
    }
  }

  // REG-40: HD-17 - Alarm het han trong luc SIGALRM handler dang chay.
  {
    struct sigaction act, oldact;
    sigset_t set, oldmask, runmask;
    uint64 main_sp_before, main_sp_after;
    int start;
    int pass = 1;

    set = (1U << SIGALRM);

    if (sigprocmask(SIG_BLOCK, &set, &oldmask) < 0) {
      printf("REG-40 FAIL: cannot block SIGALRM\n");
      exit(1);
    }

    memset(&act, 0, sizeof(act));
    act.sa_handler = reg40_alrm_handler;
    act.sa_mask = 0;
    act.sa_flags = 0;
    act.sa_restorer = sigrestorer;

    if (sigaction(SIGALRM, &act, &oldact) < 0) {
      printf("REG-40 FAIL: sigaction\n");
      sigprocmask(SIG_SETMASK, &oldmask, 0);
      exit(1);
    }

    reg40_fired = 0;
    reg40_depth = 0;
    reg40_max_depth = 0;
    reg40_error = 0;
    reg40_handler_sp_set = 0;
    reg40_handler_sp = 0;

    runmask = oldmask & ~set;
    alarm(0);

    asm volatile("mv %0, sp" : "=r"(main_sp_before));

    // Dat alarm khi SIGALRM dang bi block, sau do moi mo chan.
    if (alarm(1) < 0 || sigprocmask(SIG_SETMASK, &runmask, 0) < 0) {
      printf("REG-40 FAIL: cannot start alarm\n");
      alarm(0);
      sigaction(SIGALRM, &oldact, 0);
      sigprocmask(SIG_SETMASK, &oldmask, 0);
      exit(1);
    }

    start = uptime();
    while (reg40_fired < REG40_ROUNDS && uptime() - start < 100) {
      // Handler se re-arm alarm(1), roi chay lau hon 1 tick.
    }

    // Dung va block SIGALRM truoc khi khoi phuc action.
    if (sigprocmask(SIG_BLOCK, &set, 0) < 0)
      pass = 0;
    alarm(0);

    asm volatile("mv %0, sp" : "=r"(main_sp_after));

    if (reg40_fired != REG40_ROUNDS || reg40_error || reg40_depth != 0 ||
        reg40_max_depth != 1 || !reg40_handler_sp_set ||
        main_sp_before != main_sp_after)
      pass = 0;

    if (sigaction(SIGALRM, &oldact, 0) < 0)
      pass = 0;
    if (sigprocmask(SIG_SETMASK, &oldmask, 0) < 0)
      pass = 0;

    if (pass) {
      printf(
        "REG-40 PASS: 10 alarm overruns stayed pending; no recursive SIGALRM, stack restored (HD-17)\n");
    } else {
      printf(
        "REG-40 FAIL: fired=%d, depth=%d, max_depth=%d, error=%d, handler_sp_set=%d, main_sp=%d\n",
        reg40_fired, reg40_depth, reg40_max_depth, reg40_error,
        reg40_handler_sp_set, main_sp_before == main_sp_after);
      exit(1);
    }
  }

  // REG-41: HD-18 - SIGALRM re-arm xen ke SIGUSR1, nested theo LIFO.
  {
    struct sigaction act_usr1, act_alrm, old_usr1, old_alrm;
    struct sigaction ignore_act;
    sigset_t pair, usr1_set, alrm_set, oldmask, runmask;
    sigset_t current_mask = 0;
    uint64 main_sp_before, main_sp_after;
    uint64 reg41_saved[11];
    int regs_pass = 1;
    int pass = 1;
    int start;
    int child = -1;
    int child_status = 0;
    int start_pipe[2] = {-1, -1};
    int parent_pid = getpid();
    char token = 'S';

    asm volatile("mv %0, sp" : "=r"(main_sp_before));
    main_sp_after = main_sp_before;

    usr1_set = (1U << SIGUSR1);
    alrm_set = (1U << SIGALRM);
    pair = usr1_set | alrm_set;

    if (sigprocmask(SIG_BLOCK, &pair, &oldmask) < 0) {
      printf("REG-41 FAIL: cannot block SIGUSR1/SIGALRM\n");
      exit(1);
    }

    memset(&act_usr1, 0, sizeof(act_usr1));
    act_usr1.sa_handler = reg41_usr1_handler;
    act_usr1.sa_mask = alrm_set;
    act_usr1.sa_flags = 0;
    act_usr1.sa_restorer = sigrestorer;

    memset(&act_alrm, 0, sizeof(act_alrm));
    act_alrm.sa_handler = reg41_alrm_handler;
    act_alrm.sa_mask = usr1_set;
    act_alrm.sa_flags = 0;
    act_alrm.sa_restorer = sigrestorer;

    if (sigaction(SIGUSR1, &act_usr1, &old_usr1) < 0 ||
        sigaction(SIGALRM, &act_alrm, &old_alrm) < 0) {
      printf("REG-41 FAIL: sigaction\n");
      sigprocmask(SIG_SETMASK, &oldmask, 0);
      exit(1);
    }

    runmask = oldmask & ~pair;
    reg41_error = 0;
    reg41_mask_error = 0;
    reg41_depth = 0;
    reg41_max_depth = 0;
    reg41_alarm_fired = 0;
    reg41_usr1_fired = 0;
    reg41_alarm_nested_in_usr1 = 0;
    reg41_usr1_nested_in_alarm = 0;

    // Pha 1: SIGUSR1 la handler ngoai; SIGALRM het han va nested
    // sau khi SIGUSR1 tam thoi mo chan no.
    reg41_stage = 1;
    alarm(0);
    if (alarm(1) < 0 || kill(parent_pid, SIGUSR1) < 0 ||
        sigprocmask(SIG_SETMASK, &runmask, 0) < 0) {
      printf("REG-41 FAIL: cannot start phase 1\n");
      alarm(0);
      sigaction(SIGUSR1, &old_usr1, 0);
      sigaction(SIGALRM, &old_alrm, 0);
      sigprocmask(SIG_SETMASK, &oldmask, 0);
      exit(1);
    }

    start = uptime();
    while (!reg41_alarm_nested_in_usr1 && uptime() - start < 30) {
    }
    if (!reg41_alarm_nested_in_usr1)
      pass = 0;

    // Block ca hai signal truoc khi chuyen sang pha 2.
    if (sigprocmask(SIG_BLOCK, &pair, 0) < 0)
      pass = 0;
    alarm(0);

    // Tien trinh con cho token, sau do gui SIGUSR1 lien tuc.
    if (pipe(start_pipe) < 0) {
      printf("REG-41 FAIL: pipe\n");
      pass = 0;
    } else {
      child = fork();
      if (child < 0) {
        printf("REG-41 FAIL: fork\n");
        pass = 0;
      } else if (child == 0) {
        close(start_pipe[1]);
        if (read(start_pipe[0], &token, 1) != 1)
          exit(2);
        close(start_pipe[0]);

        for (int i = 0; i < REG41_CHILD_SENDS; i++) {
          kill(parent_pid, SIGUSR1);
          pause(1);
        }
        exit(0);
      }
    }

    if (child > 0) {
      close(start_pipe[0]);
      start_pipe[0] = -1;

      reg41_stage = 2;
      reg41_depth = 0;
      reg41_max_depth = 0;
      reg41_alarm_fired = 0;
      reg41_usr1_fired = 0;
      reg41_usr1_nested_in_alarm = 0;

      if (alarm(2) < 0 || write(start_pipe[1], &token, 1) != 1)
        pass = 0;
      close(start_pipe[1]);
      start_pipe[1] = -1;

      // Ham assembly tu nap register, mo mask, cho signal,
      // block lai signal va luu s1-s11 truoc khi tra ve C.
      if (reg41_register_probe(&runmask, &reg41_alarm_fired, &pair,
                               &current_mask, reg41_saved) != 1)
        pass = 0;

      if (reg41_alarm_fired != REG41_ROUNDS)
        pass = 0;

      // current_mask la mask truoc khi ham probe block hai signal.
      if (current_mask != runmask)
        pass = 0;

      asm volatile("mv %0, sp" : "=r"(main_sp_after));

      if (reg41_saved[0] != 0x401 || reg41_saved[1] != 0x402 ||
          reg41_saved[2] != 0x403 || reg41_saved[3] != 0x404 ||
          reg41_saved[4] != 0x405 || reg41_saved[5] != 0x406 ||
          reg41_saved[6] != 0x407 || reg41_saved[7] != 0x408 ||
          reg41_saved[8] != 0x409 || reg41_saved[9] != 0x40a ||
          reg41_saved[10] != 0x40b)
        regs_pass = 0;

      // Dung child de khong phat them signal trong luc cleanup.
      kill(child, SIGKILL);
      if (wait(&child_status) != child)
        pass = 0;
      child = -1;
    } else if (child == -1) {
      if (start_pipe[0] >= 0)
        close(start_pipe[0]);
      if (start_pipe[1] >= 0)
        close(start_pipe[1]);
    }

    if (!reg41_usr1_nested_in_alarm || reg41_error || reg41_mask_error ||
        reg41_depth != 0 || reg41_max_depth != 2 ||
        main_sp_before != main_sp_after || !regs_pass)
      pass = 0;

    // Don dep pending signal: dat SIG_IGN trong luc block, mo chan de
    // tieu thu pending, sau do moi khoi phuc action/mask cu.
    memset(&ignore_act, 0, sizeof(ignore_act));
    ignore_act.sa_handler = SIG_IGN;
    if (sigaction(SIGUSR1, &ignore_act, 0) < 0 ||
        sigaction(SIGALRM, &ignore_act, 0) < 0)
      pass = 0;
    alarm(0);
    if (sigprocmask(SIG_SETMASK, &runmask, 0) < 0)
      pass = 0;
    if (sigprocmask(SIG_BLOCK, &pair, 0) < 0)
      pass = 0;
    if (sigaction(SIGUSR1, &old_usr1, 0) < 0 ||
        sigaction(SIGALRM, &old_alrm, 0) < 0)
      pass = 0;
    if (sigprocmask(SIG_SETMASK, &oldmask, 0) < 0)
      pass = 0;

    if (pass) {
      printf(
        "REG-41 PASS: 20 SIGALRM, cross-nested SIGUSR1, LIFO and s1-s11/mask preserved (HD-18)\n");
    } else {
      printf(
        "REG-41 FAIL: alarm=%d, usr1=%d, depth=%d, max_depth=%d, error=%d, mask_error=%d\n",
        reg41_alarm_fired, reg41_usr1_fired, reg41_depth, reg41_max_depth,
        reg41_error, reg41_mask_error);
      printf(
        "nested: SIGALRM-in-SIGUSR1=%d, SIGUSR1-in-SIGALRM=%d; sp=%d; regs=%d\n",
        reg41_alarm_nested_in_usr1, reg41_usr1_nested_in_alarm,
        main_sp_before == main_sp_after, regs_pass);
      exit(1);
    }
  }

  // REG-42: HD-19 - Handler tro vao vung dia chi khong duoc map.
  {
    int pid = fork();

    if (pid < 0) {
      printf("REG-42 FAIL: fork\n");
      exit(1);
    }

    if (pid == 0) {
      struct sigaction act;

      memset(&act, 0, sizeof(act));
      act.sa_handler = (void (*)(int))(uint64)0x7fff0000ULL;
      act.sa_mask = 0;
      act.sa_flags = 0;
      act.sa_restorer = sigrestorer;

      if (sigaction(SIGUSR1, &act, 0) < 0)
        exit(2);

      if (kill(getpid(), SIGUSR1) < 0)
        exit(3);

      exit(0);
    }

    int status = 0;
    int waited = wait(&status);

    if (waited == pid && status == -1) {
      printf(
        "REG-42 PASS: invalid sa_handler terminated child safely (HD-19)\n");
    } else {
      printf("REG-42 FAIL: waited=%d expected=%d status=%d\n", waited, pid,
             status);
      exit(1);
    }
  }

  // REG-43: HD-20 - Restorer tro vao vung dia chi khong duoc map.
  {
    int notify[2];
    char marker = 0;
    int pid;
    int status = 0;

    if (pipe(notify) < 0) {
      printf("REG-43 FAIL: pipe\n");
      exit(1);
    }

    pid = fork();

    if (pid < 0) {
      close(notify[0]);
      close(notify[1]);
      printf("REG-43 FAIL: fork\n");
      exit(1);
    }

    if (pid == 0) {
      struct sigaction act;

      close(notify[0]);
      reg43_notify_fd = notify[1];

      memset(&act, 0, sizeof(act));
      act.sa_handler = reg43_restorer_probe;
      act.sa_mask = 0;
      act.sa_flags = 0;
      act.sa_restorer = (void (*)(void))(uint64)0x7fff0000ULL;

      if (sigaction(SIGUSR1, &act, 0) < 0)
        exit(2);

      if (kill(getpid(), SIGUSR1) < 0)
        exit(3);

      exit(0);
    }

    close(notify[1]);

    int n = read(notify[0], &marker, 1);
    close(notify[0]);

    int waited = wait(&status);

    if (n == 1 && marker == 'H' && waited == pid && status == -1) {
      printf(
        "REG-43 PASS: handler ran, invalid sa_restorer terminated child safely (HD-20)\n");
    } else {
      printf("REG-43 FAIL: read=%d marker=%c waited=%d expected=%d status=%d\n",
             n, marker, waited, pid, status);
      exit(1);
    }
  }

  // REG-44: HD-21 - Stress 1000 SIGUSR1 lien tiep.
  {
    struct sigaction act_usr1, old_usr1, ignore_act;
    sigset_t usr1_set, oldmask, runmask;
    uint64 main_sp_before, main_sp_after;
    uint64 reg44_saved[11];
    int regs_pass = 1;
    int pass = 1;
    int probe_result;

    printf("REG-44: Testing 1000 consecutive SIGUSR1 signals\n");

    usr1_set = (1U << SIGUSR1);

    // Block signal truoc khi dang ky handler.
    if (sigprocmask(SIG_BLOCK, &usr1_set, &oldmask) < 0) {
      printf("REG-44 FAIL: cannot block SIGUSR1\n");
      exit(1);
    }

    memset(&act_usr1, 0, sizeof(act_usr1));
    act_usr1.sa_handler = reg44_handler;
    act_usr1.sa_mask = 0;
    act_usr1.sa_flags = 0;
    act_usr1.sa_restorer = sigrestorer;

    if (sigaction(SIGUSR1, &act_usr1, &old_usr1) < 0) {
      printf("REG-44 FAIL: sigaction\n");
      sigprocmask(SIG_SETMASK, &oldmask, 0);
      exit(1);
    }

    // Reset cac bien kiem thu.
    reg44_fired = 0;
    reg44_depth = 0;
    reg44_max_depth = 0;
    reg44_error = 0;
    reg44_mask_error = 0;
    reg44_handler_sp_set = 0;
    reg44_handler_sp = 0;
    reg44_observed_mask = 0;

    runmask = oldmask & ~usr1_set;
    reg44_runmask = runmask;

    asm volatile("mv %0, sp" : "=r"(main_sp_before));

    probe_result = reg44_register_probe(reg44_saved);

    asm volatile("mv %0, sp" : "=r"(main_sp_after));

    if (probe_result < 0)
      pass = 0;

    if (reg44_fired != REG44_ROUNDS)
      pass = 0;

    if (reg44_depth != 0 || reg44_max_depth != 1)
      pass = 0;

    if (reg44_error || reg44_mask_error || !reg44_handler_sp_set)
      pass = 0;

    if (main_sp_before != main_sp_after)
      pass = 0;

    // Mask truoc khi block lai phai bang runmask.
    if (reg44_observed_mask != runmask)
      pass = 0;

    // Kiem tra s1-s11.
    if (reg44_saved[0] != 0x441 || reg44_saved[1] != 0x442 ||
        reg44_saved[2] != 0x443 || reg44_saved[3] != 0x444 ||
        reg44_saved[4] != 0x445 || reg44_saved[5] != 0x446 ||
        reg44_saved[6] != 0x447 || reg44_saved[7] != 0x448 ||
        reg44_saved[8] != 0x449 || reg44_saved[9] != 0x44a ||
        reg44_saved[10] != 0x44b)
      regs_pass = 0;

    if (!regs_pass)
      pass = 0;

    // Bo qua signal pending neu co va khoi phuc handler cu.
    memset(&ignore_act, 0, sizeof(ignore_act));
    ignore_act.sa_handler = SIG_IGN;

    if (sigaction(SIGUSR1, &ignore_act, 0) < 0)
      pass = 0;

    if (sigprocmask(SIG_SETMASK, &runmask, 0) < 0)
      pass = 0;

    if (sigaction(SIGUSR1, &old_usr1, 0) < 0)
      pass = 0;

    if (sigprocmask(SIG_SETMASK, &oldmask, 0) < 0)
      pass = 0;

    if (pass) {
      printf(
        "REG-44 PASS: 1000 SIGUSR1, no same-signal nesting, handler/main sp, s1-s11 and mask preserved (HD-21)\n");
    } else {
      printf(
        "REG-44 FAIL: fired=%d, depth=%d, max_depth=%d, error=%d, mask_error=%d, handler_sp_set=%d, main_sp=%d, regs=%d, mask=%d\n",
        reg44_fired, reg44_depth, reg44_max_depth, reg44_error,
        reg44_mask_error, reg44_handler_sp_set, main_sp_before == main_sp_after,
        regs_pass, reg44_observed_mask == runmask);
      exit(1);
    }
  }

  // REG-45: HD-09 - Kiem tra bien dia chi sigframe
  {
    uint64 process_end;
    uint64 invalid_sp;
    int pid;
    int status;

    printf("REG-45: Testing sigreturn frame boundaries\n");

    // ---------------------------------------------------------
    // REG-45A: Dia chi sigframe can le 16 byte nhung >= p->sz.
    // ---------------------------------------------------------

    pid = fork();

    if (pid < 0) {
      printf("REG-45 FAIL: fork case A\n");
      exit(1);
    }

    if (pid == 0) {
      char *end_ptr = sbrk(0);

      if (end_ptr == SBRK_ERROR)
        exit(2);

      process_end = (uint64)end_ptr;

      // Lam tron len boi so tiep theo cua 16.
      // Dia chi ket qua chac chan >= p->sz va can le 16 byte.
      invalid_sp = (process_end + 15ULL) & ~0xFULL;

      asm volatile("mv t0, sp\n"
                   "mv sp, %0\n"
                   "li a7, 24\n"
                   "ecall\n"
                   "mv sp, t0\n"
                   :
                   : "r"(invalid_sp)
                   : "t0", "a7", "memory");

      // Chi den day neu kernel khong tu choi frame.
      exit(0);
    }

    status = 0;

    if (wait(&status) != pid || status != -1) {
      printf("REG-45 FAIL: aligned address outside process memory "
             "(status=%d)\n",
             status);
      exit(1);
    }

    printf("REG-45 PASS: aligned address >= p->sz rejected\n");

    // ---------------------------------------------------------
    // REG-45B: Frame bat dau trong vung nho nhung vuot p->sz.
    // ---------------------------------------------------------

    pid = fork();

    if (pid < 0) {
      printf("REG-45 FAIL: fork case B\n");
      exit(1);
    }

    if (pid == 0) {
      char *end_ptr = sbrk(0);

      if (end_ptr == SBRK_ERROR)
        exit(2);

      process_end = (uint64)end_ptr;

      if (process_end < 32ULL)
        exit(2);

      // Lam tron xuong boi so 16 gan nhat nho hon p->sz.
      // Dia chi nam trong vung nho, nhung frame 296 byte
      // se vuot qua gioi han p->sz.
      invalid_sp = (process_end - 1ULL) & ~0xFULL;

      asm volatile("mv t0, sp\n"
                   "mv sp, %0\n"
                   "li a7, 24\n"
                   "ecall\n"
                   "mv sp, t0\n"
                   :
                   : "r"(invalid_sp)
                   : "t0", "a7", "memory");

      // Chi den day neu kernel chap nhan frame khong hop le.
      exit(0);
    }

    status = 0;

    if (wait(&status) != pid || status != -1) {
      printf("REG-45 FAIL: frame extends beyond p->sz "
             "(status=%d)\n",
             status);
      exit(1);
    }

    printf("REG-45 PASS: frame extending beyond p->sz rejected\n");
  }
  printf("===== TEST COMPLETED =====\n");
  exit(0);
}
