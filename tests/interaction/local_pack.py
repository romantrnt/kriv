# SPDX-License-Identifier: MIT
"""Small original cuboid meshes for isolated catalog and mounting tests."""
import json
import math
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
    if name=='sconce.glb':
        # Opaque, closed top with an open lower rim, 24 flat-shaded facets.
        def rim(i,r,y):
            a=math.tau*i/24
            return (r*math.cos(a), y, .168+r*math.sin(a))
        for i in range(24):
            a,b=rim(i,.102,.086),rim(i+1,.102,.086)
            c,d=rim(i+1,.039,.238),rim(i,.039,.238)
            coords.extend((a,d,c,a,c,b,d,(0,.238,.168),c))
    data=b''.join(struct.pack('<fff',*v) for v in coords)
    meta={'asset':{'version':'2.0'},'scene':0,'scenes':[{'nodes':[0]}],'nodes':[{'mesh':0}],
          'meshes':[{'primitives':[{'attributes':{'POSITION':0},'material':0}]}],
          'materials':[{'pbrMetallicRoughness':{'baseColorFactor':colour+[1.0],'metallicFactor':.86 if name=='sconce.glb' else 0}}],
          'buffers':[{'byteLength':len(data)}],'bufferViews':[{'buffer':0,'byteLength':len(data)}],
          'accessors':[{'bufferView':0,'componentType':5126,'count':len(coords),'type':'VEC3',
                        'min':list(map(min,zip(*coords))),'max':list(map(max,zip(*coords)))}]}
    head=json.dumps(meta).encode()
    head+=b' '*(-len(head)%4)
    glb=struct.pack('<4sIII4s',b'glTF',2,28+len(head)+len(data),len(head),b'JSON')
    (out/name).write_bytes(glb+head+struct.pack('<I4s',len(data),b'BIN\0')+data)

mesh('table.glb',[(0,.68,0,.86,.06,.52)]+[(i,.325,k,.055,.65,.055) for i in (-.37,.37) for k in (-.2,.2)],[.12,.36,.42])
mesh('picture.glb',[(0,.28,0,.44,.56,.024),(0,.28,.017,.36,.48,.018)],[.73,.19,.08])
mesh('sconce.glb',[(0,.13,.012,.07,.26,.024),(0,.226,.084,.028,.019,.168)],[.63,.048,.021])
def row(key,name,file,category='Decor'):
    return dict(id=key,name=name,file=file+'.glb',category=category,root=0,metresPerUnit=1)
tables=[row('desk-%03d'%i,'Table %03d'%i,'table','Tables') for i in range(120)]
art=row('art-print','Sunset print','picture')
art['behavior']=dict(type='decor',placement='wall')
lamp=row('sconce','Reading light','sconce')
lamp['behavior']=dict(type='light',placement='wall',defaultOn=True,anchorSource='estimated',
    emitters=[dict(position=[.5,.62,.62222],color='#ffffff',intensity=2.4,direction=[0,-1,0],coneDegrees=70)])
rows=tables+[art,lamp,row('unmarked','Unmarked print','picture')]
(out/'pack.json').write_text(json.dumps(dict(schema='kriv.asset-library',version=1,name='Sample collection',assets=rows)))
