// Test the same C++ runtime primitives required by libdatachannel.
// Numeric diagnostics only; never print exception strings or credentials.
#include <mutex>
#include <bits/gthr.h>
#include <future>
#include <thread>
#include <system_error>
#include <atomic>
extern "C" void vf_rtc_diag(int stage,int code);
extern "C" int vf_rtc_runtime_selftest(void) {
 int stage=200;
 try {
  vf_rtc_diag(199,__gthread_active_p());
  if(!__gthread_active_p())return -5;
  vf_rtc_diag(stage,0);
  std::mutex mutex;
  {std::lock_guard<std::mutex> guard(mutex);}
  stage=201;vf_rtc_diag(stage,0);
  std::once_flag once;int calls=0;
  std::call_once(once,[&]{++calls;});
  std::call_once(once,[&]{++calls;});
  if(calls!=1)return -6;
  vf_rtc_diag(204,0);
  std::promise<int> promise;
  auto future=promise.get_future();
  promise.set_value(42);
  if(future.get()!=42){vf_rtc_diag(stage,-1);return -1;}
  stage=202;vf_rtc_diag(stage,0);
  std::atomic<int> value{0};
  std::thread worker([&value] {value.store(42,std::memory_order_release);});
  worker.join();
  if(value.load(std::memory_order_acquire)!=42){vf_rtc_diag(stage,-1);return -1;}
  vf_rtc_diag(203,0);
  return 0;
 }catch(const std::system_error &e){vf_rtc_diag(stage,e.code().value());return -2;}
 catch(const std::exception &){vf_rtc_diag(stage,-3);return -3;}
 catch(...){vf_rtc_diag(stage,-4);return -4;}
}
