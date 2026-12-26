// The device's compiler: the converter's C to objects, without clang where direct.cpp can (LLVM's own C interface).
// A finished file leaves <name>.done, so a build that was stopped goes on; PROGRESS=1 prints "@ done of all" in bytes.
// pool <out dir> <threads> <rules> <cpus or -> <order: size|name> <file.bc>...
// rules: one per line "prefix level vectorize passes"; first match wins. Compiles in one process, one thread per worker.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <thread>
#include <mutex>
#include <atomic>
#include <sched.h>
#include <cerrno>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <spawn.h>
#include <unistd.h>
extern char **environ;
extern "C" {
typedef struct X *P;
int LLVMCreateMemoryBufferWithContentsOfFile(const char*,P*,char**); P LLVMContextCreate(); int LLVMParseBitcodeInContext2(P,P,P*); void LLVMDisposeMemoryBuffer(P);
void LLVMInitializeAArch64TargetInfo(); void LLVMInitializeAArch64Target(); void LLVMInitializeAArch64TargetMC(); void LLVMInitializeAArch64AsmPrinter();
int LLVMGetTargetFromTriple(const char*,P*,char**); P LLVMCreateTargetMachine(P,const char*,const char*,const char*,int,int,int); void LLVMDisposeTargetMachine(P); const char*LLVMGetTarget(P);
P LLVMCreatePassBuilderOptions(); void LLVMDisposePassBuilderOptions(P); void LLVMPassBuilderOptionsSetSLPVectorization(P,int); void LLVMPassBuilderOptionsSetLoopVectorization(P,int);
P LLVMRunPasses(P,const char*,P,P); char*LLVMGetErrorMessage(P); int LLVMTargetMachineEmitToMemoryBuffer(P,P,int,char**,P*); size_t LLVMGetBufferSize(P); const char*LLVMGetBufferStart(P); void LLVMParseCommandLineOptions(int,const char*const*,const char*);
void LLVMShutdown(void); void LLVMSetTargetMachineFastISel(P,int); void LLVMDisposeModule(P); int LLVMVerifyModule(P,int,char**); void LLVMContextDispose(P);
}
#include "direct.h"
using std::string;
struct Rule{string pre,passes;int level,vec;}; struct Job{string f,b;long size;const Rule*r;};
static double now(int k){timespec t;clock_gettime(k,&t);return t.tv_sec+t.tv_nsec/1e9;}
static bool put(const string&f,const char*d,size_t n){FILE*h=fopen(f.c_str(),"wb"); bool ok=h&&fwrite(d,1,n,h)==n; if(h&&fclose(h))ok=false; if(!ok)printf("cannot write %s: %s\n",f.c_str(),strerror(errno)); return ok;}
int main(int c,char**v){
  std::vector<const char*> op{"pool"}; if(char*e=getenv("LLVM_ARGS"))for(char*p=strtok(e," ");p;p=strtok(0," "))op.push_back(p);
  setvbuf(stdout,0,_IOLBF,0);
  LLVMParseCommandLineOptions(op.size(),op.data(),"");
  LLVMInitializeAArch64TargetInfo();LLVMInitializeAArch64Target();LLVMInitializeAArch64TargetMC();LLVMInitializeAArch64AsmPrinter();
  string out=v[1]; int n=atoi(v[2]); std::vector<Rule> R; {FILE*h=fopen(v[3],"r");char p[64],q[2000];int l,k;while(h&&fscanf(h,"%63s %d %d %1999s",p,&l,&k,q)==4)R.push_back({p,q,l,k});if(h)fclose(h);}
  std::vector<int> cpu; if(strcmp(v[4],"-"))for(char*p=strtok(v[4],",");p;p=strtok(0,","))cpu.push_back(atoi(p));
  std::vector<Job> J; for(int i=6;i<c;i++){struct stat s; string f=v[i],b=f.substr(f.rfind('/')+1);if(f.back()=='c'&&f[f.size()-2]=='.'){string d=f.substr(0,f.rfind('/'));b=d.substr(d.rfind('/')+1)+'_'+b.substr(0,b.size()-2);}else b=b.substr(0,b.size()-3); if(stat(v[i],&s))return 1; const Rule*r=0;for(auto&q:R)if(q.pre=="*"||!b.compare(0,q.pre.size(),q.pre)){r=&q;break;} if(!r){printf("no rule for %s\n",b.c_str());return 1;} J.push_back({f,b,(long)s.st_size,r});}
  const bool keep=out!="-"; long all=0,did=0; for(auto&j:J)all+=j.size;   // finished before a stop: not again
  if(keep)J.erase(std::remove_if(J.begin(),J.end(),[&](const Job&j){struct stat s; if(stat((out+"/"+j.b+".done").c_str(),&s))return false; did+=j.size; return true;}),J.end());
  if(!strcmp(v[5],"size"))std::stable_sort(J.begin(),J.end(),[](auto&a,auto&b){return a.size>b.size;});
  std::atomic<size_t> next{0}; std::atomic<int> bad{0}; std::mutex mu; struct Sum{double c=0,r=0,o=0,g=0;size_t kb=0;int n=0;}; std::map<string,Sum> S; DirectStats DS; double t0=now(CLOCK_MONOTONIC); std::vector<double> end(n);
  auto work=[&](int w){
    if(!cpu.empty()){cpu_set_t q;CPU_ZERO(&q);CPU_SET(cpu[w%cpu.size()],&q);if(sched_setaffinity(0,sizeof q,&q))printf("worker %d not pinned: %d\n",w,errno);}
    for(size_t i;!bad&&(i=next++)<J.size();){ Job j=J[i]; string left; bool ok=false; const bool lean=getenv("LEAN")&&j.b.compare(0,5,"main_")==0&&(j.b.find("_rest_")!=string::npos||j.b.find("_ent_")!=string::npos||j.b.find("_tpl_")!=string::npos); const char*pre=getenv("DIRECT"); const bool mine=pre&&(j.b.find("_rest_")!=string::npos||j.b.find("_ent_")!=string::npos||j.b.find("_tpl_")!=string::npos||(getenv("HOT")&&j.b.find("_hot_")!=string::npos));
     for(int part=mine?0:1;part<2;part++){ if(part&&mine){ if(left.empty()){ok=true;break;} j.f=out+"/"+j.b+"_l.c"; j.b+="_l"; if(!put(j.f,left.data(),left.size())){bad++;break;} }
      string src=j.f; double front=0; const bool isc=part&&src.back()=='c'&&src[src.size()-2]=='.'; if(!part)src=pre;
      if(isc){ src=out+"/"+j.b+".bc"; string dir="-I"+J[i].f.substr(0,J[i].f.rfind('/')),flags=string("@")+getenv("CFLAGS_FILE"); const char*av[]={"clang",flags.c_str(),dir.c_str(),"-c",j.f.c_str(),"-o",src.c_str(),0};
        pid_t id; int st=1; rusage ru{}; if(posix_spawn(&id,getenv("CLANG"),0,0,(char**)av,environ)||wait4(id,&st,0,&ru)<0||st){printf("clang failed on %s: %d\n",j.b.c_str(),st);bad++;break;}
        front=ru.ru_utime.tv_sec+ru.ru_stime.tv_sec+(ru.ru_utime.tv_usec+ru.ru_stime.tv_usec)/1e6; }
      P b,cx=LLVMContextCreate(),m,t,o; char*e=0; double a=now(CLOCK_THREAD_CPUTIME_ID),q,z,g;
      if(LLVMCreateMemoryBufferWithContentsOfFile(src.c_str(),&b,&e)||LLVMParseBitcodeInContext2(cx,b,&m)){printf("cannot read %s\n",j.b.c_str());bad++;break;}
      LLVMDisposeMemoryBuffer(b); if(isc)unlink(src.c_str());
      if(!part){ string text,why; {FILE*h=fopen(j.f.c_str(),"rb");fseek(h,0,SEEK_END);text.resize(ftell(h));rewind(h);fread(&text[0],1,text.size(),h);fclose(h);} DirectStats d; left=direct(cx,m,text,d,&why,lean);
        std::lock_guard<std::mutex> l(mu); DS.done+=d.done,DS.left+=d.left,DS.bytes+=d.bytes,DS.left_bytes+=d.left_bytes; if(getenv("WHY"))printf("%s: %d done, %d left (%zu of %zu KB): %s\n",j.b.c_str(),d.done,d.left,d.left_bytes>>10,(d.bytes+d.left_bytes)>>10,why.c_str()); }
      if(char*er=0;getenv("VERIFY")&&LLVMVerifyModule(m,2,&er)){printf("%s: bad IR: %.300s\n",j.b.c_str(),er);bad++;break;} LLVMGetTargetFromTriple(LLVMGetTarget(m),&t,&e);
      P tm=LLVMCreateTargetMachine(t,LLVMGetTarget(m),"generic","+neon,+fp-armv8,+outline-atomics,+fix-cortex-a53-835769",j.r->level,2,0); if(lean&&getenv("FAST"))LLVMSetTargetMachineFastISel(tm,1); q=now(CLOCK_THREAD_CPUTIME_ID);
      P po=LLVMCreatePassBuilderOptions();LLVMPassBuilderOptionsSetSLPVectorization(po,j.r->vec);LLVMPassBuilderOptionsSetLoopVectorization(po,j.r->vec);
      if(P er=LLVMRunPasses(m,(part?j.r->passes:(j.r->passes.compare(0,14,"always-inline,")?"globaldce,"+j.r->passes:"always-inline,globaldce,"+j.r->passes.substr(14))).c_str(),tm,po)){printf("%s: %s\n",j.b.c_str(),LLVMGetErrorMessage(er));bad++;break;}
      z=now(CLOCK_THREAD_CPUTIME_ID); if(LLVMTargetMachineEmitToMemoryBuffer(tm,m,1,&e,&o)){printf("%s: %s\n",j.b.c_str(),e);bad++;break;} g=now(CLOCK_THREAD_CPUTIME_ID);
      if(keep&&!put(out+"/"+j.b+".o",LLVMGetBufferStart(o),LLVMGetBufferSize(o))){bad++;break;}
      {std::lock_guard<std::mutex> l(mu);Sum&s=S[part?mine?"left to clang":j.b.substr(0,j.b.rfind('_')):j.b.substr(0,j.b.rfind('_'))+" *"];s.c+=front;s.r+=q-a;s.o+=z-q;s.g+=g-z;s.kb+=LLVMGetBufferSize(o)>>10;s.n++;}
      LLVMDisposeMemoryBuffer(o);LLVMDisposePassBuilderOptions(po);LLVMDisposeTargetMachine(tm);LLVMDisposeModule(m);LLVMContextDispose(cx); ok=part==1; }
     if(ok&&keep&&!put(out+"/"+J[i].b+".done","",0)){bad++;break;}
     if(ok&&getenv("PROGRESS")){std::lock_guard<std::mutex> l(mu); did+=J[i].size; printf("@ %ld of %ld\n",did,all);} }
    end[w]=now(CLOCK_MONOTONIC)-t0; };
  std::vector<std::thread> T; for(int w=0;w<n;w++)T.emplace_back(work,w); for(auto&t:T)t.join();
  double cpuT=0;size_t kb=0; for(auto&[k,s]:S){printf("  %-14s %3d files  C %5.1f  read %5.1f  optimize %6.1f  codegen %6.1f core s  %6zu KB\n",k.c_str(),s.n,s.c,s.r,s.o,s.g,s.kb);cpuT+=s.c+s.r+s.o+s.g;kb+=s.kb;}
  if(DS.done)printf("direct: %d functions, %d left to clang, %.1f%% of the text direct\n",DS.done,DS.left,100.0*DS.bytes/(DS.bytes+DS.left_bytes));
  if(getenv("TIMES"))LLVMShutdown();
  rusage u; getrusage(RUSAGE_SELF,&u); printf("waits %ld, pushed aside %ld, system %.0f s; ",u.ru_nvcsw,u.ru_nivcsw,u.ru_stime.tv_sec+u.ru_stime.tv_usec/1e6);
  printf("TOTAL %.1f s wall, %.0f core s, %zu MB, %d workers, first idle at %.1f s, %d failed\n",now(CLOCK_MONOTONIC)-t0,cpuT,kb>>10,n,*std::min_element(end.begin(),end.end()),(int)bad); return bad!=0;
}
