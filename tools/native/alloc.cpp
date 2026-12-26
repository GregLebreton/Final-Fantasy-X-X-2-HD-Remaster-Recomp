/* A plain allocator for the compiler's process: free lists per thread, by size class, from one reserved range.
 * No headers: a table gives each 64 KB span's class. A block may be freed by any thread (it joins that thread's list).
 * Pointers from outside the range (libc's own) go back to libc. */
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <atomic>
#include <dlfcn.h>
#include <sys/mman.h>
#include <pthread.h>
#include <unistd.h>
size_t alloc_limit = 9ull << 30;                              /* the whole process; the Thor has 15 GB */
namespace {
constexpr size_t RANGE = 1ull << 36, SPAN = 1 << 16, CHUNK = 1 << 21; constexpr int NC = 160;
char *base_; std::atomic<size_t> used_{0}; uint8_t kind_[RANGE / SPAN];
struct Free { Free *next; }; struct Heap { Free *f[NC]; char *p[NC], *e[NC]; char *cp, *ce; };
__thread Heap h_;
inline int cls(size_t n) { if (n <= 1024) return n ? (n - 1) >> 4 : 0; int b = 63 - __builtin_clzll(n - 1); return 64 + (b - 10) * 4 + (((n - 1) >> (b - 2)) & 3); }
inline size_t size(int c) { if (c < 64) return (c + 1) << 4; int b = (c - 64) / 4 + 10, q = (c - 64) & 3; return (size_t)(5 + q) << (b - 2); }
pthread_key_t key_; void leave(void *);
__attribute__((constructor(101))) void init() { if (!base_) { void *p = mmap(0, RANGE + SPAN, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (p == MAP_FAILED) __builtin_trap(); pthread_key_create(&key_, leave); base_ = (char *)(((uintptr_t)p + SPAN - 1) & ~(SPAN - 1)); } }
char *spans(size_t n) { Heap &h = h_; if (n < CHUNK / 4) { if ((size_t)(h.ce - h.cp) < n) { h.cp = spans(CHUNK); h.ce = h.cp + CHUNK; } char *r = h.cp; h.cp += n; return r; }
    size_t at = used_.fetch_add(n);
    if (at + n > alloc_limit) { static const char m[] = "allocator: memory limit reached, stopping\n"; (void)!write(2, m, sizeof m - 1); _exit(77); }   /* this process ends, not the device */
    return base_ + at; }
/* a thread that ends hands its free blocks to the others */
pthread_mutex_t mu_ = PTHREAD_MUTEX_INITIALIZER; std::atomic<Free *> left_[NC]; __thread bool known_;
void leave(void *) { Heap &h = h_; pthread_mutex_lock(&mu_); for (int c = 0; c < NC; c++) if (Free *f = h.f[c]) { Free *l = f; while (l->next) l = l->next; l->next = left_[c].load(); left_[c] = f; h.f[c] = 0; } pthread_mutex_unlock(&mu_); }
void *taken(int c) { pthread_mutex_lock(&mu_); Free *f = left_[c].load(); left_[c] = 0; pthread_mutex_unlock(&mu_); if (f) h_.f[c] = f->next; return f; }
__attribute__((noinline)) void *more(int c) { if (!base_) init(); if (!known_) known_ = true, pthread_setspecific(key_, (void *)1); if (left_[c].load(std::memory_order_relaxed)) if (void *q = taken(c)) return q; Heap &h = h_; size_t s = size(c), n = s <= 4096 ? SPAN : (s + SPAN - 1) & ~(SPAN - 1); if (s > 4096 && s < SPAN) n = SPAN * 4;
    char *p = spans(n); memset(kind_ + (p - base_) / SPAN, c + 1, n / SPAN); h.p[c] = p + s; h.e[c] = p + n; return p; }
constexpr int BIG = 64 + (16 - 10) * 4;                          /* above 64 KB: one list for all threads, or each would hoard */
__attribute__((noinline)) void *big(int c) { if (!base_) init(); pthread_mutex_lock(&mu_); Free *f = left_[c].load(); if (f) left_[c] = f->next; pthread_mutex_unlock(&mu_); if (f) return f;
    size_t n = (size(c) + SPAN - 1) & ~(SPAN - 1); char *p = spans(n); memset(kind_ + (p - base_) / SPAN, c + 1, n / SPAN); return p; }
inline void *get(size_t n) { int c = cls(n); if (c >= NC) { errno = ENOMEM; return 0; } if (c >= BIG) return big(c); Heap &h = h_; if (Free *f = h.f[c]) { h.f[c] = f->next; return f; }
    size_t s = size(c); if (h.p[c] && (size_t)(h.e[c] - h.p[c]) >= s) { char *r = h.p[c]; h.p[c] += s; return r; } return more(c); }
inline bool ours(void *p) { return (size_t)((char *)p - base_) < RANGE && base_; }
inline size_t room(void *p) { return size(kind_[((char *)p - base_) / SPAN] - 1); }
template <class F> F real(const char *n) { return (F)dlsym(RTLD_NEXT, n); }
}
#define X extern "C" __attribute__((visibility("default")))
X void *malloc(size_t n) { return get(n); }
X void free(void *p) { if (!p) return; if (!ours(p)) { static auto f = real<void (*)(void *)>("free"); f(p); return; } int c = kind_[((char *)p - base_) / SPAN] - 1; if (c >= BIG) { pthread_mutex_lock(&mu_); ((Free *)p)->next = left_[c].load(); left_[c] = (Free *)p; pthread_mutex_unlock(&mu_); return; } ((Free *)p)->next = h_.f[c]; h_.f[c] = (Free *)p; }
X void *calloc(size_t a, size_t b) { size_t n; if (__builtin_mul_overflow(a, b, &n)) return 0; void *p = get(n); if (p) memset(p, 0, n); return p; }
X size_t malloc_usable_size(const void *p) { if (!p) return 0; if (!ours((void *)p)) return real<size_t (*)(const void *)>("malloc_usable_size")(p); return room((void *)p); }
X void *realloc(void *p, size_t n) { if (!p) return get(n); if (!n) { free(p); return 0; } size_t o = malloc_usable_size(p); if (ours(p) && n <= o && n > o / 4) return p; void *q = get(n); if (q) { memcpy(q, p, o < n ? o : n); free(p); } return q; }
/* larger alignment: power of two sizes up to 64 KB sit on their own size within a span */
X void *memalign(size_t a, size_t n) { if (a <= 16) return get(n); size_t s = a; while (s < n) s <<= 1; if (a > SPAN) return real<void *(*)(size_t, size_t)>("memalign")(a, n); return get(s); }
X void *aligned_alloc(size_t a, size_t n) { return memalign(a, n); }
X int posix_memalign(void **o, size_t a, size_t n) { void *p = memalign(a, n); if (!p) return ENOMEM; *o = p; return 0; }
X size_t alloc_used() { return used_; }
