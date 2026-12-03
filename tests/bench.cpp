#include "../Source/Preamp73.h"
#include <chrono>
#include <cstdio>
#include <cmath>
int main(){ s73::Preamp73 a,b; a.prepare(192000); b.prepare(192000);
 s73::Params p; p.gainDb=20; p.hpf=2; p.lfFreq=2; p.lfDb=6; p.midFreq=4; p.midDb=5; p.hfDb=4; a.setParams(p,true); b.setParams(p,true);
 const int N=192000*10; double acc=0; auto t0=std::chrono::steady_clock::now();
 for(int n=0;n<N;++n){ double x=0.5*std::sin(n*0.01); acc+=a.process(x)+b.process(x);} 
 double s=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();
 printf("10 s of stereo audio @48k (4x OS) in %.3f s -> %.2f%% of one core (acc %g, finite %d)\n", s, 100*s/10, acc, std::isfinite(acc)); }
