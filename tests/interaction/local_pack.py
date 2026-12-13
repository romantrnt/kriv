# SPDX-License-Identifier: MIT
"""Small original cuboid meshes for isolated catalog and mounting tests."""
import json
import pathlib
import struct
import sys

out=pathlib.Path(sys.argv[1])
out.mkdir(parents=True,exist_ok=True)

def mesh(name, boxes, colour):
    coords=[]
    for x,y,z,w,h,d in boxes:
        corners=[(x+i*w/2,y+j*h/2,z+k*d/2) for k in (-1,1) for j in (-1,1) for i in (-1,1)]
        for a,b,c,d in ((0,2,3,1),(4,5,7,6),(0,1,5,4),(2,6,7,3),(0,4,6,2),(1,3,7,5)):
            coords.extend(corners[k] for k in (a,b,c,a,c,d))
    data=b''.join(struct.pack('<fff',*v) for v in coords)
    meta={'asset':{'version':'2.0'},'scene':0,'scenes':[{'nodes':[0]}],'nodes':[{'mesh':0}],
          'meshes':[{'primitives':[{'attributes':{'POSITION':0},'material':0}]}],
          'materials':[{'pbrMetallicRoughness':{'baseColorFactor':colour+[1.0],'metallicFactor':0}}],
          'buffers':[{'byteLength':len(data)}],'bufferViews':[{'buffer':0,'byteLength':len(data)}],
          'accessors':[{'bufferView':0,'componentType':5126,'count':len(coords),'type':'VEC3',
                        'min':list(map(min,zip(*coords))),'max':list(map(max,zip(*coords)))}]}
    head=json.dumps(meta).encode()
    head+=b' '*(-len(head)%4)
    glb=struct.pack('<4sIII4s',b'glTF',2,28+len(head)+len(data),len(head),b'JSON')
    (out/name).write_bytes(glb+head+struct.pack('<I4s',len(data),b'BIN\0')+data)

mesh('table.glb',[(0,.68,0,.86,.06,.52)]+[(i,.325,k,.055,.65,.055) for i in (-.37,.37) for k in (-.2,.2)],[.12,.36,.42])
mesh('picture.glb',[(0,.28,0,.44,.56,.024),(0,.28,.017,.36,.48,.018)],[.73,.19,.08])
mesh('sconce.glb',[(0,.13,0,.10,.26,.035),(0,.16,.085,.20,.115,.145)],[.76,.52,.12])
def row(key,name,file,category='Decor'):
    return dict(id=key,name=name,file=file+'.glb',category=category,root=0,metresPerUnit=1)
tables=[row('desk-%03d'%i,'Table %03d'%i,'table','Tables') for i in range(120)]
art=row('art-print','Sunset print','picture')
art['behavior']=dict(type='decor',placement='wall')
lamp=row('sconce','Reading light','sconce')
lamp['behavior']=dict(type='light',placement='wall',defaultOn=True,anchorSource='estimated',
    emitters=[dict(position=[.5,.6,.96],color='#ffe0bb',intensity=2.)])
rows=tables+[art,lamp,row('unmarked','Unmarked print','picture')]
(out/'pack.json').write_text(json.dumps(dict(schema='kriv.asset-library',version=1,name='Sample collection',assets=rows)))
