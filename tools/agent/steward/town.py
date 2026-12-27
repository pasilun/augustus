"""A town for 1,500 people west of the city, drawn by hand for Valentia. TOWN: the orders, part by part."""
d=lambda w,x1,y1,x2,y2:{"do":"drag","what":w,"x1":x1,"y1":y1,"x2":x2,"y2":y2}
b=lambda w,x,y:{"do":"build","what":w,"x":x,"y":y}
P={}
P['clear']=[d('clear_land',54,54,77,59),d('clear_land',56,71,76,73)]
P['road']=[d('road',55,55,76,55),d('road',55,60,76,60),d('road',55,55,55,60),d('road',76,55,76,60),
 d('road',55,65,76,65),d('road',55,70,76,70),d('road',55,65,55,70),d('road',76,65,76,70),d('road',55,60,55,62),d('road',55,64,55,65)]
P['water']=[b('fountain',x,y) for y in(54,61,64,71) for x in(60,69,75)]
P['north']=[b('prefecture',57,54),b('engineers_post',72,54),b('market',56,56),b('baths',56,58),b('theater',58,56),b('temple_venus',58,58),b('school',70,61),b('amphitheater',72,61),b('library',74,56),b('doctor',62,54),b('barber',64,54),b('medium_statue',74,58)]
P['south']=[b('market',56,63),b('school',58,63),b('baths',61,63),b('theater',63,63),b('barber',65,64),b('library',70,63),b('doctor',72,64),b('prefecture',74,64),b('engineers_post',76,64),b('prefecture',76,71)]
P['south2']=[b('tavern',58,71),b('large_temple_ceres',61,71),b('amphitheater',64,71),b('market',67,71),b('large_temple_neptune',70,71),b('temple_mercury',73,71)]
P['homes']=[d('housing',60,56,73,59),d('housing',56,66,75,69)]
P['links']=[d('road',66,54,66,54),d('road',55,63,55,63),d('road',77,68,77,68)]
TOWN=[P[k] for k in('clear','road','links','water','north','south','south2','homes')]
