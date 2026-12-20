#include "../backends/shared/companion3d.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <chrono>
using namespace companion3d;
static void check(bool ok,const char* why){if(!ok){std::fprintf(stderr,"%s\n",why);std::exit(1);}}
static double signature(const Mesh& m){double sum=0;for(const auto& f:m.faces)sum+=f.x1*f.x1+f.y2*f.y2+f.r*.1+f.depth*.2;return sum;}
int main(){
 Mesh m; State s; size_t peak=0;
 auto start=std::chrono::steady_clock::now();
 for(int c=0;c<3;++c)for(int skin=0;skin<6;++skin)for(int q=0;q<2;++q){
  s.character=c;s.material=skin;s.quality=q;
  for(int pose=0;pose<6;++pose){
   s.time=pose*.73f;s.rotation=pose*.9f;s.listening=pose==1;s.thinking=pose==2;s.speaking=pose==3;s.resting=pose==4;s.mood=pose==5?1:0;s.mouth=s.speaking?.7f:0;
   m.build(s);check(m.faces.size()>100&&m.faces.size()<30000,"mesh budget");
   peak=std::max(peak,m.faces.size());
   float last=-100;
   for(const auto& f:m.faces){
    for(float v:{f.x1,f.y1,f.x2,f.y2,f.x3,f.y3,f.depth,f.r,f.g,f.b,f.z1,f.z2,f.z3,f.r2,f.g2,f.b2,f.r3,f.g3,f.b3})check(std::isfinite(v),"finite vertex");
    check(f.depth>=last,"depth sort");last=f.depth;
    check(f.r>=0&&f.r<=1&&f.g>=0&&f.g<=1&&f.b>=0&&f.b<=1,"color bounds");
   }
  }
 }
 s={};m.build(s);double a=signature(m);s.time=1.5f;m.build(s);check(std::abs(a-signature(m))>.001,"animation");
 s.reduced=true;m.build(s);a=signature(m);s.time=5;m.build(s);check(a==signature(m),"reduced motion");
 s.rotation=1.2f;m.build(s);check(std::abs(a-signature(m))>.001,"rotation");
 Raster raster; s={}; s.rotation=.4f; m.build(s); raster.draw(m,360);
 check(raster.pixels.size()==360u*360u*4u,"RGBA raster size");
 auto first=raster.pixels; std::reverse(m.faces.begin(),m.faces.end()); raster.draw(m,360);
 size_t different=0; for(size_t i=0;i<first.size();++i) if(std::abs(int(first[i])-int(raster.pixels[i]))>4) ++different;
 check(different<first.size()/100,"depth buffer must be independent of triangle order");
 // Two overlapping triangles: nearer teal must occlude dark interior even when drawn first.
 Mesh overlap; overlap.faces={{-.5f,-.5f,.5f,-.5f,0,.5f,1,0,.7f,.6f,1,1,1,0,.7f,.6f,0,.7f,.6f,0},{-.5f,-.5f,.5f,-.5f,0,.5f,0,0,0,0,0,0,0,0,0,0,0,0,0,0}};
 raster.draw(overlap,360);size_t center=(191*360+180)*4;check(raster.pixels[center+1]>150,"near outer wall occludes black cavity");
 std::printf("216 poses, peak %zu triangles, elapsed %.1f ms\n",peak,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
}
