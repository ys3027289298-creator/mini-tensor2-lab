#if defined(__linux__)
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#endif

#include "argsort.h"

#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/mman.h>
#endif

/*
 * 返回把 x 排成升序的下标：out[k] 是第 k 小元素在原数组中的下标。
 *
 * 浮点键 LSB 基数排序，时间复杂度 O(n)：
 *   1. 浮点先转成可排序的无符号整数键（翻转符号位），键的数值序即 float 升序；
 *   2. 键与原下标打包成一个 uint64，分两趟各处理 16 位。每趟基数排序稳定，
 *      相等键自然保持原下标升序（即相等值按下标升序）。
 * 大数组按物理核数多线程并行；工作缓冲在多次调用间复用，避免重复申请/释放
 * 大块内存带来的映射与页故障开销。
 */

#define RADIX_BITS    16
#define RADIX_SIZE    (1u << RADIX_BITS)   /* 65536 个桶 */
#define RADIX_MASK    (RADIX_SIZE - 1u)
#define RADIX_PASSES  2                    /* 2 * 16 = 32，覆盖整个键 */
#define SERIAL_LIMIT  200000u              /* 小于该规模不开线程 */
#define MAX_THREADS   16
#define MIN_CHUNK     100000u              /* 每个线程至少处理的元素数 */

static inline uint32_t float_key(float f) {
    uint32_t u;
    memcpy(&u, &f, sizeof u);
    return (u & 0x80000000u) ? ~u : (u | 0x80000000u);
}

/* 物理核 cpu id 列表（避开 SMT 兄弟逻辑核），仅在首次调用时检测一次 */
static int g_cpu_ids[MAX_THREADS];
static int g_nphys;
static pthread_once_t g_topo_once = PTHREAD_ONCE_INIT;

static void detect_topology_once(void) {
#if defined(__linux__)
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    if (ncpu <= 0) return;
    int count = 0;
    for (int cpu = 0; cpu < ncpu && count < MAX_THREADS; cpu++) {
        char path[128];
        snprintf(path, sizeof path,
                 "/sys/devices/system/cpu/cpu%d/topology/thread_siblings_list", cpu);
        FILE *f = fopen(path, "r");
        if (!f) {                       /* 拓扑不可读则放弃钉核 */
            count = 0;
            return;
        }
        int first = -1, c;
        /* 形如 "8-9" 或 "8"，取该组的第一个 cpu 作为物理核代表 */
        if (fscanf(f, "%d", &c) == 1) first = c;
        fclose(f);
        if (first == cpu) g_cpu_ids[count++] = cpu;   /* 每个物理核只取第一个逻辑核 */
    }
    g_nphys = count;
#endif
}

/* 返回物理核数量，ids 指向内部缓存；检测不到时返回 0（调用方回退不钉核） */
static int physical_cores(const int **ids) {
    pthread_once(&g_topo_once, detect_topology_once);
    *ids = g_nphys > 0 ? g_cpu_ids : NULL;
    return g_nphys;
}

static void pin_to_cpu(int cpu) {
#if defined(__linux__)
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    pthread_setaffinity_np(pthread_self(), sizeof set, &set);
#else
    (void)cpu;
#endif
}

/* 工作缓冲，按需分配并在调用间复用 */
typedef struct {
    uint64_t *a;
    uint64_t *b;
    size_t   *counts;             /* [pass][thread][RADIX_SIZE] */
    size_t    cap;
    int       nthreads;
} workspace;

static workspace g_ws;
static pthread_mutex_t g_ws_lock = PTHREAD_MUTEX_INITIALIZER;

static void ws_release(workspace *ws) {
    free(ws->a);
    free(ws->b);
    free(ws->counts);
    ws->a = NULL;
    ws->b = NULL;
    ws->counts = NULL;
    ws->cap = 0;
    ws->nthreads = 0;
}

static void ws_advise(workspace *ws, size_t n) {
#if defined(__linux__) && defined(MADV_HUGEPAGE)
    madvise(ws->a, n * sizeof *ws->a, MADV_HUGEPAGE);
    madvise(ws->b, n * sizeof *ws->b, MADV_HUGEPAGE);
#else
    (void)ws;
    (void)n;
#endif
}

/* 单线程基数排序：在 a/b 两块缓冲间来回搬，返回最终结果所在的缓冲。
 * hist 为调用方提供的 RADIX_SIZE 个计数工作区（避免在栈上放大数组）。 */
static uint64_t *radix_serial(const float *x, size_t n,
                              uint64_t *a, uint64_t *b, size_t *hist) {
    for (size_t i = 0; i < n; i++)
        a[i] = ((uint64_t)float_key(x[i]) << 32) | (uint32_t)i;

    uint64_t *src = a, *dst = b;
    for (int pass = 0; pass < RADIX_PASSES; pass++) {
        int shift = 32 + pass * RADIX_BITS;
        memset(hist, 0, RADIX_SIZE * sizeof *hist);
        for (size_t i = 0; i < n; i++)
            hist[(src[i] >> shift) & RADIX_MASK]++;
        size_t acc = 0;
        for (uint32_t r = 0; r < RADIX_SIZE; r++) {
            size_t c = hist[r];
            hist[r] = acc;
            acc += c;
        }
        for (size_t i = 0; i < n; i++) {
            size_t d = hist[(src[i] >> shift) & RADIX_MASK]++;
            dst[d] = src[i];
        }
        uint64_t *t = src; src = dst; dst = t;
    }
    /* 两趟交换后 src 回到初始的 a，最终结果在 a */
    return src;
}

typedef struct {
    const float *x;
    size_t n;
    int nthreads;
    const int *cpu_ids;          /* 每个线程钉到的物理核，NULL 表示不钉 */
    uint64_t *a, *b;
    size_t *counts;
    pthread_barrier_t barrier;
    _Atomic int go;              /* 屏障初始化完成后置 1，放行工作线程 */
    _Atomic int abort;           /* 置 1 表示线程创建失败，工作线程直接退出 */
} radix_job;

typedef struct {
    radix_job *job;
    long tid;
} thread_arg;

static void *radix_worker(void *p) {
    thread_arg *ta = p;
    radix_job *j = ta->job;
    long tid = ta->tid;
    int T = j->nthreads;
    size_t n = j->n;

    if (j->cpu_ids) pin_to_cpu(j->cpu_ids[tid]);

    /* 等待主线程完成线程创建与屏障初始化；abort 时（创建失败）直接退出 */
    while (!atomic_load_explicit(&j->go, memory_order_acquire)) {
        if (atomic_load_explicit(&j->abort, memory_order_acquire))
            return NULL;
        sched_yield();
    }
    if (atomic_load_explicit(&j->abort, memory_order_acquire))
        return NULL;

    size_t chunk = (n + (size_t)T - 1) / (size_t)T;
    size_t lo = (size_t)tid * chunk;
    size_t hi = lo + chunk;
    if (hi > n) hi = n;

    uint64_t *src = j->a, *dst = j->b;

    /* 本线程分片：打包 (键 << 32 | 原下标) */
    for (size_t i = lo; i < hi; i++)
        src[i] = ((uint64_t)float_key(j->x[i]) << 32) | (uint32_t)i;
    pthread_barrier_wait(&j->barrier);

    for (int pass = 0; pass < RADIX_PASSES; pass++) {
        int shift = 32 + pass * RADIX_BITS;
        size_t *my = j->counts +
                     ((size_t)pass * (size_t)T + (size_t)tid) * RADIX_SIZE;

        memset(my, 0, RADIX_SIZE * sizeof *my);
        for (size_t i = lo; i < hi; i++)
            my[(src[i] >> shift) & RADIX_MASK]++;

        pthread_barrier_wait(&j->barrier);

        if (tid == 0) {
            /* 每个桶：先做线程间前缀，再叠加该桶的全局起始偏移 */
            size_t *base = j->counts + (size_t)pass * (size_t)T * RADIX_SIZE;
            size_t global = 0;
            for (uint32_t r = 0; r < RADIX_SIZE; r++) {
                size_t run = 0;
                for (int t = 0; t < T; t++) {
                    size_t c = base[(size_t)t * RADIX_SIZE + r];
                    base[(size_t)t * RADIX_SIZE + r] = global + run;
                    run += c;
                }
                global += run;
            }
        }

        pthread_barrier_wait(&j->barrier);

        size_t *off = j->counts +
                      ((size_t)pass * (size_t)T + (size_t)tid) * RADIX_SIZE;
        for (size_t i = lo; i < hi; i++) {
            size_t d = off[(src[i] >> shift) & RADIX_MASK]++;
            dst[d] = src[i];
        }

        pthread_barrier_wait(&j->barrier);

        if (tid == 0) {
            uint64_t *t = j->a; j->a = j->b; j->b = t;
        }

        pthread_barrier_wait(&j->barrier);
        src = j->a;
        dst = j->b;
    }
    return NULL;
}

/* 内存不足时的保底：原地堆排序，O(n log n)，值相等时下标小者优先 */
static void heapsort_fallback(const float *x, int *out, size_t n) {
    for (size_t i = 0; i < n; i++) out[i] = (int)i;

    #define LESS(a, b) ((x[(a)] < x[(b)]) || \
                        (x[(a)] == x[(b)] && (a) < (b)))
    #define SWAP(p, q) do { int tmp = (p); (p) = (q); (q) = tmp; } while (0)

    for (size_t i = n / 2; i-- > 0; ) {
        size_t root = i;
        for (;;) {
            size_t child = root * 2 + 1;
            if (child >= n) break;
            if (child + 1 < n && LESS(out[child], out[child + 1]))
                child++;
            if (!LESS(out[root], out[child])) break;
            SWAP(out[root], out[child]);
            root = child;
        }
    }
    for (size_t end = n; end > 1; ) {
        end--;
        SWAP(out[0], out[end]);
        size_t root = 0;
        for (;;) {
            size_t child = root * 2 + 1;
            if (child >= end) break;
            if (child + 1 < end && LESS(out[child], out[child + 1]))
                child++;
            if (!LESS(out[root], out[child])) break;
            SWAP(out[root], out[child]);
            root = child;
        }
    }
    #undef LESS
    #undef SWAP
}

void t2_argsort(const float *x, int *out, size_t n) {
    if (n == 0) return;
    if (n == 1) {
        out[0] = 0;
        return;
    }

    const int *cpu_ids;
    int nphys = physical_cores(&cpu_ids);

    int T;
    if (n < SERIAL_LIMIT) {
        T = 1;
    } else {
        long online = sysconf(_SC_NPROCESSORS_ONLN);
        T = (nphys > 0) ? nphys : (online > 0 ? (int)online : 1);
        if (T > MAX_THREADS) T = MAX_THREADS;
        while (T > 1 && (n / (size_t)T) < MIN_CHUNK)
            T >>= 1;
    }
    const int *use_ids = (nphys >= T) ? cpu_ids : NULL;

    pthread_mutex_lock(&g_ws_lock);
    workspace *ws = &g_ws;
    if (ws->cap < n || ws->nthreads < T) {
        ws_release(ws);
        ws->a = malloc(n * sizeof *ws->a);
        ws->b = malloc(n * sizeof *ws->b);
        ws->counts = calloc((size_t)RADIX_PASSES * (size_t)T * RADIX_SIZE,
                            sizeof *ws->counts);
        if (ws->a && ws->b && ws->counts) {
            ws->cap = n;
            ws->nthreads = T;
            ws_advise(ws, n);
        } else {
            ws_release(ws);
        }
    }

    if (!ws->a) {
        pthread_mutex_unlock(&g_ws_lock);
        heapsort_fallback(x, out, n);
        return;
    }

    uint64_t *result;
    if (T == 1) {
        result = radix_serial(x, n, ws->a, ws->b, ws->counts);
    } else {
        radix_job job = {
            .x = x, .n = n, .nthreads = T, .cpu_ids = use_ids,
            .a = ws->a, .b = ws->b, .counts = ws->counts,
            .go = 0, .abort = 0,
        };

        pthread_t threads[MAX_THREADS];
        thread_arg args[MAX_THREADS];
        int created = 0;
        /* 阶段一：创建工作线程，其 tid 固定为 1..T-1；屏障先不初始化，
           线程在 radix_worker 入口自旋等待 go 标志 */
        for (int t = 1; t < T; t++) {
            args[t].job = &job;
            args[t].tid = t;
            if (pthread_create(&threads[created], NULL, radix_worker, &args[t]) != 0)
                break;
            created++;
        }

        if (created == T - 1) {
            /* 全部就位：按 T 个等待者初始化屏障并放行 */
            pthread_barrier_init(&job.barrier, NULL, (unsigned)T);
            atomic_store_explicit(&job.go, 1, memory_order_release);
            args[0].job = &job;
            args[0].tid = 0;
            radix_worker(&args[0]);
            for (int k = 0; k < created; k++)
                pthread_join(threads[k], NULL);
            /* worker 每趟交换 job 内指针；两趟后最终结果落在 job.a（即原始 a）*/
            result = job.a;
            pthread_barrier_destroy(&job.barrier);
        } else {
            /* 极罕见的线程创建失败：标记中止，让已建线程在自旋点退出，再串行兜底 */
            atomic_store_explicit(&job.abort, 1, memory_order_release);
            atomic_store_explicit(&job.go, 1, memory_order_release);
            for (int k = 0; k < created; k++)
                pthread_join(threads[k], NULL);
            result = radix_serial(x, n, ws->a, ws->b, ws->counts);
        }
    }

    for (size_t i = 0; i < n; i++)
        out[i] = (int)(uint32_t)result[i];

    pthread_mutex_unlock(&g_ws_lock);
}
