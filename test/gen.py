# id -> argument cells, from the independent signatures in ragetools/vi-natives
import re,sys,glob
ids=dict((int(i,16),n) for n,i in re.findall(r'NATIVE\((\w+), (0x\w+)\)',open(sys.argv[1]).read()))
extra={0xED8319C0EA379FEC:2} # TASK_BOAT_MISSION takes one more vector than its signature says (ViceHook's docs/DRIVING.md)
seen={}
for f in glob.glob(sys.argv[2]+'/natives/*/*.md'):
    t=open(f,encoding='utf8').read()
    m=re.search(r'// (0x[0-9A-Fa-f]{16})\n(.+?)\((.*?)\);',t)
    if not m: continue
    i=int(m[1],16)
    if i not in ids: continue
    n=0
    for a in filter(None,(x.strip() for x in m[3].split(','))):
        ty=a.rsplit(' ',1)[0]
        n+=2 if ty in('Vector3','Entity','Ped','Vehicle','Object') else 1
    r=re.search(r'"arg_cells": (\d+)',t)
    if r and int(r[1])!=n: print('// NOTE',ids[i],'sig',n,'research',r[1])
    print('{0x%016Xull,%d}, // %s   %s(%s)'%(i,n+extra.get(i,0),ids[i],m[2],m[3])); seen[i]=1
for i in ids:
    if i not in seen: print('// NOT IN DB',ids[i])
