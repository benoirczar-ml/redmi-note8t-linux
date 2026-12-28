# avb_stopka.py WE WY : dopisuje do obrazu recovery metadane AVB (SHA256_RSA4096, klucz testowy) i stopke
import struct,hashlib,subprocess,sys,os
D=os.path.dirname(os.path.abspath(__file__))+'/'; KL=D+'klucz-testowy.pem'; PART=67108864
pad=lambda b,n:b+b'\0'*(-len(b)%n)
NAZWA=sys.argv[3] if len(sys.argv)>3 else 'recovery'
P1=bytes.fromhex('3031300d060960864801650304020105000420')
def sprawdz(d,nazwa):
    f=d[-64:]; assert f[:4]==b'AVBf',nazwa+': brak stopki'
    osz,vo,vs=struct.unpack('>3Q',f[12:36]); v=d[vo:vo+vs]; au,ax=struct.unpack('>2Q',v[12:28]); alg,ho,hs,so,ss,ko,ks,mo,ms,do,ds,rb,fl,rl=struct.unpack('>I11QII',v[28:128])
    A=v[256:256+au]; X=v[256+au:256+au+ax]; h=hashlib.sha256(v[:256]+X).digest(); k=X[ko:ko+ks]; bits=struct.unpack('>I',k[:4])[0]; n=int.from_bytes(k[8:8+bits//8],'big')
    em=pow(int.from_bytes(A[so:so+ss],'big'),65537,n).to_bytes(bits//8,'big'); pod=em==b'\0\1'+b'\xff'*(bits//8-3-len(P1)-32)+b'\0'+P1+h
    i=do;hd=None
    while i<do+ds:
        t,nb=struct.unpack('>2Q',X[i:i+16]); e=X[i+16:i+16+nb]
        if t==2:
            sz=struct.unpack('>Q',e[:8])[0]; pl,sl,dl=struct.unpack('>3I',e[40:52]); q=e[116:]; hd=(q[:pl].decode(),hashlib.sha256(q[pl:pl+sl]+d[:sz]).digest()==q[pl+sl:pl+sl+dl])
        i+=16+nb
    print('%-9s alg %d skrot naglowka %s, podpis %s, skrot obrazu %s, rollback %d, flagi %d'%(nazwa,alg,A[ho:ho+hs]==h,pod,hd,rb,fl)); return rb,pod and hd and hd[1]
def dodaj(d,rb):
    if not os.path.exists(KL): subprocess.run(['openssl','genrsa','-out',KL,'4096'],check=True,capture_output=True); os.chmod(KL,0o600)
    n=int(subprocess.run(['openssl','rsa','-in',KL,'-noout','-modulus'],capture_output=True,text=True,check=True).stdout.split('=')[1],16)
    key=struct.pack('>2I',4096,(-pow(n,-1,2**32))%2**32)+n.to_bytes(512,'big')+pow(2,8192,n).to_bytes(512,'big')
    salt=hashlib.sha256(b'willow').digest(); dig=hashlib.sha256(salt+d).digest(); nm=NAZWA.encode()
    b=struct.pack('>Q32s4I60s',len(d),b'sha256',len(nm),32,32,0,b'')+nm+salt+dig; b=pad(b,8); desc=struct.pack('>2Q',2,len(b))+b
    aux=pad(desc+key,64); H=b'AVB0'+struct.pack('>2I2QI10QQII48s80s',1,0,576,len(aux),2,0,32,32,512,len(desc),1032,len(desc)+1032,0,0,len(desc),rb,0,0,b'avbtool 1.1.0',b'')
    assert len(H)==256; h=hashlib.sha256(H+aux).digest(); s=subprocess.run(['openssl','dgst','-sha256','-sign',KL],input=H+aux,capture_output=True,check=True).stdout
    v=H+pad(h+s,64)+aux; o=pad(d,4096); assert len(o)+len(v)+4096<PART
    return o+v+b'\0'*(PART-64-len(o)-len(v))+b'AVBf'+struct.pack('>2I3Q28s',1,0,len(d),len(o),len(v),b'')
if __name__=='__main__':
    d=dodaj(open(sys.argv[1],'rb').read(),1); _,ok=sprawdz(d,'obraz'); assert ok; open(sys.argv[2],'wb').write(d); print('zapisano',sys.argv[2],len(d))
