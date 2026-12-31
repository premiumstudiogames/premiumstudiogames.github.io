# Original dark-electro loop for the Premium Gems store (composed here, owned by the studio). 118 BPM, F minor, 32 bars.
import numpy as np, scipy.signal as ss, soundfile as sf
SR=44100; BPM=118; beat=60/BPM; bar=4*beat; BARS=32; N=int(SR*bar*BARS); rng=np.random.default_rng(7)
L=np.zeros(N); R=np.zeros(N)
def t(n): return np.arange(n)/SR
def add(sig, at, pan=0.0, g=1.0):
    i=int(at*SR); n=min(len(sig), N-i)
    if n<=0: return
    L[i:i+n]+=sig[:n]*g*np.sqrt(0.5*(1-pan)); R[i:i+n]+=sig[:n]*g*np.sqrt(0.5*(1+pan))
def hz(m): return 440*2**((m-69)/12)
def saw(f, n, det=0.0):
    tt=t(n); s=0
    for d in ([0] if det==0 else [-det,0,det]): s=s+ss.sawtooth(2*np.pi*f*(1+d)*tt)
    return s/(1 if det==0 else 3)
def env(n, a, d, s, r, hold):
    e=np.zeros(n); ia=int(a*SR); idd=int(d*SR); ih=int(hold*SR); ir=int(r*SR)
    e[:ia]=np.linspace(0,1,max(ia,1))[:len(e[:ia])]
    e[ia:ia+idd]=np.linspace(1,s,max(idd,1))[:len(e[ia:ia+idd])]
    e[ia+idd:ih]=s
    if ih<n: e[ih:ih+ir]=np.linspace(s,0,max(ir,1))[:len(e[ih:ih+ir])]
    return e
def lp(x, fc, q=0.7):
    b,a=ss.butter(2, min(fc,SR*0.45)/(SR/2), 'low'); return ss.lfilter(b,a,x)
def hp(x, fc):
    b,a=ss.butter(2, fc/(SR/2), 'high'); return ss.lfilter(b,a,x)
def sweep_lp(x, f0, f1):  # time-varying low-pass by blocks
    out=np.zeros_like(x); B=512; zi=None
    for i in range(0,len(x),B):
        fc=f0+(f1-f0)*(i/len(x)); b,a=ss.butter(2, min(fc,SR*.45)/(SR/2),'low')
        if zi is None: zi=ss.lfilter_zi(b,a)*0
        out[i:i+B],zi=ss.lfilter(b,a,x[i:i+B],zi=zi)
    return out
# ---- drums
def kick():
    n=int(.45*SR); tt=t(n); f=45+120*np.exp(-tt*28); ph=2*np.pi*np.cumsum(f)/SR
    return np.tanh(2.2*np.sin(ph)*np.exp(-tt*6.5))*0.9
def clap():
    n=int(.3*SR); tt=t(n); nz=rng.standard_normal(n); e=np.zeros(n)
    for k in range(3): i=int(k*.011*SR); e[i:]+=np.exp(-(tt[:n-i])*60)*(.6 if k<2 else 1)
    e+=np.exp(-tt*14)*.4; return ss.lfilter(*ss.butter(2,[900/(SR/2),5000/(SR/2)],'band'),nz*e)*1.1
def hat(open_=False):
    n=int((.22 if open_ else .05)*SR); tt=t(n); nz=hp(rng.standard_normal(n),7000)
    metal=sum(np.sign(np.sin(2*np.pi*f*tt)) for f in [317,421,563,711,889,1043])/6
    return (nz*.7+hp(metal,6000)*.5)*np.exp(-tt*(14 if open_ else 70))*.35
K,C,H,O=kick(),clap(),hat(),hat(True)
# ---- arrangement: 0-7 intro (filtered), 8-15 groove, 16-23 full + lead, 24-31 full, last bar fill
for b in range(BARS):
    for q in range(4):
        at=b*bar+q*beat
        if b>=4 or q%2==0: add(K, at, g=.95 if b>=4 else .6)
        if b>=8 and q in (1,3): add(C, at, pan=.05, g=.55)
        if b>=4: add(O, at+beat/2, pan=-.2, g=.5 if b>=8 else .3)
        for s in range(4):
            if b>=8 or s%2: add(H, at+s*beat/4, pan=.25, g=(.55 if s%2 else .3))
# ---- distorted saw bass: driving 16ths on F, with a dark turn (F, F, Ab, Eb ... Db)
roots=[41,41,44,39, 41,41,37,39]   # F1 F1 Ab1 Eb1 F1 F1 Db1 Eb1 (per bar, 8-bar cycle)
bass=np.zeros(N)
for b in range(BARS):
    r=roots[b%8]
    for s in range(16):
        if s in (0,) and b%2==0: pass
        n=int(beat/4*SR*0.92); note=r+(12 if s in (7,15) else 0)
        x=saw(hz(note), n, .004)*env(n,.002,.05,.6,.02,beat/4*.85)
        i=int((b*bar+s*beat/4)*SR); bass[i:i+n]+=x[:max(0,min(n,N-i))]
# filter opens over the intro, then breathes every 8 bars
cut=np.concatenate([np.linspace(250,1400,int(8*bar*SR)), np.tile(np.concatenate([np.linspace(900,2600,int(4*bar*SR)),np.linspace(2600,900,int(4*bar*SR))]),3)])[:N]
cut=np.pad(cut,(0,N-len(cut)),'edge')
bf=np.zeros(N); B=512
for i in range(0,N,B):
    bb,aa=ss.butter(2, cut[i]/(SR/2),'low'); bf[i:i+B]=ss.lfilter(bb,aa,bass[i:i+B])
bf=np.tanh(bf*3.2)*.35
# sidechain pump from the kick
pump=np.ones(N)
for b in range(BARS):
    for q in range(4):
        i=int((b*bar+q*beat)*SR); n=int(beat*SR*.6); pump[i:i+n]=np.minimum(pump[i:i+n], .25+.75*np.linspace(0,1,n)**1.6)
L+=bf*pump; R+=bf*pump
# ---- dark pad (Fm, Abmaj7-ish, Ebm, Db) wide and low
chords=[[53,56,60,63],[51,56,60,63],[51,54,58,61],[49,53,56,60]]
for b in range(0,BARS,2):
    ch=chords[(b//2)%4]; n=int(2*bar*SR)
    p=sum(saw(hz(m), n, .006) for m in ch)/4
    p=lp(p, 1200 if b>=8 else 700)*env(n,.6,.4,.8,.6,2*bar-.6)*.16
    add(p, b*bar, pan=-.35); add(np.roll(p,int(.012*SR)), b*bar, pan=.35)
# ---- lead stab motif (bars 16-31): short, metallic, call and answer — original
motif=[(0,72),(0.75,75),(1.5,77),(2.5,75),(3.0,72),(3.5,70)]
for b in range(16,BARS):
    if b%4==3: continue
    for (pos,m) in motif if b%2==0 else motif[:3]:
        n=int(.22*SR); f=hz(m)
        x=(ss.square(2*np.pi*f*t(n),.3)*.5+saw(f,n,.01)*.5)*env(n,.003,.08,.25,.08,.12)
        x=lp(x,3500)*.13
        add(x, b*bar+pos*beat, pan=.3); add(x*.45, b*bar+pos*beat+beat*.75, pan=-.4)  # dotted echo
# ---- riser into bar 16 and a reverse cymbal into bar 8
n=int(2*bar*SR); tt=t(n); nz=rng.standard_normal(n); r=sweep_lp(nz,300,9000)*(tt/tt[-1])**2*.18; add(r,14*bar,pan=0)
# ---- space: simple stereo reverb (feedback delay network-ish via convolution with decaying noise)
ir_n=int(1.8*SR); ir=rng.standard_normal((2,ir_n))*np.exp(-t(ir_n)*3.2); ir[:, :int(.02*SR)]=0
wetL=ss.fftconvolve(L, ir[0])[:N]*.012; wetR=ss.fftconvolve(R, ir[1])[:N]*.012
L+=hp(wetL,300); R+=hp(wetR,300)
# seamless loop: fold the tail of the reverb back to the start
mix=np.stack([L,R],1); mix=np.tanh(mix*1.1)/1.1
mix/=np.max(np.abs(mix))*1.05
sf.write('/tmp/mus/theme.wav', mix, SR)
print('seconds', N/SR)
