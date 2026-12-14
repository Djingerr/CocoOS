import numpy as np, wave, zipfile, os
SR=48000; rng=np.random.default_rng(3)
def T(d): return np.arange(int(d*SR))/SR
def f(m): return 440*2**((m-69)/12)
def filt(y,fn,pad=4096):
    N=len(y)+pad; fr=np.fft.rfftfreq(N,1/SR); return np.fft.irfft(np.fft.rfft(y,N)*fn(fr),N)
def lp(y,c,o=3): return filt(y,lambda fr:1/np.sqrt(1+(fr/c)**(2*o)))
def bp(y,fc,w): return filt(y,lambda fr:np.exp(-(np.log2((fr+1)/fc)/w)**2))
def norm(y): m=np.abs(y).max(); return y/m if m>0 else y
def att_env(t,a): return np.where(t<a,np.sin(np.pi/2*t/a)**2,1.)
def mix(ev):
    L=max(int(s*SR)+len(y) for s,y,g in ev); o=np.zeros(L)
    for s,y,g in ev: i=int(s*SR); o[i:i+len(y)]+=y*g
    return o
# ton mat de reference (meme recette que la version etouffee), avec option chorus
def tone(m,dec,att=.008,h2=.05,det=0.,sub=0.):
    fr=f(m); t=T(dec*6+att); e=att_env(t,att)*np.exp(-t/dec); y=0
    for c in ((0,) if det==0 else (-det,det)):
        g=fr*2**(c/1200); y=y+np.sin(2*np.pi*g*t)+h2*np.sin(4*np.pi*g*t)*np.exp(-t/(dec*.35))
    y=y/(1 if det==0 else 2)
    if sub: y=y+sub*np.sin(np.pi*fr*t)
    return y*e
def thump(f0,dec=.022):  # impact feutre, sans hauteur marquee
    t=T(dec*6); ph=2*np.pi*np.cumsum(f0*(1+.6*np.exp(-t/.004)))/SR
    felt=norm(lp(rng.standard_normal(len(t))*np.exp(-t/.004),700)[:len(t)])
    return np.sin(ph)*np.exp(-t/dec)+.15*felt
def brush(fc=600,d=.04):
    t=T(d); return norm(bp(rng.standard_normal(len(t)),fc,.7)[:len(t)]*(t/.006)*np.exp(1-t/.006))
def chord(ms,dec,att,strum=0.,det=4.,gains=None):
    gains=gains or [1]*len(ms); return mix([(i*strum,tone(m,dec,att,det=det),g) for i,(m,g) in enumerate(zip(ms,gains))])
def room(y,wet,length):
    n=int(length*SR); t=np.arange(n)/SR; out=[]
    for ch in range(2):
        ir=lp(rng.standard_normal(n)*np.exp(-t/(length/5)),2500)[:n]; ir[:int(.007*SR)]=0; ir/=np.sqrt((ir**2).sum())
        N=len(y)+n; out.append(np.pad(y,(0,n))+wet*np.fft.irfft(np.fft.rfft(y,N)*np.fft.rfft(ir,N),N))
    return np.stack(out,1)
def finish(y,peak,wet=.035,length=.15,cut=1400):
    s=room(lp(y,cut),wet,length); a=np.abs(s).max(1)
    s=s[:np.nonzero(a>a.max()*10**(-66/20))[0][-1]+int(.03*SR)]; s*=10**(peak/20)/np.abs(s).max()
    k=min(int(.02*SR),len(s)//4); s[-k:]*=np.linspace(1,0,k)[:,None]; s[:24]*=np.linspace(0,1,24)[:,None]; return s
PK={'01':-18,'02':-10,'04':-11,'10':-8}
# Re majeur, registres de la version mate : D4=62 A4=69 D5=74
V={}
# A. FEUTRE : presque plus de notes, des impacts doux comme un retour haptique
V['A_Feutre']=dict(cut=1100,room=(.025,.1),S={
 '01_deplacement':[(0,thump(230,.012),1)],
 '02_validation':[(0,thump(210,.018),.8),(.05,thump(280,.022),1),(.05,tone(74,.06),.12)],
 '03_retour':[(0,thump(260,.016),.8),(.05,thump(190,.022),1)],
 '04_erreur':[(0,thump(120,.03),1),(.12,thump(120,.035),.85)],
 '05_centre_ouverture':[(0,thump(200,.02),.9),(.03,tone(62,.12,att=.03),.18),(.03,tone(69,.12,att=.03),.12)],
 '06_centre_fermeture':[(0,thump(240,.016),.9),(.02,thump(170,.02),.6)],
 '07_micro_coupe':[(0,thump(250,.014),.8),(.06,thump(170,.02),1)],
 '08_micro_actif':[(0,thump(170,.014),.8),(.06,thump(250,.02),1)],
 '09_capture':[(0,thump(150,.02),1),(0,brush(900,.03),.25),(.06,thump(200,.015),.6)],
 '10_demarrage':[(0,thump(90,.06),1),(.18,chord([38,50,57,64,66],.9,.25,strum=.015),.6)],
})
# B. ACCORD : jamais de melodie, un seul geste harmonique par son
V['B_Accord']=dict(cut=1400,room=(.04,.18),S={
 '01_deplacement':[(0,tone(74,.012),.6),(0,thump(300,.008),.4)],
 '02_validation':[(0,chord([62,69],.07,.006,strum=.012),1)],
 '03_retour':[(0,chord([57,62],.06,.006,strum=.012),1)],
 '04_erreur':[(0,chord([50,51],.05,.01,det=0),1),(.12,chord([50,51],.06,.01,det=0),.8)],
 '05_centre_ouverture':[(0,chord([50,57,64,66],.12,.03,strum=.01),1)],
 '06_centre_fermeture':[(0,chord([50,57,64,66],.05,.008,strum=.006,gains=[1,.8,.6,.5]),.8)],
 '07_micro_coupe':[(0,chord([59,66],.05,.006),1)],
 '08_micro_actif':[(0,chord([62,69],.06,.006),1)],
 '09_capture':[(0,thump(160,.018),1),(.06,thump(210,.014),.6),(.06,chord([69,74],.05,.006),.25)],
 '10_demarrage':[(0,chord([26,38,45,52,54,57,62],1.1,.35,strum=.02,gains=[.5,1,.9,.8,.7,.6,.45]),1)],
})
# C. GRAVE : registre bas et poids, facon interface automobile haut de gamme
def g(m,dec,att=.015): return tone(m-12,dec*1.3,att,h2=.12,sub=.25)
V['C_Grave']=dict(cut=900,room=(.05,.22),S={
 '01_deplacement':[(0,g(74,.012,.006),1)],
 '02_validation':[(0,g(69,.03),.7),(.06,g(74,.06),1)],
 '03_retour':[(0,g(69,.03),.8),(.06,g(62,.05),.9)],
 '04_erreur':[(0,g(50,.04),1),(.12,g(50,.05),.8)],
 '05_centre_ouverture':[(0,g(62,.08,.03),.7),(.04,g(69,.08,.03),.6)],
 '06_centre_fermeture':[(0,g(69,.05),.7),(.04,g(62,.05),.6)],
 '07_micro_coupe':[(0,g(66,.025),.8),(.07,g(59,.04),1)],
 '08_micro_actif':[(0,g(59,.025),.8),(.07,g(66,.045),1)],
 '09_capture':[(0,thump(110,.025),1),(.06,thump(150,.02),.6)],
 '10_demarrage':[(0,thump(60,.08),.8),(.1,chord([38,45,50,57],1.2,.3,strum=.03),.7)],
})
# D. TEXTURE : la version mate + une matiere organique (frottement feutre) et un leger chorus
def t(m,dec,att=.008): return tone(m,dec,att,det=5)
V['D_Texture']=dict(cut=1400,room=(.04,.16),S={
 '01_deplacement':[(0,brush(700,.025),.6),(0,t(74,.01),.35)],
 '02_validation':[(0,brush(500),.35),(0,t(69,.04),.7),(.055,t(74,.065),1)],
 '03_retour':[(0,brush(400),.35),(0,t(69,.03),.8),(.05,t(62,.05),.9)],
 '04_erreur':[(0,brush(300),.3),(0,t(50,.035),1),(.11,t(50,.05),.8)],
 '05_centre_ouverture':[(0,brush(450,.12),.4),(.03,t(62,.09,.02),.7),(.06,t(69,.09,.02),.6)],
 '06_centre_fermeture':[(0,brush(450,.08),.35),(0,t(69,.045),.7),(.04,t(62,.045),.6)],
 '07_micro_coupe':[(0,brush(500),.3),(0,t(66,.022),.8),(.07,t(59,.035),1)],
 '08_micro_actif':[(0,brush(500),.3),(0,t(59,.022),.8),(.07,t(66,.045),1)],
 '09_capture':[(0,brush(900,.025),.8),(0,thump(150,.015),.6),(.06,brush(600,.035),.6),(.06,thump(190,.012),.4)],
 '10_demarrage':[(0,brush(250,.5),.35),(.15,chord([38,50,57,62,66],.8,.2,strum=.04),.7)],
})
def save(p,s):
    with wave.open(p,'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(s,-1,1)*32767).astype('<i2').tobytes())
order=['10_demarrage','01_deplacement','01_deplacement','01_deplacement','02_validation','05_centre_ouverture','07_micro_coupe','08_micro_actif','06_centre_fermeture','09_capture','04_erreur','03_retour']
z=zipfile.ZipFile('cocoos_mat_variantes.zip','w'); z.write('mat_variantes.py')
for name,v in V.items():
    os.makedirs(f'matvar/{name}',exist_ok=True); S={}
    for k,ev in v['S'].items():
        big=k[:2]=='10'; s=finish(mix(ev),PK.get(k[:2],-12),.12 if big else v['room'][0],.8 if big else v['room'][1],v['cut'])
        if big and len(s)>int(3.5*SR):
            s=s[:int(3.5*SR)].copy(); F=int(1.2*SR); s[-F:]*=(np.linspace(1,0,F)**2)[:,None]
        assert np.isfinite(s).all(); S[k]=s; save(f'matvar/{name}/{k}.wav',s); z.write(f'matvar/{name}/{k}.wav',f'{name}/{k}.wav')
    demo=[]
    for k in order: demo+=[S[k],np.zeros((int((.22 if k[:2]=='01' else .7)*SR),2))]
    save(f'mat_{name}.wav',np.concatenate(demo))
    print(name,'demarrage %.1fs'%(len(S['10_demarrage'])/SR))
z.close()
