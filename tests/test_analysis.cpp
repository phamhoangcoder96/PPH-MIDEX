#include "Analysis.h"
#include <cmath>
#include <cstdio>
using namespace hp;
int main(){
  const int sr=22050; const double bpm=120; // 1 beat = 0.5 s
  // Giai điệu A minor: A4 C5 E5 D5 C5 B4 A4 (mỗi nốt 1 beat, nghỉ nhỏ giữa các nốt)
  int mel[]={69,72,76,74,72,71,69}; 
  std::vector<float> x;
  double ph=0;
  for(int n:mel){
    double f=440*std::pow(2,(n-69)/12.0);
    int len=(int)(0.45*sr), gap=(int)(0.05*sr);
    for(int i=0;i<len;i++){ double env=std::min(1.0,i/200.0)*std::min(1.0,(len-i)/400.0);
      ph+=2*M_PI*f/sr; x.push_back((float)(env*0.6*(std::sin(ph)+0.3*std::sin(2*ph)))); }
    for(int i=0;i<gap;i++) x.push_back(0.f);
  }
  for(int i=0;i<sr/2;i++) x.push_back(0.f);
  std::atomic<bool> cancel{false};
  auto t=analyzeYin(x,sr,cancel,nullptr);
  Settings s; s.noiseGateDb=-45; 
  auto raw=segmentNotes(t,s);
  Key k=detectKey(raw);
  auto notes=postProcessNotes(raw,s,bpm,k);
  printf("frames=%zu raw=%zu notes=%zu key=%s\n",t.count(),raw.size(),notes.size(),keyName(k).c_str());
  for(auto&n:notes) printf("  %s  start=%.2f len=%.2f vel=%d\n",noteName(n.pitch).c_str(),n.start,n.length,n.velocity);
  s.genChords=true; auto cr=generateChords(notes,k,4,0,true,true);
  printf("chords:"); for(auto&c:cr.segs) printf(" %s",c.name.c_str()); printf("\n");
  auto h=parseFileName("Am - 138 STAY - BELINH"); printf("hints bpm=%.0f key=%d minor=%d\n",h.bpm,h.tonic,h.minor);
}
