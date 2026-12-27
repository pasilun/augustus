"""The same town 45 tiles to the east, by the reservoir. TOWN: the orders, part by part."""
from .town import P,b,d
S=45
def sh(o):
    o=dict(o)
    for k in('x','x1','x2'):
        if k in o:o[k]+=S
    return o
Q={}
Q['clear']=[sh(d('clear_land',54,54,78,59)),sh(d('clear_land',53,64,77,73))]
Q['water0']=[{"do":"aqueduct","from":"reservoir","to":"reservoir","x":111,"y":61}]
Q['road']=[sh(o) for o in P['road']]+[sh(d('road',66,54,66,54)),sh(d('road',55,63,55,63)),d('road',98,71,100,70)]
Q['water']=[sh(o) for o in P['water']]
Q['north']=[sh(o) for o in P['north'] if o['what']!='medium_statue']+[sh(b('market',77,55)),sh(b('medium_statue',77,57))]
Q['south']=[sh(o) for o in P['south']]
Q['south2']=[sh(b(*a)) for a in(('amphitheater',57,71),('temple_ceres',61,71),('temple_mars',63,71),('market',67,71),('temple_neptune',70,71),('temple_mercury',72,71),('forum',65,71))]
Q['homes']=[sh(o) for o in P['homes']]
Q['plaza']=[sh(d('plaza',*a)) for a in((55,55,76,55),(55,60,76,60),(55,56,55,59),(76,56,76,59),(55,65,76,65),(55,70,76,70),(55,66,55,69),(76,66,76,69))]
TOWN=[Q[k] for k in('clear','water0','road','water','north','south','south2','homes','plaza')]
