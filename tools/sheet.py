import sys,glob
from PIL import Image
f=sorted(glob.glob(f"run/{sys.argv[1]}/ms/PSP/GAME/PMDRED/shot*.png"));n=int(sys.argv[2]) if len(sys.argv)>2 else 4
im=[Image.open(x) for x in f];o=Image.new("RGB",(n*480,(len(im)+n-1)//n*272))
for i,p in enumerate(im):o.paste(p,(i%n*480,i//n*272))
o.save(f"run/{sys.argv[1]}/sheet.png")
