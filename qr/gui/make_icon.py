# Draws tracker.ico and the headset app's icon: a dashed cutout round a joystick. Needs Pillow.
from PIL import Image,ImageDraw
S=256;im=Image.new('RGBA',(S,S),(0,0,0,0));d=ImageDraw.Draw(im)
d.rounded_rectangle((8,8,248,248),52,fill=(20,99,196,255));d.rounded_rectangle((52,168,204,206),14,fill='white');d.polygon([(114,172),(142,172),(150,86),(110,86)],fill='white');d.rounded_rectangle((98,48,158,98),20,fill='white');d.ellipse((136,58,150,72),fill=(20,99,196,255))
for x in range(36,212,30): d.line((x,30,x+16,30),fill=(120,230,150,255),width=8);d.line((x,226,x+16,226),fill=(120,230,150,255),width=8)
for y in range(36,212,30): d.line((30,y,30,y+16),fill=(120,230,150,255),width=8);d.line((226,y,226,y+16),fill=(120,230,150,255),width=8)
im.resize((192,192),Image.LANCZOS).save('../quest-app/res/mipmap-xxxhdpi/icon.png')
im.save('tracker.ico',sizes=[(16,16),(24,24),(32,32),(48,48),(64,64),(128,128),(256,256)])
