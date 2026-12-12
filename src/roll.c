#include "roll.h"

#include <pthread.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#if defined(__AVX__)
#include <immintrin.h>
#define T2_ROLL_HAVE_AVX 1
#endif

/* 逐行循环移位：每一行按自己的 shift 滚动，shift 可为负数。
 * 正数右移（末尾绕回头部），负数左移（头部绕回末尾）；所有行位数相同
 * 时与整批一起挪的结果一致。位移先对行长取模，故 shift 为 0 或等于
 * 行长（及其倍数）时该行保持不变。
 *
 * 性能：取模后的一次滚动等价于两段不重叠的整块搬运。普通 memcpy 会让
 * 只写的输出缓冲产生读-改-写（RFO）流量，大批量下带宽吃紧；这里对对齐
 * 的中段使用非临时流式存储，绕过缓存、省去 RFO 读，把每次搬运的流量从
 * “读两份+写一份”降到“读一份+写一份”。再按行块分摊到多线程并行。 */

#define T2_ROLL_THREADS_MAX 8
/* 每个线程至少承担这么多行，行数太少时退化成单线程，省去建线程开销 */
#define T2_ROLL_ROWS_PER_THREAD (1u << 13)

/* 非临时流式搬运：dst 未按 32 字节对齐的头部先逐元素补齐，对齐中段用
 * AVX NT 存储整批写出，尾部再逐元素收尾。任何对齐情况都安全。 */
static inline void roll_stream(float *dst, const float *src, size_t cnt) {
    size_t i = 0;
#ifdef T2_ROLL_HAVE_AVX
    while (i < cnt && ((((uintptr_t)(dst + i)) & 31u) != 0)) {
        dst[i] = src[i];
        i++;
    }
    for (; i + 8 <= cnt; i += 8) {
        _mm256_stream_ps(dst + i, _mm256_loadu_ps(src + i));
    }
#endif
    for (; i < cnt; i++) dst[i] = src[i];
}

typedef struct {
    const float *x;
    const int *shift;
    float *out;
    size_t c;
    size_t row_begin;
    size_t row_end;
    int use_stream;
    int is_pow2;     /* 行长为 2 的幂时置位，可用按位与替代取模 */
} roll_job;

static void *roll_worker(void *arg) {
    roll_job *job = arg;
    const size_t c = job->c;
    for (size_t r = job->row_begin; r < job->row_end; r++) {
        const float *src = job->x + r * c;
        float *dst = job->out + r * c;
        long s;
        if (job->is_pow2) {
            /* 2 的幂：按位与即取模，且对负位移天然得到正确的非负余数，
             * 省掉每行一次整数除法，窄行大批量下显著降低 CPU 开销 */
            s = (long)job->shift[r] & ((long)c - 1);
        } else {
            s = (long)job->shift[r] % (long)c;   /* 取模，兼容 |shift| >= c */
            if (s < 0) s += (long)c;              /* 负位移折算成正向右移 */
        }
        size_t k = (size_t)s;                      /* 右移位数，范围 [0, c) */

        if (k == 0) {
            if (job->use_stream) roll_stream(dst, src, c);
            else memcpy(dst, src, c * sizeof(float));
            continue;
        }
        if (job->use_stream) {
            /* 右移 k 位：src 末段 k 个元素搬到 dst 开头，其余顺移到后部 */
            roll_stream(dst, src + (c - k), k);
            roll_stream(dst + k, src, c - k);
        } else {
            memcpy(dst, src + (c - k), k * sizeof(float));
            memcpy(dst + k, src, (c - k) * sizeof(float));
        }
    }
#ifdef T2_ROLL_HAVE_AVX
    if (job->use_stream) _mm_sfence();   /* 保证流式存储对后续读取可见 */
#endif
    return NULL;
}

static unsigned hardware_threads(void) {
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    if (n < 1) n = 1;
    if (n > T2_ROLL_THREADS_MAX) n = T2_ROLL_THREADS_MAX;
    return (unsigned)n;
}

void t2_roll(const float *x, const int *shift, float *out, size_t n, size_t c) {
    if (c == 0 || n == 0) return;

    int is_pow2 = (c & (c - 1)) == 0;   /* 2 的幂（c>=1）才能走掩码快路径 */

    unsigned hw = hardware_threads();
    /* 行数不足以喂满至少两个线程时直接单线程处理 */
    if (hw < 2 || n < (size_t)2 * T2_ROLL_ROWS_PER_THREAD) {
        roll_job job = {x, shift, out, c, 0, n, 0, is_pow2};
        roll_worker(&job);
        return;
    }

    unsigned threads = (unsigned)(n / T2_ROLL_ROWS_PER_THREAD);
    if (threads > hw) threads = hw;
    if (threads < 1) threads = 1;

    /* 流式存储对各种行长都更稳：窄行用标量收尾、宽行走 NT 中段，
     * 且始终省掉输出缓冲的 RFO 读流量。无 AVX 时该函数退化为标量拷贝。 */
    int use_stream = 1;

    roll_job jobs[T2_ROLL_THREADS_MAX];
    pthread_t tids[T2_ROLL_THREADS_MAX];
    unsigned created = 0;
    for (unsigned t = 0; t < threads; t++) {
        jobs[t].x = x;
        jobs[t].shift = shift;
        jobs[t].out = out;
        jobs[t].c = c;
        jobs[t].row_begin = n * t / threads;
        jobs[t].row_end = n * (t + 1) / threads;
        jobs[t].use_stream = use_stream;
        jobs[t].is_pow2 = is_pow2;
        if (pthread_create(&tids[t], NULL, roll_worker, &jobs[t]) != 0) {
            /* 建线程失败：本线程从失败处起把剩余所有行块串行做完 */
            roll_job fallback = {x, shift, out, c, jobs[t].row_begin, n,
                                 use_stream, is_pow2};
            roll_worker(&fallback);
            break;
        }
        created++;
    }
    for (unsigned t = 0; t < created; t++) pthread_join(tids[t], NULL);
}
