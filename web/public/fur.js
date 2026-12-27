// Shell fur in WebGL2: the coat is drawn as a stack of thin layers grown out of
// the skin, inner layer first, one instanced draw call. Strands are cones in a
// small tiling 3D texture looked up at the skin's rest position, so no texture
// coordinates are needed and the hair stays put while the character moves.
//
// Every layer is pushed along the normal and then sideways by: the groom (down),
// weight, the movement of the body (the tips trail behind), and strokes of a hand.
// Used by the simulator page (trumbo-fur.js) and by bench/fur-lab.
window.FurRenderer = class {
  constructor(canvas) {
    const gl = this.gl = canvas.getContext('webgl2', {antialias: true, alpha: false, powerPreference: 'high-performance'});
    if (!gl) throw new Error('This browser has no WebGL2.');
    this.canvas = canvas;
    this.solid = this.program(SHARED + SOLID_VS, SOLID_FS);
    this.shell = this.program(SHARED + SHELL_VS, SHELL_FS);
    this.back = this.program(BACK_VS, BACK_FS);
    this.strands = this.volume(80, 16, 1);
    this.clumps = this.volume(32, 8, 2);
    this.boneTexture = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, this.boneTexture);
    for (const p of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, p, gl.NEAREST);
    this.empty = gl.createVertexArray();
  }

  program(vs, fs) {
    const gl = this.gl, p = gl.createProgram();
    for (const [type, src] of [[gl.VERTEX_SHADER, vs], [gl.FRAGMENT_SHADER, fs]]) {
      const s = gl.createShader(type);
      gl.shaderSource(s, '#version 300 es\nprecision highp float;precision highp int;precision highp sampler3D;\n' + src);
      gl.compileShader(s);
      if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
      gl.attachShader(p, s);
    }
    ['aPos', 'aNor', 'aTag', 'aComb'].forEach((n, i) => gl.bindAttribLocation(p, i, n));
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
    const u = {};
    for (let i = gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS) - 1; i >= 0; --i) {
      const n = gl.getActiveUniform(p, i).name.replace('[0]', '');
      u[n] = gl.getUniformLocation(p, n);
    }
    return {p, u};
  }

  // A tiling cube of jittered points. kind 1: distance to the nearest point and
  // its random number (one strand each). kind 2: the way to the nearest point
  // and its random number (one lock each).
  volume(size, cells, kind) {
    let seed = 7 * kind;
    const random = () => { seed = seed * 1664525 + 1013904223 >>> 0; return seed / 4294967296; };
    const pts = new Float32Array(cells ** 3 * 4).map(random), data = new Uint8Array(size ** 3 * 4), k = cells / size;
    const jitter = kind === 1 ? .8 : .9;
    for (let z = 0, o = 0; z < size; ++z) for (let y = 0; y < size; ++y) for (let x = 0; x < size; ++x, o += 4) {
      const px = (x + .5) * k, py = (y + .5) * k, pz = (z + .5) * k, cx = Math.floor(px), cy = Math.floor(py), cz = Math.floor(pz);
      let best = 9, bx = 0, by = 0, bz = 0, id = 0;
      for (let dz = -1; dz < 2; ++dz) for (let dy = -1; dy < 2; ++dy) for (let dx = -1; dx < 2; ++dx) {
        const i = (((cz + dz + cells) % cells * cells + (cy + dy + cells) % cells) * cells + (cx + dx + cells) % cells) * 4;
        const ex = cx + dx + .5 + (pts[i] - .5) * jitter - px, ey = cy + dy + .5 + (pts[i + 1] - .5) * jitter - py, ez = cz + dz + .5 + (pts[i + 2] - .5) * jitter - pz;
        const d = ex * ex + ey * ey + ez * ez;
        if (d < best) { best = d; bx = ex; by = ey; bz = ez; id = pts[i + 3]; }
      }
      if (kind === 1) { data[o] = Math.min(255, Math.sqrt(best) * 255); data[o + 1] = id * 255; }
      else { data[o] = 127.5 + bx * 127; data[o + 1] = 127.5 + by * 127; data[o + 2] = 127.5 + bz * 127; data[o + 3] = id * 255; }
    }
    const gl = this.gl, t = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_3D, t);
    gl.texImage3D(gl.TEXTURE_3D, 0, gl.RGBA8, size, size, size, 0, gl.RGBA, gl.UNSIGNED_BYTE, data);
    for (const p of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_3D, p, gl.LINEAR);
    for (const p of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T, gl.TEXTURE_WRAP_R]) gl.texParameteri(gl.TEXTURE_3D, p, gl.REPEAT);
    return t;
  }

  // model: {pos Int16 xyz_ /16384, nor Int8 xyz+light, tag Uint8 bone,colour,length,size, solid, coat, bones}
  load(model) {
    const gl = this.gl, m = model;
    if (m.vao) return m;
    m.count = m.pos.length / 4;
    m.comb = new Float32Array(m.count * 4);
    m.vao = [m.solid, m.coat].map(index => {
      const vao = gl.createVertexArray();
      gl.bindVertexArray(vao);
      const attribute = (i, data, type, norm, usage) => {
        const b = gl.createBuffer();
        gl.bindBuffer(gl.ARRAY_BUFFER, b);
        gl.bufferData(gl.ARRAY_BUFFER, data, usage);
        gl.enableVertexAttribArray(i);
        gl.vertexAttribPointer(i, 4, type, norm, 0, 0);
        return b;
      };
      const pos = attribute(0, m.pos, gl.SHORT, false, gl.STATIC_DRAW), nor = attribute(1, m.nor, gl.BYTE, true, gl.STATIC_DRAW);
      if (index === m.solid) m.skinBuffers = [pos, nor];
      else m.coatSkinBuffers = [pos, nor];
      attribute(2, m.tag, gl.UNSIGNED_BYTE, false, gl.STATIC_DRAW);
      if (index === m.coat) m.combBuffer = attribute(3, m.comb, gl.FLOAT, false, gl.DYNAMIC_DRAW);
      gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, gl.createBuffer());
      gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, index, gl.STATIC_DRAW);
      return vao;
    });
    gl.bindVertexArray(null);
    m.matrices = new Float32Array(m.bones * 12);
    m.trail = new Float32Array(m.bones * 12);
    m.ears = new Float32Array(8);
    m.fresh = true;
    m.combed = false;
    return m;
  }

  // Sends vertices from..from+count of the skin again, after pos and nor changed.
  reshape(m, from, count) {
    const gl = this.gl;
    [m.pos, m.nor].forEach((data, i) => {
      gl.bindBuffer(gl.ARRAY_BUFFER, m.skinBuffers[i]);
      gl.bufferSubData(gl.ARRAY_BUFFER, from * 4 * data.BYTES_PER_ELEMENT, data, from * 4, count * 4);
      if (m.lidCount) { gl.bindBuffer(gl.ARRAY_BUFFER, m.coatSkinBuffers[i]); gl.bufferSubData(gl.ARRAY_BUFFER, from * 4 * data.BYTES_PER_ELEMENT, data, from * 4, count * 4); }
    });
  }

  // coat: length, density, thickness, taper, clump, curl, lean, tip/root colours, shine, toon,
  // soft (0..1: less contrast between roots and tips, for short hair)
  // state: rotation, tilt, puff, droop, ripple, tremble, time, dt
  draw(model, coat, state) {
    const gl = this.gl, m = this.load(model), {width, height} = this.canvas;
    // The coat follows the body with a delay, like hair on a spring.
    const k = m.fresh ? 1 : 1 - Math.exp(-state.dt * 9);
    m.fresh = false;
    for (let i = 0; i < m.trail.length; ++i) m.trail[i] += (m.matrices[i] - m.trail[i]) * k;
    const texels = new Float32Array(m.bones * 2 * 16);
    [m.matrices, m.trail].forEach((src, half) => {
      for (let b = 0; b < m.bones; ++b) for (let c = 0; c < 4; ++c) for (let r = 0; r < 3; ++r)
        texels[(half * m.bones + b) * 16 + c * 4 + r] = src[b * 12 + c * 3 + r];
    });
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, this.boneTexture);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, 4, m.bones * 2, 0, gl.RGBA, gl.FLOAT, texels);
    gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_3D, this.strands);
    gl.activeTexture(gl.TEXTURE2); gl.bindTexture(gl.TEXTURE_3D, this.clumps);

    gl.viewport(0, 0, width, height);
    gl.disable(gl.DEPTH_TEST); gl.disable(gl.BLEND); gl.disable(gl.CULL_FACE);
    gl.depthMask(true);
    gl.clear(gl.DEPTH_BUFFER_BIT);
    gl.useProgram(this.back.p);
    gl.uniform3fv(this.back.u.uGround, state.ground);
    gl.uniform1f(this.back.u.uFloor, (m.floor - m.centre) * Math.cos(state.tilt));
    gl.uniform2f(this.back.u.uAspect, ...this.view().scale);
    gl.bindVertexArray(this.empty);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.enable(gl.DEPTH_TEST); gl.enable(gl.CULL_FACE);

    const {scale} = this.view();
    for (const [pass, s] of [this.solid, this.shell].entries()) {
      if (pass && !coat.layers) break;
      const u = s.u;
      gl.useProgram(s.p);
      gl.uniform1i(u.uBones, 0); gl.uniform1i(u.uStrands, 1); gl.uniform1i(u.uClumps, 2);
      gl.uniform1i(u.uBoneCount, m.bones);
      gl.uniform4iv(u.uEarBones, m.earBones || [-1, -1, -1, -1]);
      gl.uniform4fv(u.uEars, m.ears);
      gl.uniform3f(u.uView, state.rotation, state.tilt, m.centre);
      gl.uniform2f(u.uScale, ...scale);
      gl.uniform3fv(u.uPalette, m.palette(coat));
      gl.uniform3fv(u.uTips, m.tips(coat));
      gl.uniform4f(u.uShape, coat.length, coat.density, coat.thickness, coat.taper);
      gl.uniform4f(u.uFlow, coat.clump, coat.curl, coat.lean, coat.layers);
      gl.uniform4f(u.uMood, state.puff, state.droop, state.ripple, state.tremble);
      gl.uniform4f(u.uLook, coat.shine, coat.toon || 0, state.time, coat.glow);
      gl.uniform1f(u.uSoft, coat.soft || 0);
      if(u.uWave) gl.uniform1f(u.uWave, coat.wave || 0);
      gl.bindVertexArray(m.vao[pass]);
      if (pass) {
        if (m.combed) {
          gl.bindBuffer(gl.ARRAY_BUFFER, m.combBuffer);
          gl.bufferSubData(gl.ARRAY_BUFFER, 0, m.comb);
          m.combed = false;
        }
        gl.enable(gl.BLEND); gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
        gl.drawElementsInstanced(gl.TRIANGLES, m.coat.length, gl.UNSIGNED_SHORT, 0, coat.layers);
      } else gl.drawElements(gl.TRIANGLES, m.solid.length, gl.UNSIGNED_SHORT, 0);
    }
    gl.bindVertexArray(null);
  }

  view() {
    const {width, height} = this.canvas, s = Math.min(width, height) * (this.zoom || .37);
    return {scale: [2 * s / width, 2 * s / height], pixels: s};
  }

  // The skin under a point of the canvas (0..1): {at, bone}, or null.
  pick(m, x, y, state) {
    const {pixels} = this.view(), px = (x - .5) * this.canvas.width / pixels, py = (.5 - y) * this.canvas.height / pixels;
    const skin = this.skin(m), ca = Math.cos(state.rotation), sa = Math.sin(state.rotation), ct = Math.cos(state.tilt), st = Math.sin(state.tilt);
    const seen = m.seen ||= new Float32Array(m.count * 3);
    for (let i = 0; i < seen.length; i += 3) {
      const X = skin[i], Y = skin[i + 1] - m.centre, Z = skin[i + 2], z = Z * ca - X * sa;
      seen[i] = X * ca + Z * sa; seen[i + 1] = Y * ct - z * st; seen[i + 2] = z * ct + Y * st;
    }
    let best = -9, hit = null;
    for (let t = 0; t < m.solid.length; t += 3) {
      const a = m.solid[t] * 3, b = m.solid[t + 1] * 3, c = m.solid[t + 2] * 3;
      const ax = seen[a] - px, ay = seen[a + 1] - py, bx = seen[b] - px, by = seen[b + 1] - py, cx = seen[c] - px, cy = seen[c + 1] - py;
      const u = bx * cy - by * cx, v = cx * ay - cy * ax, w = ax * by - ay * bx;
      if (u < 0 || v < 0 || w < 0 || u + v + w < 1e-9) continue;
      const n = 1 / (u + v + w), z = (seen[a + 2] * u + seen[b + 2] * v + seen[c + 2] * w) * n;
      if (z > best) { best = z; hit = {at: [0, 1, 2].map(i => (skin[a + i] * u + skin[b + i] * v + skin[c + i] * w) * n), bone: m.tag[m.solid[t] * 4]}; }
    }
    return hit;
  }

  skin(m) {
    const out = m.skinned ||= new Float32Array(m.count * 3), M = m.matrices;
    for (let i = 0; i < m.count; ++i) {
      const bone = m.tag[i * 4], b = bone * 12, ear = m.earBones ? m.earBones.indexOf(bone) : -1;
      let x = m.pos[i * 4] / 16384, y = m.pos[i * 4 + 1] / 16384, z = m.pos[i * 4 + 2] / 16384;
      if (ear >= 0) [x, y, z] = this.bend(m.ears, ear > 1 ? 4 : 0, x, y, z);
      for (let r = 0; r < 3; ++r) out[i * 3 + r] = M[b + r] * x + M[b + 3 + r] * y + M[b + 6 + r] * z + M[b + 9 + r];
    }
    return out;
  }

  // bend() of the shader, for picking: e is where this ear starts in ears.
  bend(ears, e, x, y, z) {
    const arc = (c, d, from, length, degrees) => {
      if (c <= from || Math.abs(degrees) < .05) return [c, d];
      const k = degrees * Math.PI / 180 / length, u = Math.min(c - from, length * 1.15), rest = c - from - u, s = Math.sin(k * u), q = Math.cos(k * u);
      return [from + s / k + rest * q - d * s, (1 - q) / k + rest * s + d * q];
    };
    const side = e ? -1 : 1, curl = ears[e], fold = ears[e + 1], flop = ears[e + 2], reach = ears[e + 3];
    let out = -y * 126 * (1 + reach), up = z * 126, front = -side * x * 126, down;
    [up, front] = arc(up, front, 4, 46, flop);
    [down, front] = arc(-up, front, 2, 44, -fold);
    [out, front] = arc(out, front, 8 + 52 * reach, 68 - 40 * reach, curl);
    return [-side * front / 100, -out / 100, -down / 100];
  }

  // A hand moves over the coat at a point: the hair there lies along the stroke
  // and is pressed down.
  stroke(m, at, along, radius) {
    const skin = this.skin(m);
    m.combed = m.ruffled = true;
    for (let i = 0; i < m.count; ++i) {
      if (!m.tag[i * 4 + 2]) continue;
      const d = Math.hypot(skin[i * 3] - at[0], skin[i * 3 + 1] - at[1], skin[i * 3 + 2] - at[2]) / radius;
      if (d >= 1) continue;
      const w = (1 - d * d) ** 2;
      for (let c = 0; c < 3; ++c) m.comb[i * 4 + c] += (along[c] - m.comb[i * 4 + c]) * w * .5;
      m.comb[i * 4 + 3] = Math.max(m.comb[i * 4 + 3], w);
    }
  }
  // Pressed hair rises within a second; the direction of a stroke stays longer.
  relax(m, dt, seconds) {
    if (!m.ruffled) return;
    const a = Math.exp(-dt / seconds), b = Math.exp(-dt / .7), c = m.comb;
    let most = 0;
    for (let i = 0; i < c.length; i += 4) {
      c[i] *= a; c[i + 1] *= a; c[i + 2] *= a; c[i + 3] *= b;
      most = Math.max(most, Math.abs(c[i]), Math.abs(c[i + 1]), Math.abs(c[i + 2]), c[i + 3]);
    }
    if (most < .01) { c.fill(0); m.ruffled = false; }
    m.combed = true;
  }
};

const SHARED = `
layout(location=0) in vec4 aPos;layout(location=1) in vec4 aNor;layout(location=2) in vec4 aTag;layout(location=3) in vec4 aComb;
uniform sampler2D uBones;uniform int uBoneCount;uniform ivec4 uEarBones;uniform vec4 uEars[2];
uniform vec3 uView;uniform vec2 uScale;uniform vec3 uPalette[12],uTips[12];
uniform vec4 uShape,uFlow,uMood,uLook;
uniform float uWave;
mat4x3 bone(int b){return mat4x3(texelFetch(uBones,ivec2(0,b),0).xyz,texelFetch(uBones,ivec2(1,b),0).xyz,texelFetch(uBones,ivec2(2,b),0).xyz,texelFetch(uBones,ivec2(3,b),0).xyz);}
// The ears bend like cloth: the same arcs as bendEar in companion3d.hpp.
void arc(inout float c,inout float d,inout float nc,inout float nd,float from,float len,float degrees){
 if(c<=from||abs(degrees)<.05)return;
 float k=radians(degrees)/len,u=min(c-from,len*1.15),rest=c-from-u,a=k*u,s=sin(a),q=cos(a),e=d,n1=nc,n2=nd;
 c=from+s/k+rest*q-e*s;d=(1.-q)/k+rest*s+e*q;nc=n1*q-n2*s;nd=n1*s+n2*q;
}
void bend(int b,inout vec3 a,inout vec3 n){
 float side=b==uEarBones.x||b==uEarBones.y?1.:b==uEarBones.z||b==uEarBones.w?-1.:0.;if(side==0.)return;
 vec4 e=uEars[side>0.?0:1];a*=100.;
 float o=-a.y*1.26*(1.+e.w),up=a.z*1.26,f=-side*a.x*1.26,no=-n.y,nu=n.z,nf=-side*n.x;
 arc(up,f,nu,nf,4.,46.,e.z);float down=-up,nn=-nu;arc(down,f,nn,nf,2.,44.,-e.y);up=-down;nu=-nn;
 arc(o,f,no,nf,8.+52.*e.w,68.-40.*e.w,e.x);
 a=vec3(-side*f,-o,up)*.01;n=vec3(-side*nf,-no,nu);
}
vec3 turnNormal(mat4x3 m,vec3 n){return normalize(m[0]*n.x/dot(m[0],m[0])+m[1]*n.y/dot(m[1],m[1])+m[2]*n.z/dot(m[2],m[2]));}
vec3 seen(vec3 p){float c=cos(uView.x),s=sin(uView.x),t=cos(uView.y),q=sin(uView.y);p=vec3(p.x*c+p.z*s,p.y,p.z*c-p.x*s);return vec3(p.x,p.y*t-p.z*q,p.z*t+p.y*q);}
vec4 project(vec3 p){p.y-=uView.z;p=seen(p);return vec4(p.xy*uScale,-p.z*.3,1.);}
`;

const SOLID_VS = `
out vec3 vN,vC;out float vOpen,vGloss,vFur;
void main(){
 vec3 p=aPos.xyz/16384.,n=aNor.xyz;int b=int(aTag.x),c=int(aTag.y);bend(b,p,n);mat4x3 m=bone(b);
 vN=seen(turnNormal(m,n));vC=uPalette[c];vOpen=max(aNor.w,0.);vGloss=c>=5&&c<=7?1.:c==2?.6:0.;vFur=aTag.z>0.&&uFlow.w>0.?1.:0.;
 if(c==5||c==6||c==7)vOpen=1.;
 gl_Position=project(m*vec4(p,1.));
}`;
const SOLID_FS = `
in vec3 vN,vC;in float vOpen,vGloss,vFur;out vec4 o;
void main(){
 vec3 n=normalize(vN),l=normalize(vec3(-.45,.75,.8)),h=normalize(l+vec3(0,0,1));
 float d=max(0.,dot(n,l)*.6+.4),open=min(1.,.42+.62*vOpen);
 vec3 c=vC*(.36+.72*d)*open*mix(1.,.5,vFur);
 c+=vGloss*pow(max(0.,dot(n,h)),70.)*.9+(1.-vFur)*.05*pow(1.-max(0.,n.z),3.);
 o=vec4(pow(c,vec3(1./1.12)),1.);
}`;

const SHELL_VS = `
out vec3 vRest,vN,vT;out float vH,vOpen,vLong;flat out vec3 vRoot,vTip;
void main(){
 vec3 p=aPos.xyz/16384.,n=aNor.xyz,rest=p;int b=int(aTag.x),c=int(aTag.y);
 float size=aTag.w*.01;
 vRest=(rest*size+vec3(float(b)*.37,float(b)*.11,0.))*uShape.y;
 bend(b,p,n);mat4x3 m=bone(b),old=bone(b+uBoneCount);
 vec3 at=m*vec4(p,1.),was=old*vec4(p,1.);n=turnNormal(m,n);
 float h=float(gl_InstanceID+1)/uFlow.w,part=aTag.z/255.,len=uShape.x*part;
 // A wave of raised hair runs up the body.
 float wave=uMood.z*pow(.5+.5*sin(at.y*7.-uLook.z*5.),3.);
 float up=clamp(uMood.x+wave,0.,1.);
 len*=1.+.35*up;
 vec3 groom=vec3(0,-1.,-.25);groom-=n*dot(groom,n);
 float lean=uFlow.z*(1.-.9*up)+uMood.y;
 vec3 side=groom*lean+vec3(0,-1.,0)*uMood.y*.5;
 side+=clamp((was-at)*(1.6/max(.03,uShape.x)),-1.3,1.3)*(.4+uShape.x*5.);
 side+=aComb.xyz*1.7;
 side+=uMood.w*.35*vec3(sin(uLook.z*75.+at.y*30.),0.,sin(uLook.z*68.+at.x*30.));
 side-=n*min(0.,dot(side,n));
 float amount=length(side);
 // A hair keeps its length: what leans over does not also stand up.
 vec3 tip=normalize(n+side)*len;
 vec3 offset=mix(n*len,tip,h)*h;
 // Optional coherent S-shaped locks. Zero for existing characters.
 vec3 crossFlow=cross(n,groom+vec3(.001,0.,.001));
 float phase=sin(rest.x*17.+rest.y*13.+float(b)*2.)*2.;
 float bend=sin(h*7.+phase)-sin(phase);
 offset+=crossFlow*(uWave*len*.23*h*bend);
 offset-=n*dot(offset,n)*.55*aComb.w;
 offset+=n*.0015;
 vT=seen(normalize(mix(n,normalize(n+side*2.),h)));vN=seen(n);vH=h;vOpen=max(aNor.w,0.);vLong=part;
 vRoot=uPalette[c];vTip=uTips[c];
 gl_Position=project(at+offset);
 // Do not move individual masked vertices off-screen: mixed triangles stretch.
 // The fragment stage discards the zero-length portion.
}`;
const SHELL_FS = `
in vec3 vRest,vN,vT;in float vH,vOpen,vLong;flat in vec3 vRoot,vTip;out vec4 o;
uniform sampler3D uStrands,uClumps;uniform vec4 uShape,uFlow,uMood,uLook;uniform float uSoft;
void main(){
 if(vLong<.02)discard;
 vec3 q=vRest;vec4 lock=texture(uClumps,q/16./2.);
 q+=(lock.xyz-.5)*2.*2.*uFlow.x*vH*vH;
 float a=vH*9.+lock.w*12.;q+=uFlow.y*(.3+vH)*vec3(sin(a),cos(a),sin(a+2.));
 vec2 s=texture(uStrands,q/16.).xy;
 // Hairs too fine for the picture blend into an even coat instead of glittering.
 float far=.85*smoothstep(.45,1.2,length(fwidth(vRest)));s.y=mix(s.y,.5,far);
 float height=mix(.55,1.,s.y)*mix(1.,.7+.6*lock.w,min(1.,uFlow.x*1.5));
 float left=1.-vH/height;if(left<=0.)discard;
 float r=uShape.z*pow(left,uShape.w),w=max(fwidth(s.x),.03);
 float cover=mix(smoothstep(w,-w,s.x-r),min(1.,r*r*2.6),far);if(cover<.06)discard;
 vec3 t=normalize(vT),n=normalize(vN),l=normalize(vec3(-.45,.75,.8)),e=vec3(0,0,1);
 float tl=dot(t,l),te=dot(t,e),around=sqrt(max(0.,1.-tl*tl));
 float d=max(0.,dot(n,l)*.55+.45);
 float open=min(1.,.42+.62*vOpen);
 float deep=mix(.36+.5*uSoft,1.,smoothstep(0.,.8,vH));                  // roots sit in the shade of the coat
 vec3 c=mix(vRoot,vTip,smoothstep(.35,1.,vH)*(1.-.55*uSoft))*(.82+.36*mix(s.y,.5,uSoft));
 float light=(.36+.74*d*mix(1.,around,.4))*deep*open;
 if(uLook.y>0.)light=mix(light,(d>.5?.95:.68)*mix(.62,1.,step(.4,vH))*open,uLook.y);
 c*=light*1.12;
 float shine=pow(max(0.,around*sqrt(max(0.,1.-te*te))-tl*te),28.);
 c+=uLook.x*shine*vH*d*mix(vec3(1.),vTip,.5);
 c+=uLook.w*pow(1.-max(0.,n.z),2.5)*vH*(vTip*.5+.25)*open;      // light through the tips at the outline
 o=vec4(pow(c,vec3(1./1.12)),cover);
}`;

const BACK_VS = `out vec2 vP;void main(){vec2 p=vec2(gl_VertexID==1?3.:-1.,gl_VertexID==2?3.:-1.);vP=p;gl_Position=vec4(p,.999,1.);}`;
const BACK_FS = `in vec2 vP;out vec4 o;uniform vec3 uGround;uniform vec2 uAspect;uniform float uFloor;
void main(){vec2 p=vP/uAspect;vec2 s=(p-vec2(0.,uFloor))/vec2(.86,.13);float k=1.-.30*exp(-1.6*dot(s,s))-.05*dot(p,p)*.3;o=vec4(uGround*k,1.);}`;
