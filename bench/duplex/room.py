# Simulated room: python room.py OUT echo_db kid_db delay_ms ppm drive
import sys,wave,numpy as np
out,echo,kid,delay,ppm,drive=sys.argv[1],*map(float,sys.argv[2:7])
def rd(p):
    w=wave.open(p); return np.frombuffer(w.readframes(w.getnframes()),np.int16).astype(np.float64)/32768
rng=np.random.default_rng(7); sr=16000
def rir(rt,dr):
    n=int(sr*rt); h=rng.standard_normal(n)*10**(-3*np.arange(n)/n); h/=np.sqrt((h**2).sum()); h*=10**(-dr/20); h[0]=1; return h/np.sqrt((h**2).sum())
def conv(x,h):
    n=1
    while n<len(x)+len(h): n*=2
    return np.fft.irfft(np.fft.rfft(x,n)*np.fft.rfft(h,n),n)[:len(x)]
def level(x,db):
    a=np.abs(x)>0.02*np.abs(x).max(); return x*10**(db/20)/np.sqrt((x[a]**2).mean())
toy=np.concatenate([np.r_[rd(f'toy{i}.wav'),np.zeros(9600)] for i in (0,1,2,3,1,2)])
np.random.seed(1)
# speaker: band limits and soft clipping
X=np.fft.rfft(toy); f=np.fft.rfftfreq(len(toy),1/sr); X*=1/(1+(250/np.maximum(f,1))**4)**.5
s=np.fft.irfft(X,len(toy)); s=np.tanh(drive*s/np.abs(s).max())/max(drive,1e-3) if drive>0 else s
if ppm: s=np.interp(np.arange(len(s))*(1+ppm*1e-6),np.arange(len(s)),s)
d=int(sr*delay/1000); e=np.r_[np.zeros(d),s][:len(toy)] if d>=0 else np.r_[s[-d:],np.zeros(-d)]
e=level(conv(e,rir(.3,3)),echo)
k=np.zeros_like(toy); marks=[]
t=int(sr*8)
for i in range(8):
    x=level(conv(np.r_[rd(f'kid{i}.wav'),np.zeros(3000)],rir(.3,6)),kid); 
    if t+len(x)>len(k): break
    k[t:t+len(x)]+=x; marks.append((t,t+len(x),i)); t+=int(sr*3.7)
m=e+k+rng.standard_normal(len(k))*10**(-62/20)
def wr(p,x):
    w=wave.open(p,'wb'); w.setparams((1,2,sr,0,'NONE','')); w.writeframes((np.clip(x,-1,1)*32767).astype(np.int16).tobytes()); w.close()
wr(out+'_ref.wav',toy); wr(out+'_mic.wav',m)
open(out+'_marks.txt','w').write(''.join(f'{a} {b} {i}\n' for a,b,i in marks))
