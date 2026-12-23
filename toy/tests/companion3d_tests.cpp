#include "../backends/shared/trumbo_coat.hpp"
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
 for(int c=0;c<3;++c)for(int skin:materialIds)for(int q=0;q<2;++q){
  s.character=c;s.material=skin;s.quality=q;
  for(int pose=0;pose<6;++pose){
   s.time=pose*.73f;s.rotation=pose*.9f;s.listening=pose==1;s.thinking=pose==2;s.speaking=pose==3;s.resting=pose==4;s.mood=pose==5?1:0;s.emotion=pose==5?1:0;s.mouth=s.speaking?.7f:0;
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
 // Compare actual raster output, not just mesh signatures.
 auto distance=[](const std::vector<uint8_t>& a,const std::vector<uint8_t>& b){
  size_t changed=0;for(size_t i=0;i<a.size();i+=4)if(std::abs(int(a[i])-int(b[i]))+std::abs(int(a[i+1])-int(b[i+1]))+std::abs(int(a[i+2])-int(b[i+2]))>24)++changed;return changed;
 };
 std::vector<std::vector<uint8_t>> materials;
 for(int skin:materialIds){s={};s.material=skin;s.reduced=true;m.build(s);raster.draw(m,360);materials.push_back(raster.pixels);}
 for(size_t i=0;i<materials.size();++i)for(size_t j=0;j<i;++j)check(distance(materials[i],materials[j])>600,"materials must visibly differ");
 std::vector<std::vector<uint8_t>> expressions;
 for(int pose=0;pose<11;++pose){
  s={};s.reduced=true;s.listening=pose==1;s.thinking=pose==2;s.speaking=pose==3;s.resting=pose==4;s.mouth=s.speaking?.7f:0;
  s.emotion=pose==5?1:pose==6?2:pose==7?4:pose==8?3:pose==9?5:pose==10?7:0;s.mood=pose>=5?1.f:0.f;
  m.build(s);raster.draw(m,360);expressions.push_back(raster.pixels);
 }
 for(size_t i=1;i<expressions.size();++i)check(distance(expressions[0],expressions[i])>400,"expression must differ from idle");
 s={};s.emotion=1;s.mood=1;s.time=.57f;m.build(s);raster.draw(m,360);auto hop=raster.pixels;
 s.time=1.4f;m.build(s);raster.draw(m,360);check(distance(hop,raster.pixels)>1000,"happy hop must move body");
 check(validMaterial(3)==6&&validMaterial(5)==6,"retired material migration");
 for(int n:materialIds)check(nextMaterial(n)!=3&&nextMaterial(n)!=5,"native picker excludes retired finishes");
 check(sleepyLid(0,false)>.4f&&sleepyLid(3,false)<.1f&&sleepyLid(5,false)>.4f,"sleepy lid cycle");
 check(sleepyLid(3,true)==sleepyLid(0,true),"reduced motion sleepy");
 check(jumpPose(.23f).squash>.1f&&jumpPose(.57f).height>.2f&&jumpPose(.91f).squash>.1f&&jumpPose(1.2f).height==0,"jump phases");
 s={};s.material=1;m.build(s);check(m.fibers.size()>1000&&m.fibers.size()<30000,"bounded attached fur");
 s.material=2;m.build(s);check(m.fibers.empty(),"no fur on smooth skin");
 s={};s.reduced=true;m.build(s);raster.draw(m,360);auto sitting=raster.pixels;
 for(int action=1;action<=3;++action){s.action=action;m.build(s);raster.draw(m,360);check(distance(sitting,raster.pixels)>1000,"distinct standing and gesture pose");}
 for(int action=5;action<=8;++action){s.action=action;m.build(s);raster.draw(m,360);check(distance(sitting,raster.pixels)>1000,"trumpet, dance and ear poses");}
 // Trumbo stays inside the picture in every motion and from every side.
 for(int pose=0;pose<20;++pose){
  s={};s.action=pose<9?pose:0;s.emotion=pose>=9&&pose<16?pose-8:0;s.mood=1;s.listening=pose==16;s.thinking=pose==17;s.speaking=pose==18;s.resting=pose==19;
  for(int k=0;k<12;++k){Mesh fresh;s.time=.4f+k*.51f;s.rotation=k*.53f;fresh.build(s);
   for(const auto& f:fresh.faces)check(std::abs(f.x1)<1.42f&&f.y1<1.5f&&f.y1>-1.2f,"motion stays in the picture");}
 }
 // The ears follow the state: high when surprised, low when sad, over the eyes in peekaboo.
 auto top=[](const Mesh& mesh){float y=-9;for(const auto& f:mesh.faces)if(std::abs(f.x1)>.62f)y=std::max(y,f.y1);return y;};
 auto width=[](const Mesh& mesh){float x=0;for(const auto& f:mesh.faces)if(f.y1>.2f)x=std::max(x,std::abs(f.x1));return x;};
 s={};s.reduced=true;s.rotation=0;s.mood=1;s.emotion=4;m.build(s);float high=top(m),wide=width(m);s.emotion=3;m.build(s);check(high>top(m)+.25f,"sad ears hang");
 s={};s.reduced=true;s.rotation=0;s.action=8;m.build(s);check(width(m)<wide-.3f,"peekaboo ears cover the face");
 // The character's bits and a touched ear move him; reduced motion holds still.
 s={};s.time=3;m.build(s);raster.draw(m,360);auto calmFrame=raster.pixels;
 for(int bit=1;bit<=8;++bit){s.bit=bit;s.bitPhase=bit==8?.15f:.3f;Mesh fresh;fresh.build(s);raster.draw(fresh,360);check(distance(calmFrame,raster.pixels)>300,"a bit is visible");}
 s.bit=0;for(int side:{-1,1}){s.touch=side;s.touchAge=.25f;Mesh fresh;fresh.build(s);raster.draw(fresh,360);check(distance(calmFrame,raster.pixels)>300,"a touched ear answers");}
 s={};s.reduced=true;m.build(s);double held=signature(m);s.bit=7;s.bitPhase=.4f;s.touch=1;m.build(s);check(held==signature(m),"no bits with reduced motion");
 // Moods fade into each other in play: the first frame moves a little, a second later he is there.
 auto spread=[](const Mesh& a,const Mesh& b){double most=0;auto low=[](const Mesh& mesh){float x=9,y=9,X=-9,Y=-9;for(const auto& f:mesh.faces){x=std::min(x,f.x1);X=std::max(X,f.x1);y=std::min(y,f.y1);Y=std::max(Y,f.y1);}return std::array<float,4>{x,X,y,Y};};auto p=low(a),q=low(b);for(int i=0;i<4;++i)most=std::max(most,double(std::abs(p[i]-q[i])));return most;};
 Mesh play,before,sad;s={};s.time=1;play.build(s);before.build(s);s.emotion=3;s.mood=1;s.time=1.02f;play.build(s);sad.build(s);
 check(spread(play,before)<.05&&spread(before,sad)>.05,"mood change starts softly");
 for(int k=0;k<60;++k){s.time+=.02f;play.build(s);}
 Mesh direct;direct.build(s);check(spread(play,direct)<.01,"mood change completes");
 // A loud voice opens the ears; the end of a phrase gets one nod.
 {Mesh ear,quiet;s={};s.listening=true;s.rotation=0;s.time=20;ear.build(s);quiet.build(s);s.hearing=.8f;
  for(int k=0;k<20;++k){s.time+=.03f;ear.build(s);}
  check(ear.hearingNow()>.7f&&ear.noddedAt()<0,"hears the voice, no nod while it goes on");
  State calm=s;calm.hearing=0;Mesh other;other.build(calm);check(spread(ear,other)>.02,"the voice moves the ears");
  s.hearing=0;for(int k=0;k<20;++k){s.time+=.03f;ear.build(s);}
  check(ear.noddedAt()>20,"a phrase that ends gets a nod");const float at=ear.noddedAt();
  for(int k=0;k<60;++k){s.time+=.03f;ear.build(s);}check(ear.noddedAt()==at,"one nod per phrase");}
 // A song moves him in time: two beats apart he leans the other way.
 {Mesh left,right;s={};s.speaking=true;s.rotation=0;s.time=20;s.beat=1;left.build(s);s.beat=3;right.build(s);check(spread(left,right)>.05,"sways with the song");
  Mesh held;s.reduced=true;held.build(s);double one=signature(held);s.beat=1;held.build(s);check(one==signature(held),"no sway with reduced motion");}
 { // Trumbo for a graphics chip: a sound mesh, the same poses, and a coat that shows his mood.
  TrumboRig rig;s={};s.reduced=true;s.rotation=0;rig.pose(s);
  const size_t count=rig.tag.size()/4;
  check(count>10000&&count<65536&&rig.pos.size()==count*4&&rig.nor.size()==count*4,"rig fits 16 bit indices");
  check(rig.solid.size()%3==0&&rig.coat.size()%3==0&&rig.coat.size()>rig.solid.size()/4&&rig.coat.size()<rig.solid.size(),"rig triangles");
  for(auto i:rig.solid)check(i<count,"rig index");
  for(auto i:rig.coat)check(rig.tag[i*4+2]>0,"coat only on furry skin");
  for(size_t i=0;i<count;++i)check(rig.tag[i*4]<TrumboRig::boneCount&&rig.tag[i*4+1]<12,"rig bone and colour");
  // The posed skin covers the same picture as the triangles the processor draws (ears aside: a renderer bends them).
  auto box=[&](const State& now){
   Mesh drawn;drawn.build(now);rig.pose(now);float a=-9,b=-9;
   for(const auto& f:drawn.faces)if(std::abs(f.x1)<.45f)a=std::max(a,f.y1);
   for(size_t i=0;i<count;++i){const int bone=rig.tag[i*4];if(bone==trumbo_rig::b_ear_r||bone==trumbo_rig::b_ear_l||bone==trumbo_rig::b_ear_pad_r||bone==trumbo_rig::b_ear_pad_l)continue;
    const auto& m=rig.bones[bone];const V v=(m.x*float(rig.pos[i*4])+m.y*float(rig.pos[i*4+1])+m.z*float(rig.pos[i*4+2]))*(1/16384.f)+m.at;
    check(std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&std::abs(v.x)<1.5f&&v.y>-1.2f&&v.y<1.6f,"rig stays in the picture");
    if(std::abs(v.x*.91f)<.45f)b=std::max(b,((v.y+.95f)*.91f-.95f)*.98f-v.z*.91f*.19f);}
   check(std::abs(a-b)<.03f,"rig stands like the drawn mesh");};
  for(int action:{0,1,2,3,5,8}){s={};s.reduced=true;s.rotation=0;s.action=action;box(s);}
  for(int emotion:{1,3,4,5}){s={};s.reduced=true;s.rotation=0;s.mood=1;s.emotion=emotion;box(s);}
  auto coat=[&](int emotion,bool reduced){TrumboRig one;State now;now.mood=1;now.emotion=emotion;now.reduced=reduced;now.time=3;one.pose(now);return one.posed();};
  check(coat(4,false).puff>.9f&&coat(4,false).tremble>.5f,"surprised fur stands up and shivers");
  check(coat(3,false).droop>1&&coat(3,false).puff<.01f,"sad fur hangs");
  check(coat(1,false).ripple>.5f,"happy fur ripples");
  check(coat(1,true).ripple==0&&coat(4,true).tremble==0,"still fur with reduced motion");
  auto fold=[&](int emotion){State now;now.mood=1;now.emotion=emotion;now.reduced=true;rig.pose(now);return rig.pos[(rig.foldStart+2*TrumboRig::foldSteps)*4+2];};
  check(fold(1)>fold(3)+500,"the mouth smiles and droops");
  s={};s.reduced=true;rig.pose(s);const float arm=rig.bones[trumbo_rig::b_arm_r].z.z;s.petted=1;rig.pose(s);check(std::abs(arm-rig.bones[trumbo_rig::b_arm_r].z.z)>.05f,"he answers a stroke");
 }
 { // A hand on his coat: it finds the belly and the ears, and combed hair relaxes again.
  TrumboRig rig;CoatHand hand;s={};s.reduced=true;s.rotation=0;rig.pose(s);
  const auto belly=hand.pick(rig,.5f,.68f,{0}),lower=hand.pick(rig,.5f,.74f,{0});
  check(belly&&belly->bone==trumbo_rig::b_belly&&lower&&lower->at.y<belly->at.y,"finds the belly");
  check(!hand.pick(rig,.03f,.03f,{0}),"nothing beside him");
  int right=0,left=0;for(float y=.1f;y<.7f;y+=.03f)for(float x=.05f;x<.95f;x+=.03f)if(const auto hit=hand.pick(rig,x,y,{0})){const int ear=TrumboRig::earOf(hit->bone);if(ear)check(ear==(x>.5f?1:-1),"each ear on its side");right+=ear>0;left+=ear<0;}
  check(right>10&&left>10,"finds both ears");
  check(!hand.stroke(rig,belly->at,belly->at)&&hand.stroke(rig,belly->at,lower->at)&&hand.changed,"strokes");
  auto most=[&]{float m=0;for(float v:hand.comb)m=std::max(m,std::abs(v));return m;};
  check(most()>.4f,"combed");for(int i=0;i<1200;++i)hand.relax(.05f);check(most()==0,"relaxed");
  check(!coatOf(2)&&coatOf(1)->layers>coatOf(6)->layers,"coats");
 }
 std::printf("180 poses, peak %zu triangles, elapsed %.1f ms\n",peak,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
}
