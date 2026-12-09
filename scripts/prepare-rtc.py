from pathlib import Path
import re
rtc = Path('deps/libdatachannel')
mb = Path('deps/mbedtls')
def change(path, a, b, count=1):
    p=Path(path); s=p.read_text()
    if s.count(a)<count: raise RuntimeError(f'upstream patch target missing: {p}: {a}')
    p.write_text(s.replace(a,b,count))
# Use the existing Vita hardware entropy/time hooks, never POSIX /dev/urandom.
p=mb/'include/mbedtls/mbedtls_config.h'
s=p.read_text()
for macro in ('MBEDTLS_SSL_DTLS_SRTP','MBEDTLS_NO_PLATFORM_ENTROPY','MBEDTLS_ENTROPY_HARDWARE_ALT','MBEDTLS_PLATFORM_MS_TIME_ALT','MBEDTLS_THREADING_C','MBEDTLS_THREADING_PTHREAD'):
    if not re.search(r'^#define '+macro+r'\b',s,re.M):
        s=re.sub(r'^//\s*#define '+macro+r'\b.*$', '#define '+macro, s, count=1, flags=re.M)
    if not re.search(r'^#define '+macro+r'\b',s,re.M): raise RuntimeError('missing mbedTLS option '+macro)
s=re.sub(r'^#define MBEDTLS_NET_C\b.*$', '// MBEDTLS_NET_C: Vita uses native socket BIO',s,flags=re.M)
p.write_text(s)
# libdatachannel's finder expects preinstalled libraries; use exactly the built targets.
p=rtc/'deps/libsrtp/CMakeLists.txt'
change(p,'  find_package(MbedTLS REQUIRED)','  if(NOT TARGET mbedtls)\n    find_package(MbedTLS REQUIRED)\n  endif()')
# Keep ICE random generation fail-closed on the platform, including RNG failure.
p=rtc/'deps/libjuice/src/random.c'
s=p.read_text(); a=s.index('#if defined(__linux__)')
s=s[:a]+'''#if defined(__vita__)
#include <psp2/kernel/rng.h>
#include <stdlib.h>
static int random_bytes(void *buf, size_t size) {
    unsigned char *p = buf;
    while (size) {
        size_t n = size > 64 ? 64 : size;
        if (sceKernelGetRandomNumber(p,n)<0) abort();
        p+=n; size-=n;
    }
    return 0;
}
#elif '''+s[a+4:]
p.write_text(s)
# Vita poll has historically missed readiness notifications; cap blocking periods.
for n in ('conn_poll','conn_mux','conn_thread'):
    p=rtc/f'deps/libjuice/src/{n}.c';change(p,'(int)timediff);','(int)(timediff > 25 ? 25 : timediff));')
# BSD sockaddr layout used by VitaSDK, including SCTP AF_CONN.
p=rtc/'deps/usrsctp/usrsctplib/usrsctp.h'
change(p,'#if defined(__APPLE__) || defined(__Bitrig__) || defined(__DragonFly__) ||', '#if defined(__vita__) || defined(__APPLE__) || defined(__Bitrig__) || defined(__DragonFly__) ||')
p=rtc/'deps/usrsctp/usrsctplib/user_environment.c'
change(p,'#elif defined(__linux__)','#elif defined(__vita__)\n#include <psp2/kernel/rng.h>\n#include <stdlib.h>\nvoid init_random(void) {}\nvoid finish_random(void) {}\nvoid read_random(void *buf, size_t size) {\n unsigned char *p=buf;while(size){size_t n=size>64?64:size;if(sceKernelGetRandomNumber(p,n)<0)abort();p+=n;size-=n;}\n}\n#elif defined(__linux__)')
# Re-seeding on every operation is particularly slow on the handheld.
for n in ('certificate.cpp','dtlstransport.cpp'):
    p=rtc/f'src/impl/{n}';change(p,'MBEDTLS_CTR_DRBG_PR_ON','MBEDTLS_CTR_DRBG_PR_OFF')
# Move the SCTP receiver's large scratch buffer off the thread stack.
p=rtc/'src/impl/sctptransport.cpp'
change(p,'byte buffer[bufferSize];','std::vector<byte> bufferStorage(bufferSize);\n\t\t\tbyte *buffer = bufferStorage.data();')
# The upstream file uses sizeof(buffer) in some versions; inspect at build time.
# Header-only Vita shims are maintained in this repository, not in third-party trees.

# Make cleanup report failure to the Vita wrapper; never free callback userdata
# if upstream's asynchronous cleanup timed out.
p=rtc/'src/capi.cpp'
s=p.read_text().replace('#include "impl/internals.hpp"','#include "impl/internals.hpp"\n#include "impl/init.hpp"')
a=s.index('void rtcCleanup() {')
b=s.index('\n}',a)+2
s=s[:a]+'''extern "C" void vf_rtc_diag(int stage, int code);
extern "C" unsigned long long vf_rtc_clock_ms(void);
extern "C" void vf_rtc_delay_ms(unsigned ms);
extern "C" int vf_rtc_pool_size(void);
extern "C" int vf_rtc_preload_checked(void) {
    try { vf_rtc_diag(104,0); rtc::SetThreadPoolSize(vf_rtc_pool_size()); vf_rtc_diag(105,0); rtc::Preload(); return 0; }
    catch (const std::system_error &e) { vf_rtc_diag(100,e.code().value()); return -2; }
    catch (const std::bad_alloc &) { vf_rtc_diag(101,0); return -3; }
    catch (const std::exception &) { vf_rtc_diag(102,0); return -4; }
    catch (...) { vf_rtc_diag(103,0); return -5; }
}
extern "C" int vf_rtc_close_session_checked(void) {
    try {
        eraseAll();
        auto start=vf_rtc_clock_ms();
        // Keep the global library token until process exit. Wait for all peer,
        // transport and asynchronous teardown references to be released.
        for (;;) {
            auto refs=rtc::impl::Init::Instance().vitaTokenReferences();
            if (refs==1) return 0;
            if (refs<1 || vf_rtc_clock_ms()-start>=15000) {
                vf_rtc_diag(310,int(refs)); return -1;
            }
            vf_rtc_delay_ms(20);
        }
    } catch (...) { return -2; }
}
extern "C" int vf_rtc_cleanup_checked(void) {
    try {
        eraseAll();
        auto future=rtc::Cleanup();
        if (!future.valid()) return -2;
        auto start=vf_rtc_clock_ms();
        // Poll readiness with the Vita monotonic clock. Avoid libc timed-wait clock assumptions.
        while (future.wait_for(0ms)!=std::future_status::ready) {
            if (vf_rtc_clock_ms()-start>=10000) return -1;
            vf_rtc_delay_ms(20);
        }
        future.get();
        return 0;
    } catch (const std::system_error &e) { vf_rtc_diag(110,e.code().value()); return -3; }
      catch (const std::exception &) { vf_rtc_diag(111,0); return -4; }
      catch (...) { return -5; }
}
void rtcCleanup() { (void)vf_rtc_cleanup_checked(); }'''+s[b:]
p.write_text(s)

# Monotonic Vita timer for Mbed TLS; wall clock changes cannot alter DTLS delays.
p=mb/'library/timing.c'
change(p,'#if !defined(_WIN32) && !defined(MBEDTLS_PLATFORM_IS_UNIXLIKE)', '#if !defined(_WIN32) && !defined(MBEDTLS_PLATFORM_IS_UNIXLIKE) && !defined(__vita__)')
change(p,'#if defined(_WIN32) && !defined(EFIX64) && !defined(EFI32)', '''#if defined(__vita__)
#include <psp2/kernel/processmgr.h>
#include <stdint.h>
#include <string.h>
#elif defined(_WIN32) && !defined(EFIX64) && !defined(EFI32)''')
# Only the second occurrence remains unchanged after the platform-header patch.
change(p,'#if defined(_WIN32) && !defined(EFIX64) && !defined(EFI32)', '''#if defined(__vita__)
unsigned long mbedtls_timing_get_timer(struct mbedtls_timing_hr_time *val, int reset)
{
    uint64_t now = sceKernelGetProcessTimeWide(), start = 0;
    if (reset) {
        memcpy(val, &now, sizeof now);
        return 0;
    }
    memcpy(&start, val, sizeof start);
    uint64_t ms = now >= start ? (now - start) / 1000u : 0;
    return ms > 0xffffffffu ? 0xfffffffful : (unsigned long) ms;
}
#elif defined(_WIN32) && !defined(EFIX64) && !defined(EFI32)''')

# Numeric-only instrumentation: never emit exception text, SDP, tokens or IP addresses.
p=rtc/'src/impl/init.cpp'
change(p,'namespace rtc::impl {','extern "C" void vf_rtc_diag(int stage, int code);\nnamespace rtc::impl {')
for i, marker in enumerate(('ThreadPool::Instance().spawn(count);','SctpTransport::Init();','SctpTransport::SetSettings(mCurrentSctpSettings);','DtlsTransport::Init();','DtlsSrtpTransport::Init();','IceTransport::Init();')):
    change(p,marker,f'vf_rtc_diag({10+i*2},0);\n\t{marker}\n\tvf_rtc_diag({11+i*2},0);')
# Reject failed SRTP global initialization instead of silently continuing.
p=rtc/'src/impl/dtlssrtptransport.cpp'
change(p,'void DtlsSrtpTransport::Init() { srtp_init(); }','void DtlsSrtpTransport::Init() { if (srtp_init()!=srtp_err_status_ok) throw std::runtime_error("SRTP global init failed"); }')

# Vita newlib's pipe descriptors are not pollable and F_SETFL cannot make them nonblocking.
# Use the library's existing one-thread-per-agent backend; no pipe wakeup is needed.
p=rtc/'src/impl/icetransport.cpp'
change(p,'jconfig.concurrency_mode = JUICE_CONCURRENCY_MODE_POLL;', 'jconfig.concurrency_mode = JUICE_CONCURRENCY_MODE_THREAD;')
# On Vita, drain the verified nonblocking UDP socket independently of epoll readiness.
# Bound work per iteration to avoid starving teardown or the second peer.
p=rtc/'deps/libjuice/src/conn_thread.c'
change(p,'#include <assert.h>', '#include <assert.h>\n#include <psp2/kernel/threadmgr.h>\nextern void vf_rtc_diag(int stage,int code);')
change(p,'if (pfd->revents & POLLIN) {','if (!(pfd->revents & (POLLERR | POLLNVAL))) {')
change(p,'int ret;\n\t\twhile ((ret = conn_thread_recv(conn_impl->sock, buffer, BUFFER_SIZE, &src)) > 0) {','int ret = 0;\n\t\tint budget = 32;\n\t\twhile (budget-- > 0 && (ret = conn_thread_recv(conn_impl->sock, buffer, BUFFER_SIZE, &src)) > 0) {')
change(p,'int ret = poll(pfd, 1, (int)timediff);','pfd[0].revents = 0;\n\t\tsceKernelDelayThread(5000);\n\t\tint ret = 0;')
# With a 5ms periodic wakeup, no loopback interrupt datagrams are required.
s=p.read_text()
a=s.index('\tJLOG_VERBOSE("Interrupting connection thread");',s.index('int conn_thread_interrupt('))
b=s.index('\n}',a)
s=s[:a]+'\treturn 0;'+s[b:]
p.write_text(s)
# Bounded receive/send diagnostics with no endpoint or payload logging.
change(p,'JLOG_ERROR("recvfrom failed, errno=%d", sockerrno);','vf_rtc_diag(301,sockerrno);\n\t\tJLOG_ERROR("recvfrom failed, errno=%d", sockerrno);')
change(p,'JLOG_ERROR("UDP socket creation failed");','vf_rtc_diag(302,sockerrno);\n\t\tJLOG_ERROR("UDP socket creation failed");')
change(p,'JLOG_DEBUG("Starting connection thread");','vf_rtc_diag(303,0);\n\tJLOG_DEBUG("Starting connection thread");')
# Native socket buffer limits: avoid requesting 1MiB for each audio UDP socket.
p=rtc/'deps/libjuice/src/udp.c'
change(p,'const sockopt_t buffer_size = 1 * 1024 * 1024;', 'const sockopt_t buffer_size = 64 * 1024;')

# A call must release every transport token before a new call is allowed.
# Keep only the global initialization token for the application lifetime.
p=rtc/'src/impl/init.hpp'
change(p,'void preload();','void preload();\n\tlong vitaTokenReferences();')
p=rtc/'src/impl/init.cpp'
change(p,'std::shared_future<void> Init::cleanup() {','long Init::vitaTokenReferences() {\n\tstd::lock_guard lock(mMutex);\n\treturn mGlobal ? mWeak.use_count() : 0;\n}\n\nstd::shared_future<void> Init::cleanup() {')
