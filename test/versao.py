# escreve o versao.txt que os Pontes já instalados leem: versão, SHA-256 e tamanho do ponte.nro
import hashlib,os,re
os.chdir(os.path.dirname(os.path.abspath(__file__))+'/..')
v=re.search(r'PONTE_VERSION "(.+)"',open('core/versao.h',encoding='utf-8').read())[1]; d=open('ponte.nro','rb').read()
assert d[16:20]==b'NRO0' and b'Ponte '+v.encode()+b',' in d,'compile de novo: o ponte.nro não é da versão '+v
open('versao.txt','w',newline='\n').write(f'{v}\n{hashlib.sha256(d).hexdigest()}\n{len(d)}\n'); print(v,len(d))
