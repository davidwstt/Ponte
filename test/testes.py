# Testes da ponte no PC: quedas, retomada, zip/zip64, hashes. Uso: python testes.py <pasta-temporaria>
import os,sys,random,socket,struct,subprocess,threading,time,zipfile,hashlib,shutil,re
from concurrent.futures import ThreadPoolExecutor
here=os.path.dirname(os.path.abspath(__file__)); T=os.path.abspath(sys.argv[1]); PC=T+'/pc'
BIG='--grande' in sys.argv
shutil.rmtree(T,ignore_errors=True); os.makedirs(PC)
rnd=random.Random(7); MB=1<<20
def noise(n): return rnd.randbytes(n)
def text(n):
    w=[noise(rnd.randint(3,40)) for _ in range(3000)]; o=bytearray()
    while len(o)<n: o+=rnd.choice(w)+bytes([rnd.randrange(256)])
    return bytes(o[:n])
def sha(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        while b:=f.read(4*MB): h.update(b)
    return h.hexdigest()
files={'switch/jogo/jogo.nro':noise(3*MB),'switch/jogo/dados.bin':text(60*MB),'switch/jogo/solto.pak':noise(40*MB),'switch/jogo/ação ç.txt':b'ol\xc3\xa1','switch/jogo/vazio':b''}
for i in range(300): files[f'switch/jogo/peq/{i:03}.dat']=text(rnd.randrange(0,30000))
def mk(name,prefix='',extra={}):
    with zipfile.ZipFile(PC+'/'+name,'w',zipfile.ZIP_DEFLATED,compresslevel=1) as z:
        z.writestr(prefix+'switch/',b'')
        for k,v in files.items(): z.writestr(prefix+k,v,zipfile.ZIP_STORED if k.endswith('.pak') else zipfile.ZIP_DEFLATED)
        for k,v in extra.items(): z.writestr(k,v)
mk('porte.zip'); mk('embrulho.zip','Meu Porte/COPIAR_PARA_O_SD/',{'LEIA-ME.txt':b'oi'})
def one(name,items):
    with zipfile.ZipFile(PC+'/'+name,'w') as z:
        for k,v in items: z.writestr(k,v)
one('mau.zip',[('switch/../../fora.txt',b'x')]); one('nintendo.zip',[('switch/a',b'x'),('Nintendo/save',b'x')])
b=bytearray(open(PC+'/porte.zip','rb').read()); b[len(b)//2]^=0x55; open(PC+'/podre.zip','wb').write(b)
open(PC+'/cortado.zip','wb').write(b[:len(b)//2])
open(PC+'/app.nro','wb').write(noise(5*MB)); open(PC+'/filme.bin','wb').write(noise(80*MB))
os.makedirs(PC+'/pasta/sub/vazia'); 
for i in range(20): open(PC+f'/pasta/sub/{i}.bin','wb').write(noise(rnd.randrange(300000)))
# NSP de mentira
def nsp(name,ncas,tik=False,break_=False):
    ent=[]; infos=b''
    for d,t in ncas:
        h=hashlib.sha256(d).digest(); infos+=h+h[:16]+struct.pack('<IBBBB',len(d),0,0,t,0); ent.append((h[:16].hex()+'.nca',d))
    m=struct.pack('<QIBBHHHBBBBII',0x0500000000001000,0,0x80,0,16,len(ncas),0,0,0,0,0,0,0)+bytes(16)+infos+bytes(32)
    h=hashlib.sha256(m).digest(); ent.append((h[:16].hex()+'.cnmt.nca',m))
    if break_: ent[0]=(ent[0][0],ent[0][1][:-1]+b'!!'[:1])
    if tik: ent.append(('00.tik',b't'*700))
    st=b''; tb=b''; off=0
    for n,d in ent: tb+=struct.pack('<QQII',off,len(d),len(st),0); st+=n.encode()+b'\0'; off+=len(d)
    open(PC+'/'+name,'wb').write(b'PFS0'+struct.pack('<III',len(ent),len(st),0)+tb+st+b''.join(d for _,d in ent))
A,B=noise(50*MB),noise(9*MB)
nsp('homebrew.nsp',[(A,1),(B,3)]); nsp('ticket.nsp',[(B,1)],tik=True); nsp('estragado.nsp',[(B,1)],break_=True)

class Server:
    def __init__(s,root=PC): s.port=free(); s.root=root; s.start()
    def start(s):
        s.p=subprocess.Popen([*os.environ.get('SERVIDOR',here+'/ServidorTeste.exe').split('|'),s.root,str(s.port)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        while b'PRONTO' not in s.p.stdout.readline(): pass
        threading.Thread(target=lambda:s.p.stdout.read(),daemon=True).start()
    def kill(s): s.p.kill(); s.p.wait()
def free():
    x=socket.socket(); x.bind(('127.0.0.1',0)); p=x.getsockname()[1]; x.close(); return p
class Chaos:
    """proxy FTP que corta os dados a cada N bytes; mode: rst, fin (fecha educado) ou mudo (para sem avisar)"""
    def __init__(s,up,every,mode,cuts=10**9):
        s.up,s.every,s.mode,s.cuts=up,every,mode,cuts; s.n=0; s.l=socket.create_server(('127.0.0.1',0)); s.port=s.l.getsockname()[1]
        threading.Thread(target=s.run,args=(s.l,None),daemon=True).start()
    def run(s,l,up):
        while True:
            try: c,_=l.accept()
            except OSError: return
            threading.Thread(target=s.ctl if up is None else s.data,args=(c,up),daemon=True).start()
            if up is not None: l.close(); return
    def pump(s,a,b):
        try:
            while d:=a.recv(65536): b.sendall(d)
        except OSError: pass
        for x in (a,b):
            try: x.shutdown(2)
            except OSError: pass
    def ctl(s,c,_):
        try: u=socket.create_connection(('127.0.0.1',s.up))
        except OSError: c.close(); return
        threading.Thread(target=s.pump,args=(c,u),daemon=True).start()
        f=u.makefile('rb')
        try:
            for line in f:
                m=re.match(rb'227 .*\((\d+),(\d+),(\d+),(\d+),(\d+),(\d+)\)',line)
                if m:
                    p=int(m[5])*256+int(m[6]); l=socket.create_server(('127.0.0.1',0)); q=l.getsockname()[1]
                    threading.Thread(target=s.run,args=(l,p),daemon=True).start(); line=b'227 ok (127,0,0,1,%d,%d)\r\n'%(q>>8,q&255)
                c.sendall(line)
        except OSError: pass
        c.close()
    def data(s,c,p):
        u=socket.create_connection(('127.0.0.1',p)); left=rnd.randrange(s.every//2,s.every*3//2)
        try:
            while d:=u.recv(65536):
                if s.n<s.cuts and left<len(d):
                    s.n+=1; c.sendall(d[:left])
                    if s.mode=='mudo': time.sleep(40)
                    if s.mode=='rst': c.setsockopt(socket.SOL_SOCKET,socket.SO_LINGER,struct.pack('hh',1,0))
                    c.close(); u.close(); return
                left-=len(d); c.sendall(d)
        except OSError: pass
        c.close(); u.close()
class Lento(Chaos):
    """rede com atraso: cada conexão fica presa em 4 MB/s, como no Wi-Fi do Switch"""
    def __init__(s,up): super().__init__(up,10**12,'rst')
    def data(s,c,p):
        u=socket.create_connection(('127.0.0.1',p)); t0=time.time(); n=0
        try:
            while d:=u.recv(65536):
                n+=len(d); c.sendall(d); w=n/4e6-(time.time()-t0)
                if w>0: time.sleep(w)
        except OSError: pass
        c.close(); u.close()
def go(port,sd,item,*o):
    os.makedirs(T+'/'+sd,exist_ok=True)
    r=subprocess.run([here+'/teste.exe',str(port),T+'/'+sd,item,*map(str,o)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=900)
    return r.returncode,r.stdout.decode('utf-8','replace')
def tree(d): return {os.path.relpath(os.path.join(a,f),d).replace('\\','/') for a,_,fs in os.walk(d) for f in fs if '/switch/ponte/' not in (a+'/').replace('\\','/')}
def okfiles(sd,fs=files):
    d=T+'/'+sd; assert tree(d)==set(fs),(tree(d)^set(fs)); 
    for k,v in fs.items(): assert open(d+'/'+k,'rb').read()==v,k
    e=d+'/switch/ponte/estado'; assert not os.path.isdir(e) or not os.listdir(e),os.listdir(e)
def want(r,code): assert r[0]==code,(r[0],r[1][-1500:])
def num(o,k): return int(re.search(k+r'=(\d+)',o)[1])
S=Server(); tests=[]
def t(f): tests.append(f); return f
@t
def zip_simples(): r=go(S.port,'s1','/porte.zip'); want(r,0); okfiles('s1'); return r[1].split('\n')[-2]
@t
def zip_com_pastas_em_volta(): r=go(S.port,'s2','/embrulho.zip'); want(r,0); okfiles('s2'); assert '1 arquivo(s) fora' in r[1]
@t
def zip_quedas_rst():
    c=Chaos(S.port,2*MB,'rst'); r=go(c.port,'s3','/porte.zip'); want(r,0); okfiles('s3'); assert c.n>10 and 1<=num(r[1],'quedas')<=c.n,(c.n,num(r[1],'quedas')); return r[1].split('\n')[-2]
@t
def zip_quedas_fin():
    c=Chaos(S.port,3*MB,'fin'); r=go(c.port,'s4','/porte.zip'); want(r,0); okfiles('s4'); assert c.n>5 and 1<=num(r[1],'quedas')<=c.n,(c.n,num(r[1],'quedas'))
@t
def rede_muda_sem_avisar(): r=go(Chaos(S.port,(3 if 'SERVIDOR' in os.environ else 20)*MB,'mudo',1).port,'s5','/porte.zip'); want(r,0); okfiles('s5'); assert num(r[1],'quedas')==1
@t
def app_morto_varias_vezes():
    n=0; size=os.path.getsize(PC+'/porte.zip'); total=0
    while True:
        r=go(S.port,'s6','/porte.zip','--ponto',2*MB,'--matar',rnd.randrange(30*MB,60*MB)); n+=1
        m=re.search(r'MORRI em (\d+)',r[1]); total+=int(m[1]) if m else num(r[1],'recebidos')
        if r[0]!=99: break
        assert n<40,r[1][-600:]
    want(r,0); okfiles('s6'); assert n>2,n; return f'{n} aberturas, baixou {total/size:.2f}x o tamanho'
@t
def parar_e_continuar():
    r=go(S.port,'s7','/porte.zip','--ponto',4*MB,'--parar',30*MB); want(r,3); r=go(S.port,'s7','/porte.zip'); want(r,0); assert 'continuando=1' in r[1]; okfiles('s7')
@t
def pc_fechado_e_reaberto():
    s=Server(); c=Chaos(s.port,10**12,'rst')
    def k(): time.sleep(.25); s.kill(); time.sleep(4); s.start()
    threading.Thread(target=k).start(); r=go(s.port,'s8','/filme.bin'); s.kill(); want(r,0); assert sha(PC+'/filme.bin')==sha(T+'/s8/Downloads/filme.bin'); return r[1].split('\n')[-2]
@t
def arquivo_com_quedas():
    r=go(Chaos(S.port,5*MB,'rst').port,'s9','/filme.bin'); want(r,0); assert sha(PC+'/filme.bin')==sha(T+'/s9/Downloads/filme.bin') and num(r[1],'sem_crc')==(1 if 'SERVIDOR' in os.environ else 0)
@t
def arquivo_morto_no_meio():
    want(go(S.port,'s10','/filme.bin','--ponto',4*MB,'--matar',60*MB),99); r=go(S.port,'s10','/filme.bin'); want(r,0); assert sha(PC+'/filme.bin')==sha(T+'/s10/Downloads/filme.bin'); assert num(r[1],'recebidos')<60*MB,r[1]
@t
def nro_vai_para_switch(): want(go(S.port,'s11','/app.nro'),0); assert sha(PC+'/app.nro')==sha(T+'/s11/switch/app.nro')
@t
def pasta_inteira():
    want(go(Chaos(S.port,MB,'rst').port,'s12','/pasta'),0)
    for i in range(20): assert sha(PC+f'/pasta/sub/{i}.bin')==sha(T+f'/s12/Downloads/pasta/sub/{i}.bin')
    assert os.path.isdir(T+'/s12/Downloads/pasta/sub/vazia')
@t
def nunca_troca_sem_perguntar():
    p=T+'/s13/switch/jogo/jogo.nro'; os.makedirs(os.path.dirname(p)); open(p,'wb').write(b'antigo')
    want(go(S.port,'s13','/porte.zip'),5); assert open(p,'rb').read()==b'antigo'
    want(go(S.port,'s13','/porte.zip','--pular'),0); assert open(p,'rb').read()==b'antigo'
    want(go(S.port,'s13','/porte.zip','--trocar'),0); okfiles('s13')
@t
def zips_maus():
    for z,m in (('mau','não aceita'),('nintendo','Nintendo'),('cortado','estragado')): r=go(S.port,'s14','/'+z+'.zip'); want(r,4); assert m in r[1],r[1]
    assert not os.path.exists(T+'/fora.txt'); assert not tree(T+'/s14')
@t
def zip_podre():
    r=go(S.port,'s15','/podre.zip'); want(r,4); assert not any(f.endswith('.ponte') and False for f in tree(T+'/s15'))
    for f in tree(T+'/s15'):
        if not f.endswith('.ponte'): assert open(T+'/s15/'+f,'rb').read()==files[f],f
    go(S.port,'s15','/x','--esquecer'); assert not any(f.endswith('.ponte') for f in tree(T+'/s15'))
@t
def sem_espaco(): want(go(S.port,'s16','/porte.zip','--livre',50*MB),6); assert not tree(T+'/s16')
@t
def mudou_no_pc():
    shutil.copy(PC+'/filme.bin',PC+'/muda.bin'); want(go(S.port,'s17','/muda.bin','--ponto',4*MB,'--parar',20*MB),3)
    open(PC+'/muda.bin','ab').write(b'x'); r=go(S.port,'s17','/muda.bin'); want(r,0); assert sha(PC+'/muda.bin')==sha(T+'/s17/Downloads/muda.bin')
def nand(sd): return sorted(os.listdir(T+f'/{sd}/nand/reg')),os.listdir(T+f'/{sd}/nand/ph'),os.listdir(T+f'/{sd}/nand/db')
@t
def nsp_instala_com_quedas():
    want(go(Chaos(S.port,4*MB,'rst').port,'n1','/homebrew.nsp'),0); a,b,c=nand('n1'); assert len(a)==3 and not b and len(c)==1
    for x in a: assert sha(T+'/n1/nand/reg/'+x)[:32]==x
    r=go(S.port,'n1','/homebrew.nsp'); want(r,4); assert 'já está instalado' in r[1]; assert nand('n1')==(a,b,c)
@t
def nsp_morto_e_continua():
    want(go(S.port,'n2','/homebrew.nsp','--ponto',4*MB,'--matar',50*MB),99); r=go(S.port,'n2','/homebrew.nsp'); want(r,0); a,b,c=nand('n2')
    for x in a: assert sha(T+'/n2/nand/reg/'+x)[:32]==x
    assert len(a)==3 and not b and len(c)==1 and num(r[1],'recebidos')<45*MB,r[1]
@t
def quatro_conexoes_sao_mais_rapidas():
    if 'SERVIDOR' not in os.environ: return 'servidor antigo: uma conexão'
    r=go(Lento(S.port).port,'v1','/filme.bin'); want(r,0); assert sha(PC+'/filme.bin')==sha(T+'/v1/Downloads/filme.bin'); ms=num(r[1],'ms'); v=os.path.getsize(PC+'/filme.bin')/ms/1000
    assert v>9,v; return f'cada conexão presa em 4 MB/s, total {v:.1f} MB/s'
@t
def nsp_maus():
    r=go(S.port,'n3','/ticket.nsp'); want(r,4); assert 'ticket' in r[1]
    r=go(S.port,'n3','/estragado.nsp'); want(r,4); assert nand('n3')==([],[],[]),nand('n3')
def grande():
    p=PC+'/grande.zip'; blk=text(16*MB)
    with zipfile.ZipFile(p,'w',zipfile.ZIP_DEFLATED,compresslevel=1) as z:
        for nm,ct in (('switch/g/solto.bin',zipfile.ZIP_STORED),('switch/g/apertado.bin',zipfile.ZIP_DEFLATED)):
            zi=zipfile.ZipInfo(nm); zi.compress_type=ct
            with z.open(zi,'w',force_zip64=True) as f:
                for i in range(280): f.write(struct.pack('<Q',i)+blk[8:])
    h=hashlib.sha256()
    for i in range(280): h.update(struct.pack('<Q',i)+blk[8:])
    n=1; r=go(Chaos(S.port,700*MB,'rst').port,'g1','/grande.zip','--matar',1500*MB)
    while r[0]==99: r=go(Chaos(S.port,700*MB,'rst').port,'g1','/grande.zip','--matar',4000*MB); n+=1
    want(r,0)
    for x in ('solto','apertado'): q=T+f'/g1/switch/g/{x}.bin'; assert os.path.getsize(q)>2**32 and sha(q)==h.hexdigest(),x
    return f'{os.path.getsize(p)/2**30:.1f} GB no zip, {n} aberturas'
if BIG: tests=[grande]
def run(f):
    t0=time.time()
    try: x=f(); return True,f'OK    {f.__name__} ({time.time()-t0:.1f}s) {x or ""}'
    except Exception as e: return False,f'FALHA {f.__name__}: {type(e).__name__} {e}'
with ThreadPoolExecutor(6) as ex: res=list(ex.map(run,tests))
S.kill()
for _,m in res: print(m.encode('ascii','replace').decode())
print('TODOS PASSARAM' if all(a for a,_ in res) else 'HOUVE FALHA'); sys.exit(not all(a for a,_ in res))
