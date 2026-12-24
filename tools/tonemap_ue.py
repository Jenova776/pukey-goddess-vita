"""FilmToneMap da UE 5 completo (AP1, glow, red modifier, blue correction 0,6, expand gamut 1) para uma cor linear."""
import sys, numpy as np
from tonemap_fit import film, srgb
AP1=np.array([[.713,.293],[.165,.83],[.128,.044]]); AP0=np.array([[.7347,.2653],[0,1],[.0001,-.077]]); W=np.array([.32168,.33767])
S=np.array([[.64,.33],[.3,.6],[.15,.06]]); D65=np.array([.3127,.329])
def xyz(p,w):
    f=lambda c:np.array([c[0]/c[1],1,(1-c[0]-c[1])/c[1]]); M=np.stack([f(c) for c in p],1); return M*np.linalg.solve(M,f(w)),f(w)
s,wd=xyz(S,D65); a1,wa=xyz(AP1,W); a0,_=xyz(AP0,W)
B=np.array([[.8951,.2664,-.1614],[-.7502,1.7135,.0367],[.0389,-.0685,1.0296]])
CA=np.linalg.inv(B)@np.diag(B@wa/(B@wd))@B
S_1=np.linalg.inv(a1)@CA@s; A1_0=np.linalg.inv(a0)@a1; Y=np.array([.2722287168,.6740817658,.0536895174])
WD=np.array([[.5441691,.2395926,.1666943],[.2394656,.7021530,.0583814],[-.0023439,.0361834,1.0552183]])
BC=np.array([[.9404372683,-.0183068787,.0778696104],[.0083786969,.8286599939,.1629613092],[.0005471261,-.0008833746,1.0003362486]])
def ue(c):
    c=S_1@np.asarray(c,float); l=c@Y; ch=c/l; d=((ch-1)**2).sum()
    ex=(1-2**(-4*d))*(1-2**(-4*l*l)); c=c+(np.linalg.inv(a1)@WD@np.linalg.inv(S_1)@c-c)*ex
    c=c+(BC@c-c)*.6
    ap0=A1_0@c; mx,mn=max(ap0.max(),1e-10),max(ap0.min(),1e-10); sat=(mx-mn)/max(mx,1e-2)
    r,g,b=ap0; ycc=(b+g+r+1.75*np.sqrt(max(b*(b-g)+g*(g-r)+r*(r-b),0)))/3
    x=(sat-.4)/.2; t=max(1-abs(x/2),0); sg=(1+np.sign(x)*(1-t*t))/2; gl=.05*sg
    ga=gl if ycc<=2/3*.08 else (0 if ycc>=.16 else gl*(.08/ycc-.5)); ap0=ap0*(1+ga)
    h=np.degrees(np.arctan2(np.sqrt(3)*(ap0[1]-ap0[2]),2*ap0[0]-ap0[1]-ap0[2]))
    hw=np.clip(1-abs(2*h/135),0,1); hw=(hw*hw*(3-2*hw))**2; ap0[0]+=hw*sat*(.03-ap0[0])*(1-.82)
    w=np.maximum(np.linalg.inv(A1_0)@ap0,0); l=w@Y; w=l+(w-l)*.96
    f=film(w); l=f@Y; f=l+(f-l)*.93; f=f+(np.linalg.inv(BC)@f-f)*.6
    return srgb(np.clip(np.linalg.inv(S_1)@f,0,1))
if __name__=='__main__':
    for n,c in {'partida':(68.33,16.64,43.61),'busca':(488.5,0,179.98),'event000':(6.83,1.66,4.36),'spot':(9.7,92.6,93)}.items():
        for e in (16,32): print(n,'1/%d'%e,np.round(ue(np.array(c)/e),3),'por canal',np.round(srgb(film(np.array(c)/e)),3))
