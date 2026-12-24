/* What the engine takes from the system's C headers, for tools/ci/check-32bit-compile.py. That check only asks
 * whether the 32-bit builds of the original still compile, so nothing here has to be right for a program that
 * runs: the types have the sizes of 32-bit Linux, the numbers are only different from one another. A function
 * the engine takes up later is added here. */
#ifndef COD2_CHECK_SYSTEM_H
#define COD2_CHECK_SYSTEM_H
#include <float.h>
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

/* Types */
typedef int ssize_t, pid_t, clockid_t, pthread_once_t;
typedef unsigned uid_t, gid_t, mode_t, dev_t, nlink_t, socklen_t, in_addr_t, pthread_key_t;
typedef unsigned short sa_family_t, in_port_t;
typedef long off_t, time_t, suseconds_t, fpos_t;
typedef unsigned long clock_t, ino_t, pthread_t;
typedef unsigned char u_char;
typedef unsigned short u_short;
typedef unsigned u_int;
typedef unsigned long u_long;
typedef struct check_file FILE;
typedef struct check_directory DIR;
typedef struct { int data[6]; } pthread_mutex_t;
typedef struct { int data[12]; } pthread_cond_t;
typedef struct { int data[9]; } pthread_attr_t;
typedef struct { int data; } pthread_mutexattr_t, pthread_condattr_t;
typedef struct { long fds_bits[32]; } fd_set;
typedef struct { unsigned long bits[32]; } sigset_t;
typedef struct { int si_signo, si_code; void *si_addr; } siginfo_t;
typedef void (*sighandler_t)(int);
typedef struct { void *ss_sp; int ss_flags; size_t ss_size; } stack_t;
struct timeval { time_t tv_sec; suseconds_t tv_usec; };
struct timespec { time_t tv_sec; long tv_nsec; };
struct tm {
    int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
    long tm_gmtoff;
    const char *tm_zone;
};
struct stat {
    dev_t st_dev;
    ino_t st_ino;
    mode_t st_mode;
    nlink_t st_nlink;
    off_t st_size;
    time_t st_atime, st_mtime, st_ctime;
};
struct dirent { ino_t d_ino; unsigned char d_type; char d_name[256]; };
struct in_addr { in_addr_t s_addr; };
struct sockaddr { sa_family_t sa_family; char sa_data[14]; };
struct sockaddr_in { sa_family_t sin_family; in_port_t sin_port; struct in_addr sin_addr; char sin_zero[8]; };
struct hostent { char *h_name, **h_aliases; int h_addrtype, h_length; char **h_addr_list; };
struct sigaction {
    union { sighandler_t sa_handler; void (*sa_sigaction)(int, siginfo_t *, void *); };
    sigset_t sa_mask;
    int sa_flags;
};
struct utsname { char sysname[65], nodename[65], release[65], version[65], machine[65]; };
struct rusage { struct timeval ru_utime, ru_stime; long rest[14]; };
struct rlimit;   /* the engine's own headers lay it out */

/* stdio.h. The engine declares malloc and qsort itself in places, with other types: they are left to it. */
extern FILE *stdin, *stdout, *stderr;
FILE *fopen(const char *, const char *);
FILE *fdopen(int, const char *);
FILE *freopen(const char *, const char *, FILE *);
int fclose(FILE *);
int fflush(FILE *);
int fseek(FILE *, long, int);
long ftell(FILE *);
int feof(FILE *);
int ferror(FILE *);
int fileno(FILE *);
size_t fread(void *, size_t, size_t, FILE *);
size_t fwrite(const void *, size_t, size_t, FILE *);
char *fgets(char *, int, FILE *);
int fgetc(FILE *);
int getc(FILE *);
int fputs(const char *, FILE *);
int fputc(int, FILE *);
int puts(const char *);
int putchar(int);
int remove(const char *);
int rename(const char *, const char *);
int printf(const char *, ...);
int fprintf(FILE *, const char *, ...);
int sprintf(char *, const char *, ...);
int snprintf(char *, size_t, const char *, ...);
int vfprintf(FILE *, const char *, va_list);
int vsprintf(char *, const char *, va_list);
int vsnprintf(char *, size_t, const char *, va_list);
int sscanf(const char *, const char *, ...);
int setvbuf(FILE *, char *, int, size_t);
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define BUFSIZ 1024
#define _IONBF 2

/* stdlib.h */
void *calloc(size_t, size_t);
void *realloc(void *, size_t);
void free(void *);
void exit(int) __attribute__((noreturn));
void _exit(int) __attribute__((noreturn));
void abort(void) __attribute__((noreturn));
int atexit(void (*)(void));
int system(const char *);
char *getenv(const char *);
int setenv(const char *, const char *, int);
char *realpath(const char *, char *);
int mkstemp(char *);
int abs(int);
int rand(void);
void srand(unsigned);
int atoi(const char *);
long atol(const char *);
double atof(const char *);
long strtol(const char *, char **, int);
unsigned long strtoul(const char *, char **, int);
double strtod(const char *, char **);
float strtof(const char *, char **);
#define RAND_MAX 2147483647
#define alloca __builtin_alloca

/* string.h, strings.h, ctype.h, fnmatch.h */
void *memcpy(void *, const void *, size_t);
void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t);
void *memchr(const void *, int, size_t);
int memcmp(const void *, const void *, size_t);
size_t strlen(const char *);
int strcmp(const char *, const char *);
int strncmp(const char *, const char *, size_t);
int strcasecmp(const char *, const char *);
int strncasecmp(const char *, const char *, size_t);
char *strcpy(char *, const char *);
char *strncpy(char *, const char *, size_t);
char *strcat(char *, const char *);
char *strncat(char *, const char *, size_t);
char *strchr(const char *, int);
char *strrchr(const char *, int);
char *strstr(const char *, const char *);
char *strpbrk(const char *, const char *);
char *strtok(char *, const char *);
char *strdup(const char *);
char *strerror(int);
size_t strspn(const char *, const char *);
size_t strcspn(const char *, const char *);
int isalnum(int);
int isalpha(int);
int iscntrl(int);
int isdigit(int);
int islower(int);
int isprint(int);
int ispunct(int);
int isspace(int);
int isupper(int);
int isxdigit(int);
int tolower(int);
int toupper(int);
int fnmatch(const char *, const char *, int);
#define FNM_CASEFOLD 16

/* math.h */
double acos(double), asin(double), atan(double), atan2(double, double), ceil(double), cos(double), exp(double),
       fabs(double), floor(double), fmod(double, double), frexp(double, int *), ldexp(double, int), log(double),
       log10(double), modf(double, double *), nearbyint(double), pow(double, double), rint(double), sin(double),
       sqrt(double), tan(double);
float acosf(float), asinf(float), atanf(float), atan2f(float, float), ceilf(float), cosf(float), expf(float),
      fabsf(float), floorf(float), fmaxf(float, float), fminf(float, float), fmodf(float, float), hypotf(float, float),
      log2f(float), logf(float), nearbyintf(float), powf(float, float), rintf(float), roundf(float), sinf(float),
      sqrtf(float), tanf(float), truncf(float);
long lrint(double), lrintf(float), lroundf(float);
#define M_PI 3.14159265358979323846
#define HUGE_VAL __builtin_huge_val()
#define INFINITY __builtin_inff()
#define NAN __builtin_nanf("")
#define isfinite(x) __builtin_isfinite(x)
#define isinf(x) __builtin_isinf(x)
#define isnan(x) __builtin_isnan(x)

/* time.h, sys/time.h, sys/select.h */
time_t time(time_t *);
time_t mktime(struct tm *);
clock_t clock(void);
struct tm *gmtime(const time_t *);
struct tm *localtime(const time_t *);
struct tm *localtime_r(const time_t *, struct tm *);
char *asctime(const struct tm *);
char *ctime(const time_t *);
size_t strftime(char *, size_t, const char *, const struct tm *);
int clock_gettime(clockid_t, struct timespec *);
int gettimeofday(struct timeval *, void *);
int nanosleep(const struct timespec *, struct timespec *);
int select(int, fd_set *, fd_set *, fd_set *, struct timeval *);
#define CLOCKS_PER_SEC 1000000
#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 1
#define FD_ZERO(set) memset(set, 0, sizeof(*(set)))
#define FD_SET(fd, set) ((set)->fds_bits[(fd) / 32] |= 1L << ((fd) % 32))
#define FD_ISSET(fd, set) (!!((set)->fds_bits[(fd) / 32] & (1L << ((fd) % 32))))

/* unistd.h, fcntl.h, dirent.h, sys/stat.h, sys/mman.h, sys/resource.h, sys/utsname.h, sys/wait.h, dlfcn.h, sched.h */
int open(const char *, int, ...);
int close(int);
ssize_t read(int, void *, size_t);
ssize_t write(int, const void *, size_t);
ssize_t readlink(const char *, char *, size_t);
off_t lseek(int, off_t, int);
int fcntl(int, int, ...);
int fsync(int);
int ftruncate(int, off_t);
int dup2(int, int);
int pipe(int *);
int access(const char *, int);
int chdir(const char *);
int chmod(const char *, mode_t);
int mkdir(const char *, mode_t);
int rmdir(const char *);
int unlink(const char *);
int stat(const char *, struct stat *);
int lstat(const char *, struct stat *);
int fstat(int, struct stat *);
char *getcwd(char *, size_t);
DIR *opendir(const char *);
struct dirent *readdir(DIR *);
int closedir(DIR *);
int isatty(int);
unsigned sleep(unsigned);
int usleep(unsigned);
long sysconf(int);
int gethostname(char *, size_t);
int uname(struct utsname *);
uid_t getuid(void);
uid_t geteuid(void);
pid_t getpid(void);
pid_t fork(void);
pid_t waitpid(pid_t, int *, int);
int execl(const char *, const char *, ...);
int execv(const char *, char *const *);
int execvp(const char *, char *const *);
int getrusage(int, struct rusage *);
int getrlimit(int, struct rlimit *);
int setrlimit(int, const struct rlimit *);
void *mmap(void *, size_t, int, int, int, off_t);
int munmap(void *, size_t);
int sched_yield(void);
void *dlopen(const char *, int);
void *dlsym(void *, const char *);
int dlclose(void *);
typedef struct { const char *dli_fname; void *dli_fbase; const char *dli_sname; void *dli_saddr; } Dl_info;
int dladdr(const void *, Dl_info *);
char *dlerror(void);
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0100
#define O_EXCL 0200
#define O_TRUNC 01000
#define O_NONBLOCK 04000
#define F_GETFD 1
#define F_SETFD 2
#define F_GETFL 3
#define F_SETFL 4
#define FD_CLOEXEC 1
#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4
#define S_IFMT 0170000
#define S_IFDIR 0040000
#define S_IFREG 0100000
#define S_IRWXU 0700
#define S_ISDIR(mode) (((mode) & S_IFMT) == S_IFDIR)
#define S_ISREG(mode) (((mode) & S_IFMT) == S_IFREG)
#define DT_DIR 4
#define DT_REG 8
#define PATH_MAX 4096
#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#define _SC_PAGESIZE 30
#define _SC_NPROCESSORS_ONLN 84
#define _SC_PHYS_PAGES 85
#define RUSAGE_SELF 0
#define RTLD_LAZY 1
#define RTLD_NOW 2

/* signal.h */
sighandler_t signal(int, sighandler_t);
int sigaction(int, const struct sigaction *, struct sigaction *);
int sigemptyset(sigset_t *);
int sigaltstack(const stack_t *, stack_t *);
int raise(int);
int kill(pid_t, int);
#define SIG_DFL ((sighandler_t)0)
#define SIG_IGN ((sighandler_t)1)
#define SA_SIGINFO 4
#define SA_ONSTACK 0x08000000
#define SA_RESTART 0x10000000
#define NSIG 65
enum {
    SIGHUP = 1, SIGINT, SIGQUIT, SIGILL, SIGTRAP, SIGABRT, SIGBUS, SIGFPE, SIGKILL, SIGUSR1, SIGSEGV, SIGUSR2,
    SIGPIPE, SIGALRM, SIGTERM, SIGIOT = SIGABRT
};

/* pthread.h */
int pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int pthread_join(pthread_t, void **);
int pthread_detach(pthread_t);
int pthread_equal(pthread_t, pthread_t);
pthread_t pthread_self(void);
int pthread_mutexattr_init(pthread_mutexattr_t *);
int pthread_mutexattr_settype(pthread_mutexattr_t *, int);
int pthread_mutex_init(pthread_mutex_t *, const pthread_mutexattr_t *);
int pthread_mutex_lock(pthread_mutex_t *);
int pthread_mutex_unlock(pthread_mutex_t *);
int pthread_mutex_destroy(pthread_mutex_t *);
int pthread_cond_init(pthread_cond_t *, const pthread_condattr_t *);
int pthread_cond_wait(pthread_cond_t *, pthread_mutex_t *);
int pthread_cond_signal(pthread_cond_t *);
int pthread_cond_broadcast(pthread_cond_t *);
int pthread_cond_destroy(pthread_cond_t *);
#define PTHREAD_MUTEX_INITIALIZER {{0}}
#define PTHREAD_COND_INITIALIZER {{0}}
#define PTHREAD_ONCE_INIT 0
#define PTHREAD_MUTEX_RECURSIVE 1

/* sys/socket.h, sys/ioctl.h, netinet/in.h, arpa/inet.h, netdb.h */
int socket(int, int, int);
int bind(int, const struct sockaddr *, socklen_t);
int connect(int, const struct sockaddr *, socklen_t);
int setsockopt(int, int, int, const void *, socklen_t);
int getsockname(int, struct sockaddr *, socklen_t *);
int ioctl(int, unsigned long, ...);
ssize_t send(int, const void *, size_t, int);
ssize_t sendto(int, const void *, size_t, int, const struct sockaddr *, socklen_t);
ssize_t recv(int, void *, size_t, int);
ssize_t recvfrom(int, void *, size_t, int, struct sockaddr *, socklen_t *);
struct hostent *gethostbyname(const char *);
in_addr_t inet_addr(const char *);
char *inet_ntoa(struct in_addr);
#define htons(x) __builtin_bswap16(x)
#define ntohs(x) __builtin_bswap16(x)
#define htonl(x) __builtin_bswap32(x)
#define ntohl(x) __builtin_bswap32(x)
#define h_addr h_addr_list[0]
#define AF_INET 2
#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define IPPROTO_UDP 17
#define SOL_SOCKET 1
#define SO_REUSEADDR 2
#define SO_BROADCAST 6
#define INADDR_ANY 0u
#define INADDR_BROADCAST 0xffffffffu
#define FIONBIO 0x5421

/* endian.h, assert.h */
#define __LITTLE_ENDIAN 1234
#define __BIG_ENDIAN 4321
#define __BYTE_ORDER __LITTLE_ENDIAN
#define assert(x) ((void)0)

/* errno.h, execinfo.h, ucontext.h */
extern int errno;
int backtrace(void **, int);
typedef int greg_t;
typedef struct { struct { greg_t gregs[19]; } uc_mcontext; } ucontext_t;
enum { REG_EDI = 4, REG_ESI, REG_EBP, REG_ESP, REG_EBX, REG_EDX, REG_ECX, REG_EAX, REG_EIP = 14, REG_EFL = 16 };
char **backtrace_symbols(void *const *, int);
void backtrace_symbols_fd(void *const *, int, int);
enum { ENOENT = 2, EINTR = 4, EAGAIN = 11, EWOULDBLOCK = EAGAIN, EEXIST = 17, ENOTDIR = 20, EINVAL = 22, ENOSPC = 28,
       ERANGE = 34, EAFNOSUPPORT = 97, EADDRNOTAVAIL = 99, ECONNRESET = 104, ECONNREFUSED = 111 };
#endif
