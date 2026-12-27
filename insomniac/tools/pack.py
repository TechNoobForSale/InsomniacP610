# Puts another kernel into a boot image. Ramdisk, device tree, header and size stay.
# usage: python3 -I pack.py boot.img Image out.img
# For header version 2 images with a page size of 2048 and an AVB footer.
import struct,hashlib,sys
src,kern,out=sys.argv[1:4]
d=open(src,'rb').read(); K=open(kern,'rb').read()
pg=2048; up=lambda x,a=pg:(x+a-1)//a*a
h=list(struct.unpack('<8s10I',d[:48])); ks,rs=h[1],h[3]; ds=struct.unpack('<I',d[1648:1652])[0]
rd=d[pg+up(ks):][:rs]; dtb=d[pg+up(ks)+up(rs):][:ds]
assert dtb[:4]==bytes.fromhex('d7b7ab1e') and K[56:60]==b'ARMd'
oi,vo,vs=struct.unpack('>QQQ',d[-64:][12:36]); vb=d[vo:vo+vs]; assert vb[:4]==b'AVB0'
H=bytearray(d[:pg]); struct.pack_into('<I',H,8,len(K))
m=hashlib.sha1()
for x in (K,rd,b'',b'',dtb): m.update(x); m.update(struct.pack('<I',len(x)))
H[576:596]=m.digest()
pad=lambda x:x+b'\0'*(up(len(x))-len(x))
img=bytes(H)+pad(K)+pad(rd)+pad(dtb); end=len(img); nv=up(end,4096)
img+=b'\0'*(nv-end)+vb
f=bytearray(d[-64:]); struct.pack_into('>QQQ',f,12,end,nv,vs)
assert len(img)+4096<len(d)
img+=b'\0'*(len(d)-64-len(img))+f
assert len(img)==len(d)
open(out,'wb').write(img); print(out,len(img),hashlib.sha256(img).hexdigest())
