#!/usr/bin/env python3
import struct, sys
path=sys.argv[1] if len(sys.argv)>1 else 'build/iltd_disk.img'
size_mb=int(sys.argv[2]) if len(sys.argv)>2 else 64
bps=512; total=size_mb*1024*1024//bps; reserved=32; fats=2; spc=1
fat_sz=(total*4 + bps - 1)//bps
while True:
    clusters=(total-reserved-fats*fat_sz)//spc
    needed=(clusters+2)*4
    new=(needed+bps-1)//bps
    if new<=fat_sz: break
    fat_sz=new
img=bytearray(total*bps)
boot=bytearray(512)
boot[0:3]=b'\xEB\x58\x90';boot[3:11]=b'ILTDOS  '
struct.pack_into('<H',boot,11,bps);boot[13]=spc;struct.pack_into('<H',boot,14,reserved);boot[16]=fats
struct.pack_into('<H',boot,17,0);struct.pack_into('<H',boot,19,0);boot[21]=0xF8;struct.pack_into('<H',boot,22,0)
struct.pack_into('<H',boot,24,63);struct.pack_into('<H',boot,26,255);struct.pack_into('<I',boot,28,0);struct.pack_into('<I',boot,32,total)
struct.pack_into('<I',boot,36,fat_sz);struct.pack_into('<H',boot,40,0);struct.pack_into('<H',boot,42,0);struct.pack_into('<I',boot,44,2)
struct.pack_into('<H',boot,48,1);struct.pack_into('<H',boot,50,6);boot[64]=0x80;boot[66]=0x29;struct.pack_into('<I',boot,67,0x494C5444)
boot[71:82]=b'ILTD DISK  ';boot[82:90]=b'FAT32   ';boot[510:512]=b'\x55\xAA'
img[0:512]=boot;img[6*512:7*512]=boot
fs=bytearray(512);struct.pack_into('<I',fs,0,0x41615252);struct.pack_into('<I',fs,484,0x61417272);struct.pack_into('<I',fs,488,0xFFFFFFFF);struct.pack_into('<I',fs,492,3);struct.pack_into('<I',fs,508,0xAA550000)
img[512:1024]=fs;img[7*512:8*512]=fs
for f in range(fats):
    base=(reserved+f*fat_sz)*bps
    struct.pack_into('<I',img,base+0,0x0FFFFFF8);struct.pack_into('<I',img,base+4,0xFFFFFFFF);struct.pack_into('<I',img,base+8,0x0FFFFFFF)
with open(path,'wb') as fp: fp.write(img)
print(f'created {path}: {size_mb} MiB, {total} sectors, FAT sectors={fat_sz}')
