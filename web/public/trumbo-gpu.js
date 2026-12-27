// Dependency-free pilot; replace procedural parts with reviewed GLB assets in next stage.
const canvas=document.querySelector('#view'), status=document.querySelector('#status');
const gl=canvas.getContext('webgl2',{antialias:true,alpha:false});
if(!gl){status.textContent='WebGL2 unavailable. Use the existing simulator.';}else{
const shader=(type,src)=>{const s=gl.createShader(type);gl.shaderSource(s,src);gl.compileShader(s);if(!gl.getShaderParameter(s,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(s));return s};
const program=gl.createProgram();
gl.attachShader(program,shader(gl.VERTEX_SHADER,`#version 300 es
in vec3 p; uniform vec3 center,scale; uniform float yaw; out vec3 n; out vec3 local;
void main(){vec3 v=p*scale+center;mat3 R=mat3(cos(yaw),0.,-sin(yaw),0.,1.,0.,sin(yaw),0.,cos(yaw));v=R*v;n=normalize(R*(p/scale));local=p;gl_Position=vec4(v.x*.48,(v.y-v.z*.14)*.48,-v.z*.22,1.);}`));
gl.attachShader(program,shader(gl.FRAGMENT_SHADER,`#version 300 es
precision mediump float;in vec3 n,local;uniform vec3 color;uniform float fabric;out vec4 outColor;
void main(){vec3 N=normalize(n);float l=.40+.60*max(0.,dot(N,normalize(vec3(-.5,.8,1.))));float grain=sin(local.x*190.+sin(local.y*95.))*sin(local.z*160.+local.y*90.);float rim=pow(1.-max(0.,N.z),3.);outColor=vec4(color*l+fabric*(grain*.025+rim*.10),1.);}`));
gl.linkProgram(program);if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program));gl.useProgram(program);
const vertices=[];const point=(i,j)=>{let a=i*Math.PI/20,b=j*2*Math.PI/32;return [Math.sin(a)*Math.cos(b),Math.cos(a),Math.sin(a)*Math.sin(b)]};
for(let i=0;i<20;i++)for(let j=0;j<32;j++){let a=point(i,j),b=point(i+1,j),c=point(i+1,j+1),d=point(i,j+1);vertices.push(...a,...b,...c,...a,...c,...d)}
const buffer=gl.createBuffer();gl.bindBuffer(gl.ARRAY_BUFFER,buffer);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(vertices),gl.STATIC_DRAW);const loc=gl.getAttribLocation(program,'p');gl.enableVertexAttribArray(loc);gl.vertexAttribPointer(loc,3,gl.FLOAT,false,0,0);
const uniforms=Object.fromEntries(['center','scale','yaw','color','fabric'].map(k=>[k,gl.getUniformLocation(program,k)]));
const teal=[.36,.70,.64],cream=[.86,.77,.59],dark=[.07,.04,.03],white=[1,.96,.84];
function ball(c,s,col,f=1){gl.uniform3fv(uniforms.center,c);gl.uniform3fv(uniforms.scale,s);gl.uniform3fv(uniforms.color,col);gl.uniform1f(uniforms.fabric,f);gl.drawArrays(gl.TRIANGLES,0,vertices.length/3)}
let last=0,samples=[],stopped=false;
canvas.addEventListener('webglcontextlost',e=>{e.preventDefault();stopped=true;status.textContent='GPU context lost. Reload or use existing simulator.'});
function frame(now){if(stopped)return;requestAnimationFrame(frame);if(document.hidden||now-last<32)return;const start=performance.now();last=now;
const reduced=matchMedia('(prefers-reduced-motion: reduce)').matches,t=reduced?0:now/1000,pose=document.querySelector('#pose').selectedIndex;
const yaw=Number(document.querySelector('#turn').value)*Math.PI/180+(!reduced&&document.querySelector('#rotate').checked?t*.35:0);
gl.viewport(0,0,480,480);gl.clearColor(.92,.88,.81,1);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);gl.enable(gl.DEPTH_TEST);gl.uniform1f(uniforms.yaw,yaw);
const bob=pose===3?.12*Math.max(0,Math.sin(t*4)):.012*Math.sin(t*2);
ball([0,-.44+bob,0],[.61,.53,.48],teal);ball([0,-.43+bob,.39],[.35,.37,.13],cream);
for(const side of [-1,1]){ball([side*.44,-.83+bob,.08],[.27,.20,.32],teal);ball([side*.58,-.45+bob,pose===5&&side===1?.48:.25],[.17,.29,.22],teal)}
ball([0,.39+bob,0],[.68,.51,.46],teal);
for(const side of [-1,1]){ball([side*.64,.43+bob+(pose===1?.09:0),0],[.17,.23,.15],teal);let eye=pose===4?.06+.07*(1+Math.cos(t*1.1)):.18;ball([side*.29,.57+bob,.40],[.21,.23,.13],teal);ball([side*.29,.57+bob,.49],[.16,eye,.10],white,0);ball([side*.29,.57+bob+(pose===2?.055:0),.58],[.065,eye*.55,.025],dark,0)}
for(let i=0;i<14;i++){let u=i/13;ball([0,.36+bob+u*u*(pose===2?.3:.08),.37+u*.68],[.19-.045*u,.18-.04*u,.11],teal)}
ball([0,.36+bob+(pose===2?.3:.08),1.08],[.115,.10,.025],dark,0);ball([0,.12+bob,.48],[.19,pose===3?.085:.035,.05],dark,0);
samples.push(performance.now()-start);if(samples.length===60){const sorted=samples.slice().sort((a,b)=>a-b);status.textContent='CPU submission p50 '+sorted[30].toFixed(1)+' ms; p95 '+sorted[56].toFixed(1)+' ms (not GPU frame time).';samples=[]}}
requestAnimationFrame(frame);
}
