// Bubo: independent procedural geometry for the shared WebGL2 shell renderer.
((root)=>{
const TAU=2*Math.PI, clamp=(x,a,b)=>Math.max(a,Math.min(b,x));
const colors=[[.33,.18,.48],[.39,.23,.55],[.92,.84,.67],[.16,.055,.24],[.90,.40,.50],[.98,.95,.86],[.44,.22,.68],[.025,.012,.045],[.23,.08,.33],[.17,.065,.27],[.12,.025,.13],[.62,.31,.83]];
const tips=colors.map((c,i)=>i===0||i===1||i===9?c.map((v,j)=>Math.min(1,v*1.22+[.12,.085,.13][j])):c);
const EYE=[0,.32,.375],BALL=[.284,.266,.190],IRIS=[14,192],LID=[14,48],BROW=[18,12],MOUTH=[6,28],TONGUE=[5,18],LIP=[64,8];
// The front of the body at x, y: the egg of geometry().
function skinZ(x,y){const c=clamp((y-.04)/.79,-1,1),s=1-.12*c;return .43*s*Math.sqrt(Math.max(0,1-c*c-(x/(.57*s))**2));}
function geometry(){
 const p=[],n=[],tag=[],solid=[],coat=[];
 function surface(b,c,f,fn,rows=20,cols=40,reverse=false){
  const start=p.length/4;
  for(let i=0;i<=rows;i++)for(let j=0;j<=cols;j++){
   const [v,nm]=fn(i/rows,j/cols);
   p.push(...v.map(x=>Math.round(x*16384)),0);n.push(...nm.map(x=>Math.round(x*127)),110);tag.push(b,typeof c==='function'?c(i/rows,j/cols):c,Math.round((typeof f==='function'?f(v):f)*255),100);
  }
  for(let i=0;i<rows;i++)for(let j=0;j<cols;j++){
   const a=start+i*(cols+1)+j,d=a+cols+1;
   const tri=reverse?[a,a+1,d,a+1,d+1,d]:[a,d,a+1,a+1,d,d+1];solid.push(...tri);if(f)coat.push(...tri);
  }
 }
 function egg(b,c,f,x,y,z,rx,ry,rz,pear=0){
  surface(b,c,f,(u,v)=>{
   const t=u*Math.PI,q=v*TAU,st=Math.sin(t),ct=Math.cos(t),s=1-pear*ct;
   const a=[st*Math.cos(q),ct,st*Math.sin(q)];
   const normal=[a[0]/rx,a[1]/ry,a[2]/rz],l=Math.hypot(...normal)||1;
   return [[x+a[0]*rx*s,y+a[1]*ry,z+a[2]*rz*s],normal.map(k=>k/l)];
  },24,48,true);
 }
 // Local origins for limbs; body, eye and horns are one upper-body assembly.
 egg(0,0,v=>v[2]<.16?1:Math.max(.065,Math.min(1,.10+(Math.hypot(v[0]/.37,(v[1]-.31)/.34)-.86)*2.6,.07+(Math.hypot(v[0]/.30,(v[1]+.10)/.21)-.78)*1.6)),0,.04,0,.57,.79,.43,.12);
 // Arms: a soft sleeve and a round paw with shorter hair.
 for(const b of [1,2]){egg(b,0,.78,0,-.16,0,.155,.31,.175);egg(b,1,.42,0,-.40,.02,.135,.13,.145);}
 egg(3,1,.30,0,0,.055,.17,.115,.18);
 egg(4,1,.30,0,0,.055,.17,.115,.18);
 egg(0,1,.10,0,.32,.345,.323,.300,.105);
 egg(5,5,0,0,0,0,...BALL);
 // From here to the end of the mouth the skin changes with every picture:
 // features() places it (the eye, its lids, the brow, the mouth).
 const flat=()=>[[0,0,0],[0,0,1]],start=p.length/4;
 // Iris with deterministic radial pigment and a dark limbal ring.
 surface(5,u=>u,0,flat,IRIS[0],IRIS[1]);
 for(let i=0;i<=IRIS[0];i++)for(let j=0;j<=IRIS[1];j++){const u=i/IRIS[0],v=j/IRIS[1];tag[(start+i*(IRIS[1]+1)+j)*4+1]=u>.94?8:u<.72?6:Math.sin(v*TAU*47+u*9)+.55*Math.sin(v*TAU*83-u*17)>.25?11:6;}
 for(const [c,rows,cols] of [[7,5,40],[5,4,18],[5,3,14]])surface(5,c,0,flat,rows,cols);
 // Two eyelids over the ball; the row at the opening is a dark lash line.
 const lidStart=p.length/4;
 for(const side of [1,-1])surface(5,u=>u===0?8:1,.10,flat,LID[0],LID[1],side>0);
 const lidCount=p.length/4-lidStart,browStart=p.length/4;
 surface(0,9,.30,flat,BROW[0],BROW[1],true);
 const mouthStart=p.length/4;
 surface(0,10,0,flat,MOUTH[0],MOUTH[1]);surface(0,4,0,flat,TONGUE[0],TONGUE[1]);surface(0,3,0,flat,LIP[0],LIP[1],true);
 const mouthCount=p.length/4-mouthStart;
 // Smooth tapered curved horns, no fur.
 for(const side of [-1,1])surface(0,2,0,(u,v)=>{
  const q=v*TAU,r=.116*(1-u)*Math.sqrt(Math.min(1,(1-u)*12))+.021*Math.sin(Math.PI*u);
  const x=side*(.35+.16*Math.sin(u*Math.PI*.77)),y=.59+.32*u,z=-.025;
  return [[x+r*Math.cos(q),y,z+r*Math.sin(q)],[Math.cos(q),.17,Math.sin(q)].map(k=>k/Math.sqrt(1.0289))];
 },20,24);
 const m={name:"Bubo",start,living:mouthStart+mouthCount-start,lidStart,lidCount,browStart,mouthStart,mouthCount,bones:6,earBones:[-1,-1,-1,-1],centre:.06,floor:-.85,pos:Int16Array.from(p),nor:Int8Array.from(n),tag:Uint8Array.from(tag),solid:Uint16Array.from(solid),coat:Uint16Array.from(coat),palette:()=>colors.flat(),tips:()=>tips.flat()};
 features(m,LOOK);return m;
}
// What the face shows. eye: 1 open; low: the lower lid of a smiling eye; droop:
// a sad arch of the upper one; slant: one side of it lower; brow: its height, how
// far the ends hang (arch) and its turn; smile -1..1; open 0..1; round: an "o".
const LOOK={eye:1,low:0,droop:0,slant:0,pupil:1,gx:0,gy:0,brow:0,arch:.4,turn:0,smile:.55,open:0,round:0};
const FACES={
 neutral:{},
 happy:{low:.50,smile:1,brow:.25,left:-.75,right:.75,pupil:1.1},
 excited:{eye:1.05,low:.10,smile:1,open:.55,brow:.7,arch:.5,pupil:1.28,left:-2.1,right:2.1},
 surprised:{eye:1.12,smile:0,open:.6,round:1,brow:1,arch:.7,pupil:.62,left:-1.2,right:1.2,lean:-.06},
 sad:{eye:.70,droop:.9,smile:-.85,brow:-.1,arch:1.3,gy:-.055,pupil:1.12,stretch:.95,left:0,right:0,tilt:.05},
 curious:{slant:.35,smile:.3,brow:.45,turn:.24,tilt:.17,gx:.055,gy:.03,lean:.04,pupil:1.08},
 caring:{eye:.86,low:.28,droop:.35,smile:.85,brow:.1,arch:.8,pupil:1.3,left:-.95,right:.95,lean:.05,tilt:-.07},
};
function pose(view,state={}){
 const now=root.ToyCharacters.moment(view,state),t=view.reduced?0:view.time||0,m=Number(view.movement)||0,{activity}=now;
 const sin=(f,late=0)=>view.reduced?0:Math.sin(t*f+late), pulse=(f)=>view.reduced?0:(1-Math.cos(t*f))/2;
 const v={...LOOK,lift:0,stretch:1,tilt:.025*sin(2),lean:0,left:-.18,right:.18,step:0,armsUp:0,peek:0,chin:0,puff:0,sag:0,breath:1+.012*sin(2.1)};
 const face=FACES[now.mood],k=now.level;
 for(const i in face)v[i]+=(face[i]-v[i])*k;
 if(now.mood==="happy")v.tilt+=.08*sin(4)*k;
 if(now.mood==="excited"){v.lift+=.20*pulse(8)*k;v.left-=.25*sin(11)*k;v.right-=.25*sin(11)*k;}
 if(now.mood==="surprised")v.puff=.55*k;
 if(now.mood==="sad")v.sag=.55*k;
 if(now.mood==="neutral"&&!view.reduced){ // His eye wanders: a quick look, a rest, and back.
  const n=Math.floor(t/1.7),at=x=>{const s=Math.sin(x*127.1)*43758.5;return s-Math.floor(s)-.5;};
  if(n%3){v.gx+=.075*at(n);v.gy+=.045*at(n+.5);v.tilt+=.05*at(n);}
 }
 if(activity==="listening"){v.eye=Math.max(v.eye,1.05);v.low*=.3;v.tilt+=.10;v.lean+=.035;v.gx=v.gy=0;v.brow+=.35+.5*now.hear;v.pupil=Math.max(v.pupil,1.15)+.15*now.hear;v.open=.10*now.hear;v.lift+=.012*now.hear;v.right+=.5;}
 if(activity==="thinking")Object.assign(v,{gx:.062,gy:.05,tilt:-.12,slant:-.25,low:.16,turn:-.2,brow:.3,smile:.05,open:0,chin:1,right:.3+.05*sin(2.6)});
 if(activity==="speaking"){v.open=now.mouth;v.round=(1-now.wide)*.8;v.brow+=.25*now.mouth;v.tilt+=.035*sin(2.7);v.left=Math.min(v.left,-.65-.32*sin(5));v.right=Math.max(v.right,.6-.28*sin(4));}
 if(activity==="singing"){const sway=Math.sin(now.beat*Math.PI/2);Object.assign(v,{open:.15+.75*now.mouth,round:.55,smile:.9,low:.42,brow:.5,tilt:.14*sway,lift:.03*pulse(1)+.035*Math.abs(Math.cos(now.beat*Math.PI)),left:-1.1-.5*sway,right:1.1-.5*sway});}
 if(activity==="sleepy"||now.mood==="sleepy")Object.assign(v,{eye:.20+.12*pulse(1),low:0,droop:.1,tilt:.10,stretch:.95+.015*sin(1.4),gy:-.03,brow:-.25,arch:.7,smile:.25,open:0,left:-.1,right:.1});
 if(now.awaiting&&activity==="idle"){v.eye=1.05;v.brow+=.4;v.tilt+=.09;v.lean+=.03;v.pupil=1.15;}
 if(m===1){v.stretch=1.08;v.lift=.045;v.brow=.6;}
 if(m===2){v.left=-2.2-.45*sin(9);v.smile=1;v.brow=.5;}
 if(m===3){v.left=-1.4-.5*sin(5);v.right=1.4-.5*sin(5);}
 if(m===4){const j=pulse(5);v.lift=.37*Math.max(0,(j-.35)/.65);v.stretch=1-.13*(1-j)+.05*j;v.left=-.6-1.3*j;v.right=.6+1.3*j;v.smile=1;v.open=.45*j;v.brow=j;}
 if(m===5){v.open=.9;v.smile=1;v.low=.35;v.stretch=1.06;v.left=-2.2-.2*sin(9);v.right=2.2-.2*sin(9);v.brow=.7;}
 if(m===6){v.step=.09*sin(6);v.tilt=.15*sin(6);v.left=-.8-.6*sin(6);v.right=.8-.6*sin(6);v.smile=1;v.low=.4;}
 if(m===7){v.tilt=.23*sin(4);v.gx=.035*sin(4);v.turn=.2*sin(4);}
 if(m===8){v.peek=view.reduced?1:clamp(.5+1.1*Math.sin(t*2.4),0,1);v.eye=1-.8*v.peek;v.smile=1;v.open=.6*(1-v.peek);v.brow=.8*(1-v.peek);}
 const e=Math.sin(Math.PI*now.phase),wave=Math.sin(TAU*now.phase*3);
 switch(now.bit){
  case "giggle":v.open=Math.max(v.open,.5*e);v.smile=1;v.low=Math.max(v.low,.55*e);v.tilt+=.10*e*wave;v.lift+=.03*e*Math.abs(wave);break;
  case "yawn":v.open=Math.max(v.open,1.1*e);v.round=e;v.eye*=1-.93*e;v.stretch+=.07*e;v.brow+=.8*e;v.left-=1.6*e;v.right+=1.6*e;break;
  case "look_around":v.gx+=.10*e*wave;v.tilt+=.15*e*wave;v.brow+=.4*e;break;
  case "wiggle":v.left-=e;v.right+=e;v.tilt+=.16*e*wave;v.smile=1;break;
  case "sigh":v.stretch-=.09*e;v.eye*=1-.45*e;v.open=.25*e;v.round=e;v.smile-=.6*e;v.arch+=.8*e;v.sag=Math.max(v.sag,.3*e);break;
  case "startle":v.lift+=.12*e;v.eye+=.12*e;v.pupil-=.35*e;v.open=Math.max(v.open,.5*e);v.round=e;v.left-=e;v.right+=e;v.brow+=e;v.puff=Math.max(v.puff,.6*e);break;
  case "dizzy":v.tilt+=.2*e*wave;v.gx+=.08*e*wave;v.gy+=.06*e*Math.cos(TAU*now.phase*3);v.turn+=.2*e*wave;v.smile-=.5*e;break;
  case "double_blink":v.eye*=1-.95*Math.abs(Math.sin(TAU*now.phase));break;
 }
 if(!view.reduced&&activity!=="sleepy"){const b=Math.abs((t%5.4)-5.15);if(b<.12)v.eye*=.06+.94*b/.12;}
 v.eye=clamp(v.eye,.03,1.15);v.kind=activity==="idle"?now.mood:activity;
 return v;
}
function matrices(m,v){
 const {lift,stretch,tilt,lean,left,right,step,armsUp,breath,peek,chin}=v,c=Math.cos(tilt),s=Math.sin(tilt);
 function mat(b,x,y,z,a=0,sx=1,sy=1,parent=true){
  const q=a+(parent?tilt:0),C=Math.cos(q),S=Math.sin(q);
  const X=parent?x*breath*c-y*stretch*s:x,Y=parent?x*breath*s+y*stretch*c:y;
  m.set([C*sx,S*sx,0,-S*sy,C*sy,0,0,0,sx,X,Y+lift,z+lean],b*12);
 }
 const mix=(a,b,w)=>a+(b-a)*w;
 mat(0,0,0,0,0,breath,stretch);
 mat(1,mix(-.44,-.44,peek),mix(.08+armsUp,.14,peek),mix(.025,.54,peek),mix(left,2.24,peek));
 mat(2,mix(mix(.44,.44,peek),.50,chin),mix(mix(.08+armsUp,.14,peek),-.44,chin),mix(mix(.025,.54,peek),.44,chin),mix(mix(right,-2.24,peek),-2.05,chin));
 mat(3,-.205,-.735+Math.max(0,step),0,-step,1,1,false);
 mat(4,.205,-.735+Math.max(0,-step),0,step,1,1,false);
 mat(5,...EYE);
}
// Moves the living parts of the skin: the eye's own, the brow and the mouth.
function features(m,v){
 let at=m.start;
 const put=(x,y,z,nx,ny,nz)=>{
  const k=at++*4,l=127/(Math.hypot(nx,ny,nz)||1);
  m.pos[k]=x*16384;m.pos[k+1]=y*16384;m.pos[k+2]=z*16384;m.nor[k]=nx*l;m.nor[k+1]=ny*l;m.nor[k+2]=nz*l;
 };
 const [A,B,C]=BALL,open=clamp(v.eye,0,1),big=.985+.1*Math.max(0,v.eye-1);
 // On the ball (or a slightly larger one): everything slides over its curve.
 const onBall=(x,y,k)=>{const X=x/(A*k),Y=y/(B*k),z=Math.sqrt(Math.max(0,1-X*X-Y*Y));put(x,y,C*k*z,X/A,Y/B,Math.max(.02,z)/C);};
 const disc=(cx,cy,rx,ry,k,rows,cols)=>{for(let i=0;i<=rows;i++)for(let j=0;j<=cols;j++){const q=j/cols*TAU,u=i/rows;onBall(cx+rx*u*Math.cos(q),cy+ry*u*Math.sin(q),k);}};
 const gx=v.gx,gy=v.gy,R=.168,near=x=>1-1.6*x*x,p=.105*clamp(v.pupil,.4,1.45);
 disc(gx,gy,R*near(gx),R*near(gy),1.012,...IRIS);
 disc(gx,gy,p*near(gx),p*near(gy),1.022,5,40);
 disc(gx*.8-.058,gy*.8+.066,.034,.034,1.032,4,18);disc(gx*.8+.062,gy*.8-.058,.015,.015,1.032,3,14);
 for(const side of [1,-1])for(let i=0;i<=LID[0];i++)for(let j=0;j<=LID[1];j++){
  const a=(j/LID[1]-.5)*Math.PI,s=Math.sin(a),x=A*1.05*s,ry=B*1.05*Math.cos(a),shut=1-open;
  // The upper lid travels 3/4 of the way down; the lower one meets it, or rises in an arch for a smile.
  const rise=Math.max(-1,(-1+(.98-.62*s*s)*v.low)*B/Math.max(.02,ry)),lower=clamp(-1+(rise+1)*open+.5*shut,-1,1);
  const edge=side===1?clamp(1-1.5*shut-v.droop*.42*s*s-v.slant*.55*s-.04,lower,1):lower;
  const u=i/LID[0],y=ry*(edge+(side-edge)*u);
  onBall(x*.995,y*.995,1.05+(i===0?.012:0));
 }
 // The brow: a short thick arch of hair above the eye.
 for(let i=0;i<=BROW[0];i++)for(let j=0;j<=BROW[1];j++){
  const u=2*i/BROW[0]-1,q=j/BROW[1]*TAU,r=.036*Math.sqrt(Math.max(0,1-Math.abs(u)**2.4)),x=.185*u,cs=Math.cos(q),sn=Math.sin(q);
  const y=.665+.055*v.brow+.085*v.arch*(.4-u*u)+x*v.turn,z=skinZ(x,y)+.10;
  put(x,y+r*cs,z+r*1.2*sn,u**9,cs,sn);
 }
 // The mouth: an opening between two lip curves, dark inside, with a tongue.
 const opening=clamp(v.open,0,1.2),round=clamp(v.round,0,1)*Math.min(1,opening*2.5),W=.205*(1-.52*round)*(1-.12*opening)+.035*Math.max(0,v.smile)*(1-round),bow=.095*v.smile*(1-.6*round);
 const line=u=>-.095+bow*(u*u-.35),gap=u=>Math.sqrt(Math.max(0,1-u*u)),D=.20*opening;
 const upper=u=>line(u)+D*(.18+.22*round)*gap(u)*(1-.5*Math.max(0,v.smile)*(1-round)),lower=u=>line(u)-D*.72*gap(u);
 const front=(x,y,lift)=>skinZ(x,y)+.022+lift;
 for(let i=0;i<=MOUTH[0];i++)for(let j=0;j<=MOUTH[1];j++){const u=2*j/MOUTH[1]-1,k=i/MOUTH[0],x=W*u,y=upper(u)+(lower(u)-upper(u))*k;put(x,y,front(x,y,0),0,0,1);}
 for(let i=0;i<=TONGUE[0];i++)for(let j=0;j<=TONGUE[1];j++){
  const u=2*j/TONGUE[1]-1,k=i/TONGUE[0],x=W*.62*u,bottom=lower(u*.62)+.004,h=D*.42*gap(u),y=bottom+h*(1-k);
  put(x,y,front(x,y,.004+.010*Math.sin(Math.PI*k)*Math.min(1,opening*3)),.4*u,.6-k,1);
 }
 for(let i=0;i<=LIP[0];i++)for(let j=0;j<=LIP[1];j++){
  // Round the opening: along the upper lip and back along the lower one.
  const a=i/LIP[0]*TAU,u=-Math.cos(a),q=j/LIP[1]*TAU,r=.0085+.006*gap(u),x=W*u,y=a<=Math.PI?upper(u):lower(u),out=a<=Math.PI?1:-1;
  put(x+(Math.abs(u)>.97?u*r*.4:0),y+r*Math.cos(q)*out,front(x,y,.004)+r*Math.sin(q)*out*-1,0,Math.cos(q)*out,-Math.sin(q)*out);
 }
}
class BuboFur{
 constructor(canvas=document.createElement("canvas")){this.canvas=canvas;this.renderer=new root.FurRenderer(canvas);this.renderer.zoom=.39;this.model=this.renderer.load(geometry());this.pace=new root.TrumboFur.Pace();this.state={rotation:0,tilt:.07,time:0,dt:.033,puff:0,droop:0,ripple:0,tremble:0,ground:[.82,.77,.80]};this.last=0;this.petted=-10000;canvas.addEventListener("webglcontextlost",()=>{this.broken=true;});}
 draw(view,now,live={}){
  if(this.broken)throw Error("Bubo GPU context lost");
  this.pace.tick(now);const [detail,pixels]=root.TrumboFur.STEPS[this.pace.step],size=Math.round((view.quality?1080:720)*pixels);
  if(this.canvas.width!==size)this.canvas.width=this.canvas.height=size;
  const s=this.state,v=pose(view,live);const dt=this.last?Math.min(.1,(now-this.last)/1000):.033;
  const target=new Float32Array(this.model.bones*12);matrices(target,v);const blend=!this.last||view.reduced?1:1-Math.exp(-dt*14);for(let i=0;i<target.length;i++)this.model.matrices[i]+=(target[i]-this.model.matrices[i])*blend;
  // The face eases on its own, the lids and the lips faster than the rest.
  this.face??={...v};
  for(const k in LOOK)this.face[k]+=(v[k]-this.face[k])*(!this.last||view.reduced?1:1-Math.exp(-dt*(k==="eye"||k==="open"||k==="gx"||k==="gy"?30:12)));
  features(this.model,this.face);this.renderer.reshape(this.model,this.model.start,this.model.living);
  s.dt=dt;this.last=now;s.rotation=view.rotation||0;s.time=view.reduced?0:view.time;s.puff+=(v.puff-s.puff)*blend;s.droop+=(v.sag-s.droop)*blend;s.ripple=view.reduced?0:Math.max(0,1-(now-this.petted)/800)*.35;
  const base=root.TrumboFur.COATS[view.material]||root.TrumboFur.COATS[1];
  const coat=view.material===1?{...base,length:.225,curl:.30,clump:.43,lean:1.16,thickness:.64,density:90,layers:52,soft:.37,wave:.80,shine:.10,glow:.22}:base;
  this.renderer.relax(this.model,s.dt,7);this.renderer.draw(this.model,{...coat,layers:view.material===2?0:Math.max(6,Math.round(coat.layers*detail))},s);return this.canvas;
 }
 pick(x,y){return this.renderer.pick(this.model,x,y,this.state);}
 stroke(from,to,now){const d=to.at.map((x,i)=>x-from.at[i]),n=Math.hypot(...d);if(n<.012)return false;this.renderer.stroke(this.model,to.at,d.map(x=>x/n),.24);this.petted=now;return true;}
}
// The fallback deliberately remains Bubo, even without WebGL.
function fallback(ctx,w,h,view,live){
 const v=pose(view,live);ctx.save();ctx.setTransform(w/240,0,0,h/240,0,0);ctx.fillStyle="#d5cbd5";ctx.fillRect(0,0,240,240);ctx.translate(120,126-v.lift*65);ctx.rotate(-v.tilt);
 const egg=(x,y,rx,ry,color)=>{ctx.beginPath();ctx.ellipse(x,y,rx,ry,0,0,TAU);ctx.fillStyle=color;ctx.fill();};
 for(const side of [-1,1]){ctx.save();ctx.translate(side*45,3);ctx.rotate(side<0?-v.left:-v.right);egg(0,20,17,29,"#7540a7");ctx.restore();egg(side*24,70,21,13,"#694096");egg(side*35,-72,12,24,"#eee0bd");}
 const g=ctx.createRadialGradient(-23,-35,5,0,0,85);g.addColorStop(0,"#ac77dc");g.addColorStop(1,"#542880");egg(0,0,57,80,g);
 egg(0,-29,32,29,"#623690");egg(0,-29,28,25*v.eye,"#fff4df");egg(v.gx*80,-29-v.gy*80,19,19*v.eye,"#9148d2");egg(v.gx*80,-29-v.gy*80,12*v.pupil,13*v.eye*v.pupil,"#170d23");egg(-5+v.gx*80,-35-v.gy*80,3,3*v.eye,"white");
 const lid=(y,h)=>{ctx.save();ctx.beginPath();ctx.ellipse(0,-29,29,26,0,0,TAU);ctx.clip();egg(0,y,36,h,"#6f42a0");ctx.restore();};
 if(v.low>.02)lid(-3+26*(1-v.low),26);
 ctx.lineCap="round";ctx.strokeStyle="#39164d";ctx.lineWidth=6;ctx.beginPath();ctx.moveTo(-17,-62-5*v.brow+6*v.arch+17*v.turn);ctx.quadraticCurveTo(0,-64-5*v.brow-6*v.arch,17,-62-5*v.brow+6*v.arch-17*v.turn);ctx.stroke();
 const mw=20-9*v.round*Math.min(1,v.open*2.5),bow=9*v.smile,deep=26*v.open;ctx.beginPath();ctx.moveTo(-mw,7-bow);ctx.quadraticCurveTo(0,7+bow-deep*.25,mw,7-bow);ctx.quadraticCurveTo(0,7+bow+deep,-mw,7-bow);ctx.fillStyle="#39164d";ctx.fill();ctx.lineWidth=3;ctx.lineJoin="round";ctx.stroke();ctx.restore();
}
Object.assign(BuboFur,{geometry,pose,matrices,features,fallback,LOOK});root.BuboFur=BuboFur;
})(globalThis);
