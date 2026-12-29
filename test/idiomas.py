# confere as traduções: todo texto usado existe na tabela, e os %s/%d batem nos 5 idiomas
import re,glob,os,sys
os.chdir(os.path.dirname(os.path.abspath(__file__))+'/..'); S=r'"((?:[^"\\]|\\.)*)"'
t=open('core/i18n.cpp',encoding='utf-8').read(); t=t[t.index('Rows[]'):t.index('const char* T(')]
rows=[re.findall(S,m) for m in re.findall(r'\{((?:'+S+r',?\s*){5})\}',t) for m in [m[0]]]; keys={r[0] for r in rows}; bad=0
for r in rows:
    f=[re.findall(r'%(?:%|[-.0-9]*[a-z])',x) for x in r]
    if len(r)!=5 or any(x!=f[0] for x in f) or not all(r): print('formato:',r); bad+=1
used=set()
for p in glob.glob('core/*.cpp')+glob.glob('app/*.cpp'):
    if 'i18n' in p: continue
    s=open(p,encoding='utf-8').read(); used|=set(re.findall(r'\b(?:T|tr)\((?:std::string\()?'+S,s))
    if p.endswith('ui.cpp'): used|={x for x in re.findall(S,s) if re.search('[a-zà-ú]{3}',x) and not re.search(r'^[/.]|lang|ftp:|youtube|Davidwstt|^\.(zip|nsp|nro)|\.h$|%d (h|min)|%02d|ZL:|^192|^Zip$|^App$',x) and x not in('Ponte','Atualização: %s','Versão nova no site: %s (esta é a %s).','Atualizada para a %s.','A pasta mudou no PC: lista atualizada.') and 'ocultar=' not in x and 'pular=' not in x}
for u in sorted(used-keys):
    print('falta:',u); bad+=1
print(len(rows),'textos,',len(used),'usados'); print('OK' if not bad else 'FALHA'); sys.exit(bad>0)
