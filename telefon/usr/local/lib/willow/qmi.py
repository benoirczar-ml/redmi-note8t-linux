# wspolne: klient QMI przez QRTR
import socket,struct,subprocess,time
T=lambda k,d:struct.pack('<BH',k,len(d))+d
def rozb(d):
    r={}; p=7
    while p+3<=len(d): k,n=struct.unpack('<BH',d[p:p+3]); r[k]=d[p+3:p+3+n]; p+=3+n
    return r
class Q:
    def __init__(s,u):
        l=[x.split() for x in subprocess.run(['qrtr-lookup'],capture_output=True,text=True).stdout.splitlines()]
        s.a=[(int(x[3]),int(x[4])) for x in l if x and x[0]==str(u)][0]; s.s=socket.socket(42,socket.SOCK_DGRAM); s.t=0; s.zd=[]
    def __call__(s,m,tl=b'',sek=30):
        s.t+=1; s.s.sendto(struct.pack('<BHHH',0,s.t,m,len(tl))+tl,s.a); k=time.time()+sek
        while time.time()<k:
            s.s.settimeout(max(.1,k-time.time())); d,_=s.s.recvfrom(65536); ty,x,mm,_n=struct.unpack('<BHHH',d[:7])
            if ty==2 and x==s.t: r=rozb(d); r['w']=struct.unpack('<HH',r[2]); return r
            if ty==4: s.zd.append((mm,rozb(d)))
        raise TimeoutError
    def zdarzenie(s,sek):
        if s.zd: return s.zd.pop(0)
        s.s.settimeout(sek)
        try: d,_=s.s.recvfrom(65536)
        except TimeoutError: return None
        return struct.unpack('<BHHH',d[:7])[2],rozb(d)
