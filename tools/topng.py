import sys
from PIL import Image
for f in sys.argv[1:]:
    im=Image.open(f); w,h=im.size
    if w==320: im=im.resize((640,400),Image.NEAREST)
    elif h<=200: im=im.resize((w,h*2),Image.NEAREST)
    im.save(f[:-4]+'.png')
