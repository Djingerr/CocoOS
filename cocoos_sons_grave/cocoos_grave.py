import numpy as np, wave, zipfile, os
exec(open('mat_variantes.py').read().split('PK=')[0])   # outils de la version mate
def g(m,dec,att=.015): return tone(m-12,dec*1.3,att,h2=.12,sub=.25)
def gch(ms,dec,att,strum=0.,gains=None):
    gains=gains or [1]*len(ms); return mix([(i*strum,g(m,dec,att),gg) for i,(m,gg) in enumerate(zip(ms,gains))])
def gl(m0,m1,dec,att=.015,tau=.04):  # ton grave qui glisse d'une note a l'autre
    t=T(dec*1.3*6+att); f0,f1=f(m0-12),f(m1-12); fr=f0*(f1/f0)**(1-np.exp(-t/tau)); ph=2*np.pi*np.cumsum(fr)/SR
    return (np.sin(ph)+.12*np.sin(2*ph)*np.exp(-t/(dec*.45))+.25*np.sin(ph/2))*att_env(t,att)*np.exp(-t/(dec*1.3))
# nom: (declencheur, evenements, crete dB, demarrage-type?)
L={
# --- Systeme
'sys_demarrage':('Allumage, cale sur l animation de boot',[(0,thump(60,.08),.8),(.1,chord([38,45,50,57],1.2,.3,strum=.03),.7)],-8),
'sys_extinction':('Extinction complete',[(0,gch([69,62,57,50],.35,.04,strum=.07,gains=[.6,.7,.8,.9]),1),(.25,thump(60,.06),.5)],-10),
'sys_veille':('Appui court sur alimentation, mise en veille',[(0,g(69,.05,.01),.8),(.08,g(62,.1,.01),.8)],-13),
'sys_reveil':('Sortie de veille',[(0,g(62,.04,.015),.7),(.07,g(69,.09,.015),.9)],-12),
'sys_notification':('Notification generique',[(0,gch([66,74],.09,.015,strum=.03),1)],-12),
'sys_batterie_faible':('Batterie sous 15 %, puis 5 %',[(0,g(54,.04,.01),1),(.16,g(54,.045,.01),.7)],-12),
'sys_charge_branchee':('Chargeur connecte',[(0,thump(90,.03),.8),(.04,gch([62,69],.12,.03),.6)],-12),
'sys_capture':('Capture d ecran (en jeu ou menu)',[(0,thump(110,.025),1),(.06,thump(150,.02),.6)],-11),
# --- Navigation
'nav_deplacement':('Deplacement d un element (carrousel, listes)',[(0,g(74,.012,.006),1)],-18),
'nav_deplacement_rapide':('Defilement maintenu (repetition auto)',[(0,g(74,.008,.004),1)],-23),
'nav_butee':('Bout de liste atteint',[(0,thump(100,.02),1),(0,g(62,.01,.004),.3)],-17),
'nav_onglet':('Changement de section (L1/R1)',[(0,g(69,.012,.005),.7),(.035,g(74,.014,.005),.8)],-16),
'nav_validation':('A / validation',[(0,g(69,.03),.7),(.06,g(74,.06),1)],-10),
'nav_retour':('B / retour',[(0,g(69,.03),.8),(.06,g(62,.05),.9)],-12),
'nav_erreur':('Action impossible',[(0,g(50,.04),1),(.12,g(50,.05),.8)],-11),
'nav_fiche_ouverture':('Fleche bas : ouverture de la fiche jeu',[(0,gl(74,69,.08,.02),1)],-13),
'nav_fiche_fermeture':('Fermeture de la fiche jeu',[(0,gl(69,74,.05,.008),1)],-14),
# --- Reglages
'reg_toggle_on':('Interrupteur active',[(0,thump(160,.012),.6),(0,g(74,.02,.004),.7)],-15),
'reg_toggle_off':('Interrupteur desactive',[(0,thump(130,.012),.6),(0,g(69,.02,.004),.6)],-15),
'reg_curseur_cran':('Cran d un curseur (luminosite...)',[(0,thump(200,.006),1),(0,g(81,.006,.002),.3)],-20),
'reg_volume_cran':('Boutons de volume, un cran (hauteur reglable dans le code)',[(0,g(74,.018,.004),1),(0,thump(180,.008),.5)],-15),
'reg_clavier_touche':('Touche du clavier virtuel',[(0,thump(260,.007),1),(0,brush(800,.012),.15)],-22),
'reg_clavier_effacer':('Effacement clavier virtuel',[(0,thump(190,.008),1)],-22),
# --- Jeu et stream
'jeu_lancement':('Lancement d un jeu (son signature)',[(0,thump(70,.06),.9),(.05,gch([50,57,62,69],.25,.12,strum=.04),.7)],-9),
'jeu_connexion_etablie':('Stream connecte, image prete',[(0,gch([62,69,74],.07,.01,strum=.02),1)],-12),
'jeu_connexion_perdue':('Coupure du stream',[(0,gl(62,57,.08,.01),1),(.13,g(50,.06),.6)],-11),
'jeu_reconnexion':('Stream retabli',[(0,g(57,.03),.6),(.06,gch([62,69],.08,.01),1)],-12),
'jeu_retour_au_jeu':('Fermeture du menu, retour au stream',[(0,thump(120,.02),.7),(0,g(62,.06,.008),.8)],-14),
'jeu_quitter':('Quitter le jeu',[(0,gch([69,62],.08,.01,strum=.05),1),(.05,thump(90,.03),.6)],-11),
'cc_ouverture':('Ouverture du centre de controle',[(0,g(62,.08,.03),.7),(.04,g(69,.08,.03),.6)],-12),
'cc_fermeture':('Fermeture du centre de controle',[(0,g(69,.05),.7),(.04,g(62,.05),.6)],-12),
'cc_mixeur_ouverture':('Appui long tuile Volume, plongee vers le mixeur',[(0,gl(69,62,.1,.03),1),(.12,thump(110,.02),.4)],-13),
'cc_mixeur_fermeture':('Sortie du mixeur',[(0,gl(62,69,.05,.01),1)],-14),
'micro_coupe':('Micro coupe',[(0,g(66,.025),.8),(.07,g(59,.04),1)],-12),
'micro_actif':('Micro reactive',[(0,g(59,.025),.8),(.07,g(66,.045),1)],-12),
# --- Peripheriques et salon
'salon_bascule_tv':('Bascule en mode salon (ecran console vers TV)',[(0,thump(60,.08),.8),(.05,gch([38,45,50,57,62],.4,.2,strum=.05),.7)],-9),
'manette_connectee':('Manette connectee',[(0,thump(140,.015),.8),(.05,g(66,.03),.7),(.1,g(74,.05),.9)],-12),
'manette_deconnectee':('Manette deconnectee',[(0,thump(140,.015),.8),(.05,g(74,.03),.7),(.1,g(66,.05),.9)],-12),
}
LONG={'sys_demarrage':3.5,'sys_extinction':2.5,'jeu_lancement':2.0,'salon_bascule_tv':2.5}
def save(p,s):
    with wave.open(p,'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(s,-1,1)*32767).astype('<i2').tobytes())
os.makedirs('grave',exist_ok=True); S={}; rows=[]
for k,(trig,ev,pk) in L.items():
    big=k in LONG; s=finish(mix(ev),pk,.12 if big else .05,.8 if big else .22,900)
    if big and len(s)>int(LONG[k]*SR):
        s=s[:int(LONG[k]*SR)].copy(); F=int(.8*SR); s[-F:]*=(np.linspace(1,0,F)**2)[:,None]
    assert np.isfinite(s).all(); S[k]=s; save(f'grave/{k}.wav',s); rows.append(f'| `{k}.wav` | {trig} | {len(s)/SR:.2f} s | {pk} dBFS |')
gap=lambda d:np.zeros((int(d*SR),2))
def demo(seq,name):
    out=[]
    for k,d in seq: out+=[S[k],gap(d)]
    save(name,np.concatenate(out))
# parcours type d une session
P=[('sys_demarrage',.5)]+[('nav_deplacement',.18)]*4+[('nav_butee',.6),('nav_onglet',.5),('nav_deplacement',.4),('nav_fiche_ouverture',.6),('nav_deplacement',.4),
 ('nav_validation',.3),('jeu_lancement',.4),('jeu_connexion_etablie',1.2),('cc_ouverture',.5),('nav_deplacement',.25),('micro_coupe',.6),('micro_actif',.6),
 ('cc_mixeur_ouverture',.4)]+[('reg_volume_cran',.12)]*4+[('cc_mixeur_fermeture',.4),('cc_fermeture',.3),('jeu_retour_au_jeu',1.),('sys_capture',1.),
 ('sys_notification',1.),('jeu_connexion_perdue',.9),('jeu_reconnexion',1.),('cc_ouverture',.4),('jeu_quitter',.8),('nav_fiche_fermeture',.6),('sys_veille',1.2),('sys_reveil',1.)]
demo(P,'cocoos_grave_parcours.wav')
demo([(k,.6) for k in L],'cocoos_grave_catalogue.wav')
md="# CocoOS : sons, style Mat C Grave\n\n48 kHz, stéréo, 16 bits. Ordre du catalogue = ordre du tableau.\n\n| Fichier | Déclencheur | Durée | Crête |\n|---|---|---|---|\n"+"\n".join(rows)+"\n"
open('SONS.md','w').write(md)
with zipfile.ZipFile('cocoos_sons_grave.zip','w') as z:
    for k in L: z.write(f'grave/{k}.wav',f'sons/{k}.wav')
    z.write('SONS.md'); z.write('cocoos_grave.py'); z.write('mat_variantes.py')
print(len(L),'sons'); print(md)
