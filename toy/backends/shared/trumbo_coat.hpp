#pragma once
// Trumbo's coat for a graphics chip: how each fur looks, its colours, and the
// hand that strokes it. The page's trumbo-fur.js and fur.js do the same for the
// browser; web/test/trumbo-fur.test.mjs checks that the coats are equal.
#include <optional>
#include "trumbo_rig.hpp"
namespace companion3d {
struct Coat{float length,density,thickness,taper,clump,curl,lean;int layers;float shine,glow,soft;};
// Null for smooth skin, which has no coat.
inline const Coat* coatOf(int material){
 static const Coat plush{.055f,66,.7f,.45f,.1f,.25f,.45f,22,.03f,.3f,.85f};
 static const Coat longFur{.17f,70,.62f,.7f,.6f,0,.9f,44,.2f,.35f,0};
 static const Coat velvet{.022f,130,.7f,.4f,.1f,0,.8f,10,.15f,.6f,.8f};
 static const Coat shortFur{.06f,60,.62f,.65f,.5f,0,1.1f,22,.12f,.35f,.6f};
 switch(validMaterial(material)){case 0:return &plush;case 1:return &longFur;case 4:return &velvet;case 6:return &shortFur;}
 return nullptr;
}
// Roots and tips by a vertex's colour number.
struct CoatColours{std::array<Color,12> root,tip;};
inline CoatColours coatColours(const std::array<Color,10>& ten,int material){
 CoatColours c;auto shade=[](Color v,float k){return Color{v.r*k,v.g*k,v.b*k};};
 std::copy(ten.begin(),ten.end(),c.root.begin());
 c.root[10]={.1f,.07f,.06f};c.root[11]=shade(ten[0],.4f); // inside the trunk, folds of the mouth
 c.tip=c.root;
 for(int i:{0,1,9}){auto up=[](float v){return std::min(1.f,v*1.15f)*.84f+.16f;};c.tip[i]={up(ten[i].r),up(ten[i].g),up(ten[i].b)};}
 if(material==1){ // the fur lab's teal
  const Color root{.196f,.584f,.631f},tip{.498f,.792f,.761f},belly{.902f,.835f,.659f};
  c.root[0]=root;c.root[1]=c.tip[1]=belly;c.root[8]=shade(root,.62f);c.root[9]=shade(root,.8f);c.root[11]=shade(root,.4f);
  c.tip[0]=tip;c.tip[9]=shade(tip,.8f);
 }
 return c;
}
// Where the camera of the graphics chip stands: as the processor draws him.
struct CoatView{float rotation=0;static constexpr float tilt=.19f,centre=.19f,zoom=.3185f,floor=-.95f;};
struct CoatHit{V at;int bone;};
class CoatHand {
public:
 // A vertex's combed direction (xyz) and how far it is pressed down.
 std::vector<float> comb;
 bool changed=false; // comb has to be sent to the chip again
 // The skin under a point of the picture (0..1 from the top left).
 std::optional<CoatHit> pick(const TrumboRig& rig,float x,float y,CoatView view){
  pose(rig);
  const float px=(x-.5f)/view.zoom,py=(.5f-y)/view.zoom,ca=std::cos(view.rotation),sa=std::sin(view.rotation),ct=std::cos(view.tilt),st=std::sin(view.tilt);
  seen.resize(skin.size());
  for(size_t i=0;i<skin.size();++i){const V p=skin[i];const float Y=p.y-view.centre,z=p.z*ca-p.x*sa;seen[i]={p.x*ca+p.z*sa-px,Y*ct-z*st-py,z*ct+Y*st};}
  std::optional<CoatHit> hit;float best=-9;
  for(size_t t=0;t<rig.solid.size();t+=3){
   const int i=rig.solid[t],j=rig.solid[t+1],k=rig.solid[t+2];const V &a=seen[i],&b=seen[j],&c=seen[k];
   const float u=b.x*c.y-b.y*c.x,v=c.x*a.y-c.y*a.x,w=a.x*b.y-a.y*b.x,sum=u+v+w;
   if(u<0||v<0||w<0||sum<1e-9f)continue;
   const float z=(a.z*u+b.z*v+c.z*w)/sum;
   if(z>best){best=z;hit=CoatHit{(skin[i]*u+skin[j]*v+skin[k]*w)*(1/sum),rig.tag[i*4]};}
  }
  return hit;
 }
 // Moves over the coat: hair lies along the way and is pressed down. False
 // when the hand has hardly moved yet.
 bool stroke(const TrumboRig& rig,V from,V to){
  const V way=to-from;const float n=std::sqrt(dot(way,way));
  if(n<.012f)return false;
  const V along=way*(1/n);constexpr float radius=.24f;
  pose(rig);comb.resize(skin.size()*4);
  for(size_t i=0;i<skin.size();++i){
   if(!rig.tag[i*4+2])continue;
   const V e=skin[i]-to;const float d=dot(e,e)/(radius*radius);
   if(d>=1)continue;
   const float w=(1-d)*(1-d),a[]={along.x,along.y,along.z};
   for(int c=0;c<3;++c)comb[i*4+c]+=(a[c]-comb[i*4+c])*w*.5f;
   comb[i*4+3]=std::max(comb[i*4+3],w);
  }
  changed=ruffled=true;
  return true;
 }
 // Pressed hair rises within a second; the direction of a stroke stays longer.
 void relax(float dt){
  if(!ruffled)return;
  const float a=std::exp(-dt/7),b=std::exp(-dt/.7f);float most=0;
  for(size_t i=0;i<comb.size();++i){comb[i]*=i%4==3?b:a;most=std::max(most,std::abs(comb[i]));}
  if(most<.01f){std::fill(comb.begin(),comb.end(),0.f);ruffled=false;}
  changed=true;
 }
private:
 bool ruffled=false;
 std::vector<V> skin,seen;
 void pose(const TrumboRig& rig){skin.resize(rig.tag.size()/4);for(size_t i=0;i<skin.size();++i)skin[i]=rig.skin(int(i));}
};
}
